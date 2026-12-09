/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * imap.c - IMAP4rev1 client.
 *
 * Each response is read whole, with any {n} literals inlined after
 * their marker, then tokenised. Commands are synchronous:
 * send, then read until the tagged completion.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <ctype.h>
#include "imap.h"
#include "charset.h"
#include "util.h"
#include "store.h"
#include "mime.h"

typedef unsigned char u8;

enum { T_END, T_ATOM, T_QUOTED, T_LITERAL, T_NIL, T_LP, T_RP };

typedef struct {
	short type;
	const char *s;
	long n;
} TOK;

static void next_tok(const char **pp, const char *end, TOK *t)
{
	const char *p = *pp;
	while (p < end && (*p == ' ' || *p == '\r' || *p == '\n'))
		p++;
	t->s = p;
	t->n = 0;
	if (p >= end) {
		t->type = T_END;
	} else if (*p == '(') {
		t->type = T_LP;
		p++;
	} else if (*p == ')') {
		t->type = T_RP;
		p++;
	} else if (*p == '"') {
		const char *s = ++p;
		while (p < end && *p != '"') {
			if (*p == '\\' && p + 1 < end)
				p++;
			p++;
		}
		t->type = T_QUOTED;
		t->s = s;
		t->n = p - s;
		if (p < end)
			p++;
	} else if (*p == '{') {
		long n = strtol(p + 1, 0, 10);
		while (p < end && *p != '\n')
			p++;
		if (p < end)
			p++;
		/* the size the server said, within what came: never past the
		   end, never backwards ("{-5}", "{" at the end) */
		if (n < 0)
			n = 0;
		if (n > end - p)
			n = end - p;
		t->type = T_LITERAL;
		t->s = p;
		t->n = n;
		p += n;
	} else {
		const char *s = p;
		while (p < end && *p != ' ' && *p != '(' && *p != ')' && *p != '\r' && *p != '\n') {
			if (*p == '[') {	/* BODY[HEADER.FIELDS (A B)] */
				while (p < end && *p != ']')
					p++;
			}
			if (p < end)
				p++;
		}
		t->type = (p - s == 3 && !strncasecmp(s, "NIL", 3)) ? T_NIL : T_ATOM;
		t->s = s;
		t->n = p - s;
	}
	*pp = p;
}

/* copy a token's string value (unescaping quoted strings) */
static void tok_str(const TOK *t, char *out, long size)
{
	long i, o = 0;
	if (t->type == T_NIL || t->type == T_END || t->type == T_LP || t->type == T_RP) {
		*out = 0;
		return;
	}
	for (i = 0; i < t->n && o < size - 1; i++) {
		if (t->type == T_QUOTED && t->s[i] == '\\' && i + 1 < t->n)
			i++;
		out[o++] = t->s[i];
	}
	out[o] = 0;
}

static void skip_value(const char **pp, const char *end, TOK *t)
{
	short depth;
	if (t->type != T_LP)
		return;
	for (depth = 1; depth > 0; ) {
		next_tok(pp, end, t);
		if (t->type == T_END)
			return;
		if (t->type == T_LP)
			depth++;
		else if (t->type == T_RP)
			depth--;
	}
}

void imap_quote(char *out, int size, const char *s)
{
	int o = 0;
	out[o++] = '"';
	while (*s && o < size - 3) {
		if (*s == '"' || *s == '\\')
			out[o++] = '\\';
		out[o++] = *s++;
	}
	out[o++] = '"';
	out[o] = 0;
}

unsigned short imap_parse_flags(const char *s, long n)
{
	unsigned short f = 0;
	const char *e = s + n;
	while (s < e) {
		const char *w;
		long l;
		while (s < e && (*s == ' ' || *s == '('))
			s++;
		w = s;
		while (s < e && *s != ' ' && *s != ')')
			s++;
		l = s - w;
		if (l == 5 && !strncasecmp(w, "\\Seen", 5)) f |= MF_SEEN;
		else if (l == 9 && !strncasecmp(w, "\\Answered", 9)) f |= MF_ANSWERED;
		else if (l == 8 && !strncasecmp(w, "\\Flagged", 8)) f |= MF_FLAGGED;
		else if (l == 8 && !strncasecmp(w, "\\Deleted", 8)) f |= MF_DELETED;
		else if (l == 6 && !strncasecmp(w, "\\Draft", 6)) f |= MF_DRAFT;
		else if (l == 10 && !strncasecmp(w, "$Forwarded", 10)) f |= MF_FORWARDED;
		else if (l == 5 && !strncasecmp(w, "$Junk", 5)) f |= MF_JUNK;
		if (s < e && *s == ')')
			s++;
	}
	return f;
}

static void flags_str(char *out, unsigned short f)
{
	*out = 0;
	strcat(out, "(");
	if (f & MF_SEEN) strcat(out, "\\Seen ");
	if (f & MF_ANSWERED) strcat(out, "\\Answered ");
	if (f & MF_FLAGGED) strcat(out, "\\Flagged ");
	if (f & MF_DELETED) strcat(out, "\\Deleted ");
	if (f & MF_DRAFT) strcat(out, "\\Draft ");
	if (f & MF_FORWARDED) strcat(out, "$Forwarded ");
	if (f & MF_JUNK) strcat(out, "$Junk ");
	if (out[strlen(out) - 1] == ' ')
		out[strlen(out) - 1] = 0;
	strcat(out, ")");
}

/* read one full response (with literals) into im->resp */
static int read_response(IMAP *im)
{
	SBUF line;
	sb_init(&line);
	if (im->resp.cap > 65536L)
		sb_free(&im->resp);	/* the last one was a big message: let it go */
	sb_reset(&im->resp);
	for (;;) {
		/* the first line straight into im->resp, the ones after a
		   literal through line: a line read once, not copied again
		   (a header sync: a FETCH line and a literal each message) */
		int first = !im->resp.len;
		long n = conn_getline(im->c, first ? &im->resp : &line), lit;
		const char *br, *l;
		if (n < 0) {
			str_copy(im->err, im->c->err, sizeof(im->err));
			sb_free(&line);
			return -1;
		}
		if (first) {
			l = im->resp.s ? im->resp.s : "";
		} else {
			long at = im->resp.len;
			sb_add(&im->resp, line.s, line.len);
			l = im->resp.s + at;
		}
		/* a line ending in {n} (or {n+}) is followed by n bytes */
		if (n < 3 || l[n - 1] != '}' || !(br = strrchr(l, '{'))) {
			sb_free(&line);
			if (!im->resp.s)
				sb_add(&im->resp, "", 0);
			return 1;
		}
		lit = strtol(br + 1, 0, 10);
		if (lit < 0 || lit > 0x3FFFFF00L) {
			str_copy(im->err, "the server sent a damaged answer", sizeof(im->err));
			sb_free(&line);
			return -1;
		}
		sb_adds(&im->resp, "\r\n");
		if (lit > 4096 && !sb_reserve(&im->resp, lit + 64)) {
			str_copy(im->err, "not enough memory for this message", sizeof(im->err));
			sb_free(&line);
			return -1;
		}
		if (!conn_getbytes(im->c, &im->resp, lit)) {
			str_copy(im->err, im->c->err, sizeof(im->err));
			sb_free(&line);
			return -1;
		}
	}
}

/* the capabilities after the word CAPABILITY, up to the ']' of a
   response code or the end of the line */
static void note_caps(IMAP *im, const char *p)
{
	long i = 1;
	if (*p == ' ')
		p++;
	im->caps[0] = ' ';
	while (*p && *p != ']' && *p != '\r' && i < (long)sizeof(im->caps) - 2)
		im->caps[i++] = (char)toupper((u8)*p++);
	im->caps[i++] = ' ';
	im->caps[i] = 0;
}

int imap_has(IMAP *im, const char *cap)
{
	char k[40];
	snprintf(k, sizeof(k), " %s ", cap);
	return strstr(im->caps, k) != 0;
}

/* p starts with the word w, whole */
static int word_is(const char *p, const char *w)
{
	long n = strlen(w);
	return !strncasecmp(p, w, n) && (p[n] == ' ' || p[n] == ']' || !p[n] || p[n] == '\r');
}

/* what EMail takes from a server's line, where IMAP puts it: the word
   after "* " or the tag ("CAPABILITY", "3 EXISTS"), or the response code
   in brackets after a status ("OK [UIDNEXT 42]"). Read in place, not
   searched for along the line: on an 8 MHz ST, a 400-byte CAPABILITY
   line searched five times took 70 ms, longer than an accessory may
   keep the machine (the guidelines, 2.2) */
static void untagged(IMAP *im, const char *s)
{
	const char *w = strchr(s, ' '), *c;
	if (!w)
		return;
	w++;
	if (word_is(w, "CAPABILITY")) {
		note_caps(im, w + 10);
		return;
	}
	if (isdigit((u8)*w)) {
		char *e;
		unsigned long n = strtoul(w, &e, 10);
		if (!strncasecmp(e, " EXISTS", 7))
			im->exists = n;
		return;
	}
	for (c = w; *c && *c != ' ' && *c != '\r'; c++)
		;			/* OK, NO, BAD, PREAUTH, BYE */
	if (c[0] != ' ' || c[1] != '[')
		return;
	c += 2;
	if (word_is(c, "CAPABILITY"))
		note_caps(im, c + 10);
	else if (!strncasecmp(c, "UIDVALIDITY ", 12))
		im->uidvalidity = strtoul(c + 12, 0, 10);
	else if (!strncasecmp(c, "UIDNEXT ", 8))
		im->uidnext = strtoul(c + 8, 0, 10);
	else if (!strncasecmp(c, "READ-ONLY]", 10))
		im->readonly = 1;
}

typedef void (*UNTAGGED)(IMAP *im, void *ud, const char *s, long n);

static int run(IMAP *im, int secret, UNTAGGED cb, void *ud, const char *fmt, ...)
{
	char cmd[700], tag[8];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(cmd, sizeof(cmd), fmt, ap);
	va_end(ap);
	snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
	if (!conn_cmd(im->c, secret, "%s %s", tag, cmd)) {
		str_copy(im->err, im->c->err, sizeof(im->err));
		return -1;
	}
	for (;;) {
		const char *s;
		if (read_response(im) < 0)
			return -1;
		s = im->resp.s;
		if (!strncmp(s, tag, 5) && s[5] == ' ') {
			if (!strncasecmp(s + 6, "OK", 2)) {
				untagged(im, s);
				return 1;
			}
			str_copy(im->err, s + 6, sizeof(im->err));
			return 0;
		}
		if (s[0] == '*' && s[1] == ' ') {
			untagged(im, s);
			if (cb)
				cb(im, ud, s, im->resp.len);
		} else if (s[0] == '+') {
			/* unexpected continuation: cancel with an empty line */
			conn_write(im->c, "\r\n", 2);
		}
	}
}

static IMAP *login_once(const char *host, unsigned short port, int sec, const char *user,
			const char *pass, char *err, int errlen)
{
	IMAP *im = calloc(1, sizeof(IMAP));
	int r, google;
	if (!im) {
		str_copy(err, "out of memory", errlen);
		return 0;
	}
	sb_init(&im->resp);
	im->delim = '/';
	im->c = conn_open("IMAP", host, port, 0, sec, err, errlen);
	if (!im->c) {
		free(im);
		return 0;
	}
	if (read_response(im) < 0) {		/* stopped, timed out, closed */
		snprintf(err, errlen, "%s: %s", host, im->err);
		imap_logout(im);
		return 0;
	}
	if (strncmp(im->resp.s, "* ", 2)) {
		snprintf(err, errlen, "%s did not greet as an IMAP server", host);
		imap_logout(im);
		return 0;
	}
	if (str_istarts(im->resp.s, "* BYE")) {
		str_copy(err, im->resp.s + 6, errlen);
		imap_logout(im);
		return 0;
	}
	untagged(im, im->resp.s);	/* its capabilities, when it gives them */
	google = google_said(im->resp.s);
	if (!im->caps[0] && run(im, 0, 0, 0, "CAPABILITY") < 0) {
		str_copy(err, im->err, errlen);
		imap_logout(im);
		return 0;
	}
	if (sec == SEC_STARTTLS) {
		if (!imap_has(im, "STARTTLS")) {
			snprintf(err, errlen, "%s doesn't offer STARTTLS: use port 993", host);
			imap_logout(im);
			return 0;
		}
		if (run(im, 0, 0, 0, "STARTTLS") <= 0) {
			snprintf(err, errlen, "STARTTLS refused: %s", im->err);
			imap_logout(im);
			return 0;
		}
		if (!conn_starttls(im->c, host, err, errlen)) {
			conn_close(im->c);	/* no LOGOUT on a broken handshake */
			im->c = 0;
			imap_logout(im);
			return 0;
		}
		/* what was said before TLS can't be trusted: ask again */
		im->caps[0] = 0;
		if (run(im, 0, 0, 0, "CAPABILITY") < 0) {
			str_copy(err, im->err, errlen);
			imap_logout(im);
			return 0;
		}
	}

	conn_log_login("IMAP", user, pass);
	if (imap_has(im, "AUTH=PLAIN") && (imap_has(im, "LOGINDISABLED") || has_8bit(pass, strlen(pass)) ||
					   has_8bit(user, strlen(user)))) {
		/* SASL PLAIN copes with any characters in the password */
		char raw[300], *b64;
		long ul = strlen(user), pl = strlen(pass);
		if (ul + pl + 2 > (long)sizeof(raw))
			pl = sizeof(raw) - ul - 2;
		raw[0] = 0;
		memcpy(raw + 1, user, ul);
		raw[1 + ul] = 0;
		memcpy(raw + 2 + ul, pass, pl);
		b64 = base64_encode(raw, ul + pl + 2, 0, 0);
		if (imap_has(im, "SASL-IR")) {
			r = run(im, 2, 0, 0, "AUTHENTICATE PLAIN %s", b64);
		} else {
			char tag[8];
			snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
			conn_cmd(im->c, 0, "%s AUTHENTICATE PLAIN", tag);
			r = -1;
			if (read_response(im) > 0 && im->resp.s[0] == '+') {
				conn_cmd(im->c, 1, "%s", b64);
				while ((r = read_response(im)) > 0) {
					if (!strncmp(im->resp.s, tag, 5)) {
						r = !strncasecmp(im->resp.s + 6, "OK", 2);
						if (!r)
							str_copy(im->err, im->resp.s + 6, sizeof(im->err));
						else
							untagged(im, im->resp.s);
						break;
					}
					untagged(im, im->resp.s);
				}
			}
		}
		free(b64);
	} else {
		char qu[200], qp[200];
		imap_quote(qu, sizeof(qu), user);
		imap_quote(qp, sizeof(qp), pass);
		r = run(im, 2, 0, 0, "LOGIN %s %s", qu, qp);
	}
	if (r <= 0) {
		if (google || google_said(im->err))
			str_copy(err, google_app_password, errlen);
		else if (strstr(im->err, "AUTHENTICATIONFAILED"))
			snprintf(err, errlen, "%s refused the user name or password", host);
		else
			snprintf(err, errlen, "login failed: %s", im->err);
		imap_logout(im);
		return 0;
	}
	/* some servers only list their full capabilities after login */
	if (!imap_has(im, "IMAP4REV1") || !strstr(im->caps, "UIDPLUS"))
		run(im, 0, 0, 0, "CAPABILITY");
	return im;
}

IMAP *imap_login(const char *host, unsigned short port, int sec, const char *user,
		 const char *pass, char *err, int errlen)
{
	IMAP *im = login_once(host, port, sec, user, pass, err, errlen);
	/* a server with only an ECDSA certificate: once more, accepting it */
	{
		int tries = 0;	/* ChaCha20 alone, then ECDSA */
		while (!im && sec == SEC_STARTTLS && conn_tls_retry && tries++ < 2)
			im = login_once(host, port, sec, user, pass, err, errlen);
	}
	return im;
}

int imap_logout_nowait;

void imap_logout(IMAP *im)
{
	if (!im)
		return;
	if (im->c && !im->c->dead) {
		char tag[8];
		snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
		conn_cmd(im->c, 0, "%s LOGOUT", tag);
		im->c->timeout_ms = 3000;
		while (!imap_logout_nowait && read_response(im) > 0 && strncmp(im->resp.s, tag, 5))
			;
	}
	if (im->c)
		conn_close(im->c);
	sb_free(&im->resp);
	free(im);
}

/* ---- LIST ---- */

typedef struct {
	void (*cb)(void *, const char *, char, int, int);
	void *ud;
} LISTCB;

static void list_cb(IMAP *im, void *ud, const char *s, long n)
{
	LISTCB *l = ud;
	const char *p = s + 2, *end = s + n;
	TOK t;
	char name[300], delim = '/', fl[200] = "";
	int role = 0, noselect;

	next_tok(&p, end, &t);
	if (t.type != T_ATOM || t.n != 4 || strncasecmp(t.s, "LIST", 4))
		return;
	next_tok(&p, end, &t);		/* (flags) */
	if (t.type == T_LP) {
		const char *fs = p;
		skip_value(&p, end, &t);
		str_copy(fl, fs, (p - fs) < (long)sizeof(fl) ? (p - fs) : (long)sizeof(fl));
	}
	next_tok(&p, end, &t);		/* delimiter */
	if (t.type == T_QUOTED && t.n)
		delim = t.s[t.n - 1];
	next_tok(&p, end, &t);		/* name */
	tok_str(&t, name, sizeof(name));
	if (!*name)
		return;
	im->delim = delim;
	if (!strcasecmp(name, "INBOX")) role = FR_INBOX;
	else if (str_istr(fl, "\\Sent")) role = FR_SENT;
	else if (str_istr(fl, "\\Trash")) role = FR_TRASH;
	else if (str_istr(fl, "\\Drafts")) role = FR_DRAFTS;
	else if (str_istr(fl, "\\Junk")) role = FR_JUNK;
	else if (str_istr(fl, "\\Archive")) role = FR_ARCHIVE;
	noselect = str_istr(fl, "\\Noselect") || str_istr(fl, "\\NonExistent");
	l->cb(l->ud, name, delim, role, noselect);
}

int imap_list(IMAP *im, void (*cb)(void *, const char *, char, int, int), void *ud)
{
	LISTCB l;
	l.cb = cb;
	l.ud = ud;
	return run(im, 0, list_cb, &l, "LIST \"\" \"*\"");
}

int imap_select(IMAP *im, const char *mbox, int readonly)
{
	char q[300];
	int r;
	imap_quote(q, sizeof(q), mbox);
	im->exists = im->uidvalidity = im->uidnext = 0;
	im->readonly = 0;
	r = run(im, 0, 0, 0, "%s %s", readonly ? "EXAMINE" : "SELECT", q);
	if (r > 0)
		str_copy(im->selected, mbox, sizeof(im->selected));
	else
		im->selected[0] = 0;
	return r;
}

/* ---- FETCH ---- */

typedef struct {
	void (*cb)(void *, IMAPFETCH *);
	void *ud;
} FETCHCB;

static void fetch_cb(IMAP *im, void *ud, const char *s, long n)
{
	FETCHCB *fc = ud;
	const char *p = s + 2, *end = s + n;
	IMAPFETCH f;
	TOK t;

	memset(&f, 0, sizeof(f));
	next_tok(&p, end, &t);
	if (t.type != T_ATOM)
		return;
	f.seq = strtoul(t.s, 0, 10);
	next_tok(&p, end, &t);
	if (t.type != T_ATOM || t.n != 5 || strncasecmp(t.s, "FETCH", 5))
		return;
	next_tok(&p, end, &t);
	if (t.type != T_LP)
		return;
	for (;;) {
		char key[64];
		next_tok(&p, end, &t);
		if (t.type != T_ATOM)
			break;
		tok_str(&t, key, sizeof(key));
		next_tok(&p, end, &t);
		if (!strcasecmp(key, "UID")) {
			f.uid = strtoul(t.s, 0, 10);
		} else if (!strcasecmp(key, "RFC822.SIZE")) {
			f.size = strtoul(t.s, 0, 10);
		} else if (!strcasecmp(key, "FLAGS") && t.type == T_LP) {
			const char *fs = p;
			skip_value(&p, end, &t);
			f.flags = imap_parse_flags(fs, p - fs);
		} else if (!strcasecmp(key, "INTERNALDATE")) {
			tok_str(&t, f.internaldate, sizeof(f.internaldate));
		} else if (!strncasecmp(key, "BODY[", 5) || !strncasecmp(key, "RFC822", 6)) {
			if (t.type == T_LITERAL || t.type == T_QUOTED) {
				if (str_istr(key, "HEADER")) {
					f.hdr = t.s;
					f.hdrlen = t.n;
				} else {
					f.body = t.s;
					f.bodylen = t.n;
				}
			}
		} else {
			skip_value(&p, end, &t);
		}
	}
	(void)im;
	if (f.uid)
		fc->cb(fc->ud, &f);
}

int imap_fetch(IMAP *im, const char *uidset, const char *items,
	       void (*cb)(void *, IMAPFETCH *), void *ud)
{
	FETCHCB fc;
	fc.cb = cb;
	fc.ud = ud;
	return run(im, 0, fetch_cb, &fc, "UID FETCH %s %s", uidset, items);
}

/* one message's whole text, taken over from the response buffer rather
   than copied: a 1 MB message needs 1 MB, not three */
typedef struct {
	const char *body;
	long len;
	char *out;
	long outlen;
} STEAL;

static void steal_note(void *ud, IMAPFETCH *f)
{
	STEAL *st = ud;
	if (f->body) {
		st->body = f->body;
		st->len = f->bodylen;
	}
}

static void steal_cb(IMAP *im, void *ud, const char *s, long n)
{
	STEAL *st = ud;
	FETCHCB fc;
	fc.cb = steal_note;
	fc.ud = st;
	st->body = 0;
	fetch_cb(im, &fc, s, n);
	if (st->body && !st->out && im->resp.s) {
		memmove(im->resp.s, st->body, st->len);
		im->resp.s[st->len] = 0;
		st->out = im->resp.s;
		st->outlen = st->len;
		sb_init(&im->resp);	/* the buffer is the caller's now */
	}
}

/* ---------------- a large message's parts (decided 21 Nov 2026) ---------------- */

typedef struct {
	IMAPPART *p;
	int max, n;
} BSOUT;

static void lower_str(char *s)
{
	for (; *s; s++)
		*s = (char)tolower((u8)*s);
}

/* the rest of a list whose '(' was read, skipped */
static void skip_rest(const char **pp, const char *end)
{
	TOK t;
	t.type = T_LP;
	skip_value(pp, end, &t);
}

/* a parameter list ("NAME" "x.pdf" "CHARSET" "utf-8"), its '(' read */
static void bs_params(const char **pp, const char *end, IMAPPART *q, int disp)
{
	TOK k, v;
	char key[24];
	const char *want = disp ? "filename" : "name";
	SBUF names;		/* "; name*=..." as a header has them, for mime_param */
	sb_init(&names);
	for (;;) {
		next_tok(pp, end, &k);
		if (k.type == T_RP || k.type == T_END)
			break;
		if (k.type == T_LP) {
			skip_value(pp, end, &k);
			continue;
		}
		next_tok(pp, end, &v);
		if (v.type == T_LP) {
			skip_value(pp, end, &v);
			continue;
		}
		tok_str(&k, key, sizeof(key));
		if (!q)
			continue;
		/* the name plain, or in RFC 2231's forms (name*=utf-8''%D7..., and
		   name*0, name*1... where the server hasn't joined them): Dovecot
		   gives them as the message has them */
		if (!strncasecmp(key, want, strlen(want)) && (!key[strlen(want)] || key[strlen(want)] == '*')) {
			char val[sizeof(q->name)], *c;
			tok_str(&v, val, sizeof(val));
			for (c = val; *c; c++)
				if (*c == '"' || *c == '\\')
					*c = '_';
			sb_adds(&names, "; ");
			sb_adds(&names, key);
			sb_adds(&names, "=\"");
			sb_adds(&names, val);
			sb_adds(&names, "\"");
		} else if (!disp && !strcasecmp(key, "charset")) {
			tok_str(&v, q->charset, sizeof(q->charset));
		}
	}
	if (names.s && q && (disp || !q->name[0])) {
		char *n = mime_param(names.s, want);
		if (n && *n)
			str_copy(q->name, n, sizeof(q->name));
		free(n);
	}
	sb_free(&names);
}

static void bs_body(const char **pp, const char *end, const char *sec, BSOUT *o, int depth);

/* a multipart, its first child's '(' read */
static void bs_multi(const char **pp, const char *end, const char *sec, BSOUT *o, int depth)
{
	int first[IMAP_MAXPARTS], count[IMAP_MAXPARTS], kind[IMAP_MAXPARTS], nc = 0, i, pick = -1;
	char sub[24], cs[20];
	TOK t;
	for (;;) {
		int f = o->n;
		snprintf(cs, sizeof(cs), sec[0] ? "%s.%d" : "%s%d", sec, nc + 1);
		bs_body(pp, end, cs, o, depth + 1);
		if (nc < IMAP_MAXPARTS) {
			first[nc] = f;
			count[nc] = o->n - f;
			/* 2: a multipart (related: the HTML with its pictures), 1:
			   HTML, 0: plain text, -1: anything else */
			kind[nc] = o->n - f > 1 ? 2 : o->n == f ? -1 :
				   !strcmp(o->p[f].type, "text/html") ? 1 :
				   !strcmp(o->p[f].type, "text/plain") ? 0 : -1;
			nc++;
		}
		next_tok(pp, end, &t);
		if (t.type != T_LP)
			break;
	}
	tok_str(&t, sub, sizeof(sub));
	if (t.type != T_RP)
		skip_rest(pp, end);	/* the extension data, to the multipart's ')' */
	if (strcasecmp(sub, "alternative"))
		return;
	/* the HTML (or a multipart/related around it) before the plain text,
	   the last of two alike (the richer, RFC 2046), as mime.c shows it */
	for (i = 0; i < nc; i++)
		if (kind[i] >= 0 && (pick < 0 || kind[i] >= kind[pick]))
			pick = i;
	if (pick < 0)
		return;
	if (first[pick] != first[0])
		memmove(&o->p[first[0]], &o->p[first[pick]], count[pick] * sizeof(IMAPPART));
	o->n = first[0] + count[pick];
}

/* one body, its '(' read */
static void bs_body(const char **pp, const char *end, const char *sec, BSOUT *o, int depth)
{
	IMAPPART part, *q;
	char sub[24];
	TOK t;
	if (depth > 8) {
		skip_rest(pp, end);
		return;
	}
	next_tok(pp, end, &t);
	if (t.type == T_LP) {
		bs_multi(pp, end, sec, o, depth);
		return;
	}
	memset(&part, 0, sizeof(part));
	q = &part;
	str_copy(q->sec, sec[0] ? sec : "1", sizeof(q->sec));
	tok_str(&t, q->type, sizeof(q->type) - 25);
	next_tok(pp, end, &t);
	tok_str(&t, sub, sizeof(sub));
	strcat(q->type, "/");
	strcat(q->type, sub);
	lower_str(q->type);
	next_tok(pp, end, &t);		/* the parameters */
	if (t.type == T_LP)
		bs_params(pp, end, q, 0);
	next_tok(pp, end, &t);		/* id */
	next_tok(pp, end, &t);		/* description */
	next_tok(pp, end, &t);		/* encoding */
	tok_str(&t, q->enc, sizeof(q->enc));
	lower_str(q->enc);
	next_tok(pp, end, &t);		/* size */
	q->size = t.type == T_ATOM ? strtol(t.s, 0, 10) : 0;
	/* the rest: lines, an enclosed message's envelope and body, md5, the
	   disposition ("attachment" ("filename" "x.pdf")), language... */
	for (;;) {
		next_tok(pp, end, &t);
		if (t.type == T_RP || t.type == T_END)
			break;
		if (t.type != T_LP)
			continue;
		next_tok(pp, end, &t);
		if ((t.type == T_QUOTED || t.type == T_ATOM) &&
		    ((t.n == 10 && !strncasecmp(t.s, "attachment", 10)) || (t.n == 6 && !strncasecmp(t.s, "inline", 6)))) {
			q->attach = t.n == 10;
			next_tok(pp, end, &t);
			if (t.type == T_LP)
				bs_params(pp, end, q, 1);
			skip_rest(pp, end);
		} else if (t.type == T_LP) {
			skip_value(pp, end, &t);
			skip_rest(pp, end);
		} else if (t.type != T_RP) {
			skip_rest(pp, end);
		}
	}
	if (o->n < o->max)
		o->p[o->n++] = part;
}

typedef struct {
	BSOUT o;
	int got;
} BSCB;

static void bs_cb(IMAP *im, void *ud, const char *s, long n)
{
	BSCB *b = ud;
	const char *p = s + 2, *end = s + n, *k;
	TOK t;
	(void)im;
	if (b->got || !(k = str_istr(s, "BODYSTRUCTURE ")) || k >= end)
		return;
	p = k + 14;
	next_tok(&p, end, &t);
	if (t.type != T_LP)
		return;
	b->got = 1;
	bs_body(&p, end, "", &b->o, 0);
}

int imap_bodystructure(IMAP *im, unsigned long uid, IMAPPART *parts, int max, int *n)
{
	BSCB b;
	int r;
	memset(&b, 0, sizeof(b));
	b.o.p = parts;
	b.o.max = max;
	r = run(im, 0, bs_cb, &b, "UID FETCH %lu (UID BODYSTRUCTURE)", uid);
	*n = b.o.n;
	if (r > 0 && !b.got)
		*n = 0;
	return r;
}

typedef struct {
	const char *const *secs;
	int n;
	char **out;
	long *len;
} SECCB;

static void keep(char **out, long *len, const TOK *t)
{
	if (*out || (t->type != T_LITERAL && t->type != T_QUOTED))
		return;
	if ((*out = malloc(t->n + 1)) != 0) {
		memcpy(*out, t->s, t->n);
		(*out)[t->n] = 0;
		*len = t->n;
	}
}

static void sec_cb(IMAP *im, void *ud, const char *s, long n)
{
	SECCB *c = ud;
	const char *p = s + 2, *end = s + n;
	TOK t;
	(void)im;
	next_tok(&p, end, &t);		/* the sequence number */
	next_tok(&p, end, &t);		/* FETCH */
	if (t.type != T_ATOM || t.n != 5 || strncasecmp(t.s, "FETCH", 5))
		return;
	next_tok(&p, end, &t);
	if (t.type != T_LP)
		return;
	for (;;) {
		char key[48], *b;
		int i;
		next_tok(&p, end, &t);
		if (t.type != T_ATOM)
			break;
		tok_str(&t, key, sizeof(key));
		next_tok(&p, end, &t);
		if (strncasecmp(key, "BODY[", 5) || !(b = strchr(key, ']'))) {
			skip_value(&p, end, &t);
			continue;
		}
		*b = 0;
		if (!strcasecmp(key + 5, "HEADER")) {
			keep(&c->out[0], &c->len[0], &t);
			continue;
		}
		for (i = 0; i < c->n; i++)
			if (!strcmp(key + 5, c->secs[i]))
				keep(&c->out[i + 1], &c->len[i + 1], &t);
	}
}

int imap_fetch_sections(IMAP *im, unsigned long uid, const char *const *secs, int n, long cap,
			char **out, long *len)
{
	char items[600];
	SECCB c;
	int i, r;
	long o;
	o = snprintf(items, sizeof(items), "UID FETCH %lu (UID BODY.PEEK[HEADER]", uid);
	for (i = 0; i < n && o < (long)sizeof(items) - 60; i++)
		o += snprintf(items + o, sizeof(items) - o, " BODY.PEEK[%s]<0.%ld>", secs[i], cap);
	n = i;
	str_copy(items + o, ")", sizeof(items) - o);
	for (i = 0; i <= n; i++) {
		out[i] = 0;
		len[i] = 0;
	}
	c.secs = secs;
	c.n = n;
	c.out = out;
	c.len = len;
	r = run(im, 0, sec_cb, &c, "%s", items);
	if (r <= 0)
		for (i = 0; i <= n; i++) {
			free(out[i]);
			out[i] = 0;
		}
	return r;
}

/* the bytes of a literal that isn't ours, read and dropped a piece at a
   time */
static int stream_lit(IMAP *im, long lit, int (*put)(void *, const char *, long), void *ud)
{
	SBUF b;
	int going = put != 0;
	sb_init(&b);
	while (lit > 0) {
		long k = lit > 4096 ? 4096 : lit;
		sb_reset(&b);
		if (!conn_getbytes(im->c, &b, k)) {
			str_copy(im->err, im->c->err, sizeof(im->err));
			sb_free(&b);
			return -1;
		}
		if (going && !put(ud, b.s, k))
			going = 0;	/* the rest read and dropped */
		lit -= k;
	}
	sb_free(&b);
	return going || !put ? 1 : 0;
}

int imap_fetch_stream(IMAP *im, unsigned long uid, const char *sec,
		      int (*put)(void *ud, const char *s, long n), void *ud)
{
	char tag[8], want[40];
	SBUF line;
	int ok = 1, got = 0;
	snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
	snprintf(want, sizeof(want), "BODY[%s]", sec);
	if (!conn_cmd(im->c, 0, "%s UID FETCH %lu (UID BODY.PEEK[%s])", tag, uid, sec)) {
		str_copy(im->err, im->c->err, sizeof(im->err));
		return -1;
	}
	sb_init(&line);
	for (;;) {
		long n = conn_getline(im->c, &line), lit;
		const char *br;
		if (n < 0) {
			str_copy(im->err, im->c->err, sizeof(im->err));
			sb_free(&line);
			return -1;
		}
		if (n > 5 && !strncmp(line.s, tag, 5) && line.s[5] == ' ') {
			int r = !strncasecmp(line.s + 6, "OK", 2);
			if (!r)
				str_copy(im->err, line.s + 6, sizeof(im->err));
			sb_free(&line);
			return r && got ? ok : r ? 0 : 0;
		}
		/* a line ending in {n}: n bytes follow; ours when it names the section */
		if (n < 3 || line.s[n - 1] != '}' || !(br = strrchr(line.s, '{')))
			continue;
		lit = strtol(br + 1, 0, 10);
		if (lit < 0) {
			str_copy(im->err, "the server sent a damaged answer", sizeof(im->err));
			sb_free(&line);
			return -1;
		}
		if (!got && line.s[0] == '*' && str_istr(line.s, want)) {
			int r = stream_lit(im, lit, put, ud);
			if (r < 0) {
				sb_free(&line);
				return -1;
			}
			got = 1;
			ok = r;
		} else if (stream_lit(im, lit, 0, 0) < 0) {
			sb_free(&line);
			return -1;
		}
	}
}

int imap_fetch_body(IMAP *im, unsigned long uid, char **body, long *len)
{
	STEAL st;
	int r;
	memset(&st, 0, sizeof(st));
	r = run(im, 0, steal_cb, &st, "UID FETCH %lu (UID BODY.PEEK[])", uid);
	if (r <= 0) {
		free(st.out);
		st.out = 0;
	}
	*body = st.out;
	*len = st.outlen;
	return r;
}

int imap_fetch_seq(IMAP *im, const char *seqset, const char *items,
		   void (*cb)(void *, IMAPFETCH *), void *ud)
{
	FETCHCB fc;
	fc.cb = cb;
	fc.ud = ud;
	return run(im, 0, fetch_cb, &fc, "FETCH %s %s", seqset, items);
}

typedef struct {
	long *messages, *unseen;
} STATUSCB;

static void status_cb(IMAP *im, void *ud, const char *s, long n)
{
	STATUSCB *st = ud;
	const char *p;
	(void)im;
	(void)n;
	if (!str_istarts(s + 2, "STATUS "))
		return;
	if ((p = str_istr(s, "MESSAGES ")))
		*st->messages = strtol(p + 9, 0, 10);
	if ((p = str_istr(s, "UNSEEN ")))
		*st->unseen = strtol(p + 7, 0, 10);
}

int imap_status(IMAP *im, const char *mbox, long *messages, long *unseen)
{
	char q[300];
	STATUSCB st;
	st.messages = messages;
	st.unseen = unseen;
	imap_quote(q, sizeof(q), mbox);
	return run(im, 0, status_cb, &st, "STATUS %s (MESSAGES UNSEEN)", q);
}

#define BATCH 32		/* questions in flight at a time */

int imap_status_many(IMAP *im, const char *const *mboxes, int n, long *messages, long *unseen)
{
	int from, i;
	for (i = 0; i < n; i++)
		messages[i] = unseen[i] = -1;
	for (from = 0; from < n; from += BATCH) {
		int to = from + BATCH < n ? from + BATCH : n, done = from;
		unsigned short first = (unsigned short)(im->tag + 1);
		SBUF out;
		sb_init(&out);
		for (i = from; i < to; i++) {
			char q[300], line[340];
			int len;
			imap_quote(q, sizeof(q), mboxes[i]);
			len = snprintf(line, sizeof(line), "T%04u STATUS %s (MESSAGES UNSEEN)", ++im->tag, q);
			conn_log(im->c->name, " >> ", line, len);
			sb_add(&out, line, len);
			sb_adds(&out, "\r\n");
		}
		if (!out.s || !conn_write(im->c, out.s, out.len)) {
			str_copy(im->err, im->c->err, sizeof(im->err));
			sb_free(&out);
			return -1;
		}
		sb_free(&out);
		/* each answer comes before its command's completion, in order */
		while (done < to) {
			const char *s;
			if (read_response(im) < 0)
				return -1;
			s = im->resp.s;
			if (s[0] == 'T') {
				unsigned short d = (unsigned short)(strtoul(s + 1, 0, 10) - first);
				if (d < to - from)
					done = from + d + 1;
				continue;
			}
			if (s[0] == '*' && s[1] == ' ') {
				untagged(im, s);
				if (str_istarts(s + 2, "STATUS ")) {
					STATUSCB st;
					st.messages = &messages[done];
					st.unseen = &unseen[done];
					status_cb(im, &st, s, im->resp.len);
				}
			}
		}
	}
	return 1;
}

int imap_store(IMAP *im, const char *uidset, int add, unsigned short flags)
{
	char fs[120];
	flags_str(fs, flags);
	return run(im, 0, 0, 0, "UID STORE %s %cFLAGS.SILENT %s", uidset, add ? '+' : '-', fs);
}

int imap_store_seq(IMAP *im, const char *seqset, int add, unsigned short flags)
{
	char fs[120];
	flags_str(fs, flags);
	return run(im, 0, 0, 0, "STORE %s %cFLAGS.SILENT %s", seqset, add ? '+' : '-', fs);
}

int imap_copy(IMAP *im, const char *uidset, const char *dest)
{
	char q[300];
	imap_quote(q, sizeof(q), dest);
	return run(im, 0, 0, 0, "UID COPY %s %s", uidset, q);
}

int imap_expunge(IMAP *im, const char *uidset)
{
	if (imap_has(im, "UIDPLUS"))
		return run(im, 0, 0, 0, "UID EXPUNGE %s", uidset);
	return run(im, 0, 0, 0, "EXPUNGE");
}

int imap_move(IMAP *im, const char *uidset, const char *dest)
{
	char q[300];
	int r;
	if (imap_has(im, "MOVE")) {
		imap_quote(q, sizeof(q), dest);
		return run(im, 0, 0, 0, "UID MOVE %s %s", uidset, q);
	}
	r = imap_copy(im, uidset, dest);
	if (r <= 0)
		return r;
	r = imap_store(im, uidset, 1, MF_DELETED);
	if (r <= 0)
		return r;
	return imap_expunge(im, uidset);
}

int imap_append(IMAP *im, const char *mbox, unsigned short flags, const char *data, long len)
{
	char q[300], fs[120], tag[8];
	imap_quote(q, sizeof(q), mbox);
	flags_str(fs, flags);
	snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
	if (!conn_cmd(im->c, 0, "%s APPEND %s %s {%ld}", tag, q, fs, len))
		return -1;
	if (read_response(im) < 0)
		return -1;
	if (im->resp.s[0] != '+') {
		str_copy(im->err, im->resp.s, sizeof(im->err));
		return 0;
	}
	conn_log("IMAP", " >> ", "[message]", 9);
	if (!conn_write(im->c, data, len) || !conn_write(im->c, "\r\n", 2))
		return -1;
	for (;;) {
		if (read_response(im) < 0)
			return -1;
		if (!strncmp(im->resp.s, tag, 5)) {
			if (!strncasecmp(im->resp.s + 6, "OK", 2))
				return 1;
			str_copy(im->err, im->resp.s + 6, sizeof(im->err));
			return 0;
		}
		untagged(im, im->resp.s);
	}
}

/* UID SEARCH's answer: "* SEARCH 4 17 230" (several lines, or none) */
typedef struct {
	unsigned long *u;
	long n, cap;
} SEARCHCB;

static void search_line(SEARCHCB *sc, const char *s)
{
	if (!str_istarts(s + 2, "SEARCH"))
		return;
	s += 8;
	for (;;) {
		char *e;
		unsigned long v;
		while (*s == ' ')
			s++;
		if (!isdigit((u8)*s))
			return;
		v = strtoul(s, &e, 10);
		s = e;
		if (sc->n == sc->cap) {
			long cap = sc->cap ? sc->cap * 2 : 64;
			unsigned long *nu = realloc(sc->u, cap * sizeof(*nu));
			if (!nu)
				return;
			sc->u = nu;
			sc->cap = cap;
		}
		sc->u[sc->n++] = v;
	}
}

static void search_cb(IMAP *im, void *ud, const char *s, long n)
{
	(void)im;
	(void)n;
	search_line(ud, s);
}

int imap_search(IMAP *im, const char *utf8, unsigned long **uids, long *n)
{
	SEARCHCB sc;
	char q[300], tag[8];
	long len = (long)strlen(utf8);
	int r;
	memset(&sc, 0, sizeof(sc));
	*uids = 0;
	*n = 0;
	if (!has_8bit(utf8, len) && len < 200) {
		imap_quote(q, sizeof(q), utf8);
		r = run(im, 0, search_cb, &sc, "UID SEARCH TEXT %s", q);
	} else {
		/* a word not in ASCII (Hebrew): a literal, in UTF-8, as IMAP
		   asks of 8-bit text */
		snprintf(tag, sizeof(tag), "T%04u", ++im->tag);
		if (!conn_cmd(im->c, 0, "%s UID SEARCH CHARSET UTF-8 TEXT {%ld}", tag, len))
			return -1;
		if (read_response(im) < 0)
			return -1;
		if (im->resp.s[0] != '+') {
			str_copy(im->err, im->resp.s, sizeof(im->err));
			return 0;
		}
		if (!conn_write(im->c, utf8, len) || !conn_write(im->c, "\r\n", 2))
			return -1;
		for (r = -2; r == -2;) {
			const char *s;
			if (read_response(im) < 0) {
				r = -1;
				break;
			}
			s = im->resp.s;
			if (!strncmp(s, tag, 5) && s[5] == ' ') {
				r = !strncasecmp(s + 6, "OK", 2);
				if (!r)
					str_copy(im->err, s + 6, sizeof(im->err));
			} else if (s[0] == '*' && s[1] == ' ') {
				untagged(im, s);
				search_line(&sc, s);
			}
		}
	}
	if (r <= 0) {
		free(sc.u);
		return r;
	}
	*uids = sc.u;
	*n = sc.n;
	return 1;
}

int imap_create(IMAP *im, const char *mbox)
{
	char q[300];
	imap_quote(q, sizeof(q), mbox);
	return run(im, 0, 0, 0, "CREATE %s", q);
}

int imap_rename(IMAP *im, const char *from, const char *to)
{
	char q1[300], q2[300];
	imap_quote(q1, sizeof(q1), from);
	imap_quote(q2, sizeof(q2), to);
	return run(im, 0, 0, 0, "RENAME %s %s", q1, q2);
}

int imap_delete(IMAP *im, const char *mbox)
{
	char q[300];
	imap_quote(q, sizeof(q), mbox);
	return run(im, 0, 0, 0, "DELETE %s", q);
}

int imap_noop(IMAP *im)
{
	return run(im, 0, 0, 0, "NOOP");
}

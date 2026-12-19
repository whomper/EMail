/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * reader.c - the message window: headers, attachments (click one to
 * save it; double-click an invitation to add it to ECal) and the text,
 * word-wrapped to the window. Hebrew paragraphs are laid out right to
 * left; quoted lines are drawn light. Links (an HTML message's, and the
 * addresses written in the text) are drawn as links: a click opens one.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "theme.h"
#include "../src/mail.h"
#include "util.h"
#include "../src/plat.h"
#include "av.h"
#include "bidi.h"
#include "clip.h"
#include "textsel.h"
#include "filepick.h"
#include "people_ask.h"
#include "tos.h"
#include "savejob.h"
#include "viewer.h"

MSG *cur_msg;
char *cur_raw;
long cur_rawlen;
unsigned long cur_uid;

enum { L_BODY, L_HEAD, L_ATTACH, L_RULE };

typedef struct {
	const char *s;
	long n;
	short kind, attach, label, rtl;
	short quote;		/* body: the quote depth of the line it is part of */
	long link;		/* body: the first of links[] that doesn't end before it */
} LINE;

/* where the message is drawn: the main window's pane, or its own
   window while that is open (w_readwin); the pane's header keeps its
   subject either way */
static WIN *rd = &w_reader;
static void rd_also(void);

static char *head;		/* header lines, \n separated */
static char *body;		/* text with tabs expanded */
static int body_own;		/* body is a copy (else cur_msg's text, no tab in it) */
static long bodylen;
static LINE *lines;
static long nlines;
static MLINK *links;		/* on body, in its order */
static long nlinks;

static TSSEL sel;		/* the words chosen (below) */
static long sel_gen;
static void view_now(void);

static void free_layout(void)
{
	sel_gen++;
	ts_clear(&sel);
	free(lines);
	lines = 0;
	nlines = 0;
	rd->total = 0;
}

static long selection;		/* several messages selected: how many */
static int half;		/* parsed, its head and body made, not yet laid out and drawn */

/* the message shown is forgotten, not drawn: reader_show draws the next
   once it is laid out, so the pane doesn't go blank meanwhile (the owner's
   video, 20 Oct 2026: "No message selected" for the layout's time) */
/* Options > Translate: the message shown translated (its subject and text
   in place of the originals, which are kept to put back) */
static char *keep_subject, *keep_text;
static long keep_len;
static short keep_nlinks;
static int translated;

static void put_back(void)
{
	if (!translated || !cur_msg)
		return;
	free(cur_msg->subject);
	free(cur_msg->text);
	cur_msg->subject = keep_subject;
	cur_msg->text = keep_text;
	cur_msg->textlen = keep_len;
	cur_msg->nlinks = keep_nlinks;
	translated = 0;
}

static void forget(void)
{
	half = 0;
	reader_missing = 0;
	selection = 0;
	free_layout();
	put_back();
	mime_free(cur_msg);
	cur_msg = 0;
	free(cur_raw);
	cur_raw = 0;
	free(head);
	head = 0;
	if (body_own)
		free(body);
	body = 0;
	body_own = 0;
	while (nlinks > 0)
		free(links[--nlinks].url);
	free(links);
	links = 0;
	cur_uid = 0;
	rd->top = 0;
}

void reader_clear(void)
{
	int blank = !cur_msg && !selection;
	if (opt.translate)
		xlate_cancel();
	forget();
	win_title(&w_reader, "Message");
	win_info(&w_reader, "");
	win_sliders(rd);
	if (!blank)		/* "No message selected" already: not drawn again */
		win_redraw(rd, 0);
	rd_also();
}

#ifdef DRAW_TRACE
/* the test build: how long showing a message took, by its steps
   ("SHOW fetch 120 parse 40 body 10 layout 30", ms) */
static unsigned long show_t[12];
#define show_mark(k) (show_t[k] = pf_ms())
static void show_trace(void)
{
	char t[90];
	snprintf(t, sizeof(t), "SHOW fetch %ld parse %ld body %ld layout %ld lines %ld head %ld",
		 (long)(show_t[1] - show_t[0]), (long)(show_t[2] - show_t[1]),
		 (long)(show_t[3] - show_t[2]), (long)(show_t[4] - show_t[3]), nlines,
		 (long)(show_t[5] - show_t[2]));
	pf_debug(t);
	snprintf(t, sizeof(t), "BODY tabs %ld links %ld", (long)(show_t[6] - show_t[5]), (long)(show_t[3] - show_t[7]));
	pf_debug(t);
	snprintf(t, sizeof(t), "LAYOUT title %ld head %ld wrap %ld lines %ld sliders %ld",
		 (long)(show_t[8] - show_t[3]), (long)(show_t[9] - show_t[8]), (long)(show_t[10] - show_t[9]),
		 (long)(show_t[11] - show_t[10]), (long)(show_t[4] - show_t[11]));
	pf_debug(t);
}
#else
#define show_mark(k) ((void)0)
#define show_trace() ((void)0)
#endif

/* the body has a character outside ASCII: else no line of it is
   right to left, and none is looked at for Hebrew */
static int body_high;

/* a byte from 0x80 in s[0..n), four at a time */
static int any_high(const char *s, long n)
{
	typedef unsigned long __attribute__((may_alias)) ul;
	if (((long)s & 1) && n > 0) {
		if ((unsigned char)*s++ >= 0x80)
			return 1;
		n--;
	}
	for (; n >= 4; s += 4, n -= 4)
		if (*(const ul *)s & 0x80808080UL)
			return 1;
	while (n-- > 0)
		if ((unsigned char)*s++ >= 0x80)
			return 1;
	return 0;
}

/* the next line laid out: lines[] is filled through a pointer, not by
   an index (a LINE is 22 bytes: a multiplication the 68000 does in
   software) */
static LINE *add_line(const char *s, long n, short kind, short attach, short label)
{
	LINE *l = lines + nlines++;
	l->s = s;
	l->n = n;
	l->kind = kind;
	l->attach = attach;
	l->label = label;
	l->rtl = kind == L_BODY && body_high ? line_rtl(s, n) : 0;
	l->quote = 0;
	l->link = 0;
	return l;
}

/* how deep a line is quoted: the '>' at its start, spaces between them */
static short quote_depth(const char *s, long n)
{
	short d = 0;
	long k;
	for (k = 0; k < n && (s[k] == '>' || s[k] == ' '); k++)
		d += s[k] == '>';
	return d;
}

/* lay the message out for the current window width */
/* the message's lines for the pane's width, nothing drawn (work, a turn
   of its own when a message is shown: the guidelines' Speed) */
static void layout_lines(void)
{
	short width = TEXT_COLS(rd->work.w);
	long hl = head ? strlen(head) : 0, max, *br, nb, i;
	const char *p;
	free_layout();
	if (!cur_msg)
		return;
	if (width < 20)
		width = 20;
	max = bodylen / 8 + hl / 8 + cur_msg->nparts + 64;
	br = malloc(max * sizeof(long));
	lines = malloc((max + 8) * sizeof(LINE));
	if (!br || !lines) {
		free(br);
		free_layout();
		return;
	}
	/* header lines: "Label: value", wrapped with an indent */
	for (p = head; p && *p; ) {
		const char *e = strchr(p, '\n');
		long n = e ? e - p : (long)strlen(p);
		const char *colon = memchr(p, ':', n);
		short label = colon ? (short)(colon - p + 1) : 0;
		nb = wrap_text(p, n, width, br, max - nlines - 8);
		for (i = 0; i < nb; i++) {
			long s = br[i], end = i + 1 < nb ? br[i + 1] : n;
			add_line(p + s, end - s, L_HEAD, 0, i == 0 ? label : 0);
		}
		p = e ? e + 1 : p + n;
	}
	for (i = 0; i < cur_msg->nparts; i++)
		add_line(cur_msg->parts[i].name, strlen(cur_msg->parts[i].name), L_ATTACH, (short)i, 0);
	add_line("", 0, L_RULE, 0, 0);
	show_mark(9);
	nb = wrap_text(body, bodylen, width, br, max - nlines - 2);
	show_mark(10);
	body_high = any_high(body, bodylen);
	{
		short depth = 0;
		long lk = 0;
		for (i = 0; i < nb; i++) {
			long s = br[i], next = i + 1 < nb ? br[i + 1] : bodylen, end = next;
			LINE *l;
			/* a line of the text starts here, or this is the rest of
			   one wrapped: it keeps the depth (and colour) of its start */
			if (s == 0 || body[s - 1] == '\n')
				depth = body[s] == '>' || body[s] == ' ' ? quote_depth(body + s, next - s) : 0;
			while (end > s && (body[end - 1] == '\n' || body[end - 1] == ' '))
				end--;
			l = add_line(body + s, end - s, L_BODY, 0, 0);
			l->quote = depth;
			while (lk < nlinks && links[lk].at + links[lk].n <= s)
				lk++;
			l->link = lk;
		}
	}
	free(br);
	show_mark(11);
	sel_gen++;		/* new lines: a selection of the old ones is gone */
	ts_clear(&sel);
	view_now();
	rd->total = nlines;
}

static void layout(void)
{
	layout_lines();
	win_sliders(rd);
}

static void resized(WIN *w)
{
	(void)w;
	layout();
}

/* the text with its tabs as spaces; the links on it (lk, in its order)
   moved with it into to[]. One allocation and no call a character: a
   Falcon at 16 MHz took 445 ms for 6.5 KB a character at a time */
static char *expand_tabs(const char *s, long n, long *outlen, const MLINK *lk, short nl, MLINK *to)
{
	long i, o = 0, col = 0, tabs = 0;
	short a = 0, e = 0;
	const char *t;
	char *b;
	if ((t = memchr(s, '\t', n)) == 0) {
		/* most mail: the text itself, the links where they are */
		for (a = 0; a < nl; a++) {
			to[a].at = lk[a].at;
			to[a].n = lk[a].n;
		}
		*outlen = n;
		body_own = 0;
		return (char *)s;
	}
	for (i = t - s; i < n; i++)
		tabs += s[i] == '\t';
	b = malloc(n + tabs * 7 + 1);
	if (!b)
		return 0;
	body_own = 1;
	for (i = 0; i <= n; i++) {
		for (; a < nl && lk[a].at <= i; a++) {
			to[a].at = o;
			to[a].n = 0;
		}
		for (; e < a && lk[e].at + lk[e].n <= i; e++)
			to[e].n = o - to[e].at;
		if (i == n)
			break;
		if (s[i] == '\t') {
			do
				b[o++] = ' ';
			while (++col % 8);
		} else {
			b[o++] = s[i];
			col = s[i] == '\n' ? 0 : col + 1;
		}
	}
	b[o] = 0;
	*outlen = o;
	return b;
}

int reader_missing;

static int cmp_link(const void *a, const void *b)
{
	long d = ((const MLINK *)a)->at - ((const MLINK *)b)->at;
	return d < 0 ? -1 : d > 0;
}


/* body and its links: the HTML's, then the addresses written in the
   text that aren't on one of them, in the text's order */
static void make_body(void)
{
	short nh = cur_msg->nlinks, k;
	long at, n, from = 0, cap = nh + 64;
	MLINK *to = malloc(cap * sizeof(MLINK));
	nlinks = 0;
	body = expand_tabs(cur_msg->text, cur_msg->textlen, &bodylen, cur_msg->links, to ? nh : 0, to);
	show_mark(6);
	if (!to || !body) {
		free(to);
		return;
	}
	for (k = 0; k < nh; k++)
		if (to[k].n > 0 && (to[k].url = strdup(cur_msg->links[k].url)) != 0)
			to[nlinks++] = to[k];
	nh = (short)nlinks;
	show_mark(7);
	while (link_next(body, bodylen, from, &at, &n) && nlinks < MIME_MAXLINKS * 2) {
		short on = 0;
		from = at + n;
		for (k = 0; k < nh && !on; k++)
			on = at < to[k].at + to[k].n && to[k].at < at + n;
		if (on)
			continue;
		if (nlinks == cap) {
			MLINK *more = realloc(to, (cap + 64) * sizeof(MLINK));
			if (!more)
				break;
			to = more;
			cap += 64;
		}
		if ((to[nlinks].url = link_url(body + at, n)) == 0)
			break;
		to[nlinks].at = at;
		to[nlinks++].n = n;
	}
	if (nlinks > nh)
		qsort(to, nlinks, sizeof(MLINK), cmp_link);
	links = to;
}

/* the link under the mouse: its place in links[], or -1 */
static long link_at(short mx, short my)
{
	short cols = TEXT_COLS(rd->work.w), x0 = TEXT_X(rd->work.x), idx;
	long i, at, k;
	LINE *l;
	if (!cur_msg || !body || mx < x0 || my < rd->work.y)
		return -1;
	i = rd->top + (my - rd->work.y) / ch;
	if (i < 0 || i >= nlines || lines[i].kind != L_BODY)
		return -1;
	l = &lines[i];
	if ((idx = text_index(l->s, l->n, cols, TX_RIGHT, (mx - x0) / cw)) < 0)
		return -1;
	at = (l->s - body) + idx;
	for (k = l->link; k < nlinks && links[k].at <= at; k++)
		if (at < links[k].at + links[k].n)
			return k;
	return -1;
}

/* which of a body line's characters are on a link: 0 when none is */
static int line_marks(const LINE *l, char *mark)
{
	long s = l->s - body, n = l->n < BIDI_MAX ? l->n : BIDI_MAX, k, c;
	int any = 0;
	for (k = l->link; k < nlinks && links[k].at < s + n; k++) {
		long a = links[k].at > s ? links[k].at : s, e = links[k].at + links[k].n;
		if (e > s + n)
			e = s + n;
		if (!any && a < e) {
			memset(mark, 0, n);
			any = 1;
		}
		for (c = a; c < e; c++)
			mark[c - s] = 1;
	}
	return any;
}

void reader_selection(long n)
{
	reader_clear();
	selection = n;
	{
		char t[40];
		snprintf(t, sizeof(t), "%s messages", num(n));
		win_title(&w_reader, t);
	}
	win_redraw(rd, 0);
	rd_also();
}

static char *dup0(const char *s)
{
	return strdup(s ? s : "");
}

/* a message that isn't in the cache while EMail can't connect: say so in
   the reader, with what the list knows about it */
static MSG *missing_note(HDR *h, ACCOUNT *a)
{
	MSG *m = calloc(1, sizeof(MSG));
	SBUF t;
	if (!m)
		return 0;
	m->from = dup0(h->from);
	m->to = dup0(h->to);
	m->subject = dup0(h->subject);
	m->cc = dup0(0);
	m->reply_to = dup0(0);
	m->date = dup0(0);
	m->message_id = dup0(0);
	m->references = dup0(0);
	m->in_reply_to = dup0(0);
	m->list_post = dup0(0);
	sb_init(&t);
	sb_adds(&t, "This message hasn't been downloaded yet.\n\n");
	if (opt.offline)
		sb_adds(&t, "EMail is working offline: switch it off in the Options menu to read it.\n");
	else
		sb_printf(&t, "%s is not connected, so EMail shows what it has in the cache.\n"
			      "Check mail (^K, or click the account's name) to connect again.\n\n%s\n",
			  a->name, a->cuterr);
	m->textlen = t.len;
	m->text = sb_steal(&t);
	if (!m->text || !m->from || !m->subject) {
		mime_free(m);
		return 0;
	}
	return m;
}

/* ---------------- people in the header lines ----------------
 * From, To and Cc show each person by the name EContact has for them,
 * else as the address; a name's address is its tooltip (tips[]) */
typedef struct {
	long at, n;			/* the name, in head */
	char addr[PEOPLE_ADDR];
} TIP;
static TIP *tips;
static int ntips, maxtips;
static unsigned long head_date;

static void add_people(SBUF *b, const char *label, const char *list)
{
	const char *p = list;
	int first = 1;
	if (!list[0])
		return;
	sb_adds(b, label);
	while (*p) {
		char one[256], mail[PEOPLE_ADDR];
		const char *name;
		short q = 0, ang = 0, n = 0;
		while (*p == ' ' || *p == ',')
			p++;
		while (*p && (q || ang || *p != ',')) {
			if (*p == '"')
				q = !q;
			else if (!q && *p == '<')
				ang = 1;
			else if (!q && *p == '>')
				ang = 0;
			if (n < (short)sizeof(one) - 1)
				one[n++] = *p;
			p++;
		}
		one[n] = 0;
		if (!n)
			continue;
		addr_split(one, 0, 0, mail, sizeof(mail));
		if (!first)
			sb_adds(b, ", ");
		first = 0;
		if (!mail[0]) {
			sb_adds(b, one);
			continue;
		}
		name = people_name(mail);
		if (name && *name) {
			if (ntips == maxtips) {
				TIP *more = realloc(tips, (maxtips + 8) * sizeof(TIP));
				if (more) {
					tips = more;
					maxtips += 8;
				}
			}
			if (ntips < maxtips) {
				tips[ntips].at = b->len;
				tips[ntips].n = (long)strlen(name);
				str_copy(tips[ntips].addr, mail, sizeof(tips[0].addr));
				ntips++;
			}
			sb_adds(b, name);
		} else {
			sb_adds(b, mail);
		}
	}
	sb_adds(b, "\n");
}

/* the header lines of cur_msg, into head */
static void make_head(void)
{
	SBUF hb;
	free(head);
	ntips = 0;
	sb_init(&hb);
	add_people(&hb, "From: ", cur_msg->from);
	add_people(&hb, "To: ", cur_msg->to);
	add_people(&hb, "Cc: ", cur_msg->cc);
	if (head_date) {
		char d[24];
		date_str(head_date, d, sizeof(d), 1);
		sb_printf(&hb, "Date: %s\n", d);
	}
	sb_adds(&hb, "Subject: ");
	sb_adds(&hb, cur_msg->subject);
	sb_adds(&hb, "\n");
	head = sb_steal(&hb);
}

/* EContact's names came, or changed: the header lines again */
void reader_names_came(void)
{
	long top = rd->top;
	char *was = head;
	if (!cur_msg || !head)
		return;
	head = 0;
	make_head();
	if (head && !strcmp(head, was)) {
		/* no name it shows changed: nothing drawn. The lines laid out
		   point into the old text, which stays */
		free(head);
		head = was;
		return;
	}
	free(was);
	layout();
	win_scroll_to(rd, top);
	win_redraw(rd, 0);
}

/* the tooltip over a name in the header lines: its address; over a
   link: where it goes */
int reader_tip(short mx, short my, char *out, int size)
{
	long i;
	short col;
	int k;
	if (!cur_msg || !head || rd->work.w <= 0 || mx < rd->work.x || my < rd->work.y ||
	    mx >= rd->work.x + rd->work.w || my >= rd->work.y + rd->work.h)
		return 0;
	if ((i = link_at(mx, my)) >= 0) {	/* a link: where it goes */
		str_copy(out, links[i].url, size);
		return 1;
	}
	i = rd->top + (my - rd->work.y) / ch;
	if (i < 0 || i >= nlines || lines[i].kind != L_HEAD)
		return 0;
	col = (mx - TEXT_X(rd->work.x)) / cw;
	if (col < 0 || col >= lines[i].n)
		return 0;
	for (k = 0; k < ntips; k++) {
		long at = (lines[i].s - head) + col;
		if (at >= tips[k].at && at < tips[k].at + tips[k].n) {
			str_copy(out, tips[k].addr, size);
			return 1;
		}
	}
	return 0;
}


int reader_half(void)
{
	return half;
}

/* showing a message in two steps, a turn between them (list.c): read
   and parse it, then lay it out and draw it */
int reader_show_begin(HDR *h)
{
	long len;
	char *raw;
	if (!cur_folder || !h)
		return 0;
	show_mark(0);
	busy(1);
	status("Opening the message...");
	mail_err[0] = 0;
	raw = mail_fetch(cur_folder, h, &len);
	busy(0);
	show_mark(1);
	reader_missing = 0;
	if (!raw && mail_unreachable) {
		MSG *m = missing_note(h, cur_folder->acct);
		if (m) {
			forget();
			reader_missing = 1;
			cur_msg = m;
			cur_uid = h->uid;
			goto show;
		}
	}
	if (!raw) {
		status("");
		alert(1, "[1][%s][ OK ]", mail_err[0] ? mail_err : "Can't read this message.");
		return 0;
	}
	forget();
	cur_raw = raw;
	cur_rawlen = len;
	cur_uid = h->uid;
	cur_msg = mime_parse(raw, len);
	show_mark(2);
	if (!cur_msg) {
		status("");
		alert(1, "[1][Not enough memory to show|this message.][ OK ]");
		return 0;
	}
show:
	head_date = h->date;
	make_head();
	show_mark(5);
	make_body();
	show_mark(3);
	half = 1;
	return 1;
}

/* its lines laid out, nothing drawn (a turn of its own: work) */
void reader_show_layout(void)
{
	if (half != 1)
		return;
	half = 2;
	{
		/* the pane's header: kept, and drawn with the pane below, not
		   twice before it (40 ms an ST) */
		const char *info = "";
		short k, invite = 0, pics = 0;
		snprintf(w_reader.title, sizeof(w_reader.title), "%.90s",
			 cur_msg->subject[0] ? cur_msg->subject : "(no subject)");
		for (k = 0; k < cur_msg->nparts; k++) {
			invite |= mime_is_calendar(&cur_msg->parts[k]);
			pics += viewer_is_picture(&cur_msg->parts[k]);
		}
		if (invite)
			info = "double-click the invitation for ECal";
		else if (pics && pics == cur_msg->nparts)
			info = pics > 1 ? "click a picture to view it" : "click the picture to view it";
		else if (cur_msg->nparts)
			info = "click an attachment to save it";
		else if (nlinks)
			info = "click a link to open it";
		else if (cur_msg->html)
			info = "HTML shown as text";
		str_copy(w_reader.info, info, sizeof(w_reader.info));
	}
	rd->top = 0;
	show_mark(8);
	busy(1);
	layout_lines();
	busy(0);
	show_mark(4);
	show_trace();
}

/* drawn, in one stretch with what the caller draws after it (its row,
   the list's titles, the folders' counts): a redraw of 300 ms or less
   is drawn in one piece (the guidelines' Speed; decided 19 Nov 2026) */
void reader_show_draw(void)
{
	if (half != 2)
		return;
	half = 0;
#ifdef AES_PROFILE
	{
		/* the speed rig's check that a row showed what it says: the
		   message's lines and its subject (tests/hatari/speed.py) */
		char t[80];
		snprintf(t, sizeof(t), "SHOWN %ld %.40s", nlines, cur_msg && cur_msg->subject ? cur_msg->subject : "");
		pf_debug(t);
	}
#endif
	status("");
	win_sliders(rd);
	/* the pane with its header: the subject set in reader_show_layout
	   shows now, not at the next whole redraw */
	if (rd->pane)
		win_redraw_head(rd);
	else
		win_redraw(rd, 0);
	rd_also();
	if (opt.translate && !translated)
		xlate_shown();		/* Options > Translate: the whole message to the Gateway */
}

void reader_show_end(void)
{
	reader_show_layout();
	reader_show_draw();
}

/* the head, the text and the lines made again from cur_msg, and drawn */
static void remake(void)
{
	free(head);
	head = 0;
	if (body_own)
		free(body);
	body = 0;
	body_own = 0;
	while (nlinks > 0)
		free(links[--nlinks].url);
	free(links);
	links = 0;
	make_head();
	make_body();
	half = 1;
	reader_show_end();
}

int reader_translated(void)
{
	return translated;
}

/* the message shown in its translation (Atari text; subject NUL-terminated) */
void reader_translation(const char *subject, const char *text, long n)
{
	char *su, *tx;
	if (!cur_msg || reader_missing)
		return;
	su = strdup(subject);
	tx = malloc(n + 1);
	if (!su || !tx) {
		free(su);
		free(tx);
		return;
	}
	memcpy(tx, text, n);
	tx[n] = 0;
	if (translated) {
		free(cur_msg->subject);
		free(cur_msg->text);
	} else {
		keep_subject = cur_msg->subject;
		keep_text = cur_msg->text;
		keep_len = cur_msg->textlen;
		keep_nlinks = cur_msg->nlinks;
		translated = 1;
	}
	cur_msg->subject = su;
	cur_msg->text = tx;
	cur_msg->textlen = n;
	cur_msg->nlinks = 0;	/* the HTML's links were on the original */
	remake();
}

/* the message as it came again (Translate switched off) */
void reader_original(void)
{
	if (!translated)
		return;
	put_back();
	remake();
}

void reader_show(HDR *h)
{
	if (reader_show_begin(h))
		reader_show_end();
}

/* ---------------- words chosen with the mouse (common/ui/textsel.c) ----------------
   A drag over the text chooses words (a double click a word), ^C copies
   them, and the right-click on them offers Copy and "Translate..." (the owner,
   7 Nov 2026). The layout's lines are the view; a new layout is a new
   generation, and an old selection is never drawn. */
static TSVIEW view;

static short text_x0(void)
{
	return TEXT_X(rd->work.x);
}

static short text_cols(void)
{
	return TEXT_COLS(rd->work.w);
}

static const char *v_line(void *ud, long n, long *len)
{
	(void)ud;
	if (n < 0 || n >= nlines || (lines[n].kind != L_BODY && lines[n].kind != L_HEAD)) {
		*len = -1;
		return 0;
	}
	*len = lines[n].n > text_cols() ? text_cols() : lines[n].n;
	return lines[n].s;
}

/* a body line with Hebrew is drawn in visual order, right aligned: pos[i]
   is where its logical character i is drawn, in columns from x0; 0 when
   the line is drawn as it is stored */
static int vis_map(long n, short *pos)
{
	char vis[BIDI_MAX];
	unsigned char odd[BIDI_MAX];
	LINE *l = &lines[n];
	short len = (short)(l->n > text_cols() ? text_cols() : l->n), rtl, i;
	if (len > BIDI_MAX)
		len = BIDI_MAX;
	if (l->kind != L_BODY || len <= 0 || !bidi_has_rtl(l->s, len))
		return 0;
	rtl = bidi_is_rtl(l->s, len);
	bidi_visual_map(l->s, len, rtl, vis, pos, odd);
	if (rtl)
		for (i = 0; i < len; i++)
			pos[i] += text_cols() - len;
	return 1;
}

static long v_col_at(void *ud, long n, long x)
{
	short pos[BIDI_MAX], i;
	long len, c = (x - text_x0() + cw / 2) / cw;
	(void)ud;
	v_line(ud, n, &len);
	if (len < 0)
		return 0;
	if (vis_map(n, pos)) {
		/* the character drawn in that column, or the nearer end */
		long vc = (x - text_x0()) / cw;
		for (i = 0; i < len; i++)
			if (pos[i] == vc)
				return i;
		return vc < pos[0] ? 0 : len;
	}
	return c < 0 ? 0 : c > len ? len : c;
}

static long v_x_of(void *ud, long n, long col)
{
	short pos[BIDI_MAX];
	long len;
	(void)ud;
	v_line(ud, n, &len);
	if (len > 0 && col < len && vis_map(n, pos))
		return text_x0() + (long)pos[col] * cw;
	return text_x0() + col * cw;
}

static int v_runs(void *ud, long n, long c0, long c1, TSRUN *out, int max)
{
	short pos[BIDI_MAX];
	char on[BIDI_MAX];
	long len, i;
	int k = 0;
	(void)ud;
	v_line(ud, n, &len);
	if (len <= 0 || !vis_map(n, pos)) {
		out[0].x0 = text_x0() + c0 * cw;
		out[0].x1 = text_x0() + c1 * cw;
		return c1 > c0;
	}
	memset(on, 0, sizeof(on));
	for (i = c0; i < c1 && i < len; i++)
		if (pos[i] >= 0 && pos[i] < BIDI_MAX)
			on[pos[i]] = 1;
	for (i = 0; i < BIDI_MAX && k < max; i++)
		if (on[i]) {
			long j = i;
			while (j < BIDI_MAX && on[j])
				j++;
			out[k].x0 = text_x0() + i * cw;
			out[k].x1 = text_x0() + j * cw;
			k++;
			i = j;
		}
	return k;
}

static int v_wrapped(void *ud, long n)
{
	(void)ud;
	/* the rest of a line the layout broke at a space */
	return n > 0 && lines[n].kind == L_BODY && lines[n - 1].kind == L_BODY &&
	       lines[n - 1].s + lines[n - 1].n < lines[n].s && lines[n].s[-1] == ' ' &&
	       lines[n - 1].s[lines[n - 1].n] == ' ';
}

static void view_now(void)
{
	view.ud = 0;
	view.nlines = nlines;
	view.line = v_line;
	view.col_at = v_col_at;
	view.x_of = v_x_of;
	view.runs = v_runs;
	view.wrapped = v_wrapped;
	view.is_word = 0;
	ts_sync(&sel, sel_gen);
}

/* the lines whose selection changed, drawn again */
static void sel_redraw(void)
{
	long a, b;
	if (ts_dirty(&sel, &a, &b))
		win_redraw_lines(rd, a, b - a + 1);
}

/* the chosen words, if any, to the clipboard (^C); 0 if none */
int reader_copy(void)
{
	long n;
	char *t;
	view_now();
	if (!cur_msg || !ts_has(&sel, &view) || (t = ts_text(&sel, &view, &n)) == 0)
		return 0;
	main_status(clip_put(t, n) ? "Copied to the clipboard." : "Couldn't write the clipboard.");
	free(t);
	return 1;
}

static void invert(long x0, long x1, short y)
{
	short q[4];
	q[0] = (short)x0;
	q[1] = y;
	q[2] = (short)x1 - 1;
	q[3] = y + ch - 1;
	vswr_mode(vdi_h, 3);
	vsf_interior(vdi_h, 1);
	vsf_color(vdi_h, 1);
	vr_recfl(vdi_h, q);
	vswr_mode(vdi_h, 1);
	attr_forget();
}

static void draw(WIN *w, GRECT *clip)
{
	long i, rows = win_rows(w) + 1, first, last;
	short cols = TEXT_COLS(w->work.w), x0 = TEXT_X(w->work.x);
	fill(clip, 0);
	if (w != rd) {		/* the pane, while the message has its own window */
		text_at(x0, w->work.y + ch, "Shown in its own window.", 24, cols, TX_LIGHT);
		return;
	}
	if (!cur_msg && selection > 1) {
		static const char *how[] = {
			"Message menu, right-click or keys for all of them:",
			"^J unread  ^G flag  ^M move  Del delete",
			"A click without Shift or Control selects one again."
		};
		char t[60];
		short k;
		snprintf(t, sizeof(t), "%s messages selected.", num(selection));
		text_at(x0, w->work.y + ch, t, strlen(t), cols, TX_BOLD);
		for (k = 0; k < 3; k++)
			text_at(x0, w->work.y + (3 + k) * ch, how[k], strlen(how[k]), cols, 0);
		return;
	}
	if (!cur_msg) {
		text_at(x0, w->work.y + ch, "No message selected.", 20, cols, TX_LIGHT);
		return;
	}
	/* only the lines the area meets: after a scroll's copy, the new
	   line; under a closed menu, the lines it covered */
	first = clip->y > w->work.y ? w->top + (clip->y - w->work.y) / ch : w->top;
	last = w->top + (clip->y + clip->h - 1 - w->work.y) / ch;
	for (i = first; i < nlines && i < w->top + rows && i <= last; i++) {
		LINE *l = &lines[i];
		short y = w->work.y + (short)((i - w->top) * ch);
		switch (l->kind) {
		case L_HEAD:
			if (l->label) {
				short v = l->label;
				if (v < l->n && l->s[v] == ' ')
					v++;
				text_pen_at(pen[P_DIM], x0, y, l->s, l->label, cols, TX_BOLD);
				text_at(x0 + (l->label + 1) * cw, y, l->s + v, l->n - v, cols - l->label - 1,
					/* names and addresses read left to right; a
					   Hebrew subject is a Hebrew sentence */
					strncmp(l->s, "Subject:", 8) ? TX_LTR : 0);
			} else {
				text_at(x0, y, l->s, l->n, cols, TX_LTR);
			}
			break;
		case L_ATTACH: {
			/* "» name  (type, size)": the name laid out on its own,
			   so a Hebrew file name doesn't turn the line around */
			char t[80], sz[16];
			MIMEPART *p = &cur_msg->parts[l->attach];
			const char *nm = p->name;
			short pre = 0, nl;
			if (mime_is_calendar(p)) {	/* "» Invitation: its summary" */
				text_at(x0 + 2 * cw, y, "Invitation:", 11, cols - 2, TX_BOLD);
				pre = 12;
				if (p->summary)
					nm = p->summary;
			}
			nl = (short)strlen(nm);
			if (nl > cols - 4 - pre)
				nl = cols - 4 - pre;
			if (nl < 0)
				nl = 0;
			if (p->size < 1024)
				snprintf(sz, sizeof(sz), "%s bytes", num(p->size));
			else
				snprintf(sz, sizeof(sz), "%s KB", num((p->size + 512) / 1024));
			snprintf(t, sizeof(t), p->left ? "  (%s, %s, on the server)" : "  (%s, %s)", p->type, sz);
			text_at(x0, y, "\xAF", 1, cols, TX_BOLD);
			text_at(x0 + (2 + pre) * cw, y, nm, nl, nl, TX_BOLD);
			text_at(x0 + (2 + pre + nl) * cw, y, t, strlen(t), cols - 2 - pre - nl, 0);
			break;
		}
		case L_RULE:
			hline(w->work.x, w->work.x + w->work.w - 1, y + ch / 2);
			break;
		default: {
			char mark[BIDI_MAX];
			int marked = line_marks(l, mark);
			if (colour && l->quote) {
				/* quoted text by depth: blue, green, brown, as in
				   Thunderbird; a wrapped line's rest as its start */
				short d = l->quote;
				text_pen = pen[d == 1 ? P_Q1 : d == 2 ? P_Q2 : P_Q3];
				text_marked_at(x0, y, l->s, l->n, cols, TX_RIGHT, marked ? mark : 0);
				text_pen = 1;
			} else {
				text_marked_at(x0, y, l->s, l->n, cols, TX_RIGHT | (l->quote ? TX_LIGHT : 0),
					       marked ? mark : 0);
			}
		}
		}
		if (sel.on) {
			TSRUN r[8];
			int k, nr;
			if (!view.line)
				view_now();
			nr = ts_rects(&sel, &view, i, r, 8);
			for (k = 0; k < nr; k++)
				invert(r[k].x0, r[k].x1, y);
		}
	}
}

/* an 8.3 name for saving: the ASCII letters of the original, in
   lowercase (the guidelines' 6.6: a name EMail gives a file) */
static void short_name(const char *name, char *out)
{
	const char *dot = strrchr(name, '.');
	short n = 0, e = 0;
	const char *p;
	for (p = name; *p && p != dot && n < 8; p++) {
		unsigned char c = (unsigned char)*p;
		if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
			out[n++] = (char)c;
		else if (c >= 'A' && c <= 'Z')
			out[n++] = (char)(c + 32);
	}
	if (!n) {
		strcpy(out, "attach");
		n = 6;
	}
	if (dot) {
		out[n++] = '.';
		for (p = dot + 1; *p && e < 3; p++) {
			unsigned char c = (unsigned char)*p;
			if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
				out[n++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
				e++;
			}
		}
	}
	out[n] = 0;
}

/* attachment i into the file path: from the message when it is here,
   from the server, a piece at a time, when it was left there (a large
   message: decided 21 Nov 2026), with the progress strip (savejob.c);
   1 if written */
static int part_to_file(short i, const char *path)
{
	int ok;
	sj_begin(cur_msg->parts[i].size, 1);
	ok = sj_part(i, path, cur_msg->parts[i].name);
	sj_end();
	if (sj_stopped)
		status("Stopped.");
	else if (!ok)
		alert(1, "[1][%s][ OK ]", sj_err);
	return ok;
}

/* the folder last saved in and the last ones, for the session: Save the
   attachment as and Save all attachments share them */
static char save_dir[FP_PATH], save_recent[FP_RECENT][FP_PATH];

static void save_dir_init(void)
{
	if (save_dir[0])
		return;
	str_copy(save_dir, opt.workdir, sizeof(save_dir) - 2);
	if (save_dir[0] && save_dir[strlen(save_dir) - 1] != '\\')
		strcat(save_dir, "\\");
}

/* Save the attachment as: the family's file dialog (guidelines 5.12, decided
   25 Nov 2026), or the AES's selector with Settings' "Use the system file
   selector"; the folder and the last ones kept for the session. The type
   is the attachment's own extension, then All files */
static int copy_file(const char *from, const char *to);

/* attachment i, or (i -1) the file from: the picture viewer's copy of one */
static void save_as(const char *aname, short i, const char *from)
{
	static char ext[4], tname[16];
	static DL_TYPE types[2];
	static FP_SPEC spec = { "Save the attachment as", "Save", "No folder saved in yet", "EMAIL", types, 1 };
	char name[FP_LONG], full[FP_PATH + FP_LONG], *dot;
	save_dir_init();
	short_name(aname, name);
	library_name(aname);		/* the Library place proposes the long name */
	dot = strrchr(name, '.');
	spec.ntypes = 1;
	types[0].name = "All files";
	types[0].exts = "";
	if (dot && dot[1]) {
		short k;
		for (k = 0; k < 3 && dot[1 + k]; k++)
			ext[k] = (char)(dot[1 + k] >= 'a' && dot[1 + k] <= 'z' ? dot[1 + k] - 32 : dot[1 + k]);
		ext[k] = 0;
		snprintf(tname, sizeof(tname), "%s files", ext);
		types[0].name = tname;
		types[0].exts = ext;
		types[1].name = "All files";
		types[1].exts = "";
		spec.ntypes = 2;
	}
	filepick_system = opt.sysfsel;
	library_setup();		/* the Library as a place (library.c) */
	/* while it is open, the names asked of EContact still come (people_poll); a timed
	   mail check waits until it closes, as in EMail's other dialogs: a check is a job
	   with its own progress and alerts */
	if (!filepick_save(&spec, save_dir, save_recent, name, sizeof(name), full, sizeof(full), people_poll)) {
		library_exit();
		return;
	}
	if (library_path(full)) {
		/* the Library (decided 19 Dec 2026): written to a file of its own, then stored as it is */
		const char *tmp = library_temp();
		if (i >= 0 ? part_to_file(i, tmp) : copy_file(from, tmp)) {
			int r = library_store(tmp, full);
			if (r == 1)
				statusf("Saved %s.", name);
			else if (r < 0)
				status("Stopped.");
		}
		pf_remove(tmp);
		library_exit();		/* its overlay given back */
		return;
	}
	library_exit();
	if (i >= 0 ? part_to_file(i, full) : copy_file(from, full))
		statusf("Saved %s.", name);
}

void reader_save_attachment(short i)
{
	if (cur_msg && i >= 0 && i < cur_msg->nparts)
		save_as(cur_msg->parts[i].name, i, NULL);
}

/* Save all attachments into the Library (decided 19 Dec 2026): each part written to a file of its own,
   then stored under its own long name in the folder chosen ("LIB:\\Mail\\"); two of the same name in
   the message get " 2", " 3" before the extension, as a name taken would be replaced there. One bar for
   them all, as for a disk */
static void save_all_library(const char *folder)
{
	short n = cur_msg->nparts, i, j, saved = 0;
	long total = 0;
	int failed = 0;
	const char *tmp = library_temp();
	char nm[FP_LONG], other[FP_LONG], path[FP_PATH + FP_LONG];
	for (i = 0; i < n; i++)
		total += cur_msg->parts[i].size > 0 ? cur_msg->parts[i].size : 1;
	sj_begin(total, n);
	for (i = 0; i < n; i++) {
		short d = 2;
		int r;
		library_clean(cur_msg->parts[i].name, nm, sizeof(nm));
		for (j = 0; j < i; j++) {
			library_clean(cur_msg->parts[j].name, other, sizeof(other));
			if (!strcmp(nm, other)) {
				char base[FP_LONG], ext[16], *dot;
				library_clean(cur_msg->parts[i].name, base, sizeof(base));
				dot = strrchr(base, '.');
				str_copy(ext, dot && dot != base ? dot : "", sizeof(ext));
				if (dot && dot != base)
					*dot = 0;
				snprintf(nm, sizeof(nm), "%s %d%s", base, d++, ext);
				j = -1;
			}
		}
		snprintf(path, sizeof(path), "%s%s", folder, nm);
		if (!sj_part(i, tmp, nm)) {
			failed = !sj_stopped;
			break;
		}
		r = library_store(tmp, path);
		pf_remove(tmp);
		if (r != 1) {
			if (r < 0)
				sj_stopped = 1;
			else
				failed = 2;	/* (the alert has been said) */
			break;
		}
		saved++;
	}
	pf_remove(tmp);
	sj_end();
	if (failed == 1)
		alert(1, "[1][%s][ OK ]", sj_err);
	if (sj_stopped || failed)
		statusf("%s: %d of %d attachments saved.", failed ? "Not finished" : "Stopped", saved, n);
	else
		statusf("Saved %d attachments in the Library.", saved);
}

/* Save all attachments (decided 8 Dec 2026): the folder chosen once in the
   family's folder dialog (5.12, "Choose"), then every attachment under its
   own name there, one bar for them all (5.9). Two of the same name get a
   digit; a file already in the folder is asked about, Skip the default as
   EFTP's (D29). The result on the info line */
void reader_save_all(void)
{
	static FP_SPEC spec = { "Save the attachments in", FP_CHOOSE_OK, "No folder saved in yet", "EMAIL", 0, 0 };
	char folder[FP_PATH], path[FP_PATH + 16], (*names)[13];
	short n, i, j, saved = 0, skipped = 0;
	long total = 0;
	int failed = 0;
	if (!cur_msg || cur_msg->nparts < 1)
		return;
	n = cur_msg->nparts;
	save_dir_init();
	filepick_system = opt.sysfsel;
	library_setup();		/* the Library as a place (library.c) */
	if (!filepick_folder(&spec, save_dir, save_recent, folder, sizeof(folder), people_poll)) {
		library_exit();
		return;
	}
	if (library_path(folder)) {
		save_all_library(folder);
		library_exit();		/* its overlay given back */
		return;
	}
	library_exit();
	if ((names = malloc((size_t)n * sizeof(*names))) == 0) {
		alert(1, "[1][Not enough memory.][ OK ]");
		return;
	}
	for (i = 0; i < n; i++)
		total += cur_msg->parts[i].size > 0 ? cur_msg->parts[i].size : 1;
	sj_begin(total, n);
	for (i = 0; i < n; i++) {
		char *nm = names[i], *dot;
		short d = 1;
		short_name(cur_msg->parts[i].name, nm);
		/* the same name twice in the message: NAME1.EXT, NAME2.EXT... */
		for (j = 0; j < i; j++)
			if (!strcmp(names[j], nm)) {
				char base[9], ext[5];
				dot = strchr(nm, '.');
				str_copy(ext, dot ? dot : "", sizeof(ext));
				str_copy(base, nm, dot && dot - nm < 8 ? (int)(dot - nm) + 1 : 9);
				base[d < 10 ? 7 : 6] = 0;
				snprintf(nm, 13, "%s%d%s", base, d++, ext);
				j = -1;		/* and again against them all */
			}
		snprintf(path, sizeof(path), "%s%s", folder, nm);
		if (pf_exists(path)) {
			short r;
			sj_about(nm);		/* the strip names it under the question */
			r = alert(2, "[2][%s is there already.|Replace it?][Replace|Skip|Stop]", nm);
			busy(1);		/* the bee again after the alert */
			if (r == 3) {
				sj_stopped = 1;
				break;
			}
			if (r == 2) {
				skipped++;
				sj_skip(cur_msg->parts[i].size);
				continue;
			}
		}
		if (!sj_part(i, path, nm)) {
			failed = !sj_stopped;
			break;
		}
		saved++;
	}
	sj_end();
	free(names);
	if (failed)
		alert(1, "[1][%s][ OK ]", sj_err);
	if (sj_stopped || failed)
		statusf("%s: %d of %d attachments saved.", failed ? "Not finished" : "Stopped", saved, n);
	else if (skipped)
		statusf("Saved %d of %d attachments in %s (%d skipped).", saved, n, folder, skipped);
	else
		statusf("Saved %d attachments in %s.", saved, folder);
}

/* a PDF attachment written as EMail's PDF\NAME.PDF, then given to EPDF
   (main.c's open_in_epdf); the file stays for EPDF to read, the next one
   of the same name overwrites it */
static void reader_to_epdf(short i)
{
	char dir[200], path[220], name[16];
	short_name(cur_msg->parts[i].name, name);
	if (!strchr(name, '.'))
		strcat(name, ".pdf");
	path_join(dir, sizeof(dir), opt.workdir, "pdf");
	pf_mkdir(dir);
	path_join(path, sizeof(path), dir, name);
	if (part_to_file(i, path))
		open_in_epdf(path);
}

/* a click on a PDF attachment: open it in EPDF, save it, or nothing
   (decided 13 Nov 2026) */
static void reader_pdf(short i)
{
	char name[31], *p;	/* an alert line holds 30 */
	short r;
	str_copy(name, cur_msg->parts[i].name[0] ? cur_msg->parts[i].name : "The attachment", sizeof(name));
	for (p = name; *p; p++)
		if (*p == '|' || *p == '[' || *p == ']')
			*p = ' ';	/* the alert's own marks */
	/* the words decided; Cancel on the left, as in the family's dialogs (5.10) */
	r = alert(3, "[2][%s|is a PDF document.][Cancel|Save to disk|Open with EPDF]", name);
	if (r == 3)
		reader_to_epdf(i);
	else if (r == 2)
		reader_save_attachment(i);
}

#define AV_STARTED 0x4738

/* ECal's AV_STARTED for our VA_START, up to 3 s; the rest wait as in
   any modal loop (EContact's answers are read at once) */
static int ecal_answered(short id)
{
	short m[8], tenths = 30;
	AEVENT e;
	while (tenths-- > 0) {
		if (!(evnt_multi_(MU_MESAG | MU_TIMER, 0, 0, 0, 100, m, &e) & MU_MESAG))
			continue;
		if (m[0] == AV_STARTED && m[1] == id)
			return 1;
		ui_modal_message(m);
	}
	return 0;
}

/* an invitation to ECal (the guidelines, 4.1): written whole as
   INVITE.ICS in EMail's folder, closed, then named to ECal (the program
   or the accessory) with VA_START. ECal reads it, answers AV_STARTED and
   opens its New Event dialog filled from it; the next one overwrites it */
void reader_to_ecal(short i)
{
	char path[220], cmd[230];
	short id;
	if (!cur_msg || i < 0 || i >= cur_msg->nparts)
		return;
	if ((id = appl_find("ECAL    ")) < 0) {
		alert(1, "[1][ECal isn't running: open it|and try again, or save the|invitation.][ OK ]");
		return;
	}
	path_join(path, sizeof(path), opt.workdir, "invite.ics");
	if (!part_to_file(i, path))
		return;
	snprintf(cmd, sizeof(cmd), strchr(path, ' ') ? "'%s'" : "%s", path);
	av_send("ECAL", cmd);
	status(ecal_answered(id) ? "The invitation is in ECal: confirm it there"
				 : "ECal didn't answer: try again when it's free");
}

/* the press on the text: words chosen while the button is held (the pane
   scrolls when the pointer leaves it); 1 if something was chosen, 0 if it
   was a click (a link's, an attachment's) */
static int choose(WIN *w, long i, short mx, short clicks, short kstate)
{
	short x, y, b, k;
	view_now();
	if (i < 0 || i >= nlines)
		return 0;
	if (kstate & (K_LSHIFT | K_RSHIFT)) {
		ts_extend(&sel, &view, i, mx);
	} else if (!ts_press(&sel, &view, i, mx, clicks)) {
		sel_redraw();
		return 0;
	}
	sel_redraw();
	for (;;) {
		long line;
		int scroll;
		graf_mkstate(&x, &y, &b, &k);
		if (!(b & 1))
			break;
		scroll = ts_autoscroll(y, w->work.y, w->work.y + w->work.h, ch);
		if (scroll) {
			win_scroll_to(w, w->top + scroll);
			view_now();
		}
		line = w->top + (y - w->work.y) / ch;
		if (line < 0)
			line = 0;
		if (line >= nlines)
			line = nlines - 1;
		if (ts_drag(&sel, &view, line, x))
			sel_redraw();
		evnt_timer_(scroll ? 60 : 20);
	}
	ts_release(&sel);
	return ts_has(&sel, &view);
}

static void click(WIN *w, short mx, short my, short clicks, short kstate)
{
	long i = w->top + (my - w->work.y) / ch, k;
	if (w != rd) {		/* the pane: its window brought up */
		reader_window();
		return;
	}
	if (cur_msg && choose(w, i, mx, clicks, kstate))
		return;			/* words chosen */
	k = link_at(mx, my);
	if (k >= 0) {
		if (clicks == 1)		/* a double click's second opens it no more */
			open_link(links[k].url);
		return;
	}
	if (i < 0 || i >= nlines || lines[i].kind != L_ATTACH)
		return;
	if (mime_is_pdf(&cur_msg->parts[lines[i].attach])) {
		if (clicks == 1)		/* a double click's second asks no more */
			reader_pdf(lines[i].attach);
	} else if (viewer_is_picture(&cur_msg->parts[lines[i].attach])) {
		if (clicks == 1)		/* a picture: shown (decided 10 Dec 2026) */
			viewer_open(lines[i].attach);
	} else if (!mime_is_calendar(&cur_msg->parts[lines[i].attach]))
		reader_save_attachment(lines[i].attach);
	else if (clicks >= 2)			/* (a click alone opens no dialog: the second comes) */
		reader_to_ecal(lines[i].attach);
	else
		status("Double-click the invitation to add it to ECal; right-click to save it");
}

void message_menu(short mx, short my, int with_open);

/* Insert's menu at the chosen words, the first of them in sight (D17) */
static void insert_at(WIN *w, short *x, short *y)
{
	long n, rows = win_rows(w);
	TSRUN run[4];
	view_now();
	if (!cur_msg || !ts_has(&sel, &view))
		return;
	for (n = w->top; n < w->top + rows; n++)
		if (ts_rects(&sel, &view, n, run, 4) > 0) {
			*x = (short)run[0].x0;
			*y = w->work.y + (short)((n - w->top) * ch);
			return;
		}
}

static void rclick(WIN *w, short mx, short my)
{
	long i = w->top + (my - w->work.y) / ch, k = link_at(mx, my);
	if (w != rd) {
		message_menu(mx, my, 1);
		return;
	}
	view_now();
	if (cur_msg && ts_has(&sel, &view) && ts_inside(&sel, &view, i, mx)) {
		/* on the words chosen: copy them, or their translation in a box
		   (decided 7 Nov 2026: whatever Options > Translate says) */
		static const char *const lab[] = { "Copy              ^C", "Translate..." };
		short r = popup_m(mx, my, lab, 2);
		if (r >= 0 && !popup_put_back)
			win_redraw_area(&popup_area);
		if (r == 0) {
			reader_copy();
		} else if (r == 1) {
			long n;
			char *t = ts_text(&sel, &view, &n);
			if (t) {
				xlate_words(t, n);
				free(t);
			}
		}
		return;
	}
	if (k >= 0) {
		static const char *const lab[] = { "Open link", "Copy link" };
		short r = popup_m(mx, my, lab, 2);
		if (r == 0)
			open_link(links[k].url);
		else if (r == 1)
			main_status(clip_put(links[k].url, (long)strlen(links[k].url)) ? "Copied to the clipboard." :
											"Couldn't write the clipboard.");
		return;
	}
	if (i >= 0 && i < nlines && lines[i].kind == L_ATTACH) {
		/* Save all attachments last, with two or more (decided 8 Dec 2026) */
		static const char *const lab[] = { "Add to ECal", "Save attachment...", "Save all attachments..." };
		static const char *const plab[] = { "Open with EPDF", "Save attachment...", "Save all attachments..." };
		short a = lines[i].attach, inv = mime_is_calendar(&cur_msg->parts[a]);
		short r, all = cur_msg->nparts > 1;
		if (mime_is_pdf(&cur_msg->parts[a])) {	/* a PDF: Open with EPDF first, as its click offers */
			r = popup_m(mx, my, plab, 2 + all);
			if (r == 0)
				reader_to_epdf(a);
			else if (r == 1)
				reader_save_attachment(a);
			else if (r == 2)
				reader_save_all();
			return;
		}
		if (viewer_is_picture(&cur_msg->parts[a])) {	/* a picture: View... first, as its click does */
			static const char *const vlab[] = { "View...", "Save attachment...", "Save all attachments..." };
			r = popup_m(mx, my, vlab, 2 + all);
			if (r == 0)
				viewer_open(a);
			else if (r == 1)
				reader_save_attachment(a);
			else if (r == 2)
				reader_save_all();
			return;
		}
		/* an invitation: Add to ECal first, beside Save */
		r = popup_m(mx, my, inv ? lab : lab + 1, (inv ? 2 : 1) + all);
		if (r >= 0 && !inv)
			r++;
		if (r == 0)
			reader_to_ecal(a);
		else if (r == 1)
			reader_save_attachment(a);
		else if (r == 2)
			reader_save_all();
		return;
	}
	message_menu(mx, my, 0);
}

static int key(WIN *w, short kstate, short k)
{
	long rows = win_rows(w), page = rows > 1 ? rows - 1 : 1;	/* a page keeps a line (W5) */
	int sh = key_shift(kstate, k) != 0;
	if (w != rd)
		return 0;
	switch (KEY_SCAN(k)) {
	case 0x48: win_scroll_to(w, w->top - (sh ? page : 1)); return 1;
	case 0x50: win_scroll_to(w, w->top + (sh ? page : 1)); return 1;
	case 0x39: win_scroll_to(w, w->top + rows - 1); return 1;	/* space */
	case 0x0e: win_scroll_to(w, w->top - rows + 1); return 1;	/* backspace */
	case 0x47: win_scroll_to(w, sh ? w->total : 0); return 1;
	}
	return 0;
}

/* ---------------- the message's own window ---------------- */

WIN w_readwin;

/* its name: the program's, then the subject (the guidelines' window
   title: " EMail - Subject ") */
static void rw_name(void)
{
	char t[sizeof(w_readwin.title)];
	snprintf(t, sizeof(t), " EMail - %.80s ", cur_msg ? w_reader.title : "Message");
	win_title(&w_readwin, t);
}

/* the view the message isn't in, brought up to date: the pane's note
   and header, or the window's name */
static void rd_also(void)
{
	if (rd == &w_reader)
		return;
	win_redraw(&w_reader, 0);
	rw_name();
}

void reader_window(void)
{
	if (w_readwin.h > 0) {
		win_top(&w_readwin);
		return;
	}
	/* the whole screen, for reading (the owner, 3 Dec 2026) */
	w_readwin.place.x = desk_x;
	w_readwin.place.y = desk_y;
	w_readwin.place.w = desk_w;
	w_readwin.place.h = desk_h;
	w_readwin.top = 0;
	w_readwin.total = 0;
	win_open(&w_readwin);
	if (w_readwin.h <= 0)
		return;
	rd = &w_readwin;
	layout_lines();		/* at the window's width */
	rw_name();
	win_sliders(&w_readwin);
	win_redraw(&w_reader, 0);	/* the pane: its note (the window's own WM_REDRAW draws it) */
	menu_update();
	{
		/* the rigs' check: where it opened (tests/hatari/readwin_test.py) */
		char t[64];
		snprintf(t, sizeof(t), "READWIN open %d %d %d %d\n", w_readwin.work.x, w_readwin.work.y,
			 w_readwin.work.w, w_readwin.work.h);
		nf_debug(t);
	}
}

void reader_window_close(void)
{
	if (w_readwin.h <= 0)
		return;
	win_close(&w_readwin);
	rd = &w_reader;
	w_reader.top = 0;
	layout_lines();		/* back at the pane's width */
	win_sliders(&w_reader);
	if (main_h > 0)
		win_redraw(&w_reader, 0);
	menu_update();
	nf_debug("READWIN closed\n");
}

static void rw_closed(WIN *w)
{
	(void)w;
	reader_window_close();
}

void reader_init(void);
void reader_init(void)
{
	w_readwin.h = -1;
	w_readwin.line_h = ch;
	w_readwin.draw = draw;
	w_readwin.click = click;
	w_readwin.rclick = rclick;
	w_readwin.insert_at = insert_at;
	w_readwin.key = key;
	w_readwin.resized = resized;
	w_readwin.closed = rw_closed;
	strcpy(w_readwin.title, " EMail ");
	w_reader.h = -1;
	w_reader.pane = 1;
	w_reader.draw = draw;
	w_reader.click = click;
	w_reader.rclick = rclick;
	w_reader.insert_at = insert_at;
	w_reader.key = key;
	w_reader.resized = resized;
	strcpy(w_reader.title, "Message");
}

/* attachment i of the message shown into the file path, with the save's
   strip and Esc: 1 if written (viewer.c: a picture to show) */
int reader_part_to_file(short i, const char *path)
{
	return cur_msg && i >= 0 && i < cur_msg->nparts && part_to_file(i, path);
}

/* the file from into to, a piece at a time: 1 if written */
static int copy_file(const char *from, const char *to)
{
	char *buf = malloc(16384L);
	int in = pf_open(from, PF_READ), out = in >= 0 ? pf_open(to, PF_WRITE) : -1, ok = in >= 0 && out >= 0 && buf;
	long n;
	while (ok && (n = pf_read(in, buf, 16384L)) > 0)
		ok = pf_write(out, buf, n) == n;
	if (in >= 0)
		pf_close(in);
	if (out >= 0)
		pf_close(out);
	free(buf);
	if (!ok) {
		if (out >= 0)
			pf_remove(to);
		alert(1, "[1][The picture couldn't be|saved.][ OK ]");
	}
	return ok;
}

/* the picture viewer's Save to disk: its copy of the attachment, under
   the attachment's name (the same dialog and folder as Save attachment) */
void reader_save_copy(const char *aname, const char *from)
{
	save_as(aname, -1, from);
}

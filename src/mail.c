/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * mail.c - mail operations on top of the protocol clients and the store.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "plat.h"
#include "mail.h"
#include "imap.h"
#include "pop3.h"
#include "smtp.h"
#include "mime.h"
#include "compose.h"
#include "charset.h"
#include "util.h"
#include "conn.h"

char mail_err[200];
int mail_unreachable;
void (*mail_status)(const char *msg);
/* when set, a download's progress goes here (bytes so far, expected) and
   not to the info line: Save the attachments' own bar (ui/savejob.c) */
void (*mail_bytes)(long done, long total);

static void status(const char *fmt, ...)
{
	char tmp[160];
	va_list ap;
	if (!mail_status)
		return;
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	mail_status(tmp);
}

/* ---------------- progress on the status line ---------------- */

/* "Home: downloading the message  [######....] 60%  29 KB": by bytes
   against an expected size, by items (headers) against a count, or just
   the bytes so far when the size isn't known. Shown at most four times a
   second: the info line is redrawn by the AES. */
static struct {
	char label[120];
	int out;			/* counting bytes sent, not received */
	long base, total;		/* bytes */
	long items, nitems;
	unsigned long last, t0;		/* the last shown; the job's start */
	int on;
} prog;

/* a size as the family writes it (D35): "12 KB", "3.4 MB", "25 MB" */
static void size_kbmb(long n, char *out, int size)
{
	if (n < 1024L * 1024)
		snprintf(out, size, "%s KB", num((n + 512) / 1024));
	else if (n < 10L * 1024 * 1024) {
		long t = (n * 10 + 512L * 1024) / (1024L * 1024);
		snprintf(out, size, "%ld.%ld MB", t / 10, t % 10);
	} else
		snprintf(out, size, "%ld MB", (n + 512L * 1024) / (1024L * 1024));
}

/* ", 2 min left" (D35) once the job has run 3 s and a minute or more is
   left, from the time so far and the part done (permille); else "" */
static void time_left(long permille, char *out, int size)
{
	unsigned long ran = pf_ms() - prog.t0;
	out[0] = 0;
	if (ran >= 3000 && permille > 0 && permille < 1000) {
		unsigned long left = ran / (unsigned long)permille * (unsigned long)(1000 - permille);
		if (left >= 60000UL)
			snprintf(out, size, ", %lu min left", (left + 59999UL) / 60000UL);
	}
}

static long prog_bytes(void)
{
	return (prog.out ? conn_bytes_out : conn_bytes) - prog.base;
}

static void prog_show(void)
{
	char bar[16], line[200];
	long done = prog_bytes(), pct = -1, pm = -1;
	char got[24], all[24], left[24];
	short i;
	prog.last = pf_ms();
	if (mail_bytes) {
		mail_bytes(done, prog.total);
		return;
	}
	if (prog.nitems > 0)
		pm = prog.items * 1000 / prog.nitems;
	else if (prog.total > 0)
		pm = done / (prog.total / 1000 + 1);
	if (pm > 1000)
		pm = 1000;
	if (pm >= 0)
		pct = pm / 10;
	size_kbmb(done, got, sizeof(got));
	if (pct < 0) {
		snprintf(line, sizeof(line), "%s  %s", prog.label, got);
	} else {
		for (i = 0; i < 10; i++)
			bar[i] = i < pct / 10 ? '#' : '.';
		bar[10] = 0;
		time_left(pm, left, sizeof(left));
		if (prog.nitems > 0) {
			snprintf(line, sizeof(line), "%s %s of %s  [%s] %ld%%%s", prog.label,
				 num(prog.items), num(prog.nitems), bar, pct, left);
		} else {
			/* D35: "45%", "12 KB of 3.4 MB", "2 min left" */
			size_kbmb(prog.total, all, sizeof(all));
			snprintf(line, sizeof(line), "%s  [%s] %ld%%  %s of %s%s", prog.label, bar, pct, got, all, left);
		}
	}
	if (mail_status)
		mail_status(line);
}

static void prog_tick(void)
{
	if (pf_ms() - prog.last >= 250)
		prog_show();
}

/* start showing progress; total: expected bytes (0 unknown), nitems: a
   count of things to come (0: count bytes) */
static void prog_start(int out, long total, long nitems, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(prog.label, sizeof(prog.label), fmt, ap);
	va_end(ap);
	prog.out = out;
	prog.base = out ? conn_bytes_out : conn_bytes;
	prog.total = total;
	prog.items = 0;
	prog.nitems = nitems;
	prog.t0 = pf_ms();
	prog.on = 1;
	conn_tick = prog_tick;
	prog_show();
}

static void prog_item(void)
{
	if (!prog.on)
		return;
	prog.items++;
	if (prog.items == prog.nitems || pf_ms() - prog.last >= 250)
		prog_show();
}

static void prog_end(void)
{
	prog.on = 0;
	conn_tick = 0;
	status("");			/* done: the line never says it still works */
}

static int offline(void)
{
	if (opt.offline) {
		str_copy(mail_err, "EMail is working offline (Options menu).", sizeof(mail_err));
		mail_unreachable = 1;
		return 1;
	}
	return 0;
}

/* how long something took, for the protocol log: where the time goes */
static void timing(unsigned long t0, long b0, const char *fmt, ...)
{
	char what[120], line[180];
	unsigned long ms = pf_ms() - t0;
	long kb = (conn_bytes - b0 + 512) / 1024;
	va_list ap;
	if (!conn_logfile[0])
		return;
	va_start(ap, fmt);
	vsnprintf(what, sizeof(what), fmt, ap);
	va_end(ap);
	snprintf(line, sizeof(line), "%s: %ld KB in %lu.%02lu s", what, kb, ms / 1000, ms % 1000 / 10);
	conn_log("IMAP", " -- ", line, (long)strlen(line));
}

/* The folder lists are saved once a job: the steps of a check (the
 * list, the inbox, the other folders' counts, the Outbox) only mark
 * them changed, and the outermost mail_* call saves them at its end
 * (guidelines 6.5) */
static int job_depth;

static void job_in(void)
{
	if (job_depth++ == 0)
		conn_log_hold(1);	/* the log's milestones go with the buffer */
}

static int job_out(int r)
{
	short i;
	if (--job_depth == 0) {
		for (i = 0; i < naccts; i++)
			folders_flush(accts[i]);
		conn_log_hold(0);
	}
	return r;
}

/* ---------------- IMAP session ---------------- */

void mail_disconnect(ACCOUNT *a)
{
	if (a->im) {
		imap_logout(a->im);
		a->im = 0;
	}
}

void mail_disconnect_all(void)
{
	short i;
	for (i = 0; i < naccts; i++)
		mail_disconnect(accts[i]);
}

/* after a failed command: drop the connection if it died */
static int imap_failed(ACCOUNT *a, int r)
{
	if (r < 0) {
		snprintf(mail_err, sizeof(mail_err), "%s: %s", a->name, a->im ? a->im->err : "connection lost");
		if (a->im)
			a->im->c->dead = 1;	/* gone: no LOGOUT into it */
		mail_disconnect(a);
	} else if (a->im) {
		snprintf(mail_err, sizeof(mail_err), "%s: %s", a->name, a->im->err);
	}
	return 0;
}

int mail_connect(ACCOUNT *a)
{
	mail_unreachable = 0;
	if (a->pop)
		return 1;
	if (offline())
		return 0;
	if (a->im) {
		/* reuse a connection used in the last few minutes; ask an older
		   one whether it is still there. Gateways, routers and providers
		   drop idle connections without a word, so the answer gets 10
		   seconds, not the usual minute: a live one replies at once, and
		   a slow one taken for dead costs a reconnect, not an error */
		int alive = pf_ms() - a->im_used < 120000UL;
		if (!alive) {
			long keep = a->im->c->timeout_ms;
			a->im->c->timeout_ms = 10000;
			alive = imap_noop(a->im) > 0;
			if (a->im)
				a->im->c->timeout_ms = keep;
			if (!alive && a->im) {
				conn_log("IMAP", " -- ", "the idle connection was dropped: connecting again", 50);
				a->im->c->dead = 1;
			}
		}
		if (alive) {
			a->im_used = pf_ms();
			return 1;
		}
		mail_disconnect(a);
	}
	if (a->cut) {
		/* don't try again on every click: Check mail does */
		snprintf(mail_err, sizeof(mail_err), "%s is not connected: %s", a->name, a->cuterr);
		mail_unreachable = 1;
		return 0;
	}
	status(acct_sec(a, 0) ? "%s: connecting securely to %s..." : "%s: connecting to %s...",
	       a->name, acct_host(a, 0));
	a->im = imap_login(acct_host(a, 0), acct_port(a, 0), acct_sec(a, 0), acct_user(a, 0), acct_pass(a, 0),
			   mail_err, sizeof(mail_err));
	if (!a->im) {
		a->cut = 1;
		str_copy(a->cuterr, mail_err, sizeof(a->cuterr));
		mail_unreachable = 1;
		status("%s: not connected, working from the cache", a->name);
		return 0;
	}
	a->cut = 0;
	a->im_used = pf_ms();
	status("");			/* connected: "connecting to..." is over */
	return 1;
}

static int select_folder(ACCOUNT *a, FINFO *fi)
{
	int r;
	if (!mail_connect(a))
		return 0;
	if (!strcmp(a->im->selected, fi->server))
		return 1;
	r = imap_select(a->im, fi->server, 0);
	if (r <= 0)
		return imap_failed(a, r);
	return 1;
}

/* "1:4,7,9:12" for up to max uids starting at list[*pos] */
static void uidset(const unsigned long *list, long n, long *pos, char *out, int size, int max)
{
	long i = *pos, cnt = 0;
	int o = 0;
	out[0] = 0;
	while (i < n && cnt < max && o < size - 24) {
		long j = i;
		while (j + 1 < n && list[j + 1] == list[j] + 1 && cnt + (j - i) + 1 < max)
			j++;
		if (o)
			out[o++] = ',';
		if (j > i)
			o += snprintf(out + o, size - o, "%lu:%lu", list[i], list[j]);
		else
			o += snprintf(out + o, size - o, "%lu", list[i]);
		cnt += j - i + 1;
		i = j + 1;
	}
	*pos = i;
}

/* ---------------- folders ---------------- */

typedef struct {
	ACCOUNT *a;
	char seen[MAXFOLDER];
} LISTCTX;

static void list_cb(void *ud, const char *name, char delim, int role, int noselect)
{
	LISTCTX *l = ud;
	FINFO *f = folder_find(l->a, name);
	if (!f || !f->local) {
		f = folder_add(l->a, name, delim, (short)role, (short)noselect, 0);
		if (f)
			l->seen[f - l->a->folders] = 1;
	}
}

static int refresh_folders(ACCOUNT *a)
{
	LISTCTX l;
	short i;
	int r;
	unsigned long t0;
	long b0;
	if (a->pop)
		return 1;
	if (!mail_connect(a))
		return 0;
	t0 = pf_ms();
	b0 = conn_bytes;
	prog_start(0, 0, 0, "%s: reading the folder list", a->name);
	memset(&l, 0, sizeof(l));
	l.a = a;
	for (i = 0; i < a->nfolders; i++)
		if (a->folders[i].local)
			l.seen[i] = 1;
	r = imap_list(a->im, list_cb, &l);
	prog_end();
	if (r <= 0)
		return imap_failed(a, r);
	/* drop folders that are gone from the server */
	for (i = a->nfolders - 1; i >= 0; i--) {
		if (!l.seen[i]) {
			short j;
			for (j = i; j < a->nfolders - 1; j++) {
				a->folders[j] = a->folders[j + 1];
				l.seen[j] = l.seen[j + 1];
			}
			a->nfolders--;
		}
	}
	folders_touch(a);
	timing(t0, b0, "folder list, %d folders", a->nfolders);
	a->listed = 1;
	status("%s: %d folders", a->name, a->nfolders);
	return 1;
}

int mail_refresh_folders(ACCOUNT *a)
{
	int r;
	job_in();
	r = refresh_folders(a);
	return job_out(r);
}

/* ---------------- IMAP mirror ---------------- */

typedef struct {
	unsigned long *uid;
	unsigned short *flags;
	long n, cap;
} UIDLIST;

static void uidflags_cb(void *ud, IMAPFETCH *f)
{
	UIDLIST *u = ud;
	if (u->n == u->cap) {
		long cap = u->cap ? u->cap * 2 : 256;
		unsigned long *nu = realloc(u->uid, cap * sizeof(unsigned long));
		unsigned short *nf;
		if (!nu)
			return;
		u->uid = nu;
		nf = realloc(u->flags, cap * sizeof(unsigned short));
		if (!nf)
			return;
		u->flags = nf;
		u->cap = cap;
	}
	u->uid[u->n] = f->uid;
	u->flags[u->n++] = f->flags;
	prog_item();
}

/* sort the (uid, flags) pairs by uid */
static void qsort_pairs(UIDLIST *u)
{
	long i, j;
	for (i = 1; i < u->n; i++) {		/* nearly always sorted already */
		unsigned long uu = u->uid[i];
		unsigned short ff = u->flags[i];
		for (j = i; j > 0 && u->uid[j - 1] > uu; j--) {
			u->uid[j] = u->uid[j - 1];
			u->flags[j] = u->flags[j - 1];
		}
		u->uid[j] = uu;
		u->flags[j] = ff;
	}
}

static long find_uid(UIDLIST *u, unsigned long uid)
{
	long lo = 0, hi = u->n - 1;
	while (lo <= hi) {
		long mid = (lo + hi) / 2;
		if (u->uid[mid] == uid)
			return mid;
		if (u->uid[mid] < uid)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return -1;
}

typedef struct {
	FOLDER *f;
	long added, unseen;
} HDRCTX;

static void header_cb(void *ud, IMAPFETCH *im)
{
	HDRCTX *c = ud;
	HDR *h = fold_add(c->f, im->uid);
	if (!h)
		return;
	h->flags = im->flags;
	h->size = im->size;
	if (im->hdr)
		hdr_from_raw(h, im->hdr, im->hdrlen);
	else
		hdr_set(h, "", "", "");
	if (!h->date && im->internaldate[0])
		h->date = mime_date(im->internaldate);
	c->added++;
	if (!(h->flags & MF_SEEN))
		c->unseen++;
	prog_item();
}

/* Mirror the newest f->window messages of a folder (opt.page to start
 * with, more with mail_load_more): their flags, and the headers of the
 * ones we don't have yet. Older messages stay on the server only, so a
 * Sent folder with 8000 messages costs no more than one with 100. */
static long flags_pushed;

static int sync_window(ACCOUNT *a, FINFO *fi, FOLDER *f, long *newmsgs)
{
	UIDLIST u;
	HDRCTX hc;
	long i, j, pos, first, n;
	unsigned long *want;
	char range[40];
	int r;
	unsigned long t0 = pf_ms();
	long b0 = conn_bytes;

	status("%s: opening %s...", a->name, fi->disp);
	r = imap_select(a->im, fi->server, 0);
	if (r <= 0)
		return imap_failed(a, r);
	if (f->uidvalidity != a->im->uidvalidity) {
		/* the server renumbered the folder: start over */
		fold_clear(f);
		f->uidvalidity = a->im->uidvalidity;
		f->dirty = 1;
	}
	n = (long)a->im->exists;
	f->exists = n;
	f->uidnext = a->im->uidnext;
	f->dirty = 1;
	if (f->window < opt.page)
		f->window = opt.page;
	if (n == 0) {
		fold_clear(f);
		return 1;
	}

	/* UIDs and flags of the newest `window` messages */
	first = n > f->window ? n - f->window + 1 : 1;
	snprintf(range, sizeof(range), "%ld:%ld", first, n);
	memset(&u, 0, sizeof(u));
	prog_start(0, 0, n - first + 1, "%s: checking %s -", a->name, fi->disp);
	r = imap_fetch_seq(a->im, range, "(UID FLAGS)", uidflags_cb, &u);
	prog_end();
	if (r <= 0) {
		free(u.uid);
		free(u.flags);
		return imap_failed(a, r);
	}
	qsort_pairs(&u);

	/* read and flagged changes made while not connected go to the server
	   first, or the server's flags would undo them */
	for (i = 0; i < f->n && r > 0; i++) {
		HDR *h = &f->h[i];
		long k;
		unsigned short d, bit;
		if (!(h->flags & MF_FLAGSYNC) || (k = find_uid(&u, h->uid)) < 0)
			continue;
		d = (h->flags ^ u.flags[k]) & (MF_SEEN | MF_FLAGGED | MF_ANSWERED);
		for (bit = 1; bit && r > 0; bit <<= 1)
			if (d & bit) {
				char set[16];
				snprintf(set, sizeof(set), "%lu", h->uid);
				r = imap_store(a->im, set, (h->flags & bit) != 0, bit);
			}
		if (r > 0) {
			u.flags[k] = (u.flags[k] & ~d) | (h->flags & d);
			flags_pushed++;
		}
	}
	if (r <= 0) {
		free(u.uid);
		free(u.flags);
		return imap_failed(a, r);
	}

	/* drop what was expunged or fell out of the window; update flags */
	for (i = f->n - 1; i >= 0; i--) {
		HDR *h = &f->h[i];
		long k = find_uid(&u, h->uid);
		if (k < 0) {
			fold_remove(f, h->uid);
		} else {
			unsigned short nf = u.flags[k] | (h->flags & (MF_ATTACH | MF_CACHED));
			if (nf != h->flags) {
				h->flags = nf;
				f->dirty = 1;
			}
		}
	}

	/* headers of the ones we don't have */
	want = malloc((u.n + 1) * sizeof(unsigned long));
	j = 0;
	if (want)
		for (i = 0; i < u.n; i++)
			if (!fold_get(f, u.uid[i]))
				want[j++] = u.uid[i];
	hc.f = f;
	hc.added = hc.unseen = 0;
	r = 1;
	if (j)
		prog_start(0, 0, j, "%s: %s - headers", a->name, fi->disp);
	for (pos = 0; pos < j && r > 0; ) {
		char set[700];
		uidset(want, j, &pos, set, sizeof(set), 50);
		r = imap_fetch(a->im, set,
			       "(UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE CONTENT-TYPE)])",
			       header_cb, &hc);
	}
	prog_end();
	if (newmsgs)
		*newmsgs = hc.unseen;
	if (r > 0)
		timing(t0, b0, "%s: %ld flags, %ld new headers", fi->disp, u.n, j);
	free(want);
	free(u.uid);
	free(u.flags);
	if (r <= 0)
		return imap_failed(a, r);
	return 1;
}

static int sync_folder(ACCOUNT *a, FINFO *fi, long *newmsgs)
{
	FOLDER *f;
	long messages = -1, unseen = -1;
	int ok;

	if (newmsgs)
		*newmsgs = 0;
	if (fi->local || fi->noselect)
		return 1;
	if (!mail_connect(a))
		return 0;
	/* the folder's real counts, cheaply */
	if (imap_status(a->im, fi->server, &messages, &unseen) < 0)
		return imap_failed(a, -1);
	f = fold_open(a, fi);
	if (!f) {
		str_copy(mail_err, "out of memory", sizeof(mail_err));
		return 0;
	}
	flags_pushed = 0;
	ok = sync_window(a, fi, f, newmsgs);
	if (ok && flags_pushed)		/* the counts changed with them */
		imap_status(a->im, fi->server, &messages, &unseen);
	if (ok) {
		/* STATUS can be stale for the folder the session has selected
		   (RFC 3501, 6.3.10): SELECT's EXISTS is the server's now, and a
		   folder mirrored whole has its unread count in the flags */
		messages = f->exists;
		if (f->n >= f->exists) {
			long k;
			unseen = 0;
			for (k = 0; k < f->n; k++)
				if (!(f->h[k].flags & MF_SEEN))
					unseen++;
		}
	}
	if (ok)
		fi->synced = pf_ms() | 1;
	/* the folder list is written when its counts changed */
	if ((messages >= 0 && messages != fi->total) || (unseen >= 0 && unseen != fi->unread))
		folders_touch(a);
	if (messages >= 0)
		fi->total = messages;
	if (unseen >= 0)
		fi->unread = unseen;
	fold_close(f);
	if (ok)
		status("");
	return ok;
}

int mail_sync_folder(ACCOUNT *a, FINFO *fi, long *newmsgs)
{
	int r;
	job_in();
	r = sync_folder(a, fi, newmsgs);
	return job_out(r);
}

static int load_more(ACCOUNT *a, FINFO *fi, long *added)
{
	FOLDER *f;
	long before;
	int ok;
	if (added)
		*added = 0;
	if (fi->local || !mail_connect(a))
		return 0;
	f = fold_open(a, fi);
	if (!f)
		return 0;
	before = f->n;
	if (f->window != MIRROR_ALL)
		f->window = (f->window > f->n ? f->n : f->window) + opt.page;
	ok = sync_window(a, fi, f, 0);
	if (added)
		*added = f->n - before;
	fold_close(f);
	if (ok)
		status("");
	return ok;
}

int mail_load_more(ACCOUNT *a, FINFO *fi, long *added)
{
	int r;
	job_in();
	r = load_more(a, fi, added);
	return job_out(r);
}

/* ---------------- Search server ---------------- */

static int cmp_ulong(const void *x, const void *y)
{
	unsigned long a = *(const unsigned long *)x, b = *(const unsigned long *)y;
	return a < b ? -1 : a > b;
}

static int search(ACCOUNT *a, FINFO *fi, const char *atari, long max, unsigned long **uids, long *n)
{
	FOLDER *f;
	unsigned long *u = 0, *want;
	char *utf;
	long ul, cnt = 0, i, j, pos;
	HDRCTX hc;
	int r, renumbered = 0;
	if (fi->local || a->pop || !mail_connect(a))
		return 0;
	utf = atari_to_utf8(atari, (long)strlen(atari), &ul);
	if (!utf) {
		str_copy(mail_err, "Not enough memory to search.", sizeof(mail_err));
		return 0;
	}
	status("%s: searching %s on the server...", a->name, fi->disp);
	r = imap_select(a->im, fi->server, 0);
	if (r > 0 && a->im->uidvalidity) {
		f = fold_open(a, fi);
		if (f && f->uidvalidity && f->uidvalidity != a->im->uidvalidity) {
			/* renumbered on the server: the mirror is the next check's */
			snprintf(mail_err, sizeof(mail_err), "%s changed on the server.|Check mail, then search again.",
				 fi->disp);
			renumbered = 1;
			r = 0;
		}
		if (f)
			fold_close(f);
	}
	if (r > 0)
		r = imap_search(a->im, utf, &u, &cnt);
	free(utf);
	if (r <= 0) {
		free(u);
		return renumbered ? 0 : imap_failed(a, r);
	}
	/* the newest max: the UIDs grow as messages come */
	qsort(u, cnt, sizeof(*u), cmp_ulong);
	if (cnt > max) {
		memmove(u, u + cnt - max, max * sizeof(*u));
		cnt = max;
	}
	/* the headers of those not mirrored, as a check fetches them */
	f = cnt ? fold_open(a, fi) : 0;
	if (f) {
		want = malloc(cnt * sizeof(*want));
		j = 0;
		if (want)
			for (i = 0; i < cnt; i++)
				if (!fold_get(f, u[i]))
					want[j++] = u[i];
		hc.f = f;
		hc.added = hc.unseen = 0;
		if (j)
			prog_start(0, 0, j, "%s: %s - headers", a->name, fi->disp);
		for (pos = 0; pos < j && r > 0;) {
			char set[700];
			uidset(want, j, &pos, set, sizeof(set), 50);
			r = imap_fetch(a->im, set,
				       "(UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE CONTENT-TYPE)])",
				       header_cb, &hc);
		}
		if (j)
			prog_end();
		free(want);
		fold_close(f);
		if (r <= 0) {
			free(u);
			return imap_failed(a, r);
		}
	}
	status("");
	*uids = u;
	*n = cnt;
	return 1;
}

int mail_search(ACCOUNT *a, FINFO *fi, const char *atari, long max, unsigned long **uids, long *n)
{
	*uids = 0;
	*n = 0;
	job_in();
	return job_out(search(a, fi, atari, max, uids, n));
}

/* ---------------- POP3 ---------------- */

typedef struct {
	ACCOUNT *a;
	POP3 *p;
	FOLDER *f;
	char *known;		/* UIDL.DAT contents */
	SBUF keep;		/* new UIDL.DAT */
	long got, fail, total, done;
	long skipped;		/* too large even for their start: left, the rest went on */
} POPCTX;

#define LEFT_BND "=_EMail_left_="
static void add_header(SBUF *b, const char *h, long n);
static int body_field(const char *s, long n);

/* a large POP3 message's start (TOP) made into one EMail keeps: its
   header without its body's type, a multipart/mixed of a note and the
   start as it came, under its own Content-Type (an unended multipart:
   mime.c takes its last part as far as it goes) */
static void pop_partial(SBUF *m, long size)
{
	long hl = mime_header_len(m->s, m->len), i = 0;
	SBUF b;
	int keep = 0;
	sb_init(&b);
	add_header(&b, m->s, hl);
	sb_adds(&b, "Content-Type: multipart/mixed; boundary=\"" LEFT_BND "\"\r\n\r\n--" LEFT_BND
		"\r\nContent-Type: text/plain; charset=\"us-ascii\"\r\n\r\n");
	sb_printf(&b, "[This message is %ld KB, more than the %d KB set in Settings: only its start was downloaded. All of it stays on the server.]\r\n",
		  (size + 1023) / 1024, opt.bigkb);
	sb_adds(&b, "--" LEFT_BND "\r\n");
	/* the part: the message's own Content-Type and encoding lines */
	while (i < hl) {
		long e = i;
		while (e < hl && m->s[e] != '\n')
			e++;
		if (e < hl)
			e++;
		if (m->s[i] == '\r' || m->s[i] == '\n')
			break;
		if (m->s[i] != ' ' && m->s[i] != '\t')
			keep = body_field(m->s + i, e - i);
		if (keep)
			sb_add(&b, m->s + i, e - i);
		i = e;
	}
	sb_adds(&b, "\r\n");
	if (hl < m->len)
		sb_add(&b, m->s + hl, m->len - hl);
	sb_free(m);
	*m = b;
}

static void pop_cb(void *ud, long num, const char *uid, long size)
{
	POPCTX *c = ud;
	char key[100];
	SBUF msg;
	HDR *h;
	int r, big;
	snprintf(key, sizeof(key), "\n%s\n", uid);
	if (c->known && strstr(c->known, key)) {
		/* already downloaded */
		sb_adds(&c->keep, uid);
		sb_adds(&c->keep, "\n");
		return;
	}
	if (c->fail)
		return;
	sb_init(&msg);
	/* larger than Settings' limit, or than the memory there is: its
	   header and the start of its text, the message left on the server
	   (decided 21 Nov 2026; until 2.25 the memory error ended the check) */
	big = size > mail_big_limit() || (size > 4096 && !sb_reserve(&msg, size + 1024));
	/* the progress line counts what is fetched: a big message's start, not
	   all of it ("3.3 MB, 10 min left" for the 500 KB that came, 21 Dec 2026) */
	prog_start(0, big && size > mail_big_limit() ? mail_big_limit() : size, 0,
		   "%s: downloading message %ld", c->a->name, c->got + 1);
	if (big) {
		int cut = 0;
		sb_free(&msg);
		/* TOP's lines: the limit over 76, the longest line of an attachment
		   (base64), so the server sends about the limit and no more; a
		   message of text lines comes as far as its lines go */
		r = pop3_top(c->p, num, mail_big_limit() / 76, mail_big_limit(), &msg, &cut);
		if (r > 0)
			pop_partial(&msg, size);
	} else {
		r = pop3_retr(c->p, num, &msg);
	}
	prog_end();
	if (r <= 0 || !msg.s) {
		if (r > 0)	/* no memory even for its start: skipped, the rest go on */
			c->skipped++;
		else
			c->fail = 1;
		sb_free(&msg);
		return;
	}
	h = fold_add(c->f, c->f->uidnext);
	if (h) {
		msg_save(c->f, c->f->uidnext, msg.s, msg.len);
		hdr_from_raw(h, msg.s, msg.len);
		h->size = big ? size : msg.len;
		h->flags |= MF_CACHED;
		c->f->uidnext++;
		c->got++;
		if (c->a->leave || big) {	/* a large one stays on the server, all of it */
			sb_adds(&c->keep, uid);
			sb_adds(&c->keep, "\n");
		} else {
			pop3_dele(c->p, num);
		}
	}
	sb_free(&msg);
}

static int pop_check(ACCOUNT *a, long *newmsgs)
{
	POPCTX c;
	FINFO *inbox = folder_role(a, FR_INBOX);
	char path[220];
	unsigned long first = 0;
	int r, disk = 1;
	if (!inbox)
		inbox = folder_add(a, "Inbox", 0, FR_INBOX, 0, 1);
	if (offline())
		return 0;
	memset(&c, 0, sizeof(c));
	c.a = a;
	status(acct_sec(a, 0) ? "%s: connecting securely to %s..." : "%s: connecting to %s...",
	       a->name, acct_host(a, 0));
	c.p = pop3_login(acct_host(a, 0), acct_port(a, 0), acct_sec(a, 0), acct_user(a, 0), acct_pass(a, 0),
			 mail_err, sizeof(mail_err));
	if (!c.p)
		return 0;
	c.f = fold_open(a, inbox);
	if (c.f) {
		c.f->bulk = 1;		/* gathered: on disk once, before QUIT */
		first = c.f->uidnext;
	}
	path_join(path, sizeof(path), a->dir, "uidl.dat");
	{
		char *k = pf_load(path, 0);
		SBUF kb;
		sb_init(&kb);
		sb_adds(&kb, "\n");
		if (k) {
			sb_adds(&kb, k);
			free(k);
		}
		sb_adds(&kb, "\n");
		c.known = sb_steal(&kb);
	}
	sb_init(&c.keep);
	r = pop3_list(c.p, pop_cb, &c);
	if (r <= 0 || c.fail)
		snprintf(mail_err, sizeof(mail_err), "%s: %s", a->name, c.p->err);
	/* the messages on disk before QUIT deletes them on the server; if
	   they can't be written, no QUIT: the server keeps them */
	if (c.f) {
		c.f->bulk = 0;
		if (c.got && pack_flush(c.f) != 0) {
			unsigned long u;
			disk = 0;
			conn_close(c.p->c);
			c.p->c = 0;
			for (u = first; u < c.f->uidnext; u++)
				fold_remove(c.f, u);
			c.f->uidnext = first;
			c.got = 0;
			str_copy(mail_err, "Can't write the new mail to disk (disk full?): it stays on the server",
				 sizeof(mail_err));
		}
	}
	pop3_quit(c.p);
	if (disk)
		pf_save(path, c.keep.s ? c.keep.s : "", c.keep.len);
	sb_free(&c.keep);
	free(c.known);
	fold_close(c.f);
	folders_touch(a);
	if (newmsgs)
		*newmsgs = c.got;
	return r > 0 && !c.fail && disk;
}

long mail_new_other;
char mail_new_where[64];
short mail_new_folders;

/* every other folder on each check: its counts only (STATUS, all asked
   at once so it is one wait); the list itself loads when opened. New
   unread mail outside Trash, Sent and Drafts counts as new. */
static int check_counts(ACCOUNT *a, long *newmsgs)
{
	const char *names[MAXFOLDER];
	short which[MAXFOLDER], k;
	int n = 0;
	long messages[MAXFOLDER], unseen[MAXFOLDER];
	unsigned long t0 = pf_ms();
	long b0 = conn_bytes;
	for (k = 0; k < a->nfolders; k++) {
		FINFO *fi = &a->folders[k];
		if (fi->local || fi->noselect || fi->role == FR_INBOX)
			continue;
		which[n] = k;
		names[n++] = fi->server;
	}
	if (!n)
		return 1;
	status("%s: counting mail in %d folders...", a->name, n);
	if (imap_status_many(a->im, names, n, messages, unseen) < 0)
		return imap_failed(a, -1);
	for (k = 0; k < n; k++) {
		FINFO *fi = &a->folders[which[k]];
		short r = fi->role;
		if (r != FR_TRASH && r != FR_SENT && r != FR_DRAFTS && fi->unread >= 0 &&
		    unseen[k] > fi->unread) {
			long more = unseen[k] - fi->unread;
			mail_new_other += more;
			if (newmsgs)
				*newmsgs += more;
			if (!mail_new_folders++)
				str_copy(mail_new_where, fi->disp, sizeof(mail_new_where));
		}
		if (messages[k] >= 0 && messages[k] != fi->total)
			fi->synced = 0;		/* changed: opening it fetches again */
		if ((messages[k] >= 0 && messages[k] != fi->total) || (unseen[k] >= 0 && unseen[k] != fi->unread))
			folders_touch(a);
		if (messages[k] >= 0)
			fi->total = messages[k];
		if (unseen[k] >= 0)
			fi->unread = unseen[k];
	}
	timing(t0, b0, "counts of %d folders", n);
	return 1;
}

static int check(ACCOUNT *a, long *newmsgs)
{
	int ok, sent;
	a->cut = 0;			/* checking mail is how to try again */
	if (a->pop) {
		ok = pop_check(a, newmsgs);
	} else {
		FINFO *in;
		/* the folder list once per session (folders made, renamed or
		   deleted elsewhere), and whenever there is no Inbox */
		if (!a->listed || !a->nfolders || !folder_role(a, FR_INBOX)) {
			if (!mail_refresh_folders(a))
				return 0;
		}
		in = folder_role(a, FR_INBOX);
		ok = in ? mail_sync_folder(a, in, newmsgs) : 0;
		if (ok)
			ok = check_counts(a, newmsgs);
	}
	if (ok) {
		FINFO *ob = folder_role(a, FR_OUTBOX);
		if (ob && ob->total > 0)
			ok = mail_send_outbox(a, &sent) >= 0;
	}
	return ok;
}

int mail_check(ACCOUNT *a, long *newmsgs)
{
	int r;
	job_in();
	r = check(a, newmsgs);
	return job_out(r);
}

/* ---------------- reading and changing ---------------- */

/* ---------------- a large message (decided 21 Nov 2026) ----------------
 * A message larger than Settings' limit (opt.bigkb) comes without its
 * attachments: its header and text, and for each attachment a part that
 * says where it is ("X-EMail-Left: 2 base64 1048576"), downloaded to a
 * file only when it is saved (mail_part_to_file), a piece at a time. Its
 * text, if larger than the limit itself, comes as far as the limit. The
 * message EMail keeps is one it made: the header without its own
 * Content-Type, a multipart/mixed of a note, the text and the parts. */
long mail_big_limit(void)
{
	return (long)(opt.bigkb > 0 ? opt.bigkb : 500) * 1024L;
}

/* a header line to leave out of the made message: its own body's type */
static int body_field(const char *s, long n)
{
	return (n >= 13 && !strncasecmp(s, "Content-Type:", 13)) ||
	       (n >= 26 && !strncasecmp(s, "Content-Transfer-Encoding:", 26));
}

static void add_header(SBUF *b, const char *h, long n)
{
	long i = 0;
	int skip = 0;
	while (i < n) {
		long e = i;
		while (e < n && h[e] != '\n')
			e++;
		if (e < n)
			e++;
		if (h[i] == '\r' || h[i] == '\n')
			break;		/* the empty line: the header's end */
		if (h[i] != ' ' && h[i] != '\t')
			skip = body_field(h + i, e - i);
		if (!skip)
			sb_add(b, h + i, e - i);
		i = e;
	}
}

/* a name in quotes: its own quotes and backslashes out */
static void add_name(SBUF *b, const char *name)
{
	for (; *name; name++)
		sb_add(b, *name == '"' || *name == '\\' ? "_" : name, 1);
}

static int partial(ACCOUNT *a, HDR *h, char **data, long *dlen)
{
	IMAPPART parts[IMAP_MAXPARTS];
	const char *secs[IMAP_MAXPARTS];
	char *out[IMAP_MAXPARTS + 1];
	long len[IMAP_MAXPARTS + 1], limit = mail_big_limit(), cap;
	short kept[IMAP_MAXPARTS];
	int n = 0, nk = 0, i, k, r, cut = 0, left = 0;
	SBUF b;
	r = imap_bodystructure(a->im, h->uid, parts, IMAP_MAXPARTS, &n);
	if (r <= 0)
		return r;
	if (!n) {
		str_copy(mail_err, "The message is no longer on the server.", sizeof(mail_err));
		return 0;
	}
	/* the text (and an invitation) comes; anything else stays */
	for (i = 0; i < n; i++) {
		int text = !parts[i].attach && (!strcmp(parts[i].type, "text/plain") || !strcmp(parts[i].type, "text/html") ||
						!strcmp(parts[i].type, "text/calendar"));
		kept[i] = (short)text;
		if (text)
			secs[nk++] = parts[i].sec;
		else
			left++;
	}
	cap = nk ? limit / nk : limit;
	if (cap < 16384)
		cap = 16384;
	r = imap_fetch_sections(a->im, h->uid, secs, nk, cap, out, len);
	if (r <= 0)
		return r;
	if (!out[0]) {
		str_copy(mail_err, "The message is no longer on the server.", sizeof(mail_err));
		return 0;
	}
	for (i = k = 0; i < n; i++)
		if (kept[i]) {
			if ((out[k + 1] ? len[k + 1] : 0) < parts[i].size)
				cut = 1;
			k++;
		}
	sb_init(&b);
	add_header(&b, out[0], len[0]);
	sb_adds(&b, "Content-Type: multipart/mixed; boundary=\"" LEFT_BND "\"\r\n\r\n");
	/* the note first: what isn't here, and where it is */
	sb_adds(&b, "--" LEFT_BND "\r\nContent-Type: text/plain; charset=\"us-ascii\"\r\n\r\n");
	if (left && h->size > limit)
		sb_printf(&b, "[This message is %ld KB, more than the %d KB set in Settings: its attachments are on the server. Save one to download it.]\r\n",
			  (h->size + 1023) / 1024, opt.bigkb);
	else if (left)
		sb_adds(&b, "[Settings: attachments come when you save them. Its attachments are on the server. Save one to download it.]\r\n");
	if (cut)
		sb_printf(&b, "[This message's text is longer than %d KB: only its start was downloaded.]\r\n", opt.bigkb);
	for (i = k = 0; i < n; i++) {
		IMAPPART *q = &parts[i];
		sb_adds(&b, "--" LEFT_BND "\r\nContent-Type: ");
		sb_adds(&b, q->type);
		if (kept[i]) {
			long got = out[k + 1] ? len[k + 1] : 0;
			if (q->charset[0]) {
				sb_adds(&b, "; charset=\"");
				add_name(&b, q->charset);
				sb_adds(&b, "\"");
			}
			sb_adds(&b, "\r\nContent-Transfer-Encoding: ");
			sb_adds(&b, q->enc[0] ? q->enc : "7bit");
			sb_adds(&b, "\r\n\r\n");
			if (got)
				sb_add(&b, out[k + 1], got);
			sb_adds(&b, "\r\n");
			k++;
		} else {
			sb_printf(&b, "; name=\"");
			add_name(&b, q->name[0] ? q->name : "attachment");
			sb_adds(&b, "\"\r\nContent-Disposition: attachment; filename=\"");
			add_name(&b, q->name[0] ? q->name : "attachment");
			sb_printf(&b, "\"\r\nX-EMail-Left: %s %s %ld\r\n\r\n", q->sec, q->enc[0] ? q->enc : "7bit", q->size);
		}
	}
	sb_adds(&b, "--" LEFT_BND "--\r\n");
	for (i = 0; i <= nk; i++)
		free(out[i]);
	if (!b.s) {
		str_copy(mail_err, "Not enough memory for this message.", sizeof(mail_err));
		return 0;
	}
	*data = b.s;
	*dlen = b.len;
	return 1;
}

/* an attachment left on the server, into the file path, decoded as it
   comes, a piece at a time */
typedef struct {
	MIMEDEC dec;
	int h;
	long got, total;
	char buf[MIME_DEC_PIECE + 8];
} TOFILE;

static int to_file(void *ud, const char *s, long n)
{
	TOFILE *t = ud;
	while (n > 0) {
		long k = n > MIME_DEC_PIECE ? MIME_DEC_PIECE : n, d = mime_dec_feed(&t->dec, s, k, t->buf);
		if (d > 0 && pf_write(t->h, t->buf, d) != d)
			return 0;
		t->got += k;
		s += k;
		n -= k;
	}
	return !conn_stop;
}

int mail_part_to_file(FOLDER *f, unsigned long uid, const char *sec, short enc, long size, const char *path)
{
	ACCOUNT *a = f->acct;
	TOFILE *t;
	int r;
	if (f->fi->local) {
		str_copy(mail_err, "This folder is only on the Atari: the attachment isn't on a server.", sizeof(mail_err));
		return 0;
	}
	if (!select_folder(a, f->fi))
		return 0;
	if ((t = malloc(sizeof(TOFILE))) == 0) {
		str_copy(mail_err, "Not enough memory.", sizeof(mail_err));
		return 0;
	}
	mime_dec_init(&t->dec, mime_enc_name(enc));
	t->got = 0;
	t->total = size;
	if ((t->h = pf_open(path, PF_WRITE)) < 0) {
		free(t);
		snprintf(mail_err, sizeof(mail_err), "Can't write %s", path);
		return 0;
	}
	prog_start(0, enc == ENC_BASE64 ? size / 3 * 4 : size, 0, "%s: downloading the attachment", a->name);
	r = imap_fetch_stream(a->im, uid, sec, to_file, t);
	prog_end();
	pf_close(t->h);
	free(t);
	if (r <= 0) {
		pf_remove(path);
		if (r == 0 && !a->im->err[0])
			str_copy(mail_err, conn_stop ? "Stopped." : "Can't write the file: is the disk full?", sizeof(mail_err));
		else if (r == 0)
			str_copy(mail_err, a->im->err, sizeof(mail_err));
		return r < 0 ? imap_failed(a, r) : 0;
	}
	return 1;
}

/* the body from the server into the cache; with data: kept for the caller;
   what: the progress line's label, or 0 */
static int download(FOLDER *f, HDR *h, char **data, long *len, const char *what)
{
	ACCOUNT *a = f->acct;
	char *body = 0;
	long blen = 0;
	int r;
	unsigned long t0;
	long b0;
	if (!select_folder(a, f->fi))
		return 0;
	if (what)
		prog_start(0, h->size, 0, "%s", what);
	else
		prog_start(0, h->size, 0, "%s: downloading the message", a->name);
	t0 = pf_ms();
	b0 = conn_bytes;
	if (h->size > mail_big_limit() || opt.noatt)
		r = partial(a, h, &body, &blen);	/* without its attachments */
	else
		r = imap_fetch_body(a->im, h->uid, &body, &blen);
	prog_end();
	if (r <= 0)
		return imap_failed(a, r);
	if (!body) {
		str_copy(mail_err, "The message is no longer on the server.", sizeof(mail_err));
		return 0;
	}
	timing(t0, b0, "message %lu", h->uid);
	if (msg_save(f, h->uid, body, blen) == 0) {
		h->flags |= MF_CACHED;
		f->dirty = 1;
	} else if (!data) {		/* to be read, it needn't be kept */
		free(body);
		str_copy(mail_err, "Can't save the message: is the disk full?", sizeof(mail_err));
		return 0;
	}
	if (data) {
		*data = body;
		if (len)
			*len = blen;
	} else {
		free(body);
	}
	return 1;
}

char *mail_fetch(FOLDER *f, HDR *h, long *len)
{
	char *raw = 0;
	if (h->flags & MF_CACHED || f->fi->local)
		raw = msg_load(f, h->uid, len);
	if (!raw && !f->fi->local) {
		if (!download(f, h, &raw, len, 0))
			return 0;
		status("");
	}
	if (!raw) {
		if (!mail_err[0])
			str_copy(mail_err, "The message is not in the cache.", sizeof(mail_err));
		return 0;
	}
	if (!(h->flags & MF_SEEN))
		mail_flag(f, h, MF_SEEN, 1);
	return raw;
}

int mail_download(FOLDER *f, HDR *h, int again, const char *what)
{
	if (f->fi->local) {
		str_copy(mail_err, "This folder is only on the Atari: there is no copy on the server.", sizeof(mail_err));
		return 0;
	}
	if (h->flags & MF_CACHED) {
		if (!again)
			return 1;
		body_drop(f, h);
		f->dirty = 1;
	}
	return download(f, h, 0, 0, what);
}

int mail_mirror_all(ACCOUNT *a, FINFO *fi)
{
	FOLDER *f;
	int ok;
	if (fi->local || fi->noselect)
		return 1;
	if (!mail_connect(a))
		return 0;
	f = fold_open(a, fi);
	if (!f) {
		str_copy(mail_err, "out of memory", sizeof(mail_err));
		return 0;
	}
	f->window = MIRROR_ALL;
	ok = sync_window(a, fi, f, 0);
	fold_close(f);
	if (ok)
		status("");
	return ok;
}

int mail_flag(FOLDER *f, HDR *h, unsigned short flags, int add)
{
	unsigned short nf = add ? (h->flags | flags) : (h->flags & ~flags);
	/* changed here at once; the server hears of it in one batch when
	   EMail is idle, at the next sync or at quit (mail_push_flags), so a
	   click never waits for the network */
	if (!f->fi->local && nf != h->flags)
		nf |= MF_FLAGSYNC;
	if (nf != h->flags) {
		/* IMAP counts come from the server: keep them in step */
		if (!f->fi->local && ((nf ^ h->flags) & MF_SEEN))
			f->fi->unread += (nf & MF_SEEN) ? -1 : 1;
		if (f->fi->unread < 0)
			f->fi->unread = 0;
		h->flags = nf;
		f->dirty = 1;
		fold_count(f);
	}
	return 1;
}

int mail_flags_pending(FOLDER *f)
{
	long i;
	if (!f || f->fi->local)
		return 0;
	for (i = 0; i < f->n; i++)
		if (f->h[i].flags & MF_FLAGSYNC)
			return 1;
	return 0;
}

int mail_push_flags(FOLDER *f)
{
	static const unsigned short bits[3] = { MF_SEEN, MF_FLAGGED, MF_ANSWERED };
	ACCOUNT *a;
	unsigned long *list;
	long i, n, pos;
	short b, add;
	int r = 1;
	if (!mail_flags_pending(f) || opt.offline || f->acct->cut)
		return 1;
	a = f->acct;
	if (!select_folder(a, f->fi))
		return mail_unreachable;	/* not connected: they wait */
	list = malloc(f->n * sizeof(unsigned long));
	if (!list)
		return 0;
	/* one STORE for each flag set and each flag cleared */
	for (b = 0; b < 3 && r > 0; b++)
		for (add = 0; add < 2 && r > 0; add++) {
			n = 0;
			for (i = 0; i < f->n; i++) {
				HDR *h = &f->h[i];
				if ((h->flags & MF_FLAGSYNC) && ((h->flags & bits[b]) != 0) == add)
					list[n++] = h->uid;
			}
			for (pos = 0; pos < n && r > 0; ) {
				char set[700];
				uidset(list, n, &pos, set, sizeof(set), 50);
				r = imap_store(a->im, set, add, bits[b]);
			}
		}
	free(list);
	if (r <= 0)
		return imap_failed(a, r);
	for (i = 0; i < f->n; i++)
		f->h[i].flags &= ~MF_FLAGSYNC;
	f->dirty = 1;
	return 1;
}

/* an IMAP message left this folder */
static void count_gone(FOLDER *f, HDR *h)
{
	if (f->fi->local)
		return;
	if (f->fi->total > 0)
		f->fi->total--;
	if (!(h->flags & MF_SEEN) && f->fi->unread > 0)
		f->fi->unread--;
	if (f->exists > 0)
		f->exists--;
}

static int mark_all_read(ACCOUNT *a, FINFO *fi, FOLDER *open)
{
	FOLDER *f;
	long i;
	int later = 0;			/* not connected: tell the server next time */
	if (!fi->local) {
		int r;
		if (opt.offline || a->cut || !select_folder(a, fi)) {
			if (!opt.offline && !a->cut && !mail_unreachable)
				return 0;
			later = 1;
		} else if (a->im->exists) {
			r = imap_store_seq(a->im, "1:*", 1, MF_SEEN);
			if (r <= 0)
				return imap_failed(a, r);
		}
		fi->unread = 0;
	}
	/* the folder on the screen is changed itself: changing a copy of it
	   on disk would be undone when the screen's copy is saved */
	f = open ? open : fold_open(a, fi);
	if (!f)
		return 0;
	for (i = 0; i < f->n; i++) {
		if (!(f->h[i].flags & MF_SEEN)) {
			f->h[i].flags |= MF_SEEN | (later ? MF_FLAGSYNC : 0);
			f->dirty = 1;
		}
	}
	fold_count(f);
	if (!open)
		fold_close(f);
	folders_touch(a);
	return 1;
}

int mail_mark_all_read(ACCOUNT *a, FINFO *fi, FOLDER *open)
{
	int r;
	job_in();
	r = mark_all_read(a, fi, open);
	return job_out(r);
}

/* copy a local message file into another local folder */
static int local_copy(FOLDER *f, HDR *h, FINFO *dest)
{
	FOLDER *d = fold_open(f->acct, dest);
	long len;
	char *raw = msg_load(f, h->uid, &len);
	HDR *nh;
	if (!d || !raw) {
		free(raw);
		fold_close(d);
		str_copy(mail_err, "Can't copy the message.", sizeof(mail_err));
		return 0;
	}
	nh = fold_add(d, d->uidnext);
	if (nh) {
		msg_save(d, d->uidnext, raw, len);
		nh->flags = h->flags | MF_CACHED;
		nh->size = h->size;
		nh->date = h->date;
		hdr_set(nh, h->from, h->subject, h->to);
		d->uidnext++;
	}
	free(raw);
	fold_close(d);
	return nh != 0;
}

int mail_delete(FOLDER *f, HDR *h)
{
	ACCOUNT *a = f->acct;
	FINFO *trash = folder_role(a, FR_TRASH);
	unsigned long uid = h->uid;
	mail_push_flags(f);		/* the copy in Trash keeps them */
	if (f->fi->local) {
		if (trash && trash->local && trash != f->fi && f->fi->role != FR_OUTBOX)
			if (!local_copy(f, h, trash))
				return 0;
	} else {
		char set[16];
		int r;
		if (!select_folder(a, f->fi))
			return 0;
		snprintf(set, sizeof(set), "%lu", uid);
		if (trash && !trash->local && trash != f->fi) {
			r = imap_move(a->im, set, trash->server);
		} else {
			r = imap_store(a->im, set, 1, MF_DELETED);
			if (r > 0)
				r = imap_expunge(a->im, set);
		}
		if (r <= 0)
			return imap_failed(a, r);
		if (trash && !trash->local && trash != f->fi)
			trash->total++;
		count_gone(f, h);
	}
	fold_remove(f, uid);
	fold_count(f);
	return 1;
}

int mail_move(FOLDER *f, HDR *h, FINFO *dest)
{
	ACCOUNT *a = f->acct;
	unsigned long uid = h->uid;
	if (dest == f->fi)
		return 1;
	mail_push_flags(f);		/* the moved copy keeps them */
	if (f->fi->local != dest->local) {
		str_copy(mail_err, "Messages can only move between folders of the same kind.", sizeof(mail_err));
		return 0;
	}
	if (f->fi->local) {
		if (!local_copy(f, h, dest))
			return 0;
	} else {
		char set[16];
		int r;
		if (!select_folder(a, f->fi))
			return 0;
		snprintf(set, sizeof(set), "%lu", uid);
		r = imap_move(a->im, set, dest->server);
		if (r <= 0)
			return imap_failed(a, r);
		dest->total++;
		if (!(h->flags & MF_SEEN))
			dest->unread++;
		count_gone(f, h);
	}
	fold_remove(f, uid);
	fold_count(f);
	return 1;
}

/* ---------------- sending ---------------- */

static int queue(ACCOUNT *a, const char *raw, long len)
{
	FINFO *ob = folder_role(a, FR_OUTBOX);
	FOLDER *f;
	HDR *h;
	if (!ob)
		ob = folder_add(a, "Outbox", 0, FR_OUTBOX, 0, 1);
	f = fold_open(a, ob);
	if (!f)
		return 0;
	h = fold_add(f, f->uidnext);
	if (!h || msg_save(f, f->uidnext, raw, len) < 0) {
		fold_close(f);
		str_copy(mail_err, h ? "Can't write to the Outbox (disk full?)"
				     : "Not enough memory to queue the message", sizeof(mail_err));
		return 0;
	}
	hdr_from_raw(h, raw, len);
	h->size = len;
	h->flags = MF_SEEN | MF_CACHED;
	f->uidnext++;
	fold_close(f);
	folders_touch(a);
	return 1;
}

int mail_queue(ACCOUNT *a, const char *raw, long len)
{
	int r;
	job_in();
	r = queue(a, raw, len);
	return job_out(r);
}

/* a message made here into a local folder (a POP account's Sent) */
static int local_save(ACCOUNT *a, FINFO *dest, const char *raw, long len)
{
	FOLDER *d = fold_open(a, dest);
	HDR *nh;
	if (!d)
		return 0;
	nh = fold_add(d, d->uidnext);
	if (nh && msg_save(d, d->uidnext, raw, len) >= 0) {
		hdr_from_raw(nh, raw, len);
		nh->size = len;
		nh->flags |= MF_SEEN | MF_CACHED;
		d->uidnext++;
	} else if (nh) {
		fold_remove(d, nh->uid);
		nh = 0;
	}
	fold_close(d);
	return nh != 0;
}

/* one message out over s, and a copy of it in Sent (Gmail files it by
   itself); *saved is set when that copy went to the disk. The result
   is smtp_send's, with mail_err set when it is not 1 */
static int send_raw(ACCOUNT *a, SMTP *s, const char *raw, long len, const char *subject,
		    long k, long of, int *saved)
{
	FINFO *sentf = folder_role(a, FR_SENT);
	char rcpt[40][96], *out;
	const char *rp[40];
	long sl;
	int n, i, r;
	n = compose_rcpts(raw, len, rcpt, 40);
	for (i = 0; i < n; i++)
		rp[i] = rcpt[i];
	out = compose_for_smtp(raw, len, &sl);
	prog_start(1, sl, 0, "%s: sending %s of %s, \"%.24s\"", a->name, num(k), num(of), subject);
	r = smtp_send(s, a->email, rp, n, out, sl);
	prog_end();
	if (r <= 0) {
		snprintf(mail_err, sizeof(mail_err), "Sending \"%.40s\" failed: %s", subject, s->err);
	} else if (sentf && sentf->local) {
		*saved |= local_save(a, sentf, raw, len);
	} else if (sentf && !str_istr(acct_host(a, 1), "gmail") && !str_istr(acct_host(a, 0), "gmail") &&
		   mail_connect(a)) {
		prog_start(1, sl, 0, "%s: saving a copy in %s", a->name, sentf->disp);
		imap_append(a->im, sentf->server, MF_SEEN, out, sl);
		prog_end();
	}
	free(out);
	return r;
}

/* raw (when given) and then what waits in the Outbox, over one SMTP
   session. The Outbox is opened only when it holds something, so a
   message sent at once costs no disk work. *mine says whether raw went */
static int send_all(ACCOUNT *a, const char *raw, long len, int *sent, int *mine)
{
	FINFO *ob = folder_role(a, FR_OUTBOX);
	FOLDER *f = 0;
	SMTP *s;
	const char *user, *pass;
	char helo[64];
	long i, nsend = raw ? 1 : 0, k = 0;
	int ok = 1, saved = 0, r;

	*sent = 0;
	*mine = 0;
	if (offline())
		return -1;
	if (ob && (ob->total > 0 || !raw)) {
		f = fold_open(a, ob);
		if (f)
			nsend += f->n;
	}
	if (!nsend) {
		fold_close(f);
		return 0;
	}
	user = acct_user(a, 1);
	pass = acct_pass(a, 1);
	if (!user)
		user = "";
	{
		const char *at = strchr(a->email, '@');
		str_copy(helo, at ? at + 1 : "atari.local", sizeof(helo));
	}
	status(acct_sec(a, 1) ? "%s: connecting securely to %s..." : "%s: connecting to %s...",
	       a->name, acct_host(a, 1));
	s = smtp_open(acct_host(a, 1), acct_port(a, 1), acct_sec(a, 1), helo, user, pass,
		      mail_err, sizeof(mail_err));
	if (!s) {
		fold_close(f);
		status("");
		return -1;
	}
	if (raw) {
		HDR t;
		memset(&t, 0, sizeof(t));
		hdr_from_raw(&t, raw, len);
		r = send_raw(a, s, raw, len, t.subject ? t.subject : "", ++k, nsend, &saved);
		hdr_free(&t);
		if (r > 0) {
			*mine = 1;
			(*sent)++;
		} else {
			ok = -1;
			if (r < 0)
				nsend = 0;	/* the session is gone */
		}
	}
	for (i = f && nsend ? f->n - 1 : -1; i >= 0; i--) {
		HDR *h = &f->h[i];
		long len;
		char *m = msg_load(f, h->uid, &len);
		if (!m)
			continue;
		r = send_raw(a, s, m, len, h->subject, ++k, nsend, &saved);
		free(m);
		if (r <= 0) {
			ok = -1;
			if (r < 0)
				break;
			continue;
		}
		(*sent)++;
		fold_remove(f, h->uid);
	}
	smtp_quit(s);
	if (f || saved) {
		fold_close(f);
		folders_touch(a);
	}
	status("");
	return ok;
}

int mail_send_outbox(ACCOUNT *a, int *sent)
{
	int mine, r;
	job_in();
	r = send_all(a, 0, 0, sent, &mine);
	return job_out(r);
}

int mail_send(ACCOUNT *a, const char *raw, long len, int *sent)
{
	int mine, r;
	job_in();
	r = job_out(send_all(a, raw, len, sent, &mine));
	return !mine ? -1 : r < 0 ? -2 : 1;
}

/* ---------------- folder management ---------------- */

static int folder_create(ACCOUNT *a, const char *name)
{
	char *m = atari_to_mutf7(name);
	int r;
	if (!m || a->pop || !mail_connect(a)) {
		free(m);
		return 0;
	}
	r = imap_create(a->im, m);
	free(m);
	if (r <= 0)
		return imap_failed(a, r);
	return mail_refresh_folders(a);
}

int mail_folder_create(ACCOUNT *a, const char *name)
{
	int r;
	job_in();
	r = folder_create(a, name);
	return job_out(r);
}

/* is there a folder of this name on the server? */
typedef struct {
	const char *name;
	int found;
} FINDCTX;

static void find_cb(void *ud, const char *name, char delim, int role, int noselect)
{
	FINDCTX *c = ud;
	(void)delim;
	(void)role;
	(void)noselect;
	if (!strcmp(name, c->name))
		c->found = 1;
}

static int on_server(ACCOUNT *a, const char *name)
{
	FINDCTX c;
	c.name = name;
	c.found = 0;
	return imap_list(a->im, find_cb, &c) > 0 && c.found;
}

static int folder_rename(ACCOUNT *a, FINFO *fi, const char *name, char *newserver, int size)
{
	char old[160], to[160], *m;
	char delim;
	size_t ol, pl = 0;
	short i;
	int r;
	if (fi->local || fi->role || a->pop) {
		str_copy(mail_err, "This folder can't be renamed.", sizeof(mail_err));
		return 0;
	}
	if (!mail_connect(a))
		return 0;
	delim = a->im->delim ? a->im->delim : '/';
	if (strchr(name, delim)) {
		snprintf(mail_err, sizeof(mail_err), "A folder name can't contain \"%c\".", delim);
		return 0;
	}
	m = atari_to_mutf7(name);
	if (!m)
		return 0;
	str_copy(old, fi->server, sizeof(old));
	ol = strlen(old);
	/* it stays under its parent */
	{
		const char *last = strrchr(old, delim);
		if (last)
			pl = (size_t)(last - old) + 1;
	}
	snprintf(to, sizeof(to), "%.*s%s", (int)pl, old, m);
	free(m);
	if (!strcmp(to, old))
		return 1;
	/* some servers (iCloud) drop the connection when the folder being
	   renamed is the selected one: select the Inbox, read-only, first */
	if (!strcmp(a->im->selected, old) ||
	    (!strncmp(a->im->selected, old, ol) && a->im->selected[ol] == delim)) {
		r = imap_select(a->im, "INBOX", 1);
		if (r < 0)
			return imap_failed(a, r);
	}
	r = imap_rename(a->im, old, to);
	if (r < 0) {
		/* the connection went: it may have been renamed all the same */
		a->im->c->dead = 1;
		mail_disconnect(a);
		if (!mail_connect(a) || !on_server(a, to) || on_server(a, old)) {
			snprintf(mail_err, sizeof(mail_err), "%s: the server closed the connection; "
				 "the folder was not renamed", a->name);
			return 0;
		}
	} else if (r == 0) {
		return imap_failed(a, r);
	}
	a->im->selected[0] = 0;		/* the selected one may have been it */
	/* the folder and its subfolders take the new name here too, and keep
	   their cached messages */
	for (i = 0; i < a->nfolders; i++) {
		FINFO *g = &a->folders[i];
		if (g->local)
			continue;
		if (!strcmp(g->server, old)) {
			folder_set_server(g, to, delim);
		} else if (!strncmp(g->server, old, ol) && g->server[ol] == delim) {
			char sub[200];
			snprintf(sub, sizeof(sub), "%s%s", to, g->server + ol);
			folder_set_server(g, sub, delim);
		}
	}
	folders_touch(a);
	if (newserver)
		str_copy(newserver, to, size);
	/* some servers drop the connection right after a rename: the rename
	   is done, so connect again for the folder list */
	if (mail_refresh_folders(a))
		return 1;
	return !a->im && !a->cut && mail_refresh_folders(a);
}

int mail_folder_rename(ACCOUNT *a, FINFO *fi, const char *name, char *newserver, int size)
{
	int r;
	job_in();
	r = folder_rename(a, fi, name, newserver, size);
	return job_out(r);
}

static int folder_delete(ACCOUNT *a, FINFO *fi)
{
	int r;
	if (fi->local || fi->role || !mail_connect(a)) {
		if (fi->local || fi->role)
			str_copy(mail_err, "This folder can't be deleted.", sizeof(mail_err));
		return 0;
	}
	if (!strcmp(a->im->selected, fi->server)) {
		imap_select(a->im, "INBOX", 1);
	}
	r = imap_delete(a->im, fi->server);
	if (r <= 0)
		return imap_failed(a, r);
	return mail_refresh_folders(a);
}

int mail_folder_delete(ACCOUNT *a, FINFO *fi)
{
	int r;
	job_in();
	r = folder_delete(a, fi);
	return job_out(r);
}

/* a size as the family writes it (D35), for the UI */
void mail_size_text(long n, char *out, int size)
{
	size_kbmb(n, out, size);
}

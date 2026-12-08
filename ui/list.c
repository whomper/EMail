/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * list.c - the message list window:
 * newest first, unread with a dot (and blue), flag/attachment marks, and the From (or
 * To, in Sent and Outbox) and Subject columns laid out right to left
 * when they are Hebrew.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "click.h"
#include "theme.h"
#include "../src/mail.h"
#include "util.h"

static long *view;		/* indexes into cur_folder->h, newest first */
static long nview, sel = -1;
static long shown;		/* local folders: how many of the newest to list */
static long more;		/* older messages not listed yet (0: no "load more" row) */
static unsigned long sel_uid;

/* more than one message selected (Shift+click, Control+click, ^A): their
   UIDs. Empty: the one current message (sel) is the selection. */
static unsigned long *marks;
static long nmarks, capmarks;
static long anchor = -1;	/* where a Control+click range starts */

static long mark_find(unsigned long uid)
{
	long i;
	for (i = 0; i < nmarks; i++)
		if (marks[i] == uid)
			return i;
	return -1;
}

static int marked(long row)
{
	return nmarks && row >= 0 && row < nview && mark_find(cur_folder->h[view[row]].uid) >= 0;
}

static void mark_set(long row, int on)
{
	unsigned long uid;
	long k;
	if (row < 0 || row >= nview)
		return;
	uid = cur_folder->h[view[row]].uid;
	k = mark_find(uid);
	if (on && k < 0) {
		if (nmarks == capmarks) {
			long cap = capmarks ? capmarks * 2 : 64;
			unsigned long *n = realloc(marks, cap * sizeof(*marks));
			if (!n)
				return;
			marks = n;
			capmarks = cap;
		}
		marks[nmarks++] = uid;
	} else if (!on && k >= 0) {
		marks[k] = marks[--nmarks];
	}
}

void list_unmark(void)
{
	nmarks = 0;
}

long list_marked(void)
{
	return nmarks;
}

/* the messages a command works on: the selected ones, or the current
   one. A copy of their UIDs (the list changes as they move), or NULL */
unsigned long *list_targets(long *n)
{
	unsigned long *u;
	HDR *h = list_current();
	*n = nmarks ? nmarks : h ? 1 : 0;
	if (!*n)
		return 0;
	u = malloc(*n * sizeof(*u));
	if (!u) {
		*n = 0;
		return 0;
	}
	if (nmarks)
		memcpy(u, marks, nmarks * sizeof(*u));
	else
		u[0] = h->uid;
	return u;
}

static int cmp_date(const void *x, const void *y)
{
	HDR *a = &cur_folder->h[*(const long *)x], *b = &cur_folder->h[*(const long *)y];
	if (a->date != b->date)
		return a->date < b->date ? 1 : -1;
	return a->uid < b->uid ? 1 : a->uid > b->uid ? -1 : 0;
}

static int show_to(void)
{
	return cur_finfo && (cur_finfo->role == FR_SENT || cur_finfo->role == FR_OUTBOX ||
			     cur_finfo->role == FR_DRAFTS);
}

int show_to_list(void)
{
	return show_to();
}

void list_titles(void)
{
	char t[100], i[120];
	if (!cur_folder) {
		win_title(&w_list, "Messages");
		win_info(&w_list, "");
		return;
	}
	if (find_titles(t, sizeof(t), i, sizeof(i), nview, cur_folder->n,
			cur_folder->exists ? cur_folder->exists : cur_finfo->total)) {
		if (nmarks > 1)
			snprintf(i, sizeof(i), "%s selected", num(nmarks));
		win_title(&w_list, t);
		win_info(&w_list, i);
		return;
	}
	snprintf(t, sizeof(t), "%s - %s", cur_finfo->disp, cur_acct->name);
	win_title(&w_list, t);
	if (nmarks > 1)
		snprintf(i, sizeof(i), "%s selected", num(nmarks));
	else if (opt.offline)
		snprintf(i, sizeof(i), "%s unread  (offline)", num(cur_finfo->unread));
	else if (cur_acct->cut && !cur_finfo->local)
		snprintf(i, sizeof(i), "%s unread  (not connected: Check mail tries again)", num(cur_finfo->unread));
	else
		snprintf(i, sizeof(i), "%s of %s, %s unread", num(cur_folder->n),
			 num(cur_finfo->total > cur_folder->n ? cur_finfo->total : cur_folder->n),
			 num(cur_finfo->unread));
	win_info(&w_list, i);
}

/* the view is of one state of the folder: a job working on it (a check,
   Download all) changes cur_folder->h, and the view is made again
   before it is used */
static FOLDER *view_of;
static unsigned view_gen;

static void build_view(void);
static short date_year;	/* a message listed from another year: the date column has room for "09.10.25" */

/* the messages drawn while EContact hadn't said their names yet: when
   its answers come, only those rows are drawn again, and only if a name
   came (it answers a moment after a scroll brings new people in) */
#define NPEND 64
static unsigned long pend[NPEND];
static int npend;

static void pend_add(unsigned long uid)
{
	int k;
	for (k = 0; k < npend; k++)
		if (pend[k] == uid)
			return;
	if (npend < NPEND)
		pend[npend++] = uid;
}

static void fresh(void)
{
	if (cur_folder != view_of || (cur_folder && cur_folder->gen != view_gen)) {
		build_view();
		w_list.total = nview + (more ? 1 : 0);
		if (w_list.top > nview)
			w_list.top = 0;
	}
}

/* what the list shows, in a number: a check that found nothing new
   leaves it as it was, and the list isn't drawn again (a GDOS font's
   rows are drawn a letter at a time, and the pane is seen filling in) */
static unsigned long shows(void)
{
	unsigned long s = (unsigned long)cur_folder ^ ((unsigned long)cur_finfo << 1);
	long i;
	s = s * 31 + (unsigned long)nview;
	s = s * 31 + (unsigned long)more;
	s = s * 31 + (unsigned long)sel;
	s = s * 31 + (unsigned long)nmarks;
	s = s * 31 + (unsigned long)w_list.top;
	for (i = 0; i < nview; i++) {
		HDR *h = &cur_folder->h[view[i]];
		s = s * 31 + h->uid;
		s = s * 31 + h->flags;
	}
	return s;
}

static unsigned long shown_sig;
static int shown_valid;

void list_refresh(void)
{
	unsigned long s;
	build_view();
	w_list.total = nview + (more ? 1 : 0);
	if (w_list.top > nview)
		w_list.top = 0;
	list_titles();
	win_sliders(&w_list);
	s = shows();
	if (shown_valid && s == shown_sig)
		return;
	shown_sig = s;
	shown_valid = 1;
	win_redraw(&w_list, 0);
}

/* the view newest first. The index is in UID order, and a mailbox's
   dates mostly follow: from the UIDs reversed, an insertion sort is a
   compare or two a message (qsort's 9,000 compares for 500 took most of
   the 185 ms on a stock Falcon); one far out of order, and qsort */
static void sort_view(void)
{
	long i, j, budget = nview * 8;
	for (i = 0; i < nview; i++)
		view[i] = nview - 1 - i;
	for (i = 1; i < nview; i++) {
		long v = view[i];
		for (j = i; j > 0 && cmp_date(&view[j - 1], &v) > 0; j--) {
			view[j] = view[j - 1];
			if (--budget < 0) {
				view[j - 1] = v;	/* every index once again, for qsort */
				qsort(view, nview, sizeof(long), cmp_date);
				return;
			}
		}
		view[j] = v;
	}
}

/* the folder in date order, as sort_view left it: Find's every look
   starts from it, not from a sort again (40 ms an ST, 500 messages) */
static long *order, norder;
static FOLDER *order_of;
static unsigned order_gen;

/* the open folder in date order, kept until it changes: its count in
   *n, or 0 (no memory: build_view sorts its own) */
const long *list_order(long *n)
{
	*n = 0;
	if (!cur_folder || !cur_folder->n)
		return 0;
	if (!order || order_of != cur_folder || order_gen != cur_folder->gen || norder != cur_folder->n) {
		long *o = realloc(order, cur_folder->n * sizeof(long)), *keep = view;
		long keepn = nview;
		if (!o)
			return 0;
		order = o;
		view = order;		/* sort_view sorts view[0..nview) */
		nview = cur_folder->n;
		sort_view();
		view = keep;
		nview = keepn;
		order_of = cur_folder;
		order_gen = cur_folder->gen;
		norder = cur_folder->n;
	}
	*n = norder;
	return order;
}

static void build_view(void)
{
	long i;
	view_of = cur_folder;
	view_gen = cur_folder ? cur_folder->gen : 0;
	free(view);
	view = 0;
	nview = 0;
	sel = -1;
	if (cur_folder && cur_folder->n) {
		view = malloc(cur_folder->n * sizeof(long));
		if (view) {
			const long *got;
			nview = cur_folder->n;
			if (find_filtering() && (got = find_results(&i)) != 0) {
				/* Find: what its look through the folder found, in
				   date order (find.c, a step a turn) */
				memcpy(view, got, i * sizeof(long));
				nview = i;
			} else {
				const long *o = list_order(&i);
				if (o)
					memcpy(view, o, nview * sizeof(long));
				else
					sort_view();
				if (find_filtering()) {
					/* the folder changed since Find looked (a check, a
					   delete): looked through again here, at once */
					long j = 0;
					int to = show_to();
					for (i = 0; i < nview; i++)
						if (find_match(&cur_folder->h[view[i]], to))
							view[j++] = view[i];
					nview = j;
				} else if (cur_finfo->local && nview > shown) {
					/* a big local folder lists a page at a time too */
					nview = shown;
				}
			}
			for (i = 0; i < nview; i++)
				if (cur_folder->h[view[i]].uid == sel_uid)
					sel = i;
			/* once per view: does a date need its year? The view is
			   in date order (newest first, Find's too), so its oldest
			   is at an end: two compares, not a look at every message
			   (the start on Falcon-4:16 was 10 ms longer with one) */
			date_year = 0;
			if (nview) {
				unsigned long ys = year_start_now();
				unsigned long a = cur_folder->h[view[0]].date, b = cur_folder->h[view[nview - 1]].date;
				date_year = (a && a < ys) || (b && b < ys);
			}
		}
	}
	if (cur_folder) {
		long k;
		fold_count(cur_folder);
		for (k = nmarks - 1; k >= 0; k--)
			if (!fold_get(cur_folder, marks[k]))
				marks[k] = marks[--nmarks];
	} else {
		nmarks = 0;
	}
	more = 0;
	if (find_filtering())
		;			/* what was found: no "load more" row */
	else if (cur_folder && cur_finfo->local)
		more = cur_folder->n - nview;
	else if (cur_folder) {
		long server = cur_folder->exists ? cur_folder->exists : cur_finfo->total;
		more = server - cur_folder->n;
	}
	if (more < 0)
		more = 0;
}

void list_load(void)
{
	find_close(0);		/* another folder: Find is left */
	sel_uid = 0;
	nmarks = 0;
	anchor = -1;
	shown = opt.page;
	w_list.top = 0;
	list_refresh();
}

HDR *list_current(void)
{
	fresh();
	if (!cur_folder || sel < 0 || sel >= nview)
		return 0;
	return &cur_folder->h[view[sel]];
}

void list_select_uid(unsigned long uid)
{
	long i;
	fresh();
	sel_uid = uid;
	for (i = 0; i < nview; i++)
		if (cur_folder->h[view[i]].uid == uid) {
			sel = i;
			win_ensure_visible(&w_list, i);
		}
	win_redraw(&w_list, 0);
}

static void show_sel(void);

/* the message selected, 0 when none (the round trip keeps it: guidelines 4.6) */
unsigned long list_current_uid(void)
{
	return cur_folder && sel >= 0 && sel < nview ? cur_folder->h[view[sel]].uid : 0;
}

/* EMAIL.PRG --resume: the list at row top with message uid selected and,
   when it is in the cache (no network, nothing to wait for), shown */
void list_resume(unsigned long uid, long top)
{
	long i;
	fresh();
	if (top >= 0 && top < nview)
		w_list.top = top;
	for (i = 0; i < nview; i++)
		if (cur_folder->h[view[i]].uid == uid) {
			sel = anchor = i;
			sel_uid = uid;
			win_ensure_visible(&w_list, i);
			if ((cur_folder->h[view[i]].flags & MF_CACHED) || cur_finfo->local)
				show_sel();
			break;
		}
	win_redraw(&w_list, 0);
}

/* ---------------- Find: only the rows that changed ----------------
 * What each row on the screen shows, before the list changes and
 * after: a row drawn again only where they differ (decided 31 Oct 2026:
 * Find on an ST drew the whole list at each look). The title and the
 * bar are drawn with them, in the same stretch. */
typedef struct {
	unsigned long uid;	/* 0: an empty row; ~0: the "load more" row */
	unsigned short flags;
	char lit;
} SEEN;

static long seen_rows(SEEN *s, long rows)
{
	long r;
	for (r = 0; r < rows; r++) {
		long i = w_list.top + r;
		memset(&s[r], 0, sizeof(SEEN));
		if (i < nview) {
			HDR *h = &cur_folder->h[view[i]];
			s[r].uid = h->uid;
			s[r].flags = h->flags;
			s[r].lit = (char)(nmarks ? marked(i) : i == sel);
		} else if (i == nview && more) {
			s[r].uid = ~0UL;
			s[r].flags = (unsigned short)more;
			s[r].lit = (char)(i == sel);
		}
	}
	return rows;
}


/* the list made again for Find, its first row at top; the rows from
   screen row force on drawn whatever they showed (what win_shift
   uncovered) */
void list_find_refresh(long top, long force)
{
	long rows = win_rows(&w_list) + 1, r, from = -1;
	SEEN *was = 0, *now = 0;
	int known = cur_folder && view_of == cur_folder && view_gen == cur_folder->gen;
	if (rows > 0 && known) {
		was = malloc(rows * sizeof(SEEN));
		now = malloc(rows * sizeof(SEEN));
	}
	if (was && now)
		seen_rows(was, rows);
	build_view();
	w_list.total = nview + (more ? 1 : 0);
	if (top < 0) {
		/* Find left: where the list was, the selection in sight */
		long shows_n = win_rows(&w_list), max = w_list.total - shows_n;
		top = w_list.top;
		if (sel >= 0 && (sel < top || sel >= top + shows_n))
			top = sel - shows_n / 2;
		if (top > max)
			top = max;
		if (top < 0)
			top = 0;
	}
	w_list.top = top > nview ? 0 : top;
	if (!was || !now) {
		free(was);
		free(now);
		list_titles();
		win_sliders(&w_list);
		shown_sig = shows();
		shown_valid = 1;
		win_redraw(&w_list, 0);
		return;
	}
	seen_rows(now, rows);
	for (r = 0; r <= rows; r++) {
		int differ = r < rows && (r >= force || memcmp(&was[r], &now[r], sizeof(SEEN)));
		if (differ && from < 0)
			from = r;
		if (!differ && from >= 0) {	/* a run of them at once */
			win_redraw_lines(&w_list, w_list.top + from, r - from);
			from = -1;
		}
	}
	free(was);
	free(now);
	shown_sig = shows();
	shown_valid = 1;
	/* the title and the bar with the rows, in the same stretch (a
	   redraw of 300 ms or less in one piece: the guidelines' Speed,
	   decided 19 Nov 2026; until 2.23 each came a turn later) */
	list_titles();
	win_sliders(&w_list);
}

/* the list made again and drawn whole (Find's row came or went) */
void list_relayout(void)
{
	build_view();
	w_list.total = nview + (more ? 1 : 0);
	if (w_list.top > nview)
		w_list.top = 0;
	list_titles();
	win_sliders(&w_list);
	shown_sig = shows();
	shown_valid = 1;
	win_redraw(&w_list, 0);
}

long list_count(void)
{
	fresh();
	return nview + (more ? 1 : 0);
}

/* after the current message was deleted or moved: nothing chosen, so
   no message is opened (and perhaps downloaded) unasked */
/* after messages went (Delete, Move): the list drawn once; the reader
   is its callers' to clear, before (a report, 26 Oct 2026: the list
   and the reader each drawn two and three times for one Delete) */
void list_after_remove(void)
{
	sel_uid = 0;
	shown_valid = 0;
	list_refresh();
	folders_build();
}

static short wide;	/* room for the size column */

/* column k's place from the text's start: on 8 pixels (the system
   font's columns are; a GDOS font's are rounded up to them) */
#define COL8(k) ((short)(((k) * cw + 7) & ~7))

/* the marks column: a dot (unread), ! (flagged) and @ (attachments),
   then a space. An unread message's row is blue where there is colour,
   with the dot; on monochrome the dot alone. Not bold: bold text is
   drawn at a third of the speed (decided 26 Oct 2026) */
#define MK 4
#define DOT '\xF9'

static void columns(short cols, short *c_from, short *c_subj, short *c_date)
{
	short rest;
	wide = cols >= 76;	/* the size column */
	/* "18:20", "09.10" or "09.10.25" (decided 24 Nov 2026); without a year
	   in the list, the room it would take goes to From and Subject */
	*c_date = date_year ? 9 : 6;
	rest = cols - MK - *c_date - (wide ? 6 : 0);
	*c_from = rest / 3;
	if (*c_from > 24)
		*c_from = 24;
	if (*c_from < 8)
		*c_from = 8;
	*c_subj = rest - *c_from - 1;
	if (*c_subj < 4)
		*c_subj = 4;
}

static void size_str(long n, char *out)
{
	if (n < 1024)
		snprintf(out, 8, "%ldb", n);
	else if (n < 1024L * 1000)
		snprintf(out, 8, "%ldK", (n + 512) / 1024);
	else
		snprintf(out, 8, "%ldM", (n + 512L * 1024) / (1024L * 1024));
}

/* "Name <a@b>" shows as the name EContact has for a@b, else as Name,
   else as a@b; ask: a name not known yet is asked for */
static void row_name(HDR *h, const char *who, char *name, int size, int ask)
{
	char mail[PEOPLE_ADDR];
	const char *known;
	addr_split(who ? who : "", name, size, mail, sizeof(mail));
	known = mail[0] ? people_name(mail) : 0;
	if (ask && mail[0] && !known)
		pend_add(h->uid);	/* asked: it may come */
	if (known && *known)
		str_copy(name, known, size);
	else if (!name[0])
		str_copy(name, mail, size);
}

static void draw(WIN *w, GRECT *clip)
{
	short cols = TEXT_COLS(w->work.w), c_from, c_subj, c_date;
	long i, rows = win_rows(w) + 1, first, last;
	short x0 = TEXT_X(w->work.x), y0 = w->work.y + w->head_h;
	short xf, xs, xd, xz;		/* the columns, on 8-pixel steps */
	short ty = w->work.y + find_row_h();	/* the column titles, under Find's row */
	GRECT r;
	unsigned long now;
	fresh();
	/* only the rows the area meets: a row drawn again (a click, a mark)
	   draws one row, not the list (a Falcon at 16 MHz: 90 ms a time) */
	first = clip->y > y0 ? w->top + (clip->y - y0) / ch : w->top;
	last = clip->y + clip->h > y0 ? w->top + (clip->y + clip->h - 1 - y0) / ch : w->top - 1;
	columns(cols, &c_from, &c_subj, &c_date);
	now = (unsigned long)zone_utc_now() * 60;	/* once for the list */
	xf = x0 + COL8(MK);
	xs = x0 + COL8(MK + 1 + c_from);
	xd = x0 + COL8(MK + 1 + c_from + c_subj);
	xz = x0 + COL8(cols - 5);
	/* each row fills its own background as it is drawn: a list drawn
	   again changes row by row, and is never white first */
	if (!cur_folder || !nview) {
		fill(clip, 0);
	} else {
		long end = nview + (more ? 1 : 0);
		if (end > w->top + rows)
			end = w->top + rows;
		if (end < w->top)
			end = w->top;
		r.x = w->work.x;
		r.y = w->work.y;
		r.w = w->work.w;
		r.h = w->head_h;
		fill(&r, 0);
		r.y = w->work.y + w->head_h + (short)((end - w->top) * ch);
		r.h = w->work.y + w->work.h - r.y;
		if (r.h > 0)
			fill(&r, 0);
	}

	find_draw(clip);
	/* column titles, where the area reaches them (not for Find's field) */
	if (clip->y < y0 && clip->y + clip->h > ty) {
		const char *who = show_to() ? "To" : "From";
		text_pen = pen[P_DIM];
		text_at(xf, ty + 1, who, strlen(who), c_from, TX_BOLD);
		text_at(xs, ty + 1, "Subject", 7, c_subj, TX_BOLD);
		text_at(xd, ty + 1, "Date", 4, c_date, TX_BOLD);
		text_pen = 1;
		hline(w->work.x, w->work.x + w->work.w - 1, w->work.y + w->head_h - 2);
	}
	if (!cur_folder) {
		text_at(x0, w->work.y + w->head_h + ch, "Choose a folder on the left.", 28, cols, TX_LIGHT);
		return;
	}
	if (!nview) {
		const char *m = find_filtering() ? "Nothing found." :
				cur_finfo->role == FR_OUTBOX ? "Nothing waiting to be sent." : "No messages.";
		text_at(x0, w->work.y + w->head_h + ch, m, strlen(m), cols, TX_LIGHT);
		return;
	}
	if (more && nview >= w->top && nview < w->top + rows) {
		/* the last row offers the next page */
		char t[80];
		short y = w->work.y + w->head_h + (short)((nview - w->top) * ch);
		long next = more < opt.page ? more : opt.page;
		snprintf(t, sizeof(t), "\x02 Load %s more  (%s older on %s)", num(next), num(more),
			 cur_finfo->local ? "disk" : "the server");
		r.x = w->work.x;
		r.y = y;
		r.w = w->work.w;
		r.h = ch;
		fill(&r, sel == nview ? pen[P_SEL] : 0);
		text_at(xf, y, t, strlen(t), cols - MK, TX_BOLD | (sel == nview ? TX_INVERSE : 0));
	}
	for (i = first; i < nview && i < w->top + rows && i <= last; i++) {
		HDR *h = &cur_folder->h[view[i]];
		short y = w->work.y + w->head_h + (short)((i - w->top) * ch);
		int lit = nmarks ? marked(i) : i == sel;
		short fl = lit ? TX_INVERSE : 0;
		char marks[4], date[24], size[8];
		short blue = !lit && !(h->flags & MF_SEEN) && pen[P_ACCENT] != 1;
		const char *who = show_to() ? h->to : h->from;
		char name[64];
		r.x = w->work.x;
		r.y = y;
		r.w = w->work.w;
		r.h = ch;
		fill(&r, lit ? pen[P_SEL] : 0);
		/* fixed places: the dot unread, ! flagged, @ attachments */
		marks[0] = (h->flags & MF_SEEN) ? ' ' : DOT;
		marks[1] = (h->flags & MF_FLAGGED) ? '!' : ' ';
		marks[2] = (h->flags & MF_ATTACH) ? '@' : ' ';
		marks[3] = 0;
		if (colour && !lit) {
			if (marks[0] != ' ')
				text_pen_at(pen[P_ACCENT], x0, y, marks, 1, 1, 0);
			if (marks[1] != ' ')
				text_pen_at(pen[P_FLAG], x0 + cw, y, marks + 1, 1, 1, TX_BOLD);
			if (marks[2] != ' ')
				text_pen_at(pen[P_DIM], x0 + 2 * cw, y, marks + 2, 1, 1, 0);
		} else if (marks[0] != ' ' || marks[1] != ' ' || marks[2] != ' ') {
			if (blue)	/* four colours: the dot in blue as the row */
				text_pen = pen[P_ACCENT];
			text_at(x0, y, marks, 3, 3, fl);
			text_pen = 1;
		}
		if (blue)
			text_pen = pen[P_ACCENT];
		row_name(h, who, name, sizeof(name), 1);
		text_at(xf, y, name, strlen(name), c_from, fl | TX_RIGHT);
		text_at(xs, y, h->subject, strlen(h->subject), c_subj - 1, fl | TX_RIGHT);
		date_short(h->date, now, date, sizeof(date));
		/* dates and sizes in grey, so who and what stand out; an
		   unread message's in blue, as the rest of its row */
		text_pen = lit ? 1 : blue ? pen[P_ACCENT] : pen[P_DIM];
		text_at(xd, y, date, strlen(date), c_date, fl);
		if (wide) {
			size_str(h->size, size);
			text_at(xz, y, size, strlen(size), 5, fl);
		}
		text_pen = 1;
	}
}

/* the "load more" row: the next page of older messages */
static void load_more(void)
{
	long added = 0, keep_top = w_list.top;
	if (!more)
		return;
	if (cur_finfo->local) {
		shown += opt.page;
	} else if (opt.offline || cur_acct->cut) {
		alert(1, "[1][EMail is not connected.|Older messages are on the server:|Check mail to connect again.][ OK ]");
		return;
	} else {
		busy(1);
		mail_err[0] = 0;
		if (!mail_load_more(cur_acct, cur_finfo, &added) && mail_err[0])
			alert(1, "[1][%s][ OK ]", mail_err);
		busy(0);
		fold_done(cur_folder);	/* it worked on cur_folder itself: saved once */
	}
	list_refresh();
	win_scroll_to(&w_list, keep_top);
	folders_build();
}

/* the selected message shown, and its row drawn again if showing it
   changed its look (read now) */
static void show_sel(void)
{
	HDR *h = &cur_folder->h[view[sel]];
	unsigned long uid = h->uid;
	unsigned short flags = h->flags;
	reader_show(h);
	if (sel >= 0 && sel < nview &&
	    (cur_folder->h[view[sel]].uid != uid || cur_folder->h[view[sel]].flags != flags))
		win_redraw_lines(&w_list, sel, 1);
	list_titles();
	folders_build();	/* draws only the rows that changed */
}

/* Up, Down and Home move the selection at once and show the message in
   the next turns, a step a turn: read and parse it; lay it out; draw it
   with its row, the list's titles and the folders' counts, in one
   stretch (a redraw of 300 ms or less in one piece: the guidelines'
   Speed, decided 19 Nov 2026; the two steps before it are work). Keys
   typed or repeated meanwhile move on without each message on the way
   being shown (an ST takes 300 ms and more a message, a key 50) */
static int later;
static unsigned long show_uid;	/* the message to show */
static short show_step;		/* its next step, 1-3; 0: none */

static void select_row(long i, int open)
{
	long old = sel;
	if (i >= nview && more) {
		/* onto the "load more" row; Return (or a click) loads */
		sel = nview;
		win_redraw_lines(&w_list, old, 1);
		win_redraw_lines(&w_list, sel, 1);
		win_ensure_visible(&w_list, nview);
		if (open)
			load_more();
		return;
	}
	if (i < 0 || i >= nview)
		return;
	if (nmarks) {
		nmarks = 0;
		win_redraw(&w_list, 0);
	}
	anchor = i;
	if (i == old && cur_msg && !reader_missing && cur_uid == cur_folder->h[view[i]].uid) {
		/* the message shown already: nothing is drawn again (the owner's
		   video, 20 Oct: a click on it redrew the row twice, the
		   reader and the folders) */
		win_ensure_visible(&w_list, sel);
		if (open)
			reader_window();	/* its own window (the owner, 3 Dec 2026) */
		return;
	}
	sel = i;
	sel_uid = cur_folder->h[view[i]].uid;
	if (old != sel)
		win_redraw_lines(&w_list, old, 1);
	win_ensure_visible(&w_list, sel);
	if (later) {
		/* a key: the row now, the message in the next turns, when no
		   other key is waiting (main.c, list_show_later) */
		later = 0;
		win_redraw_lines(&w_list, sel, 1);
		show_uid = sel_uid;
		if (cur_msg && !reader_missing && cur_uid == sel_uid)
			show_step = reader_half() == 1 ? 2 : reader_half() == 2 ? 3 : 0;
		else
			show_step = 1;
		return;
	}
	show_step = 0;
	/* the row the user chose highlighted first, then the message shown
	   (decided 4 Nov 2026: the item is selected before the action behind
	   it); the row drawn again only if reading it changed its look */
	win_redraw_lines(&w_list, sel, 1);
	show_sel();
	if (open)
		reader_window();
}

/* the message waiting to be shown: it is, unless the selection moved
   from it or the list was made again */
int list_show_waiting(void)
{
	return show_step != 0;
}

void list_show_later(int all)
{
	if (!cur_folder || sel < 0 || sel >= nview || cur_folder->h[view[sel]].uid != show_uid) {
		show_step = 0;	/* the list was made again: nothing waits */
		return;
	}
	if (show_step == 1) {
		show_step = reader_show_begin(&cur_folder->h[view[sel]]) ? 2 : 0;
		if (!all || !show_step)
			return;
	}
	if (show_step == 2) {
		reader_show_layout();
		show_step = 3;
		if (!all)
			return;
	}
	show_step = 0;
	reader_show_draw();
	win_redraw_lines(&w_list, sel, 1);
	list_titles();
	folders_build();
	menu_update();	/* its commands (Save attachment, Print): no click or command came after it */
}

/* Shift+click: this one in or out of the selection; Control+click: all
   from the last clicked one to this one */
static void mark_click(long i, short kstate)
{
	long a, b, k;
	if (i < 0 || i >= nview)
		return;
	if (!nmarks && sel >= 0 && sel < nview)
		mark_set(sel, 1);		/* the message shown so far comes along */
	if ((kstate & K_CTRL) && anchor >= 0 && anchor < nview) {
		a = anchor < i ? anchor : i;
		b = anchor < i ? i : anchor;
		for (k = a; k <= b; k++)
			mark_set(k, 1);
	} else {
		mark_set(i, !marked(i));
		anchor = i;
	}
	sel = i;
	sel_uid = cur_folder->h[view[i]].uid;
	if (nmarks == 1) {
		/* back to one: show it */
		long only = 0;
		for (k = 0; k < nview; k++)
			if (marked(k))
				only = k;
		nmarks = 0;
		select_row(only, 0);
		return;
	}
	reader_selection(nmarks);
	win_redraw(&w_list, 0);
	list_titles();
	menu_update();
}

void list_select_all(void)
{
	long k;
	fresh();
	if (!cur_folder || nview < 2)
		return;
	for (k = 0; k < nview; k++)
		mark_set(k, 1);
	reader_selection(nmarks);
	win_redraw(&w_list, 0);
	list_titles();
	menu_update();
}

/* ---------------- dragging messages onto a folder ----------------
 * A press on a message that moves before the button comes up drags it,
 * or the whole selection when it is part of one, to a folder of the
 * folder pane: an outline follows the mouse, the folder under it that can
 * take them is lit, and letting go there moves them as Move to does. Esc,
 * Undo or the right button stops the drag; let go anywhere else and
 * nothing happens. */
static void xor_rect(GRECT *r, int filled)
{
	short p[10];
	p[0] = p[6] = p[8] = r->x;
	p[1] = p[3] = p[9] = r->y;
	p[2] = p[4] = r->x + r->w - 1;
	p[5] = p[7] = r->y + r->h - 1;
	graf_mouse(M_OFF, 0);
	if (filled) {
		short q[4];
		q[0] = r->x;
		q[1] = r->y;
		q[2] = r->x + r->w - 1;
		q[3] = r->y + r->h - 1;
		vr_recfl(vdi_h, q);
	} else {
		v_pline(vdi_h, 5, p);
	}
	graf_mouse(M_ON, 0);
}

/* the outline: one row's, two stacked for several messages */
static void xor_drag(GRECT *b, int several)
{
	xor_rect(b, 0);
	if (several) {
		GRECT c = *b;
		c.x += 3;
		c.y += 3;
		xor_rect(&c, 0);
	}
}

/* 1 when the press on row i became a drag (done, or stopped) */
static int drag_messages(long i, short mx, short my)
{
	short x = mx, y = my, b, k, held, stop = 0, offx, offy;
	int several = nmarks > 1 && marked(i);
	GRECT box, scr, lit;
	FINFO *target = 0;
	unsigned long *u;
	long n;
	/* a click, unless the mouse moves with the button down */
	for (;;) {
		graf_mkstate(&x, &y, &b, &k);
		if (!(b & 1))
			return 0;
		if (x - mx >= CLICK_SLOP || mx - x >= CLICK_SLOP || y - my >= CLICK_SLOP || my - y >= CLICK_SLOP)	/* the family's 4 pixels (W21) */
			break;
		evnt_timer_(10);
	}
	/* the row dragged is selected first, highlighted at once and shown
	   after the drag (decided 4 Nov 2026) */
	if (!several && i != sel) {
		later = 1;
		select_row(i, 0);
	}
	/* the outline rides below and right of the pointer, clear of the
	   folder it points at */
	box.w = 16 * cw;
	box.h = ch;
	offx = -12;
	offy = -(ch * 3 / 4);
	scr.x = scr.y = 0;
	scr.w = scr_w;
	scr.h = scr_h;
	wind_update(BEG_UPDATE);
	wind_update(3);			/* the mouse is ours */
	graf_mouse(FLAT_HAND, 0);
	clip_on(&scr);
	vswr_mode(vdi_h, 3);		/* XOR */
	vsl_color(vdi_h, 1);
	vsf_interior(vdi_h, 1);
	vsf_color(vdi_h, 1);
	box.x = x - offx;
	box.y = y - offy;
	xor_drag(&box, several);
	do {
		AEVENT ev;
		short msg[8];
		GRECT row;
		FINFO *t;
		if (evnt_multi_(MU_KEYBD | MU_TIMER, 0, 0, 0, 10, msg, &ev) & MU_KEYBD) {
			short sc = KEY_SCAN(ev.kreturn);
			if (sc == 0x01 || sc == 0x61)
				stop = 1;	/* Esc, Undo */
		}
		graf_mkstate(&x, &y, &b, &k);
		held = b & 1;
		if (b & 2)
			stop = 1;		/* the right button */
		t = stop ? 0 : folders_drop_target(x, y, &row);
		if (x - offx != box.x || y - offy != box.y || t != target) {
			xor_drag(&box, several);
			if (target)
				xor_rect(&lit, 1);
			box.x = x - offx;
			box.y = y - offy;
			target = t;
			lit = row;
			if (target)
				xor_rect(&lit, 1);
			if (!stop)
				xor_drag(&box, several);
		}
	} while (held && !stop);
	if (!stop)
		xor_drag(&box, several);
	if (target)
		xor_rect(&lit, 1);
	vswr_mode(vdi_h, 1);
	attr_forget();
	graf_mouse(ARROW, 0);
	wind_update(2);
	wind_update(END_UPDATE);
	if (stop || !target)
		return 1;
	if (several) {
		u = list_targets(&n);
	} else {
		u = malloc(sizeof(*u));
		n = 1;
		if (u)
			u[0] = cur_folder->h[view[i]].uid;
	}
	if (u)
		move_messages(u, n, target);
	return 1;
}

static void click(WIN *w, short mx, short my, short clicks, short kstate)
{
	long i;
	fresh();
	if (my < w->work.y + find_row_h()) {
		find_click(mx, my);
		return;
	}
	if (my < w->work.y + w->head_h)
		return;
	i = w->top + (my - w->work.y - w->head_h) / ch;
	if (i == nview && more) {
		/* "Load more": done on the release over it (5.8) */
		GRECT r;
		short dx, dy;
		r.x = w->work.x;
		r.y = w->work.y + w->head_h + (short)((i - w->top) * ch);
		r.w = w->work.w;
		r.h = ch;
		if (press_track(&r, mx, my, 0, ui_press_message, &dx, &dy) == PRESS_IN)
			load_more();
		return;
	}
	if (kstate & (K_LSHIFT | K_RSHIFT | K_CTRL)) {
		mark_click(i, kstate);
		return;
	}
	if (clicks < 2 && i >= 0 && i < nview) {
		/* a single press: the row highlighted at once, its message shown
		   in the next turns, as a key does (decided 4 Nov 2026: the item
		   chosen is selected before the action behind it); held and moved,
		   a drag onto a folder (press_track: 5.8, W24). A row of several
		   selected keeps them for the drag, and is chosen alone on release */
		GRECT r;
		short dx, dy;
		int keep = nmarks > 1 && marked(i);
		r.x = w->work.x;
		r.y = w->work.y + w->head_h + (short)((i - w->top) * ch);
		r.w = w->work.w;
		r.h = ch;
		if (!keep) {
			later = 1;
			select_row(i, 0);
			later = 0;
		}
		switch (press_track(&r, mx, my, 0, ui_press_message, &dx, &dy)) {
		case PRESS_DRAG:
			drag_messages(i, mx, my);
			break;
		case PRESS_IN:
			if (keep) {
				later = 1;
				select_row(i, 0);
				later = 0;
			}
			break;
		}
		return;
	}
	later = 0;
	select_row(i, clicks > 1);	/* the double click: the message opened */
}

/* the message menu, shared with the reader */
void message_menu(short mx, short my, int with_open)
{
	HDR *h = list_current();
	int imap = cur_finfo && !cur_finfo->local, shown;
	const char *lab[14];
	short cmd[14], n = 0, r;
	fresh();
	if (nmarks > 1) {
		/* for all the selected messages */
		static const char *blab[] = { "Mark as read", "Mark as unread   ^J", "Flag             ^G",
					      "-", "Move to...       ^M", "Download again", "-", "Print...         ^P",
					      "-", "Delete          Del" };
		static const short bcmd[] = { C_MARKREAD, C_UNREAD, C_FLAG, 0, C_MOVE, C_REFETCH, 0, C_PRINT, 0, C_DELETE };
		const char *l[10];
		memcpy(l, blab, sizeof(l));
		if (!imap)
			l[5] = "~Download again";
		r = popup_m(mx, my, l, 10);
		if (r >= 0 && bcmd[r]) {
			if (!popup_put_back)	/* not the menu's ghost while it works */
				win_redraw_area(&popup_area);
			ui_command(bcmd[r]);
		}
		return;
	}
	/* a message that didn't come (or came wrong) still has the menu, to
	   download it again */
	if (!h && cur_folder)
		h = fold_get(cur_folder, cur_uid);
	if (!h)
		return;
	shown = cur_msg && cur_uid == h->uid;
	if (with_open) {
		lab[n] = "Open";
		cmd[n++] = -1;
	}
	lab[n] = shown ? "Reply            ^R" : "~Reply            ^R";
	cmd[n++] = C_REPLY;
	lab[n] = shown ? "Reply to all    \x01^R" : "~Reply to all    \x01^R";
	cmd[n++] = C_REPLYALL;
	lab[n] = shown ? "Forward         \x01^F" : "~Forward         \x01^F";
	cmd[n++] = C_FORWARD;
	lab[n] = "-";
	cmd[n++] = 0;
	lab[n] = (h->flags & MF_SEEN) ? "Mark as unread   ^J" : "Mark as read";
	cmd[n++] = (h->flags & MF_SEEN) ? C_UNREAD : C_MARKREAD;
	lab[n] = (h->flags & MF_FLAGGED) ? "Remove the flag  ^G" : "Flag             ^G";
	cmd[n++] = C_FLAG;
	lab[n] = "Move to...       ^M";
	cmd[n++] = C_MOVE;
	lab[n] = imap ? "Download again" : "~Download again";
	cmd[n++] = C_REFETCH;
	lab[n] = "-";
	cmd[n++] = 0;
	if (shown && cur_msg->nparts > 1) {
		lab[n] = "Save all attachments...";
		cmd[n++] = C_SAVEALL;
	}
	lab[n] = "Print...         ^P";
	cmd[n++] = C_PRINT;
	lab[n] = "-";
	cmd[n++] = 0;
	lab[n] = "Delete          Del";
	cmd[n++] = C_DELETE;
	r = popup_m(mx, my, lab, n);
	if (r < 0)
		return;
	if (cmd[r] == -1) {
		if (!shown)
			reader_show(h);
		reader_window();	/* Open: the message in its own window, as a double click */
	} else if (cmd[r]) {
		if (!popup_put_back)
			win_redraw_area(&popup_area);
		ui_command(cmd[r]);
	}
}

/* Insert's menu at the selected row's top left (D17) */
static void insert_at(WIN *w, short *x, short *y)
{
	if (sel >= w->top && sel < w->top + win_rows(w)) {
		*x = w->work.x;
		*y = w->work.y + w->head_h + (short)((sel - w->top) * ch);
	}
}

static void rclick(WIN *w, short mx, short my)
{
	long i;
	fresh();
	if (my < w->work.y + w->head_h)
		return;
	i = w->top + (my - w->work.y - w->head_h) / ch;
	if (i < 0 || i >= nview)
		return;
	if (nmarks && marked(i)) {
		message_menu(mx, my, 0);	/* for the whole selection */
		return;
	}
	if (cur_folder->h[view[i]].uid != cur_uid || !cur_msg)
		select_row(i, 0);
	message_menu(mx, my, 1);
}

static int key(WIN *w, short kstate, short k)
{
	short scan = KEY_SCAN(k), sh = key_shift(kstate, k) != 0;	/* Shift as the busy AES leaves it */
	long rows = win_rows(w), page = rows > 1 ? rows - 1 : 1;	/* a page keeps a row (W5) */
	fresh();
	switch (scan) {
	case 0x48:	/* up (shift: page) */
		later = 1;
		select_row(sel < 0 ? 0 : sel - (sh ? page : 1), 0);
		later = 0;
		return 1;
	case 0x50:	/* down */
		later = 1;
		select_row(sel < 0 ? 0 : sel + (sh ? page : 1), 0);
		later = 0;
		return 1;
	case 0x47:	/* Clr/Home: first, shift: last */
		later = 1;
		select_row(sh ? nview - 1 : 0, 0);
		later = 0;
		return 1;
	case 0x1c:	/* Return: read it (or load more, on that row) */
	case 0x72:
		select_row(sel < 0 ? 0 : sel, 1);
		return 1;
	}
	return 0;
}

/* the tooltip over a name or a subject the list cuts short: all of it
   (decided 27 Oct 2026) */
int list_tip(short mx, short my, char *out, int size)
{
	WIN *w = &w_list;
	short cols = TEXT_COLS(w->work.w), c_from, c_subj, c_date, x0 = TEXT_X(w->work.x);
	short y0 = w->work.y + w->head_h, xs, xd;
	char name[64];
	const char *t;
	long i;
	HDR *h;
	if (!cur_folder || w->work.w <= 0 || mx < w->work.x || mx >= w->work.x + w->work.w || my < y0 ||
	    my >= w->work.y + w->work.h)
		return 0;
	fresh();
	i = w->top + (my - y0) / ch;
	if (i < 0 || i >= nview)
		return 0;
	h = &cur_folder->h[view[i]];
	columns(cols, &c_from, &c_subj, &c_date);
	xs = x0 + COL8(MK + 1 + c_from);
	xd = x0 + COL8(MK + 1 + c_from + c_subj);
	if (mx >= x0 + COL8(MK) && mx < xs) {
		row_name(h, show_to() ? h->to : h->from, name, sizeof(name), 0);
		if ((long)strlen(name) <= c_from)
			return 0;
		t = name;
	} else if (mx >= xs && mx < xd) {
		if ((long)strlen(h->subject) <= c_subj - 1)
			return 0;
		t = h->subject;
	} else {
		return 0;
	}
	str_copy(out, t, size);
	return 1;
}

void list_init(void);
void list_init(void)
{
	w_list.h = -1;
	w_list.pane = 1;
	w_list.draw = draw;
	w_list.click = click;
	w_list.rclick = rclick;
	w_list.insert_at = insert_at;
	w_list.key = key;
	strcpy(w_list.title, "Messages");
}

/* EContact's names came, or changed */
void list_names_came(void)
{
	long i, rows = win_rows(&w_list) + 1;
	unsigned long was[NPEND];
	int n = npend, k;
	if (!cur_folder || !n)
		return;
	memcpy(was, pend, n * sizeof(*was));
	npend = 0;		/* drawing again asks again for what is still out */
	fresh();
	for (i = w_list.top; i < nview && i < w_list.top + rows; i++) {
		HDR *h = &cur_folder->h[view[i]];
		const char *who = show_to() ? h->to : h->from, *known;
		char name[64], mail[PEOPLE_ADDR];
		for (k = 0; k < n && was[k] != h->uid; k++)
			;
		if (k == n)
			continue;
		addr_split(who ? who : "", name, sizeof(name), mail, sizeof(mail));
		known = mail[0] ? people_name(mail) : 0;
		if (!known)
			pend_add(h->uid);	/* not yet */
		else if (*known)
			win_redraw_lines(&w_list, i, 1);
	}
}

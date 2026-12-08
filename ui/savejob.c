/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * savejob.c - saving attachments to disk, with the family's progress bar
 * (the guidelines 5.9; decided 8 Dec 2026: as EWeb has it, the blue line).
 *
 * While a save runs, a status strip lies along the foot of the window it
 * was asked from (the main window, or the message's own window): a rule
 * above, the words on the system font 8 pixels in, and the 5.9 line along
 * its foot, filling left to right for the whole job, drawn only where it
 * grew (the Speed rule), at most four times a second. The strip is drawn
 * over the panes and taken away again when the job ends (the area under
 * it drawn once), so nothing is laid out twice. The info line says what
 * runs and that Esc stops it (6.3), and then the result.
 *
 * An attachment in the message is written a piece at a time; one left on
 * the server comes a piece at a time through mail_part_to_file, its bytes
 * through mail_bytes. One bar for the job (5.9): Save all attachments'
 * bar runs over every file, its words name the one being written.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "theme.h"
#include "../src/mail.h"
#include "../src/plat.h"
#include "util.h"
#include "progbar.h"
#include "busy.h"
#include "savejob.h"

#define SJ_PIECE 16384L		/* written between two looks at Esc */

char sj_err[120];
int sj_stopped;

static short sj_h = -1;		/* the window the strip is in; -1 none */
static GRECT sj_r;		/* the strip */
static short sj_bar;		/* the line's height */
static short sj_fill;		/* the bar drawn, 0..PB_FULL */
static short sj_n, sj_k;	/* files in the job, the one being written (1..) */
static long sj_total, sj_done, sj_cur, sj_got;
static unsigned long sj_t0, sj_last;
static char sj_name[40], sj_words[120];
static int sj_said;		/* the next file named already (sj_about) */

static int cut(GRECT *a, const GRECT *b)
{
	short x2 = a->x + a->w, y2 = a->y + a->h;
	if (b->x > a->x)
		a->x = b->x;
	if (b->y > a->y)
		a->y = b->y;
	if (b->x + b->w < x2)
		x2 = b->x + b->w;
	if (b->y + b->h < y2)
		y2 = b->y + b->h;
	a->w = x2 - a->x;
	a->h = y2 - a->y;
	return a->w > 0 && a->h > 0;
}

/* what = 4 the ground and the rule, 1 the words, 2 the bar from..sj_fill;
   the clip is set */
static void draw(int what, short from)
{
	GRECT t = sj_r;
	if (what & 4) {
		fill(&sj_r, pen[P_PANEL]);
		hline(sj_r.x, sj_r.x + sj_r.w - 1, sj_r.y);
	} else if (what & 1) {
		t.y = sj_r.y + 1;
		t.h = sj_r.h - 1 - sj_bar;
		fill(&t, pen[P_PANEL]);
	}
	if (what & (1 | 4))
		text_pen_at(pen[P_TEXT], sj_r.x + 8, sj_r.y + 2, sj_words, (long)strlen(sj_words),
			    (short)((sj_r.w - 16) / cw), 0);
	if ((what & (2 | 4)) && sj_fill > from) {
		progbar_fill(vdi_h, sj_r.x, sj_r.y + sj_r.h - sj_bar, sj_r.w, sj_bar, from, sj_fill);
		attr_forget();
	}
}

/* drawn through the window's rectangle list */
static void paint(int what, short from)
{
	GRECT r;
	if (sj_h < 0)
		return;
	wind_update(BEG_UPDATE);
	graf_mouse(M_OFF, 0);
	wind_get(sj_h, WF_FIRSTXYWH, &r.x, &r.y, &r.w, &r.h);
	while (r.w > 0 && r.h > 0) {
		if (cut(&r, &sj_r)) {
			clip_on(&r);
			draw(what, from);
		}
		wind_get(sj_h, WF_NEXTXYWH, &r.x, &r.y, &r.w, &r.h);
	}
	clip_off();
	graf_mouse(M_ON, 0);
	wind_update(END_UPDATE);
}

/* a redraw of window h, clip c set: the strip over it again (win.c) */
static void overlay(short h, GRECT *c)
{
	GRECT r = sj_r;
	if (h != sj_h || !cut(&r, c))
		return;
	clip_on(&r);
	draw(4 | 1 | 2, 0);
	clip_on(c);
}

/* the words and the bar, as far as the job has come; force: now, else at
   most every 250 ms */
static void show(int force)
{
	char got[24], all[24], left[32], head[24];
	long done = sj_done + sj_got, pm;
	short fill, old;
	if (!force && pf_ms() - sj_last < 250)
		return;
	sj_last = pf_ms();
	if (done >= sj_total) {
		done = sj_total;
		pm = 1000;
		fill = PB_FULL;		/* the whole job done: the bar full */
	} else {
		pm = done / (sj_total / 1000 + 1);
		fill = (short)(done / (sj_total / PB_FULL + 1));
	}
	mail_size_text(done, got, sizeof(got));
	mail_size_text(sj_total, all, sizeof(all));
	left[0] = 0;
	{
		/* D35: "2 min left", once the job has run 3 s and a minute or more is left */
		unsigned long ran = pf_ms() - sj_t0;
		if (ran >= 3000 && pm > 0 && pm < 1000) {
			unsigned long l = ran / (unsigned long)pm * (unsigned long)(1000 - pm);
			if (l >= 60000UL)
				snprintf(left, sizeof(left), ", %lu min left", (l + 59999UL) / 60000UL);
		}
	}
	head[0] = 0;
	if (sj_n > 1)
		snprintf(head, sizeof(head), "%d of %d: ", sj_k, sj_n);
	{
		char w[sizeof(sj_words)];
		snprintf(w, sizeof(w), "Saving %s%s  %ld%%  %s of %s%s", head, sj_name, pm / 10, got, all, left);
		old = sj_fill;
		sj_fill = fill;
		if (strcmp(w, sj_words)) {
			str_copy(sj_words, w, sizeof(sj_words));
			paint(1 | 2, old);
		} else if (fill > old)
			paint(2, old);
	}
}

static void info(void)
{
	if (sj_n > 1)
		statusf("Saving %d attachments...   (Esc stops)", sj_n);
	else
		status("Saving the attachment...   (Esc stops)");
}

/* done of total bytes of the file: its share of the job's total */
static void bytes(long done, long total)
{
	long pm = total > 0 ? done / (total / 1000 + 1) : 0;
	if (pm > 1000)
		pm = 1000;
	sj_got = sj_cur / 1000 * pm;
}

/* a download's (mail_bytes), at mail.c's own pace: every 250 ms */
static void net_bytes(long done, long total)
{
	bytes(done, total);
	info();			/* the folder's selection may have said something else */
	show(1);
}

void sj_begin(long total, short nfiles)
{
	WIN *top = win_topmost();
	GRECT w;
	char t[80];
	sj_total = total > 0 ? total : 1;
	sj_n = nfiles;
	sj_k = 0;
	sj_done = sj_got = sj_cur = 0;
	sj_fill = 0;
	sj_words[0] = 0;
	sj_err[0] = 0;
	sj_stopped = 0;
	sj_said = 0;
	sj_t0 = sj_last = pf_ms();
	sj_h = -1;
	conn_stop = 0;		/* a stop is for one job */
	busy(1);
	info();
	if (top == &w_readwin && w_readwin.h > 0 && !w_readwin.iconified) {
		sj_h = w_readwin.h;
		w = w_readwin.work;
	} else if (win_main_work(&w))
		sj_h = main_h;
	if (sj_h < 0)
		return;		/* no window to show it in: the info line alone */
	sj_bar = ch >= 16 ? 3 : 2;
	sj_r.x = w.x;
	sj_r.w = w.w;
	sj_r.h = ch + (ch >= 16 ? 7 : 5);
	sj_r.y = w.y + w.h - sj_r.h;
	if (w.h < 3 * sj_r.h) {
		sj_h = -1;
		return;
	}
	progbar_pens(vdi_h, pen[P_PANEL]);
	win_overlay = overlay;
	paint(4, 0);
	snprintf(t, sizeof(t), "SAVEJOB strip %d %d %d %d\n", sj_r.x, sj_r.y, sj_r.w, sj_r.h);
	nf_debug(t);
}

/* the next file's name in the words */
static void next(const char *name, long size)
{
	if (!sj_said)
		sj_k++;
	sj_said = 0;
	sj_cur = size > 0 ? size : 1;
	sj_got = 0;
	str_copy(sj_name, name[0] ? name : "attachment", sizeof(sj_name));
	show(1);
}

void sj_about(const char *name)
{
	next(name, 1);
	sj_said = 1;
}

void sj_skip(long size)
{
	if (!sj_said)
		sj_k++;
	sj_said = 0;
	sj_done += size > 0 ? size : 1;
	show(1);
}

int sj_part(short i, const char *path, const char *name)
{
	MIMEPART *p = &cur_msg->parts[i];
	int ok = 0;
	next(name, p->size);
	if (p->left) {
		mail_err[0] = 0;
		mail_bytes = net_bytes;
		ok = cur_folder && mail_part_to_file(cur_folder, cur_uid, p->left, p->enc, p->size, path);
		mail_bytes = 0;
		info();		/* mail.c's progress ended with the line empty */
		if (!ok) {
			if (conn_stop)
				sj_stopped = 1;
			else
				str_copy(sj_err, mail_err[0] ? mail_err : "Can't save the attachment.", sizeof(sj_err));
		}
	} else {
		long len, off, k;
		char *data = mime_part_data(cur_raw, p, &len);
		int h;
		if (!data) {
			str_copy(sj_err, "Not enough memory|for the attachment.", sizeof(sj_err));
		} else if ((h = pf_open(path, PF_WRITE)) < 0) {
			snprintf(sj_err, sizeof(sj_err), "Can't write|%s", path);
		} else {
			ok = 1;		/* sj_cur stays the estimate: its share of the job's total */
			for (off = 0; off < len; off += k) {
				k = len - off > SJ_PIECE ? SJ_PIECE : len - off;
				if (pf_write(h, data + off, k) != k) {
					snprintf(sj_err, sizeof(sj_err), "Can't write|%s|Is the disk full?", path);
					ok = 0;
					break;
				}
				bytes(off + k, len);
				show(0);
				busy_idle();		/* Esc and Undo, the AES's redraws */
				if (conn_stop && off + k < len) {
					sj_stopped = 1;
					ok = 0;
					break;
				}
			}
			pf_close(h);
			if (!ok)
				pf_remove(path);	/* never half a file */
		}
		free(data);
	}
	if (ok) {
		sj_done += sj_cur;
		sj_got = 0;
		show(1);
	}
	{
		char t[80];
		snprintf(t, sizeof(t), "SAVEJOB part %d of %d %s fill %d\n", sj_k, sj_n, ok ? "saved" : "failed", sj_fill);
		nf_debug(t);
	}
	return ok;
}

void sj_end(void)
{
	short h = sj_h;
	GRECT r = sj_r;
	win_overlay = 0;
	sj_h = -1;
	busy(0);
	status("");
	if (h < 0)
		return;
	if (h == main_h)
		win_redraw_area(&r);
	else
		win_redraw(&w_readwin, &r);
	nf_debug("SAVEJOB end\n");
}

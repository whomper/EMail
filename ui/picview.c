/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * picview.c - a picture in a plain window (picview.h).
 *
 * The picture is made once, in the screen's own form, as large as it is
 * shown, and every redraw is one raster copy of the part in the clip
 * (vro_cpyfm), the theme's ground round it filled only where the picture
 * isn't, so no pixel is drawn twice. On the ST's own planes (TOS's VDI, and
 * any VDI saying "interleaved") and in true colour the overlay makes it in
 * that form and its rows are drawn into the window as they come; otherwise
 * (a card's packed 8 bits) it is made in the standard form and turned
 * (vr_trnfm) at the end. On 256 colours a picture may have up to 64
 * colours of its own in pens 192-255, held only while its window is on top.
 *
 * While it is made, the family's progress bar (5.9) runs along the foot of
 * the window, drawn only where it grew, and stop() is called between
 * pieces. A window smaller than the picture gets panebar's bars, in steps
 * of 8 pixels.
 */
#include <string.h>
#include <stdlib.h>
#include "gem.h"
#include "gemui.h"
#include "theme.h"
#include "progbar.h"
#include "panebar.h"
#include "picpens.h"
#include "scrpens.h"
#include "pic.h"
#include "picview.h"

#define STEP 8			/* the bars' unit, in pixels */
#define BAR_H 4			/* the progress bar's height */

static PICVIEW *cur;		/* the one in pb_click's callbacks */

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

/* where the picture lies on the screen (centred in the view when smaller) */
static GRECT placed(const PICVIEW *v)
{
	GRECT p;
	p.w = v->w;
	p.h = v->h;
	p.x = v->w < v->view.w ? v->view.x + (v->view.w - v->w) / 2 : v->view.x - v->x0;
	p.y = v->h < v->view.h ? v->view.y + (v->view.h - v->h) / 2 : v->view.y - v->y0;
	return p;
}

/* the view and the bars, for work */
static void layout(PICVIEW *v)
{
	short bw = pb_width(), vw = v->work.w, vh = v->work.h, k;
	v->bars = 0;
	for (k = 0; k < 2; k++) {
		if (!(v->bars & 2) && v->w > vw) {
			v->bars |= 2;
			vh = v->work.h - bw;
		}
		if (!(v->bars & 1) && v->h > vh) {
			v->bars |= 1;
			vw = v->work.w - bw;
		}
	}
	v->view = v->work;
	v->view.w = vw;
	v->view.h = vh;
	if (v->x0 > v->w - vw)
		v->x0 = v->w - vw;
	if (v->y0 > v->h - vh)
		v->y0 = v->h - vh;
	if (v->x0 < 0 || v->w <= vw)
		v->x0 = 0;
	if (v->y0 < 0 || v->h <= vh)
		v->y0 = 0;
	v->x0 -= v->x0 % STEP;
	v->y0 -= v->y0 % STEP;
	memset(&v->vb, 0, sizeof(v->vb));
	memset(&v->hb, 0, sizeof(v->hb));
	if (v->bars & 1) {
		v->vb.r.x = v->work.x + vw;
		v->vb.r.y = v->work.y;
		v->vb.r.w = bw;
		v->vb.r.h = vh;
		v->vb.total = (v->h + STEP - 1) / STEP;
		v->vb.shown = vh / STEP;
		v->vb.top = v->y0 / STEP;
	}
	if (v->bars & 2) {
		v->hb.r.x = v->work.x;
		v->hb.r.y = v->work.y + vh;
		v->hb.r.w = vw;
		v->hb.r.h = bw;
		v->hb.total = (v->w + STEP - 1) / STEP;
		v->hb.shown = vw / STEP;
		v->hb.top = v->x0 / STEP;
		v->hb.across = 1;
	}
}

void picview_sized(PICVIEW *v)
{
	layout(v);
}

/* the picture's rows from..to - 1 copied to the screen inside clip c */
static void copy(PICVIEW *v, const GRECT *c, long from, long to)
{
	GRECT p = placed(v), r;
	MFDB scr;
	short pxy[8];
	r = p;
	r.y = p.y + (short)from;
	r.h = (short)(to - from);
	if (!v->pic.fd_addr || v->pic.fd_stand || !cut(&r, c) || !cut(&r, &v->view))
		return;
	memset(&scr, 0, sizeof(scr));
	pxy[0] = r.x - p.x;
	pxy[1] = r.y - p.y;
	pxy[2] = pxy[0] + r.w - 1;
	pxy[3] = pxy[1] + r.h - 1;
	pxy[4] = r.x;
	pxy[5] = r.y;
	pxy[6] = r.x + r.w - 1;
	pxy[7] = r.y + r.h - 1;
	vro_cpyfm(v->vdi, 3, pxy, &v->pic, &scr);	/* S_ONLY */
}

/* the ground round the picture, in c (the clip is set) */
static void ground(PICVIEW *v, const GRECT *c)
{
	GRECT p = placed(v), a, view = v->view;
	short g = pen[P_PANEL];
	if (!cut(&view, c))
		return;
	cut(&p, &view);
	/* above, below, left, right of the picture: four boxes at most */
	a = view;
	a.h = p.y - view.y;
	if (a.h > 0)
		fill(&a, g);
	a.y = p.y + p.h;
	a.h = view.y + view.h - a.y;
	if (a.h > 0)
		fill(&a, g);
	a.y = p.y;
	a.h = p.h;
	a.w = p.x - view.x;
	if (a.w > 0 && a.h > 0)
		fill(&a, g);
	a.x = p.x + p.w;
	a.w = view.x + view.w - a.x;
	if (a.w > 0 && a.h > 0)
		fill(&a, g);
}

/* the progress bar from..v->fill along the view's foot */
static void bar(PICVIEW *v, const GRECT *c, short from)
{
	GRECT r = v->view;
	r.y = v->view.y + v->view.h - BAR_H;
	r.h = BAR_H;
	if (v->fill <= from || !cut(&r, c))
		return;
	clip_on(&r);
	progbar_fill(v->vdi, v->view.x, v->view.y + v->view.h - BAR_H, v->view.w, BAR_H, from, v->fill);
	clip_on((GRECT *)c);
}

void picview_draw(PICVIEW *v, const GRECT *clip)
{
	GRECT c = *clip, k;
	long made = v->job ? v->made : v->h;
	ground(v, &c);
	if (v->pic.fd_addr && !v->pic.fd_stand)
		copy(v, &c, 0, made);
	if (made < v->h) {
		/* the rows not made yet: the ground */
		GRECT p = placed(v);
		p.y += (short)made;
		p.h -= (short)made;
		if (cut(&p, &v->view) && cut(&p, &c))
			fill(&p, pen[P_PANEL]);
	}
	if (v->job)
		bar(v, &c, 0);
	if (v->bars & 1)
		pb_draw(&v->vb, &c);
	if (v->bars & 2)
		pb_draw(&v->hb, &c);
	if (v->bars == 3) {
		/* the corner between the bars: their ground (pb_corner would keep
		   one more of panebar's functions in a program that has none) */
		k.x = v->vb.r.x;
		k.y = v->hb.r.y;
		k.w = v->vb.r.w;
		k.h = v->hb.r.h;
		if (cut(&k, &c))
			fill(&k, pen[P_PANEL]);
	}
}

/* what = 1 rows from..to, 2 the bar from from, 4 everything, through the
   window's rectangle list */
static void paint(PICVIEW *v, int what, long from, long to)
{
	GRECT r;
	if (v->wh <= 0)
		return;
	wind_update(BEG_UPDATE);
	graf_mouse(M_OFF, 0);
	wind_get(v->wh, WF_FIRSTXYWH, &r.x, &r.y, &r.w, &r.h);
	while (r.w > 0 && r.h > 0) {
		if (cut(&r, &v->work)) {
			clip_on(&r);
			if (what & 4)
				picview_draw(v, &r);
			else {
				if (what & 1)
					copy(v, &r, from, to);
				if (what & 2)
					bar(v, &r, (short)from);
			}
		}
		wind_get(v->wh, WF_NEXTXYWH, &r.x, &r.y, &r.w, &r.h);
	}
	clip_off();
	graf_mouse(M_ON, 0);
	wind_update(END_UPDATE);
}

static void job_rows(void *u, int32_t y)
{
	PICVIEW *v = u;
	long from = v->made;
	short old = v->fill, f;
	v->made = y;
	if (v->form != PV_STANDARD && y > from)
		paint(v, 1, from, y);
	f = (short)((long)y * PB_FULL / (v->h ? v->h : 1));
	if (f > old) {
		v->fill = f;
		paint(v, 2, old, 0);
	}
}

static void job_pens(void *u, int n, const int16_t rgb[][3])
{
	PICVIEW *v = u;
	int i;
	if (n > PICPENS_MAX)
		n = PICPENS_MAX;
	for (i = 0; i < n; i++) {
		v->own_rgb[i][0] = rgb[i][0];
		v->own_rgb[i][1] = rgb[i][1];
		v->own_rgb[i][2] = rgb[i][2];
	}
	v->own = (short)n;
	if (n > 0 && (v->wh <= 0 || picpens_on_top(v->wh)))
		picpens_take(v->vdi, n, (const short (*)[3])v->own_rgb);
}

static int job_poll(void *u)
{
	PICVIEW *v = u;
	return !(v->stop && v->stop());
}

static long take_bytes;		/* the picture's, for job_take */

static int job_take(void *u)
{
	PICVIEW *v = u;
	if (!v->pic.fd_addr && !(v->pic.fd_addr = calloc(1, take_bytes)))
		return 0;
	v->job->out = v->pic.fd_addr;
	return 1;
}

int picview_probe(PICVIEW *v, const char *path, short maxw, short maxh, int *why)
{
	int32_t w, h;
	*why = 0;
	strncpy(v->path, path, sizeof(v->path) - 1);
	v->path[sizeof(v->path) - 1] = 0;
	if (!v->ovl->probe(v->path, &v->kind, &v->fw, &v->fh, why))
		return 0;
	w = v->fw;
	h = v->fh;
	/* its own size, or made smaller to fit (never larger) */
	if (w > maxw || h > maxh) {
		if (w * maxh > h * maxw) {
			h = h * maxw / w;
			w = maxw;
		} else {
			w = w * maxh / h;
			h = maxh;
		}
	}
	v->w = (short)(w > 0 ? w : 1);
	v->h = (short)(h > 0 ? h : 1);
	return 1;
}

int picview_make(PICVIEW *v, int *why)
{
	PV_JOB *j;
	long bytes;
	int ok, i;
	*why = 0;
	if (!(j = calloc(1, sizeof(*j)))) {
		*why = PIC_MEMORY;
		return 0;
	}
	j->size = sizeof(*j);
	j->path = v->path;
	j->planes = planes;
	j->w = v->w;
	j->h = v->h;
	j->wdwidth = (short)((v->w + 15) / 16);
	if (planes <= 8) {
		short info[272];
		/* the ST's own planes unless the VDI says otherwise (a card) */
		j->form = vq_scrninfo(v->vdi, info) && info[0] != 0 ? PV_STANDARD : PV_INTERLEAVED;
		scr_pens(v->vdi, planes, j->rgb);
		bytes = (long)j->wdwidth * 2 * planes;
		if (planes == 8) {
			j->own = PICPENS_MAX;
			for (i = 0; i < PICPENS_MAX; i++)
				j->own_reg[i] = (uint8_t)scr_pen_reg(PICPENS_FIRST + i, 8);
		}
	} else {
		j->form = PV_TRUECOLOUR;
		j->info_ok = vq_scrninfo(v->vdi, j->info) != 0;
		bytes = (long)j->wdwidth * 16 * (planes == 32 ? 4 : planes == 24 ? 3 : 2);
	}
	v->form = j->form;
	memset(&v->pic, 0, sizeof(v->pic));
	take_bytes = bytes * v->h;
	v->pic.fd_w = j->wdwidth * 16;
	v->pic.fd_h = v->h;
	v->pic.fd_wdwidth = j->wdwidth;
	v->pic.fd_nplanes = planes;
	v->pic.fd_stand = j->form == PV_STANDARD;
	j->out = NULL;
	j->u = v;
	j->rows = job_rows;
	j->pens = job_pens;
	j->poll = job_poll;
	j->take = job_take;
	v->job = j;
	v->made = 0;
	v->fill = 0;
	v->own = 0;
	paint(v, 4, 0, 0);	/* the ground where the rows will come */
	ok = v->ovl->show(j, why);
	v->job = NULL;
	free(j);
	if (ok && v->form == PV_STANDARD) {
		/* the standard form made the screen's, into a block of its own */
		MFDB std = v->pic;
		void *dev = malloc(bytes * v->h);
		if (dev) {
			v->pic.fd_addr = dev;
			v->pic.fd_stand = 0;
			vr_trnfm(v->vdi, &std, &v->pic);
			free(std.fd_addr);
		} else {
			*why = PIC_MEMORY;
			ok = 0;
		}
	}
	if (!ok) {
		free(v->pic.fd_addr);
		memset(&v->pic, 0, sizeof(v->pic));
		if (v->own)
			picpens_give(v->vdi);
		v->own = 0;
		return 0;
	}
	v->made = v->h;
	/* the bar's strip, and anything the standard form held back */
	paint(v, 4, 0, 0);
	return 1;
}

static int moved(PICVIEW *v, short x0, short y0)
{
	short ox = v->x0, oy = v->y0;
	v->x0 = x0;
	v->y0 = y0;
	layout(v);
	if (v->x0 == ox && v->y0 == oy)
		return 0;
	paint(v, 4, 0, 0);
	return 1;
}

static int sc_v(long n)
{
	return moved(cur, cur->x0, (short)(cur->y0 + n * STEP));
}

static int top_v(long t)
{
	return moved(cur, cur->x0, (short)(t * STEP));
}

static int sc_h(long n)
{
	return moved(cur, (short)(cur->x0 + n * STEP), cur->y0);
}

static int top_h(long t)
{
	return moved(cur, (short)(t * STEP), cur->y0);
}

int picview_click(PICVIEW *v, short x, short y)
{
	cur = v;
	if ((v->bars & 1) && pb_part(&v->vb, x, y) != PB_NONE) {
		pb_click(&v->vb, x, y, sc_v, top_v);
		return 1;
	}
	if ((v->bars & 2) && pb_part(&v->hb, x, y) != PB_NONE) {
		pb_click(&v->hb, x, y, sc_h, top_h);
		return 1;
	}
	return 0;
}

int picview_key(PICVIEW *v, short scan)
{
	short x0 = v->x0, y0 = v->y0, page = v->view.h - v->view.h % STEP;
	switch (scan) {
	case 0x48: y0 -= STEP * 4; break;		/* up */
	case 0x50: y0 += STEP * 4; break;		/* down */
	case 0x4b: x0 -= STEP * 4; break;		/* left */
	case 0x4d: x0 += STEP * 4; break;		/* right */
	case 0x49: y0 -= page; break;			/* page up (PC keyboards) */
	case 0x51: y0 += page; break;			/* page down */
	case 0x47: x0 = y0 = 0; break;			/* Clr Home */
	default:
		return 0;
	}
	if (!v->bars)
		return 0;
	moved(v, x0, y0);
	return 1;
}

void picview_topped(PICVIEW *v, int on_top)
{
	if (!v->own)
		return;
	if (on_top)
		picpens_take(v->vdi, v->own, (const short (*)[3])v->own_rgb);
	else
		picpens_give(v->vdi);
	paint(v, 4, 0, 0);
}

void picview_free(PICVIEW *v)
{
	if (v->own)
		picpens_give(v->vdi);
	v->own = 0;
	free(v->pic.fd_addr);
	memset(&v->pic, 0, sizeof(v->pic));
	v->made = 0;
}

/* the overlay's table of these (pvovl.h's PV_VIEW) */
static int t_probe(void *v, const char *path, int16_t maxw, int16_t maxh, int *why)
{
	return picview_probe(v, path, maxw, maxh, why);
}

static int t_make(void *v, int *why)
{
	return picview_make(v, why);
}

static void t_draw(void *v, const int16_t clip[4])
{
	GRECT c;
	c.x = clip[0];
	c.y = clip[1];
	c.w = clip[2];
	c.h = clip[3];
	picview_draw(v, &c);
}

static void t_sized(void *v)
{
	picview_sized(v);
}

static int t_click(void *v, int16_t x, int16_t y)
{
	return picview_click(v, x, y);
}

static int t_key(void *v, int16_t scan)
{
	return picview_key(v, scan);
}

static void t_topped(void *v, int on_top)
{
	picview_topped(v, on_top);
}

static void t_release(void *v)
{
	picview_free(v);
}

const PV_VIEW picview_table = { sizeof(PICVIEW), t_probe, t_make, t_draw, t_sized, t_click, t_key, t_topped, t_release };

/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * head.c - VIEW.OVL's side of ui/viewovl.h: the VIEW_OVL table at the
 * start of its text (ovl.ld), and a picture file made into the screen's
 * form with common's pic.c (decode and dither) and tcpix.c (a true-colour
 * screen's pixels). Everything else it calls is the program's (mkovl.py's
 * imports): malloc and the C library, pf_open and the files.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "pic.h"
#include "tcpix.h"
#include "plat.h"
#include "viewovl.h"

#define MOST_PX 4000000L	/* the most pixels a file's picture may have */
#define PIECE 4096		/* a baseline JPEG read so much at a time */

static const char *why_text(int why)
{
	if (why == VIEW_NOFILE)
		return "can't be read";
	if (why == VIEW_NOTPIC)
		return "not a JPEG, PNG or GIF picture";
	return pic_why_text(why);
}

/* the file's head: enough for a JPEG's frame after its EXIF thumbnail */
#define HEAD (64 * 1024L)

static int probe(const char *path, int *kind, long *w, long *h, int *why)
{
	unsigned char *d;
	long n;
	int fh = pf_open(path, 0), ok = 0;
	if (fh < 0) {
		*why = VIEW_NOFILE;
		return 0;
	}
	if ((d = malloc(HEAD)) == NULL) {
		pf_close(fh);
		*why = PIC_MEMORY;
		return 0;
	}
	n = pf_read(fh, d, HEAD);
	pf_close(fh);
	*kind = n > 0 ? pic_kind(d, n) : PIC_NONE;
	if (*kind != PIC_JPEG && *kind != PIC_PNG && *kind != PIC_GIF)
		*why = VIEW_NOTPIC;
	else if (!pic_size(d, n, w, h) || *w <= 0 || *h <= 0)
		*why = PIC_DAMAGED;
	else
		ok = 1;
	free(d);
	return ok;
}

/* ---- rows into the screen's form ---- */

typedef struct {
	const VIEW_SCREEN *s;
	unsigned char *out;
	PIC_DITHER *dt;		/* planes 1-8 */
	unsigned char *pens;	/* a row's pens */
	TC_FORM *tc;		/* more than 8 */
	unsigned short *mix;	/* a row on white where it is clear */
} ROWS;

static void row(void *u, long y, const unsigned short *px, const unsigned char *alpha)
{
	ROWS *r = u;
	const VIEW_SCREEN *s = r->s;
	int x, w = s->w;
	if (y < 0 || y >= s->h)
		return;
	if (s->planes <= 8) {
		long plane = (long)s->wdwidth * 2 * s->h;
		unsigned char *at = r->out + y * s->wdwidth * 2;
		int k;
		pic_dither_row(r->dt, px, alpha, r->pens);
		for (k = 0; k < s->planes; k++) {
			unsigned char *b = at + k * plane, acc = 0;
			for (x = 0; x < w; x++) {
				acc = (unsigned char)(acc << 1 | (r->pens[x] >> k & 1));
				if ((x & 7) == 7)
					*b++ = acc;
			}
			if (w & 7)
				*b = (unsigned char)(acc << (8 - (w & 7)));
		}
		return;
	}
	if (alpha) {		/* clear parts on white, as the window's ground */
		for (x = 0; x < w; x++) {
			unsigned a = alpha[x], c = px[x];
			unsigned rr = c >> 11, gg = c >> 5 & 63, bb = c & 31;
			rr = (rr * a + 31 * (255 - a)) / 255;
			gg = (gg * a + 63 * (255 - a)) / 255;
			bb = (bb * a + 31 * (255 - a)) / 255;
			r->mix[x] = (unsigned short)(rr << 11 | gg << 5 | bb);
		}
		px = r->mix;
	}
	tc_row(r->tc, px, r->out + y * (long)s->wdwidth * 16 * r->tc->bytes, w);
}

static int rows_open(ROWS *r, const VIEW_SCREEN *s, unsigned char *out, PIC_PAL *pal)
{
	memset(r, 0, sizeof *r);
	r->s = s;
	r->out = out;
	if (s->planes <= 8) {
		pic_pal_init(pal, 1 << s->planes, s->rgb);
		r->dt = pic_dither_open(s->w, pal);
		r->pens = malloc((size_t)s->w + 8);
		return r->dt && r->pens;
	}
	r->tc = malloc(sizeof *r->tc);
	r->mix = malloc((size_t)s->w * 2);
	return r->tc && r->mix && tc_form(r->tc, s->planes, s->info_ok ? s->info : NULL);
}

static void rows_close(ROWS *r, PIC_PAL *pal)
{
	if (r->dt)
		pic_dither_close(r->dt);
	free(r->pens);
	free(r->tc);
	free(r->mix);
	if (r->s->planes <= 8)
		pic_pal_free(pal);
}

/* ---- a baseline JPEG a piece at a time ---- */

static long fill(void *u, unsigned char *buf, long n)
{
	long got = pf_read(*(int *)u, buf, n);
	return got > 0 ? got : 0;
}

static int show(const char *path, const VIEW_SCREEN *s, unsigned char *out, int (*poll)(void), int *why)
{
	PIC_PAL pal;
	ROWS r;
	PIC *p;
	unsigned char *d;
	long n, y;
	int fh, kind, rc, ok = 0;
	long w, h;

	*why = PIC_OK;
	if (s->w <= 0 || s->h <= 0) {
		*why = PIC_TOO_BIG;
		return 0;
	}
	if (!probe(path, &kind, &w, &h, why))
		return 0;
	pic_poll = poll;
	memset(&pal, 0, sizeof pal);
	if (!rows_open(&r, s, out, &pal)) {
		rows_close(&r, &pal);
		*why = PIC_MEMORY;
		return 0;
	}
	if (kind == PIC_JPEG && (fh = pf_open(path, 0)) >= 0) {
		rc = pic_jpeg_rows(fill, &fh, s->w, s->h, row, &r, why);
		pf_close(fh);
		if (rc >= 0) {		/* -1: not one made this way (progressive...) */
			rows_close(&r, &pal);
			pic_poll = NULL;
			return rc;
		}
		*why = PIC_OK;
	}
	/* whole: the file, then the picture at its size shown */
	n = pf_size(path);
	if (n <= 0 || (fh = pf_open(path, 0)) < 0) {
		*why = VIEW_NOFILE;
		goto out;
	}
	if ((d = malloc(n)) == NULL) {
		pf_close(fh);
		*why = PIC_MEMORY;
		goto out;
	}
	if (pf_read(fh, d, n) != n) {
		pf_close(fh);
		free(d);
		*why = VIEW_NOFILE;
		goto out;
	}
	pf_close(fh);
	p = pic_decode(d, n, s->w, s->h, MOST_PX, why);
	free(d);
	if (!p)
		goto out;
	for (y = 0; y < s->h; y++) {
		if (poll && (y & 15) == 15 && !poll()) {
			*why = PIC_STOPPED;
			break;
		}
		row(&r, y, p->px + y * p->w, p->alpha ? p->alpha + y * p->w : NULL);
	}
	ok = y == s->h;
	pic_free(p);
out:
	rows_close(&r, &pal);
	pic_poll = NULL;
	return ok;
}

__attribute__((section(".viewovl"), used))
const VIEW_OVL viewovl = {
	VIEWOVL_MAGIC, sizeof(VIEW_OVL), 1,
	probe, show, why_text
};

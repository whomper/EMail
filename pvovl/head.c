/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * head.c - the picture overlay's side of ui/pvovl.h: the PV_OVL table at
 * the start of its text (ovl.ld), and a picture file made into a screen's
 * form with common's pic.c (decode, scale, dither; a JPEG on the Falcon's
 * DSP through dspjpeg.c), quant.c (a picture's own colours) and tcpix.c
 * (a true-colour screen's pixels). Everything else it calls is the
 * program's (mkovl.py's imports): malloc and the C library, pf_open and
 * the files.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "pic.h"
#include "quant.h"
#include "tcpix.h"
#include "plat.h"
#include "pvovl.h"
#ifndef __mcoldfire__
#include "dspjpeg.h"
#endif

#ifndef PVOVL_VERSION
#define PVOVL_VERSION "1.0"
#endif

#define MOST_PX 4000000L	/* the most pixels a file's picture may have */
#define HEAD (64 * 1024L)	/* the file's head: a JPEG's frame comes after its EXIF thumbnail */

static const char *why_text(int why)
{
	if (why == PV_NOFILE)
		return "can't be read";
	if (why == PV_NOTPIC)
		return "not a JPEG, PNG or GIF picture";
	return pic_why_text(why);
}

/* a JPEG's start of scan (FF DA) in d */
static int has_scan(const unsigned char *d, long n)
{
	long i;
	for (i = 0; i + 1 < n; i++)
		if (d[i] == 0xFF && d[i + 1] == 0xDA)
			return 1;
	return 0;
}

static int probe(const char *path, int *kind, int32_t *w, int32_t *h, int *why)
{
	unsigned char *d;
	long n, lw = 0, lh = 0;
	int fh = pf_open(path, 0), ok = 0;
	if (fh < 0) {
		*why = PV_NOFILE;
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
		*why = PV_NOTPIC;
	else if (!pic_size(d, n, &lw, &lh) || lw <= 0 || lh <= 0)
		*why = PIC_DAMAGED;
	else if (*kind == PIC_JPEG && n < HEAD && !has_scan(d, n))
		*why = PIC_DAMAGED;	/* the whole file read and no scan in it: no window for it */
	else
		ok = 1;
	*w = lw;
	*h = lh;
	free(d);
	return ok;
}

/* ---- rows into the screen's form ---- */

typedef struct {
	const PV_JOB *job;
	PIC_DITHER *dt;		/* planes 1-8 */
	unsigned char *pens;	/* a row's pens */
	TC_FORM *tc;		/* more than 8 */
	unsigned short *mix;	/* a row on white where it is clear */
	long told;		/* rows given to job->rows */
} ROWS;

static void told(ROWS *r, long y);

/* a row of pens into the screen's planes */
/* each pen's bits spread a byte apart: planes 0-3 (and, from pen >> 4,
   4-7), so 8 pixels take one shift and one or a long, each byte then a
   plane's 8 bits (a bit a plane a pixel was 2.2 s of a 582 x 437 picture
   in 16 colours on a stock Falcon) */
static const unsigned long spread[16] = {
	0x00000000UL, 0x00000001UL, 0x00000100UL, 0x00000101UL, 0x00010000UL, 0x00010001UL, 0x00010100UL, 0x00010101UL,
	0x01000000UL, 0x01000001UL, 0x01000100UL, 0x01000101UL, 0x01010000UL, 0x01010001UL, 0x01010100UL, 0x01010101UL
};

/* a row of pens into the screen's planes */
static void pens_row(ROWS *r, long y, const unsigned char *pens)
{
	const PV_JOB *j = r->job;
	int w = j->w, planes = j->planes, k, q, n;
	long step, plane;
	unsigned char *at;
	if (j->form == PV_INTERLEAVED) {
		step = planes * 2L;	/* a group of 16 pixels' words */
		plane = 2;
		at = j->out + y * (long)j->wdwidth * step;
	} else {
		step = 0;
		plane = (long)j->wdwidth * 2 * j->h;
		at = j->out + y * (long)j->wdwidth * 2;
	}
	for (q = 0; q * 8 < w; q++) {
		const unsigned char *p = pens + q * 8;
		unsigned long lo = 0, hi = 0;
		unsigned char *b = step ? at + (q >> 1) * step + (q & 1) : at + q;
		n = w - q * 8 < 8 ? w - q * 8 : 8;
		if (planes <= 4) {
			for (k = 0; k < n; k++)
				lo = lo << 1 | spread[p[k] & 15];
		} else {
			for (k = 0; k < n; k++) {
				lo = lo << 1 | spread[p[k] & 15];
				hi = hi << 1 | spread[p[k] >> 4];
			}
		}
		if (n < 8) {
			lo <<= 8 - n;
			hi <<= 8 - n;
		}
		for (k = 0; k < planes && k < 4; k++)
			b[k * plane] = (unsigned char)(lo >> (8 * k));
		for (; k < planes; k++)
			b[k * plane] = (unsigned char)(hi >> (8 * (k - 4)));
	}
	told(r, y);
}

static void row(void *u, long y, const unsigned short *px, const unsigned char *alpha)
{
	ROWS *r = u;
	const PV_JOB *j = r->job;
	int x, w = j->w;
	if (y < 0 || y >= j->h)
		return;
	if (j->form != PV_TRUECOLOUR) {
		pic_dither_row(r->dt, px, alpha, r->pens);
		pens_row(r, y, r->pens);
	} else {
		if (alpha) {	/* clear parts on white, as the window's ground */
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
		tc_row(r->tc, px, j->out + y * (long)j->wdwidth * 16 * r->tc->bytes, w);
		told(r, y);
	}
}

/* the rows made so far, every 8 rows and the last */
static void told(ROWS *r, long y)
{
	const PV_JOB *j = r->job;
	if (j->rows && ((y & 7) == 7 || y == j->h - 1) && y + 1 > r->told) {
		r->told = y + 1;
		j->rows(j->u, y + 1);
	}
}

static int rows_open(ROWS *r, const PV_JOB *j, PIC_PAL *pal, const unsigned char rgb[256][3])
{
	memset(r, 0, sizeof *r);
	r->job = j;
	if (j->form != PV_TRUECOLOUR) {
		pic_pal_init(pal, 1 << j->planes, rgb);
		r->dt = pic_dither_open(j->w, pal);
		r->pens = malloc((size_t)j->w + 16);
		return r->dt && r->pens;
	}
	r->tc = malloc(sizeof *r->tc);
	r->mix = malloc((size_t)j->w * 2);
	return r->tc && r->mix && tc_form(r->tc, j->planes, j->info_ok ? j->info : NULL);
}

static void rows_close(ROWS *r, PIC_PAL *pal)
{
	if (r->dt)
		pic_dither_close(r->dt);
	free(r->pens);
	free(r->tc);
	free(r->mix);
	if (r->job->form != PV_TRUECOLOUR)
		pic_pal_free(pal);
}

/* ---- the job ---- */

static const PV_JOB *poll_job;

static int poll(void)
{
	return !poll_job->poll || poll_job->poll(poll_job->u);
}

static long fill(void *u, unsigned char *buf, long n)
{
	long got = pf_read(*(int *)u, buf, n);
	return got > 0 ? got : 0;
}

/* the file whole into memory: its bytes, or NULL and why */
static unsigned char *whole(const char *path, long *n, int *why)
{
	unsigned char *d;
	int fh;
	*n = pf_size(path);
	if (*n <= 0 || (fh = pf_open(path, 0)) < 0) {
		*why = PV_NOFILE;
		return NULL;
	}
	if ((d = malloc(*n)) == NULL) {
		pf_close(fh);
		*why = PIC_MEMORY;
		return NULL;
	}
	if (pf_read(fh, d, *n) != *n) {
		pf_close(fh);
		free(d);
		*why = PV_NOFILE;
		return NULL;
	}
	pf_close(fh);
	return d;
}

static const char *dithered = "68030";	/* who dithered the last picture */

/* the rigs' "VIEW shown": the JPEG's decoder, then the dither's, as
   jpeg/dither, then the PNG's unfiltering: jpeg/dither:check/png */
static const char *dsp_state(void)
{
	static char t[40];
	const char *parts[4];
	unsigned i = 0, k;
	parts[0] = pic_dsp_state();
	parts[1] = dithered;
	parts[2] = pic_dither_state();
	parts[3] = pic_png_state();
	for (k = 0; k < 4; k++) {
		const char *a = parts[k];
		if (k > 0)
			t[i++] = k == 2 ? ':' : '/';
		while (*a && i < sizeof t - 10)
			t[i++] = *a++;
	}
	t[i] = 0;
	return t;
}

static int show(const PV_JOB *j, int *why)
{
	static unsigned char rgb[256][3];
	static int16_t own[64][3];
	PIC_PAL pal;
	ROWS r;
	PIC *p = NULL;
	unsigned char *d;
	long n, y;
	int fh, kind, rc, ok = 0, nown = 0;
	int32_t w, h;
#ifndef __mcoldfire__
	unsigned char *all = NULL;
#endif

	*why = PIC_OK;
	dithered = j->form == PV_TRUECOLOUR ? "-" : "68030";
	if (j->size < (int32_t)sizeof(PV_JOB) || j->w <= 0 || j->h <= 0) {
		*why = PIC_TOO_BIG;
		return 0;
	}
	if (!probe(j->path, &kind, &w, &h, why))
		return 0;
	poll_job = j;
	pic_poll = poll;
	pic_scale_poll_rows = 4;
#ifndef __mcoldfire__
	pic_dsp = dspjpeg_present() ? &dspjpeg_port : NULL;	/* JPEGs and the dither (dither.a56) */
#endif
	memcpy(rgb, j->rgb, sizeof(rgb));
	memset(&pal, 0, sizeof pal);
	/* a JPEG a row at a time (never whole: the ST's memory), but whole on
	   a Falcon whose DSP dithers, as the other kinds */
	if (kind == PIC_JPEG && !(j->own > 0 && j->planes == 8)
#ifndef __mcoldfire__
	    && !(pic_dsp && pic_dsp_dither && j->form != PV_TRUECOLOUR)
#endif
	    ) {
		/* a row at a time, never whole */
		if (!rows_open(&r, j, &pal, rgb)) {
			rows_close(&r, &pal);
			*why = PIC_MEMORY;
			goto out;
		}
		if (!j->take(j->u)) {
			rows_close(&r, &pal);
			*why = PIC_MEMORY;
			goto out;
		}
		if ((fh = pf_open(j->path, 0)) >= 0) {
			rc = pic_jpeg_rows(fill, &fh, j->w, j->h, row, &r, why);
			pf_close(fh);
			if (rc >= 0) {		/* -1: not one made this way (progressive...) */
				rows_close(&r, &pal);
				ok = rc;
				goto out;
			}
			*why = PIC_OK;
		}
		rows_close(&r, &pal);
	}
	/* whole: the file, then the picture at its size shown */
	if ((d = whole(j->path, &n, why)) == NULL)
		goto out;
	p = pic_decode(d, n, j->w, j->h, MOST_PX, why);
	free(d);
	if (!p)
		goto out;
	if (j->own > 0 && j->planes == 8 && j->pens) {
		/* its own colours in the pens the program lends (the guidelines 5.2) */
		int i, want = j->own > 64 ? 64 : j->own;
		nown = quant_565(p->px, (long)p->w * p->h, -1, want, own);
		if (nown > 0) {
			j->pens(j->u, nown, (const int16_t (*)[3])own);
			for (i = 0; i < nown; i++) {
				int k;
				for (k = 0; k < 3; k++)
					rgb[j->own_reg[i]][k] = (unsigned char)((own[i][k] * 255L + 500) / 1000);
			}
		}
	}
	if (!j->take(j->u)) {
		*why = PIC_MEMORY;
		goto out;
	}
	if (!rows_open(&r, j, &pal, rgb)) {
		rows_close(&r, &pal);
		*why = PIC_MEMORY;
		goto out;
	}
#ifndef __mcoldfire__
	/* the Falcon's DSP dithers the whole picture, when it may (free, its
	   check passed, at most 1280 wide): the 68030 only lays the pens in
	   the planes */
	if (j->form != PV_TRUECOLOUR && p->w == j->w && p->h == j->h && pic_dsp &&
	    (all = malloc((long)p->w * p->h)) != NULL && !pic_dither_dsp(p, &pal, all)) {
		free(all);
		all = NULL;
	}
	if (all) {
		y = 0;
		if (!poll())
			*why = PIC_STOPPED;
		else
			for (y = 0; y < j->h; y++) {
				if ((y & 15) == 15 && !poll()) {
					*why = PIC_STOPPED;
					break;
				}
				pens_row(&r, y, all + y * p->w);
			}
		free(all);
		dithered = "DSP";
	} else
#endif
	for (y = 0; y < j->h; y++) {
		if ((y & 15) == 15 && !poll()) {
			*why = PIC_STOPPED;
			break;
		}
		row(&r, y, p->px + y * p->w, p->alpha ? p->alpha + y * p->w : NULL);
	}
	ok = y == j->h;
	rows_close(&r, &pal);
out:
	pic_free(p);
	pic_poll = NULL;
	poll_job = NULL;
	return ok;
}

extern const PV_VIEW picview_table;	/* ui/picview.c */

__attribute__((section(".pvovl"), used))
const PV_OVL pvovl = {
	PVOVL_MAGIC, PVOVL_MAJOR, sizeof(PV_OVL), PVOVL_VERSION,
	probe, show, why_text, dsp_state, &picview_table
};

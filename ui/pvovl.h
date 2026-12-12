/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * pvovl.h - a picture viewer's decoders in an overlay of their own
 * (pvovl/): common's pic.c (TJpgDec and jpegdc, png.c with inflate.c,
 * libnsgif), the Falcon's DSP for a JPEG (dspjpeg.c, with Dsp_Lock: the
 * 68000's way when another program holds the DSP), quant.c for a picture's
 * own colours in 256 and tcpix.c for a true-colour screen. 68000 code (a
 * ColdFire build for the FireBee), loaded by the program when a picture is
 * shown and let go when its viewer closes, so none of it stays resident.
 * It calls the program's C library and files through
 * common/tools/mkovl.py's imports (malloc, calloc, realloc, free, memcpy,
 * memset, memcmp, strncmp, pf_open, pf_read, pf_close, pf_size): an
 * overlay from another build is refused by their tag and CRC.
 *
 * EMail's EMAILPIC.OVL first (decided 10 Dec 2026); shaped so the table
 * can become common's picture overlay unchanged: stdint types, no
 * program's names. Both tables only ever grow at the end (PVOVL_MAJOR
 * otherwise).
 */
#ifndef PVOVL_H
#define PVOVL_H
#include <stdint.h>

#define PVOVL_MAGIC 0x5056574FUL	/* "PVWO" */
#define PVOVL_MAJOR 1

/* the form the picture is made in */
enum {
	PV_INTERLEAVED,		/* planes 1-8 the ST's way, a word of each plane in turn: drawn as it comes */
	PV_STANDARD,		/* planes 1-8 the VDI's standard form: vr_trnfm at the end */
	PV_TRUECOLOUR		/* more than 8 planes, the screen's own pixels (tcpix.c) */
};

/* why not: pic.h's PIC_OK .. PIC_STOPPED, and these */
#define PV_NOFILE 50		/* the file can't be read */
#define PV_NOTPIC 51		/* not a JPEG, PNG or GIF */

/* a picture to make: the program fills it, the overlay reads it */
typedef struct {
	int32_t size;			/* sizeof(PV_JOB) as the program knows it */
	const char *path;		/* the file */
	int16_t form;			/* PV_* */
	int16_t planes;			/* 1, 2, 4, 8; or 15, 16, 24, 32 */
	int16_t w, h;			/* the picture as shown */
	int16_t wdwidth;		/* words a row in one plane: (w + 15) / 16 */
	int16_t info_ok;		/* PV_TRUECOLOUR: info holds vq_scrninfo's words */
	int16_t info[272];
	/* planes 1-8: each colour register's colour, 0-255 */
	uint8_t rgb[256][3];
	/* 8 planes: as many of the picture's own colours as it may have (at
	   most 64, 0: none), into the registers own_reg names; the overlay
	   finds them (a median cut of the whole picture) and gives them to
	   pens() before it dithers */
	int16_t own;
	uint8_t own_reg[64];
	uint8_t *out;			/* the picture, zeroed: wdwidth * 2 * planes * h bytes (planes 1-8),
					   wdwidth * 16 * bytes a pixel * h (more); NULL until take() */
	void *u;			/* the program's, for the callbacks */
	/* rows 0 .. y - 1 are made (PV_INTERLEAVED and PV_TRUECOLOUR: they
	   may be drawn); called now and then, and with h at the end */
	void (*rows)(void *u, int32_t y);
	/* n own colours (VDI's 0-1000) about to be used: the program sets its
	   pens to them (picpens_take) */
	void (*pens)(void *u, int n, const int16_t rgb[][3]);
	/* called now and then while decoding: 0 stops it (Esc) */
	int (*poll)(void *u);
	/* out taken, once, before the first row (after a whole picture's
	   decoding, so that the two never want the memory together): 1, or
	   0 (no memory) */
	int (*take)(void *u);
} PV_JOB;

/* the window's contents (picview.h), each call on the program's PICVIEW,
   whose size is size */
typedef struct {
	int32_t size;
	int (*probe)(void *v, const char *path, int16_t maxw, int16_t maxh, int *why);
	int (*make)(void *v, int *why);
	void (*draw)(void *v, const int16_t clip[4]);	/* x, y, w, h */
	void (*sized)(void *v);
	int (*click)(void *v, int16_t x, int16_t y);
	int (*key)(void *v, int16_t scan);
	void (*topped)(void *v, int on_top);
	void (*release)(void *v);
} PV_VIEW;

typedef struct {
	uint32_t magic;			/* PVOVL_MAGIC */
	int16_t major;			/* PVOVL_MAJOR */
	int16_t size;			/* sizeof(PV_OVL) as the overlay knows it */
	char version[8];		/* "1.0" */
	/* the file's kind (pic.h's PIC_JPEG, PIC_PNG, PIC_GIF) and size in
	   pixels, from its head: 1, or 0 and why */
	int (*probe)(const char *path, int *kind, int32_t *w, int32_t *h, int *why);
	/* the picture made as the job says: 1, or 0 and why. A baseline JPEG
	   is read a piece at a time and made a row at a time (on the
	   Falcon's DSP when it can be had), unless it wants its own colours;
	   the rest whole */
	int (*show)(const PV_JOB *job, int *why);
	/* the words for why: "not enough memory" */
	const char *(*why_text)(int why);
	/* where the last JPEG was transformed: "DSP", "68000", "-" */
	const char *(*dsp_state)(void);
	/* a picture in a window (picview.c) */
	const PV_VIEW *view;
} PV_OVL;

#endif

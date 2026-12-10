/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * viewovl.h - VIEW.OVL, the picture viewer's decoders in a file of their
 * own (viewovl/): common's pic.c (TJpgDec and jpegdc, png.c with
 * inflate.c, libnsgif) and tcpix.c, 68000 code, loaded by EMail when a
 * picture is shown and let go when its window closes, so a 1 MB ST keeps
 * its memory (some 45 KB) the rest of the time. It calls the program's C
 * library and file functions through common/tools/mkovl.py's imports
 * (viewimp.c, made with it, tag "EMVI"): an overlay from another build is
 * refused.
 */
#ifndef VIEWOVL_H
#define VIEWOVL_H

#define VIEWOVL_MAGIC 0x5649574FUL	/* "VIWO" */

/* the screen a picture is made for */
typedef struct {
	short planes;			/* 1, 2, 4, 8; or 15, 16, 24, 32 */
	short w, h;			/* the picture as shown */
	short wdwidth;			/* words a row in one plane: (w + 15) / 16 */
	/* planes 1-8: each colour register's colour (scrpens.c's scr_pens) */
	unsigned char rgb[256][3];
	/* planes > 8: vq_scrninfo's 272 words, info_ok 0 when the VDI has none */
	short info[272];
	short info_ok;
} VIEW_SCREEN;

/* why not (pic.h's PIC_OK .. PIC_STOPPED), and these */
#define VIEW_NOFILE 50		/* the file can't be read */
#define VIEW_NOTPIC 51		/* not a JPEG, PNG or GIF */

typedef struct {
	unsigned long magic;		/* VIEWOVL_MAGIC */
	short size;			/* sizeof(VIEW_OVL) as the overlay knows it */
	short major;			/* 1 */
	/* its kind (pic.h's PIC_JPEG ..) and size in pixels, from the file's
	   head: 1, or 0 and why */
	int (*probe)(const char *path, int *kind, long *w, long *h, int *why);
	/* the picture in path shown at s->w x s->h, made into the screen's
	   form at out: planes 1-8 the VDI's standard form (planes planes, each
	   wdwidth * 2 * h bytes, the bits a colour register's number, for
	   vr_trnfm), more than 8 the screen's own (wdwidth * 16 pixels a row).
	   A baseline JPEG is read a piece at a time and made a row at a time;
	   the rest whole. poll as pic_poll (NULL none): 0 stops it. 1 done,
	   0 and why */
	int (*show)(const char *path, const VIEW_SCREEN *s, unsigned char *out, int (*poll)(void), int *why);
	/* the words for why: "not enough memory" */
	const char *(*why_text)(int why);
} VIEW_OVL;

#endif

/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * picview.h - a picture in a plain window: what the window shows, made by
 * a picture overlay (pvovl.h) and kept in the screen's own form.
 *
 * The program owns the window (its own window code, its winset) and the
 * PICVIEW; picview fills, draws, scrolls and frees what is in it:
 *   picview_probe   the file's kind and size, and the size it is shown at
 *                   (its own, or made smaller to fit maxw x maxh);
 *   (the program opens its window round v->w x v->h, sets wh and work)
 *   picview_make    the picture made, drawn into the window as its rows
 *                   come (planes 1-8 in the ST's form, and true colour),
 *                   the family's progress bar along the window's foot, the
 *                   program's stop() looked at between pieces (Esc);
 *   picview_draw    a redraw of the work area, the clip set: the picture
 *                   centred on the theme's ground, bars where the window is
 *                   smaller than it;
 *   picview_sized   wh's work area is now v->work (moved or sized);
 *   picview_click   a click in the work area (the bars): 1 when used;
 *   picview_key     the arrow keys, Home: 1 when used;
 *   picview_topped  on top or not: a 256-colour picture's own pens taken
 *                   or given back (picpens, the guidelines 5.2);
 *   picview_free    all of it given back, the pens too.
 * Nothing here knows the program: only common's headers.
 */
#ifndef AERA_PICVIEW_H
#define AERA_PICVIEW_H

#include "gemui.h"
#include "panebar.h"
#include "pvovl.h"

typedef struct {
	/* the program's, set before picview_probe */
	short vdi;
	const PV_OVL *ovl;
	int (*stop)(void);	/* 1: stop making the picture (Esc); the program's turn too */
	/* the window, set once it is open and again when it moves or is sized */
	short wh;
	GRECT work;
	/* the picture */
	int kind;		/* pic.h's PIC_JPEG, PIC_PNG, PIC_GIF */
	int32_t fw, fh;		/* the file's own size */
	short w, h;		/* as shown */
	short form;		/* PV_* */
	MFDB pic;		/* in the screen's form; fd_addr NULL: none */
	int32_t made;		/* rows made so far */
	short own;		/* 256 colours: the picture's own colours, in pens 192 on */
	short own_rgb[64][3];
	short fill;		/* the progress bar drawn, 0..PB_FULL */
	short x0, y0;		/* the picture's pixel at the view's top left */
	GRECT view;		/* the work area less the bars */
	PANEBAR vb, hb;
	short bars;		/* 1 vb, 2 hb */
	PV_JOB *job;		/* while making */
	char path[128];
} PICVIEW;

/* 1, or 0 and why (pvovl.h's) */
int picview_probe(PICVIEW *v, const char *path, short maxw, short maxh, int *why);
/* 1 made, or 0 and why (PIC_STOPPED for stop()) */
int picview_make(PICVIEW *v, int *why);
void picview_draw(PICVIEW *v, const GRECT *clip);
void picview_sized(PICVIEW *v);
int picview_click(PICVIEW *v, short x, short y);
int picview_key(PICVIEW *v, short scan);
void picview_topped(PICVIEW *v, int on_top);
void picview_free(PICVIEW *v);

#endif

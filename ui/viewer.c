/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * viewer.c - a picture attachment shown in a window of its own (decided
 * 10 Dec 2026): a left click on a JPEG, PNG or GIF attachment, or View...
 * in the attachment's menu. A plain window, the picture's size or made
 * smaller to fit the screen, named after the file; right-click it for
 * Save to disk..., which the File menu's Save attachment and ^S do too;
 * Esc, ^U or its closer close it.
 *
 * The attachment is written to VIEW.TMP in EMail's folder first (the
 * strip and Esc of a save: savejob.c), so a photo left on the server comes
 * a piece at a time and a 1 MB ST never holds the file and the picture
 * together; Save to disk copies that file. The decoders are VIEW.OVL's
 * (ui/viewovl.h), loaded for the decode and let go at once: what stays
 * while the window is open is the picture in the screen's own form. One
 * picture at a time: another click shows the next in the same window.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "../src/mail.h"
#include "../src/plat.h"
#include "util.h"
#include "gem.h"
#include "tos.h"
#include "pic.h"
#include "conn.h"
#include "busy.h"
#include "popup.h"
#include "ovl.h"
#include "tlsovl.h"
#include "scrpens.h"
#include "winset.h"
#include "viewovl.h"
#include "viewer.h"

#define VKIND (NAME | CLOSER | MOVER)

WIN w_view;

extern const void *const view_imports[];	/* build/viewimp.c, mkovl.py's */
extern const unsigned long view_imports_n, view_imports_crc;

static MFDB pic;		/* the picture in the screen's form; fd_addr NULL: none */
static char tmp[200];		/* VIEW.TMP, while the window is open */
static char name[100];		/* the attachment's name, for Save */

int viewer_is_picture(const MIMEPART *p)
{
	static const char *const types[] = { "image/jpeg", "image/jpg", "image/pjpeg", "image/png", "image/gif" };
	static const char *const exts[] = { ".jpg", ".jpeg", ".jpe", ".png", ".gif" };
	long n = (long)strlen(p->name);
	unsigned k;
	for (k = 0; k < sizeof(types) / sizeof(types[0]); k++)
		if (str_istarts(p->type, types[k]))
			return 1;
	for (k = 0; k < sizeof(exts) / sizeof(exts[0]); k++) {
		long e = (long)strlen(exts[k]);
		if (n > e && str_istarts(p->name + n - e, exts[k]))
			return 1;
	}
	return 0;
}

static void shown_free(void)
{
	free(pic.fd_addr);
	memset(&pic, 0, sizeof(pic));
}

/* b becomes the part of it inside a: 1 when something is left */
static int rc_intersect_(const GRECT *a, GRECT *b)
{
	short x1 = a->x > b->x ? a->x : b->x, y1 = a->y > b->y ? a->y : b->y;
	short x2 = a->x + a->w < b->x + b->w ? a->x + a->w : b->x + b->w;
	short y2 = a->y + a->h < b->y + b->h ? a->y + a->h : b->y + b->h;
	b->x = x1;
	b->y = y1;
	b->w = x2 - x1;
	b->h = y2 - y1;
	return b->w > 0 && b->h > 0;
}

static void draw(WIN *w, GRECT *clip)
{
	GRECT cc = *clip, *c = &cc;
	MFDB scr;
	short pxy[8];
	GRECT p;
	(void)w;
	p.x = w_view.work.x;
	p.y = w_view.work.y;
	p.w = pic.fd_addr ? pic.fd_w : 0;
	p.h = pic.fd_addr ? pic.fd_h : 0;
	/* past the picture (a window the AES made wider than asked): white */
	if (c->x < p.x || c->y < p.y || c->x + c->w > p.x + p.w || c->y + c->h > p.y + p.h)
		fill(c, 0);
	if (!rc_intersect_(&p, c))
		return;
	memset(&scr, 0, sizeof(scr));
	pxy[0] = c->x - w_view.work.x;
	pxy[1] = c->y - w_view.work.y;
	pxy[2] = pxy[0] + c->w - 1;
	pxy[3] = pxy[1] + c->h - 1;
	pxy[4] = c->x;
	pxy[5] = c->y;
	pxy[6] = c->x + c->w - 1;
	pxy[7] = c->y + c->h - 1;
	vro_cpyfm(vdi_h, 3, pxy, &pic, &scr);	/* S_ONLY */
}

/* the folder TLS.OVL is in (EMAIL.PRG's), and name in it */
static void beside(char *out, int size, const char *file)
{
	char *s;
	str_copy(out, tls_ovl_path, size);
	s = strrchr(out, '\\');
	if (s)
		s[1] = 0;
	else
		out[0] = 0;
	strncat(out, file, size - strlen(out) - 1);
}

static int stop_poll(void)
{
	busy_idle();
	return !conn_stop;
}

/* the screen's form of the file at path, fitted into mw x mh: 1, or 0
   with the reason said */
static int make(const char *path, short mw, short mh)
{
	const VIEW_OVL *ov;
	OVL_IMPORTS im;
	VIEW_SCREEN *s;
	void *image;
	char err[80], ovl[200];
	long taken, w, h, bytes, size;
	int later, kind, why = 0, ok = 0;
	MFDB std;

	beside(ovl, sizeof(ovl), "view.ovl");
	ovl_imports_start(&im, "EMVI", view_imports, view_imports_n, view_imports_crc);
	image = ovl_load_tail_pf(ovl, &taken, err, sizeof(err), ovl_imports, &im, &later);
	if (!image) {
		if (pf_exists(ovl))
			alert(1, im.result == OVL_IMP_OTHER ? "[1][VIEW.OVL is from another|version of EMail: put this|version's beside EMAIL.PRG.][ OK ]"
							    : later ? "[1][Not enough memory to show|the picture.][ OK ]"
								    : "[1][VIEW.OVL is damaged: put|it beside EMAIL.PRG again.][ OK ]");
		else
			alert(1, "[1][VIEW.OVL, which shows|pictures, isn't beside|EMAIL.PRG.][ OK ]");
		return 0;
	}
	ovl_flush();		/* its code was written as data */
	ov = (const VIEW_OVL *)image;
	if (ov->magic != VIEWOVL_MAGIC || ov->major != 1) {
		ovl_free(image);
		alert(1, "[1][VIEW.OVL is from another|version of EMail: put this|version's beside EMAIL.PRG.][ OK ]");
		return 0;
	}
	if (!(s = calloc(1, sizeof(*s)))) {
		ovl_free(image);
		alert(1, "[1][Not enough memory to show|the picture.][ OK ]");
		return 0;
	}
	if (!ov->probe(path, &kind, &w, &h, &why))
		goto said;
	/* its own size, or made smaller to fit (never larger) */
	if (w > mw || h > mh) {
		if (w * mh > h * mw) {
			h = h * mw / w;
			w = mw;
		} else {
			w = w * mh / h;
			h = mh;
		}
	}
	s->w = (short)(w > 0 ? w : 1);
	s->h = (short)(h > 0 ? h : 1);
	s->wdwidth = (short)((s->w + 15) / 16);
	s->planes = planes;
	if (planes <= 8) {
		scr_pens(vdi_h, planes, s->rgb);
		bytes = (long)s->wdwidth * 2 * planes;
	} else {
		s->info_ok = vq_scrninfo(vdi_h, s->info) != 0;
		bytes = (long)s->wdwidth * 16 * (planes == 32 ? 4 : planes == 24 ? 3 : 2);
	}
	size = bytes * s->h;
	if (!(pic.fd_addr = calloc(1, size))) {
		why = PIC_MEMORY;
		goto said;
	}
	busy_bee(1);
	conn_stop = 0;
	ok = ov->show(path, s, pic.fd_addr, stop_poll, &why);
	busy_bee(0);
	pic.fd_w = s->w;
	pic.fd_h = s->h;
	pic.fd_wdwidth = s->wdwidth;
	pic.fd_nplanes = planes;
	if (ok && planes <= 8) {
		/* the standard form made the screen's: into a block of its own */
		void *dev = malloc(size);
		std = pic;
		std.fd_stand = 1;
		if (dev) {
			pic.fd_addr = dev;
			pic.fd_stand = 0;
			vr_trnfm(vdi_h, &std, &pic);
			free(std.fd_addr);
		} else {
			why = PIC_MEMORY;
			ok = 0;
		}
	}
said:
	if (!ok) {
		if (why == PIC_STOPPED)	/* Esc: said on the status line */
			main_status("Stopped.");
		else {
			char a[160];
			snprintf(a, sizeof(a), "[1][The picture can't be shown:|%.30s.][ OK ]", ov->why_text(why));
			alert(1, a);
		}
		shown_free();
	}
	ovl_free(image);	/* the decoders' 47 KB given back at once */
	free(s);
	return ok;
}

void viewer_close(void)
{
	if (w_view.h > 0) {
		win_close(&w_view);
		nf_debug("VIEW closed\n");
	}
	shown_free();
	if (tmp[0]) {
		pf_remove(tmp);
		tmp[0] = 0;
	}
	menu_update();
}

static void closed(WIN *w)
{
	(void)w;
	viewer_close();
}

void viewer_save(void)
{
	if (tmp[0])
		reader_save_copy(name, tmp);
}

static void rclick(WIN *w, short mx, short my)
{
	static const char *const lab[] = { "Save to disk..." };
	short r = popup_m(mx, my, lab, 1);
	(void)w;
	if (r >= 0 && !popup_put_back) {
		win_redraw_area(&popup_area);
		win_redraw(&w_view, &popup_area);
	}
	if (r == 0)
		viewer_save();
}

static int key(WIN *w, short kstate, short k)
{
	(void)w;
	(void)kstate;
	if (KEY_SCAN(k) == 0x01 || KEY_SCAN(k) == 0x61) {	/* Esc, Undo */
		viewer_close();
		return 1;
	}
	return 0;
}

void viewer_open(short i)
{
	short x, y, ww, wh, mw, mh;
	char path[200];
	if (!cur_msg || i < 0 || i >= cur_msg->nparts)
		return;
	/* the largest work area a window can have on this screen */
	wind_calc(WC_WORK, VKIND, desk_x, desk_y, desk_w, desk_h, &x, &y, &mw, &mh);
	beside(path, sizeof(path), "view.tmp");
	if (w_view.h > 0)
		viewer_close();	/* the picture shown before: its window, its file */
	shown_free();
	if (!reader_part_to_file(i, path)) {
		pf_remove(path);
		return;
	}
	if (!make(path, mw, mh)) {
		pf_remove(path);
		return;
	}
	str_copy(tmp, path, sizeof(tmp));
	str_copy(name, cur_msg->parts[i].name[0] ? cur_msg->parts[i].name : "picture", sizeof(name));
	w_view.kind = VKIND;
	w_view.draw = draw;
	w_view.rclick = rclick;
	w_view.key = key;
	w_view.closed = closed;
	w_view.top = 0;
	w_view.total = 0;
	snprintf(w_view.title, sizeof(w_view.title), " %.80s ", name);
	w_view.info[0] = 0;
	/* the window round the picture, in the middle of the screen */
	wind_calc(0, VKIND, 0, 0, pic.fd_w, pic.fd_h, &x, &y, &ww, &wh);	/* WC_BORDER */
	w_view.place.w = ww;
	w_view.place.h = wh;
	w_view.place.x = desk_x + (desk_w - ww) / 2;
	w_view.place.y = desk_y + (desk_h - wh) / 2;
	win_open(&w_view);
	if (w_view.h <= 0) {
		viewer_close();
		return;
	}
	menu_update();
	{
		/* the rigs' check (tests/hatari/view_test.py) */
		char t[80];
		snprintf(t, sizeof(t), "VIEW open %d %d %d %d\n", w_view.work.x, w_view.work.y, w_view.work.w, w_view.work.h);
		nf_debug(t);
	}
}

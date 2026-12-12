/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * viewer.c - a picture attachment shown in a window of its own (decided
 * 10 Dec 2026): a left click on a JPEG, PNG or GIF attachment, or View...
 * in the attachment's menu. A plain window round the picture (its own
 * size, or made smaller to fit the screen), its name and size in the
 * title; right-click it for Save to disk..., which the File menu's Save
 * attachment and ^S do too; Esc, Undo, ^U or its closer close it. The
 * window can be made smaller (bars) or larger (the picture centred).
 *
 * The attachment is written to VIEW.TMP in EMail's folder first (the
 * strip and Esc of a save: savejob.c), so a photo left on the server comes
 * a piece at a time and a 1 MB ST never holds the file and the picture
 * together; Save to disk copies that file. The decoders are EMAILPIC.OVL's
 * (ui/pvovl.h), loaded when a picture is shown and given back when its
 * window closes; what the window shows is common-shaped picview.c's. One
 * picture at a time: another click shows the next in a new window.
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
#include "pvovl.h"
#include "picview.h"
#include "viewer.h"

#define VKIND (NAME | CLOSER | MOVER | SIZER)
#define OVL_FILE "emailpic.ovl"
#define OVL_NAME "EMAILPIC.OVL"

WIN w_view;

extern const void *const pv_imports[];	/* build/pvimp.c, mkovl.py's */
extern const unsigned long pv_imports_n, pv_imports_crc;

static PICVIEW *pv;		/* on the heap while a picture is shown */
static void *image;		/* EMAILPIC.OVL while a picture is shown */
static char *tmp, *name;	/* VIEW.TMP and the attachment's name (for Save),
				   one block on the heap while the window is open */
static int on_top;		/* the viewer was on top at the last look */

#define VIEW (((const PV_OVL *)image)->view)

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

/* the folder TLS.OVL is in (EMAIL.PRG's), and file in it */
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

/* EMAILPIC.OVL loaded: 1, or 0 with the alert said (2 when it is missing,
   3 without its alert when the memory can't hold it) */
static int ovl_get(void)
{
	OVL_IMPORTS im;
	char err[80], path[200];
	long taken;
	int later;
	const PV_OVL *ov;
	if (image)
		return 1;
	beside(path, sizeof(path), OVL_FILE);
	if (!pf_exists(path)) {
		nf_debug("VIEW ovl missing\n");
		alert(1, "[1][" OVL_NAME " is missing: copy it from EMail's release, beside EMAIL.PRG.][ OK ]");
		return 2;
	}
	ovl_imports_start(&im, "EMPV", pv_imports, pv_imports_n, pv_imports_crc);
	image = ovl_load_tail_pf(path, &taken, err, sizeof(err), ovl_imports, &im, &later);
	ov = image;
	if (ov && (ov->magic != PVOVL_MAGIC || ov->major != PVOVL_MAJOR || ov->size < (int16_t)sizeof(PV_OVL) ||
		   ov->view->size != (int32_t)sizeof(PICVIEW))) {
		ovl_free(image);
		image = NULL;
		im.result = OVL_IMP_OTHER;
	}
	if (!image) {
		nf_debug(later ? "VIEW ovl memory\n" : im.result == OVL_IMP_OTHER ? "VIEW ovl other\n" : "VIEW ovl damaged\n");
		if (later)
			return 3;	/* viewer_open offers Save as */
		if (im.result == OVL_IMP_OTHER)
			alert(1, "[1][" OVL_NAME " doesn't suit this EMail: take the one from its release.][ OK ]");
		else
			alert(1, "[1][" OVL_NAME " is damaged: copy it again from EMail's release.][ OK ]");
		return 0;
	}
	ovl_flush();		/* its code was written as data */
	{
		char t[80];
		snprintf(t, sizeof(t), "VIEW ovl %ld at %lx free %ld KB\n", taken, (long)image, (long)Malloc(-1L) / 1024);	/* where: for a profile */
		nf_debug(t);
	}
	return 1;
}

static void ovl_let_go(void)
{
	if (image) {
		ovl_free(image);
		image = NULL;
		nf_debug("VIEW ovl freed\n");
	}
}

static int stop(void)
{
	busy_idle();
	return conn_stop != 0;
}

static void draw(WIN *w, GRECT *clip)
{
	(void)w;
	if (!pv)
		return;
	if (memcmp(&pv->work, &w_view.work, sizeof(GRECT))) {
		pv->work = w_view.work;
		VIEW->sized(pv);
	}
	VIEW->draw(pv, &clip->x);
}

static void resized(WIN *w)
{
	(void)w;
	if (!pv)
		return;
	pv->work = w_view.work;
	VIEW->sized(pv);
	win_redraw(&w_view, 0);
}

static void click(WIN *w, short mx, short my, short clicks, short kstate)
{
	(void)w;
	(void)clicks;
	(void)kstate;
	if (pv)
		VIEW->click(pv, mx, my);
}

void viewer_close(void)
{
	if (w_view.h > 0) {
		win_close(&w_view);
		nf_debug("VIEW closed\n");
	}
	if (pv) {
		VIEW->release(pv);
		free(pv);
		pv = NULL;
	}
	ovl_let_go();
	if (tmp) {
		pf_remove(tmp);
		free(tmp);
		tmp = name = NULL;
	}
	/* the heap's blocks the picture took, given back whole to TOS: the
	   next picture finds its memory in one piece (an 800 x 600 GIF's
	   canvas is 1.9 MB) */
	heap_trim();
	menu_update();
}

static void closed(WIN *w)
{
	(void)w;
	viewer_close();
}

void viewer_save(void)
{
	if (tmp)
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
	return pv && VIEW->key(pv, KEY_SCAN(k));
}

void viewer_ontop(void)
{
	int now;
	if (w_view.h <= 0 || !pv || !pv->own)
		return;
	{
		short t = 0, d;
		wind_get(0, WF_TOP, &t, &d, &d, &d);
		now = t == w_view.h;
	}
	if (now != on_top) {
		on_top = now;
		VIEW->topped(pv, now);
	}
}

/* not the memory to show it (a 1 MB ST): the picture saved instead, if
   the user wants, as a click did before the viewer (decided 12 Dec 2026) */
static void no_memory(short i)
{
	nf_debug("VIEW memory: Save as offered\n");
	if (alert(1, "[1][Not enough memory to show|the picture.][Save as...|Cancel]") == 1)
		reader_save_attachment(i);
}

void viewer_open(short i)
{
	short x, y, ww, wh, mw, mh;
	char path[200], t[100];
	int why = 0, r;
	unsigned long t0 = pf_ms(), t1;
	if (!cur_msg || i < 0 || i >= cur_msg->nparts)
		return;
	if (w_view.h > 0)
		viewer_close();	/* the picture shown before: its window, its file */
	r = ovl_get();
	if (r != 1) {
		if (r == 2)	/* no viewer here: the picture saved as before */
			reader_save_attachment(i);
		else if (r == 3)
			no_memory(i);
		return;
	}
	beside(path, sizeof(path), "view.tmp");
	if (!reader_part_to_file(i, path)) {
		pf_remove(path);
		ovl_let_go();
		return;
	}
	{
		const char *nm = cur_msg->parts[i].name[0] ? cur_msg->parts[i].name : "picture";
		long lp = (long)strlen(path) + 1;
		if (!(tmp = malloc(lp + strlen(nm) + 1))) {
			pf_remove(path);
			why = PIC_MEMORY;
			goto failed;
		}
		name = tmp + lp;
		memcpy(tmp, path, lp);
		strcpy(name, nm);
	}
	/* the largest work area a window can have on this screen */
	wind_calc(WC_WORK, VKIND, desk_x, desk_y, desk_w, desk_h, &x, &y, &mw, &mh);
	if (!(pv = calloc(1, sizeof(*pv)))) {
		why = PIC_MEMORY;
		goto failed;
	}
	pv->vdi = vdi_h;
	pv->ovl = image;
	pv->stop = stop;
	if (!VIEW->probe(pv, path, mw, mh, &why))
		goto failed;
	w_view.kind = VKIND;
	w_view.draw = draw;
	w_view.click = click;
	w_view.rclick = rclick;
	w_view.key = key;
	w_view.closed = closed;
	w_view.resized = resized;
	w_view.top = 0;
	w_view.total = 0;
	/* its own size, and the size shown when made smaller (decided 10 Dec 2026):
	   " photo.jpg  2048 x 1536 (shown at 30%) " */
	if (pv->w < pv->fw)
		snprintf(w_view.title, sizeof(w_view.title), " %.50s  %ld x %ld (shown at %ld%%) ", name, (long)pv->fw,
			 (long)pv->fh, ((long)pv->w * 100 + pv->fw / 2) / pv->fw);
	else
		snprintf(w_view.title, sizeof(w_view.title), " %.60s  %ld x %ld ", name, (long)pv->fw, (long)pv->fh);
	w_view.info[0] = 0;
	/* the window round the picture, in the middle of the screen */
	wind_calc(0, VKIND, 0, 0, pv->w, pv->h, &x, &y, &ww, &wh);	/* WC_BORDER */
	w_view.place.w = ww;
	w_view.place.h = wh;
	w_view.place.x = desk_x + (desk_w - ww) / 2;
	w_view.place.y = desk_y + (desk_h - wh) / 2;
	win_open(&w_view);
	if (w_view.h <= 0) {
		viewer_close();
		return;
	}
	on_top = 1;
	pv->wh = w_view.h;
	pv->work = w_view.work;
	VIEW->sized(pv);
	snprintf(t, sizeof(t), "VIEW open %d %d %d %d\n", w_view.work.x, w_view.work.y, w_view.work.w, w_view.work.h);
	nf_debug(t);
	busy_bee(1);
	conn_stop = 0;
	t1 = pf_ms();
	r = VIEW->make(pv, &why);
	busy_bee(0);
	if (!r)
		goto failed;
	/* the rigs' (view_test.py): the largest block free with the picture shown */
	snprintf(t, sizeof(t), "VIEW shown %d x %d %s free %ld KB in %lu ms, made in %lu\n", pv->w, pv->h,
		 ((const PV_OVL *)image)->dsp_state(), (long)Malloc(-1L) / 1024, pf_ms() - t0, pf_ms() - t1);
	nf_debug(t);
	menu_update();
	return;
failed:
	{
		const PV_OVL *ov = image;
		char words[48];
		/* the words copied first: they are the overlay's, given back next */
		str_copy(words, ov ? ov->why_text(why) : "", sizeof(words));
		viewer_close();
		{
			char t[80];
			snprintf(t, sizeof(t), "VIEW failed %d %s\n", why, words);
			nf_debug(t);
		}
		if (why == PIC_STOPPED)	/* Esc */
			main_status("Stopped.");
		else if (why == PIC_MEMORY)
			no_memory(i);
		else
			alert(1, "[1][The picture can't be shown: %.40s.][ OK ]", words);
	}
}

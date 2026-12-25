/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * dialogs.c - EMail's dialogs, built in code (no .RSC file needed):
 * account setup, settings, a one-line question, list pickers, alerts.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "ui.h"
#include "dialog.h"
#include "langs.h"
#include "field.h"
#include "bidi.h"
#include "util.h"
#include "charset.h"
#include "tz.h"
#include "clip.h"

#define DMAX 96	/* Settings: 80 objects with its seven pages (2 Dec 2026) */
#define TMAX 24

static OBJECT tree_main[DMAX];
static OBJECT *tree = tree_main;	/* the picker builds in a copy of its own (zone_pick) */
static void make_eyes(void);
static short nlf, npw;
static TEDINFO ted_main[TMAX];
static TEDINFO *ted = ted_main;
/* a field's template and valid characters: every field's are the same
   characters, so one string of each serves all, from its end (3 KB less
   than a pair a field; the room for the translation, 7 Nov 2026) */
#define S60(c) c c c c c c c c c c c c c c c c c c c c c c c c c c c c c c \
	c c c c c c c c c c c c c c c c c c c c c c c c c c c c c c
static const char t_line[] = S60("_"), v_any[] = S60("X"), v_digit[] = S60("9");
static short nobj, nted, last_child;

/* ---------------- builder ---------------- */

OBJECT *d_tree(void)
{
	return tree;
}

enum { T_KEEP, T_LOG, T_FALCON, T_DSP, T_COLOUR, T_PFILE, T_START, T_SYSFSEL, T_BELL, T_NOATT, T_LEAVE };
static short s_on[T_LEAVE + 1];		/* keep, log, falcon, dsp, colour, people file, start, system selector, bell; an account's leave */

static short page_of[DMAX], npages, cur_page, page_tab[8];	/* 1 to 7 */
static short list_line;			/* Settings: the line between the list and the page */
#define NTICK 10
static short tick_box[NTICK], tick_lbl[NTICK], tick_var[NTICK], nticks;
static short d_tick(short x, short y, const char *label, short var);
static void d_title(short w, const char *title);

void d_begin(short w, short h)
{
	static short eyes_made;
	nticks = 0;	/* a dialog's ticks are its own */
	npages = list_line = 0;	/* and its pages (Settings) */
	if (!eyes_made) {
		make_eyes();
		eyes_made = 1;
	}
	lf_forget(tree);
	nlf = npw = 0;
	memset(tree, 0, DMAX * sizeof(OBJECT));
	nobj = 1;
	nted = 0;
	last_child = 0;
	tree[0].ob_next = -1;
	tree[0].ob_head = tree[0].ob_tail = -1;
	tree[0].ob_type = G_BOX;
	tree[0].ob_state = OUTLINED;
	tree[0].ob_spec = 0x00021100L;
	tree[0].ob_width = w;
	tree[0].ob_height = h;
}

short d_add(short type, short flags, short state, long spec, short x, short y, short w, short h)
{
	short i = nobj++;
	OBJECT *o = &tree[i];
	o->ob_next = 0;
	o->ob_head = o->ob_tail = -1;
	o->ob_type = type;
	o->ob_flags = flags;
	o->ob_state = state;
	o->ob_spec = spec;
	o->ob_x = x;
	o->ob_y = y;
	o->ob_width = w;
	o->ob_height = h;
	if (last_child)
		tree[last_child].ob_next = i;
	else
		tree[0].ob_head = i;
	tree[0].ob_tail = i;
	last_child = i;
	return i;
}

/* the objects added after box become its children, placed relative to it
   (EFTP's d_nest: a list's rows inside its well, C10) */
static void d_nest(short box)
{
	short i;
	if (last_child == box)
		return;
	tree[box].ob_head = box + 1;
	tree[box].ob_tail = last_child;
	tree[last_child].ob_next = box;
	for (i = box + 1; i <= last_child; i++) {
		tree[i].ob_x -= tree[box].ob_x;
		tree[i].ob_y -= tree[box].ob_y;
	}
	tree[box].ob_next = 0;
	tree[0].ob_tail = box;
	last_child = box;
}

short d_text(short x, short y, const char *s)
{
	return d_add(G_STRING, 0, 0, (long)s, x, y, (short)strlen(s), 1);
}

/* an editable field showing len characters of buf (buf holds len+1) */
static short d_edit(short x, short y, char *buf, short len, char kind)
{
	TEDINFO *t = &ted[nted];
	if (len > 60)
		len = 60;
	buf[len] = 0;
	t->te_ptext = buf;
	t->te_ptmplt = (char *)t_line + (60 - len);
	t->te_pvalid = (char *)(kind == '9' ? v_digit : v_any) + (60 - len);
	t->te_font = 3;
	t->te_just = 0;
	t->te_color = 0x1180;
	t->te_thickness = 0;
	t->te_txtlen = len + 1;
	t->te_tmplen = len + 1;
	nted++;
	return d_add(G_FTEXT, EDITABLE, 0, (long)t, x, y, len, 1);
}

short d_button(short x, short y, short w, const char *s, short flags)
{
	return d_add(G_BUTTON, SELECTABLE | flags, 0, (long)s, x, y, w, 1);
}

void d_end(void)
{
	short i;
	tree[last_child].ob_next = 0;
	tree[nobj - 1].ob_flags |= LASTOB;
	for (i = 0; i < nobj; i++)
		rsrc_obfix(tree, i);
	dlg_3d(tree);		/* the AES's 3D look where it has one (5.6) */
}

/* ---------------- long fields and passwords ----------------
 * A field holds as much as its setting does and shows a window of it
 * that scrolls with the cursor (common/ui/field.c; the AERA guidelines,
 * 5.4): GEM's own fields hold only what they show. A password shows
 * stars; the eye button next to it shows it in clear. form_loop() below
 * is form_do() written out with form_keybd/form_button/objc_edit, so the
 * long fields take their own keys. */

#define LFMAX 12
#define PWMAX 2

static LFIELD lfs[LFMAX];

/* the eye: 16 pixels wide, 16 rows (8 on ST medium), open and crossed */
static const char *const eye_art[16] = {
	"................",
	"................",
	"................",
	".....######.....",
	"...##......##...",
	"..#....##....#..",
	".#....####....#.",
	"#.....####.....#",
	".#....####....#.",
	"..#....##....#..",
	"...##......##...",
	".....######.....",
	"................",
	"................",
	"................",
	"................",
};
static unsigned short eye_open[16], eye_shut[16];

/* a tick box, 16 pixels square, and the tick in it */
static const char *tick_art[16] = {
	"................",
	".##############.",
	".#............#.",
	".#..........#.#.",
	".#.........##.#.",
	".#........##..#.",
	".#.......##...#.",
	".#.##...##....#.",
	".#.###.##.....#.",
	".#..####......#.",
	".#...##.......#.",
	".#............#.",
	".#............#.",
	".#............#.",
	".##############.",
	"................",
};
static unsigned short tick_on[16], tick_off[16];
static BITBLK tick_on_blk, tick_off_blk;

static void make_ticks(void)
{
	/* half height on 8-pixel screens: every other line, and the frame */
	short tall = gl_hchar >= 16, rows = tall ? 16 : 8, r, c;
	for (r = 0; r < rows; r++) {
		const char *src = tick_art[tall ? r : (r == rows - 1 ? 14 : r * 2 + (r ? 0 : 1))];
		unsigned short v = 0, frame = 0;
		for (c = 0; c < 16; c++) {
			v = (unsigned short)((v << 1) | (src[c] == '#'));
			frame = (unsigned short)((frame << 1) | (src[c] == '#' && (c == 1 || c == 14 || r == 0 || r == rows - 1 ||
										(tall && (r == 1 || r == 14)))));
		}
		tick_on[r] = v;
		tick_off[r] = tall ? (r == 1 || r == 14 ? v : (r == 0 || r == 15 ? 0 : 0x4002)) : (r == 0 || r == rows - 1 ? v : 0x4002);
	}
	tick_on_blk.bi_pdata = tick_on;
	tick_off_blk.bi_pdata = tick_off;
	tick_on_blk.bi_wb = tick_off_blk.bi_wb = 2;
	tick_on_blk.bi_hl = tick_off_blk.bi_hl = rows;
	tick_on_blk.bi_color = tick_off_blk.bi_color = 1;
}
static BITBLK eye_blk[PWMAX];
static short eye_obj[PWMAX];	/* its button */
static LFIELD *eye_lf[PWMAX];	/* and its field */

static void make_eyes(void)
{
	short tall = gl_hchar >= 16, r, rows = tall ? 16 : 8, c;
	for (r = 0; r < rows; r++) {
		const char *src = eye_art[tall ? r : r * 2 + 1];
		unsigned short v = 0;
		for (c = 0; c < 16; c++)
			v = (v << 1) | (src[c] == '#');
		eye_open[r] = v;
		/* crossed out: a diagonal from bottom left to top right */
		eye_shut[r] = v | (0x8000 >> ((rows - 1 - r) * 16 / rows)) | (0x4000 >> ((rows - 1 - r) * 16 / rows));
	}
}

/* a field showing len characters of text, which holds cap (and cap+1
   bytes); mask '*': a password, with its eye button after it */
static short d_long(short x, short y, char *text, short len, short cap, char mask)
{
	LFIELD *f = &lfs[nlf++];
	short obj = d_edit(x, y, f->view, len, 'X');
	lf_init(f, tree, obj, text, cap, mask);
	if (mask) {
		BITBLK *b = &eye_blk[npw];
		b->bi_pdata = eye_open;
		b->bi_wb = 2;
		b->bi_hl = gl_hchar >= 16 ? 16 : 8;
		b->bi_x = b->bi_y = 0;
		b->bi_color = 1;
		eye_lf[npw] = f;
		eye_obj[npw++] = d_add(G_IMAGE, TOUCHEXIT, 0, (long)b, x + len + 1, y, 2, 1);
	}
	return obj;
}

/* field i in a thin frame */
static short d_framed(short i)
{
	TEDINFO *t = (TEDINFO *)tree[i].ob_spec;
	tree[i].ob_type = G_FBOXTEXT;
	t->te_thickness = -1;
	t->te_color = 0x1180;
	return i;
}

/* a number field in a thin frame */
static short d_field(short x, short y, char *buf, short len, char kind)
{
	return d_framed(d_edit(x, y, buf, len, kind));
}

static LFIELD *lf_at(short obj)
{
	short i;
	for (i = 0; i < nlf; i++)
		if (lfs[i].obj == obj && obj > 0)
			return &lfs[i];
	return 0;
}

/* an object drawn again where the dialog is now, through what shows of
   it (a dialog may be a window, and moved: the guidelines, 3.5) */
static void draw_obj(short obj)
{
	dlg_draw(tree, obj);
}

static short first_editable(void)
{
	short i;
	for (i = 1; i < nobj; i++)
		if (tree[i].ob_flags & EDITABLE)
			return i;
	return 0;
}

/* what Esc presses (the guidelines, 3.2): Cancel, else the only button
   that ends the dialog (OK in a box that only says something); 0 when
   neither is there */
static short esc_button(void)
{
	short i, exits = 0, last = 0;
	for (i = 1; i < nobj; i++) {
		if (tree[i].ob_type != G_BUTTON || !(tree[i].ob_flags & EXIT))
			continue;
		if (!strcmp((const char *)tree[i].ob_spec, "Cancel"))
			return i;
		exits++;
		last = i;
	}
	return exits == 1 ? last : 0;
}

/* form_do, with password fields, the clipboard (^C ^X ^V), Esc and Undo
   as the guidelines (3.5) have them: Esc empties the field the cursor is
   in, as GEM's form_do does, and cancels only a dialog without one; Undo
   cancels */
static short band_obj;			/* the open dialog's band, 0 none */
static void band_badge(void);

/* while one of these dialogs runs, the windows under it aren't drawn
   (main.c draws the badge's place once it is gone) */
int dialog_up;

/* The keyboard's reach (D25, 5.10; decided 10 Nov 2026,
   as the family's Settings engine): Tab and Shift+Tab go through the
   dialog's text fields and controls (ticks, the buttons that open a list
   or another dialog) and, in Settings, the list of pages; Space acts on
   the control the focus is on, Up and Down choose a page in the list; a
   thin ring shows the focus, once a key has moved it. A click takes the
   ring away and puts the focus where it is. */
static short kfocus;			/* 0 the text cursor (or nothing), -1 the page list, else the control */
#define RING 2				/* the ring is this far outside its object */

static short ring_obj(void)
{
	return kfocus > 0 ? kfocus : kfocus < 0 && npages ? page_tab[cur_page] : 0;
}

static void ring_draw(void)
{
	short o = ring_obj(), x, y;
	GRECT r, c;
	if (!o)
		return;
	objc_offset(tree, o, &x, &y);
	r.x = (short)(x - RING);
	r.y = (short)(y - RING);
	r.w = (short)(tree[o].ob_width + 2 * RING);
	r.h = (short)(tree[o].ob_height + 2 * RING);
	c = r;
	if (!dlg_cut(&c.x, &c.y, &c.w, &c.h))
		return;
	graf_mouse(M_OFF, 0);
	clip_on(&c);
	frame(&r, 1);
	clip_off();
	graf_mouse(M_ON, 0);
}

static void ring_more(short x, short y, short w, short h)
{
	(void)x, (void)y, (void)w, (void)h;
	ring_draw();
}

/* the ring gone (the object and 3 pixels round it drawn again), the focus
   back to the text cursor */
static void ring_erase(void)
{
	short o = ring_obj(), list = kfocus < 0;
	kfocus = 0;
	if (!o)
		return;
	dlg_draw_range(tree, o, o, (short)(o + 1), 1, 0);
	if (list && list_line)
		dlg_draw_one(tree, list_line);
}

static int is_tick_lbl(short i)
{
	short k;
	for (k = 0; k < nticks; k++)
		if (tick_lbl[k] == i)
			return 1;
	return 0;
}

static int is_eye(short i)
{
	short k;
	for (k = 0; k < npw; k++)
		if (eye_obj[k] == i)
			return 1;
	return 0;
}

static int is_page_tab(short i)
{
	short k;
	for (k = 1; k <= npages; k++)
		if (page_tab[k] == i)
			return 1;
	return 0;
}

/* where Tab goes, in the order the dialog was made: the page list first
   (Settings), then the page's text fields and controls */
static short stops(short *out, short max)
{
	short i, n = 0;
	if (npages && n < max)
		out[n++] = -1;
	for (i = 1; i < nobj && n < max; i++) {
		OBJECT *o = &tree[i];
		if (o->ob_state & DISABLED)
			continue;
		if (o->ob_flags & HIDETREE)
			continue;		/* on a page not shown (the tree is flat) */
		if (o->ob_flags & EDITABLE)
			out[n++] = i;
		else if ((o->ob_flags & TOUCHEXIT) && !is_tick_lbl(i) && !is_page_tab(i) && !is_eye(i))
			out[n++] = i;
	}
	return n;
}

static short form_loop(short start)
{
	short next = start ? start : first_editable(), edit = 0, idx = 0, cont = 1;
	short m[8];
	AEVENT e;
	dialog_up++;
	if (kfocus > 0 && (tree[kfocus].ob_flags & HIDETREE))
		kfocus = 0;
	if (kfocus) {			/* the focus stays on its control (a tick, a list): no cursor */
		next = 0;
		ring_draw();
	}
	dlg_more(ring_more);
	while (cont) {
		if (next && next != edit) {
			edit = next;
			next = 0;
			if (lf_at(edit))
				lf_enter(lf_at(edit), &idx);
			else
				objc_edit(tree, edit, 0, &idx, ED_INIT);
		}
		/* messages too: EContact's answers can't wait (the guidelines, 4.1) */
		dlg_evnt(MU_KEYBD | MU_BUTTON | MU_MESAG | MU_TIMER, 2, 1, 1, 250, m, &e);
		if (e.which & MU_MESAG)
			ui_modal_message(m);
		if (e.which & MU_KEYBD) {
			LFIELD *lf = lf_at(edit);
			short sc = KEY_SCAN(e.kreturn);
			if ((e.kreturn & 0xff) == 0x1b)
				e.kreturn = 0x011b;	/* ^[ is Esc, for objc_edit too */
			if (sc == 0x0f) {
				/* Tab, Shift+Tab: the next or the last stop */
				short st[DMAX / 2], n = stops(st, DMAX / 2), i, at = -1, to;
				int back = (e.kstate & (K_LSHIFT | K_RSHIFT)) != 0;
				for (i = 0; i < n; i++)
					if (st[i] == (kfocus ? kfocus : edit))
						at = i;
				if (n) {
					to = at < 0 ? (back ? st[n - 1] : st[0])
					    : st[(at + (back ? n - 1 : 1)) % n];
					ring_erase();
					if (to > 0 && (tree[to].ob_flags & EDITABLE)) {
						next = to;	/* the cursor goes there */
					} else {
						if (edit)
							objc_edit(tree, edit, 0, &idx, ED_END);
						edit = next = 0;
						kfocus = to;
						ring_draw();
					}
				}
			} else if (kfocus > 0 && sc == 0x39) {
				/* Space: the control acts, as clicked */
				next = kfocus;
				cont = 0;
			} else if (kfocus < 0 && (sc == 0x48 || sc == 0x50)) {
				/* Up, Down in the page list: that page */
				short p = (short)(cur_page + (sc == 0x48 ? -1 : 1));
				if (p >= 1 && p <= npages) {
					ring_erase();	/* off the old name; on the new one when the page shows */
					kfocus = -1;
					next = page_tab[p];
					cont = 0;
				}
			} else if (kfocus && sc != 0x1c && sc != 0x72 && sc != 0x01 && sc != 0x61 && sc != 0x44) {
				/* a key the control doesn't take (Return, Esc, Undo,
				   F10 go on as before) */
			} else if (sc == 0x44) {
				/* F10: the Hebrew keyboard on or off, here too (as
				   common's dlg_do; decided 6 Nov 2026); the band's badge
				   shows it */
				set_hebrew_kbd(!hebrew_kbd);
				if (band_obj && !dlg_in_window()) {
					dlg_draw(tree, band_obj);
					band_badge();
				}
			} else if (dlg_cancel_key(e.kreturn, edit != 0) && esc_button()) {
				/* Undo, or Esc where no field has the cursor:
				   Cancel, as if clicked */
				next = esc_button();
				cont = 0;
			} else if (lf && lf_key(lf, e.kreturn, key_char(e.kstate, e.kreturn), e.kstate, &idx)) {
				/* the long field took it: a letter, an edit, ^C ^X ^V */
			} else if (edit && !lf && clip_key(e.kreturn)) {
				clip_edit(tree, edit, &idx, e.kreturn);
			} else {
				short kr;
				cont = form_keybd(tree, edit, next, e.kreturn, &next, &kr);
				if (kr && !lf && edit) {	/* a long field's text isn't objc_edit's */
					/* a letter key types its Hebrew letter while that
					   keyboard is on */
					if ((kr & 0xff) == (e.kreturn & 0xff))
						kr = (short)((kr & 0xff00) | key_char(e.kstate, e.kreturn));
					objc_edit(tree, edit, kr, &idx, ED_CHAR);
				}
			}
		}
		if (e.which & MU_BUTTON) {
			short obj = objc_find(tree, 0, 8, e.mx, e.my), i, k = -1;
			if (kfocus)
				ring_erase();	/* a click: the focus where it is */
			for (i = 0; i < npw; i++)
				if (eye_obj[i] == obj && obj > 0)
					k = i;
			if (k >= 0) {
				/* show or hide the password; the dialog stays */
				LFIELD *f = eye_lf[k];
				eye_blk[k].bi_pdata = f->mask ? eye_shut : eye_open;
				lf_mask(f, f->mask ? 0 : '*', &idx, edit == f->obj);
				draw_obj(eye_obj[k]);
				evnt_timer_(150);
			} else if (obj < 0) {
				next = 0;
			} else {
				cont = form_button(tree, obj, e.breturn, &next);
			}
		}
		if (!cont || (next && next != edit))
			if (edit)
				objc_edit(tree, edit, 0, &idx, ED_END);
	}
	dlg_more(0);
	dialog_up--;
	return next;
}

/* the dialog opened (over the screen on TOS, in a window of the AES's on
   MiNT and MagiC: dialog.h), run and put away; name: its window's title */
static int tick_hit(short r);

static short d_do_named(const char *name, short edit)
{
	short x, y, w, h, r;
	dlg_name(name);
	if (band_obj)
		dlg_band(band_obj);	/* in a window its title says it (3.5) */
	dlg_open(tree, &x, &y, &w, &h);
	kfocus = 0;
	do
		r = form_loop(edit) & 0x7fff;
	while (tick_hit(r));	/* a bitmap tick (5.6): changed, and on */
	dlg_close();
	band_obj = 0;
	tree[r].ob_state &= ~SELECTED;
	nlf = npw = 0;
	return r;
}

static int selected(short i)
{
	return (tree[i].ob_state & SELECTED) != 0;
}

/* ---------------- account ---------------- */

/* row r of the account dialog: r lines and a gap of a_gap pixels a row
   from the first field's down; p pixels more */
static short a_gap;
#define AYP(r, p) ((short)((r) | ((((r) > 3 ? (r) - 3 : 0) * a_gap + (p)) << 8)))
#define AY(r) AYP(r, 0)

int dlg_account(ACCOUNT *a)
{
	/* as long as the account's own (store.h); the fields show less */
	static char name[32], full[64], email[96], host[64], port[7], user[96], pass[64],
		    shost[64], sport[7], suser[96], spass[64];
	short f_name, f_full, f_email, f_imap, f_pop, f_host, f_port, f_user, f_pass,
	      f_shost, f_sport, f_suser, f_spass, b_ok, b_del, r;

	str_copy(name, a->name, sizeof(name));
	str_copy(full, a->fullname, sizeof(full));
	str_copy(email, a->email, sizeof(email));
	if (opt.falcon && !a->dhost[0])
		acct_preset(a);
	str_copy(host, opt.falcon ? a->dhost : a->host, sizeof(host));
	snprintf(port, sizeof(port), "%u", opt.falcon ? acct_port(a, 0) : a->port);
	/* each mode has its own login: a Direct connection's goes to the provider,
	   the gateway's to the AERA Gateway (which may want something else) */
	acct_fill_logins(a);
	str_copy(user, opt.falcon ? a->duser : a->user, sizeof(user));
	str_copy(pass, opt.falcon ? a->dpass : a->pass, sizeof(pass));
	str_copy(shost, opt.falcon ? a->dsmtphost : a->smtphost, sizeof(shost));
	snprintf(sport, sizeof(sport), "%u", opt.falcon ? acct_port(a, 1) : a->smtpport);
	str_copy(suser, opt.falcon ? a->dsmtpuser : a->smtpuser, sizeof(suser));
	str_copy(spass, opt.falcon ? a->dsmtppass : a->smtppass, sizeof(spass));

	/* every field in a frame (the guidelines, 5.7), the rows a few
	   pixels apart so the frames don't touch */
	a_gap = gl_hchar >= 16 ? 3 : 2;
	d_begin(62, (short)(21 + (16 * a_gap + gl_hchar - 1) / gl_hchar));
	d_title(62, "Mail account");
	d_text(2, 1, opt.falcon ? "Direct connection: the provider's servers"
				: "The Gateway's servers and login");
	d_text(2, AY(3), "Account name:");
	f_name = d_framed(d_long(17, AY(3), name, 30, sizeof(name) - 1, 0));
	d_text(2, AY(4), "Your name:");
	f_full = d_framed(d_long(17, AY(4), full, 30, sizeof(full) - 1, 0));
	d_text(2, AY(5), "E-mail:");
	f_email = d_framed(d_long(17, AY(5), email, 42, sizeof(email) - 1, 0));

	d_text(2, AY(7), "Incoming mail:");
	f_imap = d_add(G_BUTTON, SELECTABLE | RBUTTON, a->pop ? 0 : SELECTED, (long)"IMAP", 17, AY(7), 8, 1);
	f_pop = d_add(G_BUTTON, SELECTABLE | RBUTTON, a->pop ? SELECTED : 0, (long)"POP3", 27, AY(7), 8, 1);
	d_text(2, AY(8), "Server:");
	f_host = d_framed(d_long(17, AY(8), host, 30, sizeof(host) - 1, 0));
	d_text(49, AY(8), "Port:");
	f_port = d_field(55, AY(8), port, 5, '9');
	d_text(2, AY(9), "User:");
	f_user = d_framed(d_long(17, AY(9), user, 42, sizeof(user) - 1, 0));
	d_text(2, AY(10), "Password:");
	f_pass = d_framed(d_long(17, AY(10), pass, 30, sizeof(pass) - 1, '*'));
	/* 3 pixels down: the 3D outset (5.6) clear of the password above */
	nticks = 0;
	s_on[T_LEAVE] = a->leave;
	d_tick(17, AYP(11, 3), "POP3: leave mail on the server", T_LEAVE);	/* a tick (D23) */

	d_text(2, AY(13), "Outgoing (SMTP)");
	d_text(2, AY(14), "Server:");
	f_shost = d_framed(d_long(17, AY(14), shost, 30, sizeof(shost) - 1, 0));
	d_text(49, AY(14), "Port:");
	f_sport = d_field(55, AY(14), sport, 5, '9');
	d_text(2, AY(15), "User:");
	f_suser = d_framed(d_long(17, AY(15), suser, 42, sizeof(suser) - 1, 0));
	d_text(2, AY(16), "Password:");
	f_spass = d_framed(d_long(17, AY(16), spass, 30, sizeof(spass) - 1, '*'));
	d_text(17, AY(17), "(empty: as incoming, \"-\": no login)");

	b_del = d_button(2, AY(19), 10, "Delete", EXIT);
	d_button(38, AY(19), 10, "Cancel", EXIT);
	b_ok = d_button(50, AY(19), 10, "OK", EXIT | DEFAULT);
	d_end();
	(void)f_name; (void)f_full; (void)f_email; (void)f_host; (void)f_port; (void)f_user;
	(void)f_pass; (void)f_shost; (void)f_sport; (void)f_suser; (void)f_spass;
	(void)f_imap;

	r = d_do_named("Account", f_name);
	if (r == b_del) {
		if (alert(2, "[2][Delete the account|\"%s\"?|(Its mail stays on the server.)][Delete|Cancel]", a->name) == 1)
			return -1;
		return 0;
	}
	if (r != b_ok)
		return 0;
	str_copy(a->name, name[0] ? name : "Mail", sizeof(a->name));
	str_copy(a->fullname, full, sizeof(a->fullname));
	str_copy(a->email, email, sizeof(a->email));
	a->pop = selected(f_pop);
	if (opt.falcon) {
		str_copy(a->dhost, host, sizeof(a->dhost));
		a->dport = (unsigned short)atoi(port);
		if (!a->dport)
			a->dport = a->pop ? 995 : 993;
		acct_preset_kind(a);	/* IMAP's server for POP3, or the other way */
	} else {
		str_copy(a->host, host, sizeof(a->host));
		a->port = (unsigned short)atoi(port);
		if (!a->port)
			a->port = a->pop ? 110 : 143;
	}
	if (opt.falcon) {
		str_copy(a->duser, user, sizeof(a->duser));
		str_copy(a->dpass, pass, sizeof(a->dpass));
	} else {
		str_copy(a->user, user, sizeof(a->user));
		str_copy(a->pass, pass, sizeof(a->pass));
	}
	a->leave = s_on[T_LEAVE];
	if (opt.falcon) {
		str_copy(a->dsmtphost, shost, sizeof(a->dsmtphost));
		a->dsmtpport = (unsigned short)atoi(sport);
		if (!a->dsmtpport)
			a->dsmtpport = 465;
		/* a new account: the provider's servers from the address */
		if (!a->dhost[0])
			acct_preset(a);
	} else {
		str_copy(a->smtphost, shost, sizeof(a->smtphost));
		a->smtpport = (unsigned short)atoi(sport);
		if (!a->smtpport)
			a->smtpport = 587;
	}
	if (opt.falcon) {
		str_copy(a->dsmtpuser, suser, sizeof(a->dsmtpuser));
		str_copy(a->dsmtppass, spass, sizeof(a->dsmtppass));
	} else {
		str_copy(a->smtpuser, suser, sizeof(a->smtpuser));
		str_copy(a->smtppass, spass, sizeof(a->smtppass));
	}
	acct_fill_logins(a);		/* a new account: the other mode starts the same */
	return 1;
}

/* ---------------- settings ---------------- */

/* ---------------- settings ----------------
 * A black title band, a list of parts on the left (the chosen one in a
 * black bar) and that part's settings on the right: ticks (a box that is
 * crossed when on, clicked on the box or its words) and framed fields. */

static char s_zone[40], s_zlabel[42], s_check[4], s_page[5], s_wrap[3], s_big[5];
#define SIG_ROWS 4
#define SIG_W 40			/* a row shows */
#define SIG_CAP 78			/* and holds: a line of mail */
static char s_sig[SIG_ROWS][SIG_CAP + 1];	/* the signature, a line a row */
#define PDIR_W 32
static char s_pdir[sizeof(opt.peopledir)];	/* EContact's folder */
static short pages_obj;		/* the box the pages show in */

static TEDINFO *d_ted(const char *text, short just, short color)
{
	TEDINFO *t = &ted[nted++];
	t->te_ptext = (char *)text;
	t->te_ptmplt = "";
	t->te_pvalid = "";
	t->te_font = 3;
	t->te_just = just;
	t->te_color = color;
	t->te_thickness = 0;
	t->te_txtlen = (short)strlen(text) + 1;
	t->te_tmplen = 1;
	return t;
}

/* black band across the top, white title */

static void d_band(short w, const char *title)
{
	band_obj = d_add(G_BOXTEXT, 0, 0, (long)d_ted(title, 0, 0x1071), 0, 0, w, 1);
}

/* a dialog's title as the family's black band across its top (D22): in
   a MiNT or MagiC window the window's title says it instead (dlg_band) */
static char band_text[8][64];
static short band_next;

static void d_title(short w, const char *title)
{
	char *t = band_text[band_next++ & 7];
	t[0] = ' ';
	str_copy(t + 1, title, sizeof(band_text[0]) - 1);
	d_band(w, t);
}

static short d_tick(short x, short y, const char *label, short var)
{
	short k = nticks++;
	tick_var[k] = var;
	if (!tick_on_blk.bi_pdata)
		make_ticks();
	tick_box[k] = d_add(G_IMAGE, TOUCHEXIT, 0, (long)(s_on[var] ? &tick_on_blk : &tick_off_blk), x, y, 2, 1);
	tick_lbl[k] = d_add(G_STRING, TOUCHEXIT, 0, (long)label, x + 3, y, (short)strlen(label), 1);
	return k;
}

static void tick_draw(short k)
{
	tree[tick_box[k]].ob_spec = (long)(s_on[tick_var[k]] ? &tick_on_blk : &tick_off_blk);
	dlg_draw(tree, tick_box[k]);
}

/* decided 25 Dec 2026: what NOATT= adds to this file's code moves what follows it, so a pad (a branch
   over N bytes) after each place puts the rest back at 2.49's places mod 256 (guidelines 1.2, the
   speed rig); refit with the sizes below when the code before them changes */
#ifdef __mc68000__
#define PLACE_PAD(n) __asm__ volatile("bra.w 9f\n\t.skip " #n "\n9:")
#else
#define PLACE_PAD(n) ((void)0)
#endif

static void noatt_note(void);

/* r a tick or its label: switched, drawn, 1 */
static int tick_hit(short r)
{
	short k;
	for (k = 0; k < nticks; k++)
		if (r == tick_box[k] || r == tick_lbl[k]) {
			if (!(tree[tick_box[k]].ob_state & DISABLED)) {
				s_on[tick_var[k]] = !s_on[tick_var[k]];
				tick_draw(k);
				evnt_timer_(120);
				if (tick_var[k] == T_NOATT && s_on[T_NOATT])
					noatt_note();
			}
			PLACE_PAD(174);
			return 1;
		}
	return 0;
}

/* rows of a part: y in characters plus a few pixels per framed field
   above, so the frames don't touch */
/* rows of a part, with some air between them: row n of a part starting
   at line y is n lines and n gaps down (6 pixels with the 16-pixel font) */
static short row_y0, row_gap;
#define ROW(n) ((short)((row_y0 + (n)) | ((2 + (n) * row_gap) << 8)))

static void rows_at(short y)
{
	row_y0 = y;
	row_gap = (short)(gl_hchar * 3 / 8);
}

/* objects added from here on belong to page p (0: always shown) */
static short adding_page;

static void page_mark(short from)
{
	short i;
	for (i = from; i < nobj; i++)
		page_of[i] = adding_page;
}

static void show_page(short p, int draw)
{
	short i;
	cur_page = p;
	for (i = 1; i < nobj; i++) {
		if (!page_of[i])
			continue;
		if (page_of[i] == p) {
			tree[i].ob_flags &= ~HIDETREE;
			if (tree[i].ob_type == G_FTEXT || tree[i].ob_type == G_FBOXTEXT)
				tree[i].ob_flags |= EDITABLE;
		} else {
			tree[i].ob_flags |= HIDETREE;
			tree[i].ob_flags &= ~EDITABLE;
		}
	}
	/* the chosen page in a black bar, white words (5.6: not SELECTED,
	   which the 3D look draws as pressed in) */
	for (i = 1; i <= npages; i++) {
		tree[page_tab[i]].ob_state = 0;
		((TEDINFO *)tree[page_tab[i]].ob_spec)->te_color = i == p ? 0x1071 : 0x1180;
	}
	if (draw) {
		short k;
		for (k = 1; k <= npages; k++)
			dlg_draw(tree, page_tab[k]);
		if (pages_obj)
			dlg_draw(tree, pages_obj);
	}
}

static short first_edit(void)
{
	short i;
	for (i = 1; i < nobj; i++)
		if ((tree[i].ob_flags & EDITABLE) && !(tree[i].ob_flags & HIDETREE))
			return i;
	return 0;
}

/* the zone button: its name, the offset now, and "..." */
static short zone_btn;

/* Options > Translate's language (decided 7 Nov 2026: chosen in Settings) */
static const char *const lang_name[] = { "English", "Hebrew", "German", "French", "Spanish", "Italian",
					 "Portuguese", "Dutch", "Russian", "Arabic" };
static const char *const lang_code[] = { "en", "he", "de", "fr", "es", "it", "pt", "nl", "ru", "ar" };
#define NLANG ((short)(sizeof(lang_code) / sizeof(lang_code[0])))
static short lang_btn, langs_btn = -1;
static char s_lang[TR_LANG];	/* the language chosen: its code */
static char s_llabel[16];

/* a language's name for code: ours, else the Gateway's (its installed
   list, when it has been asked), else the code */
static void lang_name_of(const char *code, char *out, const TR_LANGS *l)
{
	short k;
	for (k = 0; k < NLANG; k++)
		if (!strcmp(lang_code[k], code)) {
			str_copy(out, lang_name[k], LANGS_NAME);
			return;
		}
	for (k = 0; l && k < l->n; k++)
		if (!strcmp(l->l[k].code, code)) {
			langs_name(&l->l[k], out);
			return;
		}
	str_copy(out, code, LANGS_NAME);
}

static void lang_label(void)
{
	/* a pop-up's button: the name, a down arrow at the end (guidelines 5.7) */
	char name[LANGS_NAME];
	short n;
	lang_name_of(s_lang, name, 0);
	n = (short)strlen(name);
	if (n > 11)
		n = 11;
	memset(s_llabel, ' ', 14);
	s_llabel[14] = 0;
	memcpy(s_llabel + 1, name, n);
	s_llabel[13] = 2;
}

/* Translate into's pop-up: English and the languages the Gateway has
   installed (Settings > Languages... changes them); -1 for none chosen */
static short lang_pick(short x, short y)
{
	/* the names, 2 KB, only while the pop-up is up (a 1 MB ST's 300 KB,
	   12 Dec 2026) */
	char (*names)[LANGS_NAME + 1];
	static const char *labels[TR_LANGS_MAX];
	static short code_of[TR_LANGS_MAX];
	const TR_LANGS *l = xlate_installed();
	short n = 0, k, r, sel = 0;
	if (!l)
		return -1;
	if ((names = malloc(TR_LANGS_MAX * sizeof(*names))) == 0) {
		alert(1, "[1][Not enough memory for|the languages.][ OK ]");
		return -1;
	}
	for (k = 0; k < l->n && n < TR_LANGS_MAX; k++)
		if (l->l[k].installed || !strcmp(l->l[k].code, "en")) {
			/* the current choice ticked (D27, 5.7) */
			int cur = !strcmp(l->l[k].code, s_lang);
			names[n][0] = '\x08';
			lang_name_of(l->l[k].code, names[n] + cur, l);
			if (cur)
				sel = n;
			labels[n] = names[n];
			code_of[n] = k;
			n++;
		}
	r = n ? popup_over(x, y, labels, n, sel) : -1;	/* over its button, the ticked row on it */
	free(names);
	if (r >= 0)
		str_copy(s_lang, l->l[code_of[r]].code, sizeof(s_lang));
	return r;
}

static void zone_label(void)
{
	const TZONE *z = tz_find(s_zone);
	char off[16];
	short n, o;
	if (!z)
		z = tz_utc();
	tz_label(z, zone_utc_now(), off, sizeof(off));
	memset(s_zlabel, ' ', 28);
	s_zlabel[28] = 0;
	n = (short)strlen(z->name);
	o = (short)strlen(off);
	if (n > 22 - o)
		n = (short)(22 - o);
	memcpy(s_zlabel + 1, z->name, n);
	memcpy(s_zlabel + 24 - o, off, o);
	/* a long list (some 400 zones) opens the list dialog, not a pop-up:
	   its button ends in "...", without a down arrow (the guidelines,
	   5.7) */
	memcpy(s_zlabel + 25, "...", 3);
}

static short pick_w(const char *title, const char **items, short n, short lw);
static short pick_from;		/* the row a picker starts on */
/* the settings dialog, kept aside while a picker builds in the one tree */
typedef struct {
	OBJECT tree[DMAX];
	TEDINFO ted[TMAX];
	short page[DMAX], n[5];
	OBJECT *tree_was;
	TEDINFO *ted_was;
} KEEP;
static GRECT pick_area;		/* where the last picker was */

/* every zone with its offset now; the one chosen goes into s_zone */
static void zone_pick(void)
{
	/* allocated while the picker is up: about 7 KB a small Atari needs
	   the rest of the time */
	struct {
		char lab[120][40];
		const char *items[120];
		KEEP keep;
	} *z = malloc(sizeof(*z));
	long now = zone_utc_now();
	short n = (short)tz_count(), i, sel = 0;
	if (!z) {
		alert(1, "[1][Not enough memory for|the list of time zones.][ OK ]");
		return;
	}
	if (n > 120)
		n = 120;
	for (i = 0; i < n; i++) {
		const TZONE *t = tz_index(i);
		char off[16];
		tz_label(t, now, off, sizeof(off));
		snprintf(z->lab[i], sizeof(z->lab[i]), "%-28s %s", t->name, off);
		z->items[i] = z->lab[i];
		if (!strcmp(t->name, s_zone))
			sel = i;
	}
	/* the picker builds in a tree of its own, at another address: under
	   XaAES the one tree built over the open Settings window again took
	   the form_button of its Cancel into the AES's stale record of the
	   window's tree, a bus error (20 Dec 2026). The settings stay where
	   they are, their records and counts kept aside. */
	memcpy(z->keep.page, page_of, sizeof(z->keep.page));
	z->keep.tree_was = tree;
	z->keep.ted_was = ted;
	tree = z->keep.tree;
	ted = z->keep.ted;
	z->keep.n[0] = nobj;
	z->keep.n[1] = nted;
	z->keep.n[2] = last_child;
	z->keep.n[3] = npw;
	z->keep.n[4] = nlf;
	pick_from = sel;
	i = pick_w("Your time zone", z->items, n, 38);
	pick_from = 0;
	tree = z->keep.tree_was;
	ted = z->keep.ted_was;
	memcpy(page_of, z->keep.page, sizeof(z->keep.page));
	nobj = z->keep.n[0];
	nted = z->keep.n[1];
	last_child = z->keep.n[2];
	npw = z->keep.n[3];
	nlf = z->keep.n[4];
	free(z);
	if (i >= 0)
		str_copy(s_zone, tz_index(i)->name, sizeof(s_zone));
	zone_label();
}

/* EContact's folder: the folder of a file chosen in it (CONTACTS.TXT) */
static short pdir_btn = -1, pdir_field;

static void pdir_pick(void)
{
	char path[200], name[16], *e;
	short button = 0;
	/* copied, not an initialised array: GCC cleared its tail with a
	   clr.w at an odd frame offset, an address error on a 68000
	   (common/tools/oddaccess.py) */
	str_copy(name, "contacts.txt", sizeof(name));
	if (s_pdir[0])
		path_join(path, sizeof(path), s_pdir, "*.*");
	else
		str_copy(path, "C:\\*.*", sizeof(path));
	if (!fsel_exinput(path, name, &button, "Where is CONTACTS.TXT?") || !button)
		return;
	e = strrchr(path, '\\');
	if (e)
		*e = 0;
	str_copy(s_pdir, path, sizeof(s_pdir));
	if (lf_at(pdir_field))
		lf_end(lf_at(pdir_field));	/* the field shows the new one */
}

/* the Hebrew keyboard's badge at the right end of the title band, white
   on the black (decided 6 Nov 2026; guideline 5.3). In a window the band is
   hidden and the AES's title says it: no badge there */
static void band_badge(void)
{
	GRECT b;
	short keep_cw = cw, keep_ch = ch, dw, dh;
	if (!band_obj || !hebrew_kbd || dlg_in_window())
		return;
	objc_offset(tree, band_obj, &b.x, &b.y);
	b.w = tree[band_obj].ob_width;
	b.h = tree[band_obj].ob_height;
	graf_mouse(M_OFF, 0);
	vst_font(vdi_h, 1);
	vst_height(vdi_h, gl_hchar >= 16 ? 13 : 6, &dw, &dh);	/* the AES's font: the badge's size */
	clip_on(&b);
	hebrew_badge_right(vdi_h, b.x, b.y, b.w, b.h, 0);
	clip_off();
	font_reselect();
	cw = keep_cw;
	ch = keep_ch;
	attr_forget();
	graf_mouse(M_ON, 0);
}

/* the dialog stays open while ticks and pages change */
/* Settings' numbers in their ranges, or an alert that says what to type
   (decided 9 Nov 2026: D30, the words approved): the page shown with the
   field, which gets the cursor; nothing is saved until they are */
static short f_page, f_wrap, f_big, s_ok_obj, s_next_edit;

static int settings_numbers_ok(void)
{
	short pg = (short)atoi(s_page), wr = (short)atoi(s_wrap), big = (short)atoi(s_big), page = 0, field = 0;
	if (pg < 20 || pg > 1000) {
		alert(1, "[1][Messages per page:|type a number from 20 to 1000.][ OK ]");
		page = page_of[f_page];
		field = f_page;
	} else if (big < 50 || big > 9999) {
		alert(1, "[1][Messages larger than ... KB:|type a number from 50 to 9999.][ OK ]");
		page = page_of[f_big];
		field = f_big;
	} else if (wr < 40 || wr > 78) {
		alert(1, "[1][Wrap lines at column:|type a number from 40 to 78.][ OK ]");
		page = page_of[f_wrap];
		field = f_wrap;
	}
	if (!field)
		return 1;
	if (page && page != cur_page)
		show_page(page, 1);
	s_next_edit = field;
	return 0;
}

static short settings_run(short pages_box)
{
	short x, y, w, h, r, k;
	pages_obj = pages_box;
	dlg_name("Settings");
	if (band_obj)
		dlg_band(band_obj);	/* in a window its title says it (3.5) */
	dlg_open(tree, &x, &y, &w, &h);
	band_badge();
	kfocus = 0;
	for (;;) {
		r = form_loop(s_next_edit ? s_next_edit : first_edit()) & 0x7fff;
		s_next_edit = 0;
		if (tick_hit(r))
			continue;
		for (k = 1; k <= npages; k++)
			if (r == page_tab[k])
				break;
		if (k <= npages) {
			if (k != cur_page)
				show_page(k, 1);
			continue;
		}
		if (r == pdir_btn) {
			/* EContact's folder in the file selector, then the
			   settings again over what it covered */
			tree[r].ob_state &= ~SELECTED;
			pdir_pick();
			ui_redraws();
			dlg_draw(tree, 0);
			band_badge();
			continue;
		}
		if (r == lang_btn) {
			/* the languages, a pop-up at the button */
			short bx, by, k;
			tree[r].ob_state &= ~SELECTED;
			objc_offset(tree, r, &bx, &by);
			popup_put_back = 1;	/* no pop-up drawn yet (the list may not come) */
			k = lang_pick(bx, by);
			if (!popup_put_back)
				win_redraw_area(&popup_area);
			if (k >= 0)
				lang_label();
			if (!dlg_in_window() && !popup_put_back) {
				dlg_draw(tree, 0);
				band_badge();
			} else {
				dlg_draw(tree, r);
			}
			continue;
		}
		if (r == langs_btn) {
			/* the family's Languages dialog over the settings, then
			   the settings again over what it covered */
			tree[r].ob_state &= ~SELECTED;
			xlate_languages();
			ui_redraws();
			dlg_draw(tree, 0);
			band_badge();
			continue;
		}
		if (r == zone_btn) {
			/* the zone list over the settings, then the settings again */
			tree[r].ob_state &= ~SELECTED;
			zone_pick();
			if (!dlg_in_window()) {
				/* on TOS what the list covered, drawn again (in a
				   window the AES asks for it) */
				win_redraw_area(&pick_area);
				dlg_draw(tree, 0);
				band_badge();
			}
			continue;
		}
		if (r == s_ok_obj && !settings_numbers_ok()) {
			tree[r].ob_state &= ~SELECTED;
			dlg_draw(tree, r);
			continue;
		}
		break;
	}
	dlg_close();
	pages_obj = band_obj = 0;
	tree[r].ob_state &= ~SELECTED;
	return r;
}

static void settings_begin(short w, short h)
{
	d_begin(w, h);
	nticks = 0;
	npages = 0;
	adding_page = 0;
	memset(page_of, 0, sizeof(page_of));
}

/* the values the dialog edits, from the options */
static void settings_load(void)
{
	str_copy(s_zone, opt.tzname, sizeof(s_zone));
	str_copy(s_lang, opt.translate_to[0] ? opt.translate_to : "en", sizeof(s_lang));
	snprintf(s_check, sizeof(s_check), "%d", opt.check);
	snprintf(s_page, sizeof(s_page), "%d", opt.page);
	snprintf(s_big, sizeof(s_big), "%d", opt.bigkb);
	snprintf(s_wrap, sizeof(s_wrap), "%d", opt.wrap);
	s_on[T_KEEP] = opt.keepcache;
	s_on[T_START] = opt.startoffline;
	s_on[T_NOATT] = opt.noatt;
	s_on[T_FALCON] = dlg_falcon;
	s_on[T_DSP] = opt.dsp;
	s_on[T_COLOUR] = opt.colour;
	s_on[T_SYSFSEL] = opt.sysfsel;
	s_on[T_BELL] = opt.bell;
	s_on[T_PFILE] = opt.peoplefile;
	str_copy(s_pdir, opt.peopledir, sizeof(s_pdir));
	{
		const char *p = opt.signature;
		short k;
		for (k = 0; k < SIG_ROWS; k++) {
			const char *nl = strchr(p, '\n');
			long n = nl ? nl - p : (long)strlen(p);
			if (n > SIG_CAP)
				n = SIG_CAP;
			memcpy(s_sig[k], p, n);
			s_sig[k][n] = 0;
			p = nl ? nl + 1 : p + strlen(p);
		}
	}
}

/* the rows back into one signature, without the empty rows at its end */
static void sig_store(void)
{
	short k, last = -1;
	opt.signature[0] = 0;
	for (k = 0; k < SIG_ROWS; k++)
		if (s_sig[k][0])
			last = k;
	for (k = 0; k <= last; k++) {
		size_t n = strlen(opt.signature);
		if (k && n + 1 < sizeof(opt.signature))
			opt.signature[n++] = '\n';
		str_copy(opt.signature + n, s_sig[k], sizeof(opt.signature) - n);
	}
}

/* the settings of each part, at (x, y); fields in one column. Each
   returns its height: characters, plus pixels in the high byte */
#define FX 30

static void part_mail(short x, short y)
{
	rows_at(y);
	d_add(G_STRING, 0, 0, (long)"Check for new mail every", x, ROW(0), 24, 1);
	d_field(x + FX, ROW(0), s_check, 3, '9');
	d_add(G_STRING, 0, 0, (long)"min", x + FX + 4, ROW(0), 3, 1);
	/* decided 27 Nov 2026: a soothing bell, in EMail and EMail check */
	d_tick(x, ROW(1), "Ring a bell for new mail", T_BELL);
	d_add(G_STRING, 0, 0, (long)"Messages per page", x, ROW(2), 25, 1);
	f_page = d_field(x + FX, ROW(2), s_page, 4, '9');
	/* a larger message comes without its attachments, which stay on the
	   server and come when one is saved (decided 21 Nov 2026) */
	d_add(G_STRING, 0, 0, (long)"Messages larger than", x, ROW(3), 20, 1);
	f_big = d_field(x + FX, ROW(3), s_big, 4, '9');
	d_add(G_STRING, 0, 0, (long)"KB:", x + FX + 5, ROW(3), 3, 1);
	d_add(G_STRING, 0, 0, (long)"without attachments", x + 3, ROW(4), 19, 1);
	d_tick(x, ROW(5), "Keep read messages on disk", T_KEEP);
	d_tick(x, ROW(6), "Start offline, with the mail on disk", T_START);
	/* off: Save as is the family's file dialog; on the first page, EMail
	   having no General page (guidelines 5.12, decided 25 Nov 2026) */
	d_tick(x, ROW(7), "Use the system file selector", T_SYSFSEL);
	/* decided 25 Dec 2026: every message of an IMAP account without its attachments, whatever its size */
	d_tick(x, ROW(8), "Attachments when I save them", T_NOATT);
}

static void part_writing(short x, short y)
{
	rows_at(y);
	d_add(G_STRING, 0, 0, (long)"Wrap my lines at column", x, ROW(0), 23, 1);
	f_wrap = d_field(x + FX, ROW(0), s_wrap, 2, '9');
}

/* four rows in one frame, as one box to write in */
static void part_signature(short x, short y)
{
	short k;
	rows_at(y);
	d_add(G_BOX, 0, 0, 0x00FF1100L, x, ROW(0), SIG_W, SIG_ROWS);
	for (k = 0; k < SIG_ROWS; k++)
		d_long(x, (short)((y + k) | (2 << 8)), s_sig[k], SIG_W, SIG_CAP, 0);
}

static void part_look(short x, short y)
{
	rows_at(y);
	d_tick(x, ROW(0), "Use colours", T_COLOUR);
}

/* EContact's contacts file, when EContact isn't loaded (the guidelines,
   4.1; an option for a machine short of memory, decided 21 Oct 2026) */
static void part_contacts(short x, short y)
{
	rows_at(y);
	d_tick(x, ROW(0), "When EContact isn't loaded, read", T_PFILE);
	d_add(G_STRING, 0, 0, (long)"its contacts file", x + 3, ROW(1), 17, 1);
	d_add(G_STRING, 0, 0, (long)"EContact's folder:", x, ROW(3), 18, 1);
	pdir_field = d_framed(d_long(x, ROW(4), s_pdir, PDIR_W, sizeof(s_pdir) - 1, 0));
	pdir_btn = d_button(x + PDIR_W + 2, ROW(4), 5, "...", TOUCHEXIT);	/* to column 39 */
}

static void part_connection(short x, short y)
{
	rows_at(y);
	d_add(G_STRING, 0, 0, (long)"Time zone", x, ROW(0), 9, 1);
	zone_label();
	zone_btn = d_add(G_BOXTEXT, TOUCHEXIT, 0, (long)d_ted(s_zlabel, 0, 0x1180), x + 11, ROW(0), 29, 1);
	((TEDINFO *)tree[zone_btn].ob_spec)->te_thickness = -1;
	/* the log is in the Options menu alone (decided 3 Dec 2026: no
	   Advanced page, Settings has no log). The Gateway's translation (Options > Translate): on this page, not
	   the first one Settings draws as it opens (its time on an ST); not
	   on Gateway's page, being no part of the connection (decided 2 Dec
	   2026, AERA-Atari f85f175) */
	d_add(G_STRING, 0, 0, (long)"Translate messages into", x, ROW(1), 23, 1);
	lang_label();
	lang_btn = d_add(G_BOXTEXT, TOUCHEXIT, 0, (long)d_ted(s_llabel, 0, 0x1180), x + FX - 4, ROW(1), 14, 1);
	((TEDINFO *)tree[lang_btn].ob_spec)->te_thickness = -1;
	/* which languages the Gateway has (the family's dialog, common/ui/langs.c) */
	/* half a row further down: its 3D outset well clear of the pop-up
	   above (decided 3 Dec 2026) */
	langs_btn = d_button(x, (short)(ROW(2) + ((gl_hchar / 2) << 8)), 14, "Languages...", TOUCHEXIT);
}

/* the Gateway, or a Direct connection instead (the family's Gateway page,
   decided 2 Dec 2026: was Secure). EMail's Gateway address is each
   account's server, so the page has no address of its own; the help
   says so (no explanations in Settings, decided 3 Dec 2026) */
static void part_gateway(short x, short y)
{
	rows_at(y);
	d_tick(x, ROW(0), "Direct connection: TLS on this Atari", T_FALCON);
	d_add(G_STRING, 0, 0, (long)"(68020 or better)", x + 3, ROW(1), 17, 1);
	d_tick(x + 3, ROW(2), "Use the DSP for the signatures", T_DSP);
}

#define SW 13			/* the list's width */
#define SX (SW + 2)		/* where the settings start */

/* a page's objects in the row of air above the buttons or outside the
   pages' box: 0 is right (the family's rule, decided 2 Dec 2026, as
   common's settings_crowded). Told on the NatFeats console for the rigs */
static void settings_count_crowded(short box, short ok)
{
	short i, n = 0, top = tree[box].ob_y, left = tree[box].ob_x;
	short bottom = (short)(tree[ok].ob_y - gl_hchar), right = (short)(left + tree[box].ob_width);
	char line[32];
	for (i = 1; i < nobj; i++)
		if (page_of[i] && (tree[i].ob_y < top || tree[i].ob_x < left ||
				   tree[i].ob_y + tree[i].ob_height > bottom ||
				   tree[i].ob_x + tree[i].ob_width > right))
			n++;
	snprintf(line, sizeof(line), "SETTINGS crowded %d\n", n);
	nf_debug(line);
}

static short settings_sidebar(short *ok)
{
	static const char *names[] = { "  Mail", "  Writing", "  Signature", "  Look", "  Contacts", "  Connection",
				       "  Gateway" };
	short k, box, from;
	/* seven parts in the list (Gateway's, decided 2 Dec 2026), two rows
	   apart, the last a row clear of the dialog's foot; a page of nine rows (Mail's, with the attachments' tick, decided 25 Dec 2026; eight with the bell's tick,
	   decided 27 Nov 2026) within the page's box, a row of air above the
	   buttons (fixed 29 Nov 2026: its last tick reached past the box, so
	   another page didn't clear it, and touched the buttons; the family's
	   rule since 2 Dec 2026) */
	settings_begin(SX + 42, 18);
	d_band(SX + 42, " Settings");
	/* the list: plain words on white, the chosen one in a black bar, a
	   line between it and the settings */
	list_line = d_add(G_BOX, 0, 0, 0x00001171L, SW, 1, (short)(0 | (1 << 8)), 17);
	for (k = 0; k < 7; k++) {
		npages++;
		page_tab[npages] = d_add(G_BOXTEXT, TOUCHEXIT, 0, (long)d_ted(names[k], 0, 0x1180),
					 (short)(0 | (2 << 8)), (short)(2 + k * 2),
					 (short)((SW - 1) | (6 << 8)), 1);
	}
	box = d_add(G_IBOX, 0, 0, 0, SX - 1, 2, 42, 13);
	for (k = 1; k <= 7; k++) {
		from = nobj;
		adding_page = k;
		/* no heading or line over the page: the list's black bar names it
		   (the family's rule, decided 3 Dec 2026) */
		if (k == 1)
			part_mail(SX, 2);
		else if (k == 2)
			part_writing(SX, 2);
		else if (k == 3)
			part_signature(SX, 2);
		else if (k == 4)
			part_look(SX, 2);
		else if (k == 5)
			part_contacts(SX, 2);
		else if (k == 6)
			part_connection(SX, 2);
		else
			part_gateway(SX, 2);
		page_mark(from);
	}
	adding_page = 0;
	d_button(SX + 18, 16, 10, "Cancel", EXIT);
	*ok = d_button(SX + 30, 16, 10, "OK", EXIT | DEFAULT);
	d_end();
	settings_count_crowded(box, *ok);
	show_page(1, 0);
	return box;
}

int dlg_settings(void)
{
	short ok, box, r;
	settings_load();
	box = settings_sidebar(&ok);
	/* built and drawn in one stretch: a turn between them (2.25's
	   candidate) made Settings 10-20 ms later on every machine, and a
	   modal dialog answers nothing in it (the AES's draw, 330 ms an ST,
	   accepted by decided 19 Nov 2026) */
	s_ok_obj = ok;
	r = settings_run(box);
	if (r != ok)
		return 0;
	str_copy(opt.tzname, s_zone, sizeof(opt.tzname));
	str_copy(opt.translate_to, s_lang, sizeof(opt.translate_to));
	opt.check = (short)atoi(s_check);
	opt.page = (short)atoi(s_page);		/* in range: settings_numbers_ok */
	opt.bigkb = (short)atoi(s_big);
	opt.wrap = (short)atoi(s_wrap);
	opt.keepcache = s_on[T_KEEP];
	opt.startoffline = s_on[T_START];
	opt.noatt = s_on[T_NOATT];
	dlg_falcon = s_on[T_FALCON];
	opt.dsp = s_on[T_DSP];
	opt.colour = s_on[T_COLOUR];
	opt.sysfsel = s_on[T_SYSFSEL];
	opt.bell = s_on[T_BELL];
	opt.peoplefile = s_on[T_PFILE];
	str_copy(opt.peopledir, s_pdir, sizeof(opt.peopledir));
	sig_store();
	PLACE_PAD(174);
	return 1;
}

/* ---------------- a line of text ---------------- */

int dlg_ask(const char *title, const char *label, char *buf, short cap)
{
	static char field[200];
	short f, b_ok, len = cap;
	if (cap > (short)sizeof(field) - 1)
		cap = (short)sizeof(field) - 1;
	if (len > 46)
		len = 46;		/* it shows that much, and holds cap */
	str_copy(field, buf, (size_t)cap + 1);
	d_begin(len + 6 > 40 ? len + 6 : 40, 8);
	d_title(len + 6 > 40 ? len + 6 : 40, title);
	d_text(2, 3, label);
	f = d_framed(d_long(2, 4, field, len, cap, 0));
	d_button((len + 6 > 40 ? len + 6 : 40) - 24, 6, 10, "Cancel", EXIT);
	b_ok = d_button((len + 6 > 40 ? len + 6 : 40) - 12, 6, 10, "OK", EXIT | DEFAULT);
	d_end();
	if (d_do_named(title, f) != b_ok || !field[0])
		return 0;
	str_copy(buf, field, (size_t)cap + 1);
	return 1;
}

/* ---------------- pickers ---------------- */

#define PROWS 12			/* rows shown at a time */
#define PW 38				/* the widest list, in characters */

/* choose one of n strings (Atari charset); -1 = cancelled. One dialog
   that stays open: a framed list with arrows to page through it (the
   list is redrawn in place), a click picks a row, OK or a double click
   takes it. */
static short pick_w(const char *title, const char **items, short n, short lw)
{
	static char shown[PROWS][PW + 2], count[40];
	short first = 0, cur = -1, row[PROWS], box, b_up, b_down, b_ok, b_cancel, f_count;
	short x, y, w, h, r, i, result = -1, tw = (short)strlen(title);
	int fill = 1;		/* 0: the rows as they are on the screen */

	if (pick_from > 0 && pick_from < n) {
		cur = pick_from;
		first = cur - cur % PROWS;
	}
	if (lw > PW)
		lw = PW;
	if (lw < 22)
		lw = 22;
	if (tw > lw + 2)
		lw = tw > PW ? PW : tw - 2;
	d_begin(lw + 8, PROWS + 8);
	d_title(lw + 8, title);
	box = d_add(G_BOX, 0, 0, 0x00FF1100L, 2, 3, lw, PROWS);
	for (i = 0; i < PROWS; i++)
		row[i] = d_add(G_STRING, TOUCHEXIT, 0, (long)shown[i], 2, 3 + i, lw, 1);
	d_nest(box);	/* the rows inside the well (C10) */
	b_up = d_add(G_BOXCHAR, TOUCHEXIT, 0, 0x01FF1100L, lw + 3, 3, 2, 1);
	b_down = d_add(G_BOXCHAR, TOUCHEXIT, 0, 0x02FF1100L, lw + 3, 2 + PROWS, 2, 1);
	f_count = d_add(G_STRING, 0, 0, (long)count, 2, PROWS + 4, lw, 1);
	b_cancel = d_button(lw - 18, PROWS + 6, 10, "Cancel", EXIT);
	b_ok = d_button(lw - 6, PROWS + 6, 10, "OK", EXIT | DEFAULT);
	d_end();

	for (;;) {
		/* fill the rows from `first`; the chosen one inverted */
		short k;
		if (!fill)
			goto ask;	/* a row chosen: only it and the one before were drawn */
		for (k = 0; k < PROWS; k++) {
			short it = first + k, len = 0;
			memset(shown[k], ' ', lw);
			shown[k][lw] = 0;
			tree[row[k]].ob_state = 0;
			if (it < n) {
				const char *s = items[it];
				len = (short)strlen(s);
				if (len > lw - 2)
					len = lw - 2;
				/* GEM draws in storage order: lay Hebrew out first */
				if (bidi_has_rtl(s, len))
					bidi_visual(s, len, bidi_is_rtl(s, len), shown[k] + 1);
				else
					memcpy(shown[k] + 1, s, len);
				if (it == cur)
					tree[row[k]].ob_state = SELECTED;
			}
		}
		if (n > PROWS)
			snprintf(count, sizeof(count), "%d-%d of %d", first + 1,
				 first + PROWS < n ? first + PROWS : n, n);
		else
			snprintf(count, sizeof(count), n == 1 ? "1 to choose from" : "%d to choose from", n);
		tree[b_up].ob_state = first > 0 ? 0 : DISABLED;
		tree[b_down].ob_state = first + PROWS < n ? 0 : DISABLED;
		tree[b_ok].ob_state = cur >= 0 ? 0 : DISABLED;
		if (result == -1) {
			/* first time round: open the dialog */
			dlg_name(title);
			if (band_obj)
				dlg_band(band_obj);	/* in a window its title says it (3.5) */
			dlg_open(tree, &x, &y, &w, &h);
			result = -2;
		} else {
			/* only the list, the arrows, the count and OK change */
			dlg_draw(tree, box);
			dlg_draw(tree, b_up);
			dlg_draw(tree, b_down);
			dlg_draw(tree, f_count);
			dlg_draw(tree, b_ok);
		}
	ask:
		fill = 1;
		r = dlg_do(tree, 0, b_cancel);	/* Esc and Undo: Cancel (3.5) */
		{
			int dbl = (r & 0x8000) != 0;
			r &= 0x7fff;
			tree[r].ob_state &= ~SELECTED;
			if (r == b_cancel)
				break;
			if (r == b_ok) {
				if (cur >= 0) {
					result = cur;
					break;
				}
				continue;
			}
			if (r == b_up && first > 0) {
				first -= PROWS;
				if (first < 0)
					first = 0;
				evnt_timer_(120);	/* held down: a page at a time */
				continue;
			}
			if (r == b_down && first + PROWS < n) {
				first += PROWS;
				evnt_timer_(120);
				continue;
			}
			for (k = 0; k < PROWS; k++)
				if (r == row[k] && first + k < n) {
					short old = cur;
					cur = first + k;
					if (dbl) {
						result = cur;
						break;
					}
					/* the press let go first, then only the two rows that
					   change drawn: the whole list drawn again flickered,
					   and any drawing before the release is waited for lets
					   a quick second press be taken for the first one's
					   release (decided 11 Nov 2026; on an ST even two rows'
					   worth: common/ui/dialog.h) */
#ifdef DLG_CLICK
					dlg_touch_up();
#endif
					if (old != cur && old >= first && old < first + PROWS) {
						tree[row[old - first]].ob_state = 0;
						dlg_draw(tree, row[old - first]);
					}
					tree[row[k]].ob_state = SELECTED;
					if (old != cur)
						dlg_draw(tree, row[k]);
					if (old < 0) {
						tree[b_ok].ob_state = 0;
						dlg_draw(tree, b_ok);
					}
					fill = 0;
				}
			if (result >= 0)
				break;
		}
	}
	dlg_area(&x, &y, &w, &h);	/* where it is now: it may have been moved */
	dlg_close();
	band_obj = 0;
	pick_area.x = x;
	pick_area.y = y;
	pick_area.w = w;
	pick_area.h = h;
	return result >= 0 ? result : -1;
}

static short pick(const char *title, const char **items, short n)
{
	return pick_w(title, items, n, PW);
}

short dlg_pick_list(const char *title, const char **items, short n);
short dlg_pick_list(const char *title, const char **items, short n)
{
	return pick(title, items, n);
}

/* a folder's name with its parents', "Archive / 2023", so two folders
   of the same name can be told apart */
static void folder_label(ACCOUNT *a, FINFO *f, char *out, int size)
{
	FINFO *parent = 0;
	short i;
	size_t best = 0;
	if (f->depth > 0) {
		for (i = 0; i < a->nfolders; i++) {
			FINFO *g = &a->folders[i];
			size_t l = strlen(g->server);
			if (g != f && g->depth == f->depth - 1 && l > best && !strncmp(g->server, f->server, l) &&
			    f->server[l] && !((f->server[l] | 0x20) >= 'a' && (f->server[l] | 0x20) <= 'z')) {
				parent = g;
				best = l;
			}
		}
	}
	if (parent) {
		char up[120];
		folder_label(a, parent, up, sizeof(up));
		snprintf(out, size, "%s / %s", up, f->disp);
	} else {
		str_copy(out, f->disp, size);
	}
}

static int cmp_label(const void *x, const void *y)
{
	const char *a = *(const char * const *)x, *b = *(const char * const *)y;
	return strcasecmp(a, b);
}

FINFO *dlg_pick_folder(ACCOUNT *a, const char *title)
{
	/* allocated while the picker is up (6 KB) */
	char (*labels)[100] = malloc(MAXFOLDER * sizeof(*labels));
	const char *items[MAXFOLDER];
	FINFO *map[MAXFOLDER];
	short i, n = 0, r;
	if (!labels) {
		alert(1, "[1][Not enough memory for|the list of folders.][ OK ]");
		return 0;
	}
	for (i = 0; i < a->nfolders; i++) {
		FINFO *f = &a->folders[i];
		if (f->noselect || f->role == FR_OUTBOX || f == cur_finfo)
			continue;
		if (cur_finfo && f->local != cur_finfo->local)
			continue;
		folder_label(a, f, labels[n], sizeof(labels[n]));
		items[n] = labels[n];
		n++;
	}
	if (!n) {
		free(labels);
		alert(1, "[1][There is no other folder|to choose.][ OK ]");
		return 0;
	}
	/* alphabetical; the labels sit in a fixed array, so find each one's
	   folder again after sorting */
	qsort(items, n, sizeof(items[0]), cmp_label);
	for (r = 0; r < n; r++) {
		short k = 0;
		for (i = 0; i < a->nfolders; i++) {
			FINFO *f = &a->folders[i];
			if (f->noselect || f->role == FR_OUTBOX || f == cur_finfo ||
			    (cur_finfo && f->local != cur_finfo->local))
				continue;
			if (labels[k] == items[r])
				map[r] = f;
			k++;
		}
	}
	r = pick_w(title, items, n, 25);	/* folder names are short */
	free(labels);
	return r < 0 ? 0 : map[r];
}

ACCOUNT *dlg_pick_account(const char *title)
{
	const char *items[MAXACCT];
	short i, r;
	if (naccts == 1)
		return accts[0];
	for (i = 0; i < naccts; i++)
		items[i] = accts[i]->name;
	r = pick(title, items, naccts);
	return r < 0 ? 0 : accts[r];
}

/* the address book: returns a malloc'ed "Name <a@b>" or NULL */
char *dlg_pick_address(void);
char *dlg_pick_address(void)
{
	long len;
	char *book = abook_load(&len), *p, *res = 0;
	const char *items[200];
	short n = 0, r;
	if (!book || !len) {
		free(book);
		alert(1, "[1][The address book is empty.|Addresses you write to are|added to it.][ OK ]");
		return 0;
	}
	for (p = book; *p && n < 200; ) {
		char *e = strchr(p, '\n');
		if (e)
			*e = 0;
		if (*p && p[strlen(p) - 1] == '\r')
			p[strlen(p) - 1] = 0;
		if (*p)
			items[n++] = p;
		if (!e)
			break;
		p = e + 1;
	}
	r = pick("Address book", items, n);
	if (r >= 0)
		res = strdup(items[r]);
	free(book);
	return res;
}

/* ---------------- the keys (Help) ---------------- */

/* a text in a box of its own, wrapped, with OK (the reader's right-click
   "Translate...": the chosen words' translation; decided 7 Nov 2026) */
#define TB_W 44
#define TB_ROWS 12
void words_box(const char *title, const char *text, long n)
{
	char (*rows)[TB_W + 4] = malloc(TB_ROWS * sizeof(*rows));	/* only while it shows */
	long br[TB_ROWS + 1], nb, i;
	short nr = 0;
	if (!rows)
		return;
	nb = wrap_text(text, n, TB_W, br, TB_ROWS + 1);
	for (i = 0; i < nb && nr < TB_ROWS; i++) {
		long s0 = br[i], e = i + 1 < nb ? br[i + 1] : n, k = 0;
		while (e > s0 && (text[e - 1] == '\n' || text[e - 1] == ' '))
			e--;
		if (e - s0 > TB_W)
			e = s0 + TB_W;
		if (nr == TB_ROWS - 1 && i + 1 < nb) {
			/* more than the box holds: the last row says so */
			if (e - s0 > TB_W - 3)
				e = s0 + TB_W - 3;
			memcpy(rows[nr], text + s0, e - s0);
			k = e - s0;
			memcpy(rows[nr] + k, "...", 3);
			k += 3;
		} else {
			memcpy(rows[nr], text + s0, e - s0);
			k = e - s0;
		}
		rows[nr][k] = 0;
		/* GEM draws in storage order: Hebrew laid out right to left
		   first, and a right-to-left paragraph's rows set against the
		   right edge, as the reader shows them (decided 8 Nov 2026) */
		if (bidi_has_rtl(rows[nr], (short)k)) {
			char vis[TB_W + 4];
			long p = s0, pe = s0;
			short rtl;
			while (p > 0 && text[p - 1] != '\n')
				p--;	/* the paragraph's start decides its direction */
			while (pe < n && text[pe] != '\n' && pe - p < BIDI_MAX)
				pe++;
			rtl = bidi_is_rtl(text + p, (short)(pe - p));
			bidi_visual(rows[nr], (short)k, rtl, vis);
			if (rtl) {
				memset(rows[nr], ' ', TB_W - k);
				memcpy(rows[nr] + TB_W - k, vis, k);
				k = TB_W;
				rows[nr][k] = 0;
			} else {
				memcpy(rows[nr], vis, k);
			}
		}
		nr++;
	}
	if (!nr) {
		str_copy(rows[0], "(nothing came back)", sizeof(rows[0]));
		nr = 1;
	}
	d_begin(TB_W + 4, nr + 6);
	d_title(TB_W + 4, title);
	for (i = 0; i < nr; i++)
		d_text(2, (short)(3 + i), rows[i]);
	d_button(TB_W - 8, nr + 4, 10, "OK", EXIT | DEFAULT);
	d_end();
	d_do_named(title, 0);
	free(rows);
}

void dlg_keys_box(void)
{
	static const char *lines[] = {
		"^N  new message        \x01^N check mail (^K)",
		"^R  reply              \x01^R reply to all",
		"\x01^F forward            ^J  mark as unread",
		"^G  flag / unflag      ^M  move to a folder",
		"Del delete             ^A  select all",
		"^F  find in the folder \x01Return  search server",
		"^C  copy   ^X  cut     ^V  paste",
		"Shift+click   add or remove one message",
		"Control+click select a range of messages",
		"Tab next pane          F10 Hebrew keyboard",
		"In the editor: \x01^D send  ^S into the Outbox",
		"               ^T attach  ^B addresses",
		"^P  print              ^,  settings",
		"Help this guide",
		"^U  close the window   ^W  next window",
		"^Q  quit               Undo cancels a dialog"
	};
	short i, n = (short)(sizeof(lines) / sizeof(lines[0]));
	d_begin(52, n + 6);
	d_title(52, "Keys");
	for (i = 0; i < n; i++)
		d_text(3, 3 + i, lines[i]);
	d_button(40, n + 4, 10, "OK", EXIT | DEFAULT);
	d_end();
	d_do_named("Keys", 0);
}

/* "Attachments when I save them" ticked with a POP3 account set up: it says so once (decided 25 Dec 2026;
   POP3 cannot fetch a part of a message, so that account loads messages whole). Last in the file */
static void noatt_note(void)
{
	short a;
	for (a = 0; a < naccts; a++)
		if (accts[a]->pop) {
			alert(1, "[1][Attachments when saved:|only IMAP can do this. A POP3|account loads messages whole.][ OK ]");
			break;
		}
}

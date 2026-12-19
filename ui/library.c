/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * library.c - the Library (the family's Document Repository on the Pi, decided
 * 1 Dec 2026) as a place in EMail's Save dialogs (decided 19 Dec 2026: "Save
 * to Library"): the attachment's Save as, the picture viewer's, and Save all
 * attachments. common's libplace.c does the session; this file gives it the
 * Gateway's address (the account's, port 2121, no password: the hub, 19 Dec
 * 2026), the folder for its copies and the hooks.
 */
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "libovl.h"
#include "ovl.h"
#include "tlsovl.h"
#include "charset.h"

extern const void *const lib_imports[];	/* build/libimp.c, mkovl.py's */
extern const unsigned long lib_imports_n, lib_imports_crc;

#define LIB_FILE "emaillib.ovl"
#define LIB_NAME "EMAILLIB.OVL"
/* the memory a loaded Library leaves free at least: the start's floor (guidelines 2.1) */
#define LIB_FLOOR_KB 300L
#define LIB_SLACK (16 * 1024L)	/* its BSS beyond the file */

static void *image;		/* EMAILLIB.OVL while it is loaded */
#define LIB ((const LIB_OVL *)image)

#define LIB_PREFIX "LIB:"

static char cache[210], proposed[FP_LONG];

static void lib_log(const char *what, const char *a, const char *b)
{
	char t[300];
	snprintf(t, sizeof(t), "LIBRARY %s %s %s\n", what, a, b);
	nf_debug(t);
}

/* ftp.c's platform calls EMail has no use for: it only stores (a file's
   date is the Library's own), and the heap gives it its buffer (xbuf) */
void *pf_bigbuf(long want, long *got, int *tt)
{
	(void)want;
	(void)tt;
	*got = 0;
	return 0;
}

void pf_bigfree(void *p)
{
	(void)p;
}

int pf_settime_h(int h, const PFTIME *t)
{
	(void)h;
	(void)t;
	return -1;
}

/* a name of the Library's (UTF-8) as the dialog draws it */
static void lib_shown(const char *utf8, char *out, int n)
{
	long len;
	char *a = cs_to_atari(utf8, (long)strlen(utf8), CS_UTF8, &len);
	snprintf(out, (size_t)n, "%s", a ? a : utf8);
	free(a);
}

static const char *lib_propose(void)
{
	return proposed[0] ? proposed : 0;
}

/* the name the Library place proposes: the attachment's own, long as it is
   (the 8+3 one is for a disk), with the characters a Library name can't
   have turned into '_' */
void library_clean(const char *name, char *out, int n)
{
	char *p;
	str_copy(out, name && name[0] ? name : "attachment", n);
	for (p = out; *p; p++)
		if (strchr("\\/:*?\"<>|", *p) || (unsigned char)*p < 32)
			*p = '_';
}

void library_name(const char *name)
{
	library_clean(name, proposed, sizeof(proposed));
}

/* the folder EMAIL.PRG's TLS.OVL is in, and file in it */
static void beside(char *out, int size, const char *file)
{
	char *p;
	str_copy(out, tls_ovl_path, size);
	p = strrchr(out, '\\');
	if (p)
		p[1] = 0;
	else
		out[0] = 0;
	strncat(out, file, size - strlen(out) - 1);
}

/* EMAILLIB.OVL loaded: 1; 0 where it can't be (the place is hidden, the Save
   dialog as it was): too little memory is no alert, a missing or damaged one is
   said once a run */
static int lib_get(void)
{
	OVL_IMPORTS im;
	char err[80], path[200];
	static char said;
	long taken, size;
	int later;
	const LIB_OVL *ov;
	if (image)
		return 1;
	beside(path, sizeof(path), LIB_FILE);
	if (!pf_exists(path)) {
		nf_debug("LIBRARY ovl missing\n");
		if (!said++)
			alert(1, "[1][" LIB_NAME " is missing: copy it from EMail's release, beside EMAIL.PRG.][ OK ]");
		return 0;
	}
	size = pf_size(path);
	if ((long)Malloc(-1L) - size - LIB_SLACK - 24 * 1024L < LIB_FLOOR_KB * 1024L) {
		nf_debug("LIBRARY ovl memory\n");
		return 0;
	}
	ovl_imports_start(&im, "EMLB", lib_imports, lib_imports_n, lib_imports_crc);
	image = ovl_load_tail_pf(path, &taken, err, sizeof(err), ovl_imports, &im, &later);
	ov = image;
	if (ov && (ov->magic != LIBOVL_MAGIC || ov->major != LIBOVL_MAJOR || ov->size < (int16_t)sizeof(LIB_OVL))) {
		ovl_free(image);
		image = NULL;
		im.result = OVL_IMP_OTHER;
	}
	if (!image) {
		nf_debug(later ? "LIBRARY ovl memory\n" : im.result == OVL_IMP_OTHER ? "LIBRARY ovl other\n" : "LIBRARY ovl damaged\n");
		if (!later && !said++) {
			if (im.result == OVL_IMP_OTHER)
				alert(1, "[1][" LIB_NAME " doesn't suit this EMail: take the one from its release.][ OK ]");
			else
				alert(1, "[1][" LIB_NAME " is damaged: copy it again from EMail's release.][ OK ]");
		}
		return 0;
	}
	ovl_flush();		/* its code was written as data */
	{
		char t[80];
		snprintf(t, sizeof(t), "LIBRARY ovl %ld at %lx free %ld KB\n", taken, (long)image, (long)Malloc(-1L) / 1024);
		nf_debug(t);
	}
	return 1;
}

/* the Library as a place in the next dialog: the address of the Gateway of the
   account in front (its Gateway page's; none, no place), or none on a machine
   too small for it. Called before a Save dialog opens */
void library_setup(void)
{
	static LIBPLACE lp;
	const char *host = "";
	short i;
	if (cur_acct && cur_acct->host[0])
		host = cur_acct->host;
	else
		for (i = 0; i < naccts; i++)
			if (accts[i]->host[0]) {
				host = accts[i]->host;
				break;
			}
	if (!cache[0]) {
		path_join(cache, sizeof(cache) - 1, store_dir(), "lib");
		strcat(cache, "\\");
	}
	filepick_place = 0;
	if (!host[0] || !lib_get())
		return;
	memset(&lp, 0, sizeof(lp));
	lp.host = host;
	lp.port = 0;			/* 2121 */
	lp.pass = "";
	lp.cache = cache;
	lp.all_files = 1;
	lp.propose = lib_propose;
	lp.shown = lib_shown;
	lp.log = lib_log;
	LIB->setup(&lp);
	filepick_place = LIB->place();
}

int library_path(const char *path)
{
	return !strncmp(path, LIB_PREFIX, 4);
}

/* a file of the Library's (the dialog's path, "LIB:\Mail\a.zip") stored from a
   local file; the alert says why not. 1 stored, 0 not, -1 stopped */
int library_store(const char *local, const char *path)
{
	char err[200], t[130];
	int r = image ? LIB->store(local, path, err, sizeof(err)) : 0;
	if (r == 0) {
		short n = 0, col = 0;
		const char *s;
		for (s = err; *s && n < (short)sizeof(t) - 2; s++) {
			if (*s == '|')
				col = -1;
			if (col >= 30 && *s == ' ') {
				t[n++] = '|';
				col = 0;
				continue;
			}
			t[n++] = *s == '[' || *s == ']' ? ' ' : *s;
			col++;
		}
		t[n] = 0;
		alert(1, "[1][%s][ OK ]", t);
	}
	return r;
}

/* the file a part is written to on the way to the Library, in the Library's
   cache folder (made if it isn't there) */
const char *library_temp(void)
{
	static char tmp[220];
	char dir[210];
	str_copy(dir, cache, sizeof(dir));
	if (dir[0] && dir[strlen(dir) - 1] == '\\')
		dir[strlen(dir) - 1] = 0;
	if (dir[0])
		pf_mkdir(dir);
	snprintf(tmp, sizeof(tmp), "%sSAVE.TMP", cache);
	return tmp;
}

/* the Library's session closed and its overlay given back: after a Save dialog
   and its store (and at the quit) */
void library_exit(void)
{
	filepick_place = 0;
	if (image) {
		LIB->close();
		ovl_free(image);
		image = NULL;
		nf_debug("LIBRARY ovl freed\n");
	}
}

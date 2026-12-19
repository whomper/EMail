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
#include "libplace.h"
#include "charset.h"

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
	memset(&lp, 0, sizeof(lp));
	lp.host = host;
	lp.port = 0;			/* 2121 */
	lp.pass = "";
	lp.cache = cache;
	lp.all_files = 1;
	lp.propose = lib_propose;
	lp.shown = lib_shown;
	lp.log = lib_log;
	libplace_setup(&lp);
	filepick_place = libplace();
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
	int r = libplace_store(local, path, err, sizeof(err));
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

void library_exit(void)
{
	libplace_close();
}

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "ui.h"
#include "libsave.h"
#include "tlsovl.h"
#include "charset.h"

extern const void *const lib_imports[];	/* build/libimp.c, mkovl.py's */
extern const unsigned long lib_imports_n, lib_imports_crc;

/* the memory a loaded Library leaves free at least: the start's floor (guidelines 2.1) */
#define LIB_FLOOR_KB 300L

static char cache[210], proposed[FP_LONG], ovl_path[210];
static LIBSAVE ls;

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
	libsave_clean(name, out, n);
}

void library_name(const char *name)
{
	libsave_clean(name, proposed, sizeof(proposed));
}

/* the Library as a place in the next dialog (common's libsave.c; EMAILLIB.OVL loaded for it): the Gateway
   of the account in front (its Server's; none, no place), or none on a machine too small for it. Called
   before a Save dialog opens; library_exit after it */
void library_setup(void)
{
	const char *host = "";
	char *p;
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
	str_copy(ovl_path, tls_ovl_path, sizeof(ovl_path));	/* beside TLS.OVL */
	p = strrchr(ovl_path, '\\');
	if (p)
		p[1] = 0;
	else
		ovl_path[0] = 0;
	strncat(ovl_path, "emaillib.ovl", sizeof(ovl_path) - strlen(ovl_path) - 1);
	memset(&ls, 0, sizeof(ls));
	ls.host = host;
	ls.cache = cache;
	ls.ovl_path = ovl_path;
	ls.ovl_name = "EMAILLIB.OVL";
	ls.tag = "EMLB";
	ls.imports = lib_imports;
	ls.imports_n = &lib_imports_n;
	ls.imports_crc = &lib_imports_crc;
	ls.floor_kb = LIB_FLOOR_KB;
	ls.all_files = 1;
	ls.propose = lib_propose;
	ls.shown = lib_shown;
	ls.log = lib_log;
	libsave_open(&ls);
}

int library_path(const char *path)
{
	return libsave_path(path);
}

/* a file of the Library's (the dialog's path, "LIB:\\Mail\\a.zip") stored from a
   local file; the alert says why not. 1 stored, 0 not, -1 stopped */
int library_store(const char *local, const char *path)
{
	return libsave_store(local, path);
}

/* the file a part is written to on the way to the Library, in the Library's
   cache folder (made if it isn't there) */
const char *library_temp(void)
{
	return libsave_temp(&ls);
}

/* the Library's session closed and its overlay given back: after a Save dialog and its store
   (and at the quit) */
void library_exit(void)
{
	libsave_close();
}

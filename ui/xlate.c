/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * xlate.c - Options > Translate (decided 7 Nov 2026): with its check mark
 * each message shown is sent whole, its subject and text, to the Gateway's
 * translation service (translategate, port 8480: common/src/translate.c)
 * and shown translated into the language Settings names; the status line
 * says "Translating..." until it is. Without the check mark nothing here
 * runs and nothing is sent. The reader's right-click "Translate..." on
 * chosen words is the other use: their translation in a box of its own,
 * the letter as it is.
 *
 * The text goes a piece at a time (a few paragraphs), a turn between
 * pieces (main.c calls xlate_step when no event waits), so the window
 * stays alive; another message, or Translate switched off, drops what is
 * left; Esc stops a piece on its way. Translations are kept in memory
 * while EMail runs (the last few), never on the disk.
 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "ui.h"
#include "../src/mail.h"
#include "util.h"
#include "charset.h"
#include "conn.h"
#include "translate.h"
#include "langs.h"
#include "busy.h"
#include "../src/plat.h"

/* the test build says on the console each time the Gateway is asked
   (tests/hatari/translate_test.py: never with Translate off) */
#ifdef DRAW_TRACE
#define TRACE(what) pf_debug(what)
#else
#define TRACE(what) ((void)0)
#endif

#define TR_PORT 8480		/* translategate's (decided 7 Nov 2026) */
#define KEEP 4			/* translations kept in memory */

static TRANSLATE t;
static int running;
static char *src;		/* the message's subject and text, UTF-8 */
static SBUF got;		/* the translation so far, UTF-8 */
static FOLDER *t_folder;
static unsigned long t_uid;
static int told;		/* the Gateway's silence said once in an alert */

/* the Gateway's 422: the pair isn't installed there (translate_refusal's
   words); the user is sent to the Languages dialog */
static int not_installed(const char *err)
{
	return strstr(err, "isn't installed") != 0;
}

static void say_not_installed(void)
{
	TRACE("TRANSLATE not installed");
	alert(1, "[1][That language isn't installed on|the Gateway's translation service:|Settings > Connection > Languages.][ OK ]");
}

/* the Gateway's 503 while its engine loads (after a languages job it
   restarts and reads the models again: decided 7 Dec 2026): no alert, the
   status line says so, and it is asked again every few seconds for up to a
   minute; Esc stops the wait. Only then an alert. */
#define LOAD_EVERY 3000UL
#define LOAD_FOR 60000UL
#define LOADING "Translating: the Gateway is loading its languages..."
static unsigned long wait_from, wait_next;	/* the message's wait: since, next ask */
static int waiting;

static int loading(const char *err)
{
	return !strcmp(err, translate_refusal(503));
}

/* the Gateway refused (translate_refusal's words), as against not answering */
static int refused(const char *err)
{
	static const int codes[] = { 400, 413, 422, 503, 504, 0 };
	int i;
	for (i = 0; i < (int)(sizeof(codes) / sizeof(codes[0])); i++)
		if (!strcmp(err, translate_refusal(codes[i])))
			return 1;
	return 0;
}

/* the reason on up to two alert lines of 30 (the family's alert breaks
   longer ones), broken at a space; '|', ']'
   and '[' are the alert's own */
static void wrap2(const char *s, char *a, char *b)
{
	char t[72];
	int n = 0, cut;
	for (; *s && n < 64; s++)
		t[n++] = (*s == '|' || *s == '[' || *s == ']') ? ' ' : *s;
	t[n] = 0;
	if (n <= 30) {
		strcpy(a, t);
		b[0] = 0;
		return;
	}
	for (cut = 30; cut > 0 && t[cut] != ' '; cut--)
		;
	if (!cut)
		cut = 30;
	memcpy(a, t, cut);
	a[cut] = 0;
	str_copy(b, t + cut + (t[cut] == ' '), 31);
}

/* what went wrong, said plainly: the Gateway not there, still loading
   after the wait, or refusing (with its reason, whole) */
static void say_failed(const char *err)
{
	char a[40], b[40];
	if (not_installed(err)) {
		say_not_installed();
		return;
	}
	TRACE("TRANSLATE failed");
	if (loading(err)) {
		alert(1, "[1][The Gateway is still loading|its languages after a minute,|so nothing was translated.|Try again in a little while.][ OK ]");
		return;
	}
	wrap2(err, a, b);
	if (refused(err))
		alert(1, "[1][The Gateway's translation|service didn't translate it:|%s|%s][ OK ]", a, b[0] ? b : " ");
	else
		alert(1, "[1][The Gateway's translation|service doesn't answer: is|the Gateway on, and on the|network?|(%s)][ OK ]", a);
}

/* the three phases of work handed to the Gateway on the status line
   (decided 7 Nov 2026; guideline 7.3): sending, translating, receiving;
   then what it said before. A phase is drawn when it changes, not more
   often than every 100 ms (a 2 KB piece on a home network is mostly
   "translating") */
static const char *phase_before = "";
static int phase_shown;
static unsigned long phase_at;

static void phase(int ph, long bytes)
{
	char t[64];
	unsigned long now = pf_ms();
	if (ph == GATE_DONE) {
		status(phase_before);
		phase_shown = 0;
		return;
	}
	if (ph == phase_shown || (phase_shown && now - phase_at < 100))
		return;
	if (ph == GATE_SEND)
		snprintf(t, sizeof(t), "Sending to the Gateway... %ld KB", (bytes + 1023) / 1024);
	else if (ph == GATE_RECEIVE && bytes >= 0)
		snprintf(t, sizeof(t), "Receiving from the Gateway... %ld KB", (bytes + 1023) / 1024);
	else if (ph == GATE_RECEIVE)
		str_copy(t, "Receiving from the Gateway...", sizeof(t));
	else
		str_copy(t, "The Gateway is translating...", sizeof(t));
	status(t);
	phase_shown = ph;
	phase_at = now;
}

/* the phases shown for one request, then the status line as `before` */
static void phases_on(const char *before)
{
	phase_before = before;
	phase_shown = 0;
	conn_phase = phase;
}

static void phases_off(void)
{
	conn_phase = 0;
}

static struct {
	FOLDER *f;
	unsigned long uid;
	char to[TR_LANG];
	char *text;		/* Atari text: the subject, a blank line, the text */
	long n;
} kept[KEEP];
static int next_keep;

/* the Gateway: the host the accounts reach their mail through */
static const char *gateway(void)
{
	int i;
	if (cur_acct && cur_acct->host[0])
		return cur_acct->host;
	for (i = 0; i < naccts; i++)
		if (accts[i]->host[0])
			return accts[i]->host;
	return "";
}

static void drop(void)
{
	running = 0;
	waiting = 0;
	free(src);
	src = 0;
	sb_free(&got);
}

int xlate_running(void)
{
	return running;
}

/* the message's translation waits for the Gateway to load (main.c: a
   slower timer meanwhile, and Esc stops it) */
int xlate_waiting(void)
{
	return running && waiting;
}

void xlate_stop_wait(void)
{
	if (!xlate_waiting())
		return;
	TRACE("TRANSLATE stopped");
	wait_from = 0;
	drop();
	status("Not translated.");
}

/* the reader shows the translation: the first paragraph is the subject */
static void show(const char *atari, long n)
{
	const char *e = 0;
	long i;
	char subject[200];
	for (i = 0; i + 1 < n; i++)
		if (atari[i] == '\n' && atari[i + 1] == '\n') {
			e = atari + i;
			break;
		}
	if (!e) {
		reader_translation(cur_msg ? cur_msg->subject : "", atari, n);
		return;
	}
	str_copy(subject, atari, (int)(e - atari + 1 < (long)sizeof(subject) ? e - atari + 1 : (long)sizeof(subject)));
	reader_translation(subject, e + 2, n - (e + 2 - atari));
}

/* the message shown now: translated, if Translate is on (reader.c, once
   the message is drawn as it came) */
void xlate_shown(void)
{
	long n, sn, un;
	char *u, *su;
	const char *host = gateway();
	int k;
	drop();
	if (!opt.translate || !cur_msg || !cur_raw || reader_missing || !cur_folder)
		return;
	for (k = 0; k < KEEP; k++)
		if (kept[k].text && kept[k].f == cur_folder && kept[k].uid == cur_uid &&
		    !strcmp(kept[k].to, opt.translate_to)) {
			show(kept[k].text, kept[k].n);
			return;
		}
	if (!host[0])
		return;
	u = mime_text_utf8(cur_raw, cur_rawlen, &un);
	su = atari_to_utf8(cur_msg->subject, (long)strlen(cur_msg->subject), &sn);
	if (!u || !su) {
		free(u);
		free(su);
		return;
	}
	n = sn + 2 + un;
	src = malloc(n + 1);
	if (!src) {
		free(u);
		free(su);
		return;
	}
	/* the subject, a blank line, the text: the Gateway gives back as many
	   paragraphs as it got, so the first is the subject's */
	memcpy(src, su, sn);
	src[sn] = '\n';
	src[sn + 1] = '\n';
	memcpy(src + sn + 2, u, un);
	src[n] = 0;
	free(u);
	free(su);
	sb_init(&got);
	TRACE("TRANSLATE message");
	translate_begin(&t, host, TR_PORT, opt.translate_to, 0, src, n);
	t_folder = cur_folder;
	t_uid = cur_uid;
	running = 1;
	status("Translating...");
}

/* the message is gone (another shown, the reader cleared): what is left of
   its translation is dropped */
void xlate_cancel(void)
{
	if (running)
		status("");
	wait_from = 0;
	drop();
}

/* one piece, in a turn when no event waits (main.c) */
void xlate_step(void)
{
	int r;
	if (!running)
		return;
	if (!cur_msg || cur_folder != t_folder || cur_uid != t_uid) {
		xlate_cancel();
		return;
	}
	if (waiting) {
		if ((long)(pf_ms() - wait_next) < 0)
			return;
		/* asked again from the first piece */
		sb_free(&got);
		sb_init(&got);
		translate_begin(&t, gateway(), TR_PORT, opt.translate_to, 0, src, (long)strlen(src));
		waiting = 0;
	}
	busy(1);
	phases_on("Translating...");
	r = translate_step(&t, &got);
	phases_off();
	busy(0);
	conn_stop = 0;
	if (r == 1)
		return;		/* the next piece in the next turn */
	if (r < 0) {
		int stopped = !strcmp(t.err, "stopped");
		unsigned long now = pf_ms();
		if (!stopped && loading(t.err)) {
			if (!wait_from)
				wait_from = now ? now : 1;
			if (now - wait_from < LOAD_FOR) {
				TRACE("TRANSLATE loading");
				waiting = 1;
				wait_next = now + LOAD_EVERY;
				status(LOADING);
				return;
			}
		}
		wait_from = 0;
		drop();
		status("");
		if (stopped)
			;
		else if (not_installed(t.err) || refused(t.err) || !told) {
			if (!refused(t.err) && !not_installed(t.err))
				told = 1;
			say_failed(t.err);
		} else {
			status("Not translated: the Gateway doesn't answer.");
		}
		return;
	}
	/* done */
	{
		long an;
		char *a = cs_to_atari(got.s ? got.s : "", got.len, CS_UTF8, &an);
		int k = next_keep;
		running = 0;
		wait_from = 0;
		free(src);
		src = 0;
		sb_free(&got);
		told = 0;
		status("");
		if (!a)
			return;
		free(kept[k].text);
		kept[k].f = cur_folder;
		kept[k].uid = cur_uid;
		str_copy(kept[k].to, opt.translate_to, sizeof(kept[k].to));
		kept[k].text = a;
		kept[k].n = an;
		next_keep = (k + 1) % KEEP;
		show(a, an);
	}
}

/* ---- Settings > Languages... (the family's dialog, common/ui/langs.c) ---- */

static langs_job ljob;
static int ljob_on;		/* the Gateway is installing or removing: followed on the status line */
static TR_LANGS *installed;	/* the Gateway's languages, for Translate into's pop-up (3.8 KB,
				   taken the first time: a 1 MB ST's 300 KB, 12 Dec 2026) */
static int installed_known;	/* asked this run, and nothing changed since */

/* its own object, not in the merged strings that sit before every
   other object's read-only data */
static const char nomem[] = "[1][Not enough memory for|the languages.][ OK ]";

void xlate_languages(void)
{
	/* 4 KB, taken only while the dialog is up (not on the stack, and
	   not kept from the start: a 1 MB ST's 300 KB, 9 Dec 2026) */
	langs *l;
	const char *host = gateway();
	int r, job, add_mb;
	if (!host[0]) {
		alert(1, "[1][There is no account yet: the|translation service is on the|Gateway the accounts use.][ OK ]");
		return;
	}
	if (ljob_on) {
		alert(1, "[1][The Gateway is still installing|languages: the status line|says how far.][ OK ]");
		return;
	}
	l = calloc(1, sizeof(*l));
	if (!l) {
		alert(1, nomem);
		return;
	}
	l->host = host;
	l->port = TR_PORT;
	l->wait = busy;
	conn_stop = 0;
	r = langs_run(l);
	conn_stop = 0;
	if (r == 1) {
		/* what the Gateway has (its installed flags; the ticks are only
		   wanted), and still has while a job runs: Translate into's list
		   until the job is done, then asked again */
		if (installed || (installed = malloc(sizeof(*installed))) != 0) {
			*installed = l->list;
			installed_known = 1;
		}
	}
	job = l->job;
	add_mb = l->add_mb;
	free(l);
	if (r != 1 || !job)
		return;
	langs_job_begin(&ljob, host, TR_PORT, job, add_mb, pf_ms());
	ljob_on = 1;
	status(ljob.text);
}

int xlate_langs_running(void)
{
	return ljob_on;
}

/* the job, in a quiet turn (main.c): langs_job_step asks the Gateway no
   oftener than every 2 s */
void xlate_langs_step(void)
{
	int r;
	if (!ljob_on)
		return;
	r = langs_job_step(&ljob, pf_ms());
	conn_stop = 0;
	if (r)
		status(ljob.text);
	if (r == 2) {
		ljob_on = 0;
		installed_known = 0;
	}
}

/* the installed languages for Translate into's pop-up: asked of the Gateway
   once a run (and after a job); 0 with an alert when it can't be had */
const TR_LANGS *xlate_installed(void)
{
	char err[160];
	const char *host = gateway();
	int r;
	if (installed_known)
		return installed;
	if (!host[0]) {
		alert(1, "[1][There is no account yet: the|translation service is on the|Gateway the accounts use.][ OK ]");
		return 0;
	}
	if (ljob_on)
		return 0;	/* not reached: the list is known while a job runs */
	if (!installed && (installed = malloc(sizeof(*installed))) == 0) {
		alert(1, nomem);
		return 0;
	}
	busy(1);
	err[0] = 0;
	r = translate_langs_get(host, TR_PORT, installed, err, sizeof(err));
	busy(0);
	conn_stop = 0;
	if (!r) {
		if (strcmp(err, "stopped"))
			say_failed(err);
		return 0;
	}
	installed_known = 1;
	return installed;
}

/* Options > Translate switched */
void xlate_toggle(void)
{
	opt.translate = !opt.translate;
	store_save_settings();
	menu_update();
	if (opt.translate) {
		xlate_shown();
	} else {
		xlate_cancel();
		reader_original();
	}
}

/* the reader's right-click "Translate...": the chosen words, Atari text, in
   a box of their own; the letter stays as it is */
void xlate_words(const char *atari, long n)
{
	long un, an;
	char *u, *a, from[TR_LANG], err[160];
	int same = 0, r;
	unsigned long from_ms = 0;
	SBUF out;
	const char *host = gateway();
	if (!host[0]) {
		alert(1, "[1][There is no account yet: the|translation service is on the|Gateway the accounts use.][ OK ]");
		return;
	}
	u = atari_to_utf8(atari, n, &un);
	if (!u)
		return;
	if (un > TR_PIECE_DEFAULT)
		un = translate_split(u, un, TR_PIECE_DEFAULT);
	sb_init(&out);
	busy(1);
	status("Translating...");
	from[0] = 0;
	err[0] = 0;
	TRACE("TRANSLATE words");
	for (;;) {
		unsigned long at;
		phases_on("Translating...");
		r = translate_piece(host, TR_PORT, opt.translate_to, 0, u, un, &out, from, &same, err, sizeof(err));
		phases_off();
		if (r || !loading(err))
			break;
		/* the Gateway is loading: asked again every few seconds for up to
		   a minute, the bee up and Esc stopping it */
		at = pf_ms();
		if (!from_ms)
			from_ms = at;
		TRACE("TRANSLATE loading");
		status(LOADING);
		while (!conn_stop && pf_ms() - at < LOAD_EVERY)
			busy_idle();
		if (conn_stop) {
			TRACE("TRANSLATE stopped");
			str_copy(err, "stopped", sizeof(err));
			break;
		}
		if (pf_ms() - from_ms >= LOAD_FOR)
			break;
		sb_free(&out);
		sb_init(&out);
		from[0] = 0;
		err[0] = 0;
	}
	if (!r) {
		busy(0);
		status(strcmp(err, "stopped") ? "" : "Not translated.");
		free(u);
		sb_free(&out);
		if (strcmp(err, "stopped"))
			say_failed(err);
		conn_stop = 0;
		return;
	}
	busy(0);
	status("");
	free(u);
	a = cs_to_atari(out.s ? out.s : "", out.len, CS_UTF8, &an);
	sb_free(&out);
	if (a) {
		words_box(same ? "Already in that language" : "Translation", a, an);
		free(a);
	}
}

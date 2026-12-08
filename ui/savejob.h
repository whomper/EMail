/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * savejob.h - saving attachments, with the progress strip (savejob.c).
 *
 *     sj_begin(bytes, files);		the strip, the bee, Esc armed
 *     ok = sj_part(i, path, name);	cur_msg's part i into path
 *     sj_about(name);			the next file named (before a question about it)
 *     sj_skip(bytes);			a file left out (the bar goes on)
 *     sj_end();			the strip gone, the area drawn again
 *
 * sj_part's 0: sj_stopped (Esc or Undo) or sj_err (an alert's text).
 */
#ifndef SAVEJOB_H
#define SAVEJOB_H

extern char sj_err[120];
extern int sj_stopped;

void sj_begin(long total, short nfiles);
int  sj_part(short i, const char *path, const char *name);
void sj_about(const char *name);
void sj_skip(long size);
void sj_end(void);

#endif

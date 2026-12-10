/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * viewer.h - a picture attachment in a window of its own (viewer.c;
 * decided 10 Dec 2026)
 */
#ifndef VIEWER_H
#define VIEWER_H

#include "../src/mime.h"

extern WIN w_view;
/* a JPEG, PNG or GIF, by its type or its name */
int  viewer_is_picture(const MIMEPART *p);
/* attachment i of the message shown, in the viewer (its window opened,
   or the picture in it replaced) */
void viewer_open(short i);
void viewer_close(void);		/* the window, its picture and VIEW.TMP gone */
void viewer_ontop(void);		/* after each message: the picture's own pens (5.2) */
void viewer_save(void);			/* Save to disk... */

#endif

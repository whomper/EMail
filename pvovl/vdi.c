/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * vdi.c - the two VDI calls the picture overlay makes that the program
 * itself never does (vr_trnfm, vq_scrninfo), with their own parameter
 * block. Taken from the program, they would be kept in its gem.o by
 * --gc-sections, in the middle of it, and every function after them would
 * move off its place for the 68030's cache; here they cost the program
 * nothing. As common/atari/gem.c's.
 */
#include <stdint.h>
#include "gem.h"

static short contrl[12], intin[2], intout[272], ptsin[2], ptsout[2];
static short *pb[5] = { contrl, intin, ptsin, intout, ptsout };

static void call(void)
{
	__asm__ volatile("move.l %0,%%d1\n\tmove.w #115,%%d0\n\ttrap #2"
		: : "r"((long)pb) : "d0", "d1", "d2", "a0", "a1", "a2", "memory", "cc");
}

void vr_trnfm(short h, MFDB *src, MFDB *dst)
{
	contrl[0] = 110;
	contrl[1] = 0;
	contrl[3] = 0;
	contrl[5] = 0;
	contrl[6] = h;
	contrl[7] = (short)((uint32_t)src >> 16);
	contrl[8] = (short)((uint32_t)src & 0xffff);
	contrl[9] = (short)((uint32_t)dst >> 16);
	contrl[10] = (short)((uint32_t)dst & 0xffff);
	call();
}

/* NVDI's and fVDI's 272 words; 0 without */
short vq_scrninfo(short h, short *work_out)
{
	short i;
	intin[0] = 2;
	contrl[0] = 102;
	contrl[1] = 0;
	contrl[3] = 1;
	contrl[4] = 0;
	contrl[5] = 1;
	contrl[6] = h;
	call();
	if (contrl[4] < 272)
		return 0;
	for (i = 0; i < 272; i++)
		work_out[i] = intout[i];
	return 1;
}

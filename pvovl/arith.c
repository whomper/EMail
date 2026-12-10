/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * arith.c - the 68000's multiply and divide for the picture overlay's
 * 68000 build, in place of libgcc's: the 68000 multilib's __divsi3 calls
 * with bsr.l, a 68020 instruction (EPDF found it). The division is
 * common/atari/tos.c's (two divu.w for a divisor of 16 bits); the multiply
 * three mulu.w.
 */
unsigned long __mulsi3(unsigned long a, unsigned long b);
unsigned long __udivsi3(unsigned long a, unsigned long b);
unsigned long __umodsi3(unsigned long a, unsigned long b);
long __divsi3(long a, long b);
long __modsi3(long a, long b);

unsigned long __mulsi3(unsigned long a, unsigned long b)
{
	unsigned short al = (unsigned short)a, ah = (unsigned short)(a >> 16);
	unsigned short bl = (unsigned short)b, bh = (unsigned short)(b >> 16);
	unsigned long lo = (unsigned long)al * bl;
	unsigned long mid = (unsigned long)ah * bl + (unsigned long)al * bh;
	return lo + (mid << 16);
}

static unsigned long udivmod(unsigned long n, unsigned long d, unsigned long *rem)
{
	unsigned long q = 0, bit = 1;
	if (d && d < 0x10000UL) {
		unsigned long t = n >> 16, q1, q0;
		__asm__("divu.w %1,%0" : "+d"(t) : "d"(d));
		q1 = t & 0xffff;
		t = (t & 0xffff0000UL) | (n & 0xffff);
		__asm__("divu.w %1,%0" : "+d"(t) : "d"(d));
		q0 = t & 0xffff;
		*rem = t >> 16;
		return (q1 << 16) | q0;
	}
	if (d == 0) {
		*rem = n;
		return 0xffffffffUL;
	}
	while (d < n && !(d & 0x80000000UL)) {
		d <<= 1;
		bit <<= 1;
	}
	while (bit) {
		if (n >= d) {
			n -= d;
			q |= bit;
		}
		d >>= 1;
		bit >>= 1;
	}
	*rem = n;
	return q;
}

unsigned long __udivsi3(unsigned long a, unsigned long b)
{
	unsigned long r;
	return udivmod(a, b, &r);
}

unsigned long __umodsi3(unsigned long a, unsigned long b)
{
	unsigned long r;
	udivmod(a, b, &r);
	return r;
}

long __divsi3(long a, long b)
{
	unsigned long r;
	int neg = (a < 0) ^ (b < 0);
	unsigned long q = udivmod(a < 0 ? -(unsigned long)a : (unsigned long)a,
				  b < 0 ? -(unsigned long)b : (unsigned long)b, &r);
	return neg ? -(long)q : (long)q;
}

long __modsi3(long a, long b)
{
	unsigned long r;
	udivmod(a < 0 ? -(unsigned long)a : (unsigned long)a,
		b < 0 ? -(unsigned long)b : (unsigned long)b, &r);
	return a < 0 ? -(long)r : (long)r;
}

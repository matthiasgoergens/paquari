/* The qsort from musl 1.2.5, with its heap bitset cut down from two words of
 * 64 bits to two words of 8 bits, and a counterexample for it.
 *
 *   cc -o counterexample counterexample.c
 *   ./counterexample 109     finishes normally
 *   ./counterexample 110     the sort leaves the array
 *
 * With -DNO_GUARD -fsanitize=address, AddressSanitizer reports the bad read.
 *
 * No released version of musl has 8-bit words here. In musl 1.2.5 the same bug
 * needs 11,405,774 elements on a 32-bit machine.
 *
 * There are three parts: a few helpers copied from musl's atomic.h, the
 * changed sort, and the counterexample program, which Aristotle wrote.
 * musl is Copyright 2005-2020 Rich Felker, et al., under the MIT license; the
 * license text below covers the sort. */

/* Stand-in for musl's src/internal/atomic.h, holding only what the sort uses.
 * a_ctz_32, a_ctz_64 and a_ctz_l are copied unchanged from that file; they are
 * the plain C versions musl uses on machines without an instruction for it.
 * In musl, weak_alias comes from src/include/features.h and gives __qsort_r a
 * second name, qsort_r. It is defined as nothing here. */
#include <stdint.h>

#ifndef a_ctz_32
#define a_ctz_32 a_ctz_32
static inline int a_ctz_32(uint32_t x)
{
#ifdef a_clz_32
	return 31-a_clz_32(x&-x);
#else
	static const char debruijn32[32] = {
		0, 1, 23, 2, 29, 24, 19, 3, 30, 27, 25, 11, 20, 8, 4, 13,
		31, 22, 28, 18, 26, 10, 7, 12, 21, 17, 9, 6, 16, 5, 15, 14
	};
	return debruijn32[(x&-x)*0x076be629 >> 27];
#endif
}
#endif

#ifndef a_ctz_64
#define a_ctz_64 a_ctz_64
static inline int a_ctz_64(uint64_t x)
{
	static const char debruijn64[64] = {
		0, 1, 2, 53, 3, 7, 54, 27, 4, 38, 41, 8, 34, 55, 48, 28,
		62, 5, 39, 46, 44, 42, 22, 9, 24, 35, 59, 56, 49, 18, 29, 11,
		63, 52, 6, 26, 37, 40, 33, 47, 61, 45, 43, 21, 23, 58, 17, 10,
		51, 25, 36, 32, 60, 20, 57, 16, 50, 31, 19, 15, 30, 14, 13, 12
	};
	if (sizeof(long) < 8) {
		uint32_t y = x;
		if (!y) {
			y = x>>32;
			return 32 + a_ctz_32(y);
		}
		return a_ctz_32(y);
	}
	return debruijn64[(x&-x)*0x022fdd63cc95386dull >> 58];
}
#endif

static inline int a_ctz_l(unsigned long x)
{
	return (sizeof(long) < 8) ? a_ctz_32(x) : a_ctz_64(x);
}

#define weak_alias(old, new)

/* Copyright (C) 2011 by Valentin Ochs
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

/* Minor changes by Rich Felker for integration in musl, 2011-04-27. */

/* Smoothsort, an adaptive variant of Heapsort.  Memory usage: O(1).
   Run time: Worst case O(n log n), close to O(n) in the mostly-sorted case. */

#define _BSD_SOURCE
#include <stdint.h>
#include <stdlib.h>
#include <string.h>


/* CHANGED for this check: the heap shape is kept in two words of 8 bits, not
 * two of size_t. W and WB are the only change to the algorithm. */
typedef uint8_t W;
#define WB 8
#define ntz(x) a_ctz_l((x))

typedef int (*cmpfun)(const void *, const void *, void *);

static inline int pntz(W p[2]) {
	int r = ntz(p[0] - 1);
	if(r != 0 || (r = WB + ntz(p[1])) != WB) {
		return r;
	}
	return 0;
}

static void cycle(size_t width, unsigned char* ar[], int n)
{
	unsigned char tmp[256];
	size_t l;
	int i;

	if(n < 2) {
		return;
	}

	ar[n] = tmp;
	while(width) {
		l = sizeof(tmp) < width ? sizeof(tmp) : width;
		memcpy(ar[n], ar[0], l);
		for(i = 0; i < n; i++) {
			memcpy(ar[i], ar[i + 1], l);
			ar[i] += l;
		}
		width -= l;
	}
}

/* shl() and shr() need n > 0 */
static inline void shl(W p[2], int n)
{
	if(n >= WB) {
		n -= WB;
		p[1] = p[0];
		p[0] = 0;
	}
	p[1] <<= n;
	p[1] |= p[0] >> (WB - n);
	p[0] <<= n;
}

static inline void shr(W p[2], int n)
{
	if(n >= WB) {
		n -= WB;
		p[0] = p[1];
		p[1] = 0;
	}
	p[0] >>= n;
	p[0] |= p[1] << (WB - n);
	p[1] >>= n;
}

static void sift(unsigned char *head, size_t width, cmpfun cmp, void *arg, int pshift, size_t lp[])
{
	unsigned char *rt, *lf;
	unsigned char *ar[14 * sizeof(size_t) + 1];
	int i = 1;

	ar[0] = head;
	while(pshift > 1) {
		rt = head - width;
		lf = head - width - lp[pshift - 2];

		if(cmp(ar[0], lf, arg) >= 0 && cmp(ar[0], rt, arg) >= 0) {
			break;
		}
		if(cmp(lf, rt, arg) >= 0) {
			ar[i++] = lf;
			head = lf;
			pshift -= 1;
		} else {
			ar[i++] = rt;
			head = rt;
			pshift -= 2;
		}
	}
	cycle(width, ar, i);
}

static void trinkle(unsigned char *head, size_t width, cmpfun cmp, void *arg, W pp[2], int pshift, int trusty, size_t lp[])
{
	unsigned char *stepson,
	              *rt, *lf;
	W p[2];
	unsigned char *ar[14 * sizeof(size_t) + 1];
	int i = 1;
	int trail;

	p[0] = pp[0];
	p[1] = pp[1];

	ar[0] = head;
	while(p[0] != 1 || p[1] != 0) {
		stepson = head - lp[pshift];
		if(cmp(stepson, ar[0], arg) <= 0) {
			break;
		}
		if(!trusty && pshift > 1) {
			rt = head - width;
			lf = head - width - lp[pshift - 2];
			if(cmp(rt, stepson, arg) >= 0 || cmp(lf, stepson, arg) >= 0) {
				break;
			}
		}

		ar[i++] = stepson;
		head = stepson;
		trail = pntz(p);
		shr(p, trail);
		pshift += trail;
		trusty = 0;
	}
	if(!trusty) {
		cycle(width, ar, i);
		sift(head, width, cmp, arg, pshift, lp);
	}
}

void __qsort_r(void *base, size_t nel, size_t width, cmpfun cmp, void *arg)
{
	size_t lp[12*sizeof(size_t)];
	size_t i, size = width * nel;
	unsigned char *head, *high;
	W p[2] = {1, 0};
	int pshift = 1;
	int trail;

	if (!size) return;

	head = base;
	high = head + size - width;

	/* Precompute Leonardo numbers, scaled by element width */
	for(lp[0]=lp[1]=width, i=2; (lp[i]=lp[i-2]+lp[i-1]+width) < size; i++);

	while(head < high) {
		if((p[0] & 3) == 3) {
			sift(head, width, cmp, arg, pshift, lp);
			shr(p, 2);
			pshift += 2;
		} else {
			if(lp[pshift - 1] >= high - head) {
				trinkle(head, width, cmp, arg, p, pshift, 0, lp);
			} else {
				sift(head, width, cmp, arg, pshift, lp);
			}

			if(pshift == 1) {
				shl(p, 1);
				pshift = 0;
			} else {
				shl(p, pshift - 1);
				pshift = 1;
			}
		}

		p[0] |= 1;
		head += width;
	}

	trinkle(head, width, cmp, arg, p, pshift, 0, lp);

	while(pshift != 1 || p[0] != 1 || p[1] != 0) {
		if(pshift <= 1) {
			trail = pntz(p);
			shr(p, trail);
			pshift += trail;
		} else {
			shl(p, 2);
			pshift -= 2;
			p[0] ^= 7;
			shr(p, 1);
			trinkle(head - lp[pshift] - width, width, cmp, arg, p, pshift + 1, 1, lp);
			shl(p, 1);
			p[0] |= 1;
			trinkle(head - width, width, cmp, arg, p, pshift, 1, lp);
		}
		head -= width;
	}
}

weak_alias(__qsort_r, qsort_r);

/* The counterexample: a comparison function that always answers 1. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>


struct arr { unsigned char *base; size_t nel; unsigned long calls; };

static int in_array(const struct arr *a, const void *p)
{
	/* Compare as integers so that the check itself has no undefined behaviour. */
	uintptr_t b = (uintptr_t)a->base, q = (uintptr_t)p;
	return q >= b && q - b < a->nel;
}

static int always_greater(const void *x, const void *y, void *arg)
{
	struct arr *a = arg;
	a->calls++;
#ifndef NO_GUARD
	if (!in_array(a, x) || !in_array(a, y)) {
		printf("nel=%zu: call %lu of cmp got x = base%+ld, y = base%+ld"
		       " (valid elements are base+0 .. base+%zu)\n",
		       a->nel, a->calls,
		       (long)((intptr_t)x - (intptr_t)a->base),
		       (long)((intptr_t)y - (intptr_t)a->base), a->nel - 1);
		printf("UNDEFINED BEHAVIOUR: __qsort_r formed a pointer outside the array"
		       " and passed it to cmp\n");
		exit(1);
	}
#endif
	(void)*(const volatile unsigned char *)x;   /* the comparator may read its elements */
	(void)*(const volatile unsigned char *)y;
	return 1;
}

int main(int argc, char **argv)
{
	size_t nel = argc > 1 ? strtoul(argv[1], 0, 10) : 110;
	struct arr a;
	a.nel = nel;
	a.calls = 0;
	a.base = malloc(nel ? nel : 1);
	if (!a.base) return 2;
	for (size_t i = 0; i < nel; i++) a.base[i] = (unsigned char)i;
	__qsort_r(a.base, nel, 1, always_greater, &a);
	printf("nel=%zu: __qsort_r returned after %lu comparisons;"
	       " every comparison got pointers into the array\n", nel, a.calls);
	free(a.base);
	return 0;
}

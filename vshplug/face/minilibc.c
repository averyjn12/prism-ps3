/* The C library pieces the app's drawing files need that VSH's own "stdc" exports are not proven to have on this
 * console (tools/stdc_imports.py: no plugin read off it imports them), for the plugin build of the face
 * (PLAN_APP_LOOK.md phase 2). Everything else (memcpy, the str* family, snprintf, vsnprintf, qsort, fopen / fread /
 * fwrite / fseek / ftell / fclose, floor, ceil, strtol ...) is imported from stdc.
 *
 *   memory   malloc / calloc / free over ONE block the face borrowed (face_heap_set): first-fit with a free list,
 *            16-byte aligned; face_heap_set(0, 0) forgets it all (the face gives the block back whole when it closes)
 *   maths    floorf, ceilf, fminf, fmaxf; sqrtf in software (no square-root instruction: none of ours has run one
 *            on this CPU)
 *   text     atoi, strcspn, strpbrk; sscanf for %u %d %llu %n and literal characters (played.c's one format);
 *            fgets and fprintf over stdc's fread / fwrite / vsnprintf. */
#include <stdarg.h>
#include <stddef.h>
#include "minilibc.h"

/* no <stdio.h>: a FILE is only passed through here, and glibc's header renames sscanf (__isoc99_sscanf), which would
   break the PC test's prefixed names */
typedef struct minilibc_file FILE;
int vsnprintf(char *s, size_t n, const char *fmt, va_list ap);
size_t fread(void *p, size_t size, size_t n, FILE *f);
size_t fwrite(const void *p, size_t size, size_t n, FILE *f);

/* ---------------------------------------------------------------- memory */

typedef struct blk { size_t size; struct blk *next; } blk_t;	/* size includes the header; free ones only on the list */

static unsigned char *heap_base;
static size_t heap_size, heap_top;
static blk_t *free_list;

void face_heap_set(void *base, size_t size)
{
	heap_base = (unsigned char *)base;
	heap_size = size;
	heap_top = 0;
	free_list = NULL;
}

size_t face_heap_used(void)
{
	return heap_top;
}

/* mod35: [p, p + n) lies inside the face's heap (minilibc2.c's memcpy zeroes lines there with dcbz, and nowhere else) */
int face_heap_owns(const void *p, size_t n)
{
	const unsigned char *q = (const unsigned char *)p;

	return heap_base && q >= heap_base && n <= heap_size && (size_t)(q - heap_base) <= heap_size - n;
}

void *malloc(size_t n)
{
	blk_t **pp, *b;
	size_t need = (n + sizeof(blk_t) + 15) & ~(size_t)15;

	if (!heap_base || n == 0)
		return NULL;
	for (pp = &free_list; (b = *pp) != NULL; pp = &b->next)
		if (b->size >= need) {
			*pp = b->next;
			return b + 1;
		}
	if (heap_top + need > heap_size)
		return NULL;
	b = (blk_t *)(heap_base + heap_top);
	b->size = need;
	heap_top += need;
	return b + 1;
}

void *calloc(size_t n, size_t each)
{
	size_t total = n * each, i;
	unsigned char *p;

	if (each && total / each != n)
		return NULL;
	p = (unsigned char *)malloc(total);
	if (p)
		for (i = 0; i < total; i++)
			p[i] = 0;
	return p;
}

void free(void *p)
{
	blk_t *b;

	if (!p)
		return;
	b = (blk_t *)p - 1;
	b->next = free_list;
	free_list = b;
}

/* ---------------------------------------------------------------- maths */

float floorf(float x)
{
	float t;

	if (x >= 8388608.0f || x <= -8388608.0f || x != x)	/* already whole, or not a number */
		return x;
	t = (float)(long)x;
	return t > x ? t - 1.0f : t;
}

float ceilf(float x)
{
	float t;

	if (x >= 8388608.0f || x <= -8388608.0f || x != x)
		return x;
	t = (float)(long)x;
	return t < x ? t + 1.0f : t;
}

float fminf(float a, float b) { return a != a ? b : b != b ? a : a < b ? a : b; }
float fmaxf(float a, float b) { return a != a ? b : b != b ? a : a > b ? a : b; }

float sqrtf(float x)
{
	union { float f; unsigned u; } v;
	float y;
	int i;

	if (!(x > 0.0f))
		return x == 0.0f ? 0.0f : (x - x) / (x - x);	/* 0, or not a number for a negative */
	v.f = x;
	v.u = (v.u >> 1) + 0x1FBD1DF5u;				/* a first guess within a few per cent */
	y = v.f;
	for (i = 0; i < 4; i++)					/* Newton: each step doubles the right digits */
		y = 0.5f * (y + x / y);
	return y;
}

/* ---------------------------------------------------------------- text */

int atoi(const char *s)
{
	int sign = 1, v = 0;

	while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')
		s++;
	if (*s == '-' || *s == '+')
		sign = *s++ == '-' ? -1 : 1;
	while (*s >= '0' && *s <= '9')
		v = v * 10 + (*s++ - '0');
	return sign * v;
}

static int in(char c, const char *set)
{
	for (; *set; set++)
		if (*set == c)
			return 1;
	return 0;
}

size_t strcspn(const char *s, const char *reject)
{
	size_t n = 0;

	while (s[n] && !in(s[n], reject))
		n++;
	return n;
}

char *strpbrk(const char *s, const char *accept)
{
	for (; *s; s++)
		if (in(*s, accept))
			return (char *)s;
	return NULL;
}

/* %u %d %llu %lu %n, and every other character matched as it stands. The count of values stored (not %n). */
int sscanf(const char *s, const char *fmt, ...)
{
	va_list ap;
	const char *start = s;
	int stored = 0;

	va_start(ap, fmt);
	while (*fmt) {
		if (*fmt != '%') {
			if (*s != *fmt)
				break;
			s++, fmt++;
			continue;
		}
		fmt++;
		{
			int longs = 0, neg = 0, digits = 0;
			unsigned long long v = 0;

			while (*fmt == 'l')
				longs++, fmt++;
			if (*fmt == 'n') {
				*va_arg(ap, int *) = (int)(s - start);
				fmt++;
				continue;
			}
			if (*fmt != 'u' && *fmt != 'd')
				break;
			if (*fmt == 'd' && *s == '-')
				neg = 1, s++;
			while (*s >= '0' && *s <= '9')
				v = v * 10 + (unsigned)(*s++ - '0'), digits++;
			if (!digits)
				break;
			if (longs >= 2)
				*va_arg(ap, unsigned long long *) = neg ? (unsigned long long)-(long long)v : v;
			else if (longs == 1)
				*va_arg(ap, unsigned long *) = neg ? (unsigned long)-(long)v : (unsigned long)v;
			else if (*fmt == 'd')
				*va_arg(ap, int *) = neg ? -(int)v : (int)v;
			else
				*va_arg(ap, unsigned *) = (unsigned)v;
			stored++;
			fmt++;
		}
	}
	va_end(ap);
	return stored;
}

char *fgets(char *s, int n, FILE *f)
{
	int i = 0;
	char c;

	if (n <= 0)
		return NULL;
	while (i < n - 1 && fread(&c, 1, 1, f) == 1) {
		s[i++] = c;
		if (c == '\n')
			break;
	}
	s[i] = 0;
	return i ? s : NULL;
}

int fprintf(FILE *f, const char *fmt, ...)
{
	char buf[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	if (n < 0)
		return n;
	if ((size_t)n >= sizeof buf)
		n = sizeof buf - 1;
	return fwrite(buf, 1, (size_t)n, f) == (size_t)n ? n : -1;
}

/* The rest of the C library the app's drawing files call, so the face module imports none of VSH's stdc and runs
 * whole in the stand-in (PLAN_APP_LOOK.md phase 2, 2026-11-27): the memory and string functions they use, vsnprintf /
 * snprintf (%s %c %d %i %u %x %X %p, the l / ll sizes, a width, '-' and '0', a precision for %s; anything else is
 * written as '?'), qsort, and fopen / fclose / fread / fwrite / fseek / ftell over the cellFs calls the plugin already
 * imports. minilibc.c has the allocator, the maths, sscanf, fgets, fprintf.
 *
 * Files: four at once; modes "r"/"rb" (read) and "w"/"wb" (write, created, emptied). */
#include <stdarg.h>
#include <stddef.h>

typedef struct minilibc_file FILE;
typedef unsigned long long u64_t;

extern u64_t cellFsOpen(const char *path, int flags, int *fd, const void *arg, u64_t size);
extern u64_t cellFsRead(int fd, void *buf, u64_t n, u64_t *got);
extern u64_t cellFsWrite(int fd, const void *buf, u64_t n, u64_t *wrote);
extern u64_t cellFsClose(int fd);
extern u64_t cellFsLseek(int fd, long long offset, int whence, u64_t *pos);

/* ---------------------------------------------------------------- memory and strings */

/* mod34 (11-30): declared here for strstr below. With MINILIBC_NO_STRLEN (every module's cflags since mod26) the
 * definition further down is left out and VSH's import is used, and strstr's call was an IMPLICIT declaration (int
 * strlen(), gcc's -Wimplicit-function-declaration in every gate's build since mod31: the result truncated to int and
 * sign-extended, harmless for any real string, but wrong). Backup build/minilibc2_before_mod34.c. */
size_t strlen(const char *s);

/* mod35 (2026-11-30): mod34 on the console copied the 3.7 MB canvas in 5.0 ms (0.73 GB/s): each 128-byte line of the
 * source a wait for memory, and each line of the destination read from memory before being written over. A copy of
 * 64 KB or more INTO THE FACE'S HEAP (face_heap_owns: dcbz must never touch the screen or VSH's memory) now zeroes every
 * whole destination line in the cache first (dcbz: the line is not read) and asks for the source 8 lines ahead (dcbt:
 * a hint, which never faults, past the end too). The bytes copied are the same; the words in the same order. */
int face_heap_owns(const void *p, size_t n);

void *memcpy(void *d, const void *s, size_t n)
{
	unsigned char *a = (unsigned char *)d;
	const unsigned char *b = (const unsigned char *)s;

	if (!(((size_t)a | (size_t)b | n) & 7)) {	/* both 8-aligned and a multiple of 8: a word at a time */
		unsigned long long *x = (unsigned long long *)d;
		const unsigned long long *y = (const unsigned long long *)s;

#if defined(__powerpc64__)
		if (n >= 65536 && face_heap_owns(d, n)) {
			while (((size_t)x & 127) && n) {	/* up to the destination's next line */
				*x++ = *y++;
				n -= 8;
			}
			for (; n >= 128; n -= 128, x += 16, y += 16) {
				__asm__ volatile ("dcbt 0,%0" : : "r"(y + 128));
				__asm__ volatile ("dcbz 0,%0" : : "r"(x) : "memory");
				x[0] = y[0]; x[1] = y[1]; x[2] = y[2]; x[3] = y[3]; x[4] = y[4]; x[5] = y[5]; x[6] = y[6]; x[7] = y[7];
				x[8] = y[8]; x[9] = y[9]; x[10] = y[10]; x[11] = y[11]; x[12] = y[12]; x[13] = y[13]; x[14] = y[14]; x[15] = y[15];
			}
		}
#endif
		for (n /= 8; n; n--)
			*x++ = *y++;
		return d;
	}
	while (n--)
		*a++ = *b++;
	return d;
}

void *memmove(void *d, const void *s, size_t n)
{
	unsigned char *a = (unsigned char *)d;
	const unsigned char *b = (const unsigned char *)s;

	if (a == b || n == 0)
		return d;
	if (a < b || a >= b + n)
		return memcpy(d, s, n);
	while (n--)
		a[n] = b[n];
	return d;
}

void *memset(void *d, int c, size_t n)
{
	unsigned char *a = (unsigned char *)d;

	while (n--)
		*a++ = (unsigned char)c;
	return d;
}

int memcmp(const void *x, const void *y, size_t n)
{
	const unsigned char *a = (const unsigned char *)x, *b = (const unsigned char *)y;

	for (; n; n--, a++, b++)
		if (*a != *b)
			return *a - *b;
	return 0;
}

#ifndef MINILIBC_NO_STRLEN	/* the plugin skeleton imports VSH's strlen (src/plugin.h): then this one is left out */
size_t strlen(const char *s)
{
	size_t n = 0;

	while (s[n])
		n++;
	return n;
}
#endif

char *strcpy(char *d, const char *s)
{
	char *r = d;

	while ((*d++ = *s++))
		;
	return r;
}

char *strncpy(char *d, const char *s, size_t n)
{
	size_t i = 0;

	for (; i < n && s[i]; i++)
		d[i] = s[i];
	for (; i < n; i++)
		d[i] = 0;
	return d;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b)
		a++, b++;
	return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	for (; n; n--, a++, b++) {
		if (*a != *b)
			return (unsigned char)*a - (unsigned char)*b;
		if (!*a)
			return 0;
	}
	return 0;
}

char *strchr(const char *s, int c)
{
	for (;; s++) {
		if (*s == (char)c)
			return (char *)s;
		if (!*s)
			return NULL;
	}
}

char *strrchr(const char *s, int c)
{
	const char *last = NULL;

	for (;; s++) {
		if (*s == (char)c)
			last = s;
		if (!*s)
			return (char *)last;
	}
}

char *strstr(const char *h, const char *n)
{
	size_t k = strlen(n);

	if (!k)
		return (char *)h;
	for (; *h; h++)
		if (*h == *n && !strncmp(h, n, k))
			return (char *)h;
	return NULL;
}

/* ---------------------------------------------------------------- formatting */

typedef struct { char *s; size_t n, len; } out_t;

static void put(out_t *o, char c)
{
	if (o->len + 1 < o->n)
		o->s[o->len] = c;
	o->len++;
}

static void pad(out_t *o, int k, char c)
{
	while (k-- > 0)
		put(o, c);
}

int vsnprintf(char *s, size_t n, const char *fmt, va_list ap)
{
	out_t o = { s, n, 0 };

	for (; *fmt; fmt++) {
		int left = 0, zero = 0, width = 0, prec = -1, size = 0;
		char buf[24], *p;
		const char *str;
		int len, neg = 0;
		unsigned long long v;

		if (*fmt != '%') {
			put(&o, *fmt);
			continue;
		}
		fmt++;
		for (;; fmt++) {
			if (*fmt == '-')
				left = 1;
			else if (*fmt == '0')
				zero = 1;
			else
				break;
		}
		while (*fmt >= '0' && *fmt <= '9')
			width = width * 10 + (*fmt++ - '0');
		if (*fmt == '.') {
			prec = 0;
			for (fmt++; *fmt >= '0' && *fmt <= '9'; fmt++)
				prec = prec * 10 + (*fmt - '0');
		}
		while (*fmt == 'l' || *fmt == 'z')
			size += *fmt++ == 'l' ? 1 : 2;
		switch (*fmt) {
		case '%':
			put(&o, '%');
			continue;
		case 'c':
			buf[0] = (char)va_arg(ap, int);
			buf[1] = 0;
			str = buf;
			len = 1;
			break;
		case 's':
			str = va_arg(ap, const char *);
			if (!str)
				str = "(null)";
			for (len = 0; str[len] && (prec < 0 || len < prec); len++)
				;
			break;
		case 'd': case 'i': case 'u': case 'x': case 'X': case 'p': {
			unsigned base = (*fmt == 'x' || *fmt == 'X' || *fmt == 'p') ? 16 : 10;
			const char *dig = *fmt == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";

			if (*fmt == 'p')
				v = (unsigned long long)(size_t)va_arg(ap, void *);
			else if (*fmt == 'd' || *fmt == 'i') {
				long long sv = size >= 2 ? va_arg(ap, long long) : size == 1 ? va_arg(ap, long) : va_arg(ap, int);

				neg = sv < 0;
				v = neg ? (unsigned long long)(-(sv + 1)) + 1 : (unsigned long long)sv;
			} else
				v = size >= 2 ? va_arg(ap, unsigned long long) : size == 1 ? va_arg(ap, unsigned long) : va_arg(ap, unsigned);
			p = buf + sizeof buf;
			*--p = 0;
			do {
				*--p = dig[v % base];
				v /= base;
			} while (v);
			if (*fmt == 'p') {
				*--p = 'x';
				*--p = '0';
			}
			str = p;
			len = (int)(buf + sizeof buf - 1 - p);
			if (neg) {
				if (zero && !left) {
					put(&o, '-');
					pad(&o, width - len - 1, '0');
					width = 0;
					neg = 0;
				} else
					len++;
			}
			break;
		}
		default:
			put(&o, '?');
			continue;
		}
		if (!left)
			pad(&o, width - len, zero && *fmt != 's' && *fmt != 'c' ? '0' : ' ');
		if (neg)
			put(&o, '-'), len--;
		for (int i = 0; i < len; i++)
			put(&o, str[i]);
		if (left)
			pad(&o, width - len - (neg ? 1 : 0), ' ');
	}
	if (o.n)
		o.s[o.len < o.n ? o.len : o.n - 1] = 0;
	return (int)o.len;
}

int snprintf(char *s, size_t n, const char *fmt, ...)
{
	va_list ap;
	int r;

	va_start(ap, fmt);
	r = vsnprintf(s, n, fmt, ap);
	va_end(ap);
	return r;
}

/* ---------------------------------------------------------------- qsort: a merge-free shell sort, no memory needed */

static void swap_bytes(unsigned char *a, unsigned char *b, size_t n)
{
	while (n--) {
		unsigned char t = *a;

		*a++ = *b;
		*b++ = t;
	}
}

void qsort(void *base, size_t n, size_t size, int (*cmp)(const void *, const void *))
{
	unsigned char *b = (unsigned char *)base;
	size_t gap, i, j;

	for (gap = n / 2; gap > 0; gap /= 2)
		for (i = gap; i < n; i++)
			for (j = i; j >= gap && cmp(b + (j - gap) * size, b + j * size) > 0; j -= gap)
				swap_bytes(b + (j - gap) * size, b + j * size, size);
}

/* ---------------------------------------------------------------- files over cellFs */

struct minilibc_file { int fd, used, writing; };
static struct minilibc_file files[4];

FILE *fopen(const char *path, const char *mode)
{
	int i, fd = -1, w = mode[0] == 'w';

	if (mode[0] != 'r' && mode[0] != 'w')
		return NULL;
	for (i = 0; i < 4 && files[i].used; i++)
		;
	if (i == 4)
		return NULL;
	if ((int)cellFsOpen(path, w ? (000001 | 000100 | 001000) : 0, &fd, 0, 0) != 0 || fd < 0)
		return NULL;
	files[i].fd = fd;
	files[i].used = 1;
	files[i].writing = w;
	return &files[i];
}

int fclose(FILE *f)
{
	if (!f || !f->used)
		return -1;
	f->used = 0;
	return (int)cellFsClose(f->fd) == 0 ? 0 : -1;
}

size_t fread(void *p, size_t size, size_t n, FILE *f)
{
	u64_t got = 0;

	if (!f || !f->used || f->writing || size == 0 || n == 0)
		return 0;
	if ((int)cellFsRead(f->fd, p, (u64_t)size * n, &got) != 0)
		return 0;
	return (size_t)(got / size);
}

size_t fwrite(const void *p, size_t size, size_t n, FILE *f)
{
	u64_t wrote = 0;

	if (!f || !f->used || !f->writing || size == 0 || n == 0)
		return 0;
	if ((int)cellFsWrite(f->fd, p, (u64_t)size * n, &wrote) != 0)
		return 0;
	return (size_t)(wrote / size);
}

int fseek(FILE *f, long off, int whence)
{
	u64_t pos = 0;

	if (!f || !f->used || whence < 0 || whence > 2)
		return -1;
	return (int)cellFsLseek(f->fd, off, whence, &pos) == 0 ? 0 : -1;
}

long ftell(FILE *f)
{
	u64_t pos = 0;

	if (!f || !f->used || (int)cellFsLseek(f->fd, 0, 1, &pos) != 0)
		return -1;
	return (long)pos;
}

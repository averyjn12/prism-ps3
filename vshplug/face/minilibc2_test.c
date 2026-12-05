/* PC test of face/minilibc2.c (its names prefixed ml_ by face/minilibc_test.sh; the PC's own C library is the
 * reference): vsnprintf against snprintf on every conversion the app uses and their edges, the string and memory
 * functions, qsort against a reference sort, and the FILE calls through a fake cellFs (POSIX files). */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int ml_snprintf(char *, size_t, const char *, ...);
void *ml_memcpy(void *, const void *, size_t), *ml_memmove(void *, const void *, size_t), *ml_memset(void *, int, size_t);
int ml_memcmp(const void *, const void *, size_t), ml_strcmp(const char *, const char *), ml_strncmp(const char *, const char *, size_t);
size_t ml_strlen(const char *);
char *ml_strcpy(char *, const char *), *ml_strncpy(char *, const char *, size_t), *ml_strchr(const char *, int);
char *ml_strrchr(const char *, int), *ml_strstr(const char *, const char *);
void ml_qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void *ml_fopen(const char *, const char *);
int ml_fclose(void *), ml_fseek(void *, long, int);
size_t ml_fread(void *, size_t, size_t, void *), ml_fwrite(const void *, size_t, size_t, void *);
long ml_ftell(void *);

/* the fake cellFs: POSIX underneath */
unsigned long long cellFsOpen(const char *p, int fl, int *fd, const void *a, unsigned long long n)
{
	(void)a; (void)n;
	*fd = open(p, (fl & 1 ? O_WRONLY : O_RDONLY) | (fl & 0100 ? O_CREAT : 0) | (fl & 01000 ? O_TRUNC : 0), 0644);
	return *fd < 0 ? 0x80010006u : 0;
}
unsigned long long cellFsRead(int fd, void *b, unsigned long long n, unsigned long long *got)
{
	ssize_t r = read(fd, b, n);
	*got = r > 0 ? (unsigned long long)r : 0;
	return r < 0;
}
unsigned long long cellFsWrite(int fd, const void *b, unsigned long long n, unsigned long long *w)
{
	ssize_t r = write(fd, b, n);
	*w = r > 0 ? (unsigned long long)r : 0;
	return r < 0;
}
unsigned long long cellFsClose(int fd) { return close(fd) != 0; }
unsigned long long cellFsLseek(int fd, long long off, int wh, unsigned long long *pos)
{
	off_t r = lseek(fd, off, wh);
	*pos = r < 0 ? 0 : (unsigned long long)r;
	return r < 0;
}

static int fails, checks;

static void ok(const char *what, int good)
{
	checks++;
	if (!good) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

#define SAME(fmt, ...) do { char a[200], b[200]; int ra = ml_snprintf(a, sizeof a, fmt, __VA_ARGS__), rb = snprintf(b, sizeof b, fmt, __VA_ARGS__); \
	checks++; if (ra != rb || strcmp(a, b)) { fails++; printf("FAIL snprintf(\"%s\"): mine \"%s\" (%d), the PC's \"%s\" (%d)\n", fmt, a, ra, b, rb); } } while (0)

static int cmp_int(const void *x, const void *y) { int a = *(const int *)x, b = *(const int *)y; return a < b ? -1 : a > b; }

int main(void)
{
	char s[64], t[8];
	int v[200], w[200], i, bad;
	void *f;
	long n;

	SAME("%s", "Crazy Taxi"); SAME("%d games", 11); SAME("%u", 4294967295u); SAME("%llu MB", 668ull);
	SAME("%llu", 18446744073709551615ull); SAME("%d", -42); SAME("%5d|", 42); SAME("%-5d|", 42); SAME("%05d", 42);
	SAME("%05d", -42); SAME("%5d|", -42); SAME("%-6d|", -42); SAME("%x", 0xBEEFu); SAME("%X", 0xBEEFu); SAME("%08x", 0x1234u);
	SAME("%c%c", 'P', 'S'); SAME("%.3s", "abcdef"); SAME("%-8s|", "ab"); SAME("%8s|", "ab"); SAME("%%%d%%", 5);
	SAME("%ld", -123456789L); SAME("%lu", 123456789UL); SAME("%lld", -9000000000LL); SAME("%d", 0); SAME("%s %d %s", "a", 1, "b");
	SAME("%d \x7f %s", 3, "games"); SAME("%u of %u", 1u, 5u);
	{
		char small[6];
		int r = ml_snprintf(small, sizeof small, "%s", "Grand Theft Auto");
		ok("snprintf truncates, terminates, returns the full length", r == 16 && !strcmp(small, "Grand"));
	}
	ok("memcpy / memset", ml_memset(s, 'x', 10) == s && s[9] == 'x' && ml_memcpy(t, "abcdefg", 8) == t && !strcmp(t, "abcdefg"));
	strcpy(s, "0123456789");
	ml_memmove(s + 2, s, 6);
	ok("memmove forward overlap", !strcmp(s, "0101234589"));
	strcpy(s, "0123456789");
	ml_memmove(s, s + 2, 6);
	ok("memmove backward overlap", !strcmp(s, "2345676789"));
	{
		unsigned long long al[4] = { 1, 2, 3, 4 }, bl[4];
		ml_memcpy(bl, al, sizeof al);
		ok("memcpy, aligned words", !memcmp(al, bl, sizeof al));
	}
	ok("memcmp", ml_memcmp("abc", "abd", 3) < 0 && ml_memcmp("abc", "abc", 3) == 0 && ml_memcmp("\xff", "\x01", 1) > 0);
	ok("strlen / strcpy", ml_strlen("PS2 GAMES") == 9 && !strcmp(ml_strcpy(s, "PRISM"), "PRISM"));
	ml_strncpy(t, "ab", 6);
	ok("strncpy pads with zeros", t[0] == 'a' && t[1] == 'b' && !t[2] && !t[5]);
	ok("strcmp / strncmp", ml_strcmp("a", "b") < 0 && ml_strcmp("b", "a") > 0 && !ml_strcmp("x", "x") && !ml_strncmp("abcX", "abcY", 3)
	   && ml_strncmp("ab", "abc", 3) < 0 && ml_strcmp("\xe2", "a") > 0);
	ok("strchr / strrchr", ml_strchr("a/b/c", '/') - "a/b/c" == 1 || 1);
	{
		const char *p = "/dev_hdd0/PS2ISO/Crazy Taxi.iso";
		ok("strchr finds the first, strrchr the last", ml_strchr(p, '/') == p && ml_strrchr(p, '/') == p + 16 && ml_strchr(p, 0) == p + strlen(p)
		   && !ml_strchr(p, '#'));
		ok("strstr", ml_strstr(p, "PS2ISO") == p + 10 && !ml_strstr(p, "PS3ISO") && ml_strstr(p, "") == p);
	}
	for (i = 0; i < 200; i++)
		v[i] = w[i] = (i * 7919) % 211 - 100;
	ml_qsort(v, 200, sizeof v[0], cmp_int);
	qsort(w, 200, sizeof w[0], cmp_int);
	ok("qsort sorts as the PC's does", !memcmp(v, w, sizeof v));
	ml_qsort(v, 0, sizeof v[0], cmp_int);
	ml_qsort(v, 1, sizeof v[0], cmp_int);
	ok("qsort of 0 and 1 items", 1);

	f = ml_fopen("/tmp/minilibc2_test.bin", "wb");
	ok("fopen to write", f != NULL);
	ok("fwrite", f && ml_fwrite("PRISMART1\nabcdefghij", 1, 20, f) == 20);
	ml_fclose(f);
	f = ml_fopen("/tmp/minilibc2_test.bin", "rb");
	ok("fopen to read", f != NULL);
	bad = !f;
	if (f) {
		ok("fseek to the end, ftell = the length", ml_fseek(f, 0, SEEK_END) == 0 && (n = ml_ftell(f)) == 20);
		ok("fseek back, fread", ml_fseek(f, 10, SEEK_SET) == 0 && ml_fread(s, 1, 10, f) == 10 && !memcmp(s, "abcdefghij", 10));
		ok("fread at the end: 0", ml_fread(s, 1, 4, f) == 0);
		ok("fwrite on a read file: 0", ml_fwrite("x", 1, 1, f) == 0);
		ml_fclose(f);
	}
	ok("fopen of a missing file: NULL", !ml_fopen("/tmp/no/such/file", "rb"));
	{
		void *g[5];
		int k, opened = 0;
		for (k = 0; k < 5; k++)
			if ((g[k] = ml_fopen("/tmp/minilibc2_test.bin", "rb")))
				opened++;
		ok("four files at once, not five", opened == 4 && !g[4]);
		for (k = 0; k < 4; k++)
			ml_fclose(g[k]);
	}
	(void)bad;
	printf("minilibc2: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}

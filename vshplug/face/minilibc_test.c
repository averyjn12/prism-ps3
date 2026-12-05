/* PC test of face/minilibc.c (compiled with its names prefixed ml_ by face/minilibc_test.sh, so the PC's own C
 * library is the reference): floorf / ceilf / fminf / fmaxf / sqrtf against libm over many values, atoi, strcspn,
 * strpbrk, sscanf on played.c's own format, fgets / fprintf through a file, the allocator (alignment, reuse, the
 * end of the block, calloc zeroes, heap_set forgets). Exit 1 on any failure. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

float ml_floorf(float), ml_ceilf(float), ml_fminf(float, float), ml_fmaxf(float, float), ml_sqrtf(float);
int ml_atoi(const char *);
size_t ml_strcspn(const char *, const char *);
char *ml_strpbrk(const char *, const char *);
int ml_sscanf(const char *, const char *, ...);
char *ml_fgets(char *, int, FILE *);
int ml_fprintf(FILE *, const char *, ...);
void *ml_malloc(size_t), *ml_calloc(size_t, size_t);
void ml_free(void *);
void face_heap_set(void *, size_t);
size_t face_heap_used(void);

static int fails, checks;

static void ok(const char *what, int good)
{
	checks++;
	if (!good) {
		fails++;
		printf("FAIL %s\n", what);
	}
}

int main(void)
{
	static unsigned char heap[1 << 16];
	float vals[] = { 0.0f, -0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.49f, -2.49f, 1234.75f, -1234.75f, 0.999f, -0.999f,
	                 8388607.5f, -8388607.5f, 1e9f, -1e9f, 719.5f, 1279.25f };
	unsigned i, p, c, bad;
	unsigned long long s, t;
	int at;
	char ln[200];
	FILE *f;
	void *a, *b, *d;

	for (i = 0, bad = 0; i < sizeof vals / sizeof vals[0]; i++)
		bad += ml_floorf(vals[i]) != floorf(vals[i]) || ml_ceilf(vals[i]) != ceilf(vals[i]);
	ok("floorf / ceilf equal libm's on 20 values incl. negatives and halves", !bad);
	ok("fminf / fmaxf", ml_fminf(1.0f, 2.0f) == 1.0f && ml_fmaxf(1.0f, 2.0f) == 2.0f && ml_fminf(-3.0f, 2.0f) == -3.0f
	   && ml_fmaxf(-3.0f, -2.0f) == -2.0f);
	for (i = 0, bad = 0; i < 100000; i++) {
		float x = (float)i * 0.37f + 1e-3f, r = ml_sqrtf(x), w = sqrtf(x);

		bad += fabsf(r - w) > 2e-6f * w + 1e-7f;
	}
	ok("sqrtf within 2 parts per million of libm's over 100000 values", !bad);
	ok("sqrtf(0) = 0", ml_sqrtf(0.0f) == 0.0f);
	ok("atoi", ml_atoi("  -42x") == -42 && ml_atoi("2048") == 2048 && ml_atoi("+7") == 7 && ml_atoi("x") == 0);
	ok("strcspn / strpbrk", ml_strcspn("Crazy Taxi\r\n", "\r\n") == 10 && ml_strcspn("abc", "") == 3
	   && ml_strpbrk("a\tb", "\t\r\n") && *ml_strpbrk("a\tb", "\t\r\n") == '\t' && !ml_strpbrk("abc", "\t"));
	{
		const char *line = "2\t5\t17\t1764200000\tCrazy Taxi (USA)\n", *fm = "%u\t%u\t%llu\t%llu\t%n";
		unsigned p2 = 0, c2 = 0;
		unsigned long long s2 = 0, t2 = 0;
		int at2 = 0, r1, r2;

		p = c = 0; s = t = 0; at = 0;
		r1 = ml_sscanf(line, fm, &p, &c, &s, &t, &at);
		r2 = sscanf(line, fm, &p2, &c2, &s2, &t2, &at2);	/* the PC's own, as the reference */
		ok("sscanf: played.c's line, the same as the PC's sscanf", r1 == r2 && r1 == 4 && p == p2 && c == c2 && s == s2
		   && t == t2 && at == at2 && at2 > 0);
	}
	ok("sscanf: a broken line stops early", ml_sscanf("2\tx\t17", "%u\t%u\t%llu", &p, &c, &s) == 1);
	f = tmpfile();
	ml_fprintf(f, "PRISMPLAYED1\n%u\t%s\n", 3u, "Spider-Man 3");
	rewind(f);
	ok("fgets line 1", ml_fgets(ln, sizeof ln, f) && !strcmp(ln, "PRISMPLAYED1\n"));
	ok("fgets line 2", ml_fgets(ln, sizeof ln, f) && !strcmp(ln, "3\tSpider-Man 3\n"));
	ok("fgets at the end", !ml_fgets(ln, sizeof ln, f));
	fclose(f);

	ok("malloc before any heap: NULL", ml_malloc(16) == NULL);
	face_heap_set(heap, sizeof heap);
	a = ml_malloc(100);
	b = ml_malloc(3000);
	ok("malloc: 16-byte aligned, apart", a && b && !((size_t)a & 15) && !((size_t)b & 15) && (unsigned char *)b >= (unsigned char *)a + 100);
	memset(a, 0xAB, 100);
	ml_free(a);
	d = ml_malloc(90);
	ok("free then malloc reuses the block", d == a);
	ok("malloc past the end: NULL", ml_malloc(sizeof heap) == NULL);
	d = ml_calloc(50, 20);
	for (i = 0, bad = 0; d && i < 1000; i++)
		bad += ((unsigned char *)d)[i] != 0;
	ok("calloc zeroes", d && !bad);
	face_heap_set(NULL, 0);
	ok("heap forgotten: malloc NULL, nothing used", ml_malloc(1) == NULL && face_heap_used() == 0);

	printf("minilibc: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}

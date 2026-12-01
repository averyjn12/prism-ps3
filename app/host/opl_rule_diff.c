/* 0.87: Prism's port of OPL's listing rule (src/opl_core.c opl_name_format, opl_cnf_boot2) against THE FORK'S OWN CODE,
 * compiled unchanged on the PC: supportbase.c isValidIsoName + GetStartupExecName and ps2cnf.c, extracted from
 * ~/opl_prism by host/opl_rule_diff.sh. A pass here says the port reads names and SYSTEM.CNF files as OPL does; it does
 * not say what OPL does with them on the console.
 *   opl_rule_diff <tmpdir> [n_random]     exit 0 = no difference, 1 = a difference, 2 = broken */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "opl_core.h"

/* the fork's, from opl_rule_diff.sh */
int isValidIsoName(char *name, int *pNameLen);
int fork_GetStartupExecName(const char *path, char *filename, int maxlength);
#define ISO_GAME_NAME_MAX 160
#define GAME_STARTUP_MAX 12

static const char *dir;
static long n_cases, n_diff, n_crash;

/* the fork's verdict on one SYSTEM.CNF: 1 listed, 0 skipped, 2 it crashed (a NULL pointer: "BOOT2X ...") */
static int fork_cnf(const char *b, int n)
{
	char path[512], out[GAME_STARTUP_MAX];
	pid_t p;
	int st;
	FILE *f;

	snprintf(path, sizeof path, "%s/SYSTEM.CNF", dir);
	f = fopen(path, "wb");
	if (!f || (n && fwrite(b, 1, (size_t)n, f) != (size_t)n))
		exit(2);
	fclose(f);
	p = fork();
	if (p == 0)
		_exit(fork_GetStartupExecName(path, out, GAME_STARTUP_MAX - 1) == 0 ? 1 : 0);
	if (p < 0 || waitpid(p, &st, 0) != p)
		exit(2);
	return WIFEXITED(st) ? WEXITSTATUS(st) : 2;
}

static void show(const char *b, int n)
{
	int i;

	for (i = 0; i < n && i < 120; i++)
		printf((unsigned char)b[i] >= 0x20 && (unsigned char)b[i] < 0x7F ? "%c" : "\\x%02x", (unsigned char)b[i]);
	printf("\n");
}

static void one_cnf(const char *b, int n)
{
	int f = fork_cnf(b, n), m = opl_cnf_boot2(b, n);

	n_cases++;
	if (f == 2)
	{
		n_crash++;
		if (m)
		{
			n_diff++;
			printf("DIFF cnf: the fork crashes, Prism counts it listed: ");
			show(b, n);
		}
		return;
	}
	if (f != m)
	{
		n_diff++;
		if (n_diff <= 20)
		{
			printf("DIFF cnf: fork %d, Prism %d: ", f, m);
			show(b, n);
		}
	}
}

static void one_name(const char *nm)
{
	char c[400];
	int len = 0, f, m;

	snprintf(c, sizeof c, "%s", nm);
	f = isValidIsoName(c, &len);
	if (f > 0 && len > ISO_GAME_NAME_MAX)
		f = 0;	/* scanForISO: "format <= 0 || NameLen > ISO_GAME_NAME_MAX" skips it */
	m = opl_name_format(nm);
	n_cases++;
	if (f != m)
	{
		n_diff++;
		if (n_diff <= 20)
			printf("DIFF name: fork %d, Prism %d: \"%s\"\n", f, m, nm);
	}
}

static unsigned rng = 12345;
static unsigned rnd(unsigned n)
{
	rng = rng * 1103515245u + 12345u;
	return (rng >> 8) % n;
}

int main(int argc, char **argv)
{
	static const char *const tok[] = {
		"BOOT2", "BOOT2", "BOOT2", "BOOT", "boot2", "BOOT2X", "XBOOT2", "BOO", " ", " ", "\t", "\r\n", "\n", "\r", "\v", "=", "=", " = ",
		"cdrom0:", "cdrom0:", "cdrom:", "host:", ":", "\\", "\\", "/", ";1", ";", "SLUS_209.46", "SCES_500.51", "X", "a b", "VER = 1.00",
		"VMODE = NTSC", "\x01", "\xe9", "\x7f", "\0", "BOOT2 = cdrom0:\\SLUS_209.46;1\r\n", "BOOT = cdrom:\\SLUS_005.94;1\r\n",
	};
	static const char *const ntok[] = {
		"SLUS", "_", ".", "209", "46", "Game", " ", "a", ".iso", ".ISO", ".Iso", ".zso", ".ZSO", ".bin", ".BIN", ".bIn", ".cso", ".img",
		".0", ".1", "SLUS_209.46.", "(USA)", "x", "..", "-",
	};
	const int nt = (int)(sizeof tok / sizeof tok[0]), nn = (int)(sizeof ntok / sizeof ntok[0]);
	long i, nrand = argc > 2 ? atol(argv[2]) : 20000;
	char b[1200], nm[400];

	if (argc < 2)
		return 2;
	dir = argv[1];
	/* SYSTEM.CNF: random token strings, then lengths around OPL's 1023-byte read */
	for (i = 0; i < nrand; i++)
	{
		int n = 0, k = 1 + (int)rnd(10), j;

		for (j = 0; j < k; j++)
		{
			const char *t = tok[rnd((unsigned)nt)];
			int l = t[0] ? (int)strlen(t) : 1;	/* "\0" is one NUL byte */

			if (n + l >= (int)sizeof b)
				break;
			memcpy(b + n, t, (size_t)l);
			n += l;
		}
		one_cnf(b, n);
	}
	for (i = 1000; i <= 1050; i++)
	{
		memset(b, ' ', sizeof b);
		memcpy(b + i - 25, "BOOT2 = cdrom0:\\SLUS_209.46;1", 29);
		one_cnf(b, (int)(i + 10 < (long)sizeof b ? i + 10 : (long)sizeof b));
	}
	/* names: random token strings, and every length 1..200 around the 160-character limit */
	for (i = 0; i < nrand; i++)
	{
		int n = 0, k = 1 + (int)rnd(8), j;

		for (j = 0; j < k; j++)
		{
			const char *t = ntok[rnd((unsigned)nn)];
			int l = (int)strlen(t);

			if (n + l >= 300)
				break;
			memcpy(nm + n, t, (size_t)l);
			n += l;
		}
		nm[n] = 0;
		if (n >= 4)	/* the fork reads name[size - 4] unchecked: shorter names are not a defined input */
			one_name(nm);
	}
	for (i = 4; i <= 200; i++)
	{
		memset(nm, 'a', sizeof nm);
		strcpy(nm + i - 4, ".iso");
		one_name(nm);
		memcpy(nm, "SLUS_209.46.", 12);
		if (i >= 16)
			one_name(nm);
	}
	printf("opl_rule_diff: %ld cases (%ld the fork crashes on), %ld different\n", n_cases, n_crash, n_diff);
	return n_diff != 0;
}

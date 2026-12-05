/* The app files' writable data back to its load-time state when a face closes (PLAN_APP_LOOK.md phase 3).
 *
 * The app's files keep pointers into the memory the face borrowed (screens.c's backdrop cache, art.c's file and
 * covers, titles.c's text, the shim's canvas, the C library's heap and FILEs). That memory is given back when the face
 * closes, and the next face borrows anew (maybe elsewhere: mod25 got 22000000, mod26 22c00000). Left as they are, those
 * pointers would make the next face write into memory the XMB owns again. src/mod27.ld groups the .data and .bss of
 * exactly those files between symbols; face_reset_save() copies the .data once, at module start (after the loader has
 * relocated it); face_reset_restore() puts it back and zeroes the .bss. This file is NOT in the group: its copy stays.
 * Nothing of the app's may be in use (no file open, no drawing) when it runs.
 *
 * 8 bytes at a time: src/mod27.ld starts and ends both ranges on multiples of 8 (face_reset_save refuses otherwise).
 * (The stand-in runs the restore at every close: 577 KB of bss a byte at a time was 2.4 million instructions.) */
#include "face_reset.h"

typedef unsigned long long u64_t;

extern u64_t __face_app_data_start[], __face_app_data_end[], __face_app_bss_start[], __face_app_bss_end[];

static u64_t saved[FACE_DATA_MAX / 8];
static unsigned long saved_words;
static int saved_ok;

static int aligned(const void *p) { return ((unsigned long)p & 7) == 0; }

long face_reset_save(void)
{
	unsigned long n = (unsigned long)((char *)__face_app_data_end - (char *)__face_app_data_start), i;

	if (n > FACE_DATA_MAX || !aligned(__face_app_data_start) || !aligned(__face_app_data_end)
	    || !aligned(__face_app_bss_start) || !aligned(__face_app_bss_end))
		return -1;
	saved_words = n / 8;
	for (i = 0; i < saved_words; i++)
		saved[i] = __face_app_data_start[i];
	saved_ok = 1;
	return (long)n;
}

unsigned long face_reset_bss_len(void)
{
	return (unsigned long)((char *)__face_app_bss_end - (char *)__face_app_bss_start);
}

int face_reset_restore(void)
{
	u64_t *p;
	unsigned long i;

	if (!saved_ok)
		return -1;
	for (i = 0; i < saved_words; i++)
		__face_app_data_start[i] = saved[i];
	for (p = __face_app_bss_start; p < __face_app_bss_end; p++)
		*p = 0;
	return 0;
}

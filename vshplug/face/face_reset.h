#ifndef PRISM_FACE_RESET_H
#define PRISM_FACE_RESET_H
#define FACE_DATA_MAX	(16u << 10)	/* room for the app files' .data (mod27's build: 240 bytes; bss 561 KB) */

long face_reset_save(void);		/* at module start: the bytes copied, or -1 (too big, or a range not on 8 bytes: then
					   no face may open) */
int face_reset_restore(void);		/* when a face closes: 0, or -1 (never saved) */
unsigned long face_reset_bss_len(void);	/* for the log */
#endif

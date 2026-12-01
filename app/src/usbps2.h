/* 0.87: PS2 games on a USB drive (Bananafuzzbuddy 11-30: "there is no way to copy ps2 games from a flash drive to the console
 * because there is no way to access the flash drive cuase games on the flash drive dont show").
 * Up to 0.86.1 Prism listed <drive>/PS2ISO only, and only on a drive GameOS mounts (FAT32). A drive made for OPL keeps
 * its games in DVD and CD, and is often exFAT, which GameOS does not mount. Now all three folders, on both:
 *   FAT32  through GameOS (games.c scan_fs_ps2), as before for PS2ISO;
 *   exFAT  through Prism's own readers (games.c scan_ps3_cards: exfat_w.c lists, lr_fs.c reads).
 * Kept there, not played there (main.c start); copied to the hard disk (rip.c, read back against the drive) or
 * deleted (manage.c). Plain C with no console calls: host/usbps2_test.c runs this file on the PC. */
#ifndef PRISM_APP_USBPS2_H
#define PRISM_APP_USBPS2_H
#include <stdint.h>

#define USBPS2_NDIRS	3
extern const char *const usbps2_dirs[USBPS2_NDIRS];	/* "PS2ISO", "DVD", "CD": one level, under the drive's root */

/* 1 = a file Prism lists as a PS2 game: a file (not a folder), not hidden ('.'), not empty, ".iso" or ".bin" in any
 * case (what scan_fs_ps2 has always listed). .zso and split OPL "ul." sets are not: webMAN cannot mount them. */
int usbps2_name_ok(const char *name, uint64_t size, int is_dir);

/* "/dev_usb00<port>/<dir>/<name>" into out. 0, or -1 (port not 0..7, dir not one of usbps2_dirs, the name has a '/',
 * or out is too small: never a cut path, which would name another file or none). */
int usbps2_make_path(char *out, int n, int port, const char *dir, const char *name);

/* 1 = path is exactly "/dev_usb00N/<one of usbps2_dirs, any case>/<one name>" (N 0..7, the name not empty, no '/').
 * What manage.c deletes and rip.c copies on a USB drive: nothing outside these folders. */
int usbps2_path_ok(const char *path);

/* For such a path: "/<dir>/<name>", its place on the drive (lr_fs_open_exfat takes it); NULL for any other path. */
const char *usbps2_rel(const char *path);

/* For such a path: the folder (as written in the path) into out and 0; -1 for any other path or too small out. */
int usbps2_dir_of(const char *path, char *out, int n);

/* For such a path: the file's name (after the last '/'); NULL for any other path. */
const char *usbps2_name_of(const char *path);

/* The disc kind a folder implies when the image cannot be read: 1 (CD) for "CD", else 0 (DVD). OPL's own rule. */
int usbps2_kind_guess(const char *dir);

/* One name from a listing of <dir> on USB port `port`: 0 = list it, its path in out (usbps2_name_ok, then
 * usbps2_make_path); -1 = not a game Prism lists, or a path that would not fit. games.c's exFAT listing and the PC
 * test both decide through this. */
int usbps2_take(int port, const char *dir, const char *name, uint64_t size, int is_dir, char *out, int n);

#endif

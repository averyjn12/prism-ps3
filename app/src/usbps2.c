/* 0.87: PS2 games on a USB drive: the folders, the names and the paths (usbps2.h). No console calls. */
#include <stdio.h>
#include <string.h>
#include "usbps2.h"

const char *const usbps2_dirs[USBPS2_NDIRS] = { "PS2ISO", "DVD", "CD" };

static int lower(int c)
{
	return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int ends_ci(const char *s, const char *e)
{
	size_t n = strlen(s), m = strlen(e), i;

	if (m > n)
		return 0;
	for (i = 0; i < m; i++)
		if (lower((unsigned char)s[n - m + i]) != lower((unsigned char)e[i]))
			return 0;
	return 1;
}

/* the folder index of the first len bytes of d (any case), or -1 */
static int dir_index(const char *d, size_t len)
{
	int i;

	for (i = 0; i < USBPS2_NDIRS; i++)
	{
		size_t k, m = strlen(usbps2_dirs[i]);

		if (m != len)
			continue;
		for (k = 0; k < m && lower((unsigned char)d[k]) == lower((unsigned char)usbps2_dirs[i][k]); k++)
			;
		if (k == m)
			return i;
	}
	return -1;
}

int usbps2_name_ok(const char *name, uint64_t size, int is_dir)
{
	if (!name || is_dir || !size || !name[0] || name[0] == '.' || strchr(name, '/'))
		return 0;
	return ends_ci(name, ".iso") || ends_ci(name, ".bin");
}

int usbps2_make_path(char *out, int n, int port, const char *dir, const char *name)
{
	int r;

	if (!out || n <= 0)
		return -1;
	out[0] = 0;
	if (port < 0 || port > 7 || !dir || !name || !name[0] || strchr(name, '/') || dir_index(dir, strlen(dir)) < 0)
		return -1;
	r = snprintf(out, (size_t)n, "/dev_usb00%d/%s/%s", port, dir, name);
	if (r < 0 || r >= n)
	{
		out[0] = 0;
		return -1;
	}
	return 0;
}

/* "/dev_usb00N/" then a folder then '/' then one name: the offset of the folder's '/' (11), with *dlen its length and
 * *name the name; 0 = not such a path */
static int split(const char *path, size_t *dlen, const char **name)
{
	const char *d, *s;

	if (!path || strncmp(path, "/dev_usb00", 10) || path[10] < '0' || path[10] > '7' || path[11] != '/')
		return 0;
	d = path + 12;
	s = strchr(d, '/');
	if (!s || s == d || !s[1] || strchr(s + 1, '/') || dir_index(d, (size_t)(s - d)) < 0)
		return 0;
	*dlen = (size_t)(s - d);
	*name = s + 1;
	return 11;
}

int usbps2_path_ok(const char *path)
{
	size_t dl;
	const char *nm;

	return split(path, &dl, &nm) != 0;
}

const char *usbps2_rel(const char *path)
{
	size_t dl;
	const char *nm;
	int at = split(path, &dl, &nm);

	return at ? path + at : NULL;
}

int usbps2_dir_of(const char *path, char *out, int n)
{
	size_t dl;
	const char *nm;

	if (!out || n <= 0)
		return -1;
	out[0] = 0;
	if (!split(path, &dl, &nm) || dl + 1 > (size_t)n)
		return -1;
	memcpy(out, path + 12, dl);
	out[dl] = 0;
	return 0;
}

const char *usbps2_name_of(const char *path)
{
	size_t dl;
	const char *nm;

	return split(path, &dl, &nm) ? nm : NULL;
}

int usbps2_kind_guess(const char *dir)
{
	return dir && dir_index(dir, strlen(dir)) == 2 ? 1 : 0;
}

int usbps2_take(int port, const char *dir, const char *name, uint64_t size, int is_dir, char *out, int n)
{
	if (out && n > 0)
		out[0] = 0;
	if (!usbps2_name_ok(name, size, is_dir))
		return -1;
	return usbps2_make_path(out, n, port, dir, name);
}

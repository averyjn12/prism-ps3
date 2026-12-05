/* The XMB bar in the Prism face (mod28). Bananafuzzbuddy, 2026-11-27: "I drew a red box of where the original ps3 xmb icons should
 * go and you should be able to select them if need be and if you press cross on one it opens it up and you can scroll
 * in the box in red horizontly to select whatever it is in that selection. That way you still have full access to the
 * xmb, but it's just within our xmb". The red box: the header right of "PRISM", above the rainbow line (HOME only).
 *
 *   the pack    re/tools/xmb_bar_pack.py's xmb_bar.bin, read into the face's heap at every face (the heap goes back
 *               to load time when a face closes): categories, their fixed items, 48 x 48 icons (the app's tex_t RGBA).
 *   the pad     Up on a quiet HOME (screens.c ui_home_quiet) enters the bar; Left / Right move; Cross on a category
 *               shows its items in the same strip (one with none opens the XMB column itself); Cross on an item
 *               opens it; Circle steps back; Down returns to the tiles. While the bar has the focus the app hears
 *               nothing.
 *   opening     face_bar_pad says FACE_BAR_OPEN; the module (src/mod28.c) closes the face and has the XMB go there
 *               (face_bar_chosen: category, segment, item key).
 *
 * mod33 (2026-11-29, lr/re_notes/xmb_bar_dynamic_2026-11-29.md section 5; Bananafuzzbuddy: "Do #2"): the XMB's dynamic Game items.
 *   PXB2        face_bar_load2 reads re/tools/xmb_bar_pack.py v2's pack (its docstring has the layout; read_pxb2 there the
 *               bounds this loader keeps, and more: every string field ends inside its field). An icon directory {w, h,
 *               offset}: 48 x 48 (Sony's) and 88 x 48 (an app's ICON0). Items of 180 bytes, with a kind and an arg:
 *               0 a fixed item (seg = the ROOT ROW's key now; PXB1 held the row's view id), 1 a folder in a file of its
 *               own (webMAN Games), 2 an installed app (arg = its folder under /dev_hdd0/game). face_bar_load keeps
 *               reading PXB1 only, as mod28-mod32 do: an old module never sees the new kinds.
 *   HIDDEN      at load, a kind 2 item whose /dev_hdd0/game/<arg>/USRDIR/EBOOT.BIN does not open (or whose arg is not a
 *               plain folder name) is not shown: each category keeps a list of its shown items; the pack is unchanged.
 *   WIDE        an icon keeps its aspect at the strip's height; the strip's step follows each item's width.
 *   face_bar_chosen2 adds the kind and the arg; face_bar_chosen stays for the old callers. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui.h"
#include "look.h"
#include "screens.h"
#include "face_bar.h"

#define CAT_REC		76		/* key[16] title[48] first n icon */
#define ITEM_REC	160		/* key[48] title[64] view[40] cat icon (11-28: was 164, every item after the first read 4 bytes off) */
#define ITEM_REC2	180		/* PXB2: key[48] title[64] seg[40] cat icon kind arg[16] */
#define MAX_CATS	16
#define MAX_ITEMS	128
#define MAX_ICONS	128
#define ICON_MAX	256		/* PXB2: an icon's side at most */

static unsigned char *pack;
static int n_cat, n_item, icon_w, icon_h, n_icon, item_size, version;
static const unsigned char *cat_rec, *item_rec;
static tex_t icons[MAX_ICONS];
static int shown[MAX_ITEMS], shown_first[MAX_CATS], shown_n[MAX_CATS];	/* mod33: each category's items that are shown */
static int focus;			/* 0 the app, 1 the categories, 2 a category's items */
static int cat_sel, item_sel;		/* item_sel: among the category's SHOWN items */
static float item_pos;			/* the strip's scroll, eased toward item_sel (logical x, mod33; was in items) */

static unsigned be32(const unsigned char *p)
{
	return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}

static unsigned be16(const unsigned char *p)
{
	return (unsigned)p[0] << 8 | p[1];
}

static const char *cat_key(int c) { return (const char *)cat_rec + c * CAT_REC; }
static const char *cat_title(int c) { return (const char *)cat_rec + c * CAT_REC + 16; }
static int cat_first(int c) { return (int)be32(cat_rec + c * CAT_REC + 64); }
static int cat_n(int c) { return (int)be32(cat_rec + c * CAT_REC + 68); }
static unsigned cat_icon(int c) { return be32(cat_rec + c * CAT_REC + 72); }
static const char *item_key(int i) { return (const char *)item_rec + i * item_size; }
static const char *item_title(int i) { return (const char *)item_rec + i * item_size + 48; }
static const char *item_view(int i) { return (const char *)item_rec + i * item_size + 112; }	/* PXB2: the root row's key */
static unsigned item_cat(int i) { return be32(item_rec + i * item_size + 152); }
static unsigned item_icon(int i) { return be32(item_rec + i * item_size + 156); }
static int item_kind(int i) { return version == 2 ? (int)be32(item_rec + i * item_size + 160) : FACE_BAR_FIXED; }
static const char *item_arg(int i) { return version == 2 ? (const char *)item_rec + i * item_size + 164 : ""; }

/* the shown item k of category c (its index in the pack) */
static int cat_item(int c, int k) { return shown[shown_first[c] + k]; }

static int forget(int r)
{
	pack = NULL;
	n_cat = n_item = n_icon = 0;
	return r;
}

/* the whole file into the heap: its length, or a face_bar.h error */
static long read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	long len;

	pack = NULL;
	n_cat = n_item = n_icon = 0;
	focus = 0;
	if (!f)
		return -1;
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (len < 20)
	{
		fclose(f);
		return -2;
	}
	pack = (unsigned char *)malloc((size_t)len);
	if (!pack)
	{
		fclose(f);
		return -3;
	}
	if (fread(pack, 1, (size_t)len, f) != (size_t)len)
	{
		fclose(f);
		pack = NULL;
		return -4;
	}
	fclose(f);
	return len;
}

/* a string field of n bytes ends inside itself */
static int ends(const unsigned char *p, int n)
{
	int k;

	for (k = 0; k < n; k++)		/* (no memchr in the face's C library) */
		if (!p[k])
			return 1;
	return 0;
}

/* mod33: an app's folder name: 1..15 letters, digits or '_' (nothing that could leave /dev_hdd0/game) */
static int plain_id(const char *s)
{
	int k;

	for (k = 0; s[k]; k++)
		if (k >= 15 || !((s[k] >= 'A' && s[k] <= 'Z') || (s[k] >= 'a' && s[k] <= 'z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '_'))
			return 0;
	return k > 0;
}

/* mod33: is /dev_hdd0/game/<id>/USRDIR/EBOOT.BIN there (one open and close)? */
static int app_there(const char *id)
{
	char p[64];
	FILE *f;

	if (!plain_id(id))
		return 0;
	snprintf(p, sizeof p, "/dev_hdd0/game/%s/USRDIR/EBOOT.BIN", id);
	f = fopen(p, "rb");
	if (!f)
		return 0;
	fclose(f);
	return 1;
}

/* the categories' ranges, the items' fields, and the shown lists (both versions) */
static int finish(void)
{
	int c, k, n = 0;

	for (c = 0; c < n_cat; c++)
	{
		if (cat_first(c) < 0 || cat_n(c) < 0 || cat_first(c) + cat_n(c) > n_item || !ends(cat_rec + c * CAT_REC, 16)
		    || !ends(cat_rec + c * CAT_REC + 16, 48))
			return forget(-2);
		if (version == 2 && cat_icon(c) != 0xFFFFFFFFu && cat_icon(c) >= (unsigned)n_icon)
			return forget(-2);
	}
	for (k = 0; k < n_item; k++)
	{
		const unsigned char *r = item_rec + k * item_size;

		if (!ends(r, 48) || !ends(r + 48, 64) || !ends(r + 112, 40))
			return forget(-2);
		if (version == 2 && (item_cat(k) >= (unsigned)n_cat || (item_icon(k) != 0xFFFFFFFFu && item_icon(k) >= (unsigned)n_icon)
		                     || item_kind(k) < FACE_BAR_FIXED || item_kind(k) > FACE_BAR_APP || !ends(r + 164, 16)))
			return forget(-2);
	}
	for (c = 0; c < n_cat; c++)
	{
		shown_first[c] = n;
		for (k = cat_first(c); k < cat_first(c) + cat_n(c); k++)
			if (item_kind(k) != FACE_BAR_APP || app_there(item_arg(k)))
				shown[n++] = k;
		shown_n[c] = n - shown_first[c];
	}
	cat_sel = 6 < n_cat ? 6 : 0;		/* Game, as the XMB starts */
	item_sel = 0;
	item_pos = 0.0f;
	return n_cat;
}

int face_bar_load(const char *path)
{
	long len = read_file(path);
	int k;

	if (len < 0)
		return (int)len;
	if (memcmp(pack, "PXB1", 4))
		return forget(-2);
	version = 1;
	item_size = ITEM_REC;
	n_cat = (int)be32(pack + 4);
	n_item = (int)be32(pack + 8);
	icon_w = (int)be32(pack + 12);
	icon_h = (int)be32(pack + 16);
	if (n_cat <= 0 || n_cat > MAX_CATS || n_item < 0 || n_item > MAX_ITEMS || icon_w <= 0 || icon_w > 128 || icon_h != icon_w)
		return forget(-2);
	/* 11-28 (the stand-in's world Z): a file cut inside its records (an upload that stopped) was read past its end as
	   items and icons; its records must all be there */
	if (len < 20 + (long)n_cat * CAT_REC + (long)n_item * ITEM_REC)
		return forget(-4);
	cat_rec = pack + 20;
	item_rec = cat_rec + n_cat * CAT_REC;
	{
		const unsigned char *px = item_rec + n_item * ITEM_REC;
		long room = len - (long)(px - pack);

		n_icon = (int)(room / (icon_w * icon_h * 4));
		if (n_icon > MAX_ICONS)
			n_icon = MAX_ICONS;
		for (k = 0; k < n_icon; k++)
		{
			icons[k].w = icon_w;
			icons[k].h = icon_h;
			icons[k].px = px + (long)k * icon_w * icon_h * 4;
		}
	}
	return finish();
}

int face_bar_load2(const char *path)
{
	long len = read_file(path), dir_end;
	int k;

	if (len < 0)
		return (int)len;
	if (memcmp(pack, "PXB2", 4))
		return forget(-2);
	version = 2;
	item_size = ITEM_REC2;
	n_cat = (int)be32(pack + 4);
	n_item = (int)be32(pack + 8);
	n_icon = (int)be32(pack + 12);
	if (n_cat <= 0 || n_cat > MAX_CATS || n_item < 0 || n_item > MAX_ITEMS || n_icon < 0 || n_icon > MAX_ICONS)
		return forget(-2);
	dir_end = 20 + (long)n_icon * 8;
	if (len < dir_end + (long)n_cat * CAT_REC + (long)n_item * ITEM_REC2)
		return forget(-4);		/* cut inside its directory or records */
	for (k = 0; k < n_icon; k++)
	{
		const unsigned char *d = pack + 20 + k * 8;
		unsigned w = be16(d), h = be16(d + 2), off = be32(d + 4);

		if (w == 0 || h == 0 || w > ICON_MAX || h > ICON_MAX)
			return forget(-2);
		/* the icon's pixels inside the file (the stand-in's cut directory: an offset past the end); offsets as unsigned,
		   so that no sum wraps: off <= len and the pixels no more than what is left after it */
		if ((unsigned long)off > (unsigned long)len || (unsigned long)w * h * 4 > (unsigned long)len - off)
			return forget(-4);
		icons[k].w = (int)w;
		icons[k].h = (int)h;
		icons[k].px = pack + off;
	}
	cat_rec = pack + dir_end;
	item_rec = cat_rec + n_cat * CAT_REC;
	return finish();
}

int face_bar_focus(void)
{
	return focus;
}

int face_bar_pad(unsigned pressed)
{
	if (!n_cat)
		return FACE_BAR_NOT_MINE;
	if (!focus)
	{
		if ((pressed & PAD_UP) && ui_home_quiet())
		{
			focus = 1;
			return FACE_BAR_USED;
		}
		return FACE_BAR_NOT_MINE;
	}
	if (screen != SCR_HOME)
	{
		focus = 0;
		return FACE_BAR_NOT_MINE;
	}
	if (focus == 1)
	{
		if (pressed & PAD_LEFT)
			cat_sel = cat_sel ? cat_sel - 1 : n_cat - 1;
		else if (pressed & PAD_RIGHT)
			cat_sel = cat_sel < n_cat - 1 ? cat_sel + 1 : 0;
		else if (pressed & (PAD_DOWN | PAD_CIRCLE))
			focus = 0;
		else if (pressed & PAD_CROSS)
		{
			if (!shown_n[cat_sel])
				return FACE_BAR_OPEN;		/* a column of the XMB's own lists: open the column */
			focus = 2;
			item_sel = 0;
			item_pos = 0.0f;
		}
		return FACE_BAR_USED;
	}
	if (pressed & PAD_LEFT)
	{
		if (item_sel > 0)
			item_sel--;
	}
	else if (pressed & PAD_RIGHT)
	{
		if (item_sel < shown_n[cat_sel] - 1)
			item_sel++;
	}
	else if (pressed & (PAD_CIRCLE | PAD_UP))
		focus = 1;
	else if (pressed & PAD_DOWN)
		focus = 0;
	else if (pressed & PAD_CROSS)
		return FACE_BAR_OPEN;
	return FACE_BAR_USED;
}

void face_bar_chosen2(int *kind, const char **cat, const char **seg, const char **key, const char **arg)
{
	*kind = FACE_BAR_FIXED;
	*cat = n_cat ? cat_key(cat_sel) : "";
	*seg = *key = *arg = "";
	if (n_cat && focus == 2 && item_sel < shown_n[cat_sel])
	{
		int i = cat_item(cat_sel, item_sel);

		*kind = item_kind(i);
		*seg = item_view(i);
		*key = item_key(i);
		*arg = item_arg(i);
	}
}

void face_bar_chosen(const char **cat, const char **seg, const char **key)
{
	int kind;
	const char *arg;

	face_bar_chosen2(&kind, cat, seg, key, &arg);
}

/* an icon's width for a height s: its own aspect (a square for none) */
static float icon_wide(unsigned ic, float s)
{
	return ic < (unsigned)n_icon ? s * (float)icons[ic].w / (float)icons[ic].h : s;
}

static void icon_at(unsigned ic, float cx, float cy, float s, int alpha)
{
	float hw = icon_wide(ic, s) / 2;

	if (ic < (unsigned)n_icon)
		sprite_tex(&icons[ic], cx - hw, cy - s / 2, 0.0f, 0.0f, cx + hw, cy + s / 2, (float)icons[ic].w, (float)icons[ic].h,
			RGBA(0x80, 0x80, 0x80, alpha));
	else
		frame_rect(cx - hw, cy - s / 2, cx + hw, cy + s / 2, 1.0f, RGBA(0x8D, 0x96, 0xBD, alpha));
}

/* mod33: the strip's step for an item: its icon's width at the strip's height, and the gap (52 for a square, as before) */
static float item_step(unsigned ic)
{
	return icon_wide(ic, 30.0f) + 22.0f;
}

/* the red box: from after "PRISM" to the right edge, above the rainbow line (y 62) */
void face_bar_draw(void)
{
	const float x0 = (float)(LEFT + text_w(F_BOLD, "PRISM", 6) + 24), x1 = (float)RIGHT, cy = 30.0f;
	const float span = x1 - x0;
	char ln[80];
	int c, k;

	if (!n_cat || screen != SCR_HOME)
		return;
	if (focus < 2)
	{
		/* the categories, spread over the box; the chosen one larger, with its name under it when the bar has focus */
		const float step = span / (float)n_cat;

		for (c = 0; c < n_cat; c++)
		{
			const float cx = x0 + step * (c + 0.5f);
			const int on = c == cat_sel;

			if (focus && on)
			{
				icon_at(cat_icon(c), cx, cy - 4.0f, 30.0f, 0x80);
				fit(ln, sizeof ln, F_SMALL, cat_title(c), (int)(step * 3));
				text_centre(F_SMALL, (int)cx, 46, 0, INK, ln);
			}
			else
				icon_at(cat_icon(c), cx, cy - 4.0f, 20.0f, focus ? 0x50 : 0x30);
		}
		return;
	}
	/* a category's items in the same strip, scrolling: its icon first, then the items, the chosen one larger. mod33: each
	   item takes its own width (an app's icon is 88 x 48); the strip scrolls so that the chosen one is in the middle once
	   it is past the middle */
	{
		const int n = shown_n[cat_sel];
		const float lead = 40.0f, view0 = x0 + lead, half = (x1 - view0) / 2;
		float at = 0.0f, want;

		for (k = 0; k < item_sel; k++)
			at += item_step(item_icon(cat_item(cat_sel, k)));
		want = at + item_step(item_icon(cat_item(cat_sel, item_sel))) / 2 - half;
		item_pos += ((want > 0.0f ? want : 0.0f) - item_pos) * 0.35f;
		icon_at(cat_icon(cat_sel), x0 + 12.0f, cy - 4.0f, 20.0f, 0x60);
		line(x0 + 28.0f, 14.0f, x0 + 28.0f, 46.0f, RGBA(0x4A, 0x54, 0x82, 0x80));
		scissor(view0 - 4.0f, x1 + 2.0f, 0.0f, 60.0f);
		at = 0.0f;
		for (k = 0; k < n; k++)
		{
			const int i = cat_item(cat_sel, k), on = k == item_sel;
			const float step = item_step(item_icon(i)), cx = view0 - item_pos + at + step / 2;

			at += step;
			if (cx < view0 - step || cx > x1 + step)
				continue;
			icon_at(item_icon(i), cx, cy - 4.0f, on ? 30.0f : 22.0f, on ? 0x80 : 0x50);
		}
		scissor_reset();
		fit(ln, sizeof ln, F_SMALL, item_title(cat_item(cat_sel, item_sel)), (int)(x1 - view0));
		text_centre(F_SMALL, (int)(view0 + (x1 - view0) / 2), 46, 0, INK, ln);
	}
}

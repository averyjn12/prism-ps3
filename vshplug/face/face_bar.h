/* face_bar.c: the XMB's own categories and items in the header of the Prism app's HOME (mod28; Bananafuzzbuddy 11-27, the red
 * box; lr/re_notes/xmb_bar_plan_2026-11-27.md). Speaks the APP's pad bits (screens.h PAD_*), as face_app_pad. */
#ifndef FACE_BAR_H
#define FACE_BAR_H

enum { FACE_BAR_NOT_MINE = 0, FACE_BAR_USED, FACE_BAR_OPEN };	/* face_bar_pad */
/* mod33: an item's kind (the PXB2 pack; a PXB1 item is FIXED) */
enum { FACE_BAR_FIXED = 0, FACE_BAR_FOLDER = 1, FACE_BAR_APP = 2 };

/* the pack (re/tools/xmb_bar_pack.py, PRIVATE: the console's own icons and strings) into the face's heap: its
 * categories, or a negative number (no file: -1, not a pack: -2, no memory: -3, short: -4). PXB1 only (mod28 .. mod32,
 * and mod33's fall-back): an old module never sees PXB2's kinds */
int face_bar_load(const char *path);
/* mod33: the same for a PXB2 pack (re/tools/xmb_bar_pack.py v2): its items of three kinds, icons of their own sizes;
 * an app (FACE_BAR_APP) whose /dev_hdd0/game/<arg>/USRDIR/EBOOT.BIN does not open is not shown */
int face_bar_load2(const char *path);
/* after face_app_pad's turn would come: FACE_BAR_NOT_MINE leaves the press to the app */
int face_bar_pad(unsigned pressed);
/* into the app's canvas, after ui_draw(): on HOME only */
void face_bar_draw(void);
/* what Cross opened: the XMB category, its segment and the item's key ("" = the category alone). PXB2: the segment is
 * the root row's key */
void face_bar_chosen(const char **cat, const char **seg, const char **key);
/* mod33: the same, and the item's kind and arg (FACE_BAR_APP: its folder under /dev_hdd0/game; else "") */
void face_bar_chosen2(int *kind, const char **cat, const char **seg, const char **key, const char **arg);
/* 0 = the bar is not in use (focus on the app) */
int face_bar_focus(void);
#endif

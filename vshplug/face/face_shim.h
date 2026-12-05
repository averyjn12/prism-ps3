#ifndef PRISM_FACE_SHIM_H
#define PRISM_FACE_SHIM_H
#define FACE_SL_REC	524		/* one record of webMAN's slist.bin */

/* webMAN's list (count records) into the app's games[][], then the app's ui_prepare(). The games kept. */
int face_games_from_slist(const unsigned char *recs, int count);

/* 11-28: in a game_t's exfat (which the app's drawing files never read, and which qsort carries with the game): a
   game only the Prism app can start (a card's, an exFAT volume's, one webMAN does not list). Its path is the app's. */
#define FACE_VIA_APP	0x80
/* 11-28: the app's own lists (lr/app games.c games_list_write: GAMES_LIST, len bytes) with webMAN's records: every game
   of the app's, by the app's name; webMAN's path where webMAN lists the very same file (webMAN starts it, as before),
   else FACE_VIA_APP; then webMAN's games the app does not have (by name, per platform). Then ui_prepare(). The games
   kept, and in *via how many of them are FACE_VIA_APP; -1 (nothing changed) when list is not the app's lists.
   11-29 (mod31): a PSP game of the app's is FACE_VIA_APP, with the app's path, even where webMAN lists the very same
   file (webMAN's copy is still not added); a PSP game only webMAN lists stays webMAN's. */
int face_games_from_lists(const char *list, long len, const unsigned char *recs, int count, unsigned *via);
#endif

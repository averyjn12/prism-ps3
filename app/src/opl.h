/* 0.86: OPL for Prism, started from Prism's PS2 list: the console side (opl.c). opl_core.h holds the parts with no
 * console calls, and the order of an OPL start. */
#ifndef PRISM_APP_OPL_H
#define PRISM_APP_OPL_H
#include "opl_core.h"

/* this console's OPL (check.c's chk: the model family and ps2_ok): OPL_GX, OPL_HW or OPL_NONE */
int opl_emu(void);
/* the same, and only when this package carries the helper for it and the carrier (the lists show OPL entries then) */
int opl_emu_offered(void);
/* the helper for this console and the carrier on the hard disk exactly as tested (sha256), each copied from the package
 * first where it is missing or differs: 0 = both ready; else why says which (setup_install calls it too) */
int opl_files(char *why, int n);
/* start the OPL entry g (opl_core.h's order). hand_over (may be NULL) is called once, just before syscall 379, when
 * nothing is left to check. Returns only if OPL was not started: PS2CAP_NOT_SENT (no valid capture of this console's
 * start block: nothing was written), lv2's refusal of syscall 379, or < 0 (why says). Whatever an attempt had put in
 * place (the trigger, the map) is taken back. */
int opl_start(const game_t *g, void (*hand_over)(void), char *why, int n);
/* 1 = a failed OPL start left the emulator's stage2 mapped to the OPL helper and the normal helper could not be mapped
 * back: no PS2 start may go on until the XMB has run onxmb.bat again (quit Prism) */
int opl_map_left(void);
/* setup_remove: the carrier (if it is the one Prism brought) and the OPL helpers off the hard disk */
void opl_remove(void);
#endif

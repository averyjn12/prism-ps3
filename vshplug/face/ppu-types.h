/* The face's <ppu-types.h> for the Prism app's files (PLAN_APP_LOOK.md phase 2): the plugin's own u64 / u32 / s32
 * (src/prx_rt.h: u64 is unsigned long long there; the app's PC stub has uint64_t, unsigned long, and the two clash in
 * one module), the rest of the set beside them. face/ comes before lr/app/host/stub on the include path. */
#ifndef PPU_TYPES_FACE
#define PPU_TYPES_FACE
/* <sys/types.h> first, in every file: this toolchain's newlib has "#define quad quad_t" there, and the app's
   quad() (ui.c) must be renamed the same way in every file or screens.c calls a quad_t nobody defines (2026-11-27) */
#include <sys/types.h>
#include "prx_rt.h"
typedef unsigned char u8;
typedef unsigned short u16;
typedef signed char s8;
typedef short s16;
typedef long long s64;
#endif

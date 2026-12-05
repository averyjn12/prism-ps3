/* host stand-in (ne harness): PSL1GHT sysmodule/sysmodule.h */
#ifndef HOST_NE_SYSMODULE_H
#define HOST_NE_SYSMODULE_H
#include <ppu-types.h>
s32 sysModuleLoad(u32 id);
s32 sysModuleUnload(u32 id);
#endif

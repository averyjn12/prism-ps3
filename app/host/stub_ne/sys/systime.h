/* host stand-in (ne harness): PSL1GHT sys/systime.h */
#ifndef HOST_NE_SYSTIME_H
#define HOST_NE_SYSTIME_H
#include <ppu-types.h>
s32 sysGetCurrentTime(u64 *sec, u64 *nsec);
#endif

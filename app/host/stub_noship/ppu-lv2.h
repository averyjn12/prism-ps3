/* 0.90 (host/ne_noship_test.c): PSL1GHT's ppu-lv2.h for src/ne_prism.c on the PC. Every lv2 call is counted by the test. */
#ifndef NOSHIP_PPU_LV2_H
#define NOSHIP_PPU_LV2_H
#include <ppu-types.h>
long noship_syscall(int n, unsigned long a, unsigned long b);
#define lv2syscall2(n, a, b)	long sc_r_ = noship_syscall((n), (unsigned long)(a), (unsigned long)(b))
#define return_to_user_prog(t)	return (t)sc_r_
#endif

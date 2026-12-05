#include <stdio.h>
#include "face_pad.h"
#include <ppu-types.h>
#include "../../app/src/screens.h"
int main(void) {
	struct { unsigned cell, want; const char *n; } t[] = {
		{0x00100000u, PAD_UP, "up"}, {0x00400000u, PAD_DOWN, "down"}, {0x00800000u, PAD_LEFT, "left"}, {0x00200000u, PAD_RIGHT, "right"},
		{0x40, PAD_CROSS, "cross"}, {0x20, PAD_CIRCLE, "circle"}, {0x80, PAD_SQUARE, "square"}, {0x10, PAD_TRIANGLE, "triangle"},
		{0x04, PAD_L1, "l1"}, {0x08, PAD_R1, "r1"}, {0x00010000u, PAD_SELECT, "select"}, {0x00080000u, PAD_START, "start"},
		{0x01, PAD_L2, "l2"}, {0x02, PAD_R2, "r2"}, {0x0C, 0, "l1+r1 dropped"}, {0x4C, PAD_CROSS, "l1+r1+cross: cross only"},
		{0x00500040u, PAD_UP | PAD_DOWN | PAD_CROSS, "three at once"}, {0, 0, "none"} };
	int i, bad = 0;
	for (i = 0; i < (int)(sizeof t / sizeof t[0]); i++)
		if (face_pad_app(t[i].cell) != t[i].want) { printf("FAIL %s: %x\n", t[i].n, face_pad_app(t[i].cell)); bad++; }
	printf("face_pad: %d checks, %d failed\n", i, bad);
	return bad != 0;
}

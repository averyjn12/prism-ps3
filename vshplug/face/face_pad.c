/* The pad as the face reads it (the cellPad digital words as src/pad.h keeps them: digital1 << 16 | digital2) turned
 * into the Prism app's own button bits (lr/app/src/screens.h PAD_*), which ui_pad() takes (PLAN_APP_LOOK.md phase 3).
 * L1 and R1 are not passed on while BOTH are down: L1 + R1 sends the face away, and must not also jump a letter. */
#include "face_pad.h"

/* src/pad.h's bits (the cellPad words) */
#define C_SELECT   0x00010000u
#define C_START    0x00080000u
#define C_UP       0x00100000u
#define C_RIGHT    0x00200000u
#define C_DOWN     0x00400000u
#define C_LEFT     0x00800000u
#define C_L2       0x00000001u
#define C_R2       0x00000002u
#define C_L1       0x00000004u
#define C_R1       0x00000008u
#define C_TRIANGLE 0x00000010u
#define C_CIRCLE   0x00000020u
#define C_CROSS    0x00000040u
#define C_SQUARE   0x00000080u

/* lr/app/src/screens.h */
#define A_UP       0x0001u
#define A_DOWN     0x0002u
#define A_LEFT     0x0004u
#define A_RIGHT    0x0008u
#define A_CROSS    0x0010u
#define A_CIRCLE   0x0020u
#define A_SQUARE   0x0040u
#define A_TRIANGLE 0x0080u
#define A_L1       0x0100u
#define A_R1       0x0200u
#define A_SELECT   0x0400u
#define A_START    0x0800u
#define A_L2       0x1000u
#define A_R2       0x2000u

static const unsigned map[14][2] = {
	{ C_UP, A_UP }, { C_DOWN, A_DOWN }, { C_LEFT, A_LEFT }, { C_RIGHT, A_RIGHT }, { C_CROSS, A_CROSS },
	{ C_CIRCLE, A_CIRCLE }, { C_SQUARE, A_SQUARE }, { C_TRIANGLE, A_TRIANGLE }, { C_L1, A_L1 }, { C_R1, A_R1 },
	{ C_SELECT, A_SELECT }, { C_START, A_START }, { C_L2, A_L2 }, { C_R2, A_R2 },
};

unsigned face_pad_app(unsigned cell)
{
	unsigned a = 0, i;

	for (i = 0; i < 14; i++)
		if (cell & map[i][0])
			a |= map[i][1];
	if ((cell & (C_L1 | C_R1)) == (C_L1 | C_R1))
		a &= ~(A_L1 | A_R1);
	return a;
}

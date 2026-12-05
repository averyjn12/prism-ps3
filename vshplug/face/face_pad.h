#ifndef PRISM_FACE_PAD_H
#define PRISM_FACE_PAD_H
/* the cellPad words (src/pad.h: digital1 << 16 | digital2) -> the app's PAD_* (screens.h); L1 / R1 dropped while both
   are down */
unsigned face_pad_app(unsigned cell);
#endif

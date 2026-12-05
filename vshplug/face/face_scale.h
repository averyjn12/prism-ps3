#ifndef PRISM_FACE_SCALE_H
#define PRISM_FACE_SCALE_H
#define FACE_CW	1280	/* the app's canvas (lr/app/src/gfx.h CW / CH) */
#define FACE_CH	720
#define FACE_SW	1920	/* the XMB's screen buffer on this console (mod23: w=0780 h=0438) */
#define FACE_SH	1080

/* canvas (FACE_CW x FACE_CH) -> screen (FACE_SW x FACE_SH, rows pitch bytes apart), x1.5 */
void face_scale(const unsigned *canvas, unsigned *screen, unsigned pitch);
#endif

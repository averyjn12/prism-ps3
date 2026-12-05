/* Prism's face over the XMB at start-up (12-04): what settings.c asks xmb_face_ps3.c, for the PC renderer (xmb_render.sh).
 * The reason lines are xmb_face.c's own (xmb_gate_why); the row asks before every On (XMB_ASK), as xmb_toggle does. */
#include <stdio.h>
#include "xmb_face.h"

int stub_xmb_on, stub_xmb_gate, stub_xmb_stopped;

void xmb_face_visit(void) {}
int xmb_face_on(void) { return stub_xmb_on; }
int xmb_face_stopped(void) { return stub_xmb_stopped; }
int xmb_face_gate(void) { return stub_xmb_gate; }
const char *xmb_face_why(void) { return xmb_gate_why(stub_xmb_gate); }
void xmb_face_startup(char *msg, int n) { (void)n; msg[0] = 0; }

int xmb_face_toggle(char *msg, int n)
{
	msg[0] = 0;
	if (!stub_xmb_on && stub_xmb_gate != XG_WEBMAN)
		return XMB_ASK;
	if (stub_xmb_on)
		snprintf(msg, n, "Off: the XMB comes up as before from the next console start.");
	else
		snprintf(msg, n, "%s", xmb_gate_why(stub_xmb_gate));
	stub_xmb_on = stub_xmb_stopped = 0;
	return 0;
}

int xmb_face_confirm(char *msg, int n)
{
	stub_xmb_on = 1;
	stub_xmb_stopped = 0;
	snprintf(msg, n, "On from the next console start. " XMB_L1_LINE);
	return 0;
}

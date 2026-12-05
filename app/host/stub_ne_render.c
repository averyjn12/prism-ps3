/* Prism on non-BC consoles: what settings.c asks ne_prism.c, for the PC renderer (ne_render.sh) */
int stub_ne_on = 1, stub_ne_ship = 1;
int ne_ship_seen = 1;	/* 0.90: screens.c's home tile */

int ne_online_on(void) { return stub_ne_on; }
int ne_online_set(int on) { stub_ne_on = on; return 0; }
int ne_prism_shipped(void) { return stub_ne_ship; }

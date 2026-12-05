/* Prism on non-BC consoles (lr/netemu/PRISM_SLIM_DESIGN.md): which way a PS2 start goes. Plain C, no console calls:
 * host/ne_gate_test.c runs it for every model family, game kind and place. */
#ifndef PRISM_APP_NE_GATE_H
#define PRISM_APP_NE_GATE_H

enum
{
	NE_ROUTE_NATIVE = 0,	/* 0.87's own path and answers, untouched (every BC console, every unknown model) */
	NE_ROUTE_NE = 1,	/* netemu with the NE module: ne_cfg + mount + webMAN's press (launch.c ne_launch) */
	NE_ROUTE_REFUSE = 2	/* not started; *why says what to do */
};

/* family: check.c model_family(chk.model) (3 = no PS2 hardware: slims, CECHG and later); installed: the NE netemu
 * is in flash (ne_install.h NE_INSTALLED); kind / where: game_t's (games.h) */
int ne_route(int family, int installed, int kind, int where, const char **why);

/* 0.90 (Bananafuzzbuddy 12-04: "i don't want to convert anyone's netemu's into mine"): what the SETTINGS netemu row offers. ship: this
 * Prism carries the NE netemu (USRDIR/setup/ps2_netemu_ne.self; build_app.sh NE_SHIP, 0 in 0.90). Without it nothing is
 * installed or updated, ever; a console that already has an NE netemu (this Prism's or an older one) is offered Remove,
 * so a tester can go back to the stock file. ne: ne_install.h NE_* */
enum { NE_ROW_NONE = 0, NE_ROW_ABSENT = 1, NE_ROW_INSTALL = 2, NE_ROW_UPDATE = 3, NE_ROW_REMOVE = 4 };
int ne_row(int cobra, int ne, int ship);

#endif

/* Prism on non-BC consoles: the netemu files Prism knows, by sha256 (ne_install.h ne_pins_t).
 * build_app.sh refuses a setup/ps2_netemu_ne.self whose sha256 is not NE_PIN_CURRENT, and NE_PIN_CURRENT not equal to
 * lr/out/ne19.tested (the NE suite's pin: lr/netemu/BENCH.md). */
#ifndef PRISM_APP_NE_PINS_H
#define PRISM_APP_NE_PINS_H

/* Evilnat 4.93 (Cobra 8.5 + kozarovv) ps2_netemu.self: the E01's and the CECH-20xx slim's flash file, byte for byte
 * (sha1 1d65a09c, 2538336 bytes; ELF sha1 e92af025) */
#define NE_PIN_STOCK	"bad3e45c9a81f25726e414b146ea5a112f28216ab4bdd2fd9f5c81b33d04c80a"
/* ne19 release (12-03: the start-file copy for the direct start; no hang stubs; ELF db787370, module a04cb7f0):
 * lr/netemu/out_ne19rel */
#define NE_PIN_CURRENT	"112b15b933cc21061c2ba112fd4903fb4b35af5826a9b0d3fff166ca08365563"
/* ne18 release (ELF 715f6903, module 0d9e8878): in the slim's flash from the 12-03 test pkgs; Update replaces it */
#define NE_PIN_NE18	"ea1ec8f1cf70ae1a76fa41408364dc73ec1ebae0c14c0a8c38bb5ed10b22782e"
/* bench builds once in a console's flash (Install may replace them; Remove then needs the original kept on the HDD) */
#define NE_PIN_NE16	"fd9722ac1f99100cc107e3b85b9ca3c9c85a6e3e24cec1345928b3d2c847a4dc"
#define NE_PIN_NE17	"d6af25331b2ef0c5acfb91bfa7ca1dc53647529fa5d41bb91cfaef746cd0977f"

#endif

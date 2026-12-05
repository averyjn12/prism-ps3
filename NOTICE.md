# Prism: licence and credits

Prism is free software: you can redistribute it and/or modify it under the terms of the GNU General
Public License as published by the Free Software Foundation, version 3 (`LICENSE`).

Prism is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the
implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public
License for more details, and `TERMS.md` for the terms of use that go with every download.

Prism is not made, approved or supported by Sony. "PlayStation" is a trademark of Sony Interactive
Entertainment Inc. Prism contains no Sony artwork, logos or sounds.

## What Prism is built from, and whose work that is

| Part | Where | From | Licence |
|---|---|---|---|
| The app's own code | `app/src`, `app/host`, `app/tools` | this project | GPL-3.0 |
| PS2 helper ("stage2") | `tree/`, shipped as `out/lr_g5.bin` | the Cobra CFW source (Cobra 8.5 for 4.93 CEX, as published by Evilnat), ported to a current compiler by `port_tree.sh`, with this project's card-reader code in `tree/ps2emu_stage2/prism` | Cobra's files carry GPL notices (for example the debug code by Hector Martin "marcan", GPL-2.0); this project's additions are GPL-3.0 |
| Prism's XMB face (in the package since 0.90; Settings, Prism face at start-up) | `vshplug/` (the module's source and the tools that build it: `vshplug/build_mod39.sh`), shipped as `prism_xmb.sprx` with its font atlas | this project; it draws with the app's own code from `app/src` | GPL-3.0 |
| PS2-side launcher image | `launcher/ui`, shipped as `app/setup/carrier.iso` | this project, built with PS2SDK and gsKit | GPL-3.0 (PS2SDK: Academic Free License 2.0) |
| Tiny Tees | `app/setup/tinytees.iso` | a PS2 homebrew game by this project's author | included as a ready-made image |
| Title lists | `app/db` | PSBBN Definitive Project by CosmicScale, whose credits name GDX-X's title database | GPL-3.0 |
| Font | built into `app/src/font_ps3.h`, `launcher/ui/*.ttf` | DejaVu Sans | the DejaVu / Bitstream Vera font licence |
| PS3 SDK | not included | PSL1GHT and the ps3dev toolchain | MIT (PSL1GHT) |
| webMAN MOD header excerpts | `app/ref` | webMAN MOD by aldostools and contributors | GPL-3.0 |
| Fake ISO volume template, and a port of prepISO's fake-ISO builder (PSP games played from a card) | `app/src/fake_iso_data.h` (unchanged), `app/src/pspsd_core.c` | webMAN MOD's prepISO by aldostools and contributors; the fake-ISO idea is Estwald's, from Iris Manager | GPL-3.0 |
| BearSSL 0.6 (HTTPS for the Game covers page) | not included: `third_party/build_bearssl.sh` builds it, and it is linked into the app | Thomas Pornin, bearssl.org | MIT |
| Certificate trust anchors | not included: made at build time from the build machine's Mozilla CA bundle | Mozilla | MPL-2.0 |
| Cover sources | `app/setup/cover_sources.txt` lists the public collections the console looks in when the player asks; Prism includes no covers but Tiny Tees' own | xlenore's PS2 and PS1 cover sets, CosmicScale's PSBBN art database, aldostools' resources | each collection's own terms |
| OPL for Prism (`Prism OPL.iso`, in the package since 0.86) | `opl/` (`opl_patch/`, `prism_bd/`, `prism_bd_ig/`, the build and carrier scripts) | Open PS2 Loader by the Open PS2 Loader developers, modified for Prism | Academic Free License 3.0 (`opl/LICENSE_OPL_AFL-3.0.txt`); a separate program shipped beside the GPL-3.0 helper |

OPL for Prism (Prism OPL.iso) is Open PS2 Loader by the Open PS2 Loader developers
(github.com/ps2homebrew/Open-PS2-Loader, commit b3a2199795fe89ba7e2dd7b843354472dff2c3eb), modified for Prism
(opl_patch/, prism_bd/). Academic Free License 3.0 (LICENSE_OPL_AFL-3.0.txt); the changes are under the same
licence. Source: OPL at that commit plus opl_patch/apply_prism.py. OPL's authors: OPL's CREDITS.

How the disc drive is read was learned from, and each command is cited in `app/src/drive.c` to:
the Cobra library ("cobralib") as shipped in ManaGunZ (Zarh) and webMAN MOD, multiMAN (deanK),
IRISMAN (Estwald, aldostools), and the Linux kernel's `ps3rom` and `sr` drivers. PS2 games are
started through webMAN MOD and Cobra.

Thank you to everyone whose published work made this possible.

And to the testers: ZavEntNet (LoquendoPS32009 on Reddit), whose logs got PS2 games from the SD card
working on the CECHA01, and OwnChemistry5143 on Reddit, who tested and confirmed Prism on the CECHC01
(`THANKS.md`).

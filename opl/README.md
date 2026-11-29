# OPL for Prism

Open PS2 Loader (OPL) running on a backwards-compatible PS3, reading PS2 games from the SD card in the PS3's own
card reader through Prism's helper. Prism keeps launching games the way it always has. "OPL for Prism" is a
separate program, started from Prism, for OPL's own features.

Tested on a CECHE01 (gxemu): the menu lists the card's games, and GTA San Andreas runs with in-game streaming
(its ELF loads at 9.7 MB/s, against 4.4 MB/s with plain reads), saves to the PS3's virtual memory card and reloads.
A game's OPL settings are kept on the memory card. CECHA01 / CECHB01 (hwemu): the helper is built and passes the PC
suite, but is **not yet tested on a console**.

Known limits: OPL's GSM does not work on gxemu consoles (480p freezes games, position offsets have no effect).
Cheats work in the PC stand-in and have not been tried on a console. Split images (`.iso.0`, `.iso.1`) are not
listed. VMC files are not available for games on the card: they save to the PS3's memory cards.

## How it works

The PS2 side cannot reach the PS3's card reader. It can only read the emulated disc. So:

1. **The OPL helper** (`../tree/ps2emu_stage2/prism/lr_opl.c`, built with `LR_OPL=1`; shipped as
   `lr_opl_3e_g5.bin` for gxemu and `lr_opl_3e_hw.bin` for hwemu) replaces the emulator's stage2 for one launch. It serves the card on the
   emulated disc:
   - disc sectors `W .. W+N` are a 1 GB **window** onto the card (2048 bytes = four 512-byte card blocks);
   - reading command sector `C + k` moves the window to the card's k-th gigabyte and returns a header (the card's
     size, its state, the helper's version).

   The layout is in `lr.h` (`LR_OPL`). The card is only ever read.
2. **prism_bd** (`prism_bd/prism_bd.c`) is an OPL block device driver ("prs") that reads the card through that
   window:
   - the menu build reads through the BIOS disc driver;
   - the in-game build (`prism_bd_ig`, the same source with `PRISM_BD_INGAME`) sends raw drive commands, because in
     game OPL's own cdvdman owns the drive.

   It connects only on Prism's OPL disc (the `mode=opl` marker in sector 15) when the helper answers with a ready
   header.
3. **The OPL fork** (`opl_patch/apply_prism.py`, applied to a clean OPL tree) adds the "prs" device and these
   changes:
   - the card's games are listed from Prism's folders (`PS2PRISM`, `PS2ISO`) as well as OPL's own `CD` / `DVD`;
   - nothing is ever written to the card (no folder creation, game-list cache, delete or rename there);
   - OPL's "USB prefix" setting is not used on the card;
   - OPL for Prism keeps its **own settings** on the memory card (`OPL/conf_prism_opl.cfg`, `conf_prism_last.cfg`),
     so a user's own OPL settings (USB prefix, devices started by hand or switched off) cannot break it and are never
     changed by it;
   - settings are never looked for or written on the card: a game's own settings (GSM, cheats, compatibility)
     are kept on the memory card too (`OPL/PRISMCFG/<startup>.cfg`), and so are the global game settings
     (`OPL/conf_prism_game.cfg`);
   - no VMC on the card: the game menu's VMC entry says why, and none is created, deleted or used there;
   - cheat files are read from the card, `CHT/<startup>.cht`, as in OPL.
4. **The carrier** (`carrier/mk_prism_opl_iso.py` -> `Prism OPL.iso`): a small PS2 disc image that boots OPL for
   Prism and carries the `mode=opl` marker.

## Starting it (what Prism does)

1. Write the one-shot trigger `/dev_hdd0/tmp/prism_lr.cfg` (hwemu: `/dev_hdd0/tmp/prism_a01.cfg`). It is 512 bytes:
   `PRISMLR1\nmode=opl\nlun=N\n`, padded with `\n`. N is the card reader slot holding the games. On the PS3's own
   reader, LUN 0 is the Memory Stick slot and LUN 1 the SD slot. Without `lun=` the helper takes the first slot with
   a card.
2. Map the emulator's stage2 to the OPL helper (Cobra path map):
   `/dev_flash/ps2emu/ps2gxemu_stage2.bin` -> the installed `lr_opl_3e_g5.bin` (hwemu: `ps2hwemu_stage2.bin` ->
   `lr_opl_3e_hw.bin`).
3. Mount `Prism OPL.iso` as a PS2 disc and start it.

The map has to be in force when the disc starts. A map made while the XMB is still starting can be undone by
start-up scripts that restore the normal helper. Quitting OPL or a game restarts the XMB, and those scripts put the
normal helper back. Keep `Prism OPL.iso` out of the PS2 game lists: started as a plain PS2 game, it shows an empty
list.

## Building

```
git clone https://github.com/ps2homebrew/Open-PS2-Loader.git opl && cd opl && git checkout b3a2199795fe89ba7e2dd7b843354472dff2c3eb
python3 <this folder>/opl_patch/apply_prism.py <opl tree> <this folder>     # every change must match exactly once
make                                                                        # with the ps2dev toolchain
python3 carrier/mk_prism_opl_iso.py                                         # -> carrier/out/Prism OPL.iso
```

`build_opl_prism.sh` does the first two steps and the build in one go (paths inside). `opl_patch/opl_prism.diff`
shows the changes as a diff.

## Licence

OPL is under the Academic Free License 3.0 (`LICENSE_OPL_AFL-3.0.txt`, OPL's own `LICENSE`). The changes to OPL
in this folder (`opl_patch/`, `prism_bd/`, `prism_bd_ig/`) are under the same licence, so that the patched OPL
stays under one licence. The helper (`../tree`) is under the repository's licence. OPL's authors are credited in
OPL's own `CREDITS`.

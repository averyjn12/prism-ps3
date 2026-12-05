# Prism

A game launcher for a PlayStation 3 with custom firmware. One screen for your PS1, PS2, PS3 and PSP
games, and a way to copy your own game discs to storage from the couch.

**Before you download: read [TERMS.md](TERMS.md). By downloading, installing or using Prism you
agree to those terms. Prism is free, comes with no warranty, and you use it at your own risk.**

## What it does

- Lists PS1, PS2, PS3 and PSP games from the internal drive, USB storage and the console's card
  slots, with search and an A to Z strip, and starts them.
- Copies a PS1, PS2 or PS3 game disc you own to storage, named by the game's title. A PS1 disc
  becomes a `.bin` and `.cue`, a PS2 disc an `.iso`, a PS3 disc a folder.
- Plays PS2 games straight from the SD card slot on the PS3 models that have one and run PS2
  discs through the PS2 emulator (CECHC and CECHE), with nothing copied to the internal drive.
  PS2 games over 4 GB can sit on a FAT32 card in parts.
- Copies games between storage devices, one or several at a time (mark them with R2): the internal
  drive, USB drives, and from one card slot straight to another. It can delete the original once
  the copy has been read back and found the same. USB drives hold PS2 games for keeping (they do
  not start from there).
- Deletes games, one or the marked ones, after two questions, also from a card's exFAT part.
- Memory cards: views, copies and deletes saves, makes new PS2 and PS1 cards (a new PS2 card is
  byte for byte what the console itself makes) and renames cards.
- Sends a PS2 save out as a `.psu` file to USB or a card (folder `PS2SAVES`, exFAT cards too) and
  brings one in.
- Puts card games into webMAN's PS2 list, one or the marked ones.
- Opens PSP games in the PPSSPP PS3 port when that is installed (a third launcher choice).
- Continue: the last five games you played, on Triangle from the home screen.
- Looks game covers up by serial from public cover sets (Settings, Game covers). Prism ships none.
- Menus at 60 frames a second, with Prism's own menu sounds (they can be turned off in Settings).
- Help pages on the console (Settings, Help).
- Optional, off by default: **Prism face at start-up** (Settings). Prism's games full screen right after you sign
  in and when you come back from a game, instead of the XMB, and a game started from it goes straight in. L1 + R1
  opens the real XMB. **Tested only on the one console below (Evilnat 4.93 CEX, Cobra 8.5).** Elsewhere Prism
  warns first: it may freeze the XMB at start-up. **Hold L1 while signing in to keep it off for that start.**
- OPL's PAD emulator (**experimental**): a PS3 controller or guitar as a PS2 pad, per game in OPL's game options.

## Status

Early. Prism has been made and tested on **one** console: a CECHE01 on Evilnat 4.93 with Cobra 8.5
and webMAN MOD 1.47. It does not refuse older custom firmware, but nobody has tried it there: on
anything else you are the first, and it may not work. Read the terms, and "Older firmware" in
[INSTALL.md](INSTALL.md).

## Download and install

1. Get `Prism_<version>.zip` from the [Releases](../../releases) page.
2. Follow [INSTALL.md](INSTALL.md) (it is also inside the zip).

You need custom firmware with Cobra, and webMAN MOD (the full edition). If webMAN's Auto-Play is
on, Prism's Settings screen turns it off for you with one choice.

## What Prism changes on a console

- It installs like any other package, into the Game column.
- "Set up PS2 play" (optional, in Settings) adds a few lines to `/dev_hdd0/onxmb.bat` and copies
  two small files to the internal drive. Settings takes them out again.
- On its first start it copies Tiny Tees, a small PS2 mini golf game that comes with Prism (under
  2 MB), into `PS2ISO` on the internal drive, once. Delete it from Prism's PS2 list if you do not
  want it; it is not copied again.
- Starting a PS2 game from the SD card copies nothing: the game is read from the card as it plays.
- "Prism face at start-up" (optional, off by default) copies two files to `/dev_hdd0/plugins` and adds a few
  lines to `/dev_hdd0/autoexec.bat` (webMAN MOD runs it at start-up). Turning it off takes them out again.
- Nothing is ever written to the console's system memory (flash).

## Source

| Folder | What |
|---|---|
| `app/` | the PS3 app (PSL1GHT). `app/src` the code, `app/host` PC tests, `app/build_app.sh` the build |
| `tree/` | the PS2 helper Prism installs: Cobra's PS2 stage2 source plus Prism's card-reader code |
| `launcher/ui/` | the small PS2-side launcher image |
| `out/` | the tested build of the helper that goes into the package |
| `build.sh`, `port_tree.sh`, `apply_prism.py` | how the helper is built |

Building needs the ps3dev toolchain and PSL1GHT under Linux or WSL; `app/tools` has the notes. The
build has only ever been run on the author's PC, so expect to adjust paths. The helper is
reproducible: `bash build.sh <copy of tree> 5 name` gives `out/lr_g5.bin` byte for byte (checked
2026-11-23).

Tiny Tees, the PS2 mini golf game Prism carries (`app/setup/tinytees.iso`, version 0.13), is by the
same author. It is included as a ready-made disc image.

## Licence and credits

GPL-3.0: see [LICENSE](LICENSE). Whose work Prism stands on: [NOTICE.md](NOTICE.md).

Thank you to the testers who got Prism working on more consoles: [THANKS.md](THANKS.md).

Prism is not made, approved or supported by Sony. It contains no Sony artwork, logos or sounds.
Copy only discs you own, for your own use, where your law allows it.

## Support

Prism is free. If it saved you some time and you want to say thanks, you can send a
tip here: https://paypal.me/AveryNordbye17

A tip is a gift. It buys no support, no features and no warranty: the [terms](TERMS.md) apply either way.

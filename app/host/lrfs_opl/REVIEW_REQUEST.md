# lr_fs_list_opl: a patch to lr/tree's lr_fs.c, for the lr/tree owner to review and apply

From the app session (a session), 2026-12-01 14:47 CST. Asked for by a session (lr/tree + lr/opl owner at the time),
who then handed OPL/G12 to a new tab (lr/opl/HANDOFF_G12.md). **Nothing in lr/tree was touched.**

## What and why
Prism 0.87 shows ONE "OPL" entry (Bananafuzzbuddy confirmed directly, 12-01 14:2x), only when a card holds a game OPL for Prism
will list. lr_fs_list (the games) sees only /PS2ISO + /PS2PRISM, .iso/.bin, with split sets joined and no split flag,
so the app could not apply OPL's rule. The patch adds an app-only listing with OPL's folders and file rule; the app
(src/opl_core.c opl_file_listed) judges each file's content.

## The patch (all under `#ifdef LR_APP`)
- `lr_fs_list_opl.diff` (sha 967643d8), against lr_fs.c `d3afb26a`; patched file `lr_fs.c` (`74a60715`).
- a static `cat_opl` flag; in `cat_add`, with it set: whole files ending .iso / .zso / .bin (any case), then
  `goto take` past the games' split / extension rule (that code is unchanged);
- `int lr_fs_list_opl(void)`: /CD, /DVD, /PS2PRISM, /PS2ISO at each volume's root, one level, into the same catalogue
  (lr_fs_cat_name / _open / _where work on it); LR_E_NOFILE when no volume has any of them.

## Evidence
- `ab_build.sh` -> `ab_build_2026-12-01.txt`: 10 stage2 builds from a copy of lr/tree with and without the patch, 10/10
  BYTE-IDENTICAL (gx card gates 0/1/3/5, hw card 0/5, gx OPL with GSM / LR_GSM=0 / LR_GSM_LOG=1, hw OPL). The unpatched
  builds equal the owners' lr/out files: lr_opl_4_g5 e4166e8c, lr_opl_4n_g5 37af2057, lr_opl_4_hw dd6e20b1, lr_g5
  3aea7fc9, lr_hw5c 9643af40. LR_APP is in no stage2 Makefile nor build.sh / build_hw.sh.
- `../oplcat_test.sh` (WSL; MBR card, mkfs.vfat + mkfs.exfat, written through kernel vfat and exfat-fuse): 9/9. Exact
  OPL file set (any-case folders; split sets, subfolders, dot files, other folders out), which ones OPL lists, every
  entry's bytes = its source file, lr_fs_list's games the same before and after and the same as the UNPATCHED
  reader's, a card with only PS1 + split + junk gives no entry, a card with no OPL folder gives LR_E_NOFILE.
- `calibrate.sh`: 4 planted reader defects, 4 caught.
- The app's port of the rule vs the fork's own code (`../opl_rule_diff.sh`: isValidIsoName, GetStartupExecName,
  ps2cnf.c compiled unchanged from ~/opl_prism): 39,047 cases, 0 different; 4 planted port bugs, 4 caught.
- Raw .bin (a session's ask b): the fork's listing mount (modules/isofs/isofs.c ProbeZISO + cdEmuReadBin) reads ANY
  file as ZISO if it has the magic, else as 2352-byte sectors (+16 mode 1 / +24 mode 2) if it has the raw header, else
  2048. The app does exactly that, one layout, then needs BOOT2.

## Known gap
CAT_NAME 104: a name over 100 bytes is not catalogued (OPL takes up to 164). It can only HIDE the entry, never show an
empty one. Asserted in oplcat_test.sh; no change asked.

## When applied
Tell the app session the new lr_fs.c sha. oplcat_test.sh uses lr/tree's lr_fs.c automatically once it holds
lr_fs_list_opl. The app's 0.87 package needs it (games.c calls lr_fs_list_opl).

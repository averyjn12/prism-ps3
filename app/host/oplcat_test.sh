#!/bin/bash
# 0.87: the OPL entry's card side on real filesystems, in WSL:   bash host/oplcat_test.sh
# lr_fs_list_opl (lr_fs.c, LR_APP; until a session applies it, the patched copy in host/lrfs_opl/) and opl_file_listed
# (src/opl_core.c) over card images made by mkfs.vfat / mkfs.exfat and filled through the kernel's vfat and exfat-fuse
# (drivers Prism does not own). Judged by: the file set each folder was given (the expected lists below come from the
# fork's rule, which host/opl_rule_diff.sh checks against the fork's own code), the files' own bytes (sha256 of the
# source files), and lr_fs_list's output from the UNPATCHED lr_fs.c on the same card (the games list must not move).
#   LRFS=<lr_fs.c> builds another reader (default: host/lrfs_opl/lr_fs.c if lr/tree's has no lr_fs_list_opl yet)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="${OPL_RULE_SRC:-$HERE/../src}"
TREE="$HERE/../../tree/ps2emu_stage2/prism"
if [ -z "${LRFS:-}" ]; then
	if grep -q "int lr_fs_list_opl(void)" "$TREE/lr_fs.c"; then LRFS="$TREE/lr_fs.c"; else LRFS="$HERE/lrfs_opl/lr_fs.c"; fi
fi
ORIG="$HERE/lrfs_opl/lr_fs.c.orig"	# copied to a .c name below: gcc reads ".orig" as a linker script
W=/tmp/oplcat
sudo umount "$W/mnt" 2>/dev/null
rm -rf "$W"; mkdir -p "$W/mnt" "$W/s"
pass=0; fail=0
ok()  { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }
echo "reader: $LRFS ($(sha256sum < "$LRFS" | cut -c1-8))"
CF=(-O2 -Wall -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -I"$HERE/stub" -I"$SRC" -I"$SRC/stub" -I"$TREE")
gcc "${CF[@]}" "$HERE/oplcat.c" "$SRC/opl_core.c" "$SRC/discid.c" "$LRFS" "$HERE/fsport_host.c" -o "$W/t" 2> "$W/build.txt" \
	|| { cat "$W/build.txt"; echo "BROKEN: build"; exit 2; }
cp "$ORIG" "$W/lr_fs_orig.c"
gcc -O2 -w -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -I"$SRC" -I"$SRC/stub" -I"$TREE" "$HERE/fsprobe.c" "$W/lr_fs_orig.c" "$HERE/fsport_host.c" -o "$W/old" 2> "$W/build_old.txt" \
	|| { cat "$W/build_old.txt"; echo "BROKEN: the unpatched reader"; exit 2; }
mk() { python3 "$HERE/usbps2_mkimg.py" "$@" || { echo "BROKEN: usbps2_mkimg.py $*"; exit 2; }; }
S="$W/s"
mk iso "$S/plain.iso" SLUS_209.46 $((1048576+77)) 21 0
mk iso "$S/exfat.iso" SCES_500.51 $((2*1048576)) 22 0
mk bin "$S/raw.bin"   SLES_123.45 700 23
mk junk "$S/junk.iso" 204800 24
MKIMG_CNF=ps1 mk iso "$S/ps1.iso" SLUS_005.94 $((512*1024)) 25 1
mk iso "$S/split.iso" SLPM_650.01 $((3*1048576)) 26 0
split -b 1048576 -d -a 1 "$S/split.iso" "$S/split.iso."
mk iso "$S/tiny2048.bin" SLUS_212.34 $((256*1024)) 27 1
{ printf 'ZISO'; head -c 65532 /dev/urandom; } > "$S/z.zso"
printf 'hello' > "$S/notes.txt"
LONG="$(printf 'L%.0s' $(seq 1 120)).iso"

LOOP=""
part() { LOOP=$(sudo losetup -f --show -o $(( $2 * 512 )) --sizelimit $(( $3 * 512 )) "$1"); }
mfat() { part "$@" && sudo mount -t vfat -o uid=$(id -u),gid=$(id -g) "$LOOP" "$W/mnt"; }
mex()  { part "$@" && sudo mount.exfat-fuse "$LOOP" "$W/mnt" -o allow_other,uid=$(id -u),gid=$(id -g) > /dev/null 2>&1; }
umnt() { sync; sudo umount "$W/mnt"; sudo losetup -d "$LOOP"; LOOP=""; }
put()  { mkdir -p "$W/mnt/$(dirname "$2")" && cp "$1" "$W/mnt/$2" || { echo "BROKEN: put $2"; exit 2; }; }

# ---- card A: MBR, FAT32 (p1) + exFAT (p2), everything the rule has to tell apart ----
A="$W/a.img"
truncate -s 256M "$A"
printf 'label: dos\nstart=2048, size=262144, type=c\nstart=264192, type=7\n' | sfdisk -q "$A" || { echo "BROKEN: sfdisk"; exit 2; }
part "$A" 2048 262144; sudo mkfs.vfat -F 32 -n PS3 "$LOOP" > /dev/null; sudo losetup -d "$LOOP"
part "$A" 264192 260096; sudo mkfs.exfat -n PS3EX "$LOOP" > /dev/null; sudo losetup -d "$LOOP"
mfat "$A" 2048 262144 || { echo "BROKEN: mount p1"; exit 2; }
put "$S/plain.iso"     "PS2ISO/Plain Game.iso"
put "$S/split.iso.0"   "PS2ISO/Split Game.iso.0"
put "$S/split.iso.1"   "PS2ISO/Split Game.iso.1"
put "$S/split.iso.2"   "PS2ISO/Split Game.iso.2"
put "$S/notes.txt"     "PS2ISO/notes.txt"
put "$S/junk.iso"      "PS2ISO/._Plain Game.iso"
put "$S/plain.iso"     "PS2ISO/sub/Deep Game.iso"
put "$S/raw.bin"       "cd/Raw Game.bin"
put "$S/junk.iso"      "DVD/SLUS_209.46.Old Name.iso"
put "$S/ps1.iso"       "DVD/PS1 Game.iso"
put "$S/plain.iso"     "OTHER/Other Game.iso"
umnt
mex "$A" 264192 260096 || { echo "BROKEN: mount p2"; exit 2; }
put "$S/z.zso"         "dvd/Zipped Game.zso"
put "$S/junk.iso"      "PS2ISO/Junk Game.iso"
put "$S/split.iso.0"   "PS2PRISM/Big Game.iso.0"
put "$S/split.iso.1"   "PS2PRISM/Big Game.iso.1"
put "$S/split.iso.2"   "PS2PRISM/Big Game.iso.2"
put "$S/exfat.iso"     "PS2ISO/Exfat Game.iso"
put "$S/plain.iso"     "PS2ISO/$LONG"
put "$S/tiny2048.bin"  "CD/Tiny Game.bin"
umnt

"$W/t" "$A" both > "$W/a.txt" 2> "$W/a.err"; r=$?
[ $r -eq 0 ] && ok "card A: list, opl, list ran" || { tail -5 "$W/a.err"; bad "card A: exit $r"; }
grep "^O" "$W/a.txt" | cut -f2,4 | sort > "$W/a.opl"
printf '%s\t%s\n' "Exfat Game.iso" 1 "Junk Game.iso" 0 "PS1 Game.iso" 0 "Plain Game.iso" 1 "Raw Game.bin" 1 \
	"SLUS_209.46.Old Name.iso" 1 "Tiny Game.bin" 1 "Zipped Game.zso" 1 | sort > "$W/a.want"
if diff "$W/a.want" "$W/a.opl" > "$W/a.diff"; then
	ok "card A: lr_fs_list_opl lists exactly OPL's folders' whole .iso/.zso/.bin (any case, both file systems, no split part, no subfolder, no dot file), and opl_file_listed says which OPL lists (8 files, 6 listed)"
else
	cat "$W/a.diff"; bad "card A: the OPL list is not the expected one"
fi
grep -q "^opl_any 1" "$W/a.txt" && ok "card A: the entry is shown" || bad "card A: no entry"
grep -q "$LONG" "$W/a.txt" && bad "card A: a 124-byte name was listed (CAT_NAME is 104: the gap was fixed? update this check)" \
	|| ok "card A: KNOWN GAP held as documented: a name over 100 bytes is not in the reader's catalogue (OPL allows 164)"
# the games list: the same before and after lr_fs_list_opl, and the same as the unpatched reader's
awk '/^list /{n++} n==1 && /^G/' "$W/a.txt" | cut -f2,3 > "$W/a.g1"
awk '/^list /{n++} n==2 && /^G/' "$W/a.txt" | cut -f2,3 > "$W/a.g2"
"$W/old" "$A" list 2> /dev/null > "$W/a.gold"
if cmp -s "$W/a.g1" "$W/a.g2" && cmp -s "$W/a.g1" "$W/a.gold" && [ -s "$W/a.g1" ]; then
	ok "card A: lr_fs_list gives the games ($(wc -l < "$W/a.g1")) before and after lr_fs_list_opl, as the unpatched reader does"
else
	diff "$W/a.gold" "$W/a.g1"; diff "$W/a.g1" "$W/a.g2"; bad "card A: the games list moved"
fi
# every catalogue entry opens the right file: its bytes are the source file's
declare -A SRCOF=( ["Exfat Game.iso"]="$S/exfat.iso" ["Junk Game.iso"]="$S/junk.iso" ["PS1 Game.iso"]="$S/ps1.iso" ["Plain Game.iso"]="$S/plain.iso"
	["Raw Game.bin"]="$S/raw.bin" ["SLUS_209.46.Old Name.iso"]="$S/junk.iso" ["Tiny Game.bin"]="$S/tiny2048.bin" ["Zipped Game.zso"]="$S/z.zso" )
k=0; nb=0; nbad=0
while IFS=$'\t' read -r tag name size l; do
	want=$(sha256sum < "${SRCOF[$name]}" | cut -c1-64)
	got=$("$W/t" "$A" optcat $k 2> /dev/null | sha256sum | cut -c1-64)
	nb=$((nb+1)); [ "$want" = "$got" ] || { nbad=$((nbad+1)); echo "   bytes differ: $name"; }
	k=$((k+1))
done < <(grep "^O" "$W/a.txt")
[ $nb -eq 8 ] && [ $nbad -eq 0 ] && ok "card A: each of the $nb entries reads back as its source file's bytes" || bad "card A: $nbad of $nb entries read wrong bytes"

# ---- card B: OPL's folders hold nothing OPL lists (a PS1 disc, a split set, junk): no entry ----
B="$W/b.img"
truncate -s 64M "$B"
printf 'label: dos\nstart=2048, type=c\n' | sfdisk -q "$B"
part "$B" 2048 129024; sudo mkfs.vfat -F 32 -n PS3 "$LOOP" > /dev/null; sudo losetup -d "$LOOP"
mfat "$B" 2048 129024 || { echo "BROKEN: mount B"; exit 2; }
put "$S/ps1.iso"     "DVD/PS1 Only.iso"
put "$S/split.iso.0" "PS2ISO/Split Only.iso.0"
put "$S/split.iso.1" "PS2ISO/Split Only.iso.1"
put "$S/split.iso.2" "PS2ISO/Split Only.iso.2"
put "$S/junk.iso"    "CD/junk.bin"
umnt
"$W/t" "$B" opl > "$W/b.txt" 2> /dev/null
grep -q "^opl 2$" "$W/b.txt" && grep -q "^opl_any 0" "$W/b.txt" \
	&& ok "card B: a PS1 disc + junk listed by the reader, OPL lists neither, the split set not at all: no entry" \
	|| { cat "$W/b.txt"; bad "card B"; }
"$W/old" "$B" list 2> /dev/null | grep -q "^Split Only.iso" && ok "card B: (the games list still shows the split game: the card route plays it)" \
	|| bad "card B: the unpatched reader did not list the split game (test card wrong)"

# ---- card C: none of OPL's folders: an error, no entry ----
C="$W/c.img"
truncate -s 64M "$C"
printf 'label: dos\nstart=2048, type=c\n' | sfdisk -q "$C"
part "$C" 2048 129024; sudo mkfs.vfat -F 32 -n PS3 "$LOOP" > /dev/null; sudo losetup -d "$LOOP"
mfat "$C" 2048 129024 || { echo "BROKEN: mount C"; exit 2; }
put "$S/plain.iso" "PS3ISO/Not Here.iso"
umnt
"$W/t" "$C" opl > "$W/c.txt" 2> /dev/null; r=$?
grep -qE "^opl -[0-9]+$" "$W/c.txt" && grep -q "^opl_any 0" "$W/c.txt" && [ $r -eq 1 ] \
	&& ok "card C: no CD / DVD / PS2PRISM / PS2ISO folder: lr_fs_list_opl says so ($(head -1 "$W/c.txt")), no entry" || { cat "$W/c.txt"; bad "card C"; }

echo "oplcat_test: $pass passed, $fail failed"
[ $fail -eq 0 ]

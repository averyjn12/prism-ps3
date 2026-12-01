#!/bin/bash
# 0.87: PS2 games on a USB drive (src/usbps2.c, games.c's exFAT listing, rip.c's copy read, manage.c's delete), run in
# WSL:  bash host/usbps2_test.sh        (USBPS2=<file> builds another usbps2.c: host/usbps2_mutants.py)
# Images made by mkfs.exfat and filled through exfat-fuse (a driver Prism does not own); disc images by
# usbps2_mkimg.py. Judged by things Prism does not own: the files' own bytes (sha256 through fuse), fsck.exfat -n,
# and exfat-fuse's listing after a delete.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../src"
TREE="$HERE/../../tree/ps2emu_stage2/prism"
W=/tmp/usbps2
sudo umount "$W/mnt" 2>/dev/null
rm -rf "$W"; mkdir -p "$W/mnt" "$W/stage"
pass=0; fail=0
ok()  { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }
gcc -O2 -Wall -DPRISM_LR=5 -DPS2GXEMU -DLR_APP -I"$SRC" -I"$SRC/stub" -I"$TREE" "$HERE/usbps2_test.c" "${USBPS2:-$SRC/usbps2.c}" \
    "$SRC/exfat_w.c" "$SRC/discid.c" "$TREE/lr_fs.c" "$HERE/fsport_host.c" -o "$W/t" 2> "$W/build.txt" || { cat "$W/build.txt"; echo "BROKEN: build"; exit 2; }
T="$W/t"

# ---- the rules ----
"$T" unit > "$W/unit.txt"; r=$?
grep -c '^PASS' "$W/unit.txt" > /dev/null
[ $r -eq 0 ] && ok "unit: $(grep -c '^PASS' "$W/unit.txt") rules" || { grep '^FAIL' "$W/unit.txt"; bad "unit: $(grep -c '^FAIL' "$W/unit.txt") rule(s) failed"; }

# ---- the source: games.c / manage.c / rip.c call these rules where the console runs them ----
python3 "$HERE/usbps2_src_check.py" "$SRC" > "$W/src.txt"; r=$?
[ $r -eq 0 ] && ok "source: $(grep -c '^PASS' "$W/src.txt") checks" || { grep -v '^PASS' "$W/src.txt"; bad "source check"; }

LOOP=""
mnt()  { LOOP=$(sudo losetup -f --show -o $(( $2 * 512 )) "$1") && sudo mount.exfat-fuse "$LOOP" "$W/mnt" -o allow_other >/dev/null 2>&1; }
umnt() { sudo umount "$W/mnt"; sudo losetup -d "$LOOP"; LOOP=""; }
fsck_ok() { local L; L=$(sudo losetup -f --show -o $(( $2 * 512 )) "$1"); sudo fsck.exfat -n "$L" > "$W/fsck.txt" 2>&1; local r=$?; sudo losetup -d "$L"; return $r; }
snap() { mnt "$1" "$2" || return 9; (cd "$W/mnt" && find . -type f -print0 | sort -z | xargs -0 sha256sum) > "$3"; umnt; }
put()  { sudo mkdir -p "$W/mnt/$(dirname "$2")"; sudo cp "$1" "$W/mnt/$2"; }
mk() { python3 "$HERE/usbps2_mkimg.py" "$@" || { echo "BROKEN: usbps2_mkimg.py $*"; exit 2; }; }

# the disc images
S="$W/stage"
mk iso "$S/dvd.iso"   SLUS_209.46 $((3*1048576+1234)) 11 0
mk bin "$S/cd.bin"    SLES_123.45 900 12
mk iso "$S/plain.iso" SCUS_971.13 $((1048576+77)) 13 1
mk junk "$S/junk.iso" 102400 14
mk iso "$S/long.iso"  SLPM_650.01 $((512*1024)) 15 0
mk iso "$S/lower.iso" SLUS_200.62 $((2*1048576)) 16 0
mk bin "$S/raw5.bin"  SLES_500.05 600 17
printf 'not a game\n' > "$S/readme.txt"; : > "$S/empty.iso"
N191=$(python3 -c "print('n'*187+'.iso')"); N192=$(python3 -c "print('n'*188+'.iso')")

# ---- drive A: exFAT on the whole device (no partition table), port 0 ----
A="$W/a.img"
truncate -s 64M "$A"; mkfs.exfat -c 32K -L FLASH "$A" > /dev/null
mnt "$A" 0
put "$S/dvd.iso"   "DVD/SLUS_209.46.Test Game.iso"
put "$S/cd.bin"    "CD/Crazy CD.bin"
put "$S/plain.iso" "PS2ISO/Plain.ISO"
put "$S/junk.iso"  "DVD/Junk.iso"
put "$S/long.iso"  "DVD/$N191"
put "$S/long.iso"  "DVD/$N192"
put "$S/readme.txt" "DVD/readme.txt"
put "$S/dvd.iso"   "DVD/.hidden.iso"
put "$S/empty.iso" "DVD/empty.iso"
put "$S/dvd.iso"   "DVD/sub/Nested.iso"
put "$S/dvd.iso"   "Root.iso"
put "$S/dvd.iso"   "PS2PRISM/Prism.iso"
put "$S/dvd.iso"   "DVD/Game.zso"
put "$S/dvd.iso"   "DVD/Split.iso.0"
put "$S/dvd.iso"   "PS3ISO/NotPS2.iso"
umnt

"$T" scan "$A" 0 > "$W/scanA.txt" 2> "$W/scanA.err"
sz() { stat -c %s "$1"; }
cat > "$W/wantA.txt" <<EOF
/dev_usb000/CD/Crazy CD.bin	$(sz "$S/cd.bin")	2	SLES_123.45	0
/dev_usb000/DVD/$N191	$(sz "$S/long.iso")	0	SLPM_650.01	0
/dev_usb000/DVD/Junk.iso	$(sz "$S/junk.iso")	2	-	0
/dev_usb000/DVD/SLUS_209.46.Test Game.iso	$(sz "$S/dvd.iso")	0	SLUS_209.46	0
/dev_usb000/PS2ISO/Plain.ISO	$(sz "$S/plain.iso")	1	SCUS_971.13	0
EOF
sort "$W/wantA.txt" > "$W/wantA.s"; sort "$W/scanA.txt" > "$W/scanA.s"
if cmp -s "$W/wantA.s" "$W/scanA.s"; then
	ok "drive A (exFAT, no partition table): exactly the 5 games (DVD, CD, PS2ISO; .bin raw CD, a CD-marked ISO, a file with no volume), each with its kind and ID; not: a .txt, a hidden or empty .iso, a subfolder's, the root's, PS2PRISM's, PS3ISO's, a .zso, an .iso.0, a name whose path would not fit"
else
	bad "drive A listing"; diff "$W/wantA.s" "$W/scanA.s" | sed 's/^/      /'
fi

# the bytes the copy reads (rip.c: lr_fs_open_exfat + lr_file_read) = the file's own bytes through exfat-fuse
cbad=0; cn=0
while IFS=$'\t' read -r p rest; do
	case "$p" in
		*/CD/Crazy*) f="$S/cd.bin" ;; */Junk.iso) f="$S/junk.iso" ;; */SLUS_209*) f="$S/dvd.iso" ;; */Plain.ISO) f="$S/plain.iso" ;; */nnnn*) f="$S/long.iso" ;; *) f="" ;;
	esac
	cn=$((cn+1))
	a=$("$T" cat "$A" "$p" | sha256sum | cut -c1-64); b=$(sha256sum < "$f" | cut -c1-64)
	[ "$a" = "$b" ] || { cbad=$((cbad+1)); echo "      $p: $a vs $b"; }
done < "$W/scanA.txt"
[ $cn -eq 5 ] && [ $cbad -eq 0 ] && ok "drive A: every listed game read whole by the copy's reader, byte for byte the file (5 of 5)" || bad "drive A: $cbad of $cn read wrong"

# ---- drive B: an MBR partition (as flash drives come), a lower-case folder, port 5 ----
B="$W/b.img"; P="$W/bp.img"
truncate -s 80M "$B"; printf 'start=2048, type=7\n' | sfdisk -q "$B" > /dev/null
truncate -s $(( 80*1048576 - 2048*512 )) "$P"; mkfs.exfat -c 32K -L FLASHB "$P" > /dev/null
dd if="$P" of="$B" bs=512 seek=2048 conv=notrunc status=none
mnt "$B" 2048
put "$S/lower.iso" "dvd/Lower.iso"
put "$S/raw5.bin"  "CD/Raw.bin"
umnt
"$T" scan "$B" 5 > "$W/scanB.txt" 2> "$W/scanB.err"
cat > "$W/wantB.txt" <<EOF
/dev_usb005/CD/Raw.bin	$(sz "$S/raw5.bin")	2	SLES_500.05	0
/dev_usb005/DVD/Lower.iso	$(sz "$S/lower.iso")	0	SLUS_200.62	0
EOF
sort "$W/wantB.txt" > "$W/wantB.s"; sort "$W/scanB.txt" > "$W/scanB.s"
cmp -s "$W/wantB.s" "$W/scanB.s" && ok "drive B (MBR partition at 2048, port 5): a folder named 'dvd' is DVD (exFAT names are caseless), read and identified" \
	|| { bad "drive B listing"; diff "$W/wantB.s" "$W/scanB.s" | sed 's/^/      /'; }
a=$("$T" cat "$B" "/dev_usb005/DVD/Lower.iso" | sha256sum | cut -c1-64); b=$(sha256sum < "$S/lower.iso" | cut -c1-64)
[ "$a" = "$b" ] && ok "drive B: the game read whole, byte for byte" || bad "drive B: read wrong"

# ---- delete (manage.c exfat_delete's call): one file gone, the volume clean, everything else as it was ----
cp "$A" "$W/a2.img"
snap "$W/a2.img" 0 "$W/before.txt"
"$T" del "$W/a2.img" "/dev_usb000/DVD/SLUS_209.46.Test Game.iso" > "$W/del.txt"; r=$?
snap "$W/a2.img" 0 "$W/after.txt"
grep -vF "  ./DVD/SLUS_209.46.Test Game.iso" "$W/before.txt" > "$W/before_minus.txt"
if [ $r -eq 0 ] && fsck_ok "$W/a2.img" 0 && cmp -s "$W/before_minus.txt" "$W/after.txt" && [ $(wc -l < "$W/before.txt") -eq $(( $(wc -l < "$W/after.txt") + 1 )) ]; then
	ok "delete: DVD/<game> taken out by its folder and full name from the path; fsck.exfat clean; exfat-fuse reads every other file as before"
else
	bad "delete: rc $r ($(cat "$W/del.txt")), fsck: $(tail -2 "$W/fsck.txt")"
fi
cp "$A" "$W/a3.img"
"$T" del "$W/a3.img" "/dev_usb000/PS2PRISM/Prism.iso" > /dev/null; r1=$?
"$T" del "$W/a3.img" "/dev_usb000/DVD/sub/Nested.iso" > /dev/null; r2=$?
"$T" del "$W/a3.img" "/dev_usb000/Root.iso" > /dev/null; r3=$?
[ $r1 -eq 5 ] && [ $r2 -eq 5 ] && [ $r3 -eq 5 ] && cmp -s "$A" "$W/a3.img" && ok "delete: paths outside PS2ISO / DVD / CD refused before the drive is opened, image unchanged" \
	|| bad "delete outside the folders: rc $r1 $r2 $r3"

echo "usbps2: $pass passed, $fail failed"
[ $fail -eq 0 ]

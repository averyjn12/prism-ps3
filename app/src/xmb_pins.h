/* Prism's XMB face (lr/vshplug mod39), by sha256: the two files the app installs, and the VSH builds the face may go on
 * (xmb_face.h). build_app.sh refuses to package a module or font atlas whose sha256 is not pinned here, and a pin here
 * that is not lr/out/xmb_mod39.tested / lr/out/xmb_font.tested. The app checks both files against these pins again
 * before it copies them (xmb_face.c). */
#ifndef PRISM_APP_XMB_PINS_H
#define PRISM_APP_XMB_PINS_H

/* mod39 (lr/vshplug build/mod39/mod39.sprx): the PC gate passed (vshplug console_logs/2026-12-04_mod39_gate_2.txt), seen
 * working on the E01 on 2026-12-04 */
#define XMB_PIN_MODULE		"05bb454f76704c7384da0395b4f614c1c8671dd4a896eb105d36a46f93854161"
#define XMB_PIN_MODULE_SIZE	109901ULL
/* the face's font atlas (vshplug build/face/font_cov.bin = tools/font_split.py of this app's src/font_ps3.h; step5.py
 * uploads it as /dev_hdd0/plugins/prism_xmb_font.bin) */
#define XMB_PIN_FONT		"0a0a7ae5d24124f3d50fcfddc9f7e2fe6ed1fa65f3490e129396ee2b8a7e7ffd"
#define XMB_PIN_FONT_SIZE	524288ULL

/* The VSH builds the face is offered on. mod39 patches fixed addresses inside ONE vsh.self, so a console whose
 * /dev_flash/vsh/module/vsh.self is not listed here is never offered On (Off always is). Add a row per build the
 * face has been tested on: { size in bytes, sha256 hex, what it is }. */
#define XMB_VSH_TABLE \
	{ 3136560ULL, "4135c4a5afa2e1ea59676685319d52ef51aa9df1b48b532b098309b922e471d6", "4.93 CEX, Cobra 8.5 (the E01)" }, \
	{ 0, 0, 0 }

#endif

/* Prism's face over the XMB at start-up (lr/vshplug mod39), switched on and off from SETTINGS (2026-12-04).
 *
 * On: the module and its font atlas go from the app's USRDIR/setup to /dev_hdd0/plugins (each written beside its place,
 * read back, size and sha256 against xmb_pins.h, then renamed in), a stale start marker is removed, and the EARLY block of
 * lr/vshplug/tools/step5.py (BLOCK_EARLY, byte for byte, CRLF) goes at the END of /dev_hdd0/autoexec.bat, which webMAN MOD
 * runs once at each console start. Every byte of the file outside our block stays as it was (a last line without a line
 * end gets one, in the file's own style). At the end, because the block's "abort" lines stop the WHOLE script: at the end
 * they can only cut our own lines. The face starts at the NEXT console start.
 * Off: our block taken out (the EARLY form or step5's older "wait user" form: anything between "# PRISM-XMB begin" and
 * "# PRISM-XMB end" lines), the file deleted if nothing but blank lines is left (as step5.py remove), the two files and the
 * marker deleted. Nothing else is touched. Off never asks the gate.
 * The gate (On only; Bananafuzzbuddy 12-04): webMAN MOD must be there (its plugin file, or a boot plugin list naming webftp_server):
 * without it autoexec.bat never runs, so On is refused. /dev_flash/vsh/module/vsh.self in XMB_VSH_TABLE (size first, then
 * sha256) is only a WARNING: mod39 patches fixed addresses inside one VSH, so on any other build On needs the user's yes
 * to a warning first (xmb_on's confirmed). SETTINGS asks before every On (xmb_toggle answers XMB_ASK); the warning lines
 * are shown only on an untested VSH.
 * A start that hung leaves mod39's marker (/dev_hdd0/tmp/prism_xmb_try: made by the block before the load, removed by
 * mod39 once its first face has been up 3 s): nothing loads at the next starts. That state is shown as "stopped", and
 * On (which removes the marker) is what turns the face on again.
 * autoexec.bat is swapped like ne_install.c swaps flash: the new text under a new name, read back; the old file renamed
 * aside; the new one renamed in, read back; the old one deleted. A failure at any step leaves the old file in place, and
 * xmb_recover() finishes or undoes a swap the power cut.
 *
 * Plain C over an ops table (no console calls): host/xmb_test.c runs it against an in-memory disk that fails at every
 * step in turn. src/xmb_face_ps3.c binds the ops to sysFs. */
#ifndef PRISM_APP_XMB_FACE_H
#define PRISM_APP_XMB_FACE_H

/* 0 = Off until the user turns it on. 1 = the first start of an app built with 1 turns it on once, where the gate
 * passes (xmb_default); a user's Off afterwards is never undone. Bananafuzzbuddy's switch: nothing else needs changing. */
#ifndef XMB_FACE_DEFAULT_ON
#define XMB_FACE_DEFAULT_ON	0
#endif

#define XMB_SCRIPT		"/dev_hdd0/autoexec.bat"
#define XMB_SCRIPT_NEW		"/dev_hdd0/autoexec.bat.prism_xmb_new"
#define XMB_SCRIPT_OLD		"/dev_hdd0/autoexec.bat.prism_xmb_old"
#define XMB_SCRIPT_BACKUP	"/dev_hdd0/tmp/prism_xmb_autoexec_backup.bat"	/* the file as it was before Prism's first On */
#define XMB_MODULE		"/dev_hdd0/plugins/prism_xmb.sprx"
#define XMB_FONT		"/dev_hdd0/plugins/prism_xmb_font.bin"
#define XMB_TMP_SUFFIX		".prism_new"
#define XMB_MARKER		"/dev_hdd0/tmp/prism_xmb_try"
#define XMB_SRC_MODULE		"/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_xmb.sprx"
#define XMB_SRC_FONT		"/dev_hdd0/game/PRSM00001/USRDIR/setup/prism_xmb_font.bin"
#define XMB_VSH			"/dev_flash/vsh/module/vsh.self"
#define XMB_WM_PLUGIN		"/dev_hdd0/plugins/webftp_server.sprx"
#define XMB_DEFAULT_DONE	"/dev_hdd0/game/PRSM00001/USRDIR/xmb_face_default_done.txt"
#define XMB_LOG			"/dev_hdd0/tmp/prism_xmb_face.log"
#define XMB_BEGIN		"# PRISM-XMB begin"
#define XMB_END			"# PRISM-XMB end"
#define XMB_SCRIPT_MAX		(256 * 1024)

/* lr/vshplug/tools/step5.py BLOCK_EARLY, byte for byte (host/xmb_test.sh checks it against step5.py itself) */
extern const char xmb_block_early[];

/* XG_VSH: untested system software (On after a warning); XG_WEBMAN: no webMAN MOD (On refused) */
enum { XG_OK = 0, XG_VSH = 1, XG_WEBMAN = 2 };
#define XMB_ASK		1	/* xmb_toggle: show the On question (xmb_confirm on Yes); nothing was written */
#define XMB_L1_LINE	"Hold L1 while signing in to keep the face off for that start."
/* for an untested VSH (Bananafuzzbuddy's words 12-04, corrected by the coordinator the same night: mod39 removes its marker once its
 * first face has been up 3 s (mod39.c MARKER_TB), so only a hang before that keeps it from loading at the next start) */
#define XMB_WARN_LINE	"Only tested on 4.93 CEX Cobra 8.5 (Evilnat). On other system software it may freeze the XMB at " \
			"start-up. If that happens, restart; if it happens again, hold L1 while signing in, then turn it off here."

typedef struct
{
	unsigned long long size;
	const char *sha;	/* NULL ends the table */
	const char *what;
} xmb_vsh_t;

typedef struct
{
	const xmb_vsh_t *vsh;
	const char *module_sha;
	unsigned long long module_size;
	const char *font_sha;
	unsigned long long font_size;
} xmb_pins_t;

typedef struct
{
	const xmb_pins_t *pins;
	/* 0 = ok. read: the whole file into *data (malloc'd, the caller frees), its size in *n */
	int (*read)(const char *path, unsigned char **data, unsigned long long *n);
	int (*size)(const char *path, unsigned long long *n);	/* 0 = there, its size in *n */
	int (*write)(const char *path, const unsigned char *data, unsigned long long n);	/* create or truncate */
	int (*rename)(const char *from, const char *to);
	int (*unlink)(const char *path);
	int (*rmdir)(const char *path);
	int (*exists)(const char *path);	/* 1 = there (a file or a folder) */
	void (*log)(const char *line);
} xmb_ops_t;

/* what one visit of SETTINGS knows: the gate is asked ONCE per visit (it hashes vsh.self) */
typedef struct
{
	int gate;	/* XG_* */
	int on;		/* our block in autoexec.bat AND the module in /dev_hdd0/plugins, no marker */
	int stopped;	/* the same, but the marker of a start that hung is there: nothing loads */
} xmb_view_t;

int xmb_gate(const xmb_ops_t *o);
const char *xmb_gate_why(int gate);	/* one line; "" for XG_OK */
int xmb_state(const xmb_ops_t *o);	/* 0 off, 1 on, 2 stopped (on, but the marker of a start that hung is there) */
int xmb_on(const xmb_ops_t *o, int gate, int confirmed, char *msg, int n);
int xmb_off(const xmb_ops_t *o, char *msg, int n);
void xmb_recover(const xmb_ops_t *o);
void xmb_visit(const xmb_ops_t *o, xmb_view_t *v);
int xmb_toggle(const xmb_ops_t *o, xmb_view_t *v, char *msg, int n);	/* XMB_ASK: ask first */
int xmb_confirm(const xmb_ops_t *o, xmb_view_t *v, char *msg, int n);	/* the user said Yes to the On question */
int xmb_default(const xmb_ops_t *o, int default_on, char *msg, int n);

/* the text of autoexec.bat: with our block put at the end (-1: a begin line with no end line; -2: too big) / taken out
 * (*had = how many blocks were cut; -1 as above). out holds max bytes. */
long xmb_text_put(const unsigned char *in, long n, unsigned char *out, long max);
long xmb_text_cut(const unsigned char *in, long n, unsigned char *out, long max, int *had);

/* the console side (xmb_face_ps3.c), for settings.c and main.c */
void xmb_face_visit(void);
int xmb_face_on(void);
int xmb_face_stopped(void);
int xmb_face_confirm(char *msg, int n);
int xmb_face_gate(void);
const char *xmb_face_why(void);
int xmb_face_toggle(char *msg, int n);
void xmb_face_startup(char *msg, int n);

#endif

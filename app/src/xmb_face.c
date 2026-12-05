/* Prism's face over the XMB at start-up: On / Off and the gate (xmb_face.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xmb_face.h"
#include "sha256.h"

/* lr/vshplug/tools/step5.py BLOCK_EARLY (mod39, 2026-12-04), byte for byte: the marker and L1 tested first, the marker
 * made before the load (with the '/' webMAN's md needs), no wait (the module waits for the sign-in itself) */
const char xmb_block_early[] =
	XMB_BEGIN ": Prism's face over the XMB, loaded EARLY (before the sign-in; lr/vshplug STEP5_PROPOSAL.md 2026-12-04). Remove these lines to stop it.\r\n"
	"# Hold L1 while signing in to skip the face once. A start that hung leaves " XMB_MARKER ": then nothing is loaded.\r\n"
	"abort if exist " XMB_MARKER "\r\n"
	"abort if L1\r\n"
	"md " XMB_MARKER "/\r\n"
	"/loadprx.ps3?prx=" XMB_MODULE "\r\n"
	XMB_END "\r\n";

static const char *const boot_lists[] = {
	"/dev_hdd0/boot_plugins.txt", "/dev_hdd0/boot_plugins_nocobra.txt", "/dev_hdd0/mamba_plugins.txt", NULL
};

static void logf_(const xmb_ops_t *o, const char *what, int r)
{
	char l[200];

	if (!o->log)
		return;
	snprintf(l, sizeof l, "%s: %d", what, r);
	o->log(l);
}

static void sha_hex(const unsigned char *d, unsigned long long n, char out[65])
{
	sha256_t s;
	unsigned char h[32];

	sha256_init(&s);
	sha256_add(&s, d, n);
	sha256_end(&s, h);
	sha256_hex(h, out);
}

/* ---- the text ---- */

/* where marker starts a line in in[from..n), or -1 */
static long line_at(const unsigned char *in, long n, long from, const char *marker)
{
	long m = (long)strlen(marker), i;

	for (i = from; i + m <= n; i++)
		if ((i == 0 || in[i - 1] == '\n') && !memcmp(in + i, marker, (size_t)m))
			return i;
	return -1;
}

long xmb_text_cut(const unsigned char *in, long n, unsigned char *out, long max, int *had)
{
	long i = 0, o = 0, b, e;

	*had = 0;
	for (;;)
	{
		b = line_at(in, n, i, XMB_BEGIN);
		if (b < 0)
			b = n;
		if (o + (b - i) > max)
			return -2;
		if (b > i)
			memcpy(out + o, in + i, (size_t)(b - i));
		o += b - i;
		if (b == n)
			return o;
		e = line_at(in, n, b + (long)strlen(XMB_BEGIN), XMB_END);
		if (e < 0)
			return -1;
		e += (long)strlen(XMB_END);
		while (e < n && in[e] != '\n')
			e++;
		if (e < n)
			e++;
		i = e;
		(*had)++;
	}
}

long xmb_text_put(const unsigned char *in, long n, unsigned char *out, long max)
{
	long bl = (long)strlen(xmb_block_early), c, i;
	int had, lf = 0;

	c = xmb_text_cut(in, n, out, max, &had);
	if (c < 0)
		return c;
	if (c > 0 && out[c - 1] != '\n')
	{
		/* the last line gets a line end, in the file's own style: LF if any line ends LF alone, else CRLF */
		for (i = 0; i < c; i++)
			if (out[i] == '\n' && (i == 0 || out[i - 1] != '\r'))
				lf = 1;
		if (c + 2 > max)
			return -2;
		if (!lf)
			out[c++] = '\r';
		out[c++] = '\n';
	}
	if (c + bl > max)
		return -2;
	memcpy(out + c, xmb_block_early, (size_t)bl);
	return c + bl;
}

static int blank(const unsigned char *t, long n)
{
	long i;

	for (i = 0; i < n; i++)
		if (t[i] != ' ' && t[i] != '\t' && t[i] != '\r' && t[i] != '\n')
			return 0;
	return 1;
}

/* ---- files ---- */

/* 1 = path holds exactly n bytes whose sha256 is sha (read back) */
static int verify(const xmb_ops_t *o, const char *path, unsigned long long n, const char *sha)
{
	unsigned char *d = NULL;
	unsigned long long dn = 0;
	char hex[65];
	int r;

	if (o->read(path, &d, &dn) != 0)
		return 0;
	sha_hex(d, dn, hex);
	r = dn == n && !strcmp(hex, sha);
	free(d);
	return r;
}

/* 1 = path holds exactly these bytes (read back) */
static int same(const xmb_ops_t *o, const char *path, const unsigned char *t, unsigned long long n)
{
	unsigned char *d = NULL;
	unsigned long long dn = 0;
	int r;

	if (o->read(path, &d, &dn) != 0)
		return 0;
	r = dn == n && (n == 0 || !memcmp(d, t, (size_t)n));
	free(d);
	return r;
}

/* one of the two shipped files into its place: beside it, read back, renamed in, read back. 0 = done */
static int put_file(const xmb_ops_t *o, const char *path, const unsigned char *d, unsigned long long n, const char *sha)
{
	char tmp[160];

	if (verify(o, path, n, sha))
		return 0;	/* already there */
	snprintf(tmp, sizeof tmp, "%s%s", path, XMB_TMP_SUFFIX);
	if (o->write(tmp, d, n) != 0)
	{
		o->unlink(tmp);
		return -1;
	}
	if (!verify(o, tmp, n, sha))
	{
		o->unlink(tmp);
		return -2;
	}
	if (o->exists(path) && o->unlink(path) != 0)
	{
		o->unlink(tmp);
		return -3;
	}
	if (o->rename(tmp, path) != 0)
	{
		o->unlink(tmp);
		return -4;
	}
	if (!verify(o, path, n, sha))
	{
		o->unlink(path);
		return -5;
	}
	return 0;
}

/* autoexec.bat := t. had_old: the file is there now. 0 = done; otherwise the old file is where it was */
static int swap_script(const xmb_ops_t *o, const unsigned char *t, unsigned long long n, int had_old)
{
	if (o->write(XMB_SCRIPT_NEW, t, n) != 0)
	{
		o->unlink(XMB_SCRIPT_NEW);
		return -1;
	}
	if (!same(o, XMB_SCRIPT_NEW, t, n))
	{
		o->unlink(XMB_SCRIPT_NEW);
		return -2;
	}
	if (had_old && o->rename(XMB_SCRIPT, XMB_SCRIPT_OLD) != 0)
	{
		o->unlink(XMB_SCRIPT_NEW);
		return -3;
	}
	if (o->rename(XMB_SCRIPT_NEW, XMB_SCRIPT) != 0)
	{
		if (had_old)
			o->rename(XMB_SCRIPT_OLD, XMB_SCRIPT);
		o->unlink(XMB_SCRIPT_NEW);
		return -4;
	}
	if (!same(o, XMB_SCRIPT, t, n))
	{
		o->unlink(XMB_SCRIPT);
		if (had_old)
			o->rename(XMB_SCRIPT_OLD, XMB_SCRIPT);
		return -5;
	}
	if (had_old)
		o->unlink(XMB_SCRIPT_OLD);
	return 0;
}

/* a swap the power cut: finished (the new file is in) or undone (the old one back); temporary files go */
void xmb_recover(const xmb_ops_t *o)
{
	if (o->exists(XMB_SCRIPT_OLD))
	{
		if (!o->exists(XMB_SCRIPT))
			logf_(o, "recover: the old autoexec.bat put back", o->rename(XMB_SCRIPT_OLD, XMB_SCRIPT));
		else
			logf_(o, "recover: the old autoexec.bat deleted (the new one was in)", o->unlink(XMB_SCRIPT_OLD));
	}
	if (o->exists(XMB_SCRIPT_NEW))
		o->unlink(XMB_SCRIPT_NEW);
	if (o->exists(XMB_MODULE XMB_TMP_SUFFIX))
		o->unlink(XMB_MODULE XMB_TMP_SUFFIX);
	if (o->exists(XMB_FONT XMB_TMP_SUFFIX))
		o->unlink(XMB_FONT XMB_TMP_SUFFIX);
}

/* ---- the gate ---- */

static int webman_there(const xmb_ops_t *o)
{
	int i;

	if (o->exists(XMB_WM_PLUGIN))
		return 1;
	for (i = 0; boot_lists[i]; i++)
	{
		unsigned char *d = NULL;
		unsigned long long n = 0;
		char *t;
		int hit;

		if (o->read(boot_lists[i], &d, &n) != 0)
			continue;
		t = malloc(n + 1);
		if (t)
		{
			memcpy(t, d, (size_t)n);
			t[n] = 0;
		}
		hit = t && strstr(t, "webftp_server") != NULL;
		free(t);
		free(d);
		if (hit)
			return 1;
	}
	return 0;
}

int xmb_gate(const xmb_ops_t *o)
{
	const xmb_vsh_t *v = o->pins->vsh;
	unsigned long long sz = 0, n = 0;
	unsigned char *d = NULL;
	char hex[65];
	int i, sized = 0, ok = 0;

	if (!webman_there(o))
		return XG_WEBMAN;	/* a block: without webMAN autoexec.bat never runs (vsh.self not hashed) */
	if (o->size(XMB_VSH, &sz) != 0)
		return XG_VSH;
	for (i = 0; v[i].sha; i++)
		if (v[i].size == sz)
			sized = 1;
	if (!sized)
		return XG_VSH;	/* no build of that size: not hashed */
	if (o->read(XMB_VSH, &d, &n) != 0)
		return XG_VSH;
	sha_hex(d, n, hex);
	free(d);
	for (i = 0; v[i].sha; i++)
		if (v[i].size == n && !strcmp(v[i].sha, hex))
			ok = 1;
	return ok ? XG_OK : XG_VSH;
}

const char *xmb_gate_why(int gate)
{
	return gate == XG_OK ? "" : gate == XG_WEBMAN ? "Not available: webMAN MOD is needed (without it autoexec.bat never runs)."
		: "Only tested on 4.93 CEX Cobra 8.5 (Evilnat): On shows a warning first.";
}

/* ---- the state, On, Off ---- */

static int has_block(const xmb_ops_t *o)
{
	unsigned char *d = NULL;
	unsigned long long n = 0;
	int r;

	if (o->read(XMB_SCRIPT, &d, &n) != 0)
		return 0;
	r = line_at(d, (long)n, 0, XMB_BEGIN) >= 0;
	free(d);
	return r;
}

int xmb_state(const xmb_ops_t *o)
{
	if (!has_block(o) || !o->exists(XMB_MODULE))
		return 0;
	return o->exists(XMB_MARKER) ? 2 : 1;
}

/* a shipped file, whole and pinned: 0, with *d malloc'd */
static int load_pinned(const xmb_ops_t *o, const char *path, const char *sha, unsigned long long size, unsigned char **d,
	unsigned long long *n)
{
	char hex[65];

	*d = NULL;
	if (o->read(path, d, n) != 0)
		return -1;
	sha_hex(*d, *n, hex);
	if (*n != size || strcmp(hex, sha))
	{
		free(*d);
		*d = NULL;
		return -2;
	}
	return 0;
}

int xmb_on(const xmb_ops_t *o, int gate, int confirmed, char *msg, int n)
{
	const xmb_pins_t *p = o->pins;
	unsigned char *mod = NULL, *font = NULL, *old = NULL, *out = NULL;
	unsigned long long mn = 0, fn = 0, on = 0;
	long tn;
	int had_old, r = 0;

	if (gate == XG_WEBMAN)
	{
		snprintf(msg, n, "%s", xmb_gate_why(gate));
		return -1;
	}
	if (gate == XG_VSH && !confirmed)
	{
		snprintf(msg, n, "Untested system software: On needs a yes to the warning first.");
		return -9;
	}
	xmb_recover(o);
	if (load_pinned(o, XMB_SRC_MODULE, p->module_sha, p->module_size, &mod, &mn)
	    || load_pinned(o, XMB_SRC_FONT, p->font_sha, p->font_size, &font, &fn))
	{
		snprintf(msg, n, "This Prism is missing its face files (or they are not the tested build): reinstall the .pkg.");
		r = -2;
		goto done;
	}
	had_old = o->exists(XMB_SCRIPT);
	if (had_old && o->read(XMB_SCRIPT, &old, &on) != 0)
	{
		snprintf(msg, n, "Nothing changed: /dev_hdd0/autoexec.bat could not be read.");
		r = -8;
		goto done;
	}
	if (on > XMB_SCRIPT_MAX)
	{
		snprintf(msg, n, "Nothing changed: /dev_hdd0/autoexec.bat is over %d KB.", XMB_SCRIPT_MAX / 1024);
		r = -4;
		goto done;
	}
	out = malloc(XMB_SCRIPT_MAX + 4096);
	tn = out ? xmb_text_put(old, had_old ? (long)on : 0, out, XMB_SCRIPT_MAX + 4096) : -2;
	if (tn < 0)
	{
		snprintf(msg, n, tn == -1 ? "Nothing changed: /dev_hdd0/autoexec.bat has a Prism begin line with no end line."
			: "Nothing changed: /dev_hdd0/autoexec.bat is too big.");
		r = tn == -1 ? -3 : -4;
		goto done;
	}
	r = put_file(o, XMB_FONT, font, fn, p->font_sha);
	logf_(o, "on: font", r);
	if (!r)
	{
		r = put_file(o, XMB_MODULE, mod, mn, p->module_sha);
		logf_(o, "on: module", r);
	}
	if (r)
	{
		snprintf(msg, n, "Could not write the face's files to /dev_hdd0/plugins (%d). autoexec.bat is unchanged.", r);
		r = -5;
		goto done;
	}
	if (o->exists(XMB_MARKER))
	{
		o->rmdir(XMB_MARKER);
		if (o->exists(XMB_MARKER))
		{
			snprintf(msg, n, "Could not remove %s: the face would not load. autoexec.bat is unchanged.", XMB_MARKER);
			r = -6;
			goto done;
		}
	}
	if (!had_old || on != (unsigned long long)tn || memcmp(old, out, (size_t)tn))
	{
		if (had_old && !o->exists(XMB_SCRIPT_BACKUP))
			o->write(XMB_SCRIPT_BACKUP, old, on);
		r = swap_script(o, out, (unsigned long long)tn, had_old);
		logf_(o, "on: autoexec.bat", r);
		if (r)
		{
			snprintf(msg, n, "Could not write /dev_hdd0/autoexec.bat (%d): it is as it was.", r);
			r = -7;
			goto done;
		}
	}
	snprintf(msg, n, "On from the next console start. " XMB_L1_LINE);
done:
	free(mod);
	free(font);
	free(old);
	free(out);
	return r;
}

int xmb_off(const xmb_ops_t *o, char *msg, int n)
{
	unsigned char *old = NULL, *out = NULL;
	unsigned long long on = 0;
	long tn = 0;
	int had = 0, r = 0, any = 0;

	xmb_recover(o);
	if (o->exists(XMB_SCRIPT) && o->read(XMB_SCRIPT, &old, &on) != 0)
		r = -8;	/* left alone: the files below still go, so nothing is loaded */
	else if (old)
	{
		out = malloc(on + 1);
		tn = out ? xmb_text_cut(old, (long)on, out, (long)on, &had) : -2;
		if (tn < 0)
			r = -3;	/* left alone: the files below still go, so nothing is loaded */
		else if (had)
		{
			any = 1;
			if (blank(out, tn))
				r = o->unlink(XMB_SCRIPT) == 0 ? 0 : -4;
			else
				r = swap_script(o, out, (unsigned long long)tn, 1);
			logf_(o, "off: autoexec.bat", r);
		}
	}
	if (o->exists(XMB_MODULE))
	{
		any = 1;
		o->unlink(XMB_MODULE);
	}
	if (o->exists(XMB_FONT))
	{
		any = 1;
		o->unlink(XMB_FONT);
	}
	if (o->exists(XMB_MARKER))
	{
		any = 1;
		o->rmdir(XMB_MARKER);
	}
	if (!r && (o->exists(XMB_MODULE) || o->exists(XMB_FONT) || o->exists(XMB_MARKER)))
		r = -6;
	logf_(o, "off", r);
	if (r == -3 || r == -8)
		snprintf(msg, n, r == -8 ? "/dev_hdd0/autoexec.bat could not be read: left alone. The face's files are deleted."
			: "Prism's lines in /dev_hdd0/autoexec.bat are not whole: left alone. The face's files are deleted.");
	else if (r == -6)
		snprintf(msg, n, "Off, but a face file in /dev_hdd0/plugins could not be deleted.");
	else if (r)
		snprintf(msg, n, "Could not write /dev_hdd0/autoexec.bat (%d). The face's files are deleted, so it does not load.", r);
	else if (!any)
		snprintf(msg, n, "Off: nothing of the face was on this console.");
	else
		snprintf(msg, n, "Off: the XMB comes up as before from the next console start.");
	free(old);
	free(out);
	return r;
}

void xmb_visit(const xmb_ops_t *o, xmb_view_t *v)
{
	int s;

	v->gate = xmb_gate(o);
	s = xmb_state(o);
	v->on = s == 1;
	v->stopped = s == 2;
}

static void view_state(const xmb_ops_t *o, xmb_view_t *v)
{
	int s = xmb_state(o);

	v->on = s == 1;
	v->stopped = s == 2;
}

/* the row: On -> Off, always. Off (or stopped) -> XMB_ASK: SETTINGS asks, and xmb_confirm does it on Yes. Without webMAN
 * the row only ever takes things out (a half-installed face included). The gate is this visit's answer: no second hash. */
int xmb_toggle(const xmb_ops_t *o, xmb_view_t *v, char *msg, int n)
{
	int r;

	msg[0] = 0;
	if (!v->on && v->gate != XG_WEBMAN)
		return XMB_ASK;
	r = xmb_off(o, msg, n);
	if (!v->on && !r)
	{
		char m[200];

		snprintf(m, sizeof m, "%s", msg);
		snprintf(msg, n, "%s", strstr(m, "nothing of the face") ? xmb_gate_why(v->gate) : m);
	}
	view_state(o, v);
	return r;
}

int xmb_confirm(const xmb_ops_t *o, xmb_view_t *v, char *msg, int n)
{
	int r = xmb_on(o, v->gate, 1, msg, n);

	view_state(o, v);
	return r;
}

/* XMB_FACE_DEFAULT_ON: once per console, where the gate passes; never again after that (a user's Off stays) */
int xmb_default(const xmb_ops_t *o, int default_on, char *msg, int n)
{
	int g;

	msg[0] = 0;
	if (!default_on || o->exists(XMB_DEFAULT_DONE))
		return 0;
	o->write(XMB_DEFAULT_DONE, (const unsigned char *)"1\n", 2);
	g = xmb_gate(o);
	if (g != XG_OK || xmb_state(o))
		return 0;	/* never on an untested VSH: nobody said yes to the warning */
	return xmb_on(o, g, 0, msg, n);
}

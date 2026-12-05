/* opl_settings.h - the Prism menu's settings channels and a game's own settings (2026-11-29, Prism menu on the
 * OPL engine, launcher/DESIGN.md section 0). Included by main.c in the PRISM_OPL build only, after mcard.h.
 *
 * Everything is kept in OPL's OWN files and keys on the memory card, so OPL for Prism (the engine) applies them as
 * they are and Prism's PS3 app can see which games have their own settings (lr/opl/ps3side/ps2mc_read.c):
 *   /OPL/conf_prism_game.cfg       the defaults for every game (GSM, cheats, the game's own system settings)
 *   /OPL/PRISMCFG/<id>.cfg         one game's own settings; "$GSMSource" / "$CheatsSource" present = its own
 * Keys this menu does not know are kept as they are. Lines are written as OPL writes them ("key=value\r\n").
 * The card: the one holding OPL's folder (slot 1 first), as OPL's "mc?" picks it. Licence: GPL-3.0, as the menu. */

#define CFG_MAX		48

typedef struct
{
	char k[32];
	char v[48];
} kv_t;

typedef struct
{
	kv_t e[CFG_MAX];
	int n;
	char path[64];
	int loaded;
} cfg_t;

static cfg_t cfg_all, cfg_game;
static int opl_port = -1;
static unsigned char cfg_buf[4096] __attribute__((aligned(64)));

/* the memory card server allows file calls on a card only after mcGetInfo has seen it (PC stand-in 11-29: a
 * create without it failed with -13); this asks again before every load and save, as the saves channel does */
static int cfg_seen(int port)
{
	int type = 0, fr = 0, fmt = 0, r;

	mcGetInfo(port, 0, &type, &fr, &fmt);
	r = mc_wait();
	return r >= -1 && type == MC_TYPE_PS2 && fmt;	/* -1 = a card put in since the last call: fine */
}

static int cfg_card(void)
{
	static sceMcTblGetDir t[2] __attribute__((aligned(64)));
	int port;

	if (opl_port >= 0)
	{
		cfg_seen(opl_port);
		return opl_port;
	}
	for (port = 0; port < 2; port++)
	{
		if (!cfg_seen(port))
			continue;
		mcGetDir(port, 0, "/OPL", 0, 1, t);
		if (mc_wait() > 0)
			return opl_port = port;
	}
	cfg_seen(0);
	return opl_port = 0;	/* no OPL folder yet: made on the first save, in slot 1 */
}

static void cfg_load(cfg_t *c, const char *path)
{
	int port = cfg_card(), fd, n, i;
	char *p, *e;

	memset(c, 0, sizeof *c);
	snprintf(c->path, sizeof c->path, "%s", path);
	c->loaded = 1;
	mcOpen(port, 0, path, 1);
	fd = mc_wait();
	if (fd < 0)
		return;
	mcRead(fd, cfg_buf, sizeof cfg_buf - 1);
	n = mc_wait();
	mcClose(fd);
	mc_wait();
	if (n <= 0)
		return;
	cfg_buf[n] = 0;
	for (p = (char *)cfg_buf; *p && c->n < CFG_MAX; p = e)
	{
		char *eq;

		for (e = p; *e && *e != '\n'; e++)
			;
		if (*e)
			*e++ = 0;
		i = strlen(p);
		if (i && p[i - 1] == '\r')
			p[i - 1] = 0;
		eq = strchr(p, '=');
		if (!eq || eq == p)
			continue;
		*eq = 0;
		snprintf(c->e[c->n].k, sizeof c->e[0].k, "%s", p);
		snprintf(c->e[c->n].v, sizeof c->e[0].v, "%s", eq + 1);
		c->n++;
	}
}

static const char *cfg_get(const cfg_t *c, const char *k)
{
	int i;

	for (i = 0; i < c->n; i++)
		if (!strcmp(c->e[i].k, k))
			return c->e[i].v;
	return NULL;
}

static int cfg_int(const cfg_t *c, const char *k, int def)
{
	const char *v = cfg_get(c, k);

	return v ? atoi(v) : def;
}

static void cfg_set(cfg_t *c, const char *k, int val)
{
	int i;

	for (i = 0; i < c->n; i++)
		if (!strcmp(c->e[i].k, k))
			break;
	if (i == c->n)
	{
		if (c->n >= CFG_MAX)
			return;
		snprintf(c->e[c->n++].k, sizeof c->e[0].k, "%s", k);
	}
	snprintf(c->e[i].v, sizeof c->e[0].v, "%d", val);
}

static void cfg_del(cfg_t *c, const char *k)
{
	int i;

	for (i = 0; i < c->n; i++)
	{
		if (!strcmp(c->e[i].k, k))
		{
			c->e[i] = c->e[--c->n];
			return;
		}
	}
}

/* Writes the whole file again (deleted first: an open with "create" does not shorten a file). 0 = written. */
static int cfg_save(cfg_t *c)
{
	int port = cfg_card(), fd, i, len = 0, r;

	for (i = 0; i < c->n; i++)
		len += snprintf((char *)cfg_buf + len, sizeof cfg_buf - len, "%s=%s\r\n", c->e[i].k, c->e[i].v);
	mcMkDir(port, 0, "/OPL");
	mc_wait();
	if (!strncmp(c->path, "/OPL/PRISMCFG/", 14))
	{
		mcMkDir(port, 0, "/OPL/PRISMCFG");
		mc_wait();
	}
	mcDelete(port, 0, c->path);
	mc_wait();
	if (!c->n)
		return 0;	/* nothing of its own left: no file */
	mcOpen(port, 0, c->path, 2 | 0x200);
	fd = mc_wait();
	if (fd < 0)
	{
		printf("PRISMUI: cannot create %s on mc%d (%d)\n", c->path, port, fd);
		return -1;
	}
	mcWrite(fd, cfg_buf, len);
	r = mc_wait();
	mcClose(fd);
	mc_wait();
	printf("PRISMUI: saved %s on mc%d (%d bytes, %d keys)\n", c->path, port, r, c->n);
	return r == len ? 0 : -1;
}

/* ---- what can be set (OPL's own lists, OPL @ b3a2199: guigame.c, dialogs.c) ---- */

static const char *const gsm_modes[] = {
	"NTSC", "NTSC, not interlaced", "PAL", "PAL, not interlaced", "PAL at 60 Hz", "PAL at 60 Hz, not interlaced",
	"PS1 NTSC (480p)", "PS1 PAL (576p)", "480p, 60 Hz", "576p, 50 Hz", "720p, 60 Hz", "1080i, 60 Hz",
	"1080i, 60 Hz, not interlaced", "VGA 640x480, 60 Hz", "VGA 640x480, 72 Hz", "VGA 640x480, 75 Hz",
	"VGA 640x480, 85 Hz", "VGA 640x960i, 60 Hz", "VGA 800x600, 56 Hz", "VGA 800x600, 60 Hz", "VGA 800x600, 72 Hz",
	"VGA 800x600, 75 Hz", "VGA 800x600, 85 Hz", "VGA 1024x768, 60 Hz", "VGA 1024x768, 70 Hz", "VGA 1024x768, 75 Hz",
	"VGA 1024x768, 85 Hz", "VGA 1280x1024, 60 Hz", "VGA 1280x1024, 75 Hz", NULL };
static const char *const off_on[] = { "Off", "On", NULL };
/* G10f: what the PS3 does with the PS2 picture (lr/re_notes/gxemu_video_out_2026-11-29.md; applied by the helper) */
static const char *const ps3_outs[] = { "The PS3's setting", "1080p", "1080i", "720p", "As the PS2 sends it", NULL };
static const char *const ps3_fits[] = { "The PS3's setting", "Keep 4:3", "Fill the screen", NULL };
static const char *const ps3_smooth[] = { "The PS3's setting", "Off", "On", NULL };
static const char *const cheat_modes[] = { "Every code", "Codes I pick", NULL };
static const char *const langs[] = { "Japanese", "English", "French", "Spanish", "German", "Italian", "Dutch",
	"Portuguese", "The console's", NULL };
static const char *const aspects[] = { "4:3", "Full screen", "16:9", "The console's", NULL };
static const char *const vouts[] = { "RGB", "Component (YPbPr)", "The console's", NULL };
static const char *const sources[] = { "Same as every game", "This game's own", NULL };
static const char *const compat_names[6] = { "Accurate reads", "Synchronous mode", "Unhook syscalls", "Skip videos",
	"Emulate DVD-DL", "Disable IGR" };

enum { IT_LIST, IT_INT, IT_SOURCE, IT_COMPAT, IT_START };
enum { G_NONE, G_GSM, G_CHEAT };

typedef struct
{
	const char *label;
	const char *key;
	int type, group;
	const char *const *names;
	int lo, hi;		/* IT_INT: range; IT_COMPAT: lo = the bit */
} item_t;

#define GSM_ITEMS \
	{ "GSM (the video mode forcer)", "$EnableGSM", IT_LIST, G_GSM, off_on, 0, 0 }, \
	{ "Video mode", "$GSMVMode", IT_LIST, G_GSM, gsm_modes, 0, 0 }, \
	{ "Picture across (H-POS)", "$GSMXOffset", IT_INT, G_GSM, NULL, -100, 100 }, \
	{ "Picture up / down (V-POS)", "$GSMYOffset", IT_INT, G_GSM, NULL, -100, 100 }, \
	{ "Emulate field flipping", "$GSMFIELDFix", IT_LIST, G_GSM, off_on, 0, 0 }, \
	{ "PS3 output", "$PrismOutput", IT_LIST, G_GSM, ps3_outs, 0, 0 }, \
	{ "Picture fit", "$PrismFit", IT_LIST, G_GSM, ps3_fits, 0, 0 }, \
	{ "Smoothing", "$PrismSmooth", IT_LIST, G_GSM, ps3_smooth, 0, 0 }
#define CHEAT_ITEMS \
	{ "Cheats", "$EnableCheat", IT_LIST, G_CHEAT, off_on, 0, 0 }, \
	{ "Which codes", "$CheatMode", IT_LIST, G_CHEAT, cheat_modes, 0, 0 }

static const item_t set_video[] = { GSM_ITEMS };
static const item_t set_cheats[] = { CHEAT_ITEMS };
static const item_t set_support[] = {
	{ "Set the game's own system settings", "$OSDSettingsEnable", IT_LIST, G_NONE, off_on, 0, 0 },
	{ "Language", "$CustomLanguageValue", IT_LIST, G_NONE, langs, 0, 0 },
	{ "TV shape", "$OSDAspectRatio", IT_LIST, G_NONE, aspects, 0, 0 },
	{ "Video output", "$OSDVideoMode", IT_LIST, G_NONE, vouts, 0, 0 },
};
static const item_t set_game[] = {
	{ "Start the game", NULL, IT_START, G_NONE, NULL, 0, 0 },
	{ "GSM / video", "$GSMSource", IT_SOURCE, G_GSM, sources, 0, 0 },
	GSM_ITEMS,
	{ "Cheats", "$CheatsSource", IT_SOURCE, G_CHEAT, sources, 0, 0 },
	CHEAT_ITEMS,
	{ "Accurate reads (mode 1)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 0, 0 },
	{ "Synchronous mode (mode 2)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 1, 0 },
	{ "Unhook syscalls (mode 3)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 2, 0 },
	{ "Skip videos (mode 4)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 3, 0 },
	{ "Emulate DVD-DL (mode 5)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 4, 0 },
	{ "Disable IGR (mode 6)", "$Compatibility", IT_COMPAT, G_NONE, off_on, 5, 0 },
};

static int in_set;			/* 0, or which screen: */
enum { SET_VIDEO = 1, SET_CHEATS, SET_SUPPORT, SET_GAME };
static int set_row, set_top, set_gi = -1, set_dirty;

static const item_t *set_items(int *n)
{
	switch (in_set)
	{
	case SET_VIDEO:
		*n = sizeof set_video / sizeof set_video[0];
		return set_video;
	case SET_CHEATS:
		*n = sizeof set_cheats / sizeof set_cheats[0];
		return set_cheats;
	case SET_SUPPORT:
		*n = sizeof set_support / sizeof set_support[0];
		return set_support;
	default:
		*n = sizeof set_game / sizeof set_game[0];
		return set_game;
	}
}

static const char *const source_key[3] = { NULL, "$GSMSource", "$CheatsSource" };

static int game_own(int group)
{
	return group != G_NONE && cfg_get(&cfg_game, source_key[group]) != NULL;
}

static int names_count(const char *const *names)
{
	int i = 0;

	while (names[i])
		i++;
	return i;
}

/* a key that is not in the file: OPL's own default ("the console's" for the system-settings lists) */
static int item_default(const item_t *it)
{
	if (it->names == langs)
		return 8;
	if (it->names == aspects)
		return 3;
	if (it->names == vouts)
		return 2;
	return 0;
}

/* the value a row shows: a game's own, or every game's */
static int item_value(const item_t *it)
{
	if (in_set != SET_GAME)
		return cfg_int(&cfg_all, it->key, item_default(it));
	if (it->type == IT_SOURCE)
		return game_own(it->group);
	if (it->type == IT_COMPAT)
		return (cfg_int(&cfg_game, it->key, 0) >> it->lo) & 1;
	if (it->group != G_NONE && !game_own(it->group))
		return cfg_int(&cfg_all, it->key, item_default(it));
	return cfg_int(&cfg_game, it->key, item_default(it));
}

/* the GSM / cheat keys of one group, copied from every game's settings when a game takes its own */
static void game_take_own(int group)
{
	int n, i;
	const item_t *its = set_items(&n);

	cfg_set(&cfg_game, source_key[group], 1);
	for (i = 0; i < n; i++)
		if (its[i].group == group && its[i].type != IT_SOURCE)
			cfg_set(&cfg_game, its[i].key, cfg_int(&cfg_all, its[i].key, 0));
}

static void game_drop_own(int group)
{
	int n, i;
	const item_t *its = set_items(&n);

	cfg_del(&cfg_game, source_key[group]);
	for (i = 0; i < n; i++)
		if (its[i].group == group && its[i].type != IT_SOURCE)
			cfg_del(&cfg_game, its[i].key);
}

static void item_change(const item_t *it, int d)
{
	cfg_t *c = in_set == SET_GAME ? &cfg_game : &cfg_all;
	int v = item_value(it);

	set_dirty = 1;
	if (it->type == IT_SOURCE)
	{
		if (v)
			game_drop_own(it->group);
		else
			game_take_own(it->group);
		return;
	}
	if (it->type == IT_COMPAT)
	{
		int m = cfg_int(c, it->key, 0) ^ (1 << it->lo);

		if (m)
			cfg_set(c, it->key, m);
		else
			cfg_del(c, it->key);
		return;
	}
	printf("PRISMUI: settings: %s (%s) %+d\n", it->label, it->key, d);
	if (in_set == SET_GAME && it->group != G_NONE && !game_own(it->group))
		game_take_own(it->group);	/* changing a GSM / cheat line gives the game its own settings */
	if (it->type == IT_INT)
	{
		v += d;
		v = v < it->lo ? it->lo : v > it->hi ? it->hi : v;
	}
	else
	{
		int k = names_count(it->names);

		v = (v + d + k) % k;
	}
	cfg_set(c, it->key, v);
}

static void set_open(int which, int gi)
{
	char path[64];

	printf("PRISMUI: settings screen %d (game %d)\n", which, gi);
	in_set = which;
	at_home = 0;
	set_row = set_top = 0;
	set_dirty = 0;
	set_gi = gi;
	cfg_load(&cfg_all, "/OPL/conf_prism_game.cfg");
	if (which == SET_GAME)
	{
		snprintf(path, sizeof path, "/OPL/PRISMCFG/%s.cfg", games[gi].id);
		cfg_load(&cfg_game, path);
	}
}

/* leaving a settings screen saves what changed. 0 = saved (or nothing to save). */
static int set_close(void)
{
	int r = 0;

	if (set_dirty)
		r = cfg_save(in_set == SET_GAME ? &cfg_game : &cfg_all);
	printf("PRISMUI: settings closed (changed %d, save %d)\n", set_dirty, r);
	set_dirty = 0;
	return r;
}

#define SET_ROWS	9

static void draw_set(void)
{
	static const char *const title[5] = { "", "GSM / VIDEO", "CHEATS", "SUPPORT", "THIS GAME" };
	char val[64], head[120];
	int n, i, y;
	const item_t *its = set_items(&n);

	if (in_set == SET_GAME && set_gi >= 0)
		top_bar(games[set_gi].shown);
	else
		top_bar(title[in_set]);
	if (set_row < set_top)
		set_top = set_row;
	if (set_row >= set_top + SET_ROWS)
		set_top = set_row - SET_ROWS + 1;
	if (in_set == SET_GAME)
		snprintf(head, sizeof head, "%s   " DOT "   settings for this game only", games[set_gi].id);
	else
		snprintf(head, sizeof head, "Used by every game without its own settings");
	text(F_SMALL, LEFT, 86, DIM, head);

	for (i = set_top, y = 112; i < n && i < set_top + SET_ROWS; i++, y += 28)
	{
		const item_t *it = &its[i];
		int chosen = i == set_row, v = it->type == IT_START ? 0 : item_value(it);
		int faint = in_set == SET_GAME && it->group != G_NONE && it->type != IT_SOURCE && !game_own(it->group);

		if (chosen)
		{
			rect(LEFT - 8, y - 4, RIGHT + 8, y + 22, RGBA(0x14, 0x1E, 0x4A, 0x78));
			frame_rect(LEFT - 8, y - 4, RIGHT + 8, y + 22, 1.0f, GLOW);
		}
		if (it->type == IT_START)
		{
			text(F_BODY, LEFT, y, chosen ? INK : DIM, it->label);
			continue;
		}
		if (it->type == IT_INT)
			snprintf(val, sizeof val, "%+d", v);
		else
			snprintf(val, sizeof val, "%s", it->names[v < names_count(it->names) ? v : 0]);
		{
			/* the value keeps its room on the right; the label is cut to what is left (no overlap) */
			char lab[64];
			int vw = text_w(F_BODY, val, 0);

			fit(lab, sizeof lab, F_BODY, it->label, RIGHT - LEFT - vw - 20);
			text(F_BODY, LEFT, y, chosen ? INK : faint ? FAINT : DIM, lab);
			text(F_BODY, RIGHT - vw, y, chosen ? GLOW : faint ? FAINT : INK, val);
		}
	}
	if (in_set == SET_VIDEO || (in_set == SET_GAME && its[set_row].group == G_GSM))
		text(F_SMALL, LEFT, 372, AMBER, "CECHC / CECHE: 720p and VGA modes freeze games there.");
	else if (in_set == SET_CHEATS || (in_set == SET_GAME && its[set_row].group == G_CHEAT))
		text(F_SMALL, LEFT, 372, DIM, "Cheat files: CHT/<game id>.cht on the card.");

	if (note_frames > 0)
		text_centre(F_SMALL, 320, 352, 0, AMBER, note);
	legend_line();
	i = legend_item(LEFT, IC_CROSS, NULL, its[set_row].type == IT_START ? "Start" : "Change");
	legend_item(i + 24, IC_CIRCLE, NULL, "Back (saves)");
}

/* ---- the home row: PS2 games, then the settings channels where PS1 / PSP / PS3 would be, then the saves ---- */

#define HOME_N	5

static void draw_home(void)
{
	static const char *const name[HOME_N] = { "PS2", "VIDEO", "CHEATS", "SUPPORT", "SAVES" };
	static const char *const what[HOME_N] = { NULL, "GSM", "Codes", "Language, TV", "Copy, delete" };
	char sub[40], cut[40];
	int i;

	top_bar("PRISM");
	text_centre(F_SMALL, 320, 92, 5, DIM, "WHERE TO?");
	for (i = 0; i < HOME_N; i++)
	{
		int chosen = i == home_sel, al = chosen ? 0x80 : 0x48;
		float cx = 72.0f + i * 124.0f, lift = chosen ? 6.0f * fsin(frame / 200.0f) - 6.0f : 0.0f;
		float cy = 208.0f + lift;

		rect(cx - 58.0f, cy - 86.0f, cx + 58.0f, cy + 96.0f, chosen ? RGBA(0x14, 0x1E, 0x4A, 0x78) : RGBA(0x0D, 0x14, 0x33, 0x60));
		frame_rect(cx - 58.0f, cy - 86.0f, cx + 58.0f, cy + 96.0f, chosen ? 2.0f : 1.0f, chosen ? GLOW : LINE);
		if (chosen)
			spectrum_bar(cx - 58.0f, cx + 58.0f, cy + 94.0f, 2.0f, 4, 0x80);
		if (i == 4)
			card_shape(cx, cy - 26.0f, 24.0f, 32.0f, al);
		else if (i == 0)
		{
			disc(cx, cy - 26.0f, 36.0f, 9.0f, al);
			frame_rect(cx - 4.0f, cy - 30.0f, cx + 4.0f, cy - 22.0f, 1.0f, RGBA(0xE9, 0xED, 0xFF, al / 2));
		}
		else
		{
			/* a settings channel: three slider lines */
			int k;

			for (k = 0; k < 3; k++)
			{
				float y = cy - 46.0f + k * 14.0f, kx = cx - 24.0f + ((i * 7 + k * 13) % 5) * 10.0f;

				rect(cx - 30.0f, y, cx + 30.0f, y + 2.0f, RGBA(0xE9, 0xED, 0xFF, al / 2));
				rect(kx - 3.0f, y - 4.0f, kx + 3.0f, y + 6.0f, chosen ? GLOW : RGBA(0xE9, 0xED, 0xFF, al));
			}
		}
		if (i == 0)
		{
			if (st.ok && n_games)
				snprintf(sub, sizeof sub, "%d game%s", n_games, n_games == 1 ? "" : "s");
			else
				snprintf(sub, sizeof sub, "No games found");
		}
		else
			snprintf(sub, sizeof sub, "%s", what[i]);
		/* console run 11-29: words overlapped; every line now fits its tile (108 px) */
		fit(cut, sizeof cut, F_BOLD, name[i], 108);
		text_centre(F_BOLD, (int)cx, (int)cy + 34, 0, chosen ? INK : DIM, cut);
		fit(cut, sizeof cut, F_SMALL, sub, 108);
		text_centre(F_SMALL, (int)cx, (int)cy + 64, 0, chosen ? DIM : FAINT, cut);
	}
	if (note_frames > 0)
		text_centre(F_SMALL, 320, 352, 0, AMBER, note);

	legend_line();
	legend_item(LEFT, IC_CROSS, NULL, "Open");
	if (st.ver[0])
		text(F_SMALL, RIGHT - text_w(F_SMALL, st.ver, 0), 404, FAINT, st.ver);
}

static void home_pad(unsigned pressed)
{
	if (pressed & PAD_LEFT)
		home_sel = home_sel ? home_sel - 1 : HOME_N - 1;
	if (pressed & PAD_RIGHT)
		home_sel = home_sel < HOME_N - 1 ? home_sel + 1 : 0;
	if (pressed & PAD_CROSS)
	{
		if (home_sel == 0)
			at_home = 0;
		else if (home_sel <= 3)
			set_open(SET_VIDEO + home_sel - 1, -1);
		else if (mc_up)
			mc_open();
		else
			say("The memory card modules did not load.");
	}
}

static void start_game(int gi, int force);

static void set_pad(unsigned pressed)
{
	int n;
	const item_t *its = set_items(&n);

	if (pressed & PAD_UP)
		set_row = set_row ? set_row - 1 : n - 1;
	if (pressed & PAD_DOWN)
		set_row = set_row < n - 1 ? set_row + 1 : 0;
	if (its[set_row].type != IT_START)
	{
		if (pressed & PAD_LEFT)
			item_change(&its[set_row], -1);
		if (pressed & (PAD_RIGHT | PAD_CROSS))
			item_change(&its[set_row], 1);
	}
	else if (pressed & PAD_CROSS)
	{
		int gi = set_gi;

		if (set_close())
			say("The settings could not be saved on the memory card.");
		in_set = 0;
		start_game(gi, 0);
		return;
	}
	if (pressed & PAD_CIRCLE)
	{
		if (set_close())
			say("The settings could not be saved on the memory card.");
		if (in_set != SET_GAME)
			at_home = 1;
		in_set = 0;
	}
}

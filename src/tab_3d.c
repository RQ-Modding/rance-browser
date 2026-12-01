/* The 3D tab: the game's 3D models (Data\PolyData in ReignData.red), each drawn as RQ MOD's engine
 * draws it for Rance Quest Magnum, by a copy of its 3D renderer (core/3d/rb3d.h): a monster with the
 * motions a fight plays it with, at the game's 30 frames a second, alone or on one of the game's
 * fight backgrounds with its shadow and the fight's camera; a room with its walk mesh; a fight
 * background; a map's prop. Its facts and textures, a frame saved as PNG, and for Rance Quest Magnum
 * RQ MOD's Lua lines: rq.monster.model for a monster's model, rq.battle.start's background and
 * rq.dungeon.place's look. Its textures as RQ MOD lists them (rq.image.textures), each saved as PNG
 * or as its UV map, and a mod's PNG tried on one as the engine draws it (rq.image.texture), with the
 * Lua lines that put it there. Without the 3D view in the build (its option 3d) the tab is not
 * shown. */
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/file.h"
#include "system4/cg.h"
#include "system4/utfsjis.h"

#include "browser.h"
#include "lua_lines.h"

#ifndef RB_3D

int tab3d_count(void) { return 0; }
void tab_3d(void) { }
void tab3d_select(int i) { (void)i; }
bool tab3d_select_name(const char *name) { (void)name; return false; }
bool tab3d_has_model(const char *kind, const char *folder) { (void)kind; (void)folder; return true; }
bool tab3d_shot(const struct shot3d *s, char *err, size_t n)
{
	(void)s;
	snprintf(err, n, "this build has no 3D view");
	return false;
}
const char *tab3d_error(void) { return ""; }
bool tab3d_save_view(const char *path, char *err, size_t n)
{
	(void)path;
	snprintf(err, n, "this build has no 3D view");
	return false;
}
bool tab3d_texture_line(const char *raw, char *out, size_t n)
{
	(void)raw;
	(void)out;
	(void)n;
	return false;
}
bool tab3d_has_view(void) { return false; }
const char *tab3d_model_folder(int model) { (void)model; return NULL; }
struct thumb *tab3d_model_pic(int model, int px) { (void)model; (void)px; return NULL; }
struct thumb *tab3d_folder_pic(const char *kind, const char *folder, int px) { (void)kind; (void)folder; (void)px; return NULL; }
void tab3d_pics_make(void) { }
bool tab3d_pics_idle(void) { return true; }
void tab3d_open_model(int model) { (void)model; }
bool tab3d_open_file(const char *path)
{
	ui_status("This build has no 3D view: %s does not open", path);
	return false;
}
bool tab3d_file_shot(const char *path, int base, float scale, int room, char *err, size_t n)
{
	(void)path;
	(void)base;
	(void)scale;
	(void)room;
	snprintf(err, n, "this build has no 3D view");
	return false;
}
bool tab3d_open_effect(const char *path)
{
	ui_status("This build has no 3D view: %s does not open", path);
	return false;
}
bool tab3d_effect_shot(const char *path, int frame, bool frame_given, const char *bone, const float *at, char *err,
                       size_t n)
{
	(void)path;
	(void)frame;
	(void)frame_given;
	(void)bone;
	(void)at;
	snprintf(err, n, "this build has no 3D view");
	return false;
}

#else

#include "rb3d.h"
#include "rq_glb.h"
#include "rq_layout.h"
#include "rq_pixels.h"

#define MOT_MISSING (-2)   /* a motion of the game's whose MOT the folder lacks */
#define MAX_ENTRIES 64
#define FPS 30.0           /* the engine moves a motion at 30 frames a second */
/* sel and loaded: the model file of a mod's own (T.file), in the place of a game model; loaded
 * SEL_NEW or SEL_AGAIN: a file just opened, or the one shown read again, for load() to show */
#define SEL_FILE (-2)
#define SEL_NEW (-3)
#define SEL_AGAIN (-4)
#define FX_NONE (-1000)      /* no model: an effect's model not yet known */
#define DEFAULT_BASE 100122       /* a file's base by default: the Cockroach, the first monster met */
#define DEFAULT_FIGHT "bgA_00_douk"   /* the fight background a file first stands on */

/* A motion to play: one of the game's (MonsterInfo's, or a prop's on the map), a MOT whole, or none;
 * for a model file, its animations for the moments of a fight, each whole, or none. */
struct choice {
	char label[320];
	char data[160];    /* the MOT it names (a file's animation), for --motion */
	char name[96];     /* the game's name for it (待機; a file's moment, idle), or "" */
	int mot;           /* the MOT it plays (an index in the model's mots), -1 the rest pose, or MOT_MISSING */
	bool game;         /* played as the game plays it, as below */
	struct rb3d_play play;
};

static const char *const speed_names[] = { "Speed 1", "Speed 1/2", "Speed 1/4", "Speed 1/10" };
static const double speeds[] = { 1, 0.5, 0.25, 0.1 };
enum { UNDER_SQUARES, UNDER_BLACK, UNDER_WHITE, UNDER_COUNT };
static const char *const under_names[UNDER_COUNT] = { "Under it: squares", "Under it: black", "Under it: white" };

static struct {
	bool inited;
	struct rb3d_list l;
	/* the list */
	int kind;               /* the kind shown, or -1 for all */
	char search[96];
	int *idx, n;
	bool dirty, scroll;
	int sel, loaded;        /* a model's index in l.m, or -1 */
	/* the view */
	struct rb3d_view *v;
	bool no_view;           /* it cannot draw here: why says why */
	char why[512];
	int vw, vh;             /* its size */
	bool ok;                /* the model shown is loaded */
	char err[512];          /* what failed for the model shown */
	struct rb3d_info info;
	struct rb3d_draw d;     /* the camera and the toggles */
	bool fight_cam[2];      /* the game's fight camera: [0] a monster on a background, [1] a background */
	int under;
	/* the model shown: its MonsterInfo entries, its motions, its textures */
	int ents[MAX_ENTRIES], nent;
	int entry;              /* the entry shown (its no), or -1 */
	int want_entry;         /* the entry to show when the model picked loads (the Names tab's), or -1 */
	struct choice *ch;
	int nch, cur;
	int *tex, ntex;         /* indexes in G.sets[PK_TEX]: the pictures in its folder */
	/* its textures, as RQ MOD lists them, and what is tried on them (the view's tries) */
	struct rb3d_textures rows;
	bool rows_ok;           /* the folder has a model that reads */
	int *row_pic;           /* each row's picture in G.sets[PK_TEX], or -1 */
	int *other, nother;     /* the folder's pictures no row covers (indexes in G.sets[PK_TEX]) */
	int why_row;            /* the row a refusal is shown under (STAR_ROW: "*"'s), or -1 */
	char refusal[1200];     /* RQ MOD's text for a try it would refuse */
	float col[3];           /* Colours...'s hue, saturation and lightness */
	int warnings_seen;      /* the view's tries' warnings already told */
	struct rb3d_tries *shot_tries;   /* --shot's --texture, handed to the view at the load */
	/* playing */
	bool playing;
	int speed;
	double clock;           /* the view's clock, ms */
	double last;            /* igGetTime at the last frame */
	float frame;            /* the frame the last draw showed */
	/* a fight */
	int fight;              /* the background: a BG model's index, or -1 */
	bool fighting;          /* the view has it */
	/* --shot */
	bool shot;
	int shot_choice, shot_frame;
	bool shot_frame_given;
	bool prefs;
	/* a model of a mod's own, from its glTF file (tab3d_open_file), shown when sel is SEL_FILE */
	struct mod_model file;     /* its path NULL: none open */
	struct mod_model old;      /* the file read before, kept until the view has loaded another model */
	struct rb3d_model fm;      /* the file as the view's code takes a model: its animations as MOTs */
	struct rb3d_entry fe;      /* its place in a fight: the size its Lua line gives, its base's shadow */
	int anim[MOMENT_COUNT];    /* the animation each moment of a fight plays, or -1 */
	bool picked[MOMENT_COUNT]; /* picked here, not taken by its name */
	int base;                  /* the game model (100001...) whose attack effects and shadow it takes */
	bool beside;               /* the base stands beside it in a fight */
	float fscale;              /* the size its Lua line gives it */
	double next_look;          /* igGetTime when the file is next looked at for a change */
	unsigned long long seen;   /* a change seen at the last look: read when it is still there */
	bool file_fight;           /* a file was put in a fight once (the first file opened is) */
	/* a room's file (T.file.room): how the file is read, and what stands on it */
	int room_mode;             /* -1 by the file (a room when it is one), 1 as a room, 0 as a model, 2 as a
	                              layout, 3 as a fight background */
	/* a fight background (a file's, or one of the game's shown alone) */
	bool crowd;                /* a monster on each of its five places */
	int crowd_model;           /* their model (100001...) */
	bool game_color;           /* a game background's row's colour over the fight camera's view */
	struct rb3d_fight_look look;      /* a background file's light, fog and colour, as its line gives them */
	bool look_light, look_ambient;    /* the line gives its light, its ambient (its fog and colour: look's) */
	bool figure;               /* Rance's figure at the start, for the room's size */
	bool shot_top;             /* --shot --room: the room from above, once loaded */
	/* a game's stock room's cells built by RQ MOD's builder in one of its skins, drawn beside it */
	bool side_on;
	int side_pick;             /* the skin (rq_layout_skin's index), or -1 for the room's own */
	bool side_props;           /* with the room's props (in a skin of its family) */
	int side_for;              /* the model (T.loaded) it was built for; -1 none, -2 to build again */
	bool side_ok;              /* built and loaded in v2 */
	char side_err[1200];
	struct rb3d_view *v2;      /* its view, of the first's size, sharing the first's box */
	struct rb3d_layout_result side;   /* the layout built: its room in v2 */
	struct rb3d_room_read side_read;
	char *side_json;           /* the layout's text */
	/* an effect file of a mod's own played on the model shown (tab3d_open_effect) */
	struct mod_effect fx;      /* its path NULL: none open */
	char fx_err[700];          /* why it does not play on the model shown */
	int fx_failed;             /* the model (loaded) it could not be built on, so it is not tried each frame */
	char *fx_bone;             /* the bone its "" places are on (UTF-8), or NULL: the model's place */
	bool fx_at;                /* at a point, not on the model */
	float fx_point[3];
	bool fx_loop;              /* played again after its end */
	double fx_ended;           /* the clock when it ended, or -1 */
	bool fx_shot;              /* --shot 3d --effect: on fx_frame */
	int fx_frame;
	double fx_next_look;
	unsigned long long fx_seen;
	char **fx_bones;           /* the shown model's bones (UTF-8) */
	int fx_nbones, fx_bones_for;
	bool fx_bones_ok;
} T = { .kind = -1, .dirty = true, .sel = -1, .loaded = -1, .entry = -1, .want_entry = -1, .cur = -1, .fight = -1,
        .playing = true, .why_row = -1, .base = DEFAULT_BASE, .beside = true, .fscale = 1, .room_mode = -1,
        .figure = true, .side_pick = -1, .side_props = true, .side_for = -1, .crowd = true, .crowd_model = DEFAULT_BASE,
        .game_color = true, .fx_failed = FX_NONE, .fx_loop = true, .fx_ended = -1, .fx_bones_for = FX_NONE };

static int model_index(int model);
static void base_label(int model, char *out, size_t n);

/* ---- helpers ---- */

static void dim(const char *fmt, ...)
{
	char buf[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	igPushStyleColor_U32(ImGuiCol_Text, igGetColorU32_Col(ImGuiCol_TextDisabled, 1));
	igTextWrapped("%s", buf);
	igPopStyleColor(1);
}

static void red_text(const char *fmt, ...)
{
	char buf[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	igPushStyleColor_Vec4(ImGuiCol_Text, v4(1, 0.45f, 0.4f, 1));
	igTextWrapped("%s", buf);
	igPopStyleColor(1);
}

/* A fact: its name dim, its value beside it. */
static void fact(const char *key, const char *fmt, ...)
{
	char buf[700];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	igTextDisabled("%s", key);
	igSameLine(S(130), -1);
	igTextWrapped("%s", buf);
}

static const char *plural(int n, const char *one, const char *many)
{
	return n == 1 ? one : many;
}

static void init(void)
{
	if (T.inited)
		return;
	T.inited = true;
	rb3d_draw_default(&T.d, RB3D_CHARA);
	T.d.cells = T.d.marks = true;   /* a room's, drawn on a room's file */
	rb3d_fight_look_default(&T.look);
	T.fight_cam[1] = true;   /* a background is seen from where a fight sees it */
	T.under = UNDER_SQUARES;
	if (!G.h.red)
		return;
	struct rb3d_prop_look looks[32];
	int nl = 0;
	if (G.rq && G.prof)
		for (int i = 0; i < G.prof->nlooks && nl < 32; i++, nl++) {
			looks[nl].object = G.prof->looks[i].object;
			looks[nl].name = G.prof->looks[i].name;
		}
	rb3d_list_read(G.h.red, G.dir, looks, nl, &T.l);
}

static void load_prefs(void)
{
	if (T.prefs)
		return;
	T.prefs = true;
	const char *s = settings_get("3d_under");
	if (s && atoi(s) >= 0 && atoi(s) < UNDER_COUNT)
		T.under = atoi(s);
	/* a model file's base: a monster's model of the game's */
	s = settings_get("3d_base");
	if (s && rb3d_list_entry(&T.l, atoi(s)) && atoi(s) > 100000 && model_index(atoi(s)) >= 0)
		T.base = atoi(s);
}

static const struct rb3d_model *shown_model(void)
{
	return T.loaded == SEL_FILE ? &T.fm : T.loaded >= 0 ? &T.l.m[T.loaded] : NULL;
}

static const struct rb3d_entry *shown_entry(void)
{
	return T.loaded == SEL_FILE ? &T.fe : T.entry > 0 ? rb3d_list_entry(&T.l, T.entry) : NULL;
}

/* The model picked: one of the list's, or the file. */
static const struct rb3d_model *sel_model(void)
{
	return T.sel == SEL_FILE ? &T.fm : T.sel >= 0 ? &T.l.m[T.sel] : NULL;
}

/* The warnings the view's tries gave since the last told (a tried file gone or broken since it was
 * tried: the game's picture drawn), each once: on stderr for a shot, else in the status line, after
 * lead when one is given. True when there was one. */
static bool tell_warnings_after(const char *lead)
{
	struct rb3d_tries *t = T.v ? rb3d_view_tries(T.v) : NULL;
	int n = rb3d_tries_warnings(t);
	bool any = n > T.warnings_seen;
	if (any) {
		char text[4096];
		size_t len = 0;
		text[0] = 0;
		if (lead && lead[0])
			len = (size_t)snprintf(text, sizeof text, "%s; ", lead);
		for (int i = T.warnings_seen; i < n; i++) {
			if (T.shot)
				fprintf(stderr, APP_EXE ": warning: %s\n", rb3d_tries_warning(t, i));
			else if (len < sizeof text)
				len += (size_t)snprintf(text + len, sizeof text - len, "%s%s", i > T.warnings_seen ? " · " : "",
				                        rb3d_tries_warning(t, i));
		}
		if (!T.shot)
			ui_status("%s", text);
	}
	T.warnings_seen = n;
	return any;
}

static void tell_warnings(void)
{
	tell_warnings_after(NULL);
}

/* ---- the model's entries, motions and textures (from the list, no GL) ---- */

/* The entries that draw model i: those whose データ is its folder, in Chara first and else in Etc, as
 * the list links them. */
static void find_entries(int i)
{
	const struct rb3d_model *m = &T.l.m[i];
	T.nent = 0;
	for (int no = 0; no < T.l.ne && T.nent < MAX_ENTRIES; no++) {
		const char *poly = T.l.e[no].poly;
		if (!poly || strcasecmp(poly, m->folder))
			continue;
		int k = rb3d_list_find(&T.l, RB3D_CHARA, poly);
		if (k < 0)
			k = rb3d_list_find(&T.l, RB3D_ETC, poly);
		if (k == i)
			T.ents[T.nent++] = no;
	}
}

/* play: as the game plays it, or NULL for the whole MOT round and round. */
static void add_choice(const char *label, const char *data, const char *name, int mot, const struct rb3d_play *play)
{
	struct choice *c = &T.ch[T.nch++];
	snprintf(c->label, sizeof c->label, "%s", label);
	snprintf(c->data, sizeof c->data, "%s", data ? data : "");
	snprintf(c->name, sizeof c->name, "%s", name ? name : "");
	c->mot = mot;
	c->game = play != NULL;
	if (play)
		c->play = *play;
}

/* "攻撃 · gokiburi_kougeki · 1 to 21, once": the frames the game shows and how. */
static void play_label(char *out, size_t n, const char *head, const struct rb3d_play *p, const char *tail)
{
	int first, last;
	rb3d_play_frames(p, &first, &last);
	if (!p->loop && first == last)
		snprintf(out, n, "%s · still on %d%s", head, first, tail);
	else
		snprintf(out, n, "%s · %d to %d, %s%s", head, first, last, p->loop ? "in a loop" : "once", tail);
}

/* The entry's motions as a fight plays them (or a prop's as the map shows it), each MOT of the folder
 * whole, and the rest pose. */
static void make_choices(const struct rb3d_model *m)
{
	const struct rb3d_entry *e = shown_entry();
	free(T.ch);
	T.ch = xcalloc(m->nmots + (e ? e->nmotions : 0) + 2, sizeof *T.ch);
	T.nch = 0;
	char head[256], label[320];
	struct rb3d_play p;
	if (e) {
		for (int i = 0; i < e->nmotions; i++) {
			const struct rb3d_motion *mo = &e->motions[i];
			int k = rb3d_model_mot(m, mo->data);
			rb3d_fight_play(mo, &p);
			snprintf(head, sizeof head, "%s · %s", mo->name[0] ? mo->name : "(no name)", mo->data);
			play_label(label, sizeof label, head, &p, k < 0 ? " (its MOT is not in the folder)" : "");
			add_choice(label, mo->data, mo->name, k < 0 ? MOT_MISSING : k, &p);
		}
	}
	if (!(e && e->nmotions) && m->object >= 0 && m->nmots) {
		int k = rb3d_model_mot(m, m->folder);
		if (k < 0)
			k = 0;
		rb3d_map_play(m, &p);
		snprintf(head, sizeof head, "On the map · %s", m->mots[k]);
		play_label(label, sizeof label, head, &p, "");
		add_choice(label, m->mots[k], "", k, &p);
	}
	for (int i = 0; i < m->nmots; i++) {
		snprintf(label, sizeof label, "%s · the whole file", m->mots[i]);
		add_choice(label, m->mots[i], "", i, NULL);
	}
	add_choice(m->nmots ? "None: the rest pose" : "None", "none", "", -1, NULL);
}

static int first_playable(void)
{
	for (int c = 0; c < T.nch; c++)
		if (T.ch[c].mot != MOT_MISSING)
			return c;
	return T.nch - 1;
}

/* --motion: a MOT's name or the game's name for a motion; the game's first, then the MOTs whole. */
static int choice_named(const char *name)
{
	for (int c = 0; c < T.nch; c++)
		if (T.ch[c].game && (!strcasecmp(T.ch[c].data, name) || (T.ch[c].name[0] && !strcmp(T.ch[c].name, name))))
			return c;
	for (int c = 0; c < T.nch; c++)
		if (!T.ch[c].game && !strcasecmp(T.ch[c].data, name))
			return c;
	return -1;
}

/* A model file's choices: its animation for each moment of a fight as the fight plays it (the idle
 * round all its frames, the others once; a big attack of none plays the attack, as the game plays its
 * own monsters'), each animation whole, and the rest pose. */
static void make_file_choices(void)
{
	const struct mod_model *f = &T.file;
	free(T.ch);
	T.ch = xcalloc(f->nanims + MOMENT_COUNT + 2, sizeof *T.ch);
	T.nch = 0;
	if (f->room || f->background) {
		add_choice("None", "none", "", -1, NULL);   /* a room's animations are left out, a background's not played */
		return;
	}
	char head[240], label[sizeof T.ch[0].label];
	for (int k = 0; k < MOMENT_COUNT; k++) {
		int a = T.anim[k];
		bool borrowed = a < 0 && k == MOMENT_BIG_ATTACK && T.anim[MOMENT_ATTACK] >= 0;
		if (borrowed)
			a = T.anim[MOMENT_ATTACK];
		if (a < 0 || a >= f->nanims) {
			if (moments[k].needed) {
				snprintf(label, sizeof label, "%s · no animation", moments[k].title);
				add_choice(label, moments[k].key, moments[k].key, MOT_MISSING, NULL);
			}
			continue;
		}
		struct rb3d_motion mo = { 0 };
		mo.slot = moments[k].slot;
		mo.loop = k == MOMENT_IDLE;
		mo.end = mo.loop_end = f->anim_frames[a] > 0 ? f->anim_frames[a] - 1 : 0;
		struct rb3d_play p;
		rb3d_fight_play(&mo, &p);
		snprintf(head, sizeof head, "%s · %s%s", moments[k].title, f->anim_names[a], borrowed ? " (the attack's)" : "");
		play_label(label, sizeof label, head, &p, "");
		add_choice(label, f->anim_names[a], moments[k].key, a, &p);
	}
	for (int i = 0; i < f->nanims; i++) {
		snprintf(label, sizeof label, "%s · the whole animation", f->anim_names[i]);
		add_choice(label, f->anim_names[i], "", i, NULL);
	}
	add_choice(f->nanims ? "None: the rest pose" : "None", "none", "", -1, NULL);
}

/* The leaf of a path (after its last \ or /). */
static const char *leaf_of(const char *path)
{
	const char *a = strrchr(path, '\\'), *b = strrchr(path, '/');
	const char *s = a > b ? a : b;
	return s ? s + 1 : path;
}

/* Whether the folder's picture pe (a file of the model's folder) is row r's file, or one of its frames. */
static bool row_covers(const struct rb3d_texture *r, const struct pic_entry *pe, bool *frame)
{
	const char *leaf = leaf_of(pe->raw);
	*frame = false;
	if (!strcasecmp(leaf, r->raw))
		return true;
	char base[256];
	int k = rb3d_texture_frame(leaf, base, sizeof base);
	if (k > 0 && k < r->frames && !strcasecmp(base, r->raw)) {
		*frame = true;
		return true;
	}
	return false;
}

static void list_textures(const struct rb3d_model *m)
{
	/* The 3D textures' folders are Data\PolyData's four, in the same order (TEX_CHARA... and
	 * RB3D_CHARA...). */
	struct pic_set *s = &G.sets[PK_TEX];
	free(T.tex);
	T.tex = xmalloc((s->n ? s->n : 1) * sizeof *T.tex);
	T.ntex = 0;
	for (int i = 0; i < s->n; i++)
		if (s->e[i].folder == m->kind && s->e[i].group && !strcasecmp(s->e[i].group, m->folder))
			T.tex[T.ntex++] = i;
	/* the rows, RQ MOD's (no GL), and the picture each one's file is */
	rb3d_textures_free(&T.rows);
	T.rows_ok = G.h.red && rb3d_textures(G.h.red, m->path, &T.rows);
	free(T.row_pic);
	T.row_pic = xmalloc((T.rows.n ? T.rows.n : 1) * sizeof *T.row_pic);
	free(T.other);
	T.other = xmalloc((T.ntex ? T.ntex : 1) * sizeof *T.other);
	T.nother = 0;
	for (int r = 0; r < T.rows.n; r++)
		T.row_pic[r] = -1;
	for (int k = 0; k < T.ntex; k++) {
		const struct pic_entry *pe = &s->e[T.tex[k]];
		bool covered = false;
		for (int r = 0; r < T.rows.n; r++) {
			bool frame;
			if (row_covers(&T.rows.t[r], pe, &frame)) {
				covered = true;
				if (!frame && T.row_pic[r] < 0)
					T.row_pic[r] = T.tex[k];
			}
		}
		if (!covered)
			T.other[T.nother++] = T.tex[k];
	}
	T.why_row = -1;
	T.refusal[0] = 0;
}

/* ---- the view ---- */

static bool ensure_view(int w, int h)
{
	if (T.v)
		return true;
	if (T.no_view || !G.f.red)
		return false;
	T.v = rb3d_view_new(G.f.red, w, h, T.why, sizeof T.why);
	if (!T.v) {
		T.no_view = true;
		return false;
	}
	T.vw = w;
	T.vh = h;
	return true;
}

static void reset_camera(void)
{
	const struct rb3d_model *m = shown_model();
	struct rb3d_draw d;
	rb3d_draw_default(&d, m ? m->kind : RB3D_CHARA);
	T.d.yaw = d.yaw;
	T.d.pitch = d.pitch;
	T.d.zoom = d.zoom;
	T.d.pan_x = d.pan_x;
	T.d.pan_y = d.pan_y;
	T.d.fov = d.fov;
	if (m && m->kind == RB3D_BG)
		T.fight_cam[1] = true;
}

/* Which fight camera applies: 0 a monster on a background, 1 a background alone, -1 none. */
static int fight_ctx(void)
{
	const struct rb3d_model *m = shown_model();
	if (!m)
		return -1;
	if (m->kind == RB3D_BG)
		return 1;
	if (m->kind == RB3D_CHARA && T.fighting)
		return 0;
	return -1;
}

static bool fight_camera_now(void)
{
	int c = fight_ctx();
	return c >= 0 && T.fight_cam[c];
}

static bool has_motion(void)
{
	return T.ok && T.cur >= 0 && T.cur < T.nch && T.ch[T.cur].mot >= 0 && rb3d_view_mot_frames(T.v) > 0;
}

/* The frames the motion shown runs through. */
static void frame_range(int *lo, int *hi)
{
	*lo = *hi = 0;
	if (!has_motion())
		return;
	const struct choice *c = &T.ch[T.cur];
	if (c->game) {
		rb3d_play_frames(&c->play, lo, hi);
	} else {
		*hi = rb3d_view_mot_frames(T.v) - 1;
	}
	if (*hi < *lo)
		*hi = *lo;
}

static void go_frame(float f)
{
	if (!has_motion())
		return;
	int lo, hi;
	frame_range(&lo, &hi);
	if (f < lo)
		f = (float)lo;
	if (f > hi)
		f = (float)hi;
	rb3d_view_set_frame(T.v, f);
	T.frame = f;
	T.playing = false;
}

static int frame_now(void)
{
	return (int)floorf(T.frame + 0.001f);
}

static void toggle_play(void)
{
	if (T.playing) {
		T.playing = false;
		return;
	}
	if (has_motion() && rb3d_view_stopped(T.v)) {
		int lo, hi;
		frame_range(&lo, &hi);
		rb3d_view_set_frame(T.v, (float)lo);
	}
	T.playing = true;
	T.last = igGetTime();
}

static void play_choice(int c)
{
	if (c < 0 || c >= T.nch)
		return;
	T.cur = c;
	const struct rb3d_model *m = shown_model();
	if (!T.ok || !m || T.ch[c].mot == MOT_MISSING)
		return;
	const struct choice *ch = &T.ch[c];
	T.err[0] = 0;
	if (!rb3d_view_motion(T.v, ch->mot >= 0 ? m->mots_raw[ch->mot] : NULL, T.err, sizeof T.err))
		return;   /* the model stays, in its rest pose; err says why */
	if (ch->game)
		rb3d_view_play(T.v, &ch->play);
	int lo, hi;
	frame_range(&lo, &hi);
	T.frame = (float)lo;
}

/* The game model a model file takes its attack effects and its shadow from (T.base): its entry, with
 * its model of the list in bm (may be NULL); NULL when the game has no such monster's model. */
static const struct rb3d_entry *base_entry(const struct rb3d_model **bm)
{
	const struct rb3d_entry *e = rb3d_list_entry(&T.l, T.base);
	int k = e ? model_index(T.base) : -1;
	if (bm)
		*bm = k >= 0 ? &T.l.m[k] : NULL;
	return k >= 0 ? e : NULL;
}

/* A monster's idle as a fight plays it (its entry's motion 0): its MOT in the archive's bytes, or NULL
 * for none; play gets how it plays. */
static const char *entry_idle(const struct rb3d_entry *e, const struct rb3d_model *m, struct rb3d_play *play)
{
	for (int i = 0; i < e->nmotions; i++) {
		if (e->motions[i].slot != 0)
			continue;
		int j = rb3d_model_mot(m, e->motions[i].data);
		if (j < 0)
			return NULL;
		rb3d_fight_play(&e->motions[i], play);
		return m->mots_raw[j];
	}
	return NULL;
}

/* The base beside the file's model in the fight, as a fight of three sets its first enemy: at its own
 * size and place, playing its idle as the fight plays it. */
static void place_beside(void)
{
	const struct rb3d_model *bm;
	const struct rb3d_entry *be = base_entry(&bm);
	if (!T.beside || !T.fighting || !be)
		return;
	struct rb3d_play play;
	const char *mot = entry_idle(be, bm, &play);
	float off[3] = { be->x, be->y, be->z };
	char err[512] = "";
	if (!rb3d_view_beside(T.v, bm->path, be->scale, off, be->make_shadow, be->shadow_bone_radius, mot, mot ? &play : NULL,
	                      err, sizeof err))
		snprintf(T.err, sizeof T.err, "%s", err);
}

/* On a fight background shown (a file's, or one of the game's alone): the background set as a fight sets
 * one, a monster on each of its five places when T.crowd says so (T.crowd_model at its own size,
 * playing its idle as a fight plays it), and a file's places marked. */
static void place_crowd(void)
{
	const struct rb3d_model *m = shown_model();
	if (!T.v || !T.ok || !m || m->kind != RB3D_BG)
		return;
	rb3d_view_set_places(T.v, T.loaded == SEL_FILE && T.file.background ? T.file.place_floor : NULL);
	const struct rb3d_entry *e = T.crowd ? rb3d_list_entry(&T.l, T.crowd_model) : NULL;
	int k = e ? model_index(T.crowd_model) : -1;
	char err[512] = "";
	if (k < 0) {
		rb3d_view_crowd(T.v, NULL, 1, NULL, false, 0, NULL, NULL, err, sizeof err);
		return;
	}
	const struct rb3d_model *bm = &T.l.m[k];
	struct rb3d_play play;
	const char *mot = entry_idle(e, bm, &play);
	float off[3] = { e->x, e->y, e->z };
	if (!rb3d_view_crowd(T.v, bm->path, e->scale, off, e->make_shadow, e->shadow_bone_radius, mot, mot ? &play : NULL,
	                     err, sizeof err))
		snprintf(T.err, sizeof T.err, "%s", err);
}

/* A monster stands on the fight background chosen, as a fight sets it, at its entry's size (a model
 * file at its Lua line's, its base beside it). */
static void apply_fight(void)
{
	T.fighting = false;
	const struct rb3d_model *m = shown_model();
	if (!T.ok || !m || m->kind != RB3D_CHARA)
		return;
	const struct rb3d_entry *e = shown_entry();
	float off[3] = { e ? e->x : 0, e ? e->y : 0, e ? e->z : 0 };
	const char *bg = T.fight >= 0 ? T.l.m[T.fight].path : NULL;
	char err[512] = "";
	if (rb3d_view_fight(T.v, bg, e ? e->scale : 1, off, e ? e->make_shadow : true, e ? e->shadow_bone_radius : 0,
	                    err, sizeof err)) {
		T.fighting = bg != NULL;
		if (T.loaded == SEL_FILE)
			place_beside();
	} else {
		snprintf(T.err, sizeof T.err, "%s", err);
	}
}

/* A model file's place in a fight: in the middle place at the size its Lua line gives, casting its
 * base's shadow. */
static void file_entry(void)
{
	const struct rb3d_entry *be = base_entry(NULL);
	memset(&T.fe, 0, sizeof T.fe);
	T.fe.scale = T.fscale > 0 ? T.fscale : 1;
	T.fe.make_shadow = be ? be->make_shadow : true;
	T.fe.shadow_bone_radius = be ? be->shadow_bone_radius : 0;
}

static void set_entry(int no)
{
	const struct rb3d_model *m = shown_model();
	if (!m)
		return;
	T.entry = no;
	make_choices(m);
	play_choice(first_playable());
	apply_fight();
}

static void unload(void)
{
	free(T.ch);
	T.ch = NULL;
	T.nch = 0;
	T.cur = -1;
	free(T.tex);
	T.tex = NULL;
	T.ntex = 0;
	rb3d_textures_free(&T.rows);
	T.rows_ok = false;
	free(T.row_pic);
	T.row_pic = NULL;
	free(T.other);
	T.other = NULL;
	T.nother = 0;
	T.why_row = -1;
	T.refusal[0] = 0;
	T.nent = 0;
	T.entry = -1;
	T.ok = false;
	T.fighting = false;
	T.err[0] = 0;
	T.frame = 0;
	memset(&T.info, 0, sizeof T.info);
}

/* A shot of frame N is always the same picture: the motion on N, and the clock (which the UV scroll
 * reads) at N's time from the motion's first frame. */
static void shot_frame(void)
{
	int lo, hi;
	frame_range(&lo, &hi);
	int f = T.shot_frame_given ? T.shot_frame : lo;
	if (f < lo || f > hi) {
		snprintf(T.err, sizeof T.err, "Frame %d is not in the motion's frames, %d to %d", f, lo, hi);
		f = f < lo ? lo : hi;
	}
	go_frame((float)f);
	T.clock = (f - lo) * 1000.0 / FPS;
}

/* Rance's figure at the room's start, as the game makes the party's figure on a quest's map (the
 * model table's 200, at its size, facing as the start faces, playing its idle); none when it is off
 * or the start is on no floor. */
/* A room's cells and markers on the view, as the file has them (with the lines' start when it has
 * none), and Rance at its start (the 3D library's rb3d_view_room_show, as RQ Map Editor shows a room). */
static void place_room(void)
{
	struct rq_glb_marks marks;
	if (!T.v || !T.file.room || !T.file.cells || !mod_model_room_marks(&T.file, &marks)) {
		if (T.v)
			rb3d_view_room_show(T.v, NULL, NULL, NULL, false, NULL, 0);
		return;
	}
	char err[700] = "";
	if (!rb3d_view_room_show(T.v, T.file.glb, &marks, &T.l, T.figure, err, sizeof err))
		snprintf(T.err, sizeof T.err, "%s", err);
}

static void place_figure(void)
{
	place_room();
}

/* The model file in the view, once unload() has run. again: the file read again after a change, on the
 * same choice (cur, by its moment or animation), frame and camera as before. */
static void load_file(bool again, const struct choice *cur, float frame, bool playing)
{
	T.nent = 0;
	T.entry = -1;
	make_file_choices();
	int c = T.shot ? T.shot_choice : -1;
	for (int k = 0; again && cur && k < T.nch && c < 0; k++)
		if (T.ch[k].game == cur->game && !strcmp(T.ch[k].name, cur->name) && (cur->game || !strcmp(T.ch[k].data, cur->data)))
			c = k;
	T.cur = c >= 0 && c < T.nch ? c : first_playable();
	if (!again)
		reset_camera();
	if (T.shot && T.shot_top && T.file.room) {
		T.d.yaw = 0;
		T.d.pitch = -90;
	}
	T.last = igGetTime();
	if (!ensure_view(T.vw > 0 ? T.vw : 640, T.vh > 0 ? T.vh : 480)) {
		rb3d_set_mod_model(NULL, NULL);
		mod_model_free(&T.old);
		return;
	}
	rb3d_view_set_tries(T.v, NULL);
	T.warnings_seen = 0;
	if (!T.file.glb) {
		rb3d_set_mod_model(NULL, NULL);
		mod_model_free(&T.old);
		snprintf(T.err, sizeof T.err, "RQ MOD refuses %s: %d %s, on the right", T.file.name, T.file.nerrors,
		         plural(T.file.nerrors, "error", "errors"));
		return;
	}
	/* the view builds the model from the file, as RQ MOD's engine builds a mod's */
	const char *at = T.file.background ? MOD_BG_PATH : T.file.room ? MOD_ROOM_PATH : MOD_MODEL_PATH;
	rb3d_set_mod_model(at, T.file.glb);
	bool loaded = rb3d_view_load(T.v, at, T.err, sizeof T.err);
	mod_model_free(&T.old);   /* the view holds nothing of the file read before now */
	if (!loaded)
		return;
	T.ok = true;
	rb3d_view_info(T.v, &T.info);
	place_room();
	place_crowd();
	if (T.fight >= 0)
		apply_fight();
	char fight_err[512];
	snprintf(fight_err, sizeof fight_err, "%s", T.err);
	play_choice(T.cur);
	if (!T.err[0] && fight_err[0])
		snprintf(T.err, sizeof T.err, "%s", fight_err);
	if (T.shot && has_motion()) {
		shot_frame();
	} else if (again && has_motion() && !playing) {
		go_frame(frame);
		T.playing = false;
	}
}

static void load(void)
{
	if (T.sel == T.loaded)
		return;
	bool again = T.sel == SEL_FILE && T.loaded == SEL_AGAIN;
	struct choice cur = { 0 };
	if (again && T.cur >= 0 && T.cur < T.nch)
		cur = T.ch[T.cur];
	float frame = T.frame;
	bool playing = T.playing;
	unload();
	T.loaded = T.sel;
	if (T.sel == SEL_FILE) {
		load_file(again, again ? &cur : NULL, frame, playing);
		return;
	}
	if (T.sel < 0) {
		mod_model_free(&T.old);
		return;
	}
	const struct rb3d_model *m = &T.l.m[T.sel];
	find_entries(T.sel);
	T.entry = T.want_entry > 0 ? T.want_entry : m->entry;
	T.want_entry = -1;
	make_choices(m);
	T.cur = T.shot ? T.shot_choice : first_playable();
	list_textures(m);
	reset_camera();
	T.last = igGetTime();
	if (!ensure_view(T.vw > 0 ? T.vw : 640, T.vh > 0 ? T.vh : 480))
		return;
	/* the tries are a model's: another model starts with none (a shot with its --texture) */
	rb3d_view_set_tries(T.v, T.shot_tries);
	T.shot_tries = NULL;
	T.warnings_seen = 0;
	bool loaded = rb3d_view_load(T.v, m->path, T.err, sizeof T.err);
	mod_model_free(&T.old);   /* a model file closed: the view holds nothing of it now */
	tell_warnings();
	if (!loaded)
		return;
	T.ok = true;
	rb3d_view_info(T.v, &T.info);
	place_crowd();
	if (T.fight >= 0)
		apply_fight();
	char fight_err[512];
	snprintf(fight_err, sizeof fight_err, "%s", T.err);
	play_choice(T.cur);
	if (!T.err[0] && fight_err[0])
		snprintf(T.err, sizeof T.err, "%s", fight_err);
	if (T.shot && has_motion())
		shot_frame();
}

/* Loads the model shown again (with what is tried on it now), on the same motion, frame and fight. */
static void reload(void)
{
	const struct rb3d_model *m = shown_model();
	if (!m || !T.v)
		return;
	int cur = T.cur;
	float frame = T.frame;
	bool playing = T.playing;
	T.err[0] = 0;
	T.ok = false;
	T.fighting = false;
	bool loaded = rb3d_view_load(T.v, m->path, T.err, sizeof T.err);
	tell_warnings();
	if (!loaded)
		return;
	T.ok = true;
	rb3d_view_info(T.v, &T.info);
	place_crowd();
	if (T.fight >= 0)
		apply_fight();
	char fight_err[512];
	snprintf(fight_err, sizeof fight_err, "%s", T.err);
	play_choice(cur);
	if (!T.err[0] && fight_err[0])
		snprintf(T.err, sizeof T.err, "%s", fight_err);
	if (!playing && has_motion())
		go_frame(frame);
	T.playing = playing;
}

static void advance(void)
{
	double now = igGetTime(), dt = (now - T.last) * 1000.0;
	T.last = now;
	if (!T.playing || T.shot)
		return;
	if (dt > 250)
		dt = 250;   /* a pause of the window does not jump ahead */
	if (dt < 0)
		dt = 0;
	T.clock += dt * speeds[T.speed];
}

static void draw_params(struct rb3d_draw *d)
{
	*d = T.d;
	d->fight_camera = fight_camera_now();
	d->skeleton = T.d.skeleton && T.info.bones > 0;
	d->walk = T.d.walk && T.info.walk_triangles > 0;
	d->map_camera = T.d.map_camera && T.loaded == SEL_FILE && T.file.room;
	d->back = T.under == UNDER_WHITE ? RB3D_BACK_WHITE : T.under == UNDER_BLACK ? RB3D_BACK_BLACK : RB3D_BACK_ALPHA;
}

/* The look a fight on the background shown lays over it: a background file's light, fog and colour (the
 * colour by the fight's camera alone, as the game lays it over the fight's view); a game background's
 * row's colour by the fight's camera, shown alone or under a monster. */
static void view_look(const struct rb3d_draw *d)
{
	struct rb3d_fight_look look, def;
	const struct rb3d_model *m = shown_model();
	rb3d_fight_look_default(&def);
	if (T.loaded == SEL_FILE && T.file.background) {
		look = T.look;
		look.lit = T.look_light || T.look_ambient;
		bool no_way = fabsf(look.dir[0]) + fabsf(look.dir[1]) + fabsf(look.dir[2]) < 1e-6f;
		if (!T.look_light || no_way) {
			memcpy(look.dir, def.dir, sizeof look.dir);
			if (!T.look_light)
				memcpy(look.sun, def.sun, sizeof look.sun);
		}
		if (!T.look_ambient)
			memcpy(look.ambient, def.ambient, sizeof look.ambient);
		if (look.fog && look.fog_far <= look.fog_near)
			look.fog = false;
		if (!d->fight_camera)
			look.color_mode = RB3D_COLOR_NONE;
		rb3d_view_fight_look(T.v, &look);
		return;
	}
	const struct rb3d_model *bg = m && m->kind == RB3D_BG ? m : T.fighting && T.fight >= 0 ? &T.l.m[T.fight] : NULL;
	bool on = bg && d->fight_camera && T.game_color && rb3d_fight_look_of(bg, &look);
	rb3d_view_fight_look(T.v, on ? &look : NULL);
}

/* Draws the frame; false (the model dropped, err saying why) when the drawing failed. */
static void fx_before_draw(void);

static bool draw(const struct rb3d_draw *d)
{
	fx_before_draw();
	view_look(d);
	char err[512] = "";
	if (rb3d_view_draw(T.v, (uint64_t)T.clock, d, err, sizeof err)) {
		T.frame = rb3d_view_frame(T.v);
		return true;
	}
	T.ok = false;
	T.fighting = false;
	snprintf(T.err, sizeof T.err, "%s", err[0] ? err : "The model could not be drawn");
	return false;
}

/* Dragging turns the orbit camera: it leaves the fight's own, and the map's. */
static void leave_fight_camera(void)
{
	T.d.map_camera = false;
	int c = fight_ctx();
	if (c < 0 || !T.fight_cam[c])
		return;
	T.fight_cam[c] = false;
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_CHARA);   /* from the front, a little above, as a fight sees it */
	T.d.yaw = d.yaw;
	T.d.pitch = d.pitch;
	T.d.zoom = d.zoom;
	T.d.pan_x = T.d.pan_y = 0;
}

static void mouse(float w, float h)
{
	ImGuiIO *io = igGetIO_Nil();
	if (igIsItemActive() && (io->MouseDelta.x != 0 || io->MouseDelta.y != 0)) {
		float dx = io->MouseDelta.x, dy = io->MouseDelta.y;
		if (igIsMouseDown_Nil(ImGuiMouseButton_Left)) {
			leave_fight_camera();
			T.d.yaw = fmodf(T.d.yaw - dx * 0.4f, 360.0f);
			T.d.pitch -= dy * 0.4f;
			if (T.d.pitch > 89)
				T.d.pitch = 89;
			if (T.d.pitch < -89)
				T.d.pitch = -89;
		} else if (igIsMouseDown_Nil(ImGuiMouseButton_Right) || igIsMouseDown_Nil(ImGuiMouseButton_Middle)) {
			leave_fight_camera();
			/* A pixel's move in the box's radii, at the camera's distance, so the model follows the mouse. */
			float hf = T.d.fov * 3.14159265f / 180, vf = 2 * atanf(tanf(hf / 2) * h / w);
			float k = 1.05f / (T.d.zoom * sinf(fminf(hf, vf) / 2));
			float per = 2 * k * tanf(hf / 2) / w;
			T.d.pan_x -= dx * per;
			T.d.pan_y += dy * per;
		}
	}
	if (igIsItemHovered(0) && io->MouseWheel != 0) {
		leave_fight_camera();
		T.d.zoom *= powf(1.15f, io->MouseWheel);
		if (T.d.zoom < 0.1f)
			T.d.zoom = 0.1f;
		if (T.d.zoom > 50)
			T.d.zoom = 50;
	}
	if (igIsItemHovered(0) && igIsMouseDoubleClicked_Nil(ImGuiMouseButton_Left))
		reset_camera();
}

/* The room's markers on cell x, z, as a text (", the start, spot 3"); "" for none. */
static void marks_on(int x, int z, char *out, size_t n)
{
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
	struct rq_glb_marks m;
	size_t len = 0;
	out[0] = 0;
	if (!mod_model_room_marks(&T.file, &m))
		return;
	if (m.has_start && m.start.x == x && m.start.z == z)
		len += snprintf(out + len, n - len, ", the start (facing %c)%s", m.facing, T.file.start_given ? ", the line's" : "");
	for (int s = 0; s < 4 && len < n; s++) {
		if (!m.has_exit[s])
			continue;
		if (m.exits[s].x == x && m.exits[s].z == z)
			len += snprintf(out + len, n - len, ", the exit %c", sides[s]);
		else if (m.exits[s].x + dx[s] == x && m.exits[s].z + dz[s] == z && len < n)
			len += snprintf(out + len, n - len, ", where the party arrives by the exit %c", sides[s]);
	}
	for (int i = 0; i < m.nspots && len < n; i++)
		if (m.spots[i].x == x && m.spots[i].z == z)
			len += snprintf(out + len, n - len, ", spot %d (%s)", i + 1, m.spots[i].name);
	for (int i = 0; i < m.nwide && len < n; i++)
		if (m.wide[i].x == x && m.wide[i].z == z)
			len += snprintf(out + len, n - len, ", wide spot %d (%s)", i + 1, m.wide[i].name);
}

/* The cell under the mouse, as rq.dungeon.grid and the room's markers count them. */
static void cell_tip(V2 a, float w, float h)
{
	ImGuiIO *io = igGetIO_Nil();
	int x, z;
	if (!rb3d_view_pick_cell(T.v, (io->MousePos.x - a.x) / w, (io->MousePos.y - a.y) / h, &x, &z))
		return;
	int c = T.file.cells ? T.file.cells[x + ROOM_CELLS * z] : RQ_GLB_CELL_OFF;
	char marks[600];
	marks_on(x, z, marks, sizeof marks);
	char floor[120];
	if (c == RQ_GLB_CELL_OFF)
		snprintf(floor, sizeof floor, "off the walk mesh");
	else
		snprintf(floor, sizeof floor, "floor at %.2f m%s", T.file.heights[x + ROOM_CELLS * z],
		         c == RQ_GLB_CELL_REACHED ? "" : ", which the start does not reach");
	igSetTooltip("Cell %d,%d: %s%s\nIn Blender, X %d to %d and Y %d to %d m", x, z, floor, marks, 4 * x, 4 * x + 4, 4 * z,
	             4 * z + 4);
}

/* ---- a game room's cells in one of RQ MOD's skins, beside it ---- */

/* A stock room of one of RQ MOD's skins (the game's rooms its builder copies), in Rance Quest. */
static bool side_room(const struct rb3d_model *m)
{
	return G.rq && G.h.red && m && m->kind == RB3D_MAP && rb3d_room_skin(m->path) >= 0;
}

static int side_skin(const struct rb3d_model *m)
{
	return T.side_pick >= 0 ? T.side_pick : rb3d_room_skin(m->path);
}

/* The room shown read as a layout of cells (rb3d_room_layout) and built in the skin picked as RQ MOD
 * builds a layout, into the second view, framed by the first's box. */
static void side_build(void)
{
	if (T.side_for != T.loaded)
		T.side_pick = T.side_for == -2 ? T.side_pick : -1;   /* another room: its own skin first */
	T.side_for = T.loaded;
	T.side_ok = false;
	T.side_err[0] = 0;
	const struct rb3d_model *m = T.loaded >= 0 ? &T.l.m[T.loaded] : NULL;
	if (!T.side_on || !T.ok || !side_room(m))
		return;
	char err[1200] = "";
	struct rb3d_room_read rd;
	char *json = rb3d_room_layout(G.h.red, m->path, side_skin(m), T.side_props, &rd, err, sizeof err);
	if (!json) {
		snprintf(T.side_err, sizeof T.side_err, "%s", err);
		return;
	}
	char name[300];
	snprintf(name, sizeof name, "rooms/%s.json", m->folder);
	struct rb3d_layout_result res;
	rb3d_layout_check_with(G.h.red, mod_model_layout_game(), json, strlen(json), name, &res);
	if (!res.taken) {
		const char *why = "RQ MOD's builder refuses it";
		for (int i = 0; i < res.nproblems; i++)
			if (res.problems[i].error) {
				why = res.problems[i].text;
				break;
			}
		snprintf(T.side_err, sizeof T.side_err, "RQ MOD refuses the layout: %s", why);
		rb3d_layout_result_free(&res);
		free(json);
		return;
	}
	if (!T.v2 && !(T.v2 = rb3d_view_new(G.f.red, T.vw > 0 ? T.vw : 640, T.vh > 0 ? T.vh : 480, err, sizeof err))) {
		snprintf(T.side_err, sizeof T.side_err, "%s", err);
		rb3d_layout_result_free(&res);
		free(json);
		return;
	}
	bool ok = rb3d_view_room_load(T.v2, res.glb, err, sizeof err);
	rb3d_set_mod_model(NULL, NULL);   /* a file's room sets its own before it loads */
	/* the view holds nothing of the layout built before now */
	rb3d_layout_result_free(&T.side);
	free(T.side_json);
	T.side = res;
	T.side_json = json;
	T.side_read = rd;
	if (!ok) {
		snprintf(T.side_err, sizeof T.side_err, "%s", err);
		return;
	}
	rb3d_view_share_box(T.v2, T.v);
	T.side_ok = true;
}

static bool side_shown(void)
{
	return T.side_on && T.side_ok && T.v2 && T.loaded >= 0 && T.side_for == T.loaded;
}

/* A view's frame at a and b, its label at its top left. */
static void pane(ImDrawList *dl, struct rb3d_view *v, V2 a, V2 b, const struct rb3d_draw *d, const char *label)
{
	if (T.under == UNDER_SQUARES)
		draw_checker(dl, a, b, S(10), 0xff595959, 0xff7a7a7a);
	if (v == T.v) {
		if (draw(d)) {
			int tw, th;
			unsigned tex = rb3d_view_texture(T.v, &tw, &th);
			if (tex)
				ImDrawList_AddImage(dl, texref(tex), a, b, v2(0, 0), v2(1, 1), 0xffffffff);
		}
	} else {
		char err[512] = "";
		if (rb3d_view_draw(v, (uint64_t)T.clock, d, err, sizeof err)) {
			int tw, th;
			unsigned tex = rb3d_view_texture(v, &tw, &th);
			if (tex)
				ImDrawList_AddImage(dl, texref(tex), a, b, v2(0, 0), v2(1, 1), 0xffffffff);
		} else {
			T.side_ok = false;
			snprintf(T.side_err, sizeof T.side_err, "%s", err[0] ? err : "The layout's room could not be drawn");
		}
	}
	if (label) {
		V2 p = v2(a.x + S(6), a.y + S(4));
		ImDrawList_AddText_Vec2(dl, v2(p.x + 1, p.y + 1), 0xc0000000, label, NULL);
		ImDrawList_AddText_Vec2(dl, p, 0xffffffff, label, NULL);
	}
	ImDrawList_AddRect(dl, v2(a.x - 1, a.y - 1), v2(b.x + 1, b.y + 1), 0x50ffffff, 0, 1, 0);
}

static void stage(void)
{
	V2 av = igGetContentRegionAvail();
	float w = floorf(av.x), h = floorf(av.y);
	if (w < 16 || h < 16)
		return;
	bool two = T.ok && side_shown();
	float gap = two ? (float)S(6) : 0;
	if (two)
		w = floorf((w - gap) / 2);
	float bw = w, bh = h;
	if (!two && fight_camera_now()) {
		/* A fight's 3D is drawn in a view of 1024 by 378 (the top of the screen, over the fight's
		 * panels); the camera's 40 degrees run across it. */
		if (w * 378 > h * 1024)
			bw = floorf(h * 1024 / 378);
		else
			bh = floorf(w * 378 / 1024);
	}
	int pw = (int)bw, ph = (int)bh;
	if (T.v && (pw != T.vw || ph != T.vh)) {
		char err[512] = "";
		if (rb3d_view_resize(T.v, pw, ph, err, sizeof err)) {
			T.vw = pw;
			T.vh = ph;
		} else {
			snprintf(T.err, sizeof T.err, "%s", err);
		}
	}
	if (two) {
		int sw = 0, sh = 0;
		rb3d_view_texture(T.v2, &sw, &sh);
		char err[512] = "";
		if ((sw != pw || sh != ph) && !rb3d_view_resize(T.v2, pw, ph, err, sizeof err)) {
			T.side_ok = false;
			snprintf(T.side_err, sizeof T.side_err, "%s", err);
			two = false;
		}
	}
	V2 pos = igGetCursorScreenPos();
	V2 a = v2(pos.x + floorf((w - bw) / 2), pos.y + floorf((h - bh) / 2)), b = v2(a.x + bw, a.y + bh);
	igSetCursorScreenPos(a);
	igInvisibleButton("##view", v2(bw, bh), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
	                  ImGuiButtonFlags_MouseButtonMiddle);
	mouse(bw, bh);
	bool tip = igIsItemHovered(0) && !igIsItemActive();
	ImDrawList *dl = igGetWindowDrawList();
	struct rb3d_draw d;
	draw_params(&d);
	if (!T.ok) {
		if (T.under == UNDER_SQUARES)
			draw_checker(dl, a, b, S(10), 0xff595959, 0xff7a7a7a);
		ImDrawList_AddRect(dl, v2(a.x - 1, a.y - 1), v2(b.x + 1, b.y + 1), 0x50ffffff, 0, 1, 0);
		return;
	}
	pane(dl, T.v, a, b, &d, two ? "The game's room" : NULL);
	if (tip && T.loaded == SEL_FILE && T.file.room)
		cell_tip(a, bw, bh);
	if (!two)
		return;
	V2 a2 = v2(a.x + bw + gap, a.y), b2 = v2(a2.x + bw, b.y);
	igSetCursorScreenPos(a2);
	igInvisibleButton("##side", v2(bw, bh), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
	                  ImGuiButtonFlags_MouseButtonMiddle);
	mouse(bw, bh);
	char label[160];
	snprintf(label, sizeof label, "Its cells built by RQ MOD in the skin %s", rq_layout_skin_name(T.side_read.skin));
	pane(dl, T.v2, a2, b2, &d, label);
}

/* ---- the middle: the controls and the view ---- */

static void entry_label(char *buf, size_t n, int no)
{
	const struct rb3d_entry *e = no > 0 ? rb3d_list_entry(&T.l, no) : NULL;
	if (e)
		snprintf(buf, n, "Entry %d · %s", e->no, e->name ? e->name : "");
	else
		snprintf(buf, n, "No entry");
}

static void step_buttons(bool moving, int lo, int hi)
{
	igBeginDisabled(!moving);
	igSameLine(0, S(4));
	if (igButton("|<", v2(0, 0)))
		go_frame((float)lo);
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		igSetTooltip("The motion's first frame");
	igSameLine(0, S(4));
	if (igButton("<", v2(0, 0)))
		go_frame((float)(frame_now() - 1));
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		igSetTooltip("One frame back (comma)");
	igSameLine(0, S(4));
	if (igButton(">", v2(0, 0)))
		go_frame((float)(frame_now() + 1));
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		igSetTooltip("One frame on (period)");
	igSameLine(0, S(4));
	if (igButton(">|", v2(0, 0)))
		go_frame((float)hi);
	if (igIsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		igSetTooltip("The motion's last frame");
	igEndDisabled();
}

static void motion_controls(void)
{
	bool any = T.nch > 1;   /* something besides the rest pose to choose */
	bool moving = has_motion();
	int lo, hi;
	frame_range(&lo, &hi);
	if (igButton(T.playing ? "Pause" : "Play", v2(S(70), 0)))
		toggle_play();
	if (igIsItemHovered(0))
		igSetTooltip("Space. The clock also moves the textures that scroll.");
	if (any)
		step_buttons(moving, lo, hi);
	igSameLine(0, S(12));
	igSetNextItemWidth(S(110));
	if (igBeginCombo("##speed", speed_names[T.speed], 0)) {
		for (int i = 0; i < (int)(sizeof speeds / sizeof speeds[0]); i++)
			if (igSelectable_Bool(speed_names[i], T.speed == i, 0, v2(0, 0)))
				T.speed = i;
		igEndCombo();
	}
	if (T.nent > 1) {
		igSameLine(0, S(8));
		char prev[200];
		entry_label(prev, sizeof prev, T.entry);
		igSetNextItemWidth(S(200));
		if (igBeginCombo("##entry", prev, 0)) {
			for (int k = 0; k < T.nent; k++) {
				char lab[200];
				entry_label(lab, sizeof lab, T.ents[k]);
				igPushID_Int(k);
				if (igSelectable_Bool(lab, T.ents[k] == T.entry, 0, v2(0, 0)))
					set_entry(T.ents[k]);
				igPopID();
			}
			igEndCombo();
		}
		if (igIsItemHovered(0))
			igSetTooltip("The game's MonsterInfo entries that draw this model, each with its own size and motions");
	}
	if (any) {
		igSameLine(0, S(8));
		igSetNextItemWidth(-1);
		if (igBeginCombo("##motion", T.cur >= 0 && T.cur < T.nch ? T.ch[T.cur].label : "", ImGuiComboFlags_HeightLarge)) {
			for (int c = 0; c < T.nch; c++) {
				igPushID_Int(c);
				if (igSelectable_Bool(T.ch[c].label, c == T.cur, T.ch[c].mot == MOT_MISSING ? ImGuiSelectableFlags_Disabled : 0,
				                      v2(0, 0)))
					play_choice(c);
				igPopID();
			}
			igEndCombo();
		}
		if (igIsItemHovered(0))
			igSetTooltip("The game's motions with the frames a fight plays them with, each MOT file of the folder\n"
			             "whole, or the rest pose");
	}
	if (moving) {
		int f = frame_now();
		char fmt[96];
		snprintf(fmt, sizeof fmt, "Frame %%d of %d to %d", lo, hi);
		igSetNextItemWidth(-1);
		if (igSliderInt("##frame", &f, lo, hi > lo ? hi : lo + 1, fmt, ImGuiSliderFlags_AlwaysClamp))
			go_frame((float)f);
		igTextDisabled("%.2f s of %.2f s, at the game's 30 frames a second%s", (T.frame - lo) / FPS, (hi - lo + 1) / FPS,
		               rb3d_view_stopped(T.v) ? " · stopped at its end" : "");
	}
}

/* "Its colour": a game background's row's colour over the fight camera's view, on or off. */
static void color_check(const struct rb3d_fight_look *look)
{
	igSameLine(0, S(12));
	igCheckbox("Its colour", &T.game_color);
	if (igIsItemHovered(0)) {
		if (look->color_mode == RB3D_COLOR_NORMAL)
			igSetTooltip("The colour the game's table of fight backgrounds lays over the fight's view on it, by the fight\n"
			             "camera: %d, %d, %d over it at %d of 255", look->color[0], look->color[1], look->color[2],
			             look->alpha);
		else
			igSetTooltip("The colour the game's table of fight backgrounds lays over the fight's view on it, by the fight\n"
			             "camera: %d, %d, %d %s", look->color[0], look->color[1], look->color[2],
			             look->color_mode == RB3D_COLOR_ADD ? "added" : "multiplied");
	}
}

static void view_controls(void)
{
	const struct rb3d_model *m = shown_model();
	igSetNextItemWidth(S(150));
	if (igBeginCombo("##under", under_names[T.under], 0)) {
		for (int i = 0; i < UNDER_COUNT; i++) {
			if (igSelectable_Bool(under_names[i], T.under == i, 0, v2(0, 0))) {
				T.under = i;
				if (!T.shot) {
					char v[8];
					snprintf(v, sizeof v, "%d", i);
					settings_set("3d_under", v);
				}
			}
		}
		igEndCombo();
	}
	if (igIsItemHovered(0))
		igSetTooltip("The renderer clears to black. Squares and white come from the frame drawn over black\n"
		             "and over white: where they differ, the model lets the back show through.");
	igSameLine(0, S(12));
	igCheckbox("Outline", &T.d.outline);
	if (igIsItemHovered(0))
		igSetTooltip("The game's outline, on at its 3D level 3");
	igSameLine(0, S(12));
	igCheckbox("Light map", &T.d.light_map);
	if (igIsItemHovered(0))
		igSetTooltip("The light baked into the model's second textures, on at the game's 3D level 3");
	if (T.info.bones) {
		igSameLine(0, S(12));
		igCheckbox("Bones", &T.d.skeleton);
		if (igIsItemHovered(0))
			igSetTooltip("A line from each bone to its parent, as the motion moves them");
	}
	if (T.info.walk_triangles) {
		igSameLine(0, S(12));
		igCheckbox("Walk mesh", &T.d.walk);
		if (igIsItemHovered(0))
			igSetTooltip("The room's floor where the party can walk (its mesh named collision, not drawn by the game)");
	}
	if (T.loaded == SEL_FILE && T.file.room) {
		igCheckbox("Cells", &T.d.cells);
		if (igIsItemHovered(0))
			igSetTooltip("The room's floor, its cells whose middle is over the walk mesh: green where the start\n"
			             "reaches them across the walk mesh's edges, orange where it does not. The mouse names a cell.");
		igSameLine(0, S(12));
		igCheckbox("Markers", &T.d.marks);
		if (igIsItemHovered(0))
			igSetTooltip("The file's markers on their cells: the start's arrow, the exits' letters (each with a dot on\n"
			             "the cell the party arrives on), the spots' numbers, the wide spots' rings");
		igSameLine(0, S(12));
		if (igCheckbox("Rance", &T.figure))
			place_figure();
		if (igIsItemHovered(0))
			igSetTooltip("Rance's figure on the start, as the game shows the party on a quest's map, for the size");
		igSameLine(0, S(12));
		igCheckbox("Map camera", &T.d.map_camera);
		if (igIsItemHovered(0))
			igSetTooltip("The game's camera on a quest's map, on the party at the start: 35 m away, 52 degrees down,\n"
			             "facing north, 60 degrees across. Dragging goes back to the turning camera.");
	}
	if (m && m->kind == RB3D_CHARA && T.l.counts[RB3D_BG]) {
		char prev[300];
		if (T.fight >= 0)
			snprintf(prev, sizeof prev, "In a fight on %s%s%s", T.l.m[T.fight].folder, T.l.m[T.fight].label[0] ? " · " : "",
			         T.l.m[T.fight].label);
		else
			snprintf(prev, sizeof prev, "Alone (no fight background)");
		igSetNextItemWidth(S(320));
		if (igBeginCombo("##fight", prev, ImGuiComboFlags_HeightLarge)) {
			if (igSelectable_Bool("Alone (no fight background)", T.fight < 0, 0, v2(0, 0))) {
				T.fight = -1;
				apply_fight();
			}
			for (int i = 0; i < T.l.n; i++) {
				const struct rb3d_model *b = &T.l.m[i];
				if (b->kind != RB3D_BG)
					continue;
				char lab[300];
				snprintf(lab, sizeof lab, "%s%s%s", b->folder, b->label[0] ? " · " : "", b->label);
				igPushID_Int(i);
				if (igSelectable_Bool(lab, T.fight == i, 0, v2(0, 0))) {
					T.fight = i;
					apply_fight();
				}
				igPopID();
			}
			igEndCombo();
		}
		if (igIsItemHovered(0))
			igSetTooltip("The model in a fight as the game sets one: in the middle place at its MonsterInfo size,\n"
			             "casting its shadow straight down on one of the game's fight backgrounds");
		if (T.fighting) {
			igSameLine(0, S(12));
			igCheckbox("Shadow", &T.d.shadow);
			igSameLine(0, S(12));
			igCheckbox("Fight camera", &T.fight_cam[0]);
			if (igIsItemHovered(0))
				igSetTooltip("The game's fight camera, its 40 degrees across the fight's view of 1024 by 378");
			struct rb3d_fight_look look;
			if (T.fight >= 0 && rb3d_fight_look_of(&T.l.m[T.fight], &look))
				color_check(&look);
			if (T.loaded == SEL_FILE && base_entry(NULL)) {
				igSameLine(0, S(12));
				if (igCheckbox("Its base beside it", &T.beside)) {
					if (T.beside)
						place_beside();
					else
						rb3d_view_beside(T.v, NULL, 1, NULL, false, 0, NULL, NULL, NULL, 0);
				}
				if (igIsItemHovered(0))
					igSetTooltip("The game monster the file's model is based on, at its own size, where a fight of three\n"
					             "sets its first enemy: the two sizes side by side");
			}
		}
	} else if (m && m->kind == RB3D_BG) {
		igSameLine(0, S(12));
		igCheckbox("Fight camera", &T.fight_cam[1]);
		if (igIsItemHovered(0))
			igSetTooltip("The game's fight camera, its 40 degrees across the fight's view of 1024 by 378");
		struct rb3d_fight_look look;
		if (T.loaded != SEL_FILE && rb3d_fight_look_of(m, &look))
			color_check(&look);
		if (T.loaded == SEL_FILE && T.file.background) {
			igSameLine(0, S(12));
			igCheckbox("Places", &T.d.places);
			if (igIsItemHovered(0))
				igSetTooltip("The monsters' five places: a ring on each at 0 m, green with a floor under it, red\n"
				             "where a monster would stand on air");
		}
		if (igCheckbox("Monsters", &T.crowd))
			place_crowd();
		if (igIsItemHovered(0))
			igSetTooltip("A monster on each of the fight's five places, as a fight of five sets them: at its own\n"
			             "size, turned as its place turns it, playing its idle");
		if (T.crowd) {
			char prev[400];
			base_label(T.crowd_model, prev, sizeof prev);
			igSameLine(0, S(6));
			igSetNextItemWidth(S(260));
			if (igBeginCombo("##crowd", prev, ImGuiComboFlags_HeightLarge)) {
				for (int no = 1; no < T.l.ne; no++) {
					const struct rb3d_entry *e = &T.l.e[no];
					if (!e->poly || model_index(100000 + no) < 0)
						continue;
					char lab[400];
					base_label(100000 + no, lab, sizeof lab);
					igPushID_Int(no);
					if (igSelectable_Bool(lab, 100000 + no == T.crowd_model, 0, v2(0, 0))) {
						T.crowd_model = 100000 + no;
						place_crowd();
					}
					igPopID();
				}
				igEndCombo();
			}
			if (igIsItemHovered(0))
				igSetTooltip("The game monster on the five places");
			igSameLine(0, S(12));
			igCheckbox("Shadow", &T.d.shadow);
		}
	}
	if (igSmallButton("Reset the camera")) {
		T.d.map_camera = false;
		reset_camera();
	}
	if (m && m->kind == RB3D_MAP) {
		igSameLine(0, S(6));
		if (igSmallButton("From above")) {
			reset_camera();
			T.d.map_camera = false;
			T.d.yaw = 0;
			T.d.pitch = -90;
		}
		if (igIsItemHovered(0))
			igSetTooltip("Straight down, north at the top, as rq.dungeon.grid counts the cells (x east, z north)");
	}
	igSameLine(0, S(10));
	igTextDisabled("Left drag: turn · right drag: move · wheel: closer · double-click: back");
}

static void middle(void)
{
	const struct rb3d_model *m = sel_model();
	if (!m) {
		igTextDisabled("Pick a model on the left.");
		return;
	}
	igText("%s", m->folder);
	if (m->label[0]) {
		igSameLine(0, S(10));
		igTextDisabled("%s", m->label);
	}
	if (T.no_view) {
		red_text("This window cannot draw the 3D models: %s", T.why);
		return;
	}
	bool file = T.sel == SEL_FILE;
	if (T.ok && file && T.file.room)
		dim("%d %s · %d %s · a walk mesh of %d %s", T.info.meshes, plural(T.info.meshes, "mesh", "meshes"), T.info.triangles,
		    plural(T.info.triangles, "triangle", "triangles"), T.file.walk_triangles,
		    plural(T.file.walk_triangles, "triangle", "triangles"));
	else if (T.ok)
		dim("%d %s · %d %s · %d %s · %d %s", T.info.meshes, plural(T.info.meshes, "mesh", "meshes"), T.info.triangles,
		    plural(T.info.triangles, "triangle", "triangles"), T.info.bones, plural(T.info.bones, "bone", "bones"), m->nmots,
		    file ? plural(m->nmots, "animation", "animations") : plural(m->nmots, "motion", "motions"));
	if (T.err[0])
		red_text("%s", T.err);
	if (!T.ok)
		return;
	igSeparator();
	motion_controls();
	view_controls();
	stage();
}

/* ---- the right: the facts, the Lua lines, the picture, the textures ---- */

static void save_frame(const struct rb3d_model *m)
{
	struct rb3d_draw d;
	draw_params(&d);
	d.back = RB3D_BACK_ALPHA;
	int w = 0, h = 0;
	uint8_t *px = NULL;
	if (draw(&d))
		px = rb3d_view_rgba(T.v, &w, &h);
	if (!px) {
		ui_status("Could not draw the frame%s%s", T.err[0] ? ": " : "", T.err);
		return;
	}
	char name[300], path[2048];
	snprintf(name, sizeof name, "%s_%d.png", m->folder, frame_now());
	if (win_pick_save("Save the frame as PNG", name, "png", path, sizeof path))
		ui_status(save_png(path, px, w, h) ? "Saved %s" : "Could not write %s", path);
	free(px);
}

static void export_model(const struct rb3d_model *m)
{
	char name[300], path[2048], err[1024];
	snprintf(name, sizeof name, "%s.glb", m->folder);
	if (!win_pick_save("Export the model as glTF", name, "glb", path, sizeof path))
		return;
	char said[2300];
	if (rb3d_export_glb(T.v, &T.l, m, path, APP_NAME " " BROWSER_VERSION, NULL, err, sizeof err))
		snprintf(said, sizeof said, "Exported %s", path);
	else
		snprintf(said, sizeof said, "Could not export %s: %s", m->folder, err);
	/* the export reads each tried file again: one gone or broken since is the game's picture, said */
	if (!tell_warnings_after(said))
		ui_status("%s", said);
}

/* A model's folder as a mod's id part: gokiburi. */
static void model_id(const struct rb3d_model *m, char *id, size_t size)
{
	size_t n = 0;
	for (const char *c = m->folder; *c && n < size - 1; c++)
		id[n++] = (char)tolower((unsigned char)*c);
	id[n] = 0;
}

/* The row of the colours on every colour texture ("*"), for a refusal under it. */
#define STAR_ROW (-2)

/* A number as a mod would write it: the shortest text that reads back as the same double. */
static void num_text(double v, char *out, size_t n)
{
	snprintf(out, n, "%.15g", v);
	if (strtod(out, NULL) != v)
		snprintf(out, n, "%.17g", v);
}

/* "hue = 200, saturation = 1.5": a colours try's numbers as rq.TextureColors' fields, those that are
 * not their defaults (hue alone when all are). */
static void colors_fields(const struct rb3d_try *y, char *out, size_t n)
{
	char v[40], f[80];
	size_t len = 0;
	out[0] = 0;
	if (y->hue != 0 || (y->saturation == 1 && y->lightness == 1)) {
		num_text(y->hue, v, sizeof v);
		snprintf(f, sizeof f, LUA_COLOR_HUE, v);
		len += snprintf(out + len, len < n ? n - len : 0, "%s", f);
	}
	if (y->saturation != 1) {
		num_text(y->saturation, v, sizeof v);
		snprintf(f, sizeof f, LUA_COLOR_SATURATION, v);
		len += snprintf(out + len, len < n ? n - len : 0, "%s%s", len ? ", " : "", f);
	}
	if (y->lightness != 1) {
		num_text(y->lightness, v, sizeof v);
		snprintf(f, sizeof f, LUA_COLOR_LIGHTNESS, v);
		snprintf(out + len, len < n ? n - len : 0, "%s%s", len ? ", " : "", f);
	}
}

/* "hue 200, saturation 1.5, lightness 0.8": the numbers, for a row. */
static void colors_text(const struct rb3d_try *y, char *out, size_t n)
{
	char h[40], s[40], l[40];
	num_text(y->hue, h, sizeof h);
	num_text(y->saturation, s, sizeof s);
	num_text(y->lightness, l, sizeof l);
	snprintf(out, n, "hue %s, saturation %s, lightness %s", h, s, l);
}

/* The tries on the model shown, or NULL. */
static struct rb3d_tries *shown_tries(void)
{
	const struct rb3d_model *m = shown_model();
	struct rb3d_tries *t = T.v ? rb3d_view_tries(T.v) : NULL;
	return m && rb3d_tries_for(t, m->path) ? t : NULL;
}

/* "textures/a.png" or { "textures/a.png", "textures/b.png" }: a try's PNGs as a mod would name
 * them, each by its file's name in the mod's textures folder. */
static void try_pictures(const struct rb3d_try *y, bool list, char *out, size_t n)
{
	size_t len = 0;
	out[0] = 0;
	if (y->colors) {
		char f[200];
		colors_fields(y, f, sizeof f);
		snprintf(out, n, LUA_COLORS, f);
		return;
	}
	if (list)
		len += snprintf(out + len, len < n ? n - len : 0, "{ ");
	for (int i = 0; i < y->nfiles && len < n; i++) {
		char item[600];
		snprintf(item, sizeof item, LUA_TEXTURE_ITEM, leaf_of(y->files[i]));
		len += snprintf(out + len, len < n ? n - len : 0, "%s%s", i ? ", " : "", item);
	}
	if (list && len < n)
		snprintf(out + len, n - len, " }");
}

/* A file's name two tried PNGs share while their folders differ (Windows' names: any ASCII case),
 * or NULL. */
static const char *same_leaf(const struct rb3d_tries *t)
{
	int n = rb3d_tries_count(t);
	for (int i = 0; i < n; i++) {
		struct rb3d_try a;
		if (!rb3d_tries_get(t, i, &a))
			continue;
		for (int fa = 0; fa < a.nfiles; fa++) {
			for (int j = i; j < n; j++) {
				struct rb3d_try b;
				if (!rb3d_tries_get(t, j, &b))
					continue;
				for (int fb = j == i ? fa + 1 : 0; fb < b.nfiles; fb++) {
					if (!strcasecmp(leaf_of(a.files[fa]), leaf_of(b.files[fb])) &&
					    strcasecmp(a.files[fa], b.files[fb]))
						return leaf_of(a.files[fa]);
				}
			}
		}
	}
	return NULL;
}

/* The tries' Lua lines: every use of each texture, and for a monster's folder its own model. */
static void try_lines(const struct rb3d_model *m, const struct rb3d_entry *e)
{
	struct rb3d_tries *t = shown_tries();
	int n = rb3d_tries_count(t);
	if (!n)
		return;
	igSeparatorText("What is tried, from a mod");
	/* the lines: one per texture tried by its name, and one per colour texture "*" reaches */
	int lines = 0, files = 0;
	for (int i = 0; i < n; i++) {
		struct rb3d_try y;
		if (!rb3d_tries_get(t, i, &y))
			continue;
		if (strcmp(y.name, "*"))
			lines++;
		files += y.nfiles;
	}
	for (int r = 0; r < T.rows.n; r++)
		if (rb3d_tries_reaches(t, T.rows.t[r].name))
			lines++;
	if (files)
		dim("Every model that draws %s, with your %s in your mod's textures folder:", plural(lines, "this texture", "these textures"),
		    plural(files, "PNG", "PNGs"));
	else
		dim("Every model that draws %s:", plural(lines, "this texture", "these textures"));
	char line[4096], pics[1600], entries[1800];
	size_t elen = 0;
	entries[0] = 0;
	for (int i = 0; i < n; i++) {
		struct rb3d_try y;
		if (!rb3d_tries_get(t, i, &y))
			continue;
		char id[32];
		snprintf(id, sizeof id, "try%d", i);
		char texture[700];
		if (!strcmp(y.name, "*")) {
			/* rq.image.texture takes no "*": a line per colour texture it reaches */
			char f[200];
			colors_fields(&y, f, sizeof f);
			for (int r = 0; r < T.rows.n; r++) {
				if (!rb3d_tries_reaches(t, T.rows.t[r].name))
					continue;
				snprintf(texture, sizeof texture, "Data/PolyData/%s/%s/%s", rb3d_kind_folders[m->kind], m->folder, T.rows.t[r].name);
				snprintf(line, sizeof line, LUA_TEXTURE_COLORS, texture, f);
				snprintf(id, sizeof id, "try%d-%d", i, r);
				ui_lua_line(id, line);
			}
		} else {
			snprintf(texture, sizeof texture, "Data/PolyData/%s/%s/%s", rb3d_kind_folders[m->kind], m->folder, y.name);
			if (y.colors) {
				char f[200];
				colors_fields(&y, f, sizeof f);
				snprintf(line, sizeof line, LUA_TEXTURE_COLORS, texture, f);
			} else if (y.nfiles == 1) {
				snprintf(line, sizeof line, LUA_TEXTURE_PNG, texture, leaf_of(y.files[0]));
			} else {
				try_pictures(&y, false, pics, sizeof pics);
				snprintf(line, sizeof line, LUA_TEXTURE_LIST, texture, pics);
			}
			ui_lua_line(id, line);
		}
		try_pictures(&y, y.nfiles > 1, pics, sizeof pics);
		char entry[1800];
		snprintf(entry, sizeof entry, LUA_MODEL_TEXTURE, y.name, pics);
		elen += snprintf(entries + elen, elen < sizeof entries ? sizeof entries - elen : 0, "%s%s", i ? ", " : "", entry);
	}
	if (m->kind == RB3D_CHARA && e) {
		dim("Or on a mod's monster only, a model of its own:");
		char id[128];
		model_id(m, id, sizeof id);
		snprintf(line, sizeof line, LUA_MONSTER_TEXTURES, id, 100000 + e->no, entries);
		ui_lua_line("try-model", line);
	}
	/* the lines name each PNG by its file's name alone: two files of one name from two folders would
	 * be one file in the mod's textures folder */
	const char *same = same_leaf(t);
	if (same)
		red_text("Two tried PNGs from different folders are both named %s: give one another name in your mod's "
		         "textures folder, and in its line.", same);
}

/* The game's stock rooms, as a mod's quest map asks for them (rq.QuestArea's tileset and room): the
 * tilesets that have them, by the map numbers the game loads them by (its base plus the room). */
static const struct { int tileset, base; const char *name; } stock_sets[] = {
	{ 1, 1000, "CAVE" }, { 2, 2000, "FOREST" }, { 3, 3000, "BUILDING" }, { 4, 4000, "SNOW" }, { 5, 5000, "CASTLE" },
	{ 6, 6000, "FIELD" }, { 7, 7000, "MOUNTAIN" }, { 9, 10000, "WATER_CAVE" }, { 10, 11000, "BURNING_FOREST" },
	{ 13, 14000, "WATERSIDE" }, { 14, 15000, "MALGRID" }, { 20, 16000, "MALGRID_X" }, { 21, 17000, "MALGRID_X_DEEP" },
};

static bool stock_room(int tileset, int room)
{
	static const int rooms[] = { 1, 2, 101, 102, 201, 202, 203, 204, 301, 302 };
	for (size_t i = 0; i < sizeof rooms / sizeof rooms[0]; i++)
		if (rooms[i] == room)
			return true;
	return room >= 401 && room <= 409 && (tileset == 14 || tileset == 20 || tileset == 21);
}

/* The game's fixed maps a mod's quest map takes (rq.QuestArea's fixed), each with its exits. */
static const struct { int no; const char *exits; } fixed_maps[] = {
	{ 11, "NSEW" }, { 12, "NSEW" }, { 13, "S" }, { 14, "NS" }, { 15, "EW" }, { 16, "NSEW" }, { 17, "E" }, { 18, "NSEW" },
	{ 19, "NSEW" }, { 20, "NS" }, { 21, "NS" }, { 22, "EW" }, { 23, "NSEW" }, { 24, "NS" }, { 25, "SEW" }, { 26, "NW" },
	{ 27, "EW" }, { 28, "EW" }, { 29, "NW" }, { 30, "" }, { 31, "S" }, { 34, "NSEW" }, { 35, "N" }, { 36, "" },
	{ 37, "" }, { 38, "SEW" }, { 39, "NSEW" }, { 40, "EW" }, { 41, "NSEW" }, { 42, "NSEW" }, { 43, "S" }, { 44, "N" },
	{ 45, "W" }, { 46, "E" }, { 47, "NSEW" }, { 48, "NSEW" }, { 49, "NSEW" }, { 54, "NSEW" }, { 55, "" }, { 61, "NSEW" },
	{ 62, "E" }, { 63, "N" }, { 64, "S" }, { 65, "NS" }, { 66, "NE" }, { 67, "EW" }, { 68, "SW" }, { 69, "" },
	{ 70, "N" }, { 71, "" }, { 72, "NEW" }, { 73, "" }, { 74, "NS" }, { 75, "" }, { 76, "EW" }, { 77, "NSEW" },
	{ 78, "NSEW" }, { 83, "NSEW" }, { 101, "NSEW" }, { 103, "NSEW" }, { 104, "NSEW" }, { 105, "NSEW" }, { 106, "NSEW" },
	{ 121, "NSEW" }, { 122, "NSEW" }, { 123, "NSEW" }, { 124, "NSEW" }, { 125, "NSEW" }, { 141, "NSEW" }, { 142, "NSEW" },
	{ 143, "NSEW" }, { 144, "NSEW" }, { 161, "NSEW" }, { 162, "NSEW" }, { 163, "NSEW" }, { 240, "NSEW" }, { 301, "NSEW" },
	{ 302, "NSEW" }, { 307, "W" }, { 308, "" }, { 311, "NSE" }, { 313, "NSEW" }, { 315, "NSEW" }, { 317, "NSEW" },
	{ 322, "NSEW" }, { 323, "NSEW" }, { 328, "E" },
};

/* The area of a mod's quest map on the game's room of map number no: a stock room's or a fixed map's
 * fields; false for a map number a quest map does not take. */
static bool game_area(int no, char *out, size_t n)
{
	char area[200], exits[40] = "";
	for (size_t i = 0; i < sizeof fixed_maps / sizeof fixed_maps[0]; i++) {
		if (fixed_maps[i].no != no)
			continue;
		if (fixed_maps[i].exits[0])
			snprintf(exits, sizeof exits, LUA_AREA_EXITS, fixed_maps[i].exits);
		snprintf(area, sizeof area, LUA_AREA_FIXED, no, exits);
		snprintf(out, n, LUA_MAP_AREA, area);
		return true;
	}
	for (size_t i = 0; i < sizeof stock_sets / sizeof stock_sets[0]; i++) {
		int room = no - stock_sets[i].base;
		if (room < 0 || room >= 1000 || !stock_room(stock_sets[i].tileset, room))
			continue;
		snprintf(area, sizeof area, LUA_AREA_STOCK, stock_sets[i].name, room);
		snprintf(out, n, LUA_MAP_AREA, area);
		return true;
	}
	return false;
}

/* The game room's lines: an area on it for each map number the game loads it by that a mod's quest
 * map takes. */
static void room_lines(const struct rb3d_model *m)
{
	igSeparatorText("From a mod");
	int shown = 0;
	char line[512];
	for (int i = 0; i < m->nmap_nos; i++) {
		if (!game_area(m->map_nos[i], line, sizeof line))
			continue;
		if (!shown++)
			dim("An area of a mod's quest map (rq.quests.define's map) on this room:");
		if (shown > 6)
			continue;
		char id[32];
		snprintf(id, sizeof id, "room-%d", i);
		ui_lua_line(id, line);
	}
	if (shown > 6)
		dim("And %d more map %s of the game's on it.", shown - 6, plural(shown - 6, "number", "numbers"));
	if (!shown && m->nmap_nos)
		dim("A room of the game's own quests (map %d%s): a mod's quest map takes the game's stock rooms and fixed "
		    "maps, not this one.", m->map_nos[0], m->nmap_nos > 1 ? " and others" : "");
	else if (!shown)
		dim("A room no map of the game's loads (none in MapInfo.acx).");
}

static void lua_lines(const struct rb3d_model *m)
{
	const struct rb3d_entry *e = shown_entry();
	char line[512];
	if (m->kind == RB3D_CHARA && e) {
		igSeparatorText("From a mod");
		dim("Model %d of the game's table, for a mod's monster; a copy of it, whose size and place can change:",
		    100000 + e->no);
		char id[128];
		model_id(m, id, sizeof id);
		snprintf(line, sizeof line, LUA_MONSTER_MODEL, id, 100000 + e->no);
		ui_lua_line("model", line);
	} else if (m->kind == RB3D_BG && m->bg_no >= 0) {
		igSeparatorText("From a mod");
		dim("A fight of a mod's on this background:");
		snprintf(line, sizeof line, LUA_BATTLE_BG, m->folder);
		ui_lua_line("bg", line);
	} else if (m->kind == RB3D_ETC && m->look) {
		igSeparatorText("From a mod");
		dim("A mod's own object on a quest's map, with this look:");
		snprintf(line, sizeof line, LUA_PLACE_LOOK, m->look);
		ui_lua_line("look", line);
	} else if (m->kind == RB3D_MAP) {
		room_lines(m);
	}
	if (T.loaded == T.sel)
		try_lines(m, e);
}

/* A grid of the folder's pictures (indexes in G.sets[PK_TEX]); a click opens one in the 3D textures tab. */
static void picture_grid(const int *pics, int n, const char *id)
{
	const float cell = S(76);
	int cols = (int)(igGetContentRegionAvail().x / (cell + S(4)));
	if (cols < 1)
		cols = 1;
	igPushID_Str(id);
	for (int k = 0; k < n; k++) {
		int i = pics[k];
		const struct pic_entry *pe = &G.sets[PK_TEX].e[i];
		if (k % cols)
			igSameLine(0, S(4));
		V2 pos = igGetCursorScreenPos();
		igPushID_Int(k);
		if (igSelectable_Bool("##tex", false, 0, v2(cell, cell))) {
			set_select(PK_TEX, i);
			UI.want_tab = TAB_TEXTURES;
		}
		if (igIsItemHovered(0))
			igSetTooltip("%s\n%.1f KB", pe->title, pe->size / 1024.0);
		igPopID();
		struct thumb *t = pics_thumb(PK_TEX, i);
		if (t->tex)
			draw_fit_image(t->tex, t->w, t->h, v2(pos.x + S(4), pos.y + S(4)), cell - S(8));
	}
	igPopID();
}

/* "colour map", "colour and alpha map": the kinds a row is used as. */
static void kinds_text(unsigned kinds, char *out, size_t n)
{
	static const struct { unsigned bit; const char *name; } k[] = {
		{ RB3D_TEX_COLOR, "colour" }, { RB3D_TEX_ALPHA, "alpha" }, { RB3D_TEX_LIGHT, "light" },
		{ RB3D_TEX_NORMAL, "normal" }, { RB3D_TEX_SPECULAR, "specular" },
	};
	const char *names[5];
	int c = 0;
	for (int i = 0; i < 5; i++)
		if (kinds & k[i].bit)
			names[c++] = k[i].name;
	size_t len = 0;
	out[0] = 0;
	for (int i = 0; i < c && len < n; i++)
		len += snprintf(out + len, n - len, "%s%s", i == 0 ? "" : i == c - 1 ? " and " : ", ", names[i]);
	if (len < n)
		snprintf(out + len, n - len, "%s", c ? " map" : "texture");
}

static void save_row_png(const struct rb3d_model *m, const struct rb3d_texture *r, bool uv)
{
	char why[1200] = "";
	int w = 0, h = 0;
	uint8_t *px = uv ? rb3d_uv_map(G.h.red, m->path, r->name, &w, &h, why, sizeof why)
	                 : rb3d_texture_rgba(G.h.red, m->path, r->name, &w, &h, why, sizeof why);
	if (!px) {
		ui_status("Could not draw %s: %s", r->name, why);
		return;
	}
	char name[600], path[2048];
	const char *leaf = leaf_of(r->name);
	const char *dot = strrchr(leaf, '.');
	if (uv)
		snprintf(name, sizeof name, "%.*s_uv.png", dot ? (int)(dot - leaf) : (int)strlen(leaf), leaf);
	else
		snprintf(name, sizeof name, "%.*s.png", dot ? (int)(dot - leaf) : (int)strlen(leaf), leaf);
	if (win_pick_save(uv ? "Save the UV map as PNG" : "Save the texture as PNG", name, "png", path, sizeof path))
		ui_status(save_png(path, px, w, h) ? "Saved %s" : "Could not write %s", path);
	free(px);
}

/* Try a PNG (a PNG per frame for a texture with frames, picked together, taken in their names'
 * order) on row r, then load the model again with it; a refusal stays under the row. */
static void try_row(const struct rb3d_model *m, int r)
{
	const struct rb3d_texture *row = &T.rows.t[r];
	char **files = NULL;
	int n = 0;
	char title[600];
	if (row->frames > 1) {
		snprintf(title, sizeof title, "Try %d PNGs on %s, one per frame (taken in their names' order)", row->frames, row->name);
		if (!win_pick_open_many(title, "PNG pictures", "*.png", &files, &n))
			return;
	} else {
		char one[2048];
		snprintf(title, sizeof title, "Try a PNG on %s", row->name);
		if (!win_pick_open(title, "PNG pictures", "*.png", one, sizeof one))
			return;
		files = xmalloc(sizeof *files);
		files[n++] = xstrdup(one);
	}
	struct rb3d_tries *t = shown_tries();
	bool fresh = !t;
	if (fresh)
		t = rb3d_tries_new(G.h.red, m->path);
	if (rb3d_tries_png(t, row->name, (const char *const *)files, NULL, n, T.refusal, sizeof T.refusal)) {
		if (fresh) {
			rb3d_view_set_tries(T.v, t);
			T.warnings_seen = 0;
		}
		T.why_row = -1;
		T.refusal[0] = 0;
		reload();
	} else {
		if (fresh)
			rb3d_tries_free(t);
		T.why_row = r;
	}
	for (int i = 0; i < n; i++)
		free(files[i]);
	free(files);
}

static void untry_name(const char *name)
{
	struct rb3d_tries *t = shown_tries();
	if (rb3d_tries_untry(t, name))
		reload();
	T.why_row = -1;
}

/* Colours by numbers on the texture name ("*": every colour texture), from Colours...'s sliders,
 * then the model loaded again; a refusal stays under row r. */
static void set_colors(const struct rb3d_model *m, const char *name, int r)
{
	/* the numbers as the sliders show them: whole degrees, factors to the hundredth */
	double hue = round(T.col[0]), sat = round(T.col[1] * 100.0) / 100.0, light = round(T.col[2] * 100.0) / 100.0;
	struct rb3d_tries *t = shown_tries();
	bool fresh = !t;
	if (fresh)
		t = rb3d_tries_new(G.h.red, m->path);
	if (rb3d_tries_colors(t, name, hue, sat, light, T.refusal, sizeof T.refusal)) {
		if (fresh) {
			rb3d_view_set_tries(T.v, t);
			T.warnings_seen = 0;
		}
		T.why_row = -1;
		T.refusal[0] = 0;
		reload();
	} else {
		if (fresh)
			rb3d_tries_free(t);
		T.why_row = r;
	}
}

/* Colours...: the sliders start from what is tried on the texture name (or "*"'s on it), else from
 * the game's numbers (0, 1, 1). */
static void open_colors(const char *name)
{
	struct rb3d_tries *t = shown_tries();
	int k = rb3d_tries_find(t, name);
	if (k < 0 && strcmp(name, "*") && rb3d_tries_reaches(t, name))
		k = rb3d_tries_find(t, "*");
	struct rb3d_try y;
	if (k >= 0 && rb3d_tries_get(t, k, &y) && y.colors) {
		T.col[0] = (float)y.hue;
		T.col[1] = (float)y.saturation;
		T.col[2] = (float)y.lightness;
	} else {
		T.col[0] = 0;
		T.col[1] = 1;
		T.col[2] = 1;
	}
	igOpenPopup_Str("colours", 0);
}

/* Colours...'s popup: three sliders, the model loaded again when one is let go. */
static void colors_popup(const struct rb3d_model *m, const char *name, int r)
{
	if (!igBeginPopup("colours", 0))
		return;
	if (!strcmp(name, "*"))
		igTextUnformatted("Colours on every colour texture", NULL);
	else
		igText("Colours on %s", name);
	dim("The game's own picture, each frame, turned as RQ MOD turns it; grey, white and black stay grey.");
	dim("The model loads again when you let go of a slider.");
	bool apply = false;
	igSetNextItemWidth(S(280));
	igSliderFloat("Hue", &T.col[0], -360, 360, "%.0f degrees", ImGuiSliderFlags_AlwaysClamp);
	apply |= igIsItemDeactivatedAfterEdit();
	igSetNextItemWidth(S(280));
	igSliderFloat("Saturation", &T.col[1], 0, 4, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	apply |= igIsItemDeactivatedAfterEdit();
	igSetNextItemWidth(S(280));
	igSliderFloat("Lightness", &T.col[2], 0, 4, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	apply |= igIsItemDeactivatedAfterEdit();
	dim("Ctrl+click a slider to type a number.");
	if (apply)
		set_colors(m, name, r);
	if (T.why_row == r && T.refusal[0])
		red_text("%s", T.refusal);
	igEndPopup();
}

/* The colours on every colour texture ("*"), above the rows: what is tried, Colours... and The game's. */
static void star_row(const struct rb3d_model *m)
{
	bool any = false;
	for (int r = 0; r < T.rows.n && !any; r++)
		any = (T.rows.t[r].kinds & RB3D_TEX_COLOR) && !T.rows.t[r].missing;
	if (!any || !T.ok || T.loaded != T.sel)
		return;
	igPushID_Str("star");
	struct rb3d_tries *t = shown_tries();
	int k = rb3d_tries_find(t, "*");
	igAlignTextToFramePadding();
	dim("Every colour texture:");
	igSameLine(0, S(6));
	if (igSmallButton("Colours..."))
		open_colors("*");
	if (igIsItemHovered(0))
		igSetTooltip("The same colours by numbers on each colour texture of the model, as rq.monster.model's\n"
		             "textures[\"*\"] puts them; a texture tried by its name keeps its own try");
	colors_popup(m, "*", STAR_ROW);
	struct rb3d_try y;
	if (k >= 0 && rb3d_tries_get(t, k, &y)) {
		igSameLine(0, S(6));
		if (igSmallButton("The game's"))
			untry_name("*");
		if (igIsItemHovered(0))
			igSetTooltip("The game's own colours again on the textures it reached");
		char c[160];
		colors_text(&y, c, sizeof c);
		igPushStyleColor_Vec4(ImGuiCol_Text, v4(0.45f, 0.85f, 0.5f, 1));
		igTextWrapped("Tried: colours, %s", c);
		igPopStyleColor(1);
	}
	if (T.why_row == STAR_ROW && T.refusal[0])
		red_text("%s", T.refusal);
	igPopID();
}

static void texture_row(const struct rb3d_model *m, int r)
{
	const struct rb3d_texture *row = &T.rows.t[r];
	const float cell = S(64);
	igPushID_Int(r);
	V2 pos = igGetCursorScreenPos();
	int pic = T.row_pic[r];
	if (pic >= 0) {
		if (igSelectable_Bool("##pic", false, 0, v2(cell, cell))) {
			set_select(PK_TEX, pic);
			UI.want_tab = TAB_TEXTURES;
		}
		if (igIsItemHovered(0))
			igSetTooltip("Open it in the 3D textures tab");
		struct thumb *th = pics_thumb(PK_TEX, pic);
		if (th->tex)
			draw_fit_image(th->tex, th->w, th->h, v2(pos.x + S(3), pos.y + S(3)), cell - S(6));
	} else {
		igDummy(v2(cell, cell));
	}
	igSameLine(0, S(8));
	igBeginGroup();
	igTextWrapped("%s", row->name);
	char kinds[80];
	kinds_text(row->kinds, kinds, sizeof kinds);
	if (row->missing) {
		dim("%s · not in the folder", kinds);
	} else {
		char frames[48] = "";
		if (row->frames > 1)
			snprintf(frames, sizeof frames, " · %d frames", row->frames);
		dim("%s · %d x %d · alpha %s%s%s", kinds, row->w, row->h, row->alpha ? "yes" : "no", frames,
		    row->alpha_map ? " · its own alpha map" : "");
	}
	struct rb3d_tries *t = shown_tries();
	int k = rb3d_tries_find(t, row->name);
	struct rb3d_try y;
	if (k >= 0 && rb3d_tries_get(t, k, &y)) {
		char files[1600];
		size_t len = 0;
		files[0] = 0;
		for (int i = 0; i < y.nfiles && len < sizeof files; i++)
			len += snprintf(files + len, sizeof files - len, "%s%s", i ? ", " : "", leaf_of(y.files[i]));
		igPushStyleColor_Vec4(ImGuiCol_Text, v4(0.45f, 0.85f, 0.5f, 1));
		if (y.colors) {
			colors_text(&y, files, sizeof files);
			igTextWrapped("Tried: colours, %s", files);
		} else if (y.nfiles > 1) {
			igTextWrapped("Tried, frame by frame in this order: %s", files);
		} else {
			igTextWrapped("Tried: %s", files);
		}
		igPopStyleColor(1);
	} else if (rb3d_tries_reaches(t, row->name)) {
		dim("Tried: the colours on every colour texture");
	}
	if (!row->missing) {
		if (igSmallButton("Save as PNG..."))
			save_row_png(m, row, false);
		if (igIsItemHovered(0))
			igSetTooltip("The game's picture%s", row->frames > 1 ? " (its first frame)" : "");
		igSameLine(0, S(6));
		if (igSmallButton("Save the UV map..."))
			save_row_png(m, row, true);
		if (igIsItemHovered(0))
			igSetTooltip("The triangles the model draws with this file, white on see-through at the picture's\n"
			             "size: lay it over the picture in a paint program");
		if (T.ok && T.loaded == T.sel) {
			/* the tries on a line of their own, so the panel's width keeps them in view */
			if (igSmallButton(row->frames > 1 ? "Try PNGs..." : "Try a PNG..."))
				try_row(m, r);
			if (igIsItemHovered(0)) {
				if (row->frames > 1)
					igSetTooltip("A PNG per frame, %d picked together, taken in their names' order (frame2 before\n"
					             "frame10), drawn as RQ MOD draws a mod's pictures", row->frames);
				else
					igSetTooltip("A PNG drawn on the model as RQ MOD draws a mod's picture");
			}
			if (row->kinds & RB3D_TEX_COLOR) {
				igSameLine(0, S(6));
				if (igSmallButton("Colours..."))
					open_colors(row->name);
				if (igIsItemHovered(0))
					igSetTooltip("Colours by numbers on the game's picture%s: hue, saturation and lightness, as\n"
					             "RQ MOD turns them", row->frames > 1 ? ", each frame" : "");
				colors_popup(m, row->name, r);
			}
			if (k >= 0) {
				igSameLine(0, S(6));
				if (igSmallButton("The game's"))
					untry_name(row->name);
				if (igIsItemHovered(0))
					igSetTooltip("The game's own picture again");
			}
		}
	}
	if (T.why_row == r && T.refusal[0])
		red_text("%s", T.refusal);
	igEndGroup();
	igPopID();
}

static void textures(const struct rb3d_model *m)
{
	igSeparatorText("Its textures");
	if (!T.rows_ok) {
		if (!T.ntex) {
			igTextDisabled("No pictures in its folder.");
			return;
		}
		dim("%d %s in its folder; a click opens one in the 3D textures tab.", T.ntex, plural(T.ntex, "picture", "pictures"));
		picture_grid(T.tex, T.ntex, "all");
		return;
	}
	if (!T.rows.n)
		igTextDisabled("Its materials name no texture.");
	else
		dim("%d %s its materials use, as RQ MOD lists them; a picture opens in the 3D textures tab.", T.rows.n,
		    plural(T.rows.n, "texture", "textures"));
	star_row(m);
	for (int r = 0; r < T.rows.n; r++)
		texture_row(m, r);
	if (T.nother) {
		dim("%d other %s in its folder, which no material names:", T.nother, plural(T.nother, "picture", "pictures"));
		picture_grid(T.other, T.nother, "other");
	}
}

/* ---- a model file of a mod's own ---- */

/* The file as the view's code takes a model: a monster's (Chara), its animations as its MOTs. */
static void file_model(void)
{
	static char label[700], none[1] = "";
	memset(&T.fm, 0, sizeof T.fm);
	T.fm.kind = T.file.background ? RB3D_BG : T.file.room ? RB3D_MAP : RB3D_CHARA;
	T.fm.folder = T.file.stem;
	T.fm.raw_folder = T.file.stem;
	T.fm.path = T.file.background ? MOD_BG_PATH : T.file.room ? MOD_ROOM_PATH : MOD_MODEL_PATH;
	snprintf(label, sizeof label, "a %s of a mod's own, from %s", T.file.background ? "fight background" :
	         T.file.layout ? "room built from a layout" : T.file.room ? "room" : "model", T.file.name);
	T.fm.label = label;
	T.fm.en = none;
	T.fm.entry = T.fm.bg_no = T.fm.object = T.fm.bg_filter = -1;
	T.fm.mots = T.file.anim_names;
	T.fm.mots_raw = T.file.anim_mots;
	T.fm.nmots = T.file.nanims;
	T.fm.has_pol = T.file.glb != NULL;
	T.fm.pol_size = (uint32_t)T.file.bytes;
}

/* The animation each moment plays: one picked here that the file still has, else the one its name
 * gives. prev (NULL for another file): the file read before, whose picks are kept by their names. */
static void file_moments(const struct mod_model *prev)
{
	for (int k = 0; k < MOMENT_COUNT; k++) {
		int a = -1;
		if (prev && T.picked[k] && T.anim[k] >= 0 && T.anim[k] < prev->nanims)
			a = mod_model_anim(&T.file, prev->anim_names[T.anim[k]]);
		T.anim[k] = a >= 0 ? a : T.file.moment[k];
		T.picked[k] = a >= 0 && a != T.file.moment[k];
	}
}

/* Reads the file at path in the place of the one open (the same file keeps what was picked for it, and
 * is read as it was, a room or a model), as a room when mode is 1, a model when 0, else by what it is,
 * and picks it, for load() to show. False with why when it does not read at all (the one open
 * stays). */
static bool open_file_as(const char *path, int mode, char *why, size_t n)
{
	init();
	if (!G.h.red || !G.f.red || !T.l.n) {
		snprintf(why, n, "%s has no 3D models: a model file opens with Rance Quest Magnum's folder", G.title);
		return false;
	}
	load_prefs();
	struct mod_model m;
	if (!mod_model_open_auto(path, mode, &m, why, n))
		return false;
	T.room_mode = mode;
	bool again = T.file.path && !strcmp(T.file.path, m.path) && T.file.room == m.room &&
	             T.file.background == m.background;
	/* the view may still hold what it built from the file open: freed once it has loaded another */
	mod_model_free(&T.old);
	T.old = T.file;
	T.file = m;
	if (!again)
		T.fscale = 1;
	file_moments(again ? &T.old : NULL);
	file_model();
	file_entry();
	T.seen = 0;
	bool shown = T.sel == SEL_FILE && T.loaded == SEL_FILE;
	T.sel = SEL_FILE;
	T.loaded = again && shown ? SEL_AGAIN : SEL_NEW;
	if (!T.file_fight && !T.shot && !T.file.room && !T.file.background) {
		/* the first file opened stands in a fight beside its base, seen as a fight sees it */
		T.file_fight = true;
		int bg = rb3d_list_find(&T.l, RB3D_BG, DEFAULT_FIGHT);
		for (int i = 0; bg < 0 && i < T.l.n; i++)
			if (T.l.m[i].kind == RB3D_BG)
				bg = i;
		if (bg >= 0 && T.fight < 0) {
			T.fight = bg;
			T.fight_cam[0] = true;
		}
	}
	return true;
}

static bool open_file(const char *path, char *why, size_t n)
{
	bool same = T.file.path && !strcmp(T.file.path, path);
	return open_file_as(path, same ? T.room_mode : -1, why, n);
}

static void reread_file(bool changed)
{
	char why[1200], *path = xstrdup(T.file.path);
	if (open_file(path, why, sizeof why))
		ui_status(changed ? "%s changed: read again" : "Read %s again", T.file.name);
	else
		ui_status("%s", why);   /* gone or not read: what was read stays */
	free(path);
}

static void close_file(void)
{
	rb3d_set_mod_model(NULL, NULL);
	mod_model_free(&T.old);
	T.old = T.file;   /* freed once the view has loaded another model */
	memset(&T.file, 0, sizeof T.file);
	memset(&T.fm, 0, sizeof T.fm);
	T.sel = T.n ? T.idx[0] : T.l.n ? 0 : -1;
	T.scroll = true;
}

/* The file shown, looked at twice a second: read again when a change is still there at the next look,
 * so a file still being written is not read half way. */
static void look_at_file(void)
{
	if (!T.file.path || T.sel != SEL_FILE || T.shot)
		return;
	double now = igGetTime();
	if (now < T.next_look)
		return;
	T.next_look = now + 0.5;
	unsigned long long s = win_file_stamp(T.file.path);
	if (!s || s == T.file.stamp) {
		T.seen = 0;
		return;
	}
	if (s != T.seen) {
		T.seen = s;
		return;
	}
	reread_file(true);
}

/* The moment k plays animation a: the Lua line's motions gets it unless its name gives it; the view
 * plays it. */
static void pick_moment(int k, int a)
{
	T.anim[k] = a;
	T.picked[k] = a != T.file.moment[k];
	if (T.loaded != SEL_FILE)
		return;
	make_file_choices();
	int c = first_playable();
	for (int i = 0; i < T.nch; i++)
		if (T.ch[i].game && !strcmp(T.ch[i].name, moments[k].key)) {
			c = i;
			break;
		}
	play_choice(c);
	T.playing = true;
	T.last = igGetTime();
}

static void set_base(int model)
{
	T.base = model;
	if (!T.shot) {
		char v[16];
		snprintf(v, sizeof v, "%d", model);
		settings_set("3d_base", v);
	}
	file_entry();
	if (T.fight >= 0)
		apply_fight();
}

/* A model's attack effects as Rance Quest's effect table gives them (effects.tsv), each a button that
 * opens the file in the Flash tab. base: a mod's model file, which plays its base's. */
static void attack_effects(int model, bool base)
{
	static const char *const motions[4] = { "Attack", "Big attack", "A skill's", "A skill's" };
	const struct fx_row *r = game_effects(model);
	int shown = 0;
	for (int k = 0; r && k < 4; k++) {
		if (!r->name[k] || !r->name[k][0])
			continue;
		if (!shown++)
			igSeparatorText(base ? "Its base's attack effects" : "Its attack effects");
		char label[600];
		snprintf(label, sizeof label, "%s: %s##fx%d", motions[k], r->name[k], k);
		if (igSmallButton(label)) {
			if (flash_select_in(FLASH_MONSTER, r->name[k]))
				UI.want_tab = TAB_FLASH;
			else
				ui_status("No file Data\\Flash\\Monster\\%s.swf in the game's Flash archive", r->name[k]);
		}
		if (igIsItemHovered(0))
			igSetTooltip("Data/Flash/Monster/%s.swf, played %s as the monster starts its %s;\n"
			             "opens it in the Flash tab", r->name[k], r->kind[k] ? "over the screen from its top left" :
			             "at the monster's place", k == 0 ? "attack" : k == 1 ? "big attack" : "skill");
		igSameLine(0, S(8));
		dim("%s", r->kind[k] ? "over the screen" : "at the monster");
	}
	if (r && (r->name[2] && r->name[2][0]))
		dim("The skill's effect plays for one skill of the game's own, which its code gives this model.");
	if (base) {
		if (!shown)
			dim("Its base, model %d, plays no attack effect (the game's effect table has no row for it).", model);
		dim("A mod's model plays its base's unless rq.monster.model's effects names its own: a file in "
		    "Data/Flash/Monster, the game's or one added with rq.image.add_flash.");
	} else if (!shown) {
		igSeparatorText("Its attack effects");
		dim("None: the game's effect table has no row for model %d, so its attacks play no Flash effect.", model);
	}
}

/* "100122 · Cockroach · gokiburi": a monster's model by its number. */
static void base_label(int model, char *out, size_t n)
{
	const struct rb3d_entry *e = rb3d_list_entry(&T.l, model);
	int k = e ? model_index(model) : -1;
	if (k < 0) {
		snprintf(out, n, "%d", model);
		return;
	}
	const struct rb3d_model *m = &T.l.m[k];
	snprintf(out, n, "%d · %s · %s", model, m->en[0] ? m->en : e->name && e->name[0] ? e->name : m->label, m->folder);
}

static void file_buttons(void)
{
	igSeparator();
	if (T.ok && T.loaded == SEL_FILE) {
		if (igButton("Save this frame as PNG...", v2(-1, 0)))
			save_frame(&T.fm);
		if (igIsItemHovered(0))
			igSetTooltip("The view at its size, see-through where nothing is drawn");
	}
	if (igButton("Read the file again", v2(-1, 0)))
		reread_file(false);
	if (igIsItemHovered(0))
		igSetTooltip("The tab reads it again by itself when the file changes (saved again from Blender)");
	if (igButton("Close the file", v2(-1, 0)))
		close_file();
}

static void moment_rows(const struct mod_model *f)
{
	for (int k = 0; k < MOMENT_COUNT; k++) {
		const struct moment *mo = &moments[k];
		int a = T.anim[k];
		char prev[400];
		if (a >= 0)
			snprintf(prev, sizeof prev, "%s%s", f->anim_names[a], a == f->moment[k] ? "  (by its name)" : "");
		else
			snprintf(prev, sizeof prev, "%s", k == MOMENT_BIG_ATTACK ? "None: the attack plays" : "None");
		igTextDisabled("%s", mo->title);
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		igPushID_Int(k);
		if (igBeginCombo("##moment", prev, ImGuiComboFlags_HeightLarge)) {
			if (a < 0)
				igSelectable_Bool(prev, true, ImGuiSelectableFlags_Disabled, v2(0, 0));
			for (int i = 0; i < f->nanims; i++) {
				char lab[400];
				snprintf(lab, sizeof lab, "%s · %d %s%s", f->anim_names[i], f->anim_frames[i],
				         plural(f->anim_frames[i], "frame", "frames"), i == f->moment[k] ? "  (by its name)" : "");
				igPushID_Int(i);
				if (igSelectable_Bool(lab, i == a, 0, v2(0, 0)))
					pick_moment(k, i);
				igPopID();
			}
			igEndCombo();
		}
		if (igIsItemHovered(0))
			igSetTooltip("By default the animation named %s, or whose name ends in _%s (in any case)", mo->game, mo->game);
		igPopID();
		if (a < 0 && mo->needed)
			red_text("No animation for %s: RQ MOD refuses it as a monster's model. Name one %s (or ending in _%s), "
			         "or pick one here for the Lua line's motions.", mo->key, mo->game, mo->game);
		else if (a >= 0 && a == f->moment[k] && f->others[k])
			dim("%d more %s end in _%s: the first is taken.", f->others[k], plural(f->others[k], "animation", "animations"),
			    mo->game);
	}
}

static void base_row(void)
{
	char prev[400];
	base_label(T.base, prev, sizeof prev);
	igTextDisabled("Its base");
	igSameLine(S(100), -1);
	igSetNextItemWidth(-1);
	if (igBeginCombo("##base", prev, ImGuiComboFlags_HeightLarge)) {
		for (int no = 1; no < T.l.ne; no++) {
			const struct rb3d_entry *e = &T.l.e[no];
			if (!e->poly || model_index(100000 + no) < 0)
				continue;
			char lab[400];
			base_label(100000 + no, lab, sizeof lab);
			igPushID_Int(no);
			if (igSelectable_Bool(lab, 100000 + no == T.base, 0, v2(0, 0)))
				set_base(100000 + no);
			igPopID();
		}
		igEndCombo();
	}
	if (igIsItemHovered(0))
		igSetTooltip("The game monster whose model this one takes the place of (rq.monster.model's base): its\n"
		             "attack effects and its shadow are this model's, and it stands beside it in a fight here");
	igTextDisabled("Its size");
	igSameLine(S(100), -1);
	igSetNextItemWidth(-1);
	if (igDragFloat("##scale", &T.fscale, 0.01f, 0.01f, 50.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
		file_entry();
		if (T.fight >= 0)
			apply_fight();
	}
	if (igIsItemHovered(0))
		igSetTooltip("rq.monster.model's scale: 1 draws the file's metres as they are. Drag, or double-click to type.");
}

/* "Read it as a room", "Read it as a layout": the file read again the other way. */
static void room_toggle(void)
{
	const struct mod_model *f = &T.file;
	if (f->json) {
		bool layout = f->layout;
		if (igCheckbox("Read it as a layout", &layout)) {
			T.room_mode = layout ? 2 : 1;
			reread_file(false);
		}
		if (igIsItemHovered(0))
			igSetTooltip("As rq.dungeon.room reads its layout: a JSON file of cells (\"skin\" and \"cells\"), built in one\n"
			             "of RQ MOD's skins from the game's pictures and props. A .json is read as a layout by itself;\n"
			             "unticked, the file is read as a glTF file.");
		if (f->layout)
			return;
	}
	bool bg = f->background;
	if (igCheckbox("Read it as a fight background", &bg)) {
		T.room_mode = bg ? 3 : 0;
		reread_file(false);
	}
	if (igIsItemHovered(0))
		igSetTooltip("As rq.battle.background reads its file: drawn by the fight's camera with a monster on each of\n"
		             "its five places, checked for what the camera sees and a floor under each place. A file is read\n"
		             "as a fight background by itself when it is in a folder named backgrounds.");
	if (f->background)
		return;
	bool room = f->room;
	if (igCheckbox("Read it as a room", &room)) {
		T.room_mode = room ? 1 : 0;
		reread_file(false);
	}
	if (igIsItemHovered(0))
		igSetTooltip("As rq.dungeon.room reads a room's file: its walk mesh, its markers, its cells. A file is read\n"
		             "as a room by itself when it is in a folder named rooms or has a walk mesh (a mesh named walk\n"
		             "or collision).");
}

/* A room's markers, as the view draws them. */
static void room_marks_facts(const struct mod_model *f)
{
	struct rq_glb_marks m;
	if (!mod_model_room_marks(f, &m))
		return;
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
	if (f->start_given)
		fact("Start", "none in the file: the line gives %d,%d facing S", m.start.x, m.start.z);
	else
		fact("Start", "%d,%d facing %c (%s)", m.start.x, m.start.z, m.facing, m.start.name);
	int nexits = 0;
	for (int s = 0; s < 4; s++) {
		if (!m.has_exit[s])
			continue;
		const char *key = nexits++ ? "" : "Exits";
		fact(key, "%c on %d,%d (%s), the party arriving on %d,%d", sides[s], m.exits[s].x, m.exits[s].z, m.exits[s].name,
		     m.exits[s].x + dx[s], m.exits[s].z + dz[s]);
	}
	if (!nexits)
		fact("Exits", "none");
	fact("Spots", "%d of the game's 25", m.nspots);
	for (int i = 0; i < m.nspots; i++)
		dim("%d on %d,%d (%s)", i + 1, m.spots[i].x, m.spots[i].z, m.spots[i].name);
	fact("Wide spots", "%d of the game's 5", m.nwide);
	for (int i = 0; i < m.nwide; i++)
		dim("%d on %d,%d (%s)", i + 1, m.wide[i].x, m.wide[i].z, m.wide[i].name);
}

/* The layout's room written for Blender, where the creator picks. */
static void export_room(void)
{
	const struct mod_model *f = &T.file;
	char name[700], path[2048], err[1200];
	snprintf(name, sizeof name, "%s.glb", f->stem);
	if (!win_pick_save("Export the room for Blender", name, "glb", path, sizeof path))
		return;
	char rel[760];
	snprintf(rel, sizeof rel, "rooms/%s", f->name);
	struct rb3d_room_export ex;
	if (rb3d_layout_export(f->built, rel, path, APP_NAME " " BROWSER_VERSION, &ex, err, sizeof err))
		ui_status("Exported %s (%.0f KB, %d %s, %d %s as empties): it holds the game's pictures, for your own use, "
		          "never in a mod's release", path, ex.bytes / 1024.0, ex.pictures, plural(ex.pictures, "picture", "pictures"),
		          ex.markers, plural(ex.markers, "marker", "markers"));
	else
		ui_status("Could not export %s: %s", f->name, err);
}

/* What the builder made of the layout's cells, as RQ MOD's log line says it, and its export. */
static void layout_facts(const struct mod_model *f)
{
	if (!f->built || !f->built->layout)
		return;
	struct rq_layout_info li;
	rq_layout_info(f->built->layout, &li);
	igSeparatorText("The layout");
	if (li.own) {
		fact("Skin", "%s, a skin file of the mod's own on the %s skin's rules (the game's tileset %d)", li.skin, li.base,
		     li.kind);
		if (li.folder[0])
			fact("Its pictures", "%s\\%s, the base's from the game's files", li.folder, li.picture);
		else
			fact("Its pictures", "%s, the mod's own", li.picture);
	} else {
		fact("Skin", "%s (the game's tileset %d)", li.skin, li.kind);
		fact("Its pictures", "%s\\%s, from the game's files", li.folder, li.picture);
	}
	fact("Floor", "%d %s, %d floor %s", li.floor, plural(li.floor, "cell", "cells"), li.floor_tiles,
	     plural(li.floor_tiles, "tile", "tiles"));
	fact("Built", "%d %s, a top of %d %s, %d drawn triangles", li.walls, plural(li.walls, "wall", "walls"), li.top,
	     plural(li.top, "cell", "cells"), li.triangles);
	if (li.props || li.scattered || li.standing || li.on_top)
		fact("Props", "%d of the layout's (%d wall %s, %d standing), %d scattered by the skin, %d on the top", li.props,
		     li.tile_props, plural(li.tile_props, "tile", "tiles"), li.standing, li.scattered, li.on_top);
	if (li.raised || li.ramps || li.stairs || li.ledges)
		fact("Heights", "%d raised %s, %d ramp %s, %d of stairs, %d %s, the highest at %.1f m", li.raised,
		     plural(li.raised, "cell", "cells"), li.ramps, plural(li.ramps, "cell", "cells"), li.stairs, li.ledges,
		     plural(li.ledges, "ledge", "ledges"), li.highest);
	if (li.rough)
		fact("Rough walls", "variation %.2f, seed %d, %d %s placed by hand", li.variation, li.seed, li.corners,
		     plural(li.corners, "corner", "corners"));
	if (li.water)
		fact("Water", "over %d %s", li.water, plural(li.water, "cell", "cells"));
	if (li.drops)
		fact("Drops", "%d solid %s, %d %s", li.drops, plural(li.drops, "cell", "cells"), li.cliffs,
		     plural(li.cliffs, "cliff", "cliffs"));
	if (li.stream)
		fact("Stream", "%d %s past the exits", li.stream, plural(li.stream, "cell", "cells"));
	fact("Its check", "%.1f ms, as RQ MOD builds it at the call", f->built->ms);
}

/* A skin file's picture as a texture, made again when the file is read again. */
static struct {
	char path[1024];
	unsigned long long stamp;
	unsigned tex;
	int w, h;
	char why[300];
	struct rq_layout_square *sq;
	int nsq;
} SKP;

static void skin_picture_make(const struct mod_model *f, const struct rq_layout_own *own, const struct rq_layout_skin *sk)
{
	if (!strcmp(SKP.path, f->path) && SKP.stamp == f->stamp)
		return;
	tex_free(SKP.tex);
	free(SKP.sq);
	memset(&SKP, 0, sizeof SKP);
	snprintf(SKP.path, sizeof SKP.path, "%s", f->path);
	SKP.stamp = f->stamp;
	SKP.nsq = rq_layout_squares(f->skin_file, NULL, 0);
	SKP.sq = xcalloc(SKP.nsq ? (size_t)SKP.nsq : 1, sizeof *SKP.sq);
	rq_layout_squares(f->skin_file, SKP.sq, SKP.nsq);
	struct cg *cg = NULL;
	if (own->picture) {
		size_t size = 0;
		const uint8_t *png = rq_layout_own_picture(f->skin_file, &size);
		cg = png ? rq_pixels_png(png, size, RQ_PIXELS_TEXTURE_SIDE, SKP.why, sizeof SKP.why) : NULL;
	} else {
		const struct rq_layout_game *g = mod_model_layout_game();
		cg = g && g->picture ? g->picture(g->ctx, sk->folder, sk->picture) : NULL;
		if (!cg)
			snprintf(SKP.why, sizeof SKP.why, "the base's picture is not in the game's files");
	}
	if (!cg)
		return;
	SKP.w = cg->metrics.w;
	SKP.h = cg->metrics.h;
	SKP.tex = tex_from_rgba(cg->pixels, SKP.w, SKP.h);
	cg_free(cg);
}

/* The skin's picture with its grid, each square the room is drawn with outlined, its names under the
 * mouse. */
static void skin_picture(const struct rq_layout_own *own)
{
	if (!SKP.tex) {
		dim("Its picture cannot be shown%s%s", SKP.why[0] ? ": " : "", SKP.why);
		return;
	}
	float avail = igGetContentRegionAvail().x;
	float k = avail / (float)SKP.w;
	if (k * SKP.h > S(520))
		k = S(520) / (float)SKP.h;
	float w = k * SKP.w, h = k * SKP.h;
	V2 a = igGetCursorScreenPos();
	V2 b = v2(a.x + w, a.y + h);
	igInvisibleButton("##skinpic", v2(w, h), 0);
	bool hover = igIsItemHovered(0);
	ImDrawList *dl = igGetWindowDrawList();
	draw_checker(dl, a, b, S(8), 0xff595959, 0xff7a7a7a);
	ImDrawList_AddImage(dl, texref(SKP.tex), a, b, v2(0, 0), v2(1, 1), 0xffffffff);
	int cols = own->columns, rows = own->rows;
	if (cols < 1 || rows < 1)
		return;
	float cw = w / cols, ch = h / rows;
	for (int c = 1; c < cols; c++)
		ImDrawList_AddLine(dl, v2(a.x + c * cw, a.y), v2(a.x + c * cw, b.y), 0x60ffffff, 1);
	for (int r = 1; r < rows; r++)
		ImDrawList_AddLine(dl, v2(a.x, a.y + r * ch), v2(b.x, a.y + r * ch), 0x60ffffff, 1);
	for (int i = 0; i < SKP.nsq; i++) {
		const struct rq_layout_square *q = &SKP.sq[i];
		if (q->col < 0 || q->row < 0 || q->col >= cols || q->row >= rows)
			continue;
		V2 qa = v2(a.x + q->col * cw + 1, a.y + q->row * ch + 1), qb = v2(qa.x + cw - 2, qa.y + ch - 2);
		/* cyan over a dark edge: seen on any picture's colours */
		ImDrawList_AddRect(dl, qa, qb, 0xb0000000, 0, 3.5f, 0);
		ImDrawList_AddRect(dl, qa, qb, 0xffffe040, 0, 1.5f, 0);
	}
	ImDrawList_AddRect(dl, v2(a.x - 1, a.y - 1), v2(b.x + 1, b.y + 1), 0x50ffffff, 0, 1, 0);
	if (!hover)
		return;
	V2 m = igGetMousePos();
	int col = (int)((m.x - a.x) / cw), row = (int)((m.y - a.y) / ch);
	if (col < 0 || row < 0 || col >= cols || row >= rows)
		return;
	ImDrawList_AddRect(dl, v2(a.x + col * cw, a.y + row * ch), v2(a.x + (col + 1) * cw, a.y + (row + 1) * ch), 0xffffffff,
	                   0, 2, 0);
	char tip[900];
	int n = snprintf(tip, sizeof tip, "[%d, %d]", col, row);
	int found = 0;
	for (int i = 0; i < SKP.nsq && n < (int)sizeof tip - 60; i++) {
		const struct rq_layout_square *q = &SKP.sq[i];
		bool dup = false;
		for (int j = 0; j < i && !dup; j++)
			dup = SKP.sq[j].col == q->col && SKP.sq[j].row == q->row && !strcmp(SKP.sq[j].what, q->what);
		if (q->col == col && q->row == row && !dup)
			n += snprintf(tip + n, sizeof tip - n, "%s%s", found++ ? ", " : ": ", q->what);
	}
	if (!found)
		snprintf(tip + n, sizeof tip - n, ": not used by the room");
	igSetTooltip("%s", tip);
}

/* A skin file of the mod's own opened alone: its base, its picture with its squares named, its floor
 * tiles and props, and how a layout names it. */
static void skin_facts(const struct mod_model *f)
{
	struct rq_layout_own own;
	struct rq_layout_skin sk;
	if (!f->skin_file || !rq_layout_own(f->skin_file, &own, &sk))
		return;
	const char *base = rq_layout_skin_name(own.base);
	igSeparatorText("The skin file");
	fact("Base", "%s: its rules (%s walls, its light map, its heights%s%s%s%s)", base ? base : "?",
	     sk.rough ? "rough" : "straight", sk.water ? ", its water" : "", sk.sky ? ", its sky" : "",
	     sk.drop ? ", its cliffs" : "", sk.stream ? ", its stream" : "");
	if (own.picture)
		fact("Picture", "%s, %d by %d pixels, %d by %d squares of %d", own.picture, own.picture_w, own.picture_h,
		     own.columns, own.rows, own.square_px);
	else
		fact("Picture", "the %s skin's, from the game's files (%d by %d squares)", base ? base : "?", own.columns,
		     own.rows);
	char line[1200];
	int n = 0;
	struct rq_layout_tile_info ti;
	for (int k = 0; rq_layout_own_floor(f->skin_file, k, &ti) && n < (int)sizeof line - 80; k++)
		n += snprintf(line + n, sizeof line - n, "%s%s%s (%s)", k ? ", " : "", ti.name, k ? "" : " '.'", ti.pattern);
	fact("Floor tiles", "%s", n ? line : "none");
	struct rq_layout_prop_info pi;
	int np = 0;
	for (int k = 0; rq_layout_own_prop(f->skin_file, k, &pi); k++)
		np++;
	fact("Props", "%d, %d of its own %s", np, own.own_props, plural(own.own_props, "model's", "models'"));
	for (int k = 0; rq_layout_own_prop(f->skin_file, k, &pi); k++) {
		const char *how = !pi.free ? (pi.mesh ? "against a wall" : "a wall's square") : pi.top ? "on the top"
		                                                                                     : "standing";
		if (pi.file)
			dim("  %s: %s, %s's %s%s%s", pi.name, how, pi.file, pi.node, pi.light ? ", lights the floor" : "",
			    pi.scattered ? ", scattered" : "");
		else
			dim("  %s: %s, the %s skin's%s%s", pi.name, how, base ? base : "?", pi.light ? ", lights the floor" : "",
			    pi.scattered ? ", scattered" : "");
	}
	skin_picture_make(f, &own, &sk);
	dim("Its picture, the squares the room is drawn with outlined (the mouse names each):");
	skin_picture(&own);
	dim("Drawn in a room of samples: each floor tile in a block, each prop once%s.", f->sample_left ?
	    "; its stairs (a ramp's) and a wall's prop wider than its cell left out" : "");
	if (G.rq) {
		igSeparatorText("From a mod");
		dim("A layout names it by its path from the mod's folder:");
		snprintf(line, sizeof line, "\"skin\": \"%s\"", own.path);
		ui_lua_line("skin-file", line);
	}
}

static void right_room(void)
{
	const struct mod_model *f = &T.file;
	if (f->skin)
		skin_facts(f);
	if (f->layout)
		layout_facts(f);
	igSeparatorText("The room");
	fact("Meshes", "%d, with %d %s and %d %s", f->meshes, f->triangles, plural(f->triangles, "triangle", "triangles"),
	     f->materials, plural(f->materials, "material", "materials"));
	fact("Pictures", "%d", f->pictures);
	fact("Its box", "%.2f across, %.2f up, %.2f deep (metres)", f->size[0], f->size[1], f->size[2]);
	fact("Walk mesh", "%d %s on %d %s (not drawn by the game)", f->walk_triangles,
	     plural(f->walk_triangles, "triangle", "triangles"), f->walk_points, plural(f->walk_points, "point", "points"));
	if (f->walk_joined || f->walk_dropped)
		dim("%d %s welded into others (closer than 1 mm), %d %s of no area left out", f->walk_joined,
		    plural(f->walk_joined, "point", "points"), f->walk_dropped, plural(f->walk_dropped, "triangle", "triangles"));
	fact("Floor", "%d %s of the 2,500, %d reached from the %s", f->floor, plural(f->floor, "cell", "cells"), f->reached,
	     f->start_given ? "line's start" : "start");
	igSeparatorText("Its markers");
	room_marks_facts(f);
	if (G.rq && !f->skin) {
		igSeparatorText("From a mod");
		dim(f->layout ? "The layout in the mod's rooms folder, built by RQ MOD in its skin as a room of the mod's own:"
		              : "The file in the mod's rooms folder, as a room of the mod's own:");
		char line[2400];
		mod_model_room_line(f, line, sizeof line);
		ui_lua_line("file-room", line);
		if (f->start_given)
			dim(f->given_errors ? "The file has no start: the line gives one, and RQ MOD still refuses the room with it."
			                    : "The file has no start: the line gives one, on the floor cell nearest the middle.");
		dim("An area of a mod's quest map (rq.quests.define's map) on the room:");
		mod_model_area_line(f, line, sizeof line);
		ui_lua_line("file-area", line);
	}
}

/* Three numbers dragged, each from lo to hi. */
static bool drag3(const char *label, const char *id, float *v, float lo, float hi, float speed)
{
	igTextDisabled("%s", label);
	igSameLine(S(100), -1);
	igSetNextItemWidth(-1);
	return igDragFloat3(id, v, speed, lo, hi, "%.2f", ImGuiSliderFlags_AlwaysClamp);
}

/* A background file's light, fog and colour, as its Lua line gives them. */
static void look_controls(void)
{
	struct rb3d_fight_look *l = &T.look;
	igCheckbox("Light", &T.look_light);
	if (igIsItemHovered(0))
		igSetTooltip("rq.battle.background's light: the sun of a fight on it. Rance Quest draws its own fights unlit;\n"
		             "with a light or an ambient, RQ MOD lights the monsters and the background's lit materials\n"
		             "(Blender's Principled BSDF), half-Lambert. An unlit material takes none of it.");
	if (T.look_light) {
		drag3("Its way", "##dir", l->dir, -100, 100, 0.01f);
		if (igIsItemHovered(0))
			igSetTooltip("x to the view's right, y up, z away from the camera: the game's own is -0.7, -1.3, 0.8");
		if (fabsf(l->dir[0]) + fabsf(l->dir[1]) + fabsf(l->dir[2]) < 1e-6f)
			red_text("The way must not be 0, 0, 0: RQ MOD refuses it.");
		drag3("Its colour", "##sun", l->sun, 0, 4, 0.01f);
	}
	igCheckbox("Ambient", &T.look_ambient);
	if (igIsItemHovered(0))
		igSetTooltip("rq.battle.background's ambient: the light on a side turned away from the sun (the game's 0.4)");
	if (T.look_ambient)
		drag3("Its colour", "##ambient", l->ambient, 0, 4, 0.01f);
	igCheckbox("Fog", &l->fog);
	if (igIsItemHovered(0))
		igSetTooltip("rq.battle.background's fog: linear, nothing at near and all its colour at far, by the distance\n"
		             "from the fight's camera (its view ends at 50 m)");
	if (l->fog) {
		igTextDisabled("Near, far");
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		float nf[2] = { l->fog_near, l->fog_far };
		if (igDragFloat2("##fog", nf, 0.1f, 0, 1000, "%.1f m", ImGuiSliderFlags_AlwaysClamp)) {
			l->fog_near = nf[0];
			l->fog_far = nf[1];
		}
		if (l->fog_far <= l->fog_near)
			red_text("Far must be above near: RQ MOD refuses it.");
		igTextDisabled("Its colour");
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		igColorEdit3("##fogcolor", l->fog_color, 0);
	}
	static const char *const modes[] = { "No colour over the view", "A colour multiplied", "A colour added",
	                                     "A colour over it (normal)" };
	igSetNextItemWidth(-1);
	if (igBeginCombo("##color", modes[l->color_mode], 0)) {
		for (int i = 0; i < 4; i++)
			if (igSelectable_Bool(modes[i], l->color_mode == i, 0, v2(0, 0))) {
				l->color_mode = i;
				if (i == RB3D_COLOR_NORMAL && !l->alpha)
					l->alpha = 128;
			}
		igEndCombo();
	}
	if (igIsItemHovered(0))
		igSetTooltip("rq.battle.background's color: one colour laid over the fight's 3D view, as the game lays its\n"
		             "castle's (multiplied 180, 200, 230) and its underwater's (added 0, 20, 35); drawn by the fight\n"
		             "camera");
	if (l->color_mode != RB3D_COLOR_NONE) {
		igTextDisabled("Red, green, blue");
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		igDragInt3("##rgb", l->color, 1, 0, 255, "%d", ImGuiSliderFlags_AlwaysClamp);
		if (l->color_mode == RB3D_COLOR_NORMAL) {
			igTextDisabled("Alpha");
			igSameLine(S(100), -1);
			igSetNextItemWidth(-1);
			igDragInt("##alpha", &l->alpha, 1, 0, 255, "%d", ImGuiSliderFlags_AlwaysClamp);
		}
	}
}

static void right_background(void)
{
	static const char *const where[5] = { "Front left", "Back left", "Middle", "Back right", "Front right" };
	const struct mod_model *f = &T.file;
	igSeparatorText("The fight background");
	fact("Meshes", "%d, with %d %s and %d %s", f->meshes, f->triangles, plural(f->triangles, "triangle", "triangles"),
	     f->materials, plural(f->materials, "material", "materials"));
	fact("Pictures", "%d", f->pictures);
	fact("Its box", "%.2f across, %.2f up, %.2f deep (metres)", f->size[0], f->size[1], f->size[2]);
	if (f->bones || f->nanims)
		fact("Bones", "%d, %d %s: not played (a background is drawn still)", f->bones, f->nanims,
		     plural(f->nanims, "animation", "animations"));
	igSeparatorText("The monsters' places");
	for (int i = 0; i < 5; i++) {
		if (f->place_floor[i])
			fact(where[i], "on the floor");
		else {
			igTextDisabled("%s", where[i]);
			igSameLine(S(100), -1);
			red_text("no floor within 0.5 m of 0 m: a monster there stands on air");
		}
	}
	dim("The camera stands 3.4 m south of the middle place (Blender's -Y), 0.7 m up, looking north; the "
	    "back places 1 m north of the front ones.");
	igSeparatorText("Its light, fog and colour");
	look_controls();
	if (G.rq) {
		igSeparatorText("From a mod");
		dim("The file in the mod's backgrounds folder, as a fight background of the mod's own:");
		char line[2400];
		mod_model_background_line(f, &T.look, T.look_light, T.look_ambient, line, sizeof line);
		ui_lua_line("file-background", line);
		dim("A fight on it (rq.battle.start's background; a quest map's, floor's or area's too):");
		mod_model_fight_line(f, line, sizeof line);
		ui_lua_line("file-fight", line);
	}
}

static void fx_panel(void);

static void right_file(void)
{
	const struct mod_model *f = &T.file;
	igSeparatorText(f->name);
	fact("Kind", f->skin ? "A skin of a mod's own (a skin file), drawn in a room of samples by RQ MOD's builder"
	             : f->layout ? "A room of a mod's own, a layout of cells (built by RQ MOD's builder)"
	             : f->background ? "A fight background of a mod's own (glTF)"
	             : f->room ? "A room of a mod's own (glTF)" : "A model of a mod's own (glTF)");
	fact("File", "%s", f->path);
	fact("Size", "%.1f KB", f->bytes / 1024.0);
	room_toggle();
	if (f->nproblems) {
		igSeparatorText(f->nerrors ? "Why RQ MOD refuses it" : "Left out, as RQ MOD loads it");
		for (int i = 0; i < f->nproblems; i++) {
			if (f->problems[i].error)
				red_text("%s", f->problems[i].text);
			else
				dim("%s", f->problems[i].text);
		}
	}
	if (!f->glb) {
		dim("Fix it and save the file again: the tab reads it again by itself.");
		file_buttons();
		return;
	}
	if (f->background) {
		right_background();
		file_buttons();
		return;
	}
	if (f->room) {
		right_room();
		if (f->layout && f->built && f->built->taken) {
			igSeparatorText("For Blender");
			if (igButton("Export the room for Blender (.glb)...", v2(-1, 0)))
				export_room();
			if (igIsItemHovered(0))
				igSetTooltip("The room RQ MOD builds from the layout, with its walk mesh and its markers as empties\n"
				             "(start.N, exit.E, spot01...), to model a room of your own on it in Blender and give it to\n"
				             "rq.dungeon.room's file. It holds the game's pictures from your copy: for your own use,\n"
				             "never in a mod's release; put pictures of your own in their place.");
			dim("It holds the game's own pictures, from your copy: for your own use, never in a mod's release.");
		}
		file_buttons();
		return;
	}
	igSeparatorText("The model");
	fact("Meshes", "%d, with %d %s and %d %s", f->meshes, f->triangles, plural(f->triangles, "triangle", "triangles"),
	     f->materials, plural(f->materials, "material", "materials"));
	if (f->bones)
		fact("Bones", "%d: %s", f->bones, f->skinned ? "a skin" : "nodes that move");
	else
		fact("Bones", "none: a still model");
	fact("Pictures", "%d", f->pictures);
	fact("Its box", "%.2f across, %.2f up, %.2f deep (metres)", f->size[0], f->size[1], f->size[2]);
	if (f->walk_mesh)
		fact("Walk mesh", "a room's floor (not drawn): read it as a room for its cells and markers");
	fact("Animations", "%d", f->nanims);
	for (int i = 0; i < f->nanims; i++)
		dim("%s · %d %s, %.2f s", f->anim_names[i], f->anim_frames[i], plural(f->anim_frames[i], "frame", "frames"),
		    f->anim_frames[i] / FPS);
	igSeparatorText("As a monster");
	moment_rows(f);
	base_row();
	if (G.rq)
		attack_effects(T.base, true);
	if (G.rq) {
		igSeparatorText("From a mod");
		dim("The file in the mod's models folder, as the model of a mod's monster:");
		char line[2400];
		mod_model_monster_line(f, T.base, T.fscale, T.anim, line, sizeof line);
		ui_lua_line("file-model", line);
		dim("The file as the look of a mod's own objects on a quest's map (rq.dungeon.place's look); an "
		    "animation named \"touch\" plays when the party steps on one:");
		mod_model_look_line(f, line, sizeof line);
		ui_lua_line("file-look", line);
		dim("The file as the party's figure on a quest's map, in the place of Rance's (an idle and a walk, "
		    "\"taiki\" and \"aruki\" as the game names them); rq.chara.figure gives one character's:");
		mod_model_figure_line(f, line, sizeof line);
		ui_lua_line("file-figure", line);
	}
	if (G.rq && f->glb && !f->room && !f->background && !f->layout && !f->game_folder)
		fx_panel();
	file_buttons();
}

/* The layout read from the room saved where the creator picks: the game's floor plan as a layout of
 * cells, for RQ Map Editor or a mod's rooms folder (no picture of the game's in it). */
static void save_side_layout(const struct rb3d_model *m)
{
	char name[300], path[2048];
	snprintf(name, sizeof name, "%s.json", m->folder);
	if (!T.side_json || !win_pick_save("Save the room's layout of cells", name, "json", path, sizeof path))
		return;
	FILE *f = file_open_utf8(path, "wb");
	size_t len = strlen(T.side_json);
	bool ok = f && fwrite(T.side_json, 1, len, f) == len;
	if (f && fclose(f))
		ok = false;
	if (ok)
		ui_status("Saved %s: the room's cells as a layout in the skin %s, for a mod's rooms folder or RQ Map Editor",
		          path, rq_layout_skin_name(T.side_read.skin));
	else
		ui_status("Could not write %s", path);
}

/* The skins: the room's cells built in one of them beside it, what the builder made, the layout saved. */
static void side_panel(const struct rb3d_model *m)
{
	int own = rb3d_room_skin(m->path);
	igSeparatorText("In RQ MOD's skins");
	dim("One of the game's stock rooms RQ MOD's skin %s is measured on: its cells read as a layout of cells "
	    "(rq.dungeon.room's layout) and built by RQ MOD's builder, drawn beside it with the same camera.",
	    rq_layout_skin_name(own));
	if (igCheckbox("Beside it, built by RQ MOD", &T.side_on)) {
		T.side_pick = -1;   /* its own skin first */
		T.side_for = -2;
	}
	if (igIsItemHovered(0))
		igSetTooltip("The floor cells from the room's walk mesh, each cell's floor tile from the square its floor\n"
		             "takes, its torches, windows, doors, pillars, plants and posters on their walls, built in the\n"
		             "skin picked from your copy's pictures as RQ MOD builds a mod's layout. A natural skin's rocks\n"
		             "and trees are scattered by RQ MOD, not placed where the game's stand.");
	if (!T.side_on)
		return;
	int sk = side_skin(m);
	char cur[96];
	snprintf(cur, sizeof cur, "%s%s", rq_layout_skin_name(sk), sk == own ? " (its own)" : "");
	igSetNextItemWidth(-1);
	if (igBeginCombo("##skin", cur, 0)) {
		struct rq_layout_skin s;
		for (int i = 0; rq_layout_skin(i, &s); i++) {
			char item[160];
			snprintf(item, sizeof item, "%s%s · the game's tileset %d, %d floor %s, %d %s", s.name,
			         i == own ? " (its own)" : "", s.kind, s.nfloors, plural(s.nfloors, "tile", "tiles"), s.nprops,
			         plural(s.nprops, "prop", "props"));
			if (igSelectable_Bool(item, i == sk, 0, v2(0, 0)) && i != sk) {
				T.side_pick = i == own ? -1 : i;
				T.side_for = -2;
			}
		}
		igEndCombo();
	}
	if (igIsItemHovered(0))
		igSetTooltip("RQ MOD's skins. In another skin of the room's family (the Castle; Malgrid's three; the\n"
		             "Building) the room keeps its floor tiles and props; in any other skin its cells alone.");
	if (igCheckbox("With its props", &T.side_props))
		T.side_for = -2;
	if (T.side_err[0])
		red_text("%s", T.side_err);
	if (!T.side_ok || !T.side.layout)
		return;
	const struct rb3d_room_read *rd = &T.side_read;
	struct rq_layout_info li;
	rq_layout_info(T.side.layout, &li);
	fact("Read", "%d floor %s, %d by %d from cell %d,%d, %d with a tile of their own, %d %s, in %.1f ms", rd->floor,
	     plural(rd->floor, "cell", "cells"), rd->w, rd->h, rd->x0, rd->z0 + rd->h - 1, rd->tiles, rd->props,
	     plural(rd->props, "prop", "props"), rd->ms);
	if (rd->patches)
		fact("Carpet", "%d %s%s", rd->patches, plural(rd->patches, "patch", "patches"),
		     rd->crowded ? ", some touching four others (a layout has four characters for the carpet)" : "");
	if (rd->unknown)
		fact("Squares", "%d of the floor's on a square no tile of the skin has, built as its default", rd->unknown);
	fact("Built", "%d %s, a top of %d %s, %d triangles, %d scattered, in %.1f ms", li.walls,
	     plural(li.walls, "wall", "walls"), li.top, plural(li.top, "cell", "cells"), li.triangles, li.scattered,
	     T.side.ms);
	if (igButton("Save the layout (.json)...", v2(-1, 0)))
		save_side_layout(m);
	if (igIsItemHovered(0))
		igSetTooltip("The room's cells as a layout of cells in the skin picked (its tiles and props), to start a\n"
		             "room of your own from in RQ Map Editor, or as it is in a mod's rooms folder for\n"
		             "rq.dungeon.room's layout. It holds cells and names, none of the game's pictures.");
}


/* ---- an effect file of a mod's own (rq.battle.effect), played on the model shown ---- */

static void fx_forget_bones(void)
{
	for (int i = 0; i < T.fx_nbones; i++)
		free(T.fx_bones[i]);
	free(T.fx_bones);
	T.fx_bones = NULL;
	T.fx_nbones = 0;
	T.fx_bones_for = FX_NONE;
}

/* The shown model's bones, read once for each model loaded. */
static void fx_read_bones(void)
{
	if (T.fx_bones_for == T.loaded && T.fx_bones_ok == T.ok)
		return;
	fx_forget_bones();
	if (T.v && T.ok)
		T.fx_nbones = rb3d_view_bones(T.v, &T.fx_bones);
	T.fx_bones_for = T.loaded;
	T.fx_bones_ok = T.ok;
}

static bool fx_model_has(const char *bone)
{
	for (int i = 0; i < T.fx_nbones; i++)
		if (!strcmp(T.fx_bones[i], bone))
			return true;
	return false;
}

/* Played again from its start on the model as it is now (a bone or a point changed). */
static void fx_again(void)
{
	if (T.v)
		rb3d_view_effect_drop(T.v);
	T.fx_failed = FX_NONE;
	T.fx_ended = -1;
}

/* Before each draw: the effect put on the model once it is loaded (and after each load, which takes it
 * away), and played again a moment after its end. */
static void fx_before_draw(void)
{
	if (!T.fx.path || !T.fx.e || !T.v || !T.ok)
		return;
	int first, last;
	if (!rb3d_view_effect_range(T.v, &first, &last)) {
		if (T.fx_failed == T.loaded)
			return;
		char err[700] = "";
		if (!rb3d_view_effect(T.v, T.fx.e, T.fx_at ? NULL : T.fx_bone, T.fx_at ? T.fx_point : NULL, err, sizeof err)) {
			snprintf(T.fx_err, sizeof T.fx_err, "%s", err[0] ? err : "it could not be built");
			T.fx_failed = T.loaded;
			return;
		}
		T.fx_err[0] = 0;
		T.fx_ended = -1;
		if (T.shot && T.fx_shot)
			rb3d_view_effect_seek(T.v, (float)T.fx_frame);
		return;
	}
	if (T.shot || !T.fx_loop || !T.playing)
		return;
	if (rb3d_view_effect_frame(T.v) >= 0) {
		T.fx_ended = -1;
		return;
	}
	if (T.fx_ended < 0) {
		T.fx_ended = T.clock;
	} else if (T.clock - T.fx_ended > 700) {
		/* a moment's pause after its end, then from its start */
		rb3d_view_effect_seek(T.v, (float)first);
		T.fx_ended = -1;
	}
}

/* Reads the effect file at path in the place of the one open (the same file keeps its bone and point).
 * False with why when it does not read at all. */
static bool fx_open(const char *path, char *why, size_t n)
{
	struct mod_effect m;
	if (!mod_effect_open(path, &m, why, n))
		return false;
	bool again = T.fx.path && !strcmp(T.fx.path, m.path);
	if (T.v)
		rb3d_view_effect_drop(T.v);
	mod_effect_free(&T.fx);
	T.fx = m;
	if (!again) {
		free(T.fx_bone);
		T.fx_bone = NULL;
		T.fx_at = false;
	}
	T.fx_failed = FX_NONE;
	T.fx_ended = -1;
	T.fx_err[0] = 0;
	T.fx_seen = 0;
	T.playing = true;
	if (igGetCurrentContext()) /* none yet for --shot, read before the window opens */
		T.last = igGetTime();
	return true;
}

static void fx_close(void)
{
	if (T.v)
		rb3d_view_effect_drop(T.v);
	mod_effect_free(&T.fx);
	free(T.fx_bone);
	T.fx_bone = NULL;
	T.fx_err[0] = 0;
}

static void fx_reread(bool changed)
{
	char why[1200], *path = xstrdup(T.fx.path);
	if (fx_open(path, why, sizeof why))
		ui_status(changed ? "%s changed: read again" : "Read %s again", T.fx.name);
	else
		ui_status("%s", why);
	free(path);
}

/* The effect's file, looked at twice a second: read again when a change is still there at the next
 * look. */
static void fx_look_at_file(void)
{
	if (!T.fx.path || T.shot)
		return;
	double now = igGetTime();
	if (now < T.fx_next_look)
		return;
	T.fx_next_look = now + 0.5;
	unsigned long long s = win_file_stamp(T.fx.path);
	if (!s || s == T.fx.stamp) {
		T.fx_seen = 0;
		return;
	}
	if (s != T.fx_seen) {
		T.fx_seen = s;
		return;
	}
	fx_reread(true);
}

static bool fx_names(const char *bone)
{
	for (int i = 0; i < T.fx.bones; i++)
		if (!strcmp(mod_effect_bone(&T.fx, i), bone))
			return true;
	return false;
}

static void fx_buttons(void)
{
	if (igButton("Read the effect again", v2(-1, 0)))
		fx_reread(false);
	if (igIsItemHovered(0))
		igSetTooltip("The tab reads it again by itself when the file changes; its pictures and models when it is\n"
		             "read again");
	if (igButton("Close the effect", v2(-1, 0)))
		fx_close();
}

/* The side panel's part for an effect: opening one, what it has, its frame, its place and its lines. */
static void fx_panel(void)
{
	igSeparatorText("An effect of a mod's own");
	if (!T.fx.path) {
		dim("A 3D effect of a mod's own (rq.battle.effect's file, a .json) plays on this model as a fight plays it.");
		if (igButton("Open an effect file (.json)...", v2(-1, 0))) {
			char path[2048];
			if (win_pick_open("Open an effect of a mod's own", "Effect files (.json)", "*.json", path, sizeof path))
				tab3d_open_effect(path);
		}
		if (igIsItemHovered(0))
			igSetTooltip("A JSON file of pictures facing the camera, models and shakes of the camera, read and checked\n"
			             "as RQ MOD reads one, played on the model frame by frame and read again each time the file\n"
			             "changes. A file dropped on the window opens too.");
		return;
	}
	const struct mod_effect *f = &T.fx;
	fact("File", "%s", f->rel);
	fact("Size", "%.1f KB, read and checked in %.1f ms", f->bytes / 1024.0, f->ms);
	for (int i = 0; i < f->nproblems; i++) {
		if (f->problems[i].error)
			red_text("%s", f->problems[i].text);
		else
			dim("%s", f->problems[i].text);
	}
	if (!f->e) {
		red_text("RQ MOD refuses it: rq.battle.effect raises an error that names the first of these.");
		fx_buttons();
		return;
	}
	fact("Objects", "%d: %d %s, %d %s, %d %s", f->objects, f->billboards, plural(f->billboards, "billboard", "billboards"),
	     f->models, plural(f->models, "model", "models"), f->shakes, plural(f->shakes, "shake", "shakes"));
	fact("Particles", "%d", f->particles);
	fact("Its files", "%d %s and %d %s, %.0f KB", f->pictures, plural(f->pictures, "picture", "pictures"),
	     f->model_files, plural(f->model_files, "model", "models"), f->files_bytes / 1024.0);
	fact("Frames", "%d to %d, %.2f s at 30 a second", f->first, f->last, (f->last - f->first) / 30.0);
	if (T.fx_err[0])
		red_text("It does not play here: %s", T.fx_err);
	int first, last;
	if (T.v && rb3d_view_effect_range(T.v, &first, &last)) {
		float fr = rb3d_view_effect_frame(T.v);
		float shown = fr >= 0 ? fr : (float)last;
		igSetNextItemWidth(-1);
		if (igSliderFloat("##fxframe", &shown, (float)first, (float)last, "Frame %.1f", ImGuiSliderFlags_AlwaysClamp)) {
			rb3d_view_effect_seek(T.v, shown);
			T.playing = false;
		}
		if (igIsItemHovered(0))
			igSetTooltip("Its frame, 30 a second at the game's speed: drag to see each (the model's motion stops with it)");
		if (igButton(T.playing ? "Pause" : "Play", v2(S(80), 0))) {
			T.playing = !T.playing;
			T.last = igGetTime();
		}
		igSameLine(0, S(8));
		if (igButton("From its start", v2(S(120), 0))) {
			rb3d_view_effect_seek(T.v, (float)first);
			T.fx_ended = -1;
			T.playing = true;
			T.last = igGetTime();
		}
		igSameLine(0, S(8));
		igCheckbox("Again", &T.fx_loop);
		if (igIsItemHovered(0))
			igSetTooltip("Played again a moment after its end; in a fight it plays once");
	}
	if (igCheckbox("At a point, not on the model", &T.fx_at))
		fx_again();
	if (igIsItemHovered(0))
		igSetTooltip("rq.battle.play_effect's at in the place of on: its places named target are the point");
	fx_read_bones();
	if (T.fx_at) {
		igTextDisabled("The point");
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		if (igDragFloat3("##fxat", T.fx_point, 0.01f, -100.f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp))
			fx_again();
		if (igIsItemHovered(0))
			igSetTooltip("In metres: x to the view's right, y up, z away from the camera. In a fight the middle front\n"
			             "place stands at 0, 0, 0, the others 1 m to its sides and the back two 1 m further away.");
	} else {
		const char *cur = T.fx_bone ? T.fx_bone : "None: at the model's place";
		igTextDisabled("Its bone");
		igSameLine(S(100), -1);
		igSetNextItemWidth(-1);
		if (igBeginCombo("##fxbone", cur, ImGuiComboFlags_HeightLarge)) {
			if (igSelectable_Bool("None: at the model's place", !T.fx_bone, 0, v2(0, 0)) && T.fx_bone) {
				free(T.fx_bone);
				T.fx_bone = NULL;
				fx_again();
			}
			for (int i = 0; i < T.fx_nbones; i++) {
				char lab[400];
				snprintf(lab, sizeof lab, "%s%s", T.fx_bones[i], fx_names(T.fx_bones[i]) ? "  (named by the file)" : "");
				igPushID_Int(i);
				bool sel = T.fx_bone && !strcmp(T.fx_bone, T.fx_bones[i]);
				if (igSelectable_Bool(lab, sel, 0, v2(0, 0)) && !sel) {
					free(T.fx_bone);
					T.fx_bone = xstrdup(T.fx_bones[i]);
					fx_again();
				}
				igPopID();
			}
			igEndCombo();
		}
		if (igIsItemHovered(0))
			igSetTooltip("rq.battle.play_effect's bone: the bone of the monster its places named \"\" are on\n"
			             "({ \"bone\": \"\" }); none puts them at the monster's place");
		if (!f->play_bone)
			dim("No place of the file names the bone \"\": the bone picked here moves nothing.");
		if (!T.fx_nbones)
			dim("This model has no bones: places on a bone are drawn at its place, as in the game.");
	}
	for (int i = 0; i < f->bones && T.fx_nbones; i++) {
		const char *b = mod_effect_bone(f, i);
		if (!fx_model_has(b))
			dim("This model has no bone %s: those places are drawn at its place, as in the game.", b);
	}
	char def[900], play[900];
	mod_effect_lines(f, T.fx_at ? NULL : T.fx_bone, T.fx_at ? T.fx_point : NULL, def, sizeof def, play, sizeof play);
	dim("In the mod's init.lua, the file in its effects folder:");
	ui_lua_line("fx-def", def);
	dim("In a fight, on the enemy at a place (1 to 5), from a job (rq.spawn) to wait for it:");
	ui_lua_line("fx-play", play);
	fx_buttons();
}

static void right(void)
{
	fx_look_at_file();
	if (T.sel == SEL_FILE) {
		right_file();
		return;
	}
	if (T.sel < 0)
		return;
	const struct rb3d_model *m = &T.l.m[T.sel];
	igSeparatorText(m->folder);
	fact("Kind", "%s", rb3d_kind_titles[m->kind]);
	fact("Path", "Data\\PolyData\\%s\\%s", rb3d_kind_folders[m->kind], m->folder);
	if (m->label[0])
		fact("The game's name", "%s", m->label);
	if (m->en[0])
		fact("In English", "%s", m->en);
	if (m->look)
		fact("RQ MOD's look", "%s", m->look);
	if (m->bg_no >= 0)
		fact("Fight background", "number %d of the game's", m->bg_no);
	if (m->object >= 0)
		fact("Map prop", "number %d of the game's map objects", m->object);
	const struct rb3d_entry *e = T.loaded == T.sel ? shown_entry() : NULL;
	if (e) {
		if (T.nent > 1)
			fact("MonsterInfo", "entry %d, model %d (one of %d entries that draw it)", e->no, 100000 + e->no, T.nent);
		else
			fact("MonsterInfo", "entry %d, model %d", e->no, 100000 + e->no);
		fact("In a fight", "scale %.2f, moved by (%.2f, %.2f, %.2f)%s", e->scale, e->x, e->y, e->z,
		     e->make_shadow ? "" : ", casting no shadow");
		if (G.rq && m->kind == RB3D_CHARA)
			attack_effects(100000 + e->no, false);
	}
	if (T.ok && T.loaded == T.sel) {
		igSeparatorText("The model");
		fact("Its file", "POL version %d, %.0f KB", T.info.pol_version, m->pol_size / 1024.0);
		fact("Meshes", "%d, with %d %s and %d %s", T.info.meshes, T.info.triangles, plural(T.info.triangles, "triangle", "triangles"),
		     T.info.materials, plural(T.info.materials, "material", "materials"));
		if (T.info.bones)
			fact("Bones", "%d", T.info.bones);
		if (T.info.walk_triangles)
			fact("Walk mesh", "%d %s", T.info.walk_triangles, plural(T.info.walk_triangles, "triangle", "triangles"));
		fact("Its box", "%.2f across, %.2f up, %.2f deep", T.info.size[0], T.info.size[1], T.info.size[2]);
		fact("Textures", "%d named by its materials", T.info.textures);
		fact("Motions", "%d MOT %s%s", m->nmots, plural(m->nmots, "file", "files"),
		     m->ntxa ? ", with texture animations" : "");
	}
	if (G.rq)
		lua_lines(m);
	if (G.rq && m->kind == RB3D_CHARA)
		fx_panel();
	if (T.ok && T.loaded == T.sel && side_room(m))
		side_panel(m);
	if (T.ok && T.loaded == T.sel) {
		igSeparator();
		if (igButton("Save this frame as PNG...", v2(-1, 0)))
			save_frame(m);
		if (igIsItemHovered(0))
			igSetTooltip("The view at its size, see-through where nothing is drawn");
		if (igButton("Export the model as glTF (.glb)...", v2(-1, 0)))
			export_model(m);
		if (igIsItemHovered(0))
			igSetTooltip("Its meshes, materials and pictures, its bones and one animation per MOT, for\n"
			             "Blender and other 3D programs. What glTF cannot say (the light map, the outline,\n"
			             "the frames the game plays) is in the file's extras, named rq_...");
	}
	if (T.loaded == T.sel)
		textures(m);
}

/* ---- the list ---- */

static bool matches(int i)
{
	const struct rb3d_model *m = &T.l.m[i];
	if (T.kind >= 0 && m->kind != T.kind)
		return false;
	if (!T.search[0])
		return true;
	return ui_match(m->folder, T.search) || ui_match(m->label, T.search) || ui_match(m->en, T.search) ||
	       (m->look && ui_match(m->look, T.search)) || (m->entry > 0 && ui_number_match(m->entry, T.search)) ||
	       (m->entry > 0 && ui_number_match(100000 + m->entry, T.search)) || (m->bg_no >= 0 && ui_number_match(m->bg_no, T.search)) ||
	       (m->object >= 0 && ui_number_match(m->object, T.search));
}

static void refilter(void)
{
	if (!T.dirty)
		return;
	free(T.idx);
	T.idx = xmalloc((T.l.n ? T.l.n : 1) * sizeof *T.idx);
	T.n = 0;
	for (int i = 0; i < T.l.n; i++)
		if (matches(i))
			T.idx[T.n++] = i;
	T.dirty = false;
}

static int pos_of(int i)
{
	for (int k = 0; k < T.n; k++)
		if (T.idx[k] == i)
			return k;
	return -1;
}

/* The button that opens a model file, and the file open as the list's first row. */
static void file_row(void)
{
	if (igButton("Open a model, room or effect file...", v2(-1, 0))) {
		char path[2048];
		if (win_pick_open("Open a model, a room or an effect of a mod's own",
		                  "glTF models, room layouts and effects (.glb, .gltf, .json)", "*.glb;*.gltf;*.json", path,
		                  sizeof path))
			tab3d_open_file(path);
	}
	if (igIsItemHovered(0))
		igSetTooltip("A model or a room made for a mod (a room's layout of cells too, a .json), read and checked as\n"
		             "RQ MOD reads one, drawn as the game draws it and read again each time the file changes; an\n"
		             "effect file (a .json of objects) plays on the monster shown. A file dropped on the window\n"
		             "opens too.");
	if (!T.file.path)
		return;
	float rh = igGetTextLineHeightWithSpacing() * 2;
	V2 pos = igGetCursorScreenPos();
	if (igSelectable_Bool("##file", T.sel == SEL_FILE, 0, v2(0, rh - S(4))))
		T.sel = SEL_FILE;
	ImDrawList *dl = igGetWindowDrawList();
	ImDrawList_AddText_Vec2(dl, v2(pos.x + S(4), pos.y + S(2)), igGetColorU32_Col(ImGuiCol_Text, 1), T.file.name, NULL);
	char sub[200];
	int notes = T.file.nproblems - T.file.nerrors;
	if (T.file.nerrors)
		snprintf(sub, sizeof sub, "RQ MOD refuses it%s: %d %s", T.file.layout ? " as a layout" : T.file.room ? " as a room"
		         : T.file.background ? " as a fight background" : "", T.file.nerrors, plural(T.file.nerrors, "error", "errors"));
	else if (T.file.background && notes)
		snprintf(sub, sizeof sub, "A mod's fight background · %d %s", notes, plural(notes, "note", "notes"));
	else if (T.file.background)
		snprintf(sub, sizeof sub, "A mod's fight background");
	else if (T.file.layout)
		snprintf(sub, sizeof sub, "A mod's room, a layout · %d floor %s%s", T.file.floor, plural(T.file.floor, "cell", "cells"),
		         notes ? " · notes" : "");
	else if (T.file.room && notes)
		snprintf(sub, sizeof sub, "A mod's room · %d floor %s · %d %s", T.file.floor, plural(T.file.floor, "cell", "cells"),
		         notes, plural(notes, "note", "notes"));
	else if (T.file.room)
		snprintf(sub, sizeof sub, "A mod's room · %d floor %s", T.file.floor, plural(T.file.floor, "cell", "cells"));
	else if (notes)
		snprintf(sub, sizeof sub, "A mod's model · %d %s · %d %s", T.file.nanims, plural(T.file.nanims, "animation", "animations"),
		         notes, plural(notes, "note", "notes"));
	else
		snprintf(sub, sizeof sub, "A mod's model · %d %s", T.file.nanims, plural(T.file.nanims, "animation", "animations"));
	ImU32 col = T.file.nerrors ? igGetColorU32_Vec4(v4(1, 0.45f, 0.4f, 1)) : igGetColorU32_Col(ImGuiCol_TextDisabled, 1);
	ImDrawList_AddText_Vec2(dl, v2(pos.x + S(4), pos.y + rh / 2), col, sub, NULL);
	igSeparator();
}

static void left_panel(void)
{
	file_row();
	char preview[128];
	if (T.kind < 0)
		snprintf(preview, sizeof preview, "All kinds (%d)", T.l.n);
	else
		snprintf(preview, sizeof preview, "%s (%d)", rb3d_kind_titles[T.kind], T.l.counts[T.kind]);
	igSetNextItemWidth(-1);
	if (igBeginCombo("##kind", preview, 0)) {
		if (igSelectable_Bool("All kinds", T.kind < 0, 0, v2(0, 0))) {
			T.kind = -1;
			T.dirty = true;
		}
		for (int k = 0; k < RB3D_NKINDS; k++) {
			if (!T.l.counts[k])
				continue;
			char label[96];
			snprintf(label, sizeof label, "%s (%d)", rb3d_kind_titles[k], T.l.counts[k]);
			if (igSelectable_Bool(label, T.kind == k, 0, v2(0, 0))) {
				T.kind = k;
				T.dirty = true;
			}
		}
		igEndCombo();
	}
	char before[96];
	memcpy(before, T.search, sizeof before);
	ui_search_box("##search", "Search: a name or a number", T.search, sizeof T.search);
	if (strcmp(before, T.search))
		T.dirty = true;
	refilter();
	igTextDisabled("%d shown", T.n);
	if (T.l.errors[0])
		red_text("%s", T.l.errors);
	igBeginChild_Str("rows", v2(0, 0), ImGuiChildFlags_None, 0);
	float rh = igGetTextLineHeightWithSpacing() * 2;
	ImGuiListClipper *clip = ImGuiListClipper_ImGuiListClipper();
	ImGuiListClipper_Begin(clip, T.n, rh);
	int want = T.scroll ? pos_of(T.sel) : -1;
	if (want >= 0)
		ImGuiListClipper_IncludeItemByIndex(clip, want);
	ImDrawList *dl = igGetWindowDrawList();
	while (ImGuiListClipper_Step(clip)) {
		for (int k = clip->DisplayStart; k < clip->DisplayEnd; k++) {
			int i = T.idx[k];
			const struct rb3d_model *m = &T.l.m[i];
			igPushID_Int(i);
			V2 pos = igGetCursorScreenPos();
			if (igSelectable_Bool("##row", T.sel == i, 0, v2(0, rh - S(4)))) {
				T.sel = i;
				T.scroll = true;
			}
			igPopID();
			ImDrawList_AddText_Vec2(dl, v2(pos.x + S(4), pos.y + S(2)), igGetColorU32_Col(ImGuiCol_Text, 1), m->folder, NULL);
			char sub[300];
			snprintf(sub, sizeof sub, "%s", m->label[0] ? m->label : rb3d_kind_titles[m->kind]);
			size_t len = strlen(sub);
			if (m->look)
				snprintf(sub + len, sizeof sub - len, " · %s", m->look);
			len = strlen(sub);
			if (m->nmots)
				snprintf(sub + len, sizeof sub - len, " · %d %s", m->nmots, plural(m->nmots, "motion", "motions"));
			ImDrawList_AddText_Vec2(dl, v2(pos.x + S(4), pos.y + rh / 2), igGetColorU32_Col(ImGuiCol_TextDisabled, 1), sub, NULL);
			if (k == want) {
				igSetScrollHereY(0.5f);
				T.scroll = false;
			}
		}
	}
	ImGuiListClipper_End(clip);
	ImGuiListClipper_destroy(clip);
	igEndChild();
}

/* ---- the tab ---- */

static void keys(void)
{
	ImGuiIO *io = igGetIO_Nil();
	if (io->WantTextInput || batch_running() || igIsPopupOpen_Str("", ImGuiPopupFlags_AnyPopup) || !T.ok)
		return;
	if (igIsKeyPressed_Bool(ImGuiKey_Space, false))
		toggle_play();
	if (igIsKeyPressed_Bool(ImGuiKey_Comma, true))
		go_frame((float)(frame_now() - 1));
	if (igIsKeyPressed_Bool(ImGuiKey_Period, true))
		go_frame((float)(frame_now() + 1));
}

void tab_3d(void)
{
	init();
	load_prefs();
	refilter();
	/* the list's keys (not while the model file is shown: a click on a row goes back to the list) */
	int pos = pos_of(T.sel);
	if (pos < 0 && T.n)
		pos = 0;
	if (T.sel != SEL_FILE && ui_nav_keys(&pos, T.n)) {
		T.sel = T.idx[pos];
		T.scroll = true;
	}
	look_at_file();
	load();
	if (T.side_on && T.side_for != T.loaded)
		side_build();
	advance();
	keys();
	igBeginChild_Str("left", v2(S(340), 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX, 0);
	left_panel();
	igEndChild();
	igSameLine(0, -1);
	V2 av = igGetContentRegionAvail();
	float rw = S(420);
	igBeginChild_Str("middle", v2(av.x - rw - S(8), 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar |
	                 ImGuiWindowFlags_NoScrollWithMouse);
	middle();
	igEndChild();
	igSameLine(0, -1);
	igBeginChild_Str("right", v2(0, 0), ImGuiChildFlags_Borders, 0);
	right();
	igEndChild();
}

int tab3d_count(void)
{
	init();
	return T.l.n;
}

void tab3d_select(int i)
{
	init();
	if (i < 0 || i >= T.l.n)
		i = 0;
	if (T.l.n) {
		T.sel = i;
		T.scroll = true;
	}
}

/* "gokiburi", or with its kind's folder when two kinds have one of that name: "Etc/takarabako". */
bool tab3d_select_name(const char *name)
{
	init();
	int kind = -1;
	const char *folder = name, *sep = strpbrk(name, "/\\");
	if (sep) {
		for (int k = 0; k < RB3D_NKINDS; k++)
			if (strlen(rb3d_kind_folders[k]) == (size_t)(sep - name) && !strncasecmp(name, rb3d_kind_folders[k], sep - name))
				kind = k;
		if (kind < 0)
			return false;
		folder = sep + 1;
	}
	int i = rb3d_list_find(&T.l, kind, folder);
	if (i < 0)
		return false;
	tab3d_select(i);
	return true;
}

/* Whether the game has a model's folder of a kind ("Chara", "Map", "BG", "Etc"), for the Data tab's
 * links. */
bool tab3d_has_model(const char *kind, const char *folder)
{
	init();
	for (int k = 0; k < RB3D_NKINDS; k++)
		if (!strcasecmp(kind, rb3d_kind_folders[k]))
			return rb3d_list_find(&T.l, k, folder) >= 0;
	return false;
}

/* Up to max numbers from "a,b,c"; how many, or -1 when one does not read. */
static int numbers(const char *s, double *out, int max)
{
	int k = 0;
	while (s && *s) {
		char *end;
		double v = strtod(s, &end);
		if (end == s || k == max || !isfinite(v))
			return -1;
		out[k++] = v;
		s = end;
		if (*s == ',')
			s++;
		else if (*s)
			return -1;
	}
	return k;
}

static bool within(const double *v, int k, double lo, double hi)
{
	for (int i = 0; i < k; i++)
		if (v[i] < lo || v[i] > hi)
			return false;
	return true;
}

/* --light, --ambient, --fog and --color into the background file's look, by the call's own rules. */
static bool shot_look(const struct shot3d *s, char *err, size_t n)
{
	double v[6];
	int k;
	if (s->light) {
		k = numbers(s->light, v, 6);
		if ((k != 3 && k != 6) || !within(v, 3, -100, 100) || (k == 6 && !within(v + 3, 3, 0, 4)) ||
		    fabs(v[0]) + fabs(v[1]) + fabs(v[2]) == 0) {
			snprintf(err, n, "--light X,Y,Z[,R,G,B]: the way, each -100 to 100 and not all 0, then its colour, each 0 to 4");
			return false;
		}
		for (int i = 0; i < 3; i++)
			T.look.dir[i] = (float)v[i];
		for (int i = 0; i < 3 && k == 6; i++)
			T.look.sun[i] = (float)v[3 + i];
		T.look_light = true;
	}
	if (s->ambient) {
		if (numbers(s->ambient, v, 3) != 3 || !within(v, 3, 0, 4)) {
			snprintf(err, n, "--ambient R,G,B: each 0 to 4");
			return false;
		}
		for (int i = 0; i < 3; i++)
			T.look.ambient[i] = (float)v[i];
		T.look_ambient = true;
	}
	if (s->fog) {
		if (numbers(s->fog, v, 5) != 5 || !within(v, 2, 0, 1000) || v[1] <= v[0] || !within(v + 2, 3, 0, 1)) {
			snprintf(err, n, "--fog NEAR,FAR,R,G,B: near 0 to 1000 m, far above it and at most 1000, its colour each 0 to 1");
			return false;
		}
		T.look.fog = true;
		T.look.fog_near = (float)v[0];
		T.look.fog_far = (float)v[1];
		for (int i = 0; i < 3; i++)
			T.look.fog_color[i] = (float)v[2 + i];
	}
	if (s->color) {
		/* R,G,B[,MODE[,ALPHA]] */
		char buf[200];
		snprintf(buf, sizeof buf, "%s", s->color);
		char *part[5];
		int np = 0;
		for (char *p = buf; np < 5;) {
			part[np++] = p;
			char *c = strchr(p, ',');
			if (!c)
				break;
			*c = 0;
			p = c + 1;
		}
		int mode = RB3D_COLOR_MULTIPLY, rgb[3], alpha = -1;
		bool ok = np >= 3;
		for (int i = 0; i < 3 && ok; i++) {
			char *end;
			long x = strtol(part[i], &end, 10);
			ok = end != part[i] && !*end && x >= 0 && x <= 255;
			rgb[i] = (int)x;
		}
		if (ok && np >= 4) {
			mode = !strcmp(part[3], "multiply") ? RB3D_COLOR_MULTIPLY : !strcmp(part[3], "add") ? RB3D_COLOR_ADD
			     : !strcmp(part[3], "normal") ? RB3D_COLOR_NORMAL : -1;
			ok = mode >= 0;
		}
		if (ok && np == 5) {
			char *end;
			long x = strtol(part[4], &end, 10);
			ok = end != part[4] && !*end && x >= 0 && x <= 255;
			alpha = (int)x;
		}
		if (ok)
			ok = (mode == RB3D_COLOR_NORMAL) == (alpha >= 0);
		if (!ok) {
			snprintf(err, n, "--color R,G,B[,MODE[,ALPHA]]: each 0 to 255, MODE multiply, add or normal, and ALPHA "
			         "(0 to 255) with normal alone");
			return false;
		}
		T.look.color_mode = mode;
		for (int i = 0; i < 3; i++)
			T.look.color[i] = rgb[i];
		T.look.alpha = alpha >= 0 ? alpha : 0;
	}
	return true;
}

bool tab3d_shot(const struct shot3d *s, char *err, size_t n)
{
	init();
	T.shot = true;
	T.playing = false;
	T.prefs = true;   /* the settings file's choices do not change a shot */
	bool file = T.sel == SEL_FILE;
	if (T.sel < 0 && !file) {
		snprintf(err, n, "%s has no 3D models", G.title);
		return false;
	}
	const struct rb3d_model *m = file ? &T.fm : &T.l.m[T.sel];
	if (s->fight) {
		if (m->kind != RB3D_CHARA) {
			snprintf(err, n, "--fight takes a model of Chara (a monster's); %s is in %s", m->folder, rb3d_kind_folders[m->kind]);
			return false;
		}
		T.fight = rb3d_list_find(&T.l, RB3D_BG, s->fight);
		if (T.fight < 0) {
			snprintf(err, n, "%s has no fight background named %s", G.title, s->fight);
			return false;
		}
	} else if (s->fight_camera && m->kind != RB3D_BG) {
		snprintf(err, n, "--fight-camera needs --fight BG for a monster's model");
		return false;
	}
	T.fight_cam[0] = s->fight_camera;
	T.d.walk = s->walk;
	T.d.skeleton = s->bones;
	T.d.places = !s->no_places;
	if (s->monster) {
		if (m->kind != RB3D_BG) {
			snprintf(err, n, "--monster takes a fight background (--model FILE --background, or one of the game's)");
			return false;
		}
		if (s->monster > 0 && (s->monster <= 100000 || model_index(s->monster) < 0)) {
			snprintf(err, n, "--monster %d: %s has no monster's model numbered so (100001...)", s->monster, G.title);
			return false;
		}
		T.crowd = s->monster > 0;
		if (s->monster > 0)
			T.crowd_model = s->monster;
	}
	if ((s->light || s->ambient || s->fog || s->color) && !(file && T.file.background)) {
		snprintf(err, n, "--light, --ambient, --fog and --color take a fight background's file (--model FILE --background)");
		return false;
	}
	if (!shot_look(s, err, n))
		return false;
	if ((s->room || s->map_camera) && !(file && T.file.room)) {
		snprintf(err, n, "--room and --map-camera take a room's file (--model FILE)");
		return false;
	}
	T.shot_top = s->room && !s->map_camera;
	T.d.map_camera = s->map_camera;
	if (s->skin) {
		if (file || !side_room(m)) {
			snprintf(err, n, "--skin takes one of the stock rooms of RQ MOD's skins (mapE_news01, mapA_ew01...)%s%s",
			         file ? "" : "; ", file ? "" : m->folder);
			return false;
		}
		int sk = -2;
		for (int i = 0; rq_layout_skin_name(i) && sk == -2; i++)
			if (!strcmp(rq_layout_skin_name(i), s->skin))
				sk = i;
		if (!strcmp(s->skin, "own"))
			sk = -1;
		if (sk == -2) {
			snprintf(err, n, "--skin %s: RQ MOD has no skin of that name (or own)", s->skin);
			return false;
		}
		T.side_on = true;
		T.side_pick = sk;
		T.side_for = -2;
	}
	/* The motion is checked here, with the list, before the window opens (in the entry a model's
	 * number picked; a model file's moment or animation). */
	if (file) {
		if (s->ntries) {
			snprintf(err, n, "--texture and --colors try PNGs on a game model's textures; %s has pictures of its own",
			         T.file.name);
			return false;
		}
		make_file_choices();
	} else {
		T.entry = T.want_entry > 0 ? T.want_entry : m->entry;
		make_choices(m);
	}
	int c = s->motion ? choice_named(s->motion) : first_playable();
	if (c < 0) {
		if (file)
			snprintf(err, n, "%s has no animation named %s (or a moment: idle, attack, big_attack, damage, or none)",
			         T.file.name, s->motion);
		else
			snprintf(err, n, "%s has no motion named %s", m->folder, s->motion);
		return false;
	}
	if (T.ch[c].mot == MOT_MISSING) {
		if (file)
			snprintf(err, n, "%s has no animation for %s", T.file.name, T.ch[c].name);
		else
			snprintf(err, n, "the motion %s names a MOT that is not in %s", s->motion, m->folder);
		return false;
	}
	if (s->frame_given && T.ch[c].mot < 0) {
		snprintf(err, n, "--frame needs a motion; %s has none here", m->folder);
		return false;
	}
	T.shot_choice = c;
	T.shot_frame = s->frame;
	T.shot_frame_given = s->frame_given;
	/* the PNGs tried, checked now as the engine checks a mod's (the view takes them at the load) */
	rb3d_tries_free(T.shot_tries);
	T.shot_tries = NULL;
	if (s->ntries && !(T.shot_tries = tries_from_args(m->path, s->tries, s->ntries, err, n)))
		return false;
	return true;
}

bool tab3d_open_effect(const char *path)
{
	init();
	char why[1200];
	if (!G.h.red || !T.l.n) {
		ui_status("%s has no 3D models: an effect file plays in Rance Quest Magnum's fights", G.title);
		return false;
	}
	load_prefs();
	if (!fx_open(path, why, sizeof why)) {
		ui_status("%s", why);
		return false;
	}
	UI.want_tab = TAB_3D;
	/* on a monster in a fight, as a fight plays it: the Cockroach on the Cave's background when the
	 * model shown is no monster */
	bool monster = T.sel == SEL_FILE ? !T.file.room && !T.file.background && !T.file.layout
	             : T.sel >= 0 && T.l.m[T.sel].kind == RB3D_CHARA;
	if (!monster)
		tab3d_select_name("gokiburi");
	if (T.fight < 0) {
		int bg = rb3d_list_find(&T.l, RB3D_BG, DEFAULT_FIGHT);
		if (bg >= 0) {
			T.fight = bg;
			T.fight_cam[0] = true;
			if (T.loaded == T.sel && T.sel >= 0 && T.v)
				apply_fight();
		}
	}
	if (T.fx.e)
		ui_status("Opened the effect %s", T.fx.name);
	else
		ui_status("RQ MOD refuses %s: why is on the right", T.fx.name);
	return true;
}

bool tab3d_effect_shot(const char *path, int frame, bool frame_given, const char *bone, const float *at, char *err,
                       size_t n)
{
	init();
	if (!fx_open(path, err, n))
		return false;
	if (!T.fx.e) {
		const char *first = "";
		for (int i = 0; i < T.fx.nproblems && !first[0]; i++)
			if (T.fx.problems[i].error)
				first = T.fx.problems[i].text;
		snprintf(err, n, "RQ MOD refuses %s: %s", T.fx.name, first);
		return false;
	}
	if (bone)
		T.fx_bone = xstrdup(bone);
	if (at) {
		T.fx_at = true;
		memcpy(T.fx_point, at, sizeof T.fx_point);
	}
	T.fx_shot = true;
	T.fx_frame = frame_given ? frame : T.fx.first + (T.fx.last - T.fx.first) / 2;
	if (T.fx_frame < T.fx.first || T.fx_frame > T.fx.last) {
		snprintf(err, n, "--frame %d: %s plays frames %d to %d", frame, T.fx.name, T.fx.first, T.fx.last);
		return false;
	}
	return true;
}

bool tab3d_open_file(const char *path)
{
	char why[1200];
	if (mod_effect_is_effect(path))
		return tab3d_open_effect(path);
	if (!open_file(path, why, sizeof why)) {
		ui_status("%s", why);
		return false;
	}
	UI.want_tab = TAB_3D;
	if (T.file.glb)
		ui_status("Opened %s", T.file.name);
	else
		ui_status("RQ MOD refuses %s: why is on the right", T.file.name);
	return true;
}

bool tab3d_file_shot(const char *path, int base, float scale, int room, char *err, size_t n)
{
	init();
	T.shot = true;
	T.prefs = true;   /* the settings file's choices do not change a shot */
	int mode = room == 3 ? 3 : room == 2 ? 2 : room == 1 ? (mod_model_is_layout(path) ? 2 : 1) : -1;
	if (!open_file_as(path, mode, err, n))
		return false;
	if ((T.file.room || T.file.background) && (base || scale > 0)) {
		snprintf(err, n, "--base and --model-scale are a monster's model's: %s is read as a %s", T.file.name,
		         T.file.background ? "fight background" : "room");
		return false;
	}
	if (!T.file.glb) {
		const char *first = "";
		for (int i = 0; i < T.file.nproblems && !first[0]; i++)
			if (T.file.problems[i].error)
				first = T.file.problems[i].text;
		snprintf(err, n, "RQ MOD refuses %s: %s%s", T.file.name, first,
		         T.file.nerrors > 1 ? " (and more: --check-model lists them)" : "");
		return false;
	}
	if (base > 0) {
		if (!rb3d_list_entry(&T.l, base) || model_index(base) < 0 || base <= 100000) {
			snprintf(err, n, "--base %d: %s has no monster's model numbered so (100001...)", base, G.title);
			return false;
		}
		T.base = base;
	}
	T.beside = base >= 0;
	T.fscale = scale > 0 ? scale : 1;
	file_entry();
	return true;
}

bool tab3d_save_view(const char *path, char *err, size_t n)
{
	if (!T.ok || !T.v) {
		snprintf(err, n, "%s", tab3d_error()[0] ? tab3d_error() : "no model is shown");
		return false;
	}
	struct rb3d_draw d;
	draw_params(&d);
	d.back = RB3D_BACK_ALPHA;
	int w = 0, h = 0;
	uint8_t *px = draw(&d) ? rb3d_view_rgba(T.v, &w, &h) : NULL;
	if (!px) {
		snprintf(err, n, "could not draw the frame%s%s", T.err[0] ? ": " : "", T.err);
		return false;
	}
	/* with a room's layout beside it, the two frames side by side, the game's on the left */
	int w2 = 0, h2 = 0;
	char err2[512] = "";
	uint8_t *px2 = side_shown() && rb3d_view_draw(T.v2, (uint64_t)T.clock, &d, err2, sizeof err2)
	             ? rb3d_view_rgba(T.v2, &w2, &h2) : NULL;
	if (px2 && h2 == h) {
		uint8_t *both = xcalloc((size_t)(w + w2) * h, 4);
		for (int y = 0; y < h; y++) {
			memcpy(both + (size_t)y * (w + w2) * 4, px + (size_t)y * w * 4, (size_t)w * 4);
			memcpy(both + ((size_t)y * (w + w2) + w) * 4, px2 + (size_t)y * w2 * 4, (size_t)w2 * 4);
		}
		free(px);
		px = both;
		w += w2;
	}
	free(px2);
	bool ok = save_png(path, px, w, h);
	free(px);
	if (!ok)
		snprintf(err, n, "could not write %s", path);
	return ok;
}

/* ---- the 3D textures tab's Lua line ---- */

/* The last folder asked, with its rows. */
static struct {
	char *folder;
	struct rb3d_textures rows;
	bool ok;
} TL;

bool tab3d_has_view(void)
{
	return true;
}

bool tab3d_texture_line(const char *raw, char *out, size_t n)
{
	const char *slash = raw ? strrchr(raw, '\\') : NULL;
	if (!G.h.red || !slash)
		return false;
	size_t fl = (size_t)(slash - raw);
	if (!TL.folder || strlen(TL.folder) != fl || strncmp(TL.folder, raw, fl)) {
		free(TL.folder);
		rb3d_textures_free(&TL.rows);
		TL.folder = xmalloc(fl + 1);
		memcpy(TL.folder, raw, fl);
		TL.folder[fl] = 0;
		TL.ok = rb3d_textures(G.h.red, TL.folder, &TL.rows);
	}
	if (!TL.ok)
		return false;
	const char *leaf = slash + 1;
	const struct rb3d_texture *r = NULL;
	for (int i = 0; i < TL.rows.n && !r; i++)
		if (!strcasecmp(TL.rows.t[i].raw, leaf))
			r = &TL.rows.t[i];
	if (!r) {
		/* a frame of a colour texture: the list on its base (the engine refuses the frame's name) */
		char base[256];
		int k = rb3d_texture_frame(leaf, base, sizeof base);
		for (int i = 0; k > 0 && i < TL.rows.n && !r; i++)
			if (!strcasecmp(TL.rows.t[i].raw, base) && (TL.rows.t[i].kinds & RB3D_TEX_COLOR) && k < TL.rows.t[i].frames)
				r = &TL.rows.t[i];
	}
	if (!r || r->missing)
		return false;
	char *folder = sjis2utf(TL.folder, 0);
	for (char *c = folder; *c; c++)
		if (*c == '\\')
			*c = '/';
	char texture[1200];
	snprintf(texture, sizeof texture, "%s/%s", folder, r->name);
	free(folder);
	if (r->frames <= 1) {
		snprintf(out, n, LUA_TEXTURE_PNG, texture, r->name);
		return true;
	}
	/* the frames as the game names them: face.png, face[1].png, face[2].png... */
	char items[1800];
	size_t len = 0;
	items[0] = 0;
	const char *dot = strrchr(r->name, '.');
	int stem = dot ? (int)(dot - r->name) : (int)strlen(r->name);
	for (int k = 0; k < r->frames && len < sizeof items; k++) {
		char name[400], item[500];
		if (k == 0)
			snprintf(name, sizeof name, "%s", r->name);
		else
			snprintf(name, sizeof name, "%.*s[%d]%s", stem, r->name, k, dot ? dot : "");
		snprintf(item, sizeof item, LUA_TEXTURE_ITEM, name);
		len += snprintf(items + len, sizeof items - len, "%s%s", k ? ", " : "", item);
	}
	snprintf(out, n, LUA_TEXTURE_LIST, texture, items);
	return true;
}

const char *tab3d_error(void)
{
	if (T.no_view)
		return T.why[0] ? T.why : "No 3D view";
	if ((T.sel >= 0 || T.sel == SEL_FILE) && T.loaded == T.sel && !T.ok)
		return T.err[0] ? T.err : "The model did not load";
	return T.err;
}

/* ---- the Names tab's pictures of a model ---- */

/* A picture asked by the Names tab (a MonsterInfo entry's model) or the Data tab (a folder of any kind),
 * drawn by a view of its own so the tab's model stays as it is. Each is allocated apart, so a thumbnail
 * handed out stays where it is. */
struct model_pic {
	int model;               /* a MonsterInfo entry's model number, or -1 for a folder's picture */
	int k;                   /* the list's model, for a folder's picture */
	int px;
	struct thumb t;          /* state 1 asked, 2 drawn, 3 none */
};

static struct {
	struct rb3d_view *v;
	int px;                  /* the view's size */
	bool no_view;
	struct model_pic **p;
	int n, cap;
	int asked;               /* pictures in state 1 */
} P;

/* The model of Chara (else Etc) that model's MonsterInfo entry draws, as the list links them; -1. */
static int model_index(int model)
{
	const struct rb3d_entry *e = rb3d_list_entry(&T.l, model);
	if (!e || !e->poly)
		return -1;
	int k = rb3d_list_find(&T.l, RB3D_CHARA, e->poly);
	return k >= 0 ? k : rb3d_list_find(&T.l, RB3D_ETC, e->poly);
}

const char *tab3d_model_folder(int model)
{
	init();
	int k = model_index(model);
	return k >= 0 ? T.l.m[k].folder : NULL;
}

/* The picture asked for by an entry's model or (model -1) by the list's model k: the one kept, else a
 * new one asked. */
static struct thumb *ask_pic(int model, int k, int px)
{
	for (int i = 0; i < P.n; i++)
		if (P.p[i]->model == model && (model >= 0 || P.p[i]->k == k) && P.p[i]->px == px)
			return P.p[i]->t.state == 3 ? NULL : &P.p[i]->t;
	if (P.no_view || !G.f.red || px < 8 || k < 0)
		return NULL;
	if (P.n == P.cap) {
		P.cap = P.cap ? P.cap * 2 : 64;
		P.p = xrealloc(P.p, P.cap * sizeof *P.p);
	}
	struct model_pic *mp = xcalloc(1, sizeof *mp);
	mp->model = model;
	mp->k = k;
	mp->px = px;
	mp->t.state = 1;
	P.p[P.n++] = mp;
	P.asked++;
	return &mp->t;
}

struct thumb *tab3d_model_pic(int model, int px)
{
	init();
	return ask_pic(model, model_index(model), px);
}

struct thumb *tab3d_folder_pic(const char *kind, const char *folder, int px)
{
	init();
	for (int k = 0; k < RB3D_NKINDS; k++)
		if (!strcasecmp(kind, rb3d_kind_folders[k]))
			return ask_pic(-1, rb3d_list_find(&T.l, k, folder), px);
	return NULL;
}

/* Draws a picture asked for, as the 3D tab first shows the model: a monster or a prop alone, on the
 * frame a fight puts its entry's idle (slot 0) on, or a prop on the first frame the map shows, on
 * nothing; a room from above at an angle, cut to what is drawn; a fight background by the fight's
 * camera. False when it does not load or draw. */
static bool draw_pic(struct model_pic *mp)
{
	int k = mp->model >= 0 ? model_index(mp->model) : mp->k;
	if (k < 0)
		return false;
	const struct rb3d_model *m = &T.l.m[k];
	char err[512];
	if (!P.v) {
		P.v = rb3d_view_new(G.f.red, mp->px, mp->px, err, sizeof err);
		if (!P.v) {
			P.no_view = true;
			return false;
		}
		P.px = mp->px;
	} else if (P.px != mp->px) {
		if (!rb3d_view_resize(P.v, mp->px, mp->px, err, sizeof err))
			return false;
		P.px = mp->px;
	}
	if (!rb3d_view_load(P.v, m->path, err, sizeof err))
		return false;
	/* a folder's picture: its first MonsterInfo entry's motions */
	const struct rb3d_entry *e = mp->model >= 0 ? rb3d_list_entry(&T.l, mp->model)
	                           : m->entry >= 0 ? rb3d_list_entry(&T.l, m->entry) : NULL;
	bool moved = false;
	for (int i = 0; e && i < e->nmotions; i++) {
		const struct rb3d_motion *mo = &e->motions[i];
		int mot = mo->slot == 0 ? rb3d_model_mot(m, mo->data) : -1;
		if (mot < 0)
			continue;
		/* a motion that does not play leaves the rest pose */
		if (rb3d_view_motion(P.v, m->mots_raw[mot], err, sizeof err)) {
			struct rb3d_play play;
			rb3d_fight_play(mo, &play);
			rb3d_view_play(P.v, &play);
		}
		moved = true;
		break;
	}
	if (!moved && m->object >= 0 && m->nmots) {
		/* a map's prop, as the map shows it (make_choices) */
		int mot = rb3d_model_mot(m, m->folder);
		if (rb3d_view_motion(P.v, m->mots_raw[mot < 0 ? 0 : mot], err, sizeof err)) {
			struct rb3d_play play;
			rb3d_map_play(m, &play);
			rb3d_view_play(P.v, &play);
		}
	}
	int kind = mp->model >= 0 || m->kind == RB3D_ETC ? RB3D_CHARA : m->kind;
	struct rb3d_draw d;
	rb3d_draw_default(&d, kind);
	if (kind != RB3D_BG)
		d.back = RB3D_BACK_ALPHA;   /* a background fills the view: on black, as the 3D tab draws it */
	/* the clock stands at 0: the frame the play put it on */
	if (!rb3d_view_draw(P.v, 0, &d, err, sizeof err))
		return false;
	int w, h;
	uint8_t *rgba = rb3d_view_rgba(P.v, &w, &h);
	if (!rgba)
		return false;
	/* Cut to what is drawn, with a pixel round it: the camera frames the sphere round the model's box,
	 * so a monster standing up would leave most of a square empty. Nothing drawn keeps the square. */
	int x0 = w, y0 = h, x1 = -1, y1 = -1;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (rgba[((size_t)y * w + x) * 4 + 3] > 8) {
				if (x < x0) x0 = x;
				if (x > x1) x1 = x;
				if (y < y0) y0 = y;
				if (y > y1) y1 = y;
			}
	if (x1 >= 0) {
		x0 = x0 > 0 ? x0 - 1 : 0;
		y0 = y0 > 0 ? y0 - 1 : 0;
		x1 = x1 < w - 1 ? x1 + 1 : w - 1;
		y1 = y1 < h - 1 ? y1 + 1 : h - 1;
		int cw = x1 - x0 + 1, ch = y1 - y0 + 1;
		for (int y = 0; y < ch; y++)
			memmove(rgba + (size_t)y * cw * 4, rgba + ((size_t)(y0 + y) * w + x0) * 4, (size_t)cw * 4);
		w = cw;
		h = ch;
	}
	mp->t.tex = tex_from_rgba(rgba, w, h);
	mp->t.w = w;
	mp->t.h = h;
	free(rgba);
	return mp->t.tex != 0;
}

void tab3d_pics_make(void)
{
	if (!P.asked)
		return;
	Uint32 start = SDL_GetTicks();
	/* the newest first: the rows on screen now */
	for (int i = P.n - 1; i >= 0 && P.asked; i--) {
		struct model_pic *mp = P.p[i];
		if (mp->t.state != 1)
			continue;
		mp->t.state = draw_pic(mp) ? 2 : 3;
		P.asked--;
		if (SDL_GetTicks() - start >= 12)
			break;
	}
}

bool tab3d_pics_idle(void)
{
	return P.asked == 0;
}

void tab3d_open_model(int model)
{
	init();
	int k = model_index(model);
	const struct rb3d_entry *e = rb3d_list_entry(&T.l, model);
	if (k < 0 || !e)
		return;
	/* in the list: all kinds, no search */
	T.kind = -1;
	T.search[0] = 0;
	T.dirty = true;
	tab3d_select(k);
	if (T.loaded == k)
		set_entry(e->no);
	else
		T.want_entry = e->no;
	UI.want_tab = TAB_3D;
}

#endif /* RB_3D */

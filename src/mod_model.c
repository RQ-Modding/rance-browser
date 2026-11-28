/* A model of a mod's own: a glTF file (.glb, or .gltf with its files beside it) read and checked by
 * the copy of RQ MOD's reader of a mod's model (core/3d/rq_glb.c), as RQ MOD reads one at its Lua
 * call, for the 3D tab and --check-model.
 *
 *   rance-browser --check-model FILE [--game DIR] [--animations-for MODEL | --room] [--out FILE.json]
 *       the file's problems (errors: RQ MOD refuses it; notes: it loads with something left out),
 *       what it is, its animations and the one each moment of a fight plays by default; with the
 *       game's folder, also loaded by the 3D view, each animation played and drawn through all its
 *       frames, and drawn on a fight background with its shadow. --animations-for MODEL (a game
 *       model's folder, Kind/folder, or a monster's model number) reads the file as an animations
 *       file for that model, as RQ MOD reads one for rq.monster.model's animations: the model's own
 *       mesh and bones with the file's animations, drawn so. --room reads it as RQ MOD reads a room's
 *       file (rq.dungeon.room): its walk mesh, its floor cells and those the start reaches, its
 *       markers, the Lua line; with the game's folder drawn with its cells and markers from above and
 *       by the map's camera with Rance at the start. Exit 0 when RQ MOD takes it, 3 when it refuses it,
 *       1 when it could not be checked, 2 for a command line that does not make sense. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/file.h"
#include "cJSON.h"

#include "browser.h"
#include "lua_lines.h"

const struct moment moments[MOMENT_COUNT] = {
	{ "idle", "taiki", "Idle", 0, true },
	{ "attack", "kougeki", "Attack", 1, true },
	{ "big_attack", "daikougeki", "Big attack", 2, false },
	{ "damage", "damage", "Damage", 4, true },
};

void mod_model_id(const struct mod_model *m, char *out, size_t n)
{
	size_t len = 0;
	for (const char *c = m && m->stem ? m->stem : ""; *c && len + 1 < n; c++) {
		char ch = *c;
		if (ch >= 'A' && ch <= 'Z')
			ch = (char)(ch - 'A' + 'a');
		out[len++] = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' ? ch : '_';
	}
	out[len] = 0;
	if (!len)
		snprintf(out, n, "model");
}

#ifndef RB_3D

bool mod_model_open(const char *path, struct mod_model *out, char *why, size_t n)
{
	(void)path;
	memset(out, 0, sizeof *out);
	snprintf(why, n, "this build has no 3D view");
	return false;
}

bool mod_model_open_room(const char *path, struct mod_model *out, char *why, size_t n)
{
	return mod_model_open(path, out, why, n);
}

bool mod_model_open_auto(const char *path, int room, struct mod_model *out, char *why, size_t n)
{
	(void)room;
	return mod_model_open(path, out, why, n);
}

bool mod_model_room_marks(const struct mod_model *m, struct rq_glb_marks *out)
{
	(void)m;
	(void)out;
	return false;
}

void mod_model_room_line(const struct mod_model *m, char *out, size_t n)
{
	(void)m;
	if (n)
		out[0] = 0;
}

void mod_model_area_line(const struct mod_model *m, char *out, size_t n)
{
	(void)m;
	if (n)
		out[0] = 0;
}

void mod_model_free(struct mod_model *m)
{
	(void)m;
}

int mod_model_anim(const struct mod_model *m, const char *name)
{
	(void)m;
	(void)name;
	return -1;
}

void mod_model_monster_line(const struct mod_model *m, int base, double scale, const int anim[MOMENT_COUNT],
                            char *out, size_t n)
{
	(void)m;
	(void)base;
	(void)scale;
	(void)anim;
	if (n)
		out[0] = 0;
}

bool mod_model_open_moves(const char *path, struct aar_archive *red, const struct rb3d_model *game,
                          struct mod_model *out, char *why, size_t n)
{
	(void)red;
	(void)game;
	return mod_model_open(path, out, why, n);
}

int run_check_model(const char *dir, const char *file, const char *out_path, const char *moves_for, bool room)
{
	(void)dir;
	(void)file;
	(void)out_path;
	(void)moves_for;
	(void)room;
	fprintf(stderr, APP_EXE ": --check-model: this build has no 3D view\n");
	return 1;
}

#else

#include <SDL.h>

#include "rb3d.h"
#include "rq_glb.h"

/* ---- reading ---- */

/* A file a .gltf names, from the folder of the .gltf (ctx, UTF-8); the reader has refused a path that
 * leaves it. */
static uint8_t *read_beside(void *ctx, const char *path, size_t *size)
{
	const char *dir = ctx;
	char full[2600];
	snprintf(full, sizeof full, "%s%s%s", dir, dir[0] ? "\\" : "", path);
	for (char *p = full; *p; p++)
		if (*p == '/')
			*p = '\\';
	FILE *f = file_open_utf8(full, "rb");
	if (!f)
		return NULL;
	uint8_t *data = NULL;
	long long len = -1;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len >= 0 && len <= (long long)RQ_GLB_MAX_FILE && !_fseeki64(f, 0, SEEK_SET)) {
		data = xmalloc(len ? (size_t)len : 1);
		if (fread(data, 1, (size_t)len, f) != (size_t)len) {
			free(data);
			data = NULL;
		}
	}
	fclose(f);
	if (data)
		*size = (size_t)len;
	return data;
}

static void add_problem(struct mod_model *m, bool error, const char *text)
{
	m->problems = xrealloc(m->problems, (m->nproblems + 1) * sizeof *m->problems);
	m->problems[m->nproblems].error = error;
	m->problems[m->nproblems].text = xstrdup(text);
	m->nproblems++;
	if (error)
		m->nerrors++;
}

/* The floor cell nearest the middle of the floor (the mean of its cells' places), for the start the
 * lines give a room without one; false with no floor. */
static bool middle_cell(const unsigned char *cells, int *x, int *z)
{
	const int N = ROOM_CELLS;
	double sx = 0, sz = 0;
	int count = 0;
	for (int i = 0; i < N * N; i++)
		if (cells[i] != RQ_GLB_CELL_OFF) {
			sx += i % N;
			sz += i / N;
			count++;
		}
	if (!count)
		return false;
	sx /= count;
	sz /= count;
	double best = 1e18;
	for (int i = 0; i < N * N; i++) {
		if (cells[i] == RQ_GLB_CELL_OFF)
			continue;
		double d = (i % N - sx) * (i % N - sx) + (i / N - sz) * (i / N - sz);
		if (d < best) {
			best = d;
			*x = i % N;
			*z = i / N;
		}
	}
	return true;
}

/* A room the reader took: its walk mesh's numbers, its markers checked as rq.dungeon.room checks the
 * file's (their problems after the file's), its cells; with no start in the file, the start the
 * lines give, and the cells it reaches. */
static void read_room(struct mod_model *out)
{
	const int N = ROOM_CELLS;
	struct rq_glb_info info;
	rq_glb_info(out->glb, &info);
	out->walk_triangles = info.walk_triangles;
	out->walk_points = info.walk_points;
	out->walk_joined = info.walk_joined;
	out->walk_dropped = info.walk_dropped;
	const struct rq_glb_marks *marks = rq_glb_room_marks(out->glb);
	struct rq_glb_report rep = { 0 };
	rq_glb_room_check(out->glb, marks, &rep, &out->floor, &out->reached);
	for (int i = 0; i < rep.nproblems; i++)
		add_problem(out, rep.problems[i].error, rep.problems[i].text);
	rq_glb_report_free(&rep);
	out->cells = xmalloc(N * N);
	out->heights = xmalloc(N * N * sizeof *out->heights);
	rq_glb_room_cells(out->glb, marks, out->cells, out->heights);
	if (!marks->has_start && middle_cell(out->cells, &out->start_x, &out->start_z)) {
		out->start_given = true;
		struct rq_glb_marks given;
		mod_model_room_marks(out, &given);
		out->given_errors = rq_glb_room_check(out->glb, &given, NULL, NULL, NULL);
		rq_glb_room_cells(out->glb, &given, out->cells, out->heights);
		out->reached = 0;
		for (int i = 0; i < N * N; i++)
			out->reached += out->cells[i] == RQ_GLB_CELL_REACHED;
	}
}

static bool open_model(const char *path, struct aar_archive *red, const struct rb3d_model *game, bool room,
                       struct mod_model *out, char *why, size_t n)
{
	memset(out, 0, sizeof *out);
	out->room = room;
	for (int k = 0; k < MOMENT_COUNT; k++)
		out->moment[k] = -1;
	out->walk = -1;
	if (game) {
		out->game_folder = xstrdup(game->folder);
		out->game_path = xstrdup(game->path);
	}
	out->stamp = win_file_stamp(path);
	if (!out->stamp) {
		mod_model_free(out);
		snprintf(why, n, "%s: no such file", path);
		return false;
	}
	FILE *f = file_open_utf8(path, "rb");
	if (!f) {
		mod_model_free(out);
		snprintf(why, n, "%s: the file does not open", path);
		return false;
	}
	long long len = -1;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len < 0 || _fseeki64(f, 0, SEEK_SET)) {
		fclose(f);
		mod_model_free(out);
		snprintf(why, n, "%s: the file does not read", path);
		return false;
	}
	out->path = xstrdup(path);
	const char *s0 = strrchr(path, '/'), *s1 = strrchr(path, '\\');
	const char *slash = s0 > s1 ? s0 : s1;
	out->name = xstrdup(slash ? slash + 1 : path);
	const char *dot = strrchr(out->name, '.');
	out->stem = xstrdup(out->name);
	if (dot && dot != out->name)
		out->stem[dot - out->name] = 0;
	out->bytes = (size_t)len;
	if (len > (long long)RQ_GLB_MAX_FILE) {
		/* as the reader words it, without reading so much */
		char text[200];
		snprintf(text, sizeof text, "the file is %.1f MB: the most is %u MB", (double)len / 1048576.0,
		         RQ_GLB_MAX_FILE / 1048576u);
		add_problem(out, true, text);
		fclose(f);
		return true;
	}
	uint8_t *data = xmalloc(len ? (size_t)len : 1);
	bool ok = fread(data, 1, (size_t)len, f) == (size_t)len;
	fclose(f);
	if (!ok) {
		free(data);
		mod_model_free(out);
		snprintf(why, n, "%s: the file does not read", path);
		return false;
	}
	char *dir = xstrdup(path);
	size_t cut = slash ? (size_t)(slash - path) : 0;
	dir[cut] = 0;
	struct rq_glb_report rep = { 0 };
	char no_pol[300] = "";
	if (game)
		out->glb = rb3d_open_moves(red, game, data, (size_t)len, out->name, read_beside, dir, &rep, no_pol,
		                           sizeof no_pol);
	else if (room)
		out->glb = rq_glb_open_room(data, (size_t)len, out->name, read_beside, dir, &rep);
	else
		out->glb = rq_glb_open(data, (size_t)len, out->name, read_beside, dir, &rep);
	for (int i = 0; i < rep.nproblems; i++)
		if (rep.problems[i].what && !strcmp(rep.problems[i].what, RQ_GLB_NO_WALK))
			out->no_walk = true;
	free(data);
	free(dir);
	if (no_pol[0]) {
		rq_glb_report_free(&rep);
		mod_model_free(out);
		snprintf(why, n, "%s", no_pol);
		return false;
	}
	if (out->glb && !game)
		rq_glb_check_pictures(out->glb, &rep);   /* each picture decoded, as the game will at load */
	for (int i = 0; i < rep.nproblems; i++)
		add_problem(out, rep.problems[i].error, rep.problems[i].text);
	rq_glb_report_free(&rep);
	if (!out->glb)
		return true;
	struct rq_glb_info info;
	rq_glb_info(out->glb, &info);
	out->bones = info.bones;
	out->skinned = info.skinned;
	out->meshes = info.meshes;
	out->triangles = info.triangles;
	out->materials = info.materials;
	out->pictures = info.pictures;
	out->walk_mesh = info.walk_mesh;
	out->moved = info.moved;
	for (int k = 0; k < 3; k++)
		out->size[k] = info.max[k] - info.min[k];
	out->nanims = rq_glb_animations(out->glb);
	out->anim_names = xcalloc(out->nanims + 1, sizeof *out->anim_names);
	out->anim_mots = xcalloc(out->nanims + 1, sizeof *out->anim_mots);
	out->anim_frames = xcalloc(out->nanims + 1, sizeof *out->anim_frames);
	for (int i = 0; i < out->nanims; i++) {
		out->anim_names[i] = xstrdup(rq_glb_animation_name(out->glb, i));
		out->anim_mots[i] = xstrdup(rq_glb_animation_mot_name(out->glb, i));
		out->anim_frames[i] = rq_glb_animation_frames(out->glb, i);
	}
	for (int k = 0; k < MOMENT_COUNT; k++)
		out->moment[k] = rq_glb_animation_for(out->glb, moments[k].game, &out->others[k]);
	out->walk = rq_glb_animation_for(out->glb, "aruki", &out->walk_others);
	if (room)
		read_room(out);
	return true;
}

bool mod_model_open(const char *path, struct mod_model *out, char *why, size_t n)
{
	return open_model(path, NULL, NULL, false, out, why, n);
}

bool mod_model_open_moves(const char *path, struct aar_archive *red, const struct rb3d_model *game,
                          struct mod_model *out, char *why, size_t n)
{
	return open_model(path, red, game, false, out, why, n);
}

bool mod_model_open_room(const char *path, struct mod_model *out, char *why, size_t n)
{
	return open_model(path, NULL, NULL, true, out, why, n);
}

/* Whether the file is in a folder named rooms (any case), where a mod keeps its rooms. */
static bool in_rooms_folder(const char *path)
{
	const char *end = NULL;
	for (const char *c = path; *c; c++)
		if (*c == '/' || *c == '\\')
			end = c;
	if (!end)
		return false;
	const char *start = end;
	while (start > path && start[-1] != '/' && start[-1] != '\\')
		start--;
	return end - start == 5 && !strncasecmp(start, "rooms", 5);
}

bool mod_model_open_auto(const char *path, int room, struct mod_model *out, char *why, size_t n)
{
	if (room == 0)
		return mod_model_open(path, out, why, n);
	if (room == 1 || in_rooms_folder(path))
		return mod_model_open_room(path, out, why, n);
	if (!mod_model_open_room(path, out, why, n))
		return false;
	if (out->glb)
		return true;   /* a room the reader took */
	struct mod_model m;
	if (!mod_model_open(path, &m, why, n))
		return true;   /* gone since: what was read stays */
	if (!out->no_walk && m.glb) {
		/* refused as a room alone, for its walk mesh: a room, with its problems */
		mod_model_free(&m);
		return true;
	}
	/* no walk mesh, or refused either way (the file itself): a model */
	mod_model_free(out);
	*out = m;
	return true;
}

bool mod_model_room_marks(const struct mod_model *m, struct rq_glb_marks *out)
{
	const struct rq_glb_marks *f = m->room && m->glb ? rq_glb_room_marks(m->glb) : NULL;
	if (!f)
		return false;
	*out = *f;
	if (m->start_given) {
		out->has_start = true;
		memset(&out->start, 0, sizeof out->start);
		snprintf(out->start.name, sizeof out->start.name, "the line's start");
		out->start.x = m->start_x;
		out->start.z = m->start_z;
		out->facing = 'S';
	}
	return true;
}

void mod_model_free(struct mod_model *m)
{
	if (!m)
		return;
	rq_glb_free(m->glb);
	for (int i = 0; i < m->nproblems; i++)
		free(m->problems[i].text);
	free(m->problems);
	for (int i = 0; i < m->nanims; i++) {
		free(m->anim_names[i]);
		free(m->anim_mots[i]);
	}
	free(m->anim_names);
	free(m->anim_mots);
	free(m->anim_frames);
	free(m->path);
	free(m->name);
	free(m->stem);
	free(m->game_folder);
	free(m->game_path);
	free(m->cells);
	free(m->heights);
	memset(m, 0, sizeof *m);
	for (int k = 0; k < MOMENT_COUNT; k++)
		m->moment[k] = -1;
	m->walk = -1;
}

int mod_model_anim(const struct mod_model *m, const char *name)
{
	for (int i = 0; name && i < m->nanims; i++)
		if (!strcmp(m->anim_names[i], name))
			return i;
	return -1;
}

/* ---- the Lua line ---- */

/* text in a Lua string's quotes: its \ and " escaped */
static void lua_text(const char *s, char *out, size_t n)
{
	size_t len = 0;
	for (; *s && len + 2 < n; s++) {
		if (*s == '\\' || *s == '"')
			out[len++] = '\\';
		out[len++] = *s;
	}
	out[len] = 0;
}

/* A number as a mod would write it: the shortest text that reads back as the same float. */
static void num_text(double v, char *out, size_t n)
{
	for (int digits = 1; digits <= 9; digits++) {
		snprintf(out, n, "%.*g", digits, v);
		if ((float)strtod(out, NULL) == (float)v)
			return;
	}
}

void mod_model_monster_line(const struct mod_model *m, int base, double scale, const int anim[MOMENT_COUNT],
                            char *out, size_t n)
{
	char id[128], file[700], extra[1600] = "", part[800];
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	size_t len = 0;
	if (scale != 1) {
		char num[40];
		num_text(scale, num, sizeof num);
		snprintf(part, sizeof part, LUA_MODEL_SCALE, num);
		len += snprintf(extra + len, len < sizeof extra ? sizeof extra - len : 0, "%s", part);
	}
	char entries[1200] = "";
	size_t elen = 0;
	for (int k = 0; k < MOMENT_COUNT; k++) {
		if (anim[k] < 0 || anim[k] == m->moment[k] || anim[k] >= m->nanims)
			continue;
		char name[600], entry[700];
		lua_text(m->anim_names[anim[k]], name, sizeof name);
		snprintf(entry, sizeof entry, LUA_MODEL_MOTION, moments[k].key, name);
		elen += snprintf(entries + elen, elen < sizeof entries ? sizeof entries - elen : 0, "%s%s", elen ? ", " : "", entry);
	}
	if (entries[0]) {
		snprintf(part, sizeof part, LUA_MODEL_MOTIONS, entries);
		snprintf(extra + len, len < sizeof extra ? sizeof extra - len : 0, "%s", part);
	}
	snprintf(out, n, LUA_MONSTER_FILE, id, base, file, extra);
}

static bool same_ascii(const char *a, const char *b)
{
	for (; *a && *b; a++, b++) {
		char ca = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, cb = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
		if (ca != cb)
			return false;
	}
	return *a == *b;
}

/* What a look of the file plays when rq.dungeon.look names no motions, as RQ MOD picks it: the
 * animations named "idle" and "touch" in any case, else for the idle the file's only animation when
 * it is not the touch; -1 for none. */
static void look_defaults(const struct mod_model *m, int *idle, int *touch)
{
	*idle = *touch = -1;
	for (int i = 0; i < m->nanims; i++) {
		if (*idle < 0 && same_ascii(m->anim_names[i], "idle"))
			*idle = i;
		if (*touch < 0 && same_ascii(m->anim_names[i], "touch"))
			*touch = i;
	}
	if (*idle < 0 && m->nanims == 1 && *touch != 0)
		*idle = 0;
}

void mod_model_look_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], file[700], extra[800] = "";
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	/* RQ MOD's own choice, else the line names the one a fight would play as the monster's idle, or
	 * the first */
	int idle, touch;
	look_defaults(m, &idle, &touch);
	if (idle < 0 && m->nanims > 0) {
		int pick = m->moment[MOMENT_IDLE] >= 0 ? m->moment[MOMENT_IDLE] : 0;
		if (pick == touch)
			pick = touch == 0 && m->nanims > 1 ? 1 : -1;
		if (pick >= 0) {
			char name[600], entry[700];
			lua_text(m->anim_names[pick], name, sizeof name);
			snprintf(entry, sizeof entry, LUA_LOOK_MOTION, "idle", name);
			snprintf(extra, sizeof extra, LUA_LOOK_MOTIONS, entry);
		}
	}
	snprintf(out, n, LUA_DUNGEON_LOOK, id, file, extra);
}

/* What the party's figure of the file plays when rq.dungeon.figure names no motions, as RQ MOD picks
 * them: the animations named as the game's figure's (taiki, aruki, or ending in "_taiki", "_aruki");
 * -1 for none. */
static void figure_defaults(const struct mod_model *m, int *idle, int *walk)
{
	*idle = m->moment[MOMENT_IDLE];
	*walk = m->walk;
}

void mod_model_figure_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], file[700], extra[1600] = "", entries[1400] = "";
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	int idle, walk;
	figure_defaults(m, &idle, &walk);
	/* RQ MOD needs both: a line that names one where the file has no default, so it reads as taken */
	int pick[2] = { idle, walk };
	if (pick[0] < 0 && m->nanims > 0)
		pick[0] = 0;
	if (pick[1] < 0 && m->nanims > 0) {
		pick[1] = pick[0] >= 0 ? pick[0] : 0;
		for (int i = 0; i < m->nanims; i++)
			if (i != pick[0]) {
				pick[1] = i;
				break;
			}
	}
	static const char *const keys[2] = { "idle", "walk" };
	const int was[2] = { idle, walk };
	size_t len = 0;
	for (int k = 0; k < 2; k++) {
		if (pick[k] < 0 || pick[k] == was[k])
			continue;
		char name[600], entry[700];
		lua_text(m->anim_names[pick[k]], name, sizeof name);
		snprintf(entry, sizeof entry, LUA_FIGURE_MOTION, keys[k], name);
		len += snprintf(entries + len, len < sizeof entries ? sizeof entries - len : 0, "%s%s", len ? ", " : "", entry);
	}
	if (entries[0])
		snprintf(extra, sizeof extra, LUA_FIGURE_MOTIONS, entries);
	snprintf(out, n, LUA_DUNGEON_FIGURE, id, file, extra);
}

void mod_model_room_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], file[700], extra[200] = "";
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	if (m->start_given)
		snprintf(extra, sizeof extra, LUA_ROOM_START, m->start_x, m->start_z, 'S');
	snprintf(out, n, LUA_DUNGEON_ROOM, id, file, extra);
}

void mod_model_area_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], exits[8] = "", extra[64] = "", area[400];
	mod_model_id(m, id, sizeof id);
	const struct rq_glb_marks *f = m->glb ? rq_glb_room_marks(m->glb) : NULL;
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	int len = 0;
	for (int s = 0; f && s < 4; s++)
		if (f->has_exit[s])
			exits[len++] = sides[s];
	exits[len] = 0;
	if (len)
		snprintf(extra, sizeof extra, LUA_AREA_EXITS, exits);
	snprintf(area, sizeof area, LUA_AREA_ROOM, id, extra);
	snprintf(out, n, LUA_MAP_AREA, area);
}

/* ---- --check-model ---- */

static bool open_gl(SDL_Window **win, SDL_GLContext *gl, char *why, size_t n)
{
	*win = NULL;
	*gl = NULL;
	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		snprintf(why, n, "%s", SDL_GetError());
		return false;
	}
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	*win = SDL_CreateWindow(APP_NAME " --check-model", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 64, 64,
	                        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
	*gl = *win ? SDL_GL_CreateContext(*win) : NULL;
	if (!*gl) {
		snprintf(why, n, "%s", SDL_GetError());
		if (*win)
			SDL_DestroyWindow(*win);
		*win = NULL;
		SDL_Quit();
		return false;
	}
	SDL_GL_MakeCurrent(*win, *gl);
	return true;
}

/* What the view did with the model the reader took: each animation drawn through all its frames, then
 * on a fight background with its shadow. Its counts go into o; false with the first failure in err. */
static bool draw_all(struct rb3d_view *v, const struct mod_model *m, const char *bg, cJSON *o, char *err, size_t n)
{
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_CHARA);
	int frames = 0;
	if (!rb3d_view_draw(v, 0, &d, err, n))
		return false;
	frames++;
	for (int i = 0; i < m->nanims; i++) {
		if (!rb3d_view_motion(v, m->anim_mots[i], err, n))
			return false;
		int nf = rb3d_view_mot_frames(v);
		for (int f = 0; f < nf; f++) {
			rb3d_view_set_frame(v, (float)f);
			if (!rb3d_view_draw(v, 0, &d, err, n))
				return false;
			frames++;
		}
	}
	cJSON_AddNumberToObject(o, "frames_drawn", frames);
	if (!bg)
		return true;
	/* in a fight, as the game sets its monster, its shadow on the ground */
	if (!rb3d_view_motion(v, NULL, err, n) || !rb3d_view_fight(v, bg, 1, NULL, true, 0, err, n))
		return false;
	d.fight_camera = true;
	if (!rb3d_view_draw(v, 0, &d, err, n))
		return false;
	for (int i = 0; i < m->nanims; i++) {
		if (!rb3d_view_motion(v, m->anim_mots[i], err, n))
			return false;
		rb3d_view_set_frame(v, (float)(m->anim_frames[i] / 2));
		if (!rb3d_view_draw(v, 0, &d, err, n))
			return false;
	}
	cJSON_AddStringToObject(o, "fight_background", bg);
	return true;
}

/* A room drawn as the 3D tab draws it: from above with its cells, its markers and its walk mesh, then
 * by the map's camera at its start with Rance's figure there (the game's, when l has it). */
static bool draw_room(struct rb3d_view *v, const struct mod_model *m, const struct rb3d_list *l, cJSON *o, char *err,
                      size_t n)
{
	struct rq_glb_marks marks;
	mod_model_room_marks(m, &marks);
	rb3d_view_set_room(v, m->cells, m->heights, &marks);
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_MAP);
	d.cells = d.marks = d.walk = true;
	d.yaw = 0;
	d.pitch = -90;
	if (!rb3d_view_draw(v, 0, &d, err, n))
		return false;
	cJSON_AddBoolToObject(o, "from_above", true);
	/* the cell under the mouse, as the tab names it: each floor cell's middle on the frame, picked back */
	int floor = 0, picked = 0;
	for (int i = 0; i < ROOM_CELLS * ROOM_CELLS; i++) {
		float u, t;
		int x, z;
		if (m->cells[i] == RQ_GLB_CELL_OFF || !rb3d_view_cell_at(v, i % ROOM_CELLS, i / ROOM_CELLS, &u, &t))
			continue;
		floor++;
		picked += rb3d_view_pick_cell(v, u, t, &x, &z) && x == i % ROOM_CELLS && z == i / ROOM_CELLS;
	}
	cJSON_AddNumberToObject(o, "cells_picked", picked);
	cJSON_AddNumberToObject(o, "cells_shown", floor);
	float at[3];
	if (!rb3d_view_room_start(v, at)) {
		cJSON_AddBoolToObject(o, "map_camera", false);
		return true;
	}
	int fig;
	const char *mot;
	struct rb3d_play play;
	float scale;
	if (l && rb3d_list_figure(l, &fig, &mot, &play, &scale)) {
		char ferr[600];
		if (!rb3d_view_figure(v, l->m[fig].path, scale, at, marks.facing, mot, &play, ferr, sizeof ferr)) {
			snprintf(err, n, "Rance's figure (%s) did not stand on the room: %s", l->m[fig].folder, ferr);
			return false;
		}
		cJSON_AddStringToObject(o, "figure", l->m[fig].folder);
	}
	d.map_camera = true;
	if (!rb3d_view_draw(v, 0, &d, err, n))
		return false;
	cJSON_AddBoolToObject(o, "map_camera", true);
	return true;
}

/* The fight background the check draws on: the one the browser's own checks use, else the first. */
static const char *fight_background(const struct rb3d_list *l)
{
	int k = rb3d_list_find(l, RB3D_BG, "bgA_00_douk");
	for (int i = 0; k < 0 && i < l->n; i++)
		if (l->m[i].kind == RB3D_BG)
			k = i;
	return k >= 0 ? l->m[k].path : NULL;
}

/* The drawing, with the game's archive (opened here unless an animations file's check opened it):
 * false with what failed in err (a fault of the reader, which took a file the engine cannot draw), or
 * with why the view could not run in skipped. An animations file is drawn on its game model, as
 * RQ MOD loads the model with it. */
static bool check_drawing(const char *dir, struct mod_model *m, cJSON *o, char *err, size_t n, char *skipped, size_t sn)
{
	if (!m->game_path && !game_open(dir)) {
		snprintf(skipped, sn, "the game in %.400s did not open: %.700s", dir, G.errors);
		return true;
	}
	if (!G.h.red) {
		snprintf(skipped, sn, "%s has no 3D models (no Data\\ReignData.red)", G.title);
		return true;
	}
	static struct rb3d_list l;
	const char *bg = rb3d_list_read(G.h.red, G.dir, NULL, 0, &l) ? fight_background(&l) : NULL;
	SDL_Window *win;
	SDL_GLContext gl;
	char why[600] = "";
	if (!open_gl(&win, &gl, why, sizeof why)) {
		snprintf(skipped, sn, "no OpenGL window for the 3D code: %s", why);
		return true;
	}
	struct rb3d_view *v = rb3d_view_new(G.f.red, 128, 128, why, sizeof why);
	bool ok = true;
	if (!v) {
		snprintf(skipped, sn, "%s", why);
	} else {
		char path[1200];
		if (m->game_path) {
			rb3d_moves_path(m->game_path, path, sizeof path);
			rb3d_set_mod_moves(path, m->glb);
		} else {
			snprintf(path, sizeof path, "%s", m->room ? MOD_ROOM_PATH : MOD_MODEL_PATH);
			rb3d_set_mod_model(path, m->glb);
		}
		uint64_t t0 = SDL_GetTicks64();
		ok = rb3d_view_load(v, path, err, n);
		if (ok) {
			cJSON_AddNumberToObject(o, "load_ms", (double)(SDL_GetTicks64() - t0));
			ok = m->room ? draw_room(v, m, l.n ? &l : NULL, o, err, n) : draw_all(v, m, bg, o, err, n);
		}
		rb3d_set_mod_model(NULL, NULL);
		rb3d_set_mod_moves(NULL, NULL);
		rb3d_view_free(v);
	}
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return ok;
}

static void print_facts(const struct mod_model *m)
{
	printf("%s: %d %s%s, %d %s, %d %s, %d %s, %d %s%s; its box %.2f across, %.2f up, %.2f deep (metres)\n", m->name,
	       m->bones, m->bones == 1 ? "bone" : "bones", m->bones ? (m->skinned ? " (a skin)" : " (nodes that move)") : "",
	       m->meshes, m->meshes == 1 ? "mesh" : "meshes", m->triangles, m->triangles == 1 ? "triangle" : "triangles",
	       m->materials, m->materials == 1 ? "material" : "materials", m->pictures, m->pictures == 1 ? "picture" : "pictures",
	       m->walk_mesh ? ", a walk mesh" : "", m->size[0], m->size[1], m->size[2]);
	if (!m->nanims)
		printf("animations: none (a still model)\n");
	for (int i = 0; i < m->nanims; i++)
		printf("animation: %s, %d %s\n", m->anim_names[i], m->anim_frames[i], m->anim_frames[i] == 1 ? "frame" : "frames");
}

static void print_moves_facts(const struct mod_model *m)
{
	printf("%s: animations for the game model %s: it moves %d of its %d %s\n", m->name, m->game_folder, m->moved,
	       m->bones, m->bones == 1 ? "bone" : "bones");
	for (int i = 0; i < m->nanims; i++)
		printf("animation: %s, %d %s\n", m->anim_names[i], m->anim_frames[i], m->anim_frames[i] == 1 ? "frame" : "frames");
}

/* "as the monster's animations: ..." lines: what each moment of a fight plays when rq.monster.model
 * takes the file as a game model's animations without motions: the file's animation of the moment's
 * name, else the game model's own motion. RQ MOD needs one moment at least. */
static void print_moves_monster(const struct mod_model *m, cJSON *o)
{
	cJSON *mo = cJSON_AddObjectToObject(o, "monster");
	int any = 0;
	for (int k = 0; k < MOMENT_COUNT; k++) {
		int a = m->moment[k];
		if (a >= 0) {
			any++;
			cJSON_AddStringToObject(mo, moments[k].key, m->anim_names[a]);
			printf("as the monster's animations: %s plays %s%s\n", moments[k].key, m->anim_names[a],
			       m->others[k] ? " (more animations end in its name; the first is taken)" : "");
		} else {
			cJSON_AddNullToObject(mo, moments[k].key);
			printf("as the monster's animations: %s plays the game model's own\n", moments[k].key);
		}
	}
	cJSON_AddBoolToObject(mo, "ready", any > 0);
	if (!any)
		printf("as the monster's animations: no animation has a moment's name (taiki, kougeki, daikougeki or damage, "
		       "or ending in _ and one of them): rq.monster.model takes the file only with motions\n");
}

/* The game model --animations-for names: its folder, Kind/folder, or a monster's model number (as the
 * game's model table numbers it, 100122), whose folder of Chara (else Etc) the list gives; -1. */
static int game_model(const struct rb3d_list *l, const char *name)
{
	char *end;
	long no = strtol(name, &end, 10);
	if (*name && !*end) {
		const struct rb3d_entry *e = rb3d_list_entry(l, (int)no);
		if (!e || !e->poly)
			return -1;
		int k = rb3d_list_find(l, RB3D_CHARA, e->poly);
		return k >= 0 ? k : rb3d_list_find(l, RB3D_ETC, e->poly);
	}
	int kind = -1;
	const char *folder = name, *sep = strpbrk(name, "/\\");
	if (sep) {
		for (int k = 0; k < RB3D_NKINDS; k++)
			if (strlen(rb3d_kind_folders[k]) == (size_t)(sep - name) && !strncasecmp(name, rb3d_kind_folders[k], sep - name))
				kind = k;
		if (kind < 0)
			return -1;
		folder = sep + 1;
	}
	return rb3d_list_find(l, kind, folder);
}

/* "as a monster: ..." lines: the animation each moment plays by default, or what is missing. True when
 * every needed moment has one. */
static bool print_monster(const struct mod_model *m, cJSON *o)
{
	cJSON *mo = cJSON_AddObjectToObject(o, "monster");
	bool ready = true;
	for (int k = 0; k < MOMENT_COUNT; k++) {
		int a = m->moment[k];
		if (a >= 0) {
			cJSON_AddStringToObject(mo, moments[k].key, m->anim_names[a]);
			printf("as a monster: %s plays %s%s\n", moments[k].key, m->anim_names[a],
			       m->others[k] ? " (more animations end in its name; the first is taken)" : "");
		} else if (moments[k].needed) {
			ready = false;
			cJSON_AddNullToObject(mo, moments[k].key);
			printf("as a monster: no animation for %s: name one %s (or ending in _%s), or give one in rq.monster.model's "
			       "motions\n", moments[k].key, moments[k].game, moments[k].game);
		} else {
			cJSON_AddNullToObject(mo, moments[k].key);
			printf("as a monster: no %s (%s): a fight plays the attack for it\n", moments[k].key, moments[k].game);
		}
	}
	cJSON_AddBoolToObject(mo, "ready", ready);
	return ready;
}

/* "as a look: ..." lines: what a look of the file plays on a quest's map when rq.dungeon.look names
 * no motions. A look needs no animation, so nothing here is an error. */
static void print_look(const struct mod_model *m, cJSON *o)
{
	int idle, touch;
	look_defaults(m, &idle, &touch);
	cJSON *lo = cJSON_AddObjectToObject(o, "look");
	if (idle >= 0)
		cJSON_AddStringToObject(lo, "idle", m->anim_names[idle]);
	else
		cJSON_AddNullToObject(lo, "idle");
	if (touch >= 0)
		cJSON_AddStringToObject(lo, "touch", m->anim_names[touch]);
	else
		cJSON_AddNullToObject(lo, "touch");
	if (!m->nanims) {
		printf("as a look: it stands still, and a step runs its function at once (the file has no animation)\n");
		return;
	}
	if (idle >= 0)
		printf("as a look: idle plays %s, round and round\n", m->anim_names[idle]);
	else
		printf("as a look: no animation named idle: it stands still unless rq.dungeon.look's motions names one\n");
	if (touch >= 0)
		printf("as a look: touch plays %s once when the party steps on it, before its function\n",
		       m->anim_names[touch]);
	else
		printf("as a look: no animation named touch: a step runs its function at once unless rq.dungeon.look's "
		       "motions names one\n");
}

/* "as the figure: ..." lines: what the party's figure of the file plays on a quest's map when
 * rq.dungeon.figure names no motions, or what is missing (RQ MOD needs an idle and a walk). True when
 * both have one. */
static bool print_figure(const struct mod_model *m, cJSON *o)
{
	int pick[2];
	figure_defaults(m, &pick[0], &pick[1]);
	static const char *const keys[2] = { "idle", "walk" }, *const game[2] = { "taiki", "aruki" };
	const char *const how[2] = { "while it stands", "while it walks" };
	const int others[2] = { m->others[MOMENT_IDLE], m->walk_others };
	cJSON *fo = cJSON_AddObjectToObject(o, "figure");
	bool ready = true;
	for (int k = 0; k < 2; k++) {
		if (pick[k] >= 0) {
			cJSON_AddStringToObject(fo, keys[k], m->anim_names[pick[k]]);
			printf("as the figure: %s plays %s, round and round %s%s\n", keys[k], m->anim_names[pick[k]], how[k],
			       others[k] ? " (more animations end in its name; the first is taken)" : "");
		} else {
			ready = false;
			cJSON_AddNullToObject(fo, keys[k]);
			printf("as the figure: no animation for %s: name one %s (or ending in _%s), or give one in "
			       "rq.dungeon.figure's motions\n", keys[k], game[k], game[k]);
		}
	}
	cJSON_AddBoolToObject(fo, "ready", ready);
	return ready;
}

/* A number of a JSON object, 0 when it has none. */
static int json_int(const cJSON *o, const char *key)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
	return cJSON_IsNumber(v) ? v->valueint : 0;
}

/* "as a room: ..." lines: the walk mesh as RQ MOD takes it, the floor, the markers, the line's start. */
static void print_room(const struct mod_model *m, cJSON *o)
{
	cJSON *r = cJSON_AddObjectToObject(o, "room");
	cJSON_AddNumberToObject(r, "walk_triangles", m->walk_triangles);
	cJSON_AddNumberToObject(r, "walk_points", m->walk_points);
	cJSON_AddNumberToObject(r, "welded", m->walk_joined);
	cJSON_AddNumberToObject(r, "no_area", m->walk_dropped);
	cJSON_AddNumberToObject(r, "floor", m->floor);
	cJSON_AddNumberToObject(r, "reached", m->reached);
	printf("as a room: its walk mesh, %d %s on %d %s (%d %s welded into others, %d %s of no area left out)\n",
	       m->walk_triangles, m->walk_triangles == 1 ? "triangle" : "triangles", m->walk_points,
	       m->walk_points == 1 ? "point" : "points", m->walk_joined, m->walk_joined == 1 ? "point" : "points",
	       m->walk_dropped, m->walk_dropped == 1 ? "triangle" : "triangles");
	printf("as a room: %d floor %s (the cells whose centre is over the walk mesh), %d of them reached from the %s\n",
	       m->floor, m->floor == 1 ? "cell" : "cells", m->reached, m->start_given ? "line's start" : "start");
	const struct rq_glb_marks *f = rq_glb_room_marks(m->glb);
	cJSON *marks = cJSON_AddObjectToObject(r, "markers");
	if (f->has_start) {
		cJSON *st = cJSON_AddObjectToObject(marks, "start");
		cJSON_AddNumberToObject(st, "x", f->start.x);
		cJSON_AddNumberToObject(st, "z", f->start.z);
		char facing[2] = { f->facing, 0 };
		cJSON_AddStringToObject(st, "facing", facing);
		cJSON_AddStringToObject(st, "name", f->start.name);
		printf("as a room: the start on %d,%d facing %c (the empty \"%s\")\n", f->start.x, f->start.z, f->facing,
		       f->start.name);
	} else {
		cJSON_AddNullToObject(marks, "start");
		printf("as a room: no start in the file\n");
	}
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
	cJSON *ex = cJSON_AddObjectToObject(marks, "exits");
	int nexits = 0;
	for (int s = 0; s < 4; s++) {
		if (!f->has_exit[s])
			continue;
		nexits++;
		char side[2] = { sides[s], 0 };
		cJSON *e = cJSON_AddObjectToObject(ex, side);
		cJSON_AddNumberToObject(e, "x", f->exits[s].x);
		cJSON_AddNumberToObject(e, "z", f->exits[s].z);
		cJSON_AddStringToObject(e, "name", f->exits[s].name);
		printf("as a room: the exit %c on %d,%d (the empty \"%s\"), the party arriving by it on %d,%d\n", sides[s],
		       f->exits[s].x, f->exits[s].z, f->exits[s].name, f->exits[s].x + dx[s], f->exits[s].z + dz[s]);
	}
	if (!nexits)
		printf("as a room: no exits in the file\n");
	const struct { const char *key, *one, *many; int n; const struct rq_glb_mark *list; } kinds[2] = {
		{ "spots", "spot", "spots", f->nspots, f->spots },
		{ "wide", "wide spot", "wide spots", f->nwide, f->wide },
	};
	for (int k = 0; k < 2; k++) {
		cJSON *arr = cJSON_AddArrayToObject(marks, kinds[k].key);
		char text[4000];
		size_t len = (size_t)snprintf(text, sizeof text, "as a room: %d %s", kinds[k].n,
		                              kinds[k].n == 1 ? kinds[k].one : kinds[k].many);
		for (int i = 0; i < kinds[k].n; i++) {
			const struct rq_glb_mark *mk = &kinds[k].list[i];
			cJSON *c = cJSON_CreateObject();
			cJSON_AddNumberToObject(c, "x", mk->x);
			cJSON_AddNumberToObject(c, "z", mk->z);
			cJSON_AddStringToObject(c, "name", mk->name);
			cJSON_AddItemToArray(arr, c);
			if (len < sizeof text)
				len += (size_t)snprintf(text + len, sizeof text - len, "%s %d on %d,%d (%s)", i ? "," : ":", i + 1, mk->x,
				                        mk->z, mk->name);
		}
		printf("%s\n", text);
	}
	if (m->start_given) {
		cJSON *g = cJSON_AddObjectToObject(r, "line_start");
		cJSON_AddNumberToObject(g, "x", m->start_x);
		cJSON_AddNumberToObject(g, "z", m->start_z);
		cJSON_AddNumberToObject(g, "errors", m->given_errors);
		printf("as a room: the Lua line gives the start %d,%d facing S, the floor cell nearest the middle of the floor: "
		       "%s\n", m->start_x, m->start_z, m->given_errors ? "RQ MOD still refuses the call with it" :
		       "RQ MOD takes the call with it");
	}
	char line[1600];
	mod_model_room_line(m, line, sizeof line);
	cJSON_AddStringToObject(r, "lua", line);
	printf("as a room: %s\n", line);
}

int run_check_model(const char *dir, const char *file, const char *out_path, const char *moves_for, bool room)
{
	struct mod_model m;
	char why[1200];
	if (moves_for) {
		/* the game model's skeleton is in the game's files */
		static struct rb3d_list l;
		if (!dir) {
			fprintf(stderr, APP_EXE ": --animations-for takes the game (--game DIR): the model's bones are in its files\n");
			return 1;
		}
		if (!game_open(dir)) {
			fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
			return 1;
		}
		if (!G.h.red || !rb3d_list_read(G.h.red, G.dir, NULL, 0, &l)) {
			fprintf(stderr, APP_EXE ": %s has no 3D models\n", G.title);
			return 1;
		}
		int k = game_model(&l, moves_for);
		if (k < 0) {
			fprintf(stderr, APP_EXE ": %s has no 3D model %s (a folder, Kind/folder, or a monster's model number)\n",
			        G.title, moves_for);
			return 1;
		}
		if (!mod_model_open_moves(file, G.h.red, &l.m[k], &m, why, sizeof why)) {
			fprintf(stderr, APP_EXE ": %s\n", why);
			return 1;
		}
	} else if (!(room ? mod_model_open_room(file, &m, why, sizeof why) : mod_model_open(file, &m, why, sizeof why))) {
		fprintf(stderr, APP_EXE ": %s\n", why);
		return 1;
	}
	cJSON *root = cJSON_CreateObject();
	cJSON_AddNumberToObject(root, "format", 1);
	cJSON_AddStringToObject(root, "browser", BROWSER_VERSION);
	cJSON_AddStringToObject(root, "file", m.name);
	cJSON_AddNumberToObject(root, "bytes", (double)m.bytes);
	cJSON_AddStringToObject(root, "read_as", room ? "room" : m.game_folder ? "animations" : "model");
	cJSON *probs = cJSON_AddArrayToObject(root, "problems");
	for (int i = 0; i < m.nproblems; i++) {
		printf("%s: %s\n", m.problems[i].error ? "error" : "note", m.problems[i].text);
		cJSON *p = cJSON_CreateObject();
		cJSON_AddBoolToObject(p, "error", m.problems[i].error);
		cJSON_AddStringToObject(p, "text", m.problems[i].text);
		cJSON_AddItemToArray(probs, p);
	}
	int errors = m.nerrors, notes = m.nproblems - m.nerrors;
	if (m.glb) {
		cJSON *facts = cJSON_AddObjectToObject(root, "model");
		cJSON_AddNumberToObject(facts, "bones", m.bones);
		cJSON_AddBoolToObject(facts, "skinned", m.skinned);
		cJSON_AddNumberToObject(facts, "meshes", m.meshes);
		cJSON_AddNumberToObject(facts, "triangles", m.triangles);
		cJSON_AddNumberToObject(facts, "materials", m.materials);
		cJSON_AddNumberToObject(facts, "pictures", m.pictures);
		cJSON_AddBoolToObject(facts, "walk_mesh", m.walk_mesh);
		cJSON *size = cJSON_AddArrayToObject(facts, "size");
		for (int k = 0; k < 3; k++)
			cJSON_AddItemToArray(size, cJSON_CreateNumber(m.size[k]));
		cJSON *anims = cJSON_AddArrayToObject(facts, "animations");
		for (int i = 0; i < m.nanims; i++) {
			cJSON *a = cJSON_CreateObject();
			cJSON_AddStringToObject(a, "name", m.anim_names[i]);
			cJSON_AddNumberToObject(a, "frames", m.anim_frames[i]);
			cJSON_AddItemToArray(anims, a);
		}
		if (m.game_folder) {
			cJSON *af = cJSON_AddObjectToObject(root, "animations_for");
			cJSON_AddStringToObject(af, "model", m.game_folder);
			cJSON_AddNumberToObject(af, "bones", m.bones);
			cJSON_AddNumberToObject(af, "moved", m.moved);
			print_moves_facts(&m);
			print_moves_monster(&m, root);
		} else if (room) {
			print_facts(&m);
			print_room(&m, root);
		} else {
			print_facts(&m);
			print_monster(&m, root);
			print_look(&m, root);
			print_figure(&m, root);
			/* a room's file read as a model: its walk mesh is drawn (unless named collision) */
			struct mod_model rm;
			char rwhy[600];
			if (mod_model_open_room(file, &rm, rwhy, sizeof rwhy)) {
				if (!rm.no_walk)
					printf("as a room: it has a walk mesh: --room reads it as rq.dungeon.room reads a room's file\n");
				mod_model_free(&rm);
			}
		}
		cJSON *dj = cJSON_AddObjectToObject(root, "drawn");
		if (!dir) {
			cJSON_AddStringToObject(dj, "skipped", "no game folder");
			printf("not drawn: no game folder (give it with --game DIR)\n");
		} else {
			char err[1200] = "", skipped[1200] = "";
			if (!check_drawing(dir, &m, dj, err, sizeof err, skipped, sizeof skipped)) {
				/* the reader took a file the engine cannot draw: RQ MOD's fault, said as an error */
				char text[1400];
				snprintf(text, sizeof text, "the 3D view could not draw what RQ MOD's reader took: %s", err);
				printf("error: %s\n", text);
				cJSON *p = cJSON_CreateObject();
				cJSON_AddBoolToObject(p, "error", true);
				cJSON_AddStringToObject(p, "text", text);
				cJSON_AddItemToArray(probs, p);
				cJSON_AddStringToObject(dj, "error", err);
				errors++;
			} else if (skipped[0]) {
				cJSON_AddStringToObject(dj, "skipped", skipped);
				printf("not drawn: %s\n", skipped);
			} else {
				const cJSON *fr = cJSON_GetObjectItemCaseSensitive(dj, "frames_drawn");
				int frames = cJSON_IsNumber(fr) ? fr->valueint : 0;
				const char *fight = cJSON_GetObjectItemCaseSensitive(dj, "fight_background") ?
				                    ", then in a fight with its shadow" : "";
				const cJSON *fig = cJSON_GetObjectItemCaseSensitive(dj, "figure");
				if (m.room)
					printf("drawn: from above with its cells and markers (the mouse names %d of its %d floor cells "
					       "back)%s%s%s%s\n", json_int(dj, "cells_picked"), json_int(dj, "cells_shown"),
					       cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(dj, "map_camera")) ?
					       ", then by the map's camera at its start" : " (no start on the floor for the map's camera)",
					       cJSON_IsString(fig) ? " with Rance's figure there (" : "",
					       cJSON_IsString(fig) ? fig->valuestring : "", cJSON_IsString(fig) ? ")" : "");
				else if (m.nanims)
					printf("drawn: %d frames, every frame of its %d %s%s\n", frames, m.nanims,
					       m.nanims == 1 ? "animation" : "animations", fight);
				else
					printf("drawn: at rest%s\n", fight);
			}
		}
	}
	cJSON_AddNumberToObject(root, "errors", errors);
	cJSON_AddNumberToObject(root, "notes", notes);
	cJSON_AddBoolToObject(root, "taken", errors == 0);
	const char *as = room ? " as a room" : "";
	if (errors)
		printf("%s: RQ MOD refuses it%s: %d %s, %d %s\n", m.name, as, errors, errors == 1 ? "error" : "errors", notes,
		       notes == 1 ? "note" : "notes");
	else if (notes)
		printf("%s: RQ MOD takes it%s, with %d %s\n", m.name, as, notes, notes == 1 ? "note" : "notes");
	else
		printf("%s: RQ MOD takes it%s\n", m.name, as);
	int code = errors ? 3 : 0;
	if (out_path) {
		char *text = cJSON_Print(root);
		if (!text || !save_bytes(out_path, (const uint8_t *)text, strlen(text))) {
			fprintf(stderr, APP_EXE ": could not write %s\n", out_path);
			code = 1;
		}
		free(text);
	}
	cJSON_Delete(root);
	mod_model_free(&m);
	fflush(stdout);
	return code;
}

#endif /* RB_3D */

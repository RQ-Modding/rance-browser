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
#include <math.h>
#include <stdarg.h>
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

static bool name_ends(const char *path, const char *end)
{
	size_t a = strlen(path), b = strlen(end);
	return a >= b && !strcasecmp(path + a - b, end);
}

/* Whether the file's text is JSON: its first byte past blanks a {. */
static bool json_text(const char *path)
{
	FILE *f = file_open_utf8(path, "rb");
	if (!f)
		return false;
	int c;
	do
		c = fgetc(f);
	while (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0xEF || c == 0xBB || c == 0xBF);
	fclose(f);
	return c == '{';
}

/* The whole file (UTF-8 path) with a 0 after it, when it holds at most max bytes; NULL else. */
static char *read_whole(const char *path, size_t max, size_t *size)
{
	FILE *f = file_open_utf8(path, "rb");
	if (!f)
		return NULL;
	char *data = NULL;
	long long len = -1;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len >= 0 && (unsigned long long)len <= max && !_fseeki64(f, 0, SEEK_SET)) {
		data = xmalloc((size_t)len + 1);
		if (fread(data, 1, (size_t)len, f) != (size_t)len) {
			free(data);
			data = NULL;
		} else {
			data[len] = 0;
			*size = (size_t)len;
		}
	}
	fclose(f);
	return data;
}

bool mod_model_is_layout(const char *path)
{
	if (name_ends(path, ".json"))
		return true;
	if (name_ends(path, ".glb") || name_ends(path, ".gltf") || !json_text(path))
		return false;
	size_t size = 0;
	char *text = read_whole(path, 1024 * 1024, &size);
	if (!text)
		return false;
	cJSON *j = cJSON_Parse(text);
	bool yes = cJSON_IsObject(j) && cJSON_GetObjectItemCaseSensitive(j, "skin") &&
	           cJSON_GetObjectItemCaseSensitive(j, "cells") && !cJSON_GetObjectItemCaseSensitive(j, "asset");
	cJSON_Delete(j);
	free(text);
	return yes;
}

#ifndef RB_3D

bool mod_model_open(const char *path, struct mod_model *out, char *why, size_t n)
{
	(void)path;
	memset(out, 0, sizeof *out);
	snprintf(why, n, "this build has no 3D view");
	return false;
}

bool mod_model_open_layout(const char *path, struct mod_model *out, char *why, size_t n)
{
	return mod_model_open(path, out, why, n);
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

int run_check_model(const char *dir, const char *file, const char *out_path, const char *moves_for, int room,
                    const char *export_room)
{
	(void)dir;
	(void)file;
	(void)out_path;
	(void)moves_for;
	(void)room;
	(void)export_room;
	fprintf(stderr, APP_EXE ": --check-model: this build has no 3D view\n");
	return 1;
}

#else

#include <SDL.h>

#include "rb3d.h"
#include "rq_glb.h"
#include "rq_layout.h"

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

static void take_info(struct mod_model *out);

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
	out->json = json_text(path);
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
	take_info(out);
	if (room)
		read_room(out);
	return true;
}

/* What the file the reader took is: its counts, its animations, the one each moment plays. */
static void take_info(struct mod_model *out)
{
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

/* ---- a layout of cells ---- */

/* The builder's calls on the game open, its pictures kept (decoded at a room's first load, a copy at
 * each load after): a room built, and a view that loads it, keep a pointer to the calls, so they live
 * as long as the program. */
const struct rq_layout_game *mod_model_layout_game(void)
{
	static struct rq_layout_game game;
	static struct aar_archive *red;
	if (!G.h.red)
		return NULL;
	if (red != G.h.red) {
		rb3d_layout_game_kept(G.h.red, &game);
		red = G.h.red;
	}
	return &game;
}

/* The name a mod gives the layout in rq.dungeon.room's layout, from its folder: rooms/crypt.json. */
static void layout_name(const struct mod_model *m, char *out, size_t n)
{
	snprintf(out, n, "rooms/%s", m->name ? m->name : "layout.json");
}

/* Whether a JSON text is a skin file of a mod's own: an object with base and no cells. */
static bool skin_text(const char *text)
{
	cJSON *j = cJSON_Parse(text);
	bool yes = cJSON_IsObject(j) && cJSON_GetObjectItemCaseSensitive(j, "base") &&
	           !cJSON_GetObjectItemCaseSensitive(j, "cells");
	cJSON_Delete(j);
	return yes;
}

/* Text appended to a growing buffer. */
struct text {
	char *s;
	size_t n, cap;
};

static void put(struct text *t, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	char buf[600];
	int k = vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	if (k < 0)
		return;
	if (t->n + (size_t)k + 1 > t->cap) {
		t->cap = (t->n + (size_t)k + 1) * 2;
		t->s = xrealloc(t->s, t->cap);
	}
	memcpy(t->s + t->n, buf, (size_t)k + 1);
	t->n += (size_t)k;
}

/* The room of samples a skin file opened alone is drawn in: a hall 16 cells across, each floor tile of
 * the skin but the first (the hall's floor) in a block of 2 by 2 (five a row), each wall prop against
 * the north wall (the south wall past eight), each standing prop on the floor, each prop of the top in
 * the rock behind the north wall, the start facing north. The skin's stairs (a ramp's) and a wall's
 * prop wider than its cell (a corridor's end) are left out, counted in left. */
static char *skin_sample(const struct rq_layout *sk, const char *skin, int *left)
{
	static const char CH[] = "abcdefghijklmnopqrstuvwxyz0123456789";
	const int W = 16;
	int tiles[64], nt = 0;
	struct rq_layout_tile_info ti;
	struct rq_layout_prop_info pi;
	*left = 0;
	for (int k = 1; rq_layout_own_floor(sk, k, &ti); k++) {
		if (strcmp(ti.pattern, "stairs") && nt < (int)sizeof CH - 1)
			tiles[nt++] = k;
		else
			(*left)++;
	}
	int groups = (nt + 4) / 5;
	/* the rows from north to south: two of rock, the wall props' row and one, each group's two rows
	 * of blocks and one, the standing props' row, the start's, the south wall props' row, rock */
	int rows = 2 + 2 + 3 * groups + 3 + 1;
	int x0 = 25 - (W + 2) / 2, z0 = 25 + rows / 2;
	int north = z0 - 2, stand = z0 - 4 - 3 * groups, start = stand - 1, south = start - 1;
	struct text t = { 0 };
	put(&t, "{\n  \"skin\": \"%s\",\n  \"at\": [%d, %d],\n  \"cells\": [\n", skin, x0, z0);
	for (int r = 0; r < rows; r++) {
		char row[64];
		int z = z0 - r;
		if (r < 2 || r == rows - 1) {
			memset(row, '#', (size_t)W + 2);
		} else {
			row[0] = row[W + 1] = '#';
			memset(row + 1, '.', (size_t)W);
			int g = (r - 4) / 3;
			if (r >= 4 && r < 4 + 3 * groups && (r - 4) % 3 < 2) {
				for (int b = 0; b < 5 && g * 5 + b < nt; b++)
					row[2 + 3 * b] = row[3 + 3 * b] = CH[g * 5 + b];
			}
			(void)z;
		}
		row[W + 2] = 0;
		put(&t, "    \"%s\"%s\n", row, r < rows - 1 ? "," : "");
	}
	put(&t, "  ],\n  \"tiles\": {");
	for (int i = 0; i < nt; i++) {
		rq_layout_own_floor(sk, tiles[i], &ti);
		put(&t, "%s \"%c\": \"%s\"", i ? "," : "", CH[i], ti.name);
	}
	put(&t, " },\n  \"props\": [");
	int nwall = 0, nstand = 0, ntop = 0, np = 0;
	for (int k = 0; rq_layout_own_prop(sk, k, &pi); k++) {
		int x, z;
		const char *face = NULL;
		if (pi.free && pi.top) {
			if (ntop >= 5) {
				(*left)++;
				continue;
			}
			x = x0 + 2 + 3 * ntop++;
			z = z0;
		} else if (pi.free) {
			if (nstand >= 8) {
				(*left)++;
				continue;
			}
			x = x0 + 1 + 2 * nstand++;
			z = stand;
		} else {
			if ((pi.mesh && pi.width > 4.5f) || nwall >= 16) {
				(*left)++;
				continue;
			}
			x = x0 + 1 + 2 * (nwall % 8);
			z = nwall < 8 ? north : south;
			face = nwall < 8 ? "N" : "S";
			nwall++;
		}
		put(&t, "%s\n    { \"kind\": \"%s\", \"at\": [%d, %d]", np++ ? "," : "", pi.name, x, z);
		if (face)
			put(&t, ", \"face\": \"%s\"", face);
		put(&t, " }");
	}
	put(&t, "%s],\n  \"start\": [%d, %d, \"N\"]\n}\n", np ? "\n  " : "", x0 + 1 + W / 2, start);
	return t.s;
}

bool mod_model_open_layout(const char *path, struct mod_model *out, char *why, size_t n)
{
	memset(out, 0, sizeof *out);
	for (int k = 0; k < MOMENT_COUNT; k++)
		out->moment[k] = -1;
	out->walk = -1;
	out->room = out->layout = true;
	if (!G.h.red) {
		snprintf(why, n, "%s: a layout is built from the game's files (its skin's pictures and props): open it with "
		         "Rance Quest Magnum's folder", path);
		return false;
	}
	out->stamp = win_file_stamp(path);
	if (!out->stamp) {
		snprintf(why, n, "%s: no such file", path);
		return false;
	}
	FILE *f = file_open_utf8(path, "rb");
	long long len = -1;
	if (f && !_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (f)
		fclose(f);
	if (len < 0) {
		snprintf(why, n, "%s: the file does not read", path);
		return false;
	}
	out->path = xstrdup(path);
	out->json = true;
	const char *s0 = strrchr(path, '/'), *s1 = strrchr(path, '\\');
	const char *slash = s0 > s1 ? s0 : s1;
	out->name = xstrdup(slash ? slash + 1 : path);
	const char *dot = strrchr(out->name, '.');
	out->stem = xstrdup(out->name);
	if (dot && dot != out->name)
		out->stem[dot - out->name] = 0;
	out->bytes = (size_t)len;
	if (len > (long long)RQ_GLB_MAX_FILE) {
		/* RQ MOD reads no more of a mod's file */
		char text[200];
		snprintf(text, sizeof text, "the file is %.1f MB: the most is %u MB", (double)len / 1048576.0,
		         RQ_GLB_MAX_FILE / 1048576u);
		add_problem(out, true, text);
		return true;
	}
	size_t size = 0;
	char *data = read_whole(path, RQ_GLB_MAX_FILE, &size);
	if (!data) {
		mod_model_free(out);
		snprintf(why, n, "%s: the file does not read", path);
		return false;
	}
	/* the mod's folder, for a skin file of the mod's own the layout names */
	char rel[700];
	if (rb3d_mod_folder_of(path, out->mod_dir, sizeof out->mod_dir, out->rel, sizeof out->rel)) {
		snprintf(rel, sizeof rel, "%s", out->rel);
	} else {
		out->mod_dir[0] = 0;
		layout_name(out, rel, sizeof rel);
	}
	rb3d_layout_mod_folder(out->mod_dir);
	if (skin_text(data)) {
		/* a skin file opened alone: read as a layout naming it reads it, then a room of samples in it */
		free(data);
		out->skin = true;
		if (!out->mod_dir[0])
			snprintf(rel, sizeof rel, "skins/%s", out->name);
		struct rq_glb_report rep = { 0 };
		out->skin_file = rq_layout_read_skin(rel, mod_model_layout_game(), &rep);
		if (!out->skin_file) {
			for (int i = 0; i < rep.nproblems; i++)
				add_problem(out, rep.problems[i].error, rep.problems[i].text);
			rq_glb_report_free(&rep);
			rb3d_layout_mod_folder(NULL);
			return true;
		}
		rq_glb_report_free(&rep);   /* its notes come again with the room of samples */
		out->sample = skin_sample(out->skin_file, rel, &out->sample_left);
		data = xstrdup(out->sample);
		size = strlen(data);
	}
	out->built = xcalloc(1, sizeof *out->built);
	rb3d_layout_check_with(G.h.red, mod_model_layout_game(), data, size, rel, out->built);
	rb3d_layout_mod_folder(NULL);
	free(data);
	for (int i = 0; i < out->built->nproblems; i++) {
		if (out->skin && !strcmp(out->built->problems[i].what, "rooms with no exit"))
			continue;   /* the room of samples has none: no fault of the skin's */
		add_problem(out, out->built->problems[i].error, out->built->problems[i].text);
	}
	out->glb = out->built->glb;
	if (!out->glb)
		return true;
	take_info(out);
	struct rq_glb_info info;
	rq_glb_info(out->glb, &info);
	out->walk_triangles = info.walk_triangles;
	out->walk_points = info.walk_points;
	out->walk_joined = info.walk_joined;
	out->walk_dropped = info.walk_dropped;
	const int N = ROOM_CELLS;
	out->cells = xmalloc(N * N);
	out->heights = xmalloc(N * N * sizeof *out->heights);
	rq_glb_room_cells(out->glb, rq_layout_marks(out->built->layout), out->cells, out->heights);
	for (int i = 0; i < N * N; i++) {
		out->floor += out->cells[i] != RQ_GLB_CELL_OFF;
		out->reached += out->cells[i] == RQ_GLB_CELL_REACHED;
	}
	return true;
}

/* Whether the file is in a folder named rooms (any case), where a mod keeps its rooms. */
/* Whether the file is in a folder of that name (any case). */
static bool in_folder(const char *path, const char *name)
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
	size_t len = strlen(name);
	return (size_t)(end - start) == len && !strncasecmp(start, name, len);
}

/* ---- a fight background ---- */

bool mod_model_open_background(const char *path, struct mod_model *out, char *why, size_t n)
{
	if (!open_model(path, NULL, NULL, false, out, why, n))
		return false;
	out->background = true;
	if (!out->glb)
		return true;
	struct rq_glb_report rep = { 0 };
	int errors = rq_glb_background_check(out->glb, &rep, out->place_floor);
	for (int i = 0; i < rep.nproblems; i++)
		add_problem(out, rep.problems[i].error, rep.problems[i].text);
	rq_glb_report_free(&rep);
	if (errors) {
		/* RQ MOD's call refuses it: nothing of it is drawn */
		rq_glb_free(out->glb);
		out->glb = NULL;
	}
	return true;
}

bool mod_model_open_auto(const char *path, int room, struct mod_model *out, char *why, size_t n)
{
	if (room == 3)
		return mod_model_open_background(path, out, why, n);
	if (room == 2 || (room < 0 && mod_model_is_layout(path)))
		return mod_model_open_layout(path, out, why, n);
	if (room == 0)
		return mod_model_open(path, out, why, n);
	if (room < 0 && in_folder(path, "backgrounds"))
		return mod_model_open_background(path, out, why, n);
	if (room == 1 || in_folder(path, "rooms"))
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
	if (m->layout) {
		if (!m->built || !m->built->layout || !m->glb)
			return false;
		*out = *rq_layout_marks(m->built->layout);
		return true;
	}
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
	if (m->built) {
		/* the builder's result owns the room it built */
		m->glb = NULL;
		rb3d_layout_result_free(m->built);
		free(m->built);
	}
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
	rq_layout_free(m->skin_file);
	free(m->sample);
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

/* Three numbers as a mod would write them, into a, b and c. */
static void three(const float *v, char a[40], char b[40], char c[40])
{
	num_text(v[0], a, 40);
	num_text(v[1], b, 40);
	num_text(v[2], c, 40);
}

void mod_model_background_line(const struct mod_model *m, const struct rb3d_fight_look *look, bool light,
                               bool ambient, char *out, size_t n)
{
	char id[128], file[700], extra[1600] = "", part[400], a[40], b[40], c[40], d[40], e[40], f[40];
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	size_t len = 0;
#define ADD(...) do { snprintf(part, sizeof part, __VA_ARGS__); \
                      len += snprintf(extra + len, len < sizeof extra ? sizeof extra - len : 0, "%s", part); } while (0)
	if (look && light) {
		three(look->dir, a, b, c);
		three(look->sun, d, e, f);
		ADD(LUA_BG_LIGHT, a, b, c, d, e, f);
	}
	if (look && ambient) {
		three(look->ambient, a, b, c);
		ADD(LUA_BG_AMBIENT, a, b, c);
	}
	if (look && look->fog) {
		num_text(look->fog_near, a, sizeof a);
		num_text(look->fog_far, b, sizeof b);
		three(look->fog_color, c, d, e);
		ADD(LUA_BG_FOG, a, b, c, d, e);
	}
	if (look && look->color_mode != RB3D_COLOR_NONE) {
		char mode[200] = "", alpha[40] = "";
		if (look->color_mode == RB3D_COLOR_NORMAL)
			snprintf(alpha, sizeof alpha, LUA_BG_ALPHA, look->alpha);
		if (look->color_mode != RB3D_COLOR_MULTIPLY)
			snprintf(mode, sizeof mode, LUA_BG_MODE, look->color_mode == RB3D_COLOR_ADD ? "add" : "normal", alpha);
		ADD(LUA_BG_COLOR, look->color[0], look->color[1], look->color[2], mode);
	}
#undef ADD
	snprintf(out, n, LUA_BATTLE_BACKGROUND, id, file, extra);
}

void mod_model_fight_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128];
	mod_model_id(m, id, sizeof id);
	snprintf(out, n, LUA_BATTLE_ON_BG, id);
}

void mod_model_room_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], file[700], extra[200] = "";
	mod_model_id(m, id, sizeof id);
	lua_text(m->name, file, sizeof file);
	if (m->layout) {
		snprintf(out, n, LUA_DUNGEON_LAYOUT, id, file);
		return;
	}
	if (m->start_given)
		snprintf(extra, sizeof extra, LUA_ROOM_START, m->start_x, m->start_z, 'S');
	snprintf(out, n, LUA_DUNGEON_ROOM, id, file, extra);
}

void mod_model_area_line(const struct mod_model *m, char *out, size_t n)
{
	char id[128], exits[8] = "", extra[64] = "", area[400];
	mod_model_id(m, id, sizeof id);
	struct rq_glb_marks marks;
	const struct rq_glb_marks *f = mod_model_room_marks(m, &marks) ? &marks : NULL;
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
	rb3d_view_room_show(v, m->glb, &marks, NULL, false, NULL, 0);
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
		char ferr[700];
		if (!rb3d_view_room_show(v, m->glb, &marks, l, true, ferr, sizeof ferr)) {
			snprintf(err, n, "%s did not stand on the room", ferr);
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

/* A fight background drawn as the 3D tab draws it: by the fight's camera with its five places marked,
 * then with the Cockroach (the model table's 100122) on each place. */
static bool draw_background(struct rb3d_view *v, const struct mod_model *m, const struct rb3d_list *l, cJSON *o,
                            char *err, size_t n)
{
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_BG);
	rb3d_view_set_places(v, m->place_floor);
	if (!rb3d_view_crowd(v, NULL, 1, NULL, false, 0, NULL, NULL, err, n) || !rb3d_view_draw(v, 0, &d, err, n))
		return false;
	cJSON_AddBoolToObject(o, "fight_camera", true);
	const struct rb3d_entry *e = l ? rb3d_list_entry(l, 100122) : NULL;
	int k = e && e->poly ? rb3d_list_find(l, RB3D_CHARA, e->poly) : -1;
	if (k < 0)
		return true;
	float off[3] = { e->x, e->y, e->z };
	if (!rb3d_view_crowd(v, l->m[k].path, e->scale, off, e->make_shadow, e->shadow_bone_radius, NULL, NULL, err, n) ||
	    !rb3d_view_draw(v, 0, &d, err, n))
		return false;
	cJSON_AddStringToObject(o, "monsters", l->m[k].folder);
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

/* A layout's room and its export for Blender read back (back), drawn from above by one camera with
 * their light, nothing over them: the pixels that differ go into o. False with err when one does not
 * load or draw. The view is left with the export. */
static bool compare_export(struct rb3d_view *v, const struct mod_model *m, const struct mod_model *back, cJSON *o,
                           char *err, size_t n)
{
	if (!rb3d_view_resize(v, 384, 384, err, n))
		return false;
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_MAP);
	d.yaw = 0;
	d.pitch = -90;
	d.back = RB3D_BACK_BLACK;
	uint8_t *px[2] = { NULL, NULL };
	int w[2] = { 0, 0 }, h[2] = { 0, 0 };
	const struct mod_model *two[2] = { m, back };
	bool ok = true;
	for (int k = 0; k < 2 && ok; k++) {
		rb3d_set_mod_model(MOD_ROOM_PATH, two[k]->glb);
		ok = rb3d_view_load(v, MOD_ROOM_PATH, err, n) && rb3d_view_draw(v, 0, &d, err, n) &&
		     (px[k] = rb3d_view_rgba(v, &w[k], &h[k])) != NULL;
		if (ok && !px[k])
			snprintf(err, n, "the view's picture could not be read");
	}
	if (ok && (w[0] != w[1] || h[0] != h[1])) {
		snprintf(err, n, "the two drawings are of different sizes");
		ok = false;
	}
	if (ok) {
		long differ = 0, drawn = 0;
		int most = 0;
		double sum = 0;
		for (long i = 0; i < (long)w[0] * h[0]; i++) {
			const uint8_t *a = px[0] + i * 4, *b = px[1] + i * 4;
			int dmax = 0;
			for (int c = 0; c < 3; c++) {
				int dd = abs((int)a[c] - (int)b[c]);
				dmax = dd > dmax ? dd : dmax;
				sum += dd;
			}
			drawn += a[0] || a[1] || a[2];
			differ += dmax > 8;
			most = dmax > most ? dmax : most;
		}
		cJSON *c = cJSON_AddObjectToObject(o, "drawn");
		cJSON_AddNumberToObject(c, "pixels", (double)w[0] * h[0]);
		cJSON_AddNumberToObject(c, "lit", (double)drawn);
		cJSON_AddNumberToObject(c, "differ", (double)differ);
		cJSON_AddNumberToObject(c, "largest", most);
		cJSON_AddNumberToObject(c, "mean", sum / (3.0 * w[0] * h[0]));
	}
	free(px[0]);
	free(px[1]);
	return ok;
}

/* The drawing, with the game's archive (opened here unless an animations file's or a layout's check
 * opened it): false with what failed in err (a fault of the reader, which took a file the engine
 * cannot draw), or with why the view could not run in skipped. An animations file is drawn on its game
 * model, as RQ MOD loads the model with it; a layout's export read back (back, may be NULL) is drawn
 * beside the layout's room into eo. */
static bool check_drawing(const char *dir, struct mod_model *m, const struct mod_model *back, cJSON *o, cJSON *eo,
                          char *err, size_t n, char *skipped, size_t sn)
{
	if (!m->game_path && !m->layout && !game_open(dir)) {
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
			snprintf(path, sizeof path, "%s", m->background ? MOD_BG_PATH : m->room ? MOD_ROOM_PATH : MOD_MODEL_PATH);
			rb3d_set_mod_model(path, m->glb);
		}
		uint64_t t0 = SDL_GetTicks64();
		ok = rb3d_view_load(v, path, err, n);
		if (ok) {
			cJSON_AddNumberToObject(o, "load_ms", (double)(SDL_GetTicks64() - t0));
			ok = m->background ? draw_background(v, m, l.n ? &l : NULL, o, err, n)
			   : m->room ? draw_room(v, m, l.n ? &l : NULL, o, err, n) : draw_all(v, m, bg, o, err, n);
		}
		if (ok && back && back->glb && eo) {
			char eerr[700] = "";
			if (!compare_export(v, m, back, eo, eerr, sizeof eerr))
				cJSON_AddStringToObject(eo, "drawn_error", eerr);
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

/* "as a fight background: ..." lines: each place's floor and the Lua line. */
static void print_background(const struct mod_model *m, cJSON *o)
{
	static const char *const where[5] = { "front left", "back left", "middle", "back right", "front right" };
	cJSON *bo = cJSON_AddObjectToObject(o, "background");
	cJSON *places = cJSON_AddArrayToObject(bo, "places");
	int floors = 0;
	for (int i = 0; i < 5; i++) {
		cJSON *p = cJSON_CreateObject();
		cJSON_AddNumberToObject(p, "place", i + 1);
		cJSON_AddBoolToObject(p, "floor", m->place_floor[i]);
		cJSON_AddItemToArray(places, p);
		floors += m->place_floor[i];
		printf("as a fight background: place %d (%s, %.2f m east and %.0f m north of the middle place): %s\n", i + 1,
		       where[i], rq_glb_fight_places[i][0], 0.f - rq_glb_fight_places[i][1], m->place_floor[i] ? "on the floor"
		       : "no floor within 0.5 m of 0 m");
	}
	cJSON_AddNumberToObject(bo, "floors", floors);
	char line[2400];
	mod_model_background_line(m, NULL, false, false, line, sizeof line);
	cJSON_AddStringToObject(bo, "line", line);
	printf("as a fight background: %s\n", line);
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

/* The "walk" line of a monster's model (RQ MOD 2.89.0's rq.monster.model motions.walk): the walk a
 * figure made from the model plays on a quest's map, the file's "aruki" by default; none, its idle. */
static void print_model_walk(const struct mod_model *m, cJSON *mo, const char *as)
{
	if (m->walk >= 0) {
		cJSON_AddStringToObject(mo, "walk", m->anim_names[m->walk]);
		printf("%s: walk plays %s, as a figure made from it (rq.dungeon.figure's model)%s\n", as,
		       m->anim_names[m->walk], m->walk_others ? " (more animations end in its name; the first is taken)" : "");
	} else {
		cJSON_AddNullToObject(mo, "walk");
		printf("%s: no walk (aruki): a figure made from it walks with its idle\n", as);
	}
}

/* "as the monster's animations: ..." lines: what each moment of a fight plays when rq.monster.model
 * takes the file as a game model's animations without motions: the file's animation of the moment's
 * name, else the game model's own motion, and the walk a figure made from it plays. RQ MOD needs one
 * moment or the walk at least. */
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
	print_model_walk(m, mo, "as the monster's animations");
	if (m->walk >= 0)
		any++;
	cJSON_AddBoolToObject(mo, "ready", any > 0);
	if (!any)
		printf("as the monster's animations: no animation has a moment's name (taiki, kougeki, daikougeki, damage or "
		       "aruki, or ending in _ and one of them): rq.monster.model takes the file only with motions\n");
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
	print_model_walk(m, mo, "as a monster");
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

/* "as a layout: ..." lines: the skin and what the builder made of the cells. */
/* A skin file opened alone: its base, its picture, its floor tiles and props, its squares, as the
 * builder reads it, and the room of samples drawn in it. */
static void print_skin(const struct mod_model *m, cJSON *o)
{
	struct rq_layout_own own;
	struct rq_layout_skin sk;
	cJSON *sj = cJSON_AddObjectToObject(o, "skin");
	if (!m->skin_file || !rq_layout_own(m->skin_file, &own, &sk)) {
		cJSON_AddBoolToObject(sj, "read", false);
		printf("as a skin file: RQ MOD's builder refuses it\n");
		return;
	}
	cJSON_AddBoolToObject(sj, "read", true);
	cJSON_AddStringToObject(sj, "path", own.path);
	cJSON_AddStringToObject(sj, "base", rq_layout_skin_name(own.base));
	cJSON_AddStringToObject(sj, "picture", own.picture ? own.picture : "");
	cJSON_AddNumberToObject(sj, "columns", own.columns);
	cJSON_AddNumberToObject(sj, "rows", own.rows);
	cJSON_AddNumberToObject(sj, "square", own.square_px);
	printf("as a skin file: %s on the %s skin's rules (its walls %s), its picture %s (%d by %d squares of %d pixels)\n",
	       own.path, rq_layout_skin_name(own.base), sk.rough ? "rough" : "straight",
	       own.picture ? own.picture : "the base's, from the game's files", own.columns, own.rows, own.square_px);
	char line[1500];
	int n = 0, nf = 0;
	struct rq_layout_tile_info ti;
	cJSON *fj = cJSON_AddArrayToObject(sj, "floors");
	for (int k = 0; rq_layout_own_floor(m->skin_file, k, &ti); k++, nf++) {
		cJSON *t = cJSON_CreateObject();
		cJSON_AddStringToObject(t, "name", ti.name);
		cJSON_AddStringToObject(t, "pattern", ti.pattern);
		cJSON_AddItemToArray(fj, t);
		if (n < (int)sizeof line - 80)
			n += snprintf(line + n, sizeof line - n, "%s%s (%s)", k ? ", " : "", ti.name, ti.pattern);
	}
	printf("as a skin file: %d floor %s: %s\n", nf, nf == 1 ? "tile" : "tiles", line);
	struct rq_layout_prop_info pi;
	cJSON *pj = cJSON_AddArrayToObject(sj, "props");
	int np = 0;
	n = 0;
	line[0] = 0;
	for (int k = 0; rq_layout_own_prop(m->skin_file, k, &pi); k++, np++) {
		const char *how = !pi.free ? (pi.mesh ? "wall" : "wall tile") : pi.top ? "top" : "floor";
		cJSON *p = cJSON_CreateObject();
		cJSON_AddStringToObject(p, "name", pi.name);
		cJSON_AddStringToObject(p, "stands", how);
		if (pi.file) {
			cJSON_AddStringToObject(p, "model", pi.file);
			cJSON_AddStringToObject(p, "mesh", pi.node);
		}
		cJSON_AddBoolToObject(p, "light", pi.light);
		cJSON_AddBoolToObject(p, "scattered", pi.scattered);
		cJSON_AddItemToArray(pj, p);
		if (n < (int)sizeof line - 120)
			n += snprintf(line + n, sizeof line - n, "%s%s (%s, %s%s%s)", k ? ", " : "", pi.name, how,
			              pi.file ? pi.file : "the base's", pi.light ? ", lights" : "", pi.scattered ? ", scattered" : "");
	}
	printf("as a skin file: %d %s (%d of its own %s): %s\n", np, np == 1 ? "prop" : "props", own.own_props,
	       own.own_props == 1 ? "model's" : "models'", np ? line : "none");
	int nsq = rq_layout_squares(m->skin_file, NULL, 0);
	struct rq_layout_square *sq = xcalloc(nsq ? (size_t)nsq : 1, sizeof *sq);
	rq_layout_squares(m->skin_file, sq, nsq);
	cJSON *qj = cJSON_AddArrayToObject(sj, "squares");
	n = 0;
	for (int i = 0; i < nsq; i++) {
		cJSON *q = cJSON_CreateObject();
		cJSON_AddNumberToObject(q, "col", sq[i].col);
		cJSON_AddNumberToObject(q, "row", sq[i].row);
		cJSON_AddStringToObject(q, "what", sq[i].what);
		cJSON_AddItemToArray(qj, q);
		if (n < (int)sizeof line - 80)
			n += snprintf(line + n, sizeof line - n, "%s[%d, %d] %s", i ? ", " : "", sq[i].col, sq[i].row, sq[i].what);
	}
	free(sq);
	printf("as a skin file: the room is drawn with %d %s of its picture: %s\n", nsq, nsq == 1 ? "square" : "squares",
	       nsq ? line : "none");
	cJSON_AddNumberToObject(sj, "sample_left", m->sample_left);
	printf("as a skin file: drawn in a room of samples, each floor tile in a block of 2 by 2, each prop once (%d left "
	       "out); a layout names it: \"skin\": \"%s\"\n", m->sample_left, own.path);
}

static void print_layout(const struct mod_model *m, cJSON *o)
{
	cJSON *lj = cJSON_AddObjectToObject(o, "layout");
	cJSON_AddNumberToObject(lj, "ms", m->built ? m->built->ms : 0);
	if (!m->built || !m->built->layout) {
		printf("as a layout: the builder made no room of it (%.1f ms)\n", m->built ? m->built->ms : 0.0);
		return;
	}
	struct rq_layout_info li;
	rq_layout_info(m->built->layout, &li);
	cJSON_AddStringToObject(lj, "skin", li.skin);
	cJSON_AddNumberToObject(lj, "tileset", li.kind);
	char pic[600];
	if (li.folder[0])
		snprintf(pic, sizeof pic, "%s\\%s", li.folder, li.picture);
	else
		snprintf(pic, sizeof pic, "%s", li.picture);
	cJSON_AddStringToObject(lj, "picture", pic);
	if (li.own) {
		cJSON_AddStringToObject(lj, "base", li.base);
		cJSON_AddNumberToObject(lj, "own_props", li.own_props);
	}
	const struct { const char *key; int v; } nums[] = {
		{ "floor", li.floor }, { "walls", li.walls }, { "top", li.top }, { "skirt", li.skirt },
		{ "triangles", li.triangles }, { "points", li.points }, { "floor_tiles", li.floor_tiles },
		{ "props", li.props }, { "tile_props", li.tile_props }, { "prop_meshes", li.prop_meshes },
		{ "prop_triangles", li.prop_triangles }, { "torches", li.torches }, { "pictures", li.pictures },
		{ "raised", li.raised }, { "ramps", li.ramps }, { "stairs", li.stairs }, { "ledges", li.ledges },
		{ "seed", li.seed }, { "corners", li.corners }, { "scattered", li.scattered }, { "standing", li.standing },
		{ "on_top", li.on_top }, { "water", li.water }, { "drops", li.drops }, { "cliffs", li.cliffs },
		{ "stream", li.stream }, { "light_side", li.light_side },
	};
	for (size_t i = 0; i < sizeof nums / sizeof nums[0]; i++)
		cJSON_AddNumberToObject(lj, nums[i].key, nums[i].v);
	cJSON_AddNumberToObject(lj, "highest", li.highest);
	cJSON_AddBoolToObject(lj, "rough", li.rough);
	cJSON_AddNumberToObject(lj, "variation", li.variation);
	cJSON_AddBoolToObject(lj, "sky", li.sky);
	if (li.own)
		printf("as a layout: the %s skin (the %s skin's rules, the game's tileset %d, its picture %s%s), built and "
		       "checked in %.1f ms\n", li.skin, li.base, li.kind, li.folder[0] ? "from the game's " : "the mod's ", pic,
		       m->built->ms);
	else
		printf("as a layout: the %s skin (the game's tileset %d, its pictures from the game's %s), built and checked in "
		       "%.1f ms\n", li.skin, li.kind, pic, m->built->ms);
	printf("as a layout: %d floor %s with %d floor %s, %d %s, a top of %d %s, %d drawn triangles; a light map of %d by "
	       "%d pixels\n", li.floor, li.floor == 1 ? "cell" : "cells", li.floor_tiles, li.floor_tiles == 1 ? "tile" : "tiles",
	       li.walls, li.walls == 1 ? "wall" : "walls", li.top, li.top == 1 ? "cell" : "cells", li.triangles,
	       li.light_side, li.light_side);
	if (li.props || li.scattered || li.standing || li.on_top)
		printf("as a layout: %d %s of the layout's (%d of them wall tiles, %d standing), %d scattered by the skin, "
		       "%d on the top, %d %s with %d triangles\n", li.props, li.props == 1 ? "prop" : "props", li.tile_props,
		       li.standing, li.scattered, li.on_top, li.prop_meshes, li.prop_meshes == 1 ? "mesh" : "meshes",
		       li.prop_triangles);
	if (li.raised || li.ramps || li.stairs || li.ledges)
		printf("as a layout: heights: %d raised floor %s, %d ramp %s, %d %s of stairs, %d %s, the highest floor at "
		       "%.1f m\n", li.raised, li.raised == 1 ? "cell" : "cells", li.ramps, li.ramps == 1 ? "cell" : "cells",
		       li.stairs, li.stairs == 1 ? "piece" : "pieces", li.ledges, li.ledges == 1 ? "ledge" : "ledges", li.highest);
	if (li.rough)
		printf("as a layout: rough walls (variation %.2f, seed %d, %d %s placed by hand)\n", li.variation, li.seed,
		       li.corners, li.corners == 1 ? "corner" : "corners");
	if (li.water)
		printf("as a layout: the skin's water over %d %s\n", li.water, li.water == 1 ? "cell" : "cells");
	if (li.drops || li.cliffs)
		printf("as a layout: %d solid %s drop away, %d %s\n", li.drops, li.drops == 1 ? "cell" : "cells", li.cliffs,
		       li.cliffs == 1 ? "cliff" : "cliffs");
	if (li.stream)
		printf("as a layout: the stream goes on over %d %s past the exits\n", li.stream, li.stream == 1 ? "cell" : "cells");
	if (li.sky)
		printf("as a layout: the skin's sky round the room\n");
}

/* A marker's words: a layout's by its field ("the layout's exits.N"), a file's by its empty. */
static void mark_words(const struct mod_model *m, const struct rq_glb_mark *mk, char *out, size_t n)
{
	if (m->layout)
		snprintf(out, n, "%s", mk->name);
	else
		snprintf(out, n, "the empty \"%s\"", mk->name);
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
	struct rq_glb_marks own;
	const struct rq_glb_marks *f = m->layout ? (mod_model_room_marks(m, &own) ? &own : NULL) : rq_glb_room_marks(m->glb);
	if (!f) {
		memset(&own, 0, sizeof own);
		f = &own;
	}
	const char *in = m->layout ? "the layout" : "the file";
	char words[200];
	cJSON *marks = cJSON_AddObjectToObject(r, "markers");
	if (f->has_start) {
		cJSON *st = cJSON_AddObjectToObject(marks, "start");
		cJSON_AddNumberToObject(st, "x", f->start.x);
		cJSON_AddNumberToObject(st, "z", f->start.z);
		char facing[2] = { f->facing, 0 };
		cJSON_AddStringToObject(st, "facing", facing);
		cJSON_AddStringToObject(st, "name", f->start.name);
		mark_words(m, &f->start, words, sizeof words);
		printf("as a room: the start on %d,%d facing %c (%s)\n", f->start.x, f->start.z, f->facing, words);
	} else {
		cJSON_AddNullToObject(marks, "start");
		printf("as a room: no start in %s\n", in);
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
		mark_words(m, &f->exits[s], words, sizeof words);
		printf("as a room: the exit %c on %d,%d (%s), the party arriving by it on %d,%d\n", sides[s], f->exits[s].x,
		       f->exits[s].z, words, f->exits[s].x + dx[s], f->exits[s].z + dz[s]);
	}
	if (!nexits)
		printf("as a room: no exits in %s\n", in);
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
	if (m->skin)
		return;   /* the room of samples is no mod's room */
	char line[1600];
	mod_model_room_line(m, line, sizeof line);
	cJSON_AddStringToObject(r, "lua", line);
	printf("as a room: %s\n", line);
}

/* "the export ...": the layout's room exported for Blender (export_room), read back as a room's file
 * and set against the layout's: its floor, its markers, its walk mesh, its meshes. The differences
 * (errors: the export is not the room). back gets the file read back (free it). */
static int export_layout(const struct mod_model *m, const char *export_room, cJSON *ej, struct mod_model *back,
                         bool *failed)
{
	char rel[700], err[1200], why[1200];
	layout_name(m, rel, sizeof rel);
	cJSON_AddStringToObject(ej, "path", export_room);
	if (!m->built || !m->built->taken) {
		printf("not exported: RQ MOD refuses the layout, and only a room it takes is exported\n");
		cJSON_AddStringToObject(ej, "skipped", "RQ MOD refuses the layout");
		return 0;
	}
	struct rb3d_room_export ex;
	if (!rb3d_layout_export(m->built, rel, export_room, APP_NAME " " BROWSER_VERSION, &ex, err, sizeof err)) {
		fprintf(stderr, APP_EXE ": %s\n", err);
		cJSON_AddStringToObject(ej, "error", err);
		*failed = true;
		return 0;
	}
	cJSON_AddNumberToObject(ej, "bytes", (double)ex.bytes);
	cJSON_AddNumberToObject(ej, "pictures", ex.pictures);
	cJSON_AddNumberToObject(ej, "missing", ex.missing);
	cJSON_AddNumberToObject(ej, "picture_bytes", (double)ex.picture_bytes);
	cJSON_AddNumberToObject(ej, "markers", ex.markers);
	cJSON_AddNumberToObject(ej, "ms", ex.ms);
	printf("exported for Blender: %s, %.1f KB: %d %s as PNG (%.1f KB)%s, %d %s as empties, in %.1f ms\n", export_room,
	       ex.bytes / 1024.0, ex.pictures, ex.pictures == 1 ? "picture" : "pictures", ex.picture_bytes / 1024.0,
	       ex.missing ? " and some the game lacks left a pixel" : "", ex.markers, ex.markers == 1 ? "marker" : "markers",
	       ex.ms);
	printf("exported: %s\n", RB3D_ROOM_EXPORT_NOTE);
	if (!mod_model_open_room(export_room, back, why, sizeof why)) {
		fprintf(stderr, APP_EXE ": %s\n", why);
		cJSON_AddStringToObject(ej, "error", why);
		*failed = true;
		return 0;
	}
	cJSON *rb = cJSON_AddObjectToObject(ej, "read_back");
	int diffs = 0;
	char text[1400];
#define DIFFER(...)                                                                                                   \
	do {                                                                                                          \
		snprintf(text, sizeof text, __VA_ARGS__);                                                             \
		printf("error: the export read back as a room's file: %s\n", text);                                  \
		cJSON_AddItemToArray(cJSON_GetObjectItemCaseSensitive(rb, "differences"), cJSON_CreateString(text)); \
		diffs++;                                                                                              \
	} while (0)
	cJSON_AddArrayToObject(rb, "differences");
	for (int i = 0; i < back->nproblems; i++) {
		if (back->problems[i].error)
			DIFFER("RQ MOD refuses it: %s", back->problems[i].text);
		else
			printf("the export read back: note: %s\n", back->problems[i].text);
	}
	if (back->glb) {
		if (back->floor != m->floor || back->reached != m->reached)
			DIFFER("%d floor cells, %d reached, where the layout has %d and %d", back->floor, back->reached, m->floor,
			       m->reached);
		int cells = 0;
		float height = 0;
		for (int i = 0; i < ROOM_CELLS * ROOM_CELLS; i++) {
			cells += back->cells[i] != m->cells[i];
			if (m->cells[i] != RQ_GLB_CELL_OFF && back->cells[i] != RQ_GLB_CELL_OFF) {
				float d = fabsf(back->heights[i] - m->heights[i]);
				height = d > height ? d : height;
			}
		}
		if (cells)
			DIFFER("%d %s not as the layout's", cells, cells == 1 ? "cell" : "cells");
		if (height > 0.001f)
			DIFFER("a floor cell's height %.3f m off the layout's", height);
		if (back->walk_triangles != m->walk_triangles)
			DIFFER("its walk mesh %d triangles, the layout's %d", back->walk_triangles, m->walk_triangles);
		if (back->triangles != m->triangles || back->meshes != m->meshes || back->materials != m->materials)
			DIFFER("%d meshes, %d triangles, %d materials, where the layout's room has %d, %d and %d", back->meshes,
			       back->triangles, back->materials, m->meshes, m->triangles, m->materials);
		struct rq_glb_marks a, b;
		bool ha = mod_model_room_marks(m, &a), hb = mod_model_room_marks(back, &b);
		static const char sides[4] = { 'N', 'S', 'E', 'W' };
		if (ha && hb) {
			if (a.has_start != b.has_start || a.start.x != b.start.x || a.start.z != b.start.z || a.facing != b.facing)
				DIFFER("its start on %d,%d facing %c, the layout's on %d,%d facing %c", b.start.x, b.start.z, b.facing,
				       a.start.x, a.start.z, a.facing);
			for (int s = 0; s < 4; s++)
				if (a.has_exit[s] != b.has_exit[s] ||
				    (a.has_exit[s] && (a.exits[s].x != b.exits[s].x || a.exits[s].z != b.exits[s].z)))
					DIFFER("its exit %c not as the layout's", sides[s]);
			if (a.nspots != b.nspots || a.nwide != b.nwide)
				DIFFER("%d spots and %d wide spots, the layout's %d and %d", b.nspots, b.nwide, a.nspots, a.nwide);
			for (int i = 0; i < a.nspots && i < b.nspots; i++)
				if (a.spots[i].x != b.spots[i].x || a.spots[i].z != b.spots[i].z)
					DIFFER("its spot %d on %d,%d, the layout's on %d,%d", i + 1, b.spots[i].x, b.spots[i].z, a.spots[i].x,
					       a.spots[i].z);
			for (int i = 0; i < a.nwide && i < b.nwide; i++)
				if (a.wide[i].x != b.wide[i].x || a.wide[i].z != b.wide[i].z)
					DIFFER("its wide spot %d on %d,%d, the layout's on %d,%d", i + 1, b.wide[i].x, b.wide[i].z, a.wide[i].x,
					       a.wide[i].z);
		}
		cJSON_AddNumberToObject(rb, "floor", back->floor);
		cJSON_AddNumberToObject(rb, "reached", back->reached);
		cJSON_AddNumberToObject(rb, "walk_triangles", back->walk_triangles);
		cJSON_AddNumberToObject(rb, "triangles", back->triangles);
		cJSON_AddNumberToObject(rb, "pictures", back->pictures);
		if (!diffs)
			printf("the export read back as a room's file: RQ MOD takes it, the same %d floor %s (%d reached), the same "
			       "markers, its walk mesh the same %d triangles, %d drawn triangles in %d %s, %d %s\n", back->floor,
			       back->floor == 1 ? "cell" : "cells", back->reached, back->walk_triangles, back->triangles, back->meshes,
			       back->meshes == 1 ? "mesh" : "meshes", back->pictures, back->pictures == 1 ? "picture" : "pictures");
	}
#undef DIFFER
	cJSON_AddBoolToObject(rb, "same", diffs == 0);
	return diffs;
}

int run_check_model(const char *dir, const char *file, const char *out_path, const char *moves_for, int room_mode,
                    const char *export_room)
{
	struct mod_model m;
	char why[1200];
	bool background = room_mode == 3;
	bool layout = !background && (room_mode == 2 || mod_model_is_layout(file));
	bool room = !background && (room_mode == 1 || layout);
	if (background && moves_for) {
		fprintf(stderr, APP_EXE ": --animations-for takes an animations file, not a fight background: %s\n", file);
		return 2;
	}
	if (export_room && !layout) {
		fprintf(stderr, APP_EXE ": --export-room takes a layout (a .json of cells): %s is read as a glTF file\n", file);
		return 2;
	}
	if (layout && moves_for) {
		fprintf(stderr, APP_EXE ": --animations-for takes an animations file, not a layout: %s\n", file);
		return 2;
	}
	if (layout) {
		/* the skin's pictures and props are in the game's files */
		if (!dir) {
			fprintf(stderr, APP_EXE ": a layout takes the game (--game DIR): its skin's pictures and props are in its "
			        "files\n");
			return 1;
		}
		if (!game_open(dir)) {
			fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
			return 1;
		}
		if (!G.h.red) {
			fprintf(stderr, APP_EXE ": %s has no 3D models\n", G.title);
			return 1;
		}
		if (!mod_model_open_layout(file, &m, why, sizeof why)) {
			fprintf(stderr, APP_EXE ": %s\n", why);
			return 1;
		}
	} else if (moves_for) {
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
	} else if (!(background ? mod_model_open_background(file, &m, why, sizeof why)
	             : room ? mod_model_open_room(file, &m, why, sizeof why) : mod_model_open(file, &m, why, sizeof why))) {
		fprintf(stderr, APP_EXE ": %s\n", why);
		return 1;
	}
	cJSON *root = cJSON_CreateObject();
	cJSON_AddNumberToObject(root, "format", 1);
	cJSON_AddStringToObject(root, "browser", BROWSER_VERSION);
	cJSON_AddStringToObject(root, "file", m.name);
	cJSON_AddNumberToObject(root, "bytes", (double)m.bytes);
	cJSON_AddStringToObject(root, "read_as", background ? "background" : layout ? "layout" : room ? "room"
	                        : m.game_folder ? "animations" : "model");
	cJSON *probs = cJSON_AddArrayToObject(root, "problems");
	for (int i = 0; i < m.nproblems; i++) {
		printf("%s: %s\n", m.problems[i].error ? "error" : "note", m.problems[i].text);
		cJSON *p = cJSON_CreateObject();
		cJSON_AddBoolToObject(p, "error", m.problems[i].error);
		cJSON_AddStringToObject(p, "text", m.problems[i].text);
		cJSON_AddItemToArray(probs, p);
	}
	int errors = m.nerrors, notes = m.nproblems - m.nerrors;
	if (m.skin)
		print_skin(&m, root);
	if (layout)
		print_layout(&m, root);
	struct mod_model back;
	memset(&back, 0, sizeof back);
	bool export_failed = false;
	cJSON *ej = NULL;
	if (export_room) {
		ej = cJSON_AddObjectToObject(root, "export");
		errors += export_layout(&m, export_room, ej, &back, &export_failed);
	}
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
		} else if (background) {
			print_facts(&m);
			print_background(&m, root);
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
			if (!check_drawing(dir, &m, back.glb ? &back : NULL, dj, ej, err, sizeof err, skipped, sizeof skipped)) {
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
				const cJSON *crowd = cJSON_GetObjectItemCaseSensitive(dj, "monsters");
				if (m.background)
					printf("drawn: by the fight's camera with its five places marked%s%s%s\n",
					       cJSON_IsString(crowd) ? ", then with " : "", cJSON_IsString(crowd) ? crowd->valuestring : "",
					       cJSON_IsString(crowd) ? " on each place" : "");
				else if (m.room)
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
				/* the export drawn beside the layout's room, one camera */
				const cJSON *same = ej ? cJSON_GetObjectItemCaseSensitive(ej, "drawn") : NULL;
				const cJSON *derr = ej ? cJSON_GetObjectItemCaseSensitive(ej, "drawn_error") : NULL;
				if (cJSON_IsString(derr)) {
					printf("error: the export read back could not be drawn: %s\n", derr->valuestring);
					errors++;
				} else if (same) {
					int differ = json_int(same, "differ"), lit = json_int(same, "lit");
					const cJSON *mean = cJSON_GetObjectItemCaseSensitive(same, "mean");
					if (differ)
						printf("error: the export read back is drawn otherwise than the layout's room: %d of %d lit "
						       "pixels from above differ by more than 8 (the largest %d, a mean of %.3f)\n", differ, lit,
						       json_int(same, "largest"), cJSON_IsNumber(mean) ? mean->valuedouble : 0.0);
					else
						printf("drawn: the export read back is drawn as the layout's room from above (%d lit pixels, "
						       "the largest difference %d)\n", lit, json_int(same, "largest"));
					errors += differ > 0;
				}
			}
		}
	}
	mod_model_free(&back);
	cJSON_AddNumberToObject(root, "errors", errors);
	cJSON_AddNumberToObject(root, "notes", notes);
	cJSON_AddBoolToObject(root, "taken", errors == 0);
	const char *as = background ? " as a fight background" : layout ? " as a layout" : room ? " as a room" : "";
	if (errors)
		printf("%s: RQ MOD refuses it%s: %d %s, %d %s\n", m.name, as, errors, errors == 1 ? "error" : "errors", notes,
		       notes == 1 ? "note" : "notes");
	else if (notes)
		printf("%s: RQ MOD takes it%s, with %d %s\n", m.name, as, notes, notes == 1 ? "note" : "notes");
	else
		printf("%s: RQ MOD takes it%s\n", m.name, as);
	int code = export_failed ? 1 : errors ? 3 : 0;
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

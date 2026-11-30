/* A room built from a layout of cells (rq.dungeon.room's layout), built and checked as RQ MOD builds
 * and checks one at its Lua call: the copy of RQ MOD's builder (rq_layout.c) on the player's
 * ReignData.red, the room it builds read by the copy of RQ MOD's reader (rq_glb.c) as a room's
 * file, then its markers checked against the cells and the walk mesh, in the engine's order
 * (model_layout_stage, then model_file_room), so a program over this library says what RQ MOD says.
 * Nothing here needs OpenGL: the skin's pictures are read only when a view loads the room. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "system4.h"
#include "system4/aar.h"
#include "system4/archive.h"
#include "system4/cg.h"

#include "cJSON.h"
#include <cglm/cglm.h>

#include "3d_internal.h"
#include "rq_glb.h"
#include "rq_layout.h"
#include "rq_pixels.h"
#include "rb3d.h"
#include "rb3d_private.h"

/* One of the game's pictures, as RQ MOD's layout_game_picture reads it: the archive's file, with a
 * picture the browser tries on it (RE_mod_texture) in the place of a mod's. */
static struct cg *game_picture(void *ctx, const char *folder, const char *name)
{
	struct aar_archive *red = ctx;
	struct archive_data *dfile;
	struct cg *cg;

	if (!red || !(dfile = RE_get_aar_entry(&red->ar, folder, name, "")))
		return NULL;
	cg = RE_mod_texture(dfile, folder, name, COLOR_MAP);
	if (cg) {
		struct cg_metrics game;
		bool game_alpha = cg_get_metrics_data(dfile, &game) ? game.has_alpha : cg->metrics.has_alpha;
		struct cg *game_cg = game_alpha && !cg->metrics.has_alpha ? cg_load_data(dfile) : NULL;
		rq_pixels_game_alpha(cg, game_alpha, game_cg);
		cg_free(game_cg);
	} else {
		cg = cg_load_data(dfile);
	}
	archive_free_data(dfile);
	return cg;
}

static int game_alpha(void *ctx, const char *folder, const char *name)
{
	struct aar_archive *red = ctx;
	struct archive_data *dfile;
	struct cg_metrics m;
	int r;

	if (!red || !(dfile = RE_get_aar_entry(&red->ar, folder, name, "")))
		return -1;
	r = cg_get_metrics_data(dfile, &m) ? (m.has_alpha ? 1 : 0) : -1;
	archive_free_data(dfile);
	return r;
}

/* A skin's stock room's model with its .opr, as RQ MOD's layout_game_model reads it. */
static struct pol *game_model(void *ctx, const char *folder)
{
	struct aar_archive *red = ctx;
	struct archive_data *dfile;
	const char *stem = strrchr(folder, '\\');
	struct pol *pol;

	if (!red || !(dfile = RE_get_aar_entry(&red->ar, folder, stem ? stem + 1 : folder, ".POL")))
		return NULL;
	pol = pol_parse(dfile->data, dfile->size);
	archive_free_data(dfile);
	if (pol && (dfile = RE_get_aar_entry(&red->ar, folder, stem ? stem + 1 : folder, ".opr"))) {
		opr_load(dfile->data, dfile->size, pol);
		archive_free_data(dfile);
	}
	return pol;
}

static void game_free_model(void *ctx, struct pol *pol)
{
	(void)ctx;
	pol_free(pol);
}

/* ---- a mod's folder, for a skin file of the mod's own ---- */

/* The mod's folder the builder reads a skin file's files from ("" none), set before a build. */
static char mod_dir[1024];

void rb3d_layout_mod_folder(const char *dir)
{
	snprintf(mod_dir, sizeof mod_dir, "%s", dir ? dir : "");
}

const char *rb3d_layout_mod_folder_now(void)
{
	return mod_dir;
}

/* Whether a file (UTF-8 path) opens. */
static bool file_there(const char *path)
{
	SDL_RWops *rw = SDL_RWFromFile(path, "rb");
	if (rw)
		SDL_RWclose(rw);
	return rw != NULL;
}

bool rb3d_mod_folder_of(const char *file, char *dir, size_t n, char *rel, size_t rn)
{
	char d[1024];
	snprintf(d, sizeof d, "%s", file);
	for (char *p = d; *p; p++) {
		if (*p == '\\')
			*p = '/';
	}
	for (char *slash = strrchr(d, '/'); slash; slash = strrchr(d, '/')) {
		*slash = 0;
		char probe[1100];
		snprintf(probe, sizeof probe, "%s/mod.json", d);
		if (file_there(probe)) {
			snprintf(dir, n, "%s", d);
			if (rel) {
				snprintf(rel, rn, "%s", file + strlen(d) + 1);
				for (char *p = rel; *p; p++) {
					if (*p == '\\')
						*p = '/';
				}
			}
			return true;
		}
	}
	/* a relative path from the mod's folder itself ("rooms/hall.json" with the mod's folder current) */
	bool relative = file[0] && file[0] != '/' && file[0] != '\\' && !(file[1] == ':');
	if (relative && file_there("mod.json")) {
		snprintf(dir, n, ".");
		if (rel) {
			snprintf(rel, rn, "%s", file[0] == '.' && (file[1] == '/' || file[1] == '\\') ? file + 2 : file);
			for (char *p = rel; *p; p++) {
				if (*p == '\\')
					*p = '/';
			}
		}
		return true;
	}
	return false;
}

/* A file of the mod's folder by its path there, as RQ MOD's sandbox reads it for a skin file. */
static void *game_mod_file(void *ctx, const char *path, size_t *size, char *why, size_t why_len)
{
	(void)ctx;
	if (!mod_dir[0]) {
		if (why)
			snprintf(why, why_len, "the mod's folder is not known: no folder above the layout holds a mod.json");
		return NULL;
	}
	char full[1400];
	snprintf(full, sizeof full, "%s/%s", mod_dir, path);
	SDL_RWops *rw = SDL_RWFromFile(full, "rb");
	if (!rw) {
		if (why)
			snprintf(why, why_len, "not found in the mod folder");
		return NULL;
	}
	Sint64 len = SDL_RWsize(rw);
	if (len < 0 || (uint64_t)len > RQ_GLB_MAX_FILE) {
		SDL_RWclose(rw);
		if (why && len >= 0)
			snprintf(why, why_len, "the file is %.1f MB: the most is %u MB", (double)len / 1048576.0,
			         RQ_GLB_MAX_FILE / 1048576u);
		else if (why)
			snprintf(why, why_len, "the file cannot be read");
		return NULL;
	}
	uint8_t *data = xmalloc(len ? (size_t)len : 1);
	size_t got = len ? SDL_RWread(rw, data, 1, (size_t)len) : 0;
	SDL_RWclose(rw);
	if (got != (size_t)len) {
		free(data);
		if (why)
			snprintf(why, why_len, "the file cannot be read");
		return NULL;
	}
	*size = (size_t)len;
	return data;
}

void rb3d_layout_game(struct aar_archive *red, struct rq_layout_game *out)
{
	out->ctx = red;
	out->picture = game_picture;
	out->picture_alpha = game_alpha;
	out->model = game_model;
	out->free_model = game_free_model;
	out->mod_file = game_mod_file;
}

/* The calls with the pictures kept: each picture decoded at the first load that asks for it, a copy
 * of it handed out at each load after. */
struct kept {
	struct aar_archive *red;
	int n, cap;
	struct kept_picture {
		char *key;           /* folder\name, in the archive's bytes */
		struct cg *cg;       /* NULL: the archive has no such picture */
	} *p;
};

static struct cg *cg_copy(const struct cg *src)
{
	struct cg *cg = xcalloc(1, sizeof *cg);
	size_t size = (size_t)src->metrics.w * (size_t)src->metrics.h * 4;
	cg->type = src->type;
	cg->metrics = src->metrics;
	cg->pixels = xmalloc(size ? size : 1);
	memcpy(cg->pixels, src->pixels, size);
	return cg;
}

static struct cg *kept_picture(void *ctx, const char *folder, const char *name)
{
	struct kept *k = ctx;
	char key[640];
	snprintf(key, sizeof key, "%s\\%s", folder, name);
	for (int i = 0; i < k->n; i++)
		if (!strcmp(k->p[i].key, key))
			return k->p[i].cg ? cg_copy(k->p[i].cg) : NULL;
	struct archive_data *dfile = k->red ? RE_get_aar_entry(&k->red->ar, folder, name, "") : NULL;
	struct cg *cg = dfile ? cg_load_data(dfile) : NULL;
	if (dfile)
		archive_free_data(dfile);
	if (k->n == k->cap) {
		k->cap = k->cap ? k->cap * 2 : 8;
		k->p = xrealloc(k->p, (size_t)k->cap * sizeof *k->p);
	}
	k->p[k->n].key = xstrdup(key);
	k->p[k->n].cg = cg;
	k->n++;
	return cg ? cg_copy(cg) : NULL;
}

static int kept_alpha(void *ctx, const char *folder, const char *name)
{
	return game_alpha(((struct kept *)ctx)->red, folder, name);
}

static struct pol *kept_model(void *ctx, const char *folder)
{
	return game_model(((struct kept *)ctx)->red, folder);
}

void rb3d_layout_game_kept(struct aar_archive *red, struct rq_layout_game *out)
{
	struct kept *k = xcalloc(1, sizeof *k);
	k->red = red;
	out->ctx = k;
	out->picture = kept_picture;
	out->picture_alpha = kept_alpha;
	out->model = kept_model;
	out->free_model = game_free_model;
	out->mod_file = game_mod_file;
}

size_t rb3d_layout_game_kept_bytes(const struct rq_layout_game *g)
{
	const struct kept *k = g && g->picture == kept_picture ? g->ctx : NULL;
	size_t bytes = 0;
	for (int i = 0; k && i < k->n; i++)
		if (k->p[i].cg)
			bytes += (size_t)k->p[i].cg->metrics.w * (size_t)k->p[i].cg->metrics.h * 4;
	return bytes;
}

void rb3d_layout_game_drop(struct rq_layout_game *g)
{
	struct kept *k = g && g->picture == kept_picture ? g->ctx : NULL;
	if (!k)
		return;
	for (int i = 0; i < k->n; i++) {
		free(k->p[i].key);
		cg_free(k->p[i].cg);
	}
	free(k->p);
	k->p = NULL;
	k->n = k->cap = 0;
}

/* A game room's floor cells: its model's walk mesh (the mesh "collision", as the engine takes it)
 * under each cell's centre, as RQ MOD's reader finds a room's floor (x 4 m a cell east, z 4 m a cell
 * north, the model's z running south). */
int rb3d_room_cells(struct aar_archive *red, const char *folder, uint8_t *cells)
{
	struct pol *pol = game_model(red, folder);
	int floor = -1;
	memset(cells, 0, RB3D_ROOM_CELLS * RB3D_ROOM_CELLS);
	if (!pol)
		return -1;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		struct pol_mesh *mesh = pol->meshes[i];
		if (!mesh || !mesh->name || strcmp(mesh->name, "collision"))
			continue;
		struct collider *col = collider_create(mesh);
		if (!col)
			break;
		floor = 0;
		for (int z = 0; z < RB3D_ROOM_CELLS; z++)
			for (int x = 0; x < RB3D_ROOM_CELLS; x++) {
				vec2 at = { 4.f * x + 2.f, -(4.f * z + 2.f) };
				if (collider_find(col, at) >= 0) {
					cells[x + RB3D_ROOM_CELLS * z] = 1;
					floor++;
				}
			}
		collider_free(col);
		break;
	}
	pol_free(pol);
	return floor;
}

/* The first "cell X,Z" (or "cell X, Z") a problem's text names. */
static void find_cell(const char *text, int *x, int *z)
{
	*x = *z = -1;
	for (const char *p = text; (p = strstr(p, "cell ")); p += 5) {
		const char *q = p + 5;
		char *end;
		long a, b;
		if (*q < '0' || *q > '9')
			continue;
		a = strtol(q, &end, 10);
		if (*end != ',')
			continue;
		q = end + 1;
		if (*q == ' ')
			q++;
		if (*q < '0' || *q > '9')
			continue;
		b = strtol(q, &end, 10);
		if (a < 0 || a > 49 || b < 0 || b > 49)
			continue;
		*x = (int)a;
		*z = (int)b;
		return;
	}
}

/* Moves a report's problems into the result (errors only when notes is false). */
static void take(struct rb3d_layout_result *r, struct rq_glb_report *rep, bool notes)
{
	for (int i = 0; i < rep->nproblems; i++) {
		struct rq_glb_problem *p = &rep->problems[i];
		if (!p->error && !notes) {
			free(p->text);
			continue;
		}
		r->problems = xrealloc(r->problems, (size_t)(r->nproblems + 1) * sizeof *r->problems);
		struct rb3d_layout_problem *q = &r->problems[r->nproblems++];
		q->error = p->error;
		q->text = p->text;
		q->what = p->what;
		find_cell(q->text, &q->x, &q->z);
		if (q->error)
			r->nerrors++;
		else
			r->nnotes++;
	}
	free(rep->problems);
	memset(rep, 0, sizeof *rep);
}

static void add(struct rb3d_layout_result *r, bool error, const char *what, const char *text)
{
	struct rq_glb_report rep = { 0 };
	rep.problems = xmalloc(sizeof *rep.problems);
	rep.problems[0].error = error;
	rep.problems[0].text = xstrdup(text);
	rep.problems[0].what = what;
	rep.nproblems = 1;
	rep.nerrors = error ? 1 : 0;
	take(r, &rep, true);
}

bool rb3d_layout_check(struct aar_archive *red, const void *json, size_t size, const char *name,
                       struct rb3d_layout_result *out)
{
	/* the makers of a result's room keep a pointer to the calls: these live as long as the program */
	static struct rq_layout_game game;
	rb3d_layout_game(red, &game);
	return rb3d_layout_check_with(red, red ? &game : NULL, json, size, name, out);
}

bool rb3d_layout_check_with(struct aar_archive *red, const struct rq_layout_game *game, const void *json, size_t size,
                            const char *name, struct rb3d_layout_result *out)
{
	struct rq_glb_report rep = { 0 };
	struct rq_layout_info li;
	const struct rq_glb_marks *marks;
	const uint8_t *built;
	size_t built_size = 0;
	uint64_t t0 = SDL_GetPerformanceCounter();

	memset(out, 0, sizeof *out);
	/* model_layout_stage: the layout built, the room it built read as a room's file */
	out->layout = rq_layout_build(json, size, name, game, NULL, &rep);
	take(out, &rep, true);
	if (!out->layout)
		goto done;
	out->built = true;
	rq_layout_info(out->layout, &li);
	built = rq_layout_glb(out->layout, &built_size);
	out->glb = rq_glb_open_room(built, built_size, name, NULL, NULL, &rep);
	take(out, &rep, true);
	if (!out->glb)
		goto done;
	if (!rq_layout_attach(out->layout, out->glb)) {
		add(out, true, "layouts with no pictures", "the room built from the layout has no pictures to draw");
		goto done;
	}
	if (red && li.folder[0]) {
		/* the game's picture (a skin file's own picture is the mod's, read at the build) */
		char path[512], text[700];
		snprintf(path, sizeof path, "%s\\%s", li.folder, li.picture);
		if (!archive_exists_by_name(&red->ar, path, NULL)) {
			snprintf(text, sizeof text, "the %s skin's picture (%s) is not in the game's ReignData.red: the room is "
			         "drawn without it", li.skin, path);
			add(out, false, "skins whose picture the game lacks", text);
		}
	}
	/* model_file_room: the markers against the cells in the layout's words, then the walk mesh's
	 * errors the cells missed (its notes left out, as the layout's check gave them) */
	marks = rq_layout_marks(out->layout);
	if (rq_layout_check_marks(out->layout, marks, &rep) > 0) {
		take(out, &rep, true);
		goto done;
	}
	take(out, &rep, true);
	rq_glb_room_check(out->glb, marks, &rep, &out->floor, &out->reached);
	take(out, &rep, false);
done:
	out->taken = out->glb && out->nerrors == 0;
	out->ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	return out->taken;
}

/* ---- the export for Blender ---- */

static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

struct grow {
	uint8_t *p;
	size_t n, cap;
};

/* Adds data at the next 4-byte boundary (as glTF wants a buffer view); its offset. */
static size_t grow_add(struct grow *g, const void *data, size_t n)
{
	size_t at = (g->n + 3) & ~(size_t)3;
	if (at + n > g->cap) {
		size_t cap = g->cap ? g->cap : 1 << 16;
		while (cap < at + n)
			cap *= 2;
		g->p = xrealloc(g->p, cap);
		g->cap = cap;
	}
	memset(g->p + g->n, 0, at - g->n);
	if (n)
		memcpy(g->p + at, data, n);
	g->n = at + n;
	return at;
}

/* An empty at the middle of cell x, z, on its floor. */
static void add_empty(cJSON *nodes, cJSON *snodes, const char *name, int x, int z, const float *height)
{
	cJSON *nd = cJSON_CreateObject();
	cJSON_AddStringToObject(nd, "name", name);
	float y = x >= 0 && x < RB3D_ROOM_CELLS && z >= 0 && z < RB3D_ROOM_CELLS ? height[x + RB3D_ROOM_CELLS * z] : 0;
	cJSON *t = cJSON_AddArrayToObject(nd, "translation");
	cJSON_AddItemToArray(t, cJSON_CreateNumber(4.0 * x + 2));
	cJSON_AddItemToArray(t, cJSON_CreateNumber(y));
	cJSON_AddItemToArray(t, cJSON_CreateNumber(-(4.0 * z + 2)));
	cJSON_AddItemToArray(snodes, cJSON_CreateNumber(cJSON_GetArraySize(nodes)));
	cJSON_AddItemToArray(nodes, nd);
}

static void add_note(cJSON *o, const char *key, const char *text)
{
	cJSON_DeleteItemFromObjectCaseSensitive(o, key);
	cJSON_AddStringToObject(o, key, text);
}

static cJSON *object_in(cJSON *o, const char *key)
{
	cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
	if (cJSON_IsObject(v))
		return v;
	cJSON_DeleteItemFromObjectCaseSensitive(o, key);
	return cJSON_AddObjectToObject(o, key);
}

uint8_t *rb3d_layout_export_bytes(const struct rb3d_layout_result *r, const char *name, const char *generator,
                                  size_t *size, struct rb3d_room_export *out, char *err, size_t n)
{
	struct rb3d_room_export c = { 0 };
	uint64_t t0 = SDL_GetPerformanceCounter();
	if (!r || !r->taken || !r->layout || !r->glb) {
		snprintf(err, n, "RQ MOD refuses the layout: only a room it takes is exported");
		return NULL;
	}
	size_t gsize = 0;
	const uint8_t *g = rq_layout_glb(r->layout, &gsize);
	if (!g || gsize < 28 || get32(g) != 0x46546C67u || get32(g + 16) != 0x4E4F534Au) {
		snprintf(err, n, "the built room is no .glb");
		return NULL;
	}
	uint32_t jl = get32(g + 12);
	if (20 + (size_t)jl + 8 > gsize || get32(g + 20 + jl + 4) != 0x004E4942u) {
		snprintf(err, n, "the built room's .glb has no binary chunk");
		return NULL;
	}
	uint32_t bl = get32(g + 20 + jl);
	if (20 + (size_t)jl + 8 + bl > gsize) {
		snprintf(err, n, "the built room's .glb is cut short");
		return NULL;
	}
	char *js = xmalloc((size_t)jl + 1);
	memcpy(js, g + 20, jl);
	js[jl] = 0;
	cJSON *root = cJSON_Parse(js);
	free(js);
	cJSON *images = cJSON_GetObjectItemCaseSensitive(root, "images");
	cJSON *views = cJSON_GetObjectItemCaseSensitive(root, "bufferViews");
	cJSON *buffers = cJSON_GetObjectItemCaseSensitive(root, "buffers");
	cJSON *nodes = cJSON_GetObjectItemCaseSensitive(root, "nodes");
	cJSON *scenes = cJSON_GetObjectItemCaseSensitive(root, "scenes");
	cJSON *scene = cJSON_GetArrayItem(scenes, 0);
	cJSON *snodes = cJSON_GetObjectItemCaseSensitive(scene, "nodes");
	if (!cJSON_IsArray(images) || !cJSON_IsArray(views) || !cJSON_IsArray(buffers) || !cJSON_IsArray(nodes) ||
	    !cJSON_IsArray(snodes)) {
		cJSON_Delete(root);
		snprintf(err, n, "the built room's .glb lacks its images, views, buffers, nodes or scene");
		return NULL;
	}
	struct grow bin = { 0 };
	grow_add(&bin, g + 28 + jl, bl);

	/* each picture as a load makes it, in the place of the file's pixel */
	cJSON *im;
	cJSON_ArrayForEach(im, images) {
		const cJSON *nm = cJSON_GetObjectItemCaseSensitive(im, "name");
		cJSON *view = cJSON_GetArrayItem(views, cJSON_GetObjectItemCaseSensitive(im, "bufferView") ?
		                                        cJSON_GetObjectItemCaseSensitive(im, "bufferView")->valueint : -1);
		struct cg *cg = cJSON_IsString(nm) ? rq_glb_image(r->glb, nm->valuestring) : NULL;
		uint8_t *png = NULL;
		size_t plen = 0;
		if (!cg || !view || !rb3d_png_bytes(cg->pixels, cg->metrics.w, cg->metrics.h, &png, &plen)) {
			c.missing++;
			cg_free(cg);
			continue;
		}
		cg_free(cg);
		size_t at = grow_add(&bin, png, plen);
		free(png);
		cJSON_DeleteItemFromObjectCaseSensitive(view, "byteOffset");
		cJSON_DeleteItemFromObjectCaseSensitive(view, "byteLength");
		cJSON_AddNumberToObject(view, "byteOffset", (double)at);
		cJSON_AddNumberToObject(view, "byteLength", (double)plen);
		c.pictures++;
		c.picture_bytes += plen;
	}
	cJSON *buf0 = cJSON_GetArrayItem(buffers, 0);
	cJSON_DeleteItemFromObjectCaseSensitive(buf0, "byteLength");
	cJSON_AddNumberToObject(buf0, "byteLength", (double)((bin.n + 3) & ~(size_t)3));

	/* the layout's markers as a room's empties, on the floor of their cells */
	const struct rq_glb_marks *mk = rq_layout_marks(r->layout);
	uint8_t *cells = xmalloc(RB3D_ROOM_CELLS * RB3D_ROOM_CELLS);
	float *height = xcalloc(RB3D_ROOM_CELLS * RB3D_ROOM_CELLS, sizeof *height);
	rq_glb_room_cells(r->glb, mk, cells, height);
	char nm[32];
	if (mk->has_start) {
		snprintf(nm, sizeof nm, "start.%c", mk->facing ? mk->facing : 'S');
		add_empty(nodes, snodes, nm, mk->start.x, mk->start.z, height);
		c.markers++;
	}
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	for (int s = 0; s < 4; s++) {
		if (!mk->has_exit[s])
			continue;
		snprintf(nm, sizeof nm, "exit.%c", sides[s]);
		add_empty(nodes, snodes, nm, mk->exits[s].x, mk->exits[s].z, height);
		c.markers++;
	}
	for (int i = 0; i < mk->nspots; i++) {
		snprintf(nm, sizeof nm, "spot%02d", i + 1);   /* a room's spots go by their names' order */
		add_empty(nodes, snodes, nm, mk->spots[i].x, mk->spots[i].z, height);
		c.markers++;
	}
	for (int i = 0; i < mk->nwide; i++) {
		snprintf(nm, sizeof nm, "wide%d", i + 1);
		add_empty(nodes, snodes, nm, mk->wide[i].x, mk->wide[i].z, height);
		c.markers++;
	}
	free(cells);
	free(height);

	/* what the file holds, said where Blender and other programs show it */
	struct rq_layout_info li;
	rq_layout_info(r->layout, &li);
	cJSON *asset = object_in(root, "asset");
	char gen[400];
	snprintf(gen, sizeof gen, "%s (a room built from a layout by RQ MOD's builder)", generator ? generator : "Rance Browser");
	add_note(asset, "generator", gen);
	add_note(asset, "copyright", RB3D_ROOM_EXPORT_NOTE);
	cJSON *aex = object_in(asset, "extras");
	add_note(aex, "rq_note", RB3D_ROOM_EXPORT_NOTE);
	if (name)
		add_note(aex, "rq_layout", name);
	add_note(aex, "rq_skin", li.skin);
	add_note(object_in(scene, "extras"), "rq_note", RB3D_ROOM_EXPORT_NOTE);

	char *text = cJSON_PrintUnformatted(root);
	cJSON_Delete(root);
	size_t tl = strlen(text), tpad = (tl + 3) & ~(size_t)3;
	size_t bpad = (bin.n + 3) & ~(size_t)3;
	uint64_t total = 12 + 8 + (uint64_t)tpad + 8 + bpad;
	if (total > 0xFFFFFFFFu) {
		cJSON_free(text);
		free(bin.p);
		snprintf(err, n, "the room is too big for a .glb file");
		return NULL;
	}
	uint8_t *o = xmalloc((size_t)total);
	put32(o, 0x46546C67u);
	put32(o + 4, 2);
	put32(o + 8, (uint32_t)total);
	put32(o + 12, (uint32_t)tpad);
	put32(o + 16, 0x4E4F534Au);
	memcpy(o + 20, text, tl);
	memset(o + 20 + tl, ' ', tpad - tl);
	put32(o + 20 + tpad, (uint32_t)bpad);
	put32(o + 24 + tpad, 0x004E4942u);
	memcpy(o + 28 + tpad, bin.p, bin.n);
	memset(o + 28 + tpad + bin.n, 0, bpad - bin.n);
	cJSON_free(text);
	free(bin.p);
	*size = (size_t)total;
	c.bytes = (size_t)total;
	c.ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	if (out)
		*out = c;
	return o;
}

bool rb3d_layout_export(const struct rb3d_layout_result *r, const char *name, const char *path, const char *generator,
                        struct rb3d_room_export *out, char *err, size_t n)
{
	size_t size = 0;
	uint8_t *data = rb3d_layout_export_bytes(r, name, generator, &size, out, err, n);
	if (!data)
		return false;
	bool ok = rb3d_write_whole(path, data, size, err, n);
	free(data);
	return ok;
}

void rb3d_layout_result_free(struct rb3d_layout_result *r)
{
	if (!r)
		return;
	for (int i = 0; i < r->nproblems; i++)
		free(r->problems[i].text);
	free(r->problems);
	if (r->glb)
		rq_glb_free(r->glb);
	rq_layout_free(r->layout);
	memset(r, 0, sizeof *r);
}

/* ---- a game room as a layout of cells ---- */

static const char *const stock_rooms[] = { "ew01", "ew02", "ns01", "ns02", "news01", "news02", "news03", "news04",
                                           "newsT01", "newsT02" };

int rb3d_room_skin(const char *path)
{
	struct rq_layout_skin s;
	for (int i = 0; path && rq_layout_skin(i, &s); i++) {
		const char *at = strstr(s.folder, "news01");
		size_t pre = at ? (size_t)(at - s.folder) : 0;
		if (!at || SDL_strncasecmp(path, s.folder, pre))
			continue;
		for (size_t k = 0; k < sizeof stock_rooms / sizeof stock_rooms[0]; k++)
			if (!SDL_strcasecmp(path + pre, stock_rooms[k]))
				return i;
	}
	return -1;
}

enum { FAM_OTHER, FAM_CASTLE, FAM_MALGRID, FAM_BUILDING, FAM_NATURAL };

static int family_of(int skin)
{
	struct rq_layout_skin s;
	if (!rq_layout_skin(skin, &s))
		return -1;
	if (s.rough)
		return FAM_NATURAL;
	if (!strcmp(s.name, "castle"))
		return FAM_CASTLE;
	if (!strcmp(s.name, "building"))
		return FAM_BUILDING;
	if (!strncmp(s.name, "malgrid", 7))
		return FAM_MALGRID;
	return FAM_OTHER;
}

#define RC RB3D_ROOM_CELLS
#define AT(x, z) ((x) + RC * (z))
#define CARPET_CHARS "crku"

/* The tiles a family reads, by their square of the skin's picture (column, row from the top), and the
 * names a layout gives their characters, in the order the tiles' map lists them. */
struct square_tile { int col, row; char ch; };
static const struct square_tile castle_tiles[] = { { 0, 3, '.' }, { 1, 3, 's' }, { 2, 3, 'b' }, { 3, 1, 'i' } };
static const struct square_tile building_tiles[] = {
	{ 0, 0, '1' }, { 0, 1, '2' }, { 1, 1, '3' }, { 2, 1, '4' }, { 0, 2, '5' }, { 2, 2, '6' }, { 2, 3, '7' },
	{ 1, 2, 'x' }, { 1, 3, 'h' }, { 2, 0, '*' },
};
struct tile_name { char ch; const char *name; };
static const struct tile_name castle_names[] = { { 's', "slabs" }, { 'b', "bricks" }, { 'i', "inlay" } };
static const struct tile_name malgrid_names[] = { { 'p', "plate" }, { 'd', "dark-plate" }, { 'f', "flagstone" } };
static const struct tile_name building_names[] = {
	{ '1', "tiles-1" }, { '2', "tiles-2" }, { '3', "tiles-3" }, { '4', "tiles-4" }, { '5', "tiles-5" },
	{ '6', "tiles-6" }, { '7', "tiles-7" }, { 'x', "cracked" }, { 'h', "chipped" }, { '*', "star" },
};
/* the meshes a family copies as props, by the game's name (a copy's number after it) */
struct mesh_prop { int family; const char *mesh, *kind; };
static const struct mesh_prop mesh_props[] = {
	{ FAM_CASTLE, "syokudai_tuuro", "torch" }, { FAM_CASTLE, "window_mapE", "window" }, { FAM_CASTLE, "door", "door" },
	{ FAM_MALGRID, "hasira_maoO", "pillar" }, { FAM_MALGRID, "tobira_mapO", "door" },
	{ FAM_BUILDING, "hati", "plant" }, { FAM_BUILDING, "posta-", "poster" },
};
/* the Building's wall squares that are props (column, row of its 4 by 8 picture); a double door's
 * right half, seen from the floor, is "double-door+" */
struct square_prop { int col, row; const char *kind; };
static const struct square_prop square_props[] = {
	{ 1, 0, "door" }, { 0, 7, "double-door" }, { 1, 7, "double-door+" }, { 3, 1, "shutter" }, { 3, 2, "half-shutter" },
	{ 3, 3, "graffiti-1" }, { 3, 4, "graffiti-2" }, { 3, 5, "graffiti-3" },
};

struct read_prop {
	const char *kind;
	int x, z;
	char face;
	double shift;
	bool shifted;
};

struct room_reading {
	const struct pol *pol;
	int family;
	uint8_t floor[RC * RC];
	char tile[RC * RC];
	short carpet[RC * RC][2];         /* a carpet cell's square (column, row) */
	uint8_t is_carpet[RC * RC];
	int order[RC * RC], norder;       /* the carpet cells as the floor's triangles first meet them */
	int parent[RC * RC];
	char char_of[RC * RC];            /* a carpet patch's character, by its root */
	short sq[RC * RC][4][2];          /* the Building's wall squares by cell and face (E, N, S, W) */
	uint8_t has_sq[RC * RC][4];
	struct read_prop *props;
	int nprops, cap;
	float shift[2];                   /* the whole squares the base mesh's UVs are moved by (base_shift) */
	int unknown, patches, crowded, missed, other;
};

static bool in_grid(int x, int z)
{
	return x >= 0 && z >= 0 && x < RC && z < RC;
}

static bool on_floor(const struct room_reading *r, int x, int z)
{
	return in_grid(x, z) && r->floor[AT(x, z)];
}

static const struct pol_mesh *mesh_named(const struct pol *pol, const char *name)
{
	for (uint32_t i = 0; i < pol->nr_meshes; i++)
		if (pol->meshes[i] && pol->meshes[i]->name && !strcmp(pol->meshes[i]->name, name))
			return pol->meshes[i];
	return NULL;
}

static bool tri_ok(const struct pol_mesh *m, const struct pol_triangle *t)
{
	for (int c = 0; c < 3; c++)
		if (t->vert_index[c] >= m->nr_vertices || t->uv_index[c] >= m->nr_uvs)
			return false;
	return true;
}

static bool walk_tri_ok(const struct pol_mesh *m, const struct pol_triangle *t)
{
	for (int c = 0; c < 3; c++)
		if (t->vert_index[c] >= m->nr_vertices)
			return false;
	const float *a = m->vertices[t->vert_index[0]].pos, *b = m->vertices[t->vert_index[1]].pos,
	            *c = m->vertices[t->vert_index[2]].pos;
	/* a triangle two of whose corners are one point is left out, as the export leaves it out */
	return memcmp(a, b, sizeof(vec3)) && memcmp(b, c, sizeof(vec3)) && memcmp(a, c, sizeof(vec3));
}

/* The colour's tiling of the triangle's material, as the game's model applies it. */
static void tri_tiling(const struct pol *pol, const struct pol_mesh *m, const struct pol_triangle *t, double out[2])
{
	out[0] = out[1] = 1;
	if (m->material >= pol->nr_materials)
		return;
	const struct pol_material_group *g = &pol->materials[m->material];
	const struct pol_material *pm = &g->m;
	if (g->nr_children) {
		if (t->material_group_index >= g->nr_children)
			return;
		const struct pol_material_group *c = &g->children[t->material_group_index];
		pm = c->nr_children >= 2 ? &c->children[0].m : &c->m;
	}
	out[0] = pm->uv_tiling[0];
	out[1] = pm->uv_tiling[1];
}

/* A corner's UV with its material's tiling, as the game's model draws it. */
static void corner_uv(const struct pol *pol, const struct pol_mesh *m, const struct pol_triangle *t, int c, float out[2])
{
	double tiling[2];
	tri_tiling(pol, m, t, tiling);
	out[0] = m->uvs[t->uv_index[c]][0] * (float)tiling[0];
	out[1] = m->uvs[t->uv_index[c]][1] * (float)tiling[1];
}

static int cmp_float(const void *a, const void *b)
{
	float x = *(const float *)a, y = *(const float *)b;
	return x < y ? -1 : x > y;
}

/* The whole squares the export moves the base mesh's UVs by, each axis apart, so that their median lies
 * on the picture (its uv_shifts: the game's UVs often lie a square away); the squares are read from the
 * UVs so moved, as the stock rooms were measured from their exports. */
static void base_shift(const struct pol *pol, const struct pol_mesh *m, float shift[2])
{
	shift[0] = shift[1] = 0.f;
	int n = 0;
	float *f = malloc((size_t)(m->nr_triangles ? m->nr_triangles : 1) * 3 * sizeof *f);
	if (!f)
		return;
	for (int a = 0; a < 2; a++) {
		n = 0;
		for (uint32_t t = 0; t < m->nr_triangles; t++) {
			if (!tri_ok(m, &m->triangles[t]))
				continue;
			for (int c = 0; c < 3; c++) {
				float uv[2];
				corner_uv(pol, m, &m->triangles[t], c, uv);
				f[n++] = uv[a];
			}
		}
		if (!n)
			break;
		qsort(f, (size_t)n, sizeof *f, cmp_float);
		float s = -floorf(f[n / 2]);
		if (isfinite(s) && s != 0.f && fabsf(s) <= 16.f)
			shift[a] = s;
	}
	free(f);
}

/* The square of a picture of 4 columns by rows the triangle's corners take (from its smallest UVs, moved
 * by shift). */
static void tri_square(const struct pol *pol, const struct pol_mesh *m, const struct pol_triangle *t, const float shift[2],
                       int rows, int *col, int *row)
{
	double u = 1e30, v = 1e30;
	for (int c = 0; c < 3; c++) {
		float uv[2];
		corner_uv(pol, m, t, c, uv);
		double cu = (double)(float)(uv[0] + shift[0]), cv = (double)(float)(uv[1] + shift[1]);
		u = cu < u ? cu : u;
		v = cv < v ? cv : v;
	}
	*col = (int)(u * 4 + 0.01);
	*row = (int)(v * rows + 0.01);
}

static int find_root(struct room_reading *r, int c)
{
	while (r->parent[c] != c) {
		r->parent[c] = r->parent[r->parent[c]];
		c = r->parent[c];
	}
	return c;
}

static void join(struct room_reading *r, int a, int b)
{
	int ra = find_root(r, a);
	r->parent[ra] = find_root(r, b);
}

static bool is_carpet(const struct room_reading *r, int x, int z)
{
	return in_grid(x, z) && r->is_carpet[AT(x, z)];
}

/* Each carpet cell's character: its patch's, the patches joined side by side unless a square draws an
 * edge between them (a column 2 is an east edge, 0 a west one; a row 0 a north edge, 2 a south one),
 * and across a corner over open floor when neither square draws an edge toward it, as the builder
 * joins them; two patches that touch, side by side or across such a corner, take two characters (a
 * patch that touches four others the first, counted in crowded). */
static void carpet_patches(struct room_reading *r)
{
	for (int k = 0; k < r->norder; k++)
		r->parent[r->order[k]] = r->order[k];
	for (int k = 0; k < r->norder; k++) {
		int c = r->order[k], x = c % RC, z = c / RC, col = r->carpet[c][0], row = r->carpet[c][1];
		if (is_carpet(r, x + 1, z) && col != 2 && r->carpet[AT(x + 1, z)][0] != 0)
			join(r, c, AT(x + 1, z));
		if (is_carpet(r, x, z + 1) && row != 0 && r->carpet[AT(x, z + 1)][1] != 2)
			join(r, c, AT(x, z + 1));
		for (int dz = 1; dz >= -1; dz -= 2) {
			if (!is_carpet(r, x + 1, z + dz) || !on_floor(r, x + 1, z) || !on_floor(r, x, z + dz))
				continue;
			int ocol = r->carpet[AT(x + 1, z + dz)][0], orow = r->carpet[AT(x + 1, z + dz)][1];
			bool ok = dz == 1 ? col != 2 && row != 0 && ocol != 0 && orow != 2
			                  : col != 2 && row != 2 && ocol != 0 && orow != 0;
			if (ok)
				join(r, c, AT(x + 1, z + dz));
		}
	}
	/* the patches by their roots' places (x, then z), each given the first character none it touches has */
	memset(r->char_of, 0, sizeof r->char_of);
	for (int rx = 0; rx < RC; rx++)
		for (int rz = 0; rz < RC; rz++) {
			int p = AT(rx, rz);
			if (!is_carpet(r, rx, rz) || find_root(r, p) != p)
				continue;
			r->patches++;
			bool taken[4] = { false };
			for (int k = 0; k < r->norder; k++) {
				int c = r->order[k], x = c % RC, z = c / RC;
				if (find_root(r, c) != p)
					continue;
				for (int dx = -1; dx <= 1; dx++)
					for (int dz = -1; dz <= 1; dz++) {
						if ((!dx && !dz) || !is_carpet(r, x + dx, z + dz))
							continue;
						int q = find_root(r, AT(x + dx, z + dz));
						if (q == p || !r->char_of[q])
							continue;
						if (dx && dz && (!on_floor(r, x + dx, z) || !on_floor(r, x, z + dz)))
							continue;
						taken[strchr(CARPET_CHARS, r->char_of[q]) - CARPET_CHARS] = true;
					}
			}
			int f = 0;
			while (f < 4 && taken[f])
				f++;
			if (f == 4) {
				/* touching four others: its character is one of theirs, so the builder joins the two */
				r->crowded++;
				f = 0;
			}
			r->char_of[p] = CARPET_CHARS[f];
		}
	for (int k = 0; k < r->norder; k++)
		r->tile[r->order[k]] = r->char_of[find_root(r, r->order[k])];
}

/* Each floor cell's character by the square its floor's triangles at 0 m take (the last one's). */
static bool floor_tiles(struct room_reading *r, char *err, size_t n)
{
	const struct pol_mesh *base = mesh_named(r->pol, "base");
	int rows = r->family == FAM_BUILDING ? 8 : 4;
	if (!base || r->family == FAM_NATURAL || r->family == FAM_OTHER)
		return true;
	base_shift(r->pol, base, r->shift);
	for (uint32_t t = 0; t < base->nr_triangles; t++) {
		const struct pol_triangle *tr = &base->triangles[t];
		if (!tri_ok(base, tr))
			continue;
		double cx = 0, cz = 0, high = 0;
		for (int c = 0; c < 3; c++) {
			const float *p = base->vertices[tr->vert_index[c]].pos;
			high = fabs(p[1]) > high ? fabs(p[1]) : high;
			cx += p[0];
			cz += p[2];
		}
		if (high > 0.01)
			continue;
		cx /= 3;
		cz = -cz / 3;
		int x = (int)floor(cx / 4), z = (int)floor(cz / 4);
		if (!on_floor(r, x, z))
			continue;
		int col, row;
		tri_square(r->pol, base, tr, r->shift, rows, &col, &row);
		char ch = 0;
		if (r->family == FAM_CASTLE) {
			if (col < 3 && row < 3) {
				if (!r->is_carpet[AT(x, z)])
					r->order[r->norder++] = AT(x, z);
				r->is_carpet[AT(x, z)] = 1;
				r->carpet[AT(x, z)][0] = (short)col;
				r->carpet[AT(x, z)][1] = (short)row;
				ch = 'c';
			} else {
				for (size_t k = 0; k < sizeof castle_tiles / sizeof castle_tiles[0]; k++)
					if (castle_tiles[k].col == col && castle_tiles[k].row == row)
						ch = castle_tiles[k].ch;
			}
		} else if (r->family == FAM_MALGRID) {
			bool even = (x + z) % 2 == 0;
			ch = col == 1 && row == 0 ? (even ? '.' : 'd') : col == 0 && row == 0 ? (even ? 'p' : '.')
			   : col == 0 && row == 1 ? 'f' : 0;
		} else {
			for (size_t k = 0; k < sizeof building_tiles / sizeof building_tiles[0]; k++)
				if (building_tiles[k].col == col && building_tiles[k].row == row)
					ch = building_tiles[k].ch;
		}
		if (!ch) {
			r->unknown++;
			ch = '.';
		}
		r->tile[AT(x, z)] = ch;
	}
	if (r->norder)
		carpet_patches(r);
	return true;
}

static bool add_prop(struct room_reading *r, const char *kind, int x, int z, char face, double shift, bool shifted)
{
	if (r->nprops == r->cap) {
		int cap = r->cap ? r->cap * 2 : 32;
		struct read_prop *p = realloc(r->props, (size_t)cap * sizeof *p);
		if (!p)
			return false;
		r->props = p;
		r->cap = cap;
	}
	r->props[r->nprops++] = (struct read_prop){ kind, x, z, face, shift, shifted };
	return true;
}

/* The wall a prop's box (lo, hi: the model's space) backs onto: its face, its floor cell, its place
 * along the wall from the cell's middle (the box's middle); false with no wall that has floor on one
 * side there. The wall lines tried are those nearest the box's two sides, one inside the box first. */
static bool wall_of(const struct room_reading *r, const double lo[3], const double hi[3], char *face, int *cx_,
                    int *cz_, double *shift)
{
	double x0 = lo[0], x1 = hi[0], n0 = -hi[2], n1 = -lo[2];
	bool ns = x1 - x0 >= n1 - n0;   /* wide along x: a wall to the north or south */
	double a0 = ns ? n0 : x0, a1 = ns ? n1 : x1;
	double lines[2] = { rint(a0 / 4) * 4, rint(a1 / 4) * 4 };
	int nl = lines[0] == lines[1] ? 1 : 2;
	if (nl == 2) {
		double k0 = a0 <= lines[0] && lines[0] <= a1 ? 0 : fmin(fabs(lines[0] - a0), fabs(lines[0] - a1));
		double k1 = a0 <= lines[1] && lines[1] <= a1 ? 0 : fmin(fabs(lines[1] - a0), fabs(lines[1] - a1));
		if (k1 < k0) {
			double t = lines[0];
			lines[0] = lines[1];
			lines[1] = t;
		}
	}
	double along = ns ? (x0 + x1) / 2 : (n0 + n1) / 2;
	int c = (int)floor(along / 4);
	for (int i = 0; i < nl; i++) {
		int l = (int)floor(lines[i] / 4);
		int fx = ns ? c : l - 1, fz = ns ? l - 1 : c;   /* the cell before the line (north or east of it) */
		int bx = ns ? c : l, bz = ns ? l : c;           /* the cell after it */
		if (on_floor(r, fx, fz) && !on_floor(r, bx, bz)) {
			*face = ns ? 'N' : 'E', *cx_ = fx, *cz_ = fz;
		} else if (on_floor(r, bx, bz) && !on_floor(r, fx, fz)) {
			*face = ns ? 'S' : 'W', *cx_ = bx, *cz_ = bz;
		} else {
			continue;
		}
		*shift = along - (c * 4 + 2);
		return true;
	}
	return false;
}

/* A mesh's name the prop's mesh name with a copy's number (digits) or nothing after it. */
static bool copy_of(const char *name, const char *mesh)
{
	size_t k = strlen(mesh);
	if (!name || strncmp(name, mesh, k))
		return false;
	for (const char *p = name + k; *p; p++)
		if (*p < '0' || *p > '9')
			return false;
	return true;
}

static bool read_mesh_props(struct room_reading *r)
{
	const struct pol *pol = r->pol;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		const struct pol_mesh *m = pol->meshes[i];
		const char *kind = NULL;
		for (size_t k = 0; m && k < sizeof mesh_props / sizeof mesh_props[0] && !kind; k++)
			if (mesh_props[k].family == r->family && copy_of(m->name, mesh_props[k].mesh))
				kind = mesh_props[k].kind;
		if (!kind)
			continue;
		double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
		bool any = false;
		for (uint32_t t = 0; t < m->nr_triangles; t++) {
			const struct pol_triangle *tr = &m->triangles[t];
			if (!tri_ok(m, tr))
				continue;
			for (int c = 0; c < 3; c++) {
				const float *p = m->vertices[tr->vert_index[c]].pos;
				for (int a = 0; a < 3; a++) {
					lo[a] = p[a] < lo[a] ? p[a] : lo[a];
					hi[a] = p[a] > hi[a] ? p[a] : hi[a];
				}
				any = true;
			}
		}
		char face;
		int x, z;
		double shift;
		if (!any || !wall_of(r, lo, hi, &face, &x, &z, &shift)) {
			r->missed++;
			continue;
		}
		bool shifted = fabs(shift) > 0.005;
		shift = shift < -2 ? -2 : shift > 2 ? 2 : shift;
		if (!add_prop(r, kind, x, z, face, round(shift * 1000) / 1000, shifted))
			return false;
	}
	return true;
}

/* The Building's wall squares that are props, from its base mesh's walls: each upright triangle's face
 * (the side of its floor cell it stands on, by the way it faces) and square, the last one's on a face. */
static bool read_square_props(struct room_reading *r)
{
	const struct pol_mesh *base = mesh_named(r->pol, "base");
	static const char faces[4] = { 'E', 'N', 'S', 'W' };
	if (!base)
		return true;
	for (uint32_t t = 0; t < base->nr_triangles; t++) {
		const struct pol_triangle *tr = &base->triangles[t];
		if (!tri_ok(base, tr))
			continue;
		double nrm[3] = { 0, 0, 0 }, ylo = 1e30, yhi = -1e30, cx = 0, cn = 0;
		for (int c = 0; c < 3; c++) {
			vec3 v;
			glm_vec3_copy((float *)tr->normals[c], v);
			float len = glm_vec3_norm(v);
			if (len > 1e-12f && isfinite(len))
				glm_vec3_scale(v, 1.f / len, v);
			else
				v[0] = 0, v[1] = 1, v[2] = 0;
			for (int a = 0; a < 3; a++)
				nrm[a] += v[a];
			const float *p = base->vertices[tr->vert_index[c]].pos;
			ylo = p[1] < ylo ? p[1] : ylo;
			yhi = p[1] > yhi ? p[1] : yhi;
			cx += p[0];
			cn -= p[2];
		}
		for (int a = 0; a < 3; a++)
			nrm[a] /= 3;
		if (fabs(nrm[1]) > 0.1 || ylo < -0.01 || yhi > 4.01)
			continue;
		cx /= 3;
		cn /= 3;
		int f, x, z;
		if (fabs(nrm[2]) > fabs(nrm[0])) {
			f = nrm[2] > 0 ? 1 : 2;   /* facing south (+z), it stands on its cell's north side */
			int line = (int)rint(cn / 4);
			x = (int)floor(cx / 4);
			z = f == 1 ? line - 1 : line;
		} else {
			f = nrm[0] < 0 ? 0 : 3;
			int line = (int)rint(cx / 4);
			x = f == 0 ? line - 1 : line;
			z = (int)floor(cn / 4);
		}
		if (!on_floor(r, x, z))
			continue;
		int col, row;
		tri_square(r->pol, base, tr, r->shift, 8, &col, &row);
		r->has_sq[AT(x, z)][f] = 1;
		r->sq[AT(x, z)][f][0] = (short)col;
		r->sq[AT(x, z)][f][1] = (short)row;
	}
	for (int x = 0; x < RC; x++)
		for (int z = 0; z < RC; z++)
			for (int f = 0; f < 4; f++) {
				if (!r->has_sq[AT(x, z)][f])
					continue;
				int col = r->sq[AT(x, z)][f][0], row = r->sq[AT(x, z)][f][1];
				const char *kind = NULL;
				for (size_t k = 0; k < sizeof square_props / sizeof square_props[0] && !kind; k++)
					if (square_props[k].col == col && square_props[k].row == row)
						kind = square_props[k].kind;
				if (!kind) {
					r->other += !(col == 3 && row == 0);
					continue;
				}
				if (!strcmp(kind, "double-door+"))
					continue;
				int px = x, pz = z;
				/* the pair's place is its west cell (a north or south face) or its south one (an east
				 * or west face): seen from the floor a south face's left half is its east cell's, an
				 * east face's its north cell's */
				if (!strcmp(kind, "double-door") && faces[f] == 'S')
					px--;
				else if (!strcmp(kind, "double-door") && faces[f] == 'E')
					pz--;
				if (!add_prop(r, kind, px, pz, faces[f], 0, false))
					return false;
			}
	return true;
}

struct text {
	char *s;
	size_t len, cap;
	bool failed;
};

static void put(struct text *t, const char *fmt, ...)
{
	va_list ap;
	for (;;) {
		size_t room = t->cap - t->len;
		va_start(ap, fmt);
		int k = vsnprintf(t->s ? t->s + t->len : NULL, t->s ? room : 0, fmt, ap);
		va_end(ap);
		if (k < 0) {
			t->failed = true;
			return;
		}
		if (t->s && (size_t)k < room) {
			t->len += (size_t)k;
			return;
		}
		size_t cap = (t->cap ? t->cap * 2 : 4096) + (size_t)k;
		char *s = realloc(t->s, cap);
		if (!s) {
			t->failed = true;
			return;
		}
		t->s = s;
		t->cap = cap;
	}
}

/* A prop's shift as a layout writes it (at most 3 decimals). */
static void number(char *out, size_t n, double v)
{
	snprintf(out, n, "%.3f", v);
	char *e = out + strlen(out) - 1;
	while (*e == '0')
		*e-- = 0;
	if (*e == '.')
		*e = 0;
	if (!strcmp(out, "-0"))
		snprintf(out, n, "0");
}

char *rb3d_room_layout(struct aar_archive *red, const char *path, int skin, bool props, struct rb3d_room_read *out,
                       char *err, size_t n)
{
	uint64_t t0 = SDL_GetPerformanceCounter();
	struct rb3d_room_read info = { .skin = skin, .own = rb3d_room_skin(path) };
	struct rq_layout_skin s;
	if (info.skin < 0)
		info.skin = info.own;
	if (info.skin < 0 || !rq_layout_skin(info.skin, &s)) {
		snprintf(err, n, "%s is none of the stock rooms of RQ MOD's skins: no skin to build it in", path);
		if (out)
			*out = info;
		return NULL;
	}
	struct pol *pol = game_model(red, path);
	if (!pol) {
		snprintf(err, n, "%s does not read from the game's archive", path);
		if (out)
			*out = info;
		return NULL;
	}
	struct room_reading *r = calloc(1, sizeof *r);
	if (!r) {
		pol_free(pol);
		snprintf(err, n, "out of memory");
		return NULL;
	}
	r->pol = pol;
	/* the room's own family reads its tiles and props; a skin of another family takes the cells alone */
	int own = info.own >= 0 ? family_of(info.own) : FAM_OTHER;
	r->family = family_of(info.skin) == own ? own : FAM_OTHER;
	const struct pol_mesh *walk = mesh_named(pol, "collision");
	char *result = NULL;
	struct text t = { 0 };
	if (!walk) {
		snprintf(err, n, "%s has no walk mesh (a mesh named collision)", path);
		goto done;
	}
	for (uint32_t i = 0; i < walk->nr_triangles; i++) {
		const struct pol_triangle *tr = &walk->triangles[i];
		if (!walk_tri_ok(walk, tr))
			continue;
		double cx = 0, cz = 0;
		for (int c = 0; c < 3; c++) {
			cx += walk->vertices[tr->vert_index[c]].pos[0];
			cz += walk->vertices[tr->vert_index[c]].pos[2];
		}
		int x = (int)floor(cx / 3 / 4), z = (int)floor(-cz / 3 / 4);
		if (in_grid(x, z))
			r->floor[AT(x, z)] = 1;
	}
	int x0 = RC, x1 = -1, z0 = RC, z1 = -1;
	for (int z = 0; z < RC; z++)
		for (int x = 0; x < RC; x++)
			if (r->floor[AT(x, z)]) {
				info.floor++;
				r->tile[AT(x, z)] = '.';
				x0 = x < x0 ? x : x0;
				x1 = x > x1 ? x : x1;
				z0 = z < z0 ? z : z0;
				z1 = z > z1 ? z : z1;
			}
	if (!info.floor) {
		snprintf(err, n, "%s has no floor cell on the game's grid", path);
		goto done;
	}
	if (!floor_tiles(r, err, n))
		goto done;
	if (props && (r->family == FAM_CASTLE || r->family == FAM_MALGRID || r->family == FAM_BUILDING)) {
		if (!read_mesh_props(r) || (r->family == FAM_BUILDING && !read_square_props(r))) {
			snprintf(err, n, "out of memory");
			goto done;
		}
	}
	/* a start, as RQ MOD takes no room without one: the floor cell nearest the cells' middle, facing north */
	int sx = -1, sz = -1;
	double best = 1e30, mx = (x0 + x1) / 2.0, mz = (z0 + z1) / 2.0;
	for (int z = z0; z <= z1; z++)
		for (int x = x0; x <= x1; x++) {
			double dd = (x - mx) * (x - mx) + (z - mz) * (z - mz);
			if (r->floor[AT(x, z)] && dd < best) {
				best = dd;
				sx = x;
				sz = z;
			}
		}
	info.start_x = sx;
	info.start_z = sz;
	/* the layout, as a creator writes one: its cells a row a line, its props one a line */
	bool used[128] = { false };
	put(&t, "{\n  \"skin\": \"%s\",\n  \"at\": [%d, %d],\n  \"start\": [%d, %d, \"N\"],\n  \"cells\": [\n", s.name,
	    x0, z1, sx, sz);
	for (int z = z1; z >= z0; z--) {
		put(&t, "    \"");
		for (int x = x0; x <= x1; x++) {
			char ch = r->floor[AT(x, z)] ? r->tile[AT(x, z)] : '#';
			used[(unsigned char)ch & 127] = true;
			info.tiles += r->floor[AT(x, z)] && ch != '.';
			put(&t, "%c", ch);
		}
		put(&t, "\"%s\n", z > z0 ? "," : "");
	}
	put(&t, "  ]");
	const struct tile_name *names = r->family == FAM_CASTLE ? castle_names : r->family == FAM_MALGRID ? malgrid_names
	                              : r->family == FAM_BUILDING ? building_names : NULL;
	size_t nnames = r->family == FAM_CASTLE ? sizeof castle_names / sizeof castle_names[0]
	              : r->family == FAM_MALGRID ? sizeof malgrid_names / sizeof malgrid_names[0]
	              : r->family == FAM_BUILDING ? sizeof building_names / sizeof building_names[0] : 0;
	int ntiles = 0;
	for (const char *c = CARPET_CHARS; *c && r->family == FAM_CASTLE; c++)
		if (used[(unsigned char)*c])
			put(&t, "%s\"%c\": \"carpet\"", ntiles++ ? ", " : ",\n  \"tiles\": { ", *c);
	for (size_t k = 0; k < nnames; k++)
		if (used[(unsigned char)names[k].ch])
			put(&t, "%s\"%c\": \"%s\"", ntiles++ ? ", " : ",\n  \"tiles\": { ", names[k].ch, names[k].name);
	if (ntiles)
		put(&t, " }");
	if (r->nprops) {
		put(&t, ",\n  \"props\": [\n");
		for (int i = 0; i < r->nprops; i++) {
			const struct read_prop *p = &r->props[i];
			put(&t, "    { \"kind\": \"%s\", \"at\": [%d, %d], \"face\": \"%c\"", p->kind, p->x, p->z, p->face);
			if (p->shifted) {
				char num[32];
				number(num, sizeof num, p->shift);
				put(&t, ", \"shift\": %s", num);
			}
			put(&t, " }%s\n", i + 1 < r->nprops ? "," : "");
		}
		put(&t, "  ]");
	}
	put(&t, "\n}\n");
	if (t.failed) {
		snprintf(err, n, "out of memory");
		goto done;
	}
	result = t.s;
	t.s = NULL;
	info.x0 = x0;
	info.z0 = z0;
	info.w = x1 - x0 + 1;
	info.h = z1 - z0 + 1;
	info.unknown = r->unknown;
	info.patches = r->patches;
	info.crowded = r->crowded;
	info.props = r->nprops;
	info.missed = r->missed;
	info.other = r->other;
done:
	free(t.s);
	free(r->props);
	free(r);
	pol_free(pol);
	info.ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	if (out)
		*out = info;
	return result;
}

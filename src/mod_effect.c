/* An effect file of a mod's own (rq.battle.effect, RQ MOD 2.77.0): a JSON file of objects (pictures
 * facing the camera, models, shakes of the camera) read and checked by the copy of RQ MOD's reader
 * (core/3d/rq_effect.c), as RQ MOD reads one at its Lua call, for the 3D tab and --check-model.
 *
 *   rance-browser --check-model FILE.json [--game DIR] [--out FILE.json]
 *       a .json whose top level has "objects" (or any .json in a folder named effects) read as an
 *       effect file: its problems (errors: RQ MOD refuses it; notes), what it has, the bones it names
 *       and the Lua lines; with the game's folder, also played on the Cockroach in a fight on the
 *       Cave's background by the fight's camera, every frame from its first to its last drawn. Exit 0
 *       when RQ MOD takes it, 3 when it refuses it, 1 when it could not be checked.
 *
 * The files it names are read from the mod's folder (the nearest folder above it with a mod.json), so
 * its problems name them as RQ MOD's log does ("effects/spark.png"); without one, from its own
 * folder. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/file.h"
#include "cJSON.h"

#include "browser.h"
#include "lua_lines.h"

static bool name_ends(const char *path, const char *end)
{
	size_t a = strlen(path), b = strlen(end);
	return a >= b && !strcasecmp(path + a - b, end);
}

/* The whole file (UTF-8 path) with a 0 after it, when it holds at most max bytes; NULL else. */
static char *read_all(const char *path, size_t max, size_t *size, bool *too_big)
{
	*too_big = false;
	FILE *f = file_open_utf8(path, "rb");
	if (!f)
		return NULL;
	char *data = NULL;
	long long len = -1;
	if (!_fseeki64(f, 0, SEEK_END))
		len = _ftelli64(f);
	if (len > (long long)max)
		*too_big = true;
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

static bool in_effects_folder(const char *path)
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
	return end - start == 7 && !strncasecmp(start, "effects", 7);
}

bool mod_effect_is_effect(const char *path)
{
	if (!name_ends(path, ".json"))
		return false;
	size_t size = 0;
	bool big;
	char *text = read_all(path, 4u << 20, &size, &big);
	if (!text)
		return in_effects_folder(path);
	const char *start = text;
	if (size >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
		start += 3;
	cJSON *j = cJSON_Parse(start);
	/* one that is not JSON by the words it holds, so the reader says where it breaks */
	bool yes = cJSON_IsObject(j) ? cJSON_GetObjectItemCaseSensitive(j, "objects") != NULL &&
	           !cJSON_GetObjectItemCaseSensitive(j, "cells") && !cJSON_GetObjectItemCaseSensitive(j, "base")
	         : in_effects_folder(path) ||
	           (strstr(start, "\"objects\"") && !strstr(start, "\"cells\"") && !strstr(start, "\"base\""));
	cJSON_Delete(j);
	free(text);
	return yes;
}

#ifndef RB_3D

bool mod_effect_open(const char *path, struct mod_effect *out, char *why, size_t n)
{
	(void)path;
	memset(out, 0, sizeof *out);
	snprintf(why, n, "this build has no 3D view");
	return false;
}

void mod_effect_free(struct mod_effect *m)
{
	(void)m;
}

const char *mod_effect_bone(const struct mod_effect *m, int i)
{
	(void)m;
	(void)i;
	return "";
}

int run_check_effect(const char *dir, const char *file, const char *out_path)
{
	(void)dir;
	(void)file;
	(void)out_path;
	fprintf(stderr, APP_EXE ": --check-model: this build has no 3D view\n");
	return 1;
}

#else

#include <SDL.h>

#include "rb3d.h"
#include "rq_glb.h"
#include "rq_effect.h"

/* The folder the files an effect names are read from (UTF-8): its mod's, or its own. */
struct fx_host {
	const char *root;
};

/* A file of the mod's folder by its path there, as RQ MOD's sandbox reads one for an effect, with the
 * same words when it cannot. */
static void *fx_mod_file(void *ctx, const char *path, size_t *size, char *why, size_t why_len)
{
	const struct fx_host *h = ctx;
	char full[2600];
	snprintf(full, sizeof full, "%s%s%s", h->root, h->root[0] ? "\\" : "", path);
	for (char *p = full; *p; p++)
		if (*p == '/')
			*p = '\\';
	bool big;
	size_t len = 0;
	char *data = read_all(full, RQ_GLB_MAX_FILE, &len, &big);
	if (data) {
		*size = len;
		return data;
	}
	if (why) {
		FILE *f = big ? NULL : file_open_utf8(full, "rb");
		if (big)
			snprintf(why, why_len, "the file is larger than %d MB", (int)(RQ_GLB_MAX_FILE / 1048576u));
		else if (f)
			snprintf(why, why_len, "the file cannot be read");
		else
			snprintf(why, why_len, "not found in the mod folder");
		if (f)
			fclose(f);
	}
	return NULL;
}

static void add_problem(struct mod_effect *m, bool error, const char *text)
{
	m->problems = xrealloc(m->problems, (m->nproblems + 1) * sizeof *m->problems);
	m->problems[m->nproblems].error = error;
	m->problems[m->nproblems].text = xstrdup(text);
	m->nproblems++;
	if (error)
		m->nerrors++;
}

static const char *fx_base_name(const char *path)
{
	const char *b = path;
	for (const char *c = path; *c; c++)
		if (*c == '/' || *c == '\\')
			b = c + 1;
	return b;
}

bool mod_effect_open(const char *path, struct mod_effect *out, char *why, size_t n)
{
	memset(out, 0, sizeof *out);
	size_t size = 0;
	bool big;
	/* read whole up to 4 MB: the reader refuses one over its 256 KB in its words */
	char *text = read_all(path, 4u << 20, &size, &big);
	if (!text) {
		snprintf(why, n, big ? "%s is larger than 4 MB: an effect file is at most 256 KB" : "%s cannot be read", path);
		return false;
	}
	out->path = xstrdup(path);
	out->name = xstrdup(fx_base_name(path));
	out->stem = xstrdup(out->name);
	char *dot = strrchr(out->stem, '.');
	if (dot)
		*dot = 0;
	out->bytes = size;
	out->stamp = win_file_stamp(path);

	/* its mod's folder, so it and the files it names are named from there, as RQ MOD names them */
	char root[2048], rel[1024];
	if (rb3d_mod_folder_of(path, root, sizeof root, rel, sizeof rel)) {
		out->mod_folder = true;
	} else {
		snprintf(root, sizeof root, "%s", path);
		char *s = (char *)fx_base_name(root);
		if (s > root)
			s[-1] = 0;
		else
			root[0] = 0;
		snprintf(rel, sizeof rel, "%s", out->name);
	}
	out->rel = xstrdup(rel);
	struct fx_host h = { root };
	struct rq_effect_host host = { &h, fx_mod_file };
	struct rq_glb_report rep = { 0 };
	uint64_t t0 = SDL_GetPerformanceCounter();
	out->e = rq_effect_read(text, size, rel, &host, &rep);
	out->ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
	free(text);
	for (int i = 0; i < rep.nproblems; i++)
		add_problem(out, rep.problems[i].error, rep.problems[i].text);
	rq_glb_report_free(&rep);
	if (out->e) {
		struct rq_effect_info in;
		rq_effect_info(out->e, &in);
		out->objects = in.objects;
		out->billboards = in.billboards;
		out->models = in.models;
		out->shakes = in.shakes;
		out->particles = in.particles;
		out->pictures = in.pictures;
		out->model_files = in.model_files;
		out->first = in.first;
		out->last = in.last;
		out->bones = in.bones;
		out->files_bytes = in.bytes;
		out->play_bone = in.play_bone;
	}
	return true;
}

void mod_effect_free(struct mod_effect *m)
{
	if (!m)
		return;
	if (m->e)
		rq_effect_free(m->e);
	for (int i = 0; i < m->nproblems; i++)
		free(m->problems[i].text);
	free(m->problems);
	free(m->path);
	free(m->name);
	free(m->stem);
	free(m->rel);
	memset(m, 0, sizeof *m);
}

const char *mod_effect_bone(const struct mod_effect *m, int i)
{
	const char *b = m && m->e ? rq_effect_bone(m->e, i) : NULL;
	return b ? b : "";
}

static void effect_id(const struct mod_effect *m, char *out, size_t n)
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
		snprintf(out, n, "effect");
}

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

static void num_text(double v, char *out, size_t n)
{
	for (int digits = 1; digits <= 9; digits++) {
		snprintf(out, n, "%.*g", digits, v);
		if ((float)strtod(out, NULL) == (float)v)
			return;
	}
}

void mod_effect_lines(const struct mod_effect *m, const char *bone, const float *at, char *def, size_t dn, char *play,
                      size_t pn)
{
	char id[128], file[700];
	effect_id(m, id, sizeof id);
	lua_text(m->name ? m->name : "", file, sizeof file);
	snprintf(def, dn, LUA_BATTLE_EFFECT, id, file);
	if (at) {
		char x[40], y[40], z[40];
		num_text(at[0], x, sizeof x);
		num_text(at[1], y, sizeof y);
		num_text(at[2], z, sizeof z);
		snprintf(play, pn, LUA_PLAY_EFFECT_AT, id, x, y, z);
		return;
	}
	char part[400] = "";
	if (bone && bone[0]) {
		char b[300];
		lua_text(bone, b, sizeof b);
		snprintf(part, sizeof part, LUA_FX_BONE, b);
	}
	snprintf(play, pn, LUA_PLAY_EFFECT_ON, id, 2, part);
}

/* ---- --check-model on an effect file ---- */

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

/* The monster an effect is drawn on (the Cockroach) and the fight it stands in (the Cave's). */
#define FX_MONSTER "gokiburi"
#define FX_FIGHT "bgA_00_douk"

/* Whether a bone's name says head (any case), or 頭. */
static bool head_bone(const char *name)
{
	for (const char *c = name; *c; c++)
		if (!strncasecmp(c, "head", 4))
			return true;
	return strstr(name, "\xe9\xa0\xad") != NULL;
}

static int json_int(const cJSON *o, const char *key)
{
	const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, key);
	return cJSON_IsNumber(v) ? v->valueint : 0;
}

/* The effect played on the Cockroach in a fight by the fight's camera, every frame from its first to
 * its last drawn, its places named "" on the Cockroach's head (its first bone when none says head);
 * the counts in o, false with the first failure in err. */
static bool draw_effect(const char *dir, const struct mod_effect *m, cJSON *o, char *err, size_t n, char *skipped,
                        size_t sn)
{
	if (!game_open(dir)) {
		snprintf(skipped, sn, "the game in %.400s did not open: %.700s", dir, G.errors);
		return true;
	}
	static struct rb3d_list l;
	if (!G.h.red || !rb3d_list_read(G.h.red, G.dir, NULL, 0, &l)) {
		snprintf(skipped, sn, "%s has no 3D models (no Data\\ReignData.red)", G.title);
		return true;
	}
	int k = rb3d_list_find(&l, RB3D_CHARA, FX_MONSTER), b = rb3d_list_find(&l, RB3D_BG, FX_FIGHT);
	if (k < 0 || b < 0) {
		snprintf(skipped, sn, "%s has no model %s or no fight background %s (Rance Quest's)", G.title, FX_MONSTER,
		         FX_FIGHT);
		return true;
	}
	SDL_Window *win;
	SDL_GLContext gl;
	char why[600] = "";
	if (!open_gl(&win, &gl, why, sizeof why)) {
		snprintf(skipped, sn, "no OpenGL window for the 3D code: %s", why);
		return true;
	}
	bool ok = true;
	struct rb3d_view *v = rb3d_view_new(G.f.red, 256, 192, why, sizeof why);
	if (!v) {
		snprintf(skipped, sn, "%s", why);
	} else {
		ok = rb3d_view_load(v, l.m[k].path, err, n) && rb3d_view_fight(v, l.m[b].path, 1, NULL, true, 0, err, n);
		/* the bone the play names: the head's, as a mod plays one on a monster's head */
		char **bones = NULL;
		int nb = ok ? rb3d_view_bones(v, &bones) : 0;
		const char *bone = NULL;
		for (int i = 0; i < nb && !bone; i++)
			if (head_bone(bones[i]))
				bone = bones[i];
		if (!bone && nb)
			bone = bones[0];
		cJSON *missing = cJSON_AddArrayToObject(o, "bones_missing");
		for (int i = 0; ok && i < m->bones; i++) {
			const char *name = rq_effect_bone(m->e, i);
			bool has = false;
			for (int j = 0; j < nb && !has; j++)
				has = !strcmp(bones[j], name);
			if (!has)
				cJSON_AddItemToArray(missing, cJSON_CreateString(name));
		}
		uint64_t t0 = SDL_GetPerformanceCounter();
		if (ok)
			ok = rb3d_view_effect(v, m->e, m->play_bone ? bone : NULL, NULL, err, n);
		double build = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency();
		int first = 0, last = -1, frames = 0;
		if (ok && rb3d_view_effect_range(v, &first, &last)) {
			struct rb3d_draw d;
			rb3d_draw_default(&d, RB3D_CHARA);
			d.fight_camera = true;
			for (int f = first; ok && f <= last; f++) {
				rb3d_view_effect_seek(v, (float)f);
				ok = rb3d_view_draw(v, 0, &d, err, n);
				frames += ok;
			}
		}
		cJSON_AddStringToObject(o, "monster", FX_MONSTER);
		cJSON_AddStringToObject(o, "fight_background", FX_FIGHT);
		if (m->play_bone && bone)
			cJSON_AddStringToObject(o, "bone", bone);
		cJSON_AddNumberToObject(o, "frames_drawn", frames);
		cJSON_AddNumberToObject(o, "build_ms", build);
		for (int i = 0; i < nb; i++)
			free(bones[i]);
		free(bones);
		rb3d_view_free(v);
	}
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return ok;
}

int run_check_effect(const char *dir, const char *file, const char *out_path)
{
	struct mod_effect m;
	char why[1200];
	if (!mod_effect_open(file, &m, why, sizeof why)) {
		fprintf(stderr, APP_EXE ": %s\n", why);
		return 1;
	}
	cJSON *root = cJSON_CreateObject();
	cJSON_AddNumberToObject(root, "format", 1);
	cJSON_AddStringToObject(root, "browser", BROWSER_VERSION);
	cJSON_AddStringToObject(root, "file", m.name);
	cJSON_AddStringToObject(root, "path", m.rel);
	cJSON_AddBoolToObject(root, "mod_folder", m.mod_folder);
	cJSON_AddNumberToObject(root, "bytes", (double)m.bytes);
	cJSON_AddStringToObject(root, "read_as", "effect");
	cJSON *probs = cJSON_AddArrayToObject(root, "problems");
	for (int i = 0; i < m.nproblems; i++) {
		printf("%s: %s\n", m.problems[i].error ? "error" : "note", m.problems[i].text);
		cJSON *p = cJSON_CreateObject();
		cJSON_AddBoolToObject(p, "error", m.problems[i].error);
		cJSON_AddStringToObject(p, "text", m.problems[i].text);
		cJSON_AddItemToArray(probs, p);
	}
	int errors = m.nerrors, notes = m.nproblems - m.nerrors;
	if (m.e) {
		const struct mod_effect *in = &m;
		cJSON *fo = cJSON_AddObjectToObject(root, "effect");
		cJSON_AddNumberToObject(fo, "objects", in->objects);
		cJSON_AddNumberToObject(fo, "billboards", in->billboards);
		cJSON_AddNumberToObject(fo, "models", in->models);
		cJSON_AddNumberToObject(fo, "shakes", in->shakes);
		cJSON_AddNumberToObject(fo, "particles", in->particles);
		cJSON_AddNumberToObject(fo, "pictures", in->pictures);
		cJSON_AddNumberToObject(fo, "model_files", in->model_files);
		cJSON_AddNumberToObject(fo, "first", in->first);
		cJSON_AddNumberToObject(fo, "last", in->last);
		cJSON_AddNumberToObject(fo, "files_bytes", (double)in->files_bytes);
		cJSON_AddBoolToObject(fo, "play_bone", in->play_bone);
		cJSON_AddNumberToObject(fo, "read_ms", m.ms);
		cJSON *bo = cJSON_AddArrayToObject(fo, "bones");
		for (int i = 0; i < in->bones; i++)
			cJSON_AddItemToArray(bo, cJSON_CreateString(rq_effect_bone(m.e, i)));
		printf("as an effect: %d %s (%d %s, %d %s, %d %s), %d %s, %d %s and %d %s (%.0f KB), frames %d to %d "
		       "(%.2f s at 30 a second)\n", in->objects, in->objects == 1 ? "object" : "objects", in->billboards,
		       in->billboards == 1 ? "billboard" : "billboards", in->models, in->models == 1 ? "model" : "models",
		       in->shakes, in->shakes == 1 ? "shake" : "shakes", in->particles,
		       in->particles == 1 ? "particle" : "particles", in->pictures, in->pictures == 1 ? "picture" : "pictures",
		       in->model_files, in->model_files == 1 ? "model file" : "model files", (double)in->files_bytes / 1024.0,
		       in->first, in->last, (in->last - in->first) / 30.0);
		if (in->bones || in->play_bone) {
			printf("bones it names:");
			for (int i = 0; i < in->bones; i++)
				printf("%s %s", i ? "," : "", rq_effect_bone(m.e, i));
			printf("%s%s\n", in->bones ? "" : " none", in->play_bone ? " (and \"\": the bone the play names)" : "");
		}
		char def[900], play[900];
		mod_effect_lines(&m, NULL, NULL, def, sizeof def, play, sizeof play);
		printf("as a Lua line: %s\n", def);
		printf("played: %s\n", play);
		cJSON_AddStringToObject(fo, "lua", def);
		cJSON_AddStringToObject(fo, "play", play);
		cJSON *dj = cJSON_AddObjectToObject(root, "drawn");
		if (!dir) {
			cJSON_AddStringToObject(dj, "skipped", "no game folder");
			printf("not drawn: no game folder (give it with --game DIR)\n");
		} else {
			char err[1200] = "", skipped[1200] = "";
			if (!draw_effect(dir, &m, dj, err, sizeof err, skipped, sizeof skipped)) {
				char text[1400];
				snprintf(text, sizeof text, "the 3D view could not play what RQ MOD's reader took: %s", err);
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
				const cJSON *bone = cJSON_GetObjectItemCaseSensitive(dj, "bone");
				const cJSON *miss = cJSON_GetObjectItemCaseSensitive(dj, "bones_missing");
				const cJSON *ms = cJSON_GetObjectItemCaseSensitive(dj, "build_ms");
				printf("drawn: %d frames on the Cockroach (" FX_MONSTER ") in a fight on " FX_FIGHT
				       " by the fight's camera%s%s, built in %.1f ms\n", json_int(dj, "frames_drawn"),
				       cJSON_IsString(bone) ? ", the play's bone " : "", cJSON_IsString(bone) ? bone->valuestring : "",
				       cJSON_IsNumber(ms) ? ms->valuedouble : 0.0);
				for (int i = 0; cJSON_IsArray(miss) && i < cJSON_GetArraySize(miss); i++)
					printf("drawn: the Cockroach has no bone %s: those places are drawn at its place, as in the "
					       "game\n", cJSON_GetArrayItem(miss, i)->valuestring);
			}
		}
	}
	cJSON_AddNumberToObject(root, "errors", errors);
	cJSON_AddNumberToObject(root, "notes", notes);
	cJSON_AddBoolToObject(root, "taken", errors == 0);
	if (errors)
		printf("%s: RQ MOD refuses it as an effect: %d %s, %d %s\n", m.name, errors, errors == 1 ? "error" : "errors",
		       notes, notes == 1 ? "note" : "notes");
	else if (notes)
		printf("%s: RQ MOD takes it as an effect, with %d %s\n", m.name, notes, notes == 1 ? "note" : "notes");
	else
		printf("%s: RQ MOD takes it as an effect\n", m.name);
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
	mod_effect_free(&m);
	fflush(stdout);
	return code;
}

#endif /* RB_3D */

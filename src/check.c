/* rance-browser --check: opens every archive and reads a sample of each kind, the way the tabs do
 * (every Flash file played, every 3D model drawn in a hidden window and its motions played), then
 * prints the counts as JSON (exit 1 when something failed), for a script to compare with each tested
 * game's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/cg.h"
#include "system4/file.h"
#include "swf.h"
#include "swf_check.h"
#include "rq_pixels.h"
#include "cJSON.h"

#include "browser.h"

extern const int rq_lua_lines_checked;

static cJSON *failures;

static void fail(const char *fmt, const char *what, int n)
{
	char buf[512];
	snprintf(buf, sizeof buf, fmt, what, n);
	cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
}

/* The first, the middle and the last entry of a range. */
static int sample(int lo, int hi, int k)
{
	return k == 0 ? lo : k == 1 ? (lo + hi) / 2 : hi;
}

static cJSON *check_cgs(void)
{
	cJSON *o = cJSON_CreateObject();
	int decoded = 0;
	cJSON *folders = cJSON_AddArrayToObject(o, "folders");
	for (int f = 0; f < G.ncg_folders; f++) {
		int lo = -1, hi = -1;
		for (int i = 0; i < G.ncg; i++)
			if (G.cgs[i].folder == f) {
				if (lo < 0) lo = i;
				hi = i;
			}
		cJSON *fo = cJSON_CreateObject();
		cJSON_AddStringToObject(fo, "name", G.cg_folders[f].jp);
		cJSON_AddStringToObject(fo, "label", G.cg_folders[f].en);
		cJSON_AddNumberToObject(fo, "count", G.cg_folders[f].count);
		cJSON_AddItemToArray(folders, fo);
		if (lo < 0)
			continue;
		int last = -1;
		for (int k = 0; k < 3; k++) {
			int i = sample(lo, hi, k);
			/* the middle of a folder may fall on another folder's entry: find this one's */
			while (i <= hi && G.cgs[i].folder != f)
				i++;
			if (i > hi || i == last)
				continue;
			last = i;
			struct cg *cg = game_load_cg(&G.h, i);
			if (cg && cg->pixels && cg->metrics.w > 0)
				decoded++;
			else
				fail("%s %d could not be read", "CG", G.cgs[i].no);
			if (cg)
				cg_free(cg);
		}
	}
	cJSON_AddNumberToObject(o, "count", G.ncg);
	cJSON_AddNumberToObject(o, "decoded", decoded);
	return o;
}

static cJSON *check_flash(void)
{
	cJSON *o = cJSON_CreateObject();
	int counts[FLASH_NFOLDERS] = { 0 }, decoded = 0, bitmaps = 0, sounds = 0;
	for (int i = 0; i < G.nflash; i++)
		counts[G.flash[i].folder]++;
	for (int f = 0; f < FLASH_NFOLDERS; f++) {
		if (counts[f])
			cJSON_AddNumberToObject(o, flash_folder_names[f], counts[f]);
		int lo = -1, hi = -1;
		for (int i = 0; i < G.nflash; i++)
			if (G.flash[i].folder == f) {
				if (lo < 0) lo = i;
				hi = i;
			}
		if (lo < 0)
			continue;
		int last = -1;
		for (int k = 0; k < 3; k++) {
			int i = sample(lo, hi, k);
			if (i == last)
				continue;
			last = i;
			size_t size = 0;
			uint8_t *raw = game_read_flash(&G.h, i, &size);
			struct swf *swf = raw ? aff_load(raw, size) : NULL;
			if (!swf) {
				fail("Flash %s (%d) could not be read", G.flash[i].base, i);
			} else {
				decoded++;
				for (struct swf_tag *t = swf->tags; t; t = t->next) {
					if (t->type == TAG_DEFINE_BITS_LOSSLESS || t->type == TAG_DEFINE_BITS_LOSSLESS2)
						bitmaps++;
					else if (t->type == TAG_DEFINE_SOUND)
						sounds++;
				}
				swf_free(swf);
			}
			free(raw);
		}
	}
	cJSON_AddNumberToObject(o, "count", G.nflash);
	cJSON_AddNumberToObject(o, "decoded", decoded);
	cJSON_AddNumberToObject(o, "bitmaps_in_decoded", bitmaps);
	cJSON_AddNumberToObject(o, "sounds_in_decoded", sounds);

	/* Every file by the engine's rules (swf_check.c), then played to its last frame as the Flash
	 * tab plays it, and back to its first. */
	int plays = 0, warned = 0, played = 0, back = 0, frames = 0, started = 0, jumps = 0, most = 0;
	for (int i = 0; i < G.nflash; i++) {
		size_t size = 0;
		uint8_t *raw = game_read_flash(&G.h, i, &size);
		if (!raw) {
			fail("Flash %s (%d) could not be read", G.flash[i].base, i);
			continue;
		}
		struct swfc c;
		int code = 3;
		struct fplay *p = fplay_open(raw, size, &c, &code);
		if (code == 0)
			plays++;
		else
			fail("Flash %s (%d): the engine's rules refuse it", G.flash[i].base, i);
		if (c.warnings)
			warned++;
		if (p) {
			int n = fplay_frames(p);
			for (int k = 1; k <= n + 8 && fplay_frame(p) < n; k++) {
				fplay_seek(p, k);
				if (fplay_objects(p) > most)
					most = fplay_objects(p);
			}
			if (fplay_frame(p) == n)
				played++;
			else
				fail("Flash %s (%d) did not play to its last frame", G.flash[i].base, i);
			frames += fplay_frame(p);
			started += fplay_started(p);
			jumps += fplay_jumps(p);
			if (fplay_seek(p, 1), fplay_frame(p) == 1)
				back++;
			fplay_close(p);
		} else if (code == 0) {
			fail("Flash %s (%d): the player did not open it", G.flash[i].base, i);
		}
		swfc_free(&c);
		free(raw);
	}
	cJSON_AddNumberToObject(o, "checked", G.nflash);
	cJSON_AddNumberToObject(o, "plays", plays);
	cJSON_AddNumberToObject(o, "with_warnings", warned);
	cJSON_AddNumberToObject(o, "played", played);
	cJSON_AddNumberToObject(o, "back_to_first", back);
	cJSON_AddNumberToObject(o, "frames_played", frames);
	cJSON_AddNumberToObject(o, "sounds_started", started);
	cJSON_AddNumberToObject(o, "jumps", jumps);
	cJSON_AddNumberToObject(o, "most_objects", most);
	return o;
}

static cJSON *check_music(void)
{
	cJSON *o = cJSON_CreateObject();
	int loops = 0, loops_ok = 0, probed = 0;
	for (int i = 0; i < G.nmusic; i++) {
		struct audio_entry *a = &G.music[i];
		size_t size = 0;
		uint8_t *data = game_read_audio(G.h.ba, a->no, &size);
		int64_t frames = 0;
		/* the first track is decoded to its end, the others read their header */
		if (data && player_probe(data, size, i == 0, &frames, NULL, NULL))
			probed++;
		else
			fail("%s %d could not be read", "music", a->no);
		if (a->has_loop) {
			loops++;
			if (a->loop_start >= 0 && a->loop_start < a->loop_end && a->loop_end <= frames + 1)
				loops_ok++;
			else if (a->loop_end > 0 || a->loop_start > 0)
				fail("%s %d: its loop is outside the track", "music", a->no);
			else
				loops_ok++;   /* 0, 0: the whole track */
		}
		free(data);
	}
	int named = 0;
	for (int i = 0; i < G.nmusic; i++)
		if (G.music[i].name)
			named++;
	cJSON_AddNumberToObject(o, "count", G.nmusic);
	cJSON_AddNumberToObject(o, "read", probed);
	cJSON_AddNumberToObject(o, "loops", loops);
	cJSON_AddNumberToObject(o, "loops_ok", loops_ok);
	cJSON_AddNumberToObject(o, "named", named);
	return o;
}

static cJSON *check_sounds(void)
{
	cJSON *o = cJSON_CreateObject();
	int probed = 0;
	for (int i = 0; i < G.nsounds; i++) {
		size_t size = 0;
		uint8_t *data = game_read_audio(G.h.wa, G.sounds[i].no, &size);
		if (data && player_probe(data, size, i == 0 || i == G.nsounds - 1, NULL, NULL, NULL))
			probed++;
		else
			fail("%s %d could not be read", "sound", G.sounds[i].no);
		free(data);
	}
	cJSON_AddNumberToObject(o, "count", G.nsounds);
	cJSON_AddNumberToObject(o, "read", probed);
	return o;
}

/* The voices: many (Rance 03 has 17,913), so the first, middle and last of each folder are read,
 * and the count by folder. */
static cJSON *check_voices(void)
{
	cJSON *o = cJSON_CreateObject();
	cJSON *folders = cJSON_CreateObject();
	int probed = 0;
	for (int first = 0; first < G.nvoices;) {
		const char *f = G.voices[first].folder ? G.voices[first].folder : "(top)";
		int last = first;
		while (last + 1 < G.nvoices && !strcmp(G.voices[last + 1].folder ? G.voices[last + 1].folder : "(top)", f))
			last++;
		cJSON_AddNumberToObject(folders, f, last - first + 1);
		int pick[3] = { first, (first + last) / 2, last };
		for (int k = 0; k < 3; k++) {
			if (k && pick[k] == pick[k - 1])
				continue;
			size_t size = 0;
			uint8_t *data = game_read_audio(G.h.voice, G.voices[pick[k]].no, &size);
			if (data && player_probe(data, size, false, NULL, NULL, NULL))
				probed++;
			else
				fail("%s %d could not be read", "voice", G.voices[pick[k]].shown_no);
			free(data);
		}
		first = last + 1;
	}
	cJSON_AddItemToObject(o, "folders", folders);
	cJSON_AddNumberToObject(o, "count", G.nvoices);
	cJSON_AddNumberToObject(o, "read", probed);
	return o;
}

/* A set of pictures (3D textures, other pictures, dungeon textures): its count by folder, and the
 * first, middle and last picture of each folder decoded. */
static cJSON *check_set(int kind)
{
	struct pic_set *s = &G.sets[kind];
	cJSON *o = cJSON_CreateObject();
	int decoded = 0;
	cJSON *folders = cJSON_AddObjectToObject(o, "folders");
	for (int f = 0; f < s->nfolders; f++) {
		if (!s->counts[f])
			continue;
		cJSON_AddNumberToObject(folders, s->folders[f], s->counts[f]);
		int lo = -1, hi = -1;
		for (int i = 0; i < s->n; i++)
			if (s->e[i].folder == f) {
				if (lo < 0) lo = i;
				hi = i;
			}
		int last = -1;
		for (int k = 0; k < 3; k++) {
			int i = sample(lo, hi, k);
			while (i <= hi && s->e[i].folder != f)
				i++;
			if (i > hi || i == last)
				continue;
			last = i;
			struct cg *cg = game_load_pic(&G.h, kind, i);
			if (cg && cg->metrics.w > 0)
				decoded++;
			else
				fail("%s could not be read (%d)", s->e[i].path, i);
			if (cg)
				cg_free(cg);
		}
	}
	cJSON_AddNumberToObject(o, "count", s->n);
	cJSON_AddNumberToObject(o, "decoded", decoded);
	return o;
}

#ifdef RB_3D
#include <SDL.h>
#include "rb3d.h"

static void fail_3d(void *ctx, const char *text)
{
	(void)ctx;
	cJSON_AddItemToArray(failures, cJSON_CreateString(text));
}

/* The model at path loaded and drawn on its rest pose, from where the 3D tab first shows a monster:
 * its RGBA, or NULL with why. */
static uint8_t *load_and_draw(struct rb3d_view *v, const char *path, int *w, int *h, char *why, size_t n)
{
	if (!rb3d_view_load(v, path, why, n))
		return NULL;
	struct rb3d_draw d;
	rb3d_draw_default(&d, RB3D_CHARA);
	d.back = RB3D_BACK_ALPHA;
	if (!rb3d_view_draw(v, 0, &d, why, n))
		return NULL;
	uint8_t *px = rb3d_view_rgba(v, w, h);
	if (!px)
		snprintf(why, n, "the frame could not be read back");
	return px;
}

/* A tried file gone at a load, as the engine reads a mod's picture again at each load: the
 * Cockroach drawn plain, with a PNG of ours (written to the temporary folder) tried on gokiburi.png,
 * then with that file deleted and loaded again, twice. The game's picture again, the warning once,
 * nothing closed. */
static cJSON *check_gone_file(const struct rb3d_list *l)
{
	cJSON *o = cJSON_CreateObject();
	char dir[1024], png[1200], why[1200] = "", text[1400];
	int k = rb3d_list_find(l, RB3D_CHARA, "gokiburi");
	if (k < 0 || !win_temp_dir(dir, sizeof dir)) {
		fail_3d(NULL, "3D tries: no Cockroach (gokiburi) or no temporary folder");
		return o;
	}
	const char *path = l->m[k].path;
	snprintf(png, sizeof png, "%s\\rance-browser-check-%llu.png", dir, (unsigned long long)SDL_GetPerformanceCounter());
	enum { SIDE = 64 };
	static uint8_t magenta[SIDE * SIDE * 4];
	for (int i = 0; i < SIDE * SIDE; i++) {
		magenta[i * 4 + 0] = 255;
		magenta[i * 4 + 1] = 0;
		magenta[i * 4 + 2] = 255;
		magenta[i * 4 + 3] = 255;
	}
	if (!save_png(png, magenta, SIDE, SIDE)) {
		snprintf(text, sizeof text, "3D tries: could not write %s", png);
		fail_3d(NULL, text);
		return o;
	}
	struct rb3d_view *v = rb3d_view_new(G.f.red, 96, 96, why, sizeof why);
	uint8_t *plain = NULL, *tried = NULL, *gone = NULL, *again = NULL;
	int w = 0, h = 0, warnings = -1, after = -1;
	struct rb3d_tries *t = NULL;
	if (v && (plain = load_and_draw(v, path, &w, &h, why, sizeof why))) {
		t = rb3d_tries_new(G.h.red, path);
		const char *files[1] = { png };
		if (rb3d_tries_png(t, "gokiburi.png", files, NULL, 1, why, sizeof why)) {
			rb3d_view_set_tries(v, t);
			tried = load_and_draw(v, path, &w, &h, why, sizeof why);
			remove_utf8(png);
			if (tried && (gone = load_and_draw(v, path, &w, &h, why, sizeof why))) {
				warnings = rb3d_tries_warnings(t);
				again = load_and_draw(v, path, &w, &h, why, sizeof why);
				after = rb3d_tries_warnings(t);
				cJSON_AddStringToObject(o, "warning", rb3d_tries_warning(t, rb3d_tries_warnings(t) - 1));
			}
		} else {
			rb3d_tries_free(t);
		}
	}
	remove_utf8(png);
	size_t bytes = (size_t)w * h * 4;
	bool differs = plain && tried && memcmp(plain, tried, bytes) != 0;
	bool back = plain && gone && again && !memcmp(plain, gone, bytes) && !memcmp(plain, again, bytes);
	cJSON_AddBoolToObject(o, "tried_drawn", differs);
	cJSON_AddBoolToObject(o, "gone_drawn_as_the_game", back);
	cJSON_AddNumberToObject(o, "warnings", warnings);
	cJSON_AddNumberToObject(o, "warnings_after_another_load", after);
	if (!plain || !tried || !gone || !again) {
		snprintf(text, sizeof text, "3D tries: the Cockroach did not load or draw: %s", why);
		fail_3d(NULL, text);
	} else {
		if (!differs)
			fail_3d(NULL, "3D tries: a PNG tried on gokiburi.png drew the game's picture");
		if (!back)
			fail_3d(NULL, "3D tries: with the tried file gone, the Cockroach is not drawn as the game draws it");
		if (warnings != 1 || after != 1) {
			snprintf(text, sizeof text, "3D tries: %d warnings for the file gone, then %d after another load (1 and 1)", warnings,
			         after);
			fail_3d(NULL, text);
		}
	}
	free(plain);
	free(tried);
	free(gone);
	free(again);
	if (v)
		rb3d_view_free(v);
	return o;
}

/* The 3D models (rb3d_check): their files read, then, in a hidden window as --shot makes one, each
 * drawn and each motion played. NULL when the game has none. */
static cJSON *check_3d(void)
{
	if (!G.h.red)
		return NULL;
	struct rb3d_prop_look looks[32];
	int nl = 0;
	if (G.rq && G.prof)
		for (int i = 0; i < G.prof->nlooks && nl < 32; i++, nl++) {
			looks[nl].object = G.prof->looks[i].object;
			looks[nl].name = G.prof->looks[i].name;
		}
	static struct rb3d_list l;
	if (!rb3d_list_read(G.h.red, G.dir, looks, nl, &l))
		return NULL;
	char why[512] = "";
	SDL_Window *win = NULL;
	SDL_GLContext gl = NULL;
	if (SDL_Init(SDL_INIT_VIDEO) == 0) {
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
		SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
		win = SDL_CreateWindow(APP_NAME " --check", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 64, 64,
		                       SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
		gl = win ? SDL_GL_CreateContext(win) : NULL;
		if (gl)
			SDL_GL_MakeCurrent(win, gl);
	}
	if (!gl)
		snprintf(why, sizeof why, "%s", SDL_GetError());
	cJSON *o = rb3d_check(G.h.red, G.f.red, &l, gl != NULL, fail_3d, NULL);
	if (!gl) {
		char text[640];
		snprintf(text, sizeof text, "3D: no OpenGL window to draw the models in (%s)", why);
		fail_3d(NULL, text);
		cJSON_AddStringToObject(o, "draw_skipped", why);
	}
	/* The Names tab's 3D pictures: each model of models.tsv drawn by a MonsterInfo entry whose folder is
	 * in Chara or Etc, as the tab finds it (the drawing itself is every model's, above). */
	if (G.rq) {
		int named = 0, lost = 0;
		for (int k = 0; k < G.nkinds; k++)
			for (int j = 0; j < G.kinds[k].n; j++) {
				const struct id_entry *e = &G.kinds[k].e[j];
				if (!e->model)
					continue;
				named++;
				const struct rb3d_entry *en = rb3d_list_entry(&l, e->model);
				bool found = en && en->poly && (rb3d_list_find(&l, RB3D_CHARA, en->poly) >= 0 ||
				                                rb3d_list_find(&l, RB3D_ETC, en->poly) >= 0);
				if (!found && ++lost <= 5) {
					char text[512];
					snprintf(text, sizeof text, "names: %s %d (%s): its model %d is drawn by no folder of Chara or Etc",
					         G.kinds[k].kind, e->no, e->name, e->model);
					fail_3d(NULL, text);
				}
			}
		cJSON_AddNumberToObject(o, "names_with_a_model", named);
		cJSON_AddNumberToObject(o, "names_whose_model_has_no_folder", lost);
		if (gl)
			cJSON_AddItemToObject(o, "tries", check_gone_file(&l));
	}
	if (gl)
		SDL_GL_DeleteContext(gl);
	if (win)
		SDL_DestroyWindow(win);
	SDL_Quit();
	return o;
}
#endif

static cJSON *check_names(void)
{
	cJSON *o = cJSON_CreateObject();
	int entries = 0;
	for (int k = 0; k < G.nkinds; k++)
		entries += G.kinds[k].n;
	cJSON_AddNumberToObject(o, "kinds", G.nkinds);
	cJSON_AddNumberToObject(o, "entries", entries);
	cJSON_AddNumberToObject(o, "pictures", G.npictures);
	cJSON_AddNumberToObject(o, "picture_lines", G.npicture_lines);
	int missing = G.npicture_missing;
	cJSON_AddNumberToObject(o, "pictures_not_in_game", missing);
	if (missing)
		fail("%s: %d pictures name a CG the game does not have", "names", missing);
	cJSON_AddNumberToObject(o, "models", G.nmodels);
	/* the game's attack effects (effects.tsv): each name a file of the Flash archive's Monster folder */
	int effects = 0, absent = 0;
	for (int i = 0; i < G.nfx; i++)
		for (int k = 0; k < 4; k++) {
			const char *name = G.fx[i].name[k];
			if (!name || !name[0])
				continue;
			effects++;
			bool found = false;
			for (int j = 0; j < G.nflash && !found; j++)
				found = G.flash[j].folder == FLASH_MONSTER && !strcmp(G.flash[j].base, name);
			if (!found) {
				absent++;
				fail("names: the effect %s of model %d is no file of Data/Flash/Monster", name, G.fx[i].model);
			}
		}
	cJSON_AddNumberToObject(o, "effect_models", G.nfx);
	cJSON_AddNumberToObject(o, "effects", effects);
	cJSON_AddNumberToObject(o, "effects_not_in_game", absent);
	return o;
}

/* The game's code (the Data tab's code tables and All functions): its functions and calls, the
 * arguments read, the constants answered. An .ain that does not read, or an instruction the walk does not
 * know, fails. */
static cJSON *check_code(void)
{
	const struct code_stats *s = code_read();
	cJSON *o = cJSON_CreateObject();
	cJSON_AddBoolToObject(o, "read", s->read);
	cJSON_AddNumberToObject(o, "functions", s->functions);
	cJSON_AddNumberToObject(o, "called", s->called);
	cJSON_AddNumberToObject(o, "calls", s->calls);
	cJSON_AddNumberToObject(o, "args", s->args);
	cJSON_AddNumberToObject(o, "known", s->known);
	cJSON_AddNumberToObject(o, "in_blocks", s->in_blocks);
	cJSON_AddNumberToObject(o, "returns", s->returns);
	cJSON_AddNumberToObject(o, "tables", code_count());
	cJSON_AddNumberToObject(o, "unknown_ops", s->unknown_ops);
	cJSON_AddNumberToObject(o, "ms", (int)(s->ms * 10 + 0.5) / 10.0);
	cJSON_AddNumberToObject(o, "mb", (int)(s->mb * 10 + 0.5) / 10.0);
	char buf[400];
	if (!s->read) {
		cJSON_AddStringToObject(o, "error", s->error);
		snprintf(buf, sizeof buf, "code: %s", s->error[0] ? s->error : "the game's .ain was not read");
		cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
	} else if (s->unknown_ops) {
		snprintf(buf, sizeof buf, "code: %d instructions the walk does not know", s->unknown_ops);
		cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
	}
	return o;
}

/* The game's tables (the Data tab): each file read, each table's rows and the cells that name a file
 * and find it, and the code's. A profile line about a table the game lacks fails. */
static cJSON *check_data(void)
{
	data_read();
	cJSON *o = cJSON_CreateObject();
	int rows = 0, links = 0, cells = 0, mixed = 0, titled = 0;
	cJSON *list = cJSON_CreateArray();
	for (int i = 0; i < DATA.n; i++) {
		const struct dt_table *t = &DATA.t[i];
		rows += t->nrows;
		mixed += t->mixed;
		titled += t->title != NULL;
		links += t->nlinks;
		cells += t->nlink_cells;
		cJSON *e = cJSON_CreateObject();
		cJSON_AddStringToObject(e, "file", t->file);
		cJSON_AddStringToObject(e, "name", t->name);
		if (t->title)
			cJSON_AddStringToObject(e, "title", t->title);
		cJSON_AddStringToObject(e, "kind", t->kind);
		cJSON_AddNumberToObject(e, "rows", t->nrows);
		cJSON_AddNumberToObject(e, "columns", t->ncols);
		if (t->nlink_cells) {
			cJSON_AddNumberToObject(e, "links", t->nlinks);
			cJSON_AddNumberToObject(e, "link_cells", t->nlink_cells);
			cJSON *cols = cJSON_AddArrayToObject(e, "linked_columns");
			for (int c = 0; c < t->ncols; c++)
				if (t->cols[c].link)
					cJSON_AddItemToArray(cols, cJSON_CreateString(t->cols[c].name));
		}
		if (t->mixed)
			cJSON_AddNumberToObject(e, "mixed_cells", t->mixed);
		cJSON_AddItemToArray(list, e);
	}
	cJSON_AddNumberToObject(o, "files", DATA.files);
	cJSON_AddNumberToObject(o, "bytes", (double)DATA.bytes);
	cJSON_AddNumberToObject(o, "tables", DATA.n);
	cJSON_AddNumberToObject(o, "rows", rows);
	cJSON_AddNumberToObject(o, "links", links);
	cJSON_AddNumberToObject(o, "link_cells", cells);
	cJSON_AddNumberToObject(o, "named", DATA.named);
	cJSON_AddNumberToObject(o, "titled", titled);
	cJSON_AddNumberToObject(o, "mixed_cells", mixed);
	cJSON_AddNumberToObject(o, "ms", (int)(DATA.ms * 10 + 0.5) / 10.0);
	if (DATA.errors[0]) {
		cJSON_AddStringToObject(o, "errors", DATA.errors);
		char buf[1200];
		snprintf(buf, sizeof buf, "data: %s", DATA.errors);
		cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
	}
	cJSON_AddItemToObject(o, "list", list);
	cJSON_AddItemToObject(o, "code", check_code());
	return o;
}

static bool picture_role(const char *role)
{
	return role && (!strcmp(role, "cg") || !strcmp(role, "wallpaper") || !strcmp(role, "background") ||
	                 !strcmp(role, "portrait") || !strcmp(role, "mini"));
}

static int cmp_i32(const void *a, const void *b)
{
	int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
	return (x > y) - (x < y);
}

/* The game's scenes (the Events tab), when its profile has scene lines: the list, then every scene
 * read: its steps, the pictures, tracks and sounds they name and find, the faces that speak and their
 * plates, and what the reader could not read. An instruction it does not follow fails. */
static cJSON *check_events(void)
{
	const struct scene_stats *s = scenes_read();
	cJSON *o = cJSON_CreateObject();
	cJSON_AddBoolToObject(o, "read", s->read);
	char buf[400];
	if (!s->read) {
		cJSON_AddStringToObject(o, "error", s->error);
		snprintf(buf, sizeof buf, "events: %s", s->error[0] ? s->error : "the scenes were not read");
		cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
		return o;
	}
	int steps = 0, pages = 0, unread = 0, unread_ops = 0, pics = 0, pics_found = 0, audio = 0, audio_found = 0;
	int choices = 0, tests = 0;
	double ms = 0, worst = 0;
	cJSON *missing = cJSON_CreateArray();   /* the first 20 the game lacks */
	for (int i = 0; i < scenes_count(); i++) {
		struct scene_doc *d = scene_doc_read(i);
		for (int k = 0; k < d->n; k++) {
			const struct scene_step *st = &d->steps[k];
			pages += st->kind == SS_PAGE;
			tests += st->kind == SS_IF;
			if (st->kind != SS_STEP)
				continue;
			const struct scene_cmd *c = scene_cmd(st->cmd);
			choices += !strcmp(c->step, "choice_row");
			for (int r = 0; r < c->nroles && r < st->nargs; r++) {
				if (st->args[r].kind != SV_INT || st->args[r].v <= 0)
					continue;
				int no = st->args[r].v;
				if (picture_role(c->roles[r])) {
					pics++;
					bool found = game_find_cg(no) >= 0;
					pics_found += found;
					if (!found && cJSON_GetArraySize(missing) < 20) {
						snprintf(buf, sizeof buf, "%s: %s %d", scene_get(i)->name, c->roles[r], no);
						cJSON_AddItemToArray(missing, cJSON_CreateString(buf));
					}
				} else if (!strcmp(c->roles[r], "track") || !strcmp(c->roles[r], "sound")) {
					bool music = !strcmp(c->roles[r], "track");
					const struct audio_entry *list = music ? G.music : G.sounds;
					int n = music ? G.nmusic : G.nsounds, a;
					for (a = 0; a < n && list[a].no != no; a++)
						;
					audio++;
					audio_found += a < n;
					if (a == n && cJSON_GetArraySize(missing) < 20) {
						snprintf(buf, sizeof buf, "%s: %s %d", scene_get(i)->name, c->roles[r], no);
						cJSON_AddItemToArray(missing, cJSON_CreateString(buf));
					}
				}
			}
		}
		steps += d->n;
		unread += d->unread;
		unread_ops += d->unread_ops;
		ms += d->ms;
		worst = d->ms > worst ? d->ms : worst;
		scene_doc_free(d);
	}
	/* the lines' speakers: each face once, and those with a name plate */
	const struct scene_line *lines = scene_lines();
	int32_t *faces = xmalloc((s->lines ? s->lines : 1) * sizeof *faces);
	int nf = 0, spoken = 0, unknown = 0;
	for (int l = 0; l < s->lines; l++) {
		if (lines[l].face > 0) {
			faces[nf++] = lines[l].face;
			spoken++;
		}
		unknown += lines[l].face < 0;
	}
	qsort(faces, nf, sizeof *faces, cmp_i32);
	int u = 0, plated = 0;
	for (int k = 0; k < nf; k++)
		if (!u || faces[u - 1] != faces[k]) {
			faces[u++] = faces[k];
			plated += scene_plate(faces[k]) != NULL;
		}
	free(faces);
	cJSON_AddNumberToObject(o, "scenes", s->scenes);
	cJSON_AddNumberToObject(o, "pages", s->pages);
	cJSON_AddNumberToObject(o, "lines", s->lines);
	cJSON_AddNumberToObject(o, "commands", s->commands);
	cJSON_AddNumberToObject(o, "steps", steps);
	cJSON_AddNumberToObject(o, "page_steps", pages);
	cJSON_AddNumberToObject(o, "tests", tests);
	cJSON_AddNumberToObject(o, "choice_rows", choices);
	cJSON_AddNumberToObject(o, "pictures", pics);
	cJSON_AddNumberToObject(o, "pictures_found", pics_found);
	cJSON_AddNumberToObject(o, "audio", audio);
	cJSON_AddNumberToObject(o, "audio_found", audio_found);
	cJSON_AddItemToObject(o, "not_found", missing);
	cJSON_AddNumberToObject(o, "lines_with_a_face", spoken);
	cJSON_AddNumberToObject(o, "lines_face_from_code", unknown);
	cJSON_AddNumberToObject(o, "faces", u);
	cJSON_AddNumberToObject(o, "faces_with_a_plate", plated);
	/* the answers RQ Scene Editor reads: the world map's places, and the faces whose beeps differ
	   from the default's */
	int places = 0, beeps = 0;
	for (int no = 1; no <= 999; no++) {
		int x, y;
		const char *pn;
		places += scene_world_place(no, &x, &y, &pn);
	}
	int32_t ds, d1, d2;
	if (scene_face_beeps(-1, &ds, &d1, &d2))
		for (int f = 0; f < 10000; f++) {
			int32_t bs, b1, b2;
			if (scene_face_beeps(f, &bs, &b1, &b2) && (bs != ds || b1 != d1 || b2 != d2))
				beeps++;
		}
	cJSON_AddNumberToObject(o, "world_places", places);
	cJSON_AddBoolToObject(o, "beeps_known", scene_beeps_known());
	cJSON_AddNumberToObject(o, "faces_with_own_beeps", beeps);
	cJSON_AddNumberToObject(o, "unread", unread);
	cJSON_AddNumberToObject(o, "unread_ops", unread_ops);
	cJSON_AddNumberToObject(o, "list_ms", (int)(s->ms * 10 + 0.5) / 10.0);
	cJSON_AddNumberToObject(o, "read_ms", (int)(ms * 10 + 0.5) / 10.0);
	cJSON_AddNumberToObject(o, "longest_ms", (int)(worst * 100 + 0.5) / 100.0);
	cJSON_AddNumberToObject(o, "mb", (int)(s->mb * 10 + 0.5) / 10.0);
	if (unread_ops) {
		snprintf(buf, sizeof buf, "events: %d instructions the scene reader does not follow", unread_ops);
		cJSON_AddItemToArray(failures, cJSON_CreateString(buf));
	}
	return o;
}

/* --table NAME --out FILE.tsv: one table of the game's for a script; NAME as data_find takes it,
 * "list" for the tables' names. */
int run_table(const char *dir, const char *name, const char *out)
{
	if (!game_open(dir)) {
		fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
		return 1;
	}
	data_read();
	if (!strcmp(name, "list")) {
		/* a line a table: its file, name, title, rows, columns, the cells that name a file and find it,
		   and all such cells */
		for (int i = 0; i < DATA.n; i++)
			printf("%s\t%s\t%s\t%d\t%d\t%d\t%d\n", DATA.t[i].file, DATA.t[i].name, DATA.t[i].title ? DATA.t[i].title : "",
			       DATA.t[i].nrows, DATA.t[i].ncols, DATA.t[i].nlinks, DATA.t[i].nlink_cells);
		printf("(%d files, %d tables, %.1f ms)\n", DATA.files, DATA.n, DATA.ms);
		const struct code_stats *s = code_read();
		if (s->read)
			printf("(code: %d functions, %d called, %d calls, %d of %d arguments known, %d calls in blocks, "
			       "%d answers in blocks, %d unknown instructions, %.1f ms, %.1f MB)\n", s->functions, s->called,
			       s->calls, s->known, s->args, s->in_blocks, s->returns, s->unknown_ops, s->ms, s->mb);
		else if (s->error[0])
			printf("(code: %s)\n", s->error);
		fflush(stdout);
		return 0;
	}
	if (!strcmp(name, "functions")) {
		/* a line a table of the code's: a function's calls or its answers, by its name and rows, most
		   first */
		const struct code_stats *s = code_read();
		if (!s->read) {
			fprintf(stderr, APP_EXE ": %s\n", s->error[0] ? s->error : "the game has no code");
			return 1;
		}
		for (int k = 0; k < code_count(); k++) {
			int calls = 0;
			const char *fn = code_name(k, &calls);
			printf("%s\t%d\n", fn, calls);
		}
		printf("(%d functions, %d called, %d calls, %.1f ms)\n", s->functions, s->called, s->calls, s->ms);
		fflush(stdout);
		return 0;
	}
	int i = data_find(name);
	if (i < 0) {
		fprintf(stderr, APP_EXE ": %s has no table %s (--table list names them)\n", G.title, name);
		return 1;
	}
	if (!out) {
		fprintf(stderr, APP_EXE ": --table needs --out FILE.tsv\n");
		return 2;
	}
	if (!data_save_tsv(&DATA.t[i], NULL, 0, out)) {
		fprintf(stderr, APP_EXE ": could not write %s\n", out);
		return 1;
	}
	printf("%s: %d rows, %d columns\n", DATA.t[i].name, DATA.t[i].nrows, DATA.t[i].ncols);
	fflush(stdout);
	return 0;
}

/* --scene NAME: a scene of the game's (the Events tab's) as text, a line a step; list: a line a scene. */
int run_scene(const char *dir, const char *name, const char *out)
{
	if (!game_open(dir)) {
		fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
		return 1;
	}
	const struct scene_stats *s = scenes_read();
	if (!s->read) {
		fprintf(stderr, APP_EXE ": %s\n", s->error);
		return 1;
	}
	if (!strcmp(name, "list")) {
		/* a line a scene: its name, its source file, its pages and lines */
		for (int i = 0; i < scenes_count(); i++) {
			const struct scene_info *si = scene_get(i);
			printf("%s\t%s\t%d\t%d\n", si->name, si->file, si->pages, si->lines);
		}
		printf("(%d scenes, %d pages, %d lines, %d commands of the profile's, %.1f ms, %.1f MB)\n", s->scenes, s->pages,
		       s->lines, s->commands, s->ms, s->mb);
		fflush(stdout);
		return 0;
	}
	if (!strcmp(name, "answers")) {
		/* what RQ Scene Editor reads from the code: each face's name plate, the world map's places,
		   each face's beeps (its sound and waits: the default's as face -1) */
		int np = 0, nw = 0, nb = 0;
		for (int f = 0; f < 10000; f++) {
			const char *p = scene_plate(f);
			if (p) {
				printf("plate %d %s\n", f, p);
				np++;
			}
		}
		for (int no = 1; no <= 999; no++) {
			int x, y;
			const char *pn;
			if (scene_world_place(no, &x, &y, &pn)) {
				printf("place %d %d,%d %s\n", no, x, y, pn);
				nw++;
			}
		}
		int32_t ds = 0, d1 = 0, d2 = 0;
		bool known = scene_face_beeps(-1, &ds, &d1, &d2);
		if (known)
			printf("beep -1 %d %d,%d\n", ds, d1, d2);
		for (int f = 0; known && f < 10000; f++) {
			int32_t bs, b1, b2;
			if (scene_face_beeps(f, &bs, &b1, &b2) && (bs != ds || b1 != d1 || b2 != d2)) {
				printf("beep %d %d %d,%d\n", f, bs, b1, b2);
				nb++;
			}
		}
		printf("(%d plates, %d places, beeps %s: %d faces with their own)\n", np, nw, known ? "known" : "unknown", nb);
		fflush(stdout);
		return 0;
	}
	if (!strcmp(name, "all")) {
		/* every scene read: the steps by kind, what was not read, the calls the profile does not name;
		   with --out, each statement not read too */
		static const char *const kinds[] = { "page", "step", "call", "if", "else", "loop", "switch", "case", "break",
		                                     "continue", "return", "code" };
		int counts[12] = { 0 }, unread = 0, unread_ops = 0, steps = 0;
		double ms = 0, worst = 0;
		int nf = 0, most = 0, most_at = -1;
		struct named { const char *name; int n; } *calls = NULL;
		FILE *f = out ? file_open_utf8(out, "wb") : NULL;
		for (int i = 0; i < scenes_count(); i++) {
			struct scene_doc *d = scene_doc_read(i);
			for (int k = 0; k < d->n; k++) {
				const struct scene_step *st = &d->steps[k];
				counts[st->kind]++;
				if (st->kind == SS_CALL) {
					const char *fn = st->fn >= 0 ? code_function_name(st->fn) : "(a library's or the system's)";
					int c;
					for (c = 0; c < nf && strcmp(calls[c].name, fn); c++)
						;
					if (c == nf) {
						calls = xrealloc(calls, (nf + 1) * sizeof *calls);
						calls[nf].name = fn;
						calls[nf++].n = 0;
					}
					calls[c].n++;
				}
				if (f && st->unread)
					fprintf(f, "%s\t%s\n", scene_get(i)->name, st->text ? st->text : "(code)");
			}
			steps += d->n;
			unread += d->unread;
			unread_ops += d->unread_ops;
			ms += d->ms;
			worst = d->ms > worst ? d->ms : worst;
			if (d->n > most) {
				most = d->n;
				most_at = i;
			}
			scene_doc_free(d);
		}
		if (f)
			fclose(f);
		for (int a = 0; a < nf; a++)
			for (int b = a + 1; b < nf; b++)
				if (calls[b].n > calls[a].n) {
					struct named t = calls[a];
					calls[a] = calls[b];
					calls[b] = t;
				}
		for (int a = 0; a < nf && a < 40; a++)
			printf("call\t%s\t%d\n", calls[a].name, calls[a].n);
		for (int k = 0; k < 12; k++)
			printf("%s\t%d\n", kinds[k], counts[k]);
		printf("(%d scenes, %d steps, %d statements not read, %d instructions not followed, read in %.1f ms, the "
		       "longest %.2f ms; the most steps %d, %s)\n", scenes_count(), steps, unread, unread_ops, ms, worst, most,
		       most_at >= 0 ? scene_get(most_at)->name : "none");
		free(calls);
		fflush(stdout);
		return 0;
	}
	int i = scene_find(name);
	if (i < 0) {
		fprintf(stderr, APP_EXE ": %s has no scene %s (--scene list names them)\n", G.title, name);
		return 1;
	}
	struct scene_doc *d = scene_doc_read(i);
	char *text = scene_doc_text(d);
	const struct scene_info *si = scene_get(i);
	int callers[64];
	int nc = scene_callers(i, callers, 64);
	char head[4096];
	int hn = snprintf(head, sizeof head, "%s\t%s\t%d pages\t%d lines\t%d steps\t%d unread\t%d instructions not followed\t%.2f ms\n",
	                  si->name, si->file, si->pages, si->lines, d->n, d->unread, d->unread_ops, d->ms);
	for (int k = 0; k < nc && hn < (int)sizeof head - 300; k++)
		hn += snprintf(head + hn, sizeof head - hn, "%s%s", k ? ", " : "started by: ", code_function_name(callers[k]));
	if (nc)
		snprintf(head + hn, sizeof head - hn, "\n");
	FILE *f = out ? file_open_utf8(out, "wb") : stdout;
	if (!f) {
		fprintf(stderr, APP_EXE ": could not write %s\n", out);
		return 1;
	}
	fputs(head, f);
	fputs(text, f);
	if (out)
		fclose(f);
	else
		fflush(stdout);
	free(text);
	scene_doc_free(d);
	return 0;
}

/* --export-scene NAME [--out FILE.json]: a scene of the game's as a scene file of RQ MOD's. */
int run_export_scene(const char *dir, const char *name, const char *out)
{
	if (!game_open(dir)) {
		fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
		return 1;
	}
	const struct scene_stats *s = scenes_read();
	if (!s->read) {
		fprintf(stderr, APP_EXE ": %s\n", s->error);
		return 1;
	}
	int i = scene_find(name);
	if (i < 0) {
		fprintf(stderr, APP_EXE ": %s has no scene %s (--scene list names them)\n", G.title, name);
		return 1;
	}
	struct scene_export e;
	char *text = scene_export(i, &e);
	if (!text) {
		fprintf(stderr, APP_EXE ": the scene %s could not be read\n", name);
		return 1;
	}
	if (out) {
		FILE *f = file_open_utf8(out, "wb");
		if (!f || fwrite(text, 1, strlen(text), f) != strlen(text)) {
			if (f)
				fclose(f);
			fprintf(stderr, APP_EXE ": could not write %s\n", out);
			free(text);
			return 1;
		}
		fclose(f);
		printf("%s\t%d pages\t%d steps\t%d cmd\t%d notes\t%d values\t%d left out\t%.2f ms\n", name, e.pages, e.steps,
		       e.cmds, e.notes, e.values, e.left_out, e.ms);
	} else {
		fputs(text, stdout);
	}
	fflush(stdout);
	free(text);
	return 0;
}

/* --export-scenes DIR: every scene of the game's as a scene file, DIR\game-scene-NNNN.json by its
 * place in the code's order (the name the Events tab and the scene editor give it), and
 * DIR\scenes.tsv naming each with its counts. */
int run_export_scenes(const char *dir, const char *out_dir)
{
	if (!game_open(dir)) {
		fprintf(stderr, APP_EXE ": could not open the game in %s: %s\n", dir, G.errors);
		return 1;
	}
	const struct scene_stats *s = scenes_read();
	if (!s->read) {
		fprintf(stderr, APP_EXE ": %s\n", s->error);
		return 1;
	}
	char path[2048];
	snprintf(path, sizeof path, "%s", out_dir);
	for (char *p = path; *p; p++)
		if (*p == '\\')
			*p = '/';
	mkdir_p(path);
	if (!is_directory(path)) {
		fprintf(stderr, APP_EXE ": could not make the folder %s\n", out_dir);
		return 1;
	}
	snprintf(path, sizeof path, "%s/scenes.tsv", out_dir);
	FILE *list = file_open_utf8(path, "wb");
	if (!list) {
		fprintf(stderr, APP_EXE ": could not write %s\n", path);
		return 1;
	}
	fprintf(list, "file\tscene\tpages\tsteps\tcmd\tnotes\tvalues\tleft_out\tms\n");
	struct scene_export sum = { 0 };
	double worst = 0;
	int written = 0, failed = 0;
	for (int i = 0; i < scenes_count(); i++) {
		struct scene_export e;
		char *text = scene_export(i, &e);
		char file[64];
		scene_export_name(i, file, sizeof file);
		snprintf(path, sizeof path, "%s/%s.json", out_dir, file);
		FILE *f = text ? file_open_utf8(path, "wb") : NULL;
		bool ok = f && fwrite(text, 1, strlen(text), f) == strlen(text);
		if (f)
			fclose(f);
		free(text);
		if (!ok) {
			fprintf(stderr, APP_EXE ": could not write %s\n", path);
			failed++;
			continue;
		}
		written++;
		fprintf(list, "%s.json\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%.2f\n", file, scene_get(i)->name, e.pages, e.steps, e.cmds,
		        e.notes, e.values, e.left_out, e.ms);
		sum.pages += e.pages;
		sum.steps += e.steps;
		sum.cmds += e.cmds;
		sum.notes += e.notes;
		sum.values += e.values;
		sum.left_out += e.left_out;
		sum.ms += e.ms;
		worst = e.ms > worst ? e.ms : worst;
	}
	fclose(list);
	printf("(%d scenes written, %d failed: %d pages, %d steps, %d cmd, %d notes, %d values, %d left out; %.1f ms, "
	       "the longest %.2f ms)\n", written, failed, sum.pages, sum.steps, sum.cmds, sum.notes, sum.values, sum.left_out,
	       sum.ms, worst);
	fflush(stdout);
	return failed ? 1 : 0;
}

/* --decode and --decode-libsys4, for the checks: a PNG read as RQ MOD reads a mod's picture on a 3D
 * texture (rq_pixels, with its limit of 4096 a side), or as libsys4 reads one of the game's. */
int run_decode(const char *in, const char *out, bool libsys4)
{
	size_t size = 0;
	uint8_t *data = file_exists(in) && file_size(in) == 0 ? xcalloc(16, 1) : file_read(in, &size);
	if (!data) {
		fprintf(stderr, APP_EXE ": %s cannot be read\n", in);
		return 1;
	}
	char why[300] = "";
	struct cg *cg = libsys4 ? (cg_check_format(data) == ALCG_PNG ? cg_load_buffer(data, size) : NULL)
	                        : rq_pixels_png(data, size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
	free(data);
	if (!cg || !cg->pixels) {
		fprintf(stderr, APP_EXE ": %s: %s\n", in, libsys4 ? "libsys4 does not read it" : why);
		cg_free(cg);
		return 1;
	}
	bool ok = save_bytes(out, cg->pixels, (size_t)cg->metrics.w * cg->metrics.h * 4);
	if (ok)
		printf("%dx%d alpha=%d\n", cg->metrics.w, cg->metrics.h, cg->metrics.has_alpha ? 1 : 0);
	else
		fprintf(stderr, APP_EXE ": could not write %s\n", out);
	fflush(stdout);
	cg_free(cg);
	return ok ? 0 : 1;
}

int run_recolor(const char *in, const char *out, double hue, double saturation, double lightness)
{
	char why[300] = "";
	if (!rq_pixels_colors_ok(hue, saturation, lightness, why, sizeof why)) {
		fprintf(stderr, APP_EXE ": %s\n", why);
		return 1;
	}
	size_t size = 0;
	uint8_t *data = file_exists(in) && file_size(in) == 0 ? xcalloc(16, 1) : file_read(in, &size);
	if (!data) {
		fprintf(stderr, APP_EXE ": %s cannot be read\n", in);
		return 1;
	}
	struct cg *cg = rq_pixels_png(data, size, RQ_PIXELS_TEXTURE_SIDE, why, sizeof why);
	free(data);
	if (!cg || !cg->pixels) {
		fprintf(stderr, APP_EXE ": %s: %s\n", in, why);
		cg_free(cg);
		return 1;
	}
	rq_pixels_recolor(cg, hue, saturation, lightness);
	bool ok = save_bytes(out, cg->pixels, (size_t)cg->metrics.w * cg->metrics.h * 4);
	if (ok)
		printf("%dx%d alpha=%d\n", cg->metrics.w, cg->metrics.h, cg->metrics.has_alpha ? 1 : 0);
	else
		fprintf(stderr, APP_EXE ": could not write %s\n", out);
	fflush(stdout);
	cg_free(cg);
	return ok ? 0 : 1;
}

int run_check(const char *dir, const char *out_path)
{
	failures = cJSON_CreateArray();
	cJSON *root = cJSON_CreateObject();
	cJSON_AddStringToObject(root, "version", BROWSER_VERSION);
	cJSON_AddStringToObject(root, "dir", dir);
	bool opened = game_open(dir);
	if (opened) {
		cJSON *game = cJSON_AddObjectToObject(root, "game");
		cJSON_AddStringToObject(game, "code", G.code);
		cJSON_AddStringToObject(game, "name", G.name);
		cJSON_AddStringToObject(game, "title", G.title);
		cJSON_AddStringToObject(game, "ini", G.f.ini);
		cJSON_AddBoolToObject(game, "profile", G.prof != NULL);
		cJSON_AddBoolToObject(game, "tested", G.tested);
		cJSON_AddBoolToObject(game, "rq", G.rq);
		cJSON_AddStringToObject(game, "cg_archive", G.h.cg_afa ? "afa" : "ald");
		cJSON_AddItemToObject(root, "cgs", check_cgs());
		cJSON_AddItemToObject(root, "flash", check_flash());
		cJSON_AddItemToObject(root, "music", check_music());
		cJSON_AddItemToObject(root, "sounds", check_sounds());
		cJSON_AddItemToObject(root, "voices", check_voices());
		cJSON_AddItemToObject(root, "textures", check_set(PK_TEX));
		cJSON_AddItemToObject(root, "pictures", check_set(PK_ALK));
		cJSON *dungeons = check_set(PK_DTX);
		cJSON_AddNumberToObject(dungeons, "dungeons", G.ndungeons);
		cJSON_AddItemToObject(root, "dungeons", dungeons);
#ifdef RB_3D
		cJSON *models = check_3d();
		if (models)
			cJSON_AddItemToObject(root, "3d", models);
#endif
		if (G.rq)
			cJSON_AddItemToObject(root, "names", check_names());
		cJSON_AddItemToObject(root, "data", check_data());
		if (scenes_in_profile())
			cJSON_AddItemToObject(root, "events", check_events());
		cJSON *font = cJSON_AddObjectToObject(root, "font");
		cJSON_AddStringToObject(font, "file", G.font);
		bool jp = G.font[0] && font_has_japanese(G.font);
		cJSON_AddBoolToObject(font, "japanese", jp);
		if (G.rq)
			cJSON_AddNumberToObject(root, "lua_lines_checked", rq_lua_lines_checked);
	} else {
		fail("%s: not a System 4 game folder (no System40.ini or AliceStart.ini, or no CG archive)", dir, 0);
	}
	if (G.errors[0])
		cJSON_AddStringToObject(root, "open_errors", G.errors);
	bool ok = opened && cJSON_GetArraySize(failures) == 0 && !G.errors[0];
	cJSON_AddBoolToObject(root, "ok", ok);
	cJSON_AddItemToObject(root, "failures", failures);
	char *text = cJSON_Print(root);
	if (out_path && *out_path) {
		save_bytes(out_path, (const uint8_t *)text, strlen(text));
	} else {
		fputs(text, stdout);
		fputc('\n', stdout);
		fflush(stdout);
	}
	free(text);
	cJSON_Delete(root);
	return ok ? 0 : 1;
}

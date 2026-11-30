/* A room built from a layout of cells (rq.dungeon.room's layout), built and checked as RQ MOD builds
 * and checks one at its Lua call: the copy of RQ MOD's builder (rq_layout.c) on the player's
 * ReignData.red, the room it builds read by the copy of RQ MOD's reader (rq_glb.c) as a room's
 * file, then its markers checked against the cells and the walk mesh, in the engine's order
 * (model_layout_stage, then model_file_room), so a program over this library says what RQ MOD says.
 * Nothing here needs OpenGL: the skin's pictures are read only when a view loads the room. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "system4.h"
#include "system4/aar.h"
#include "system4/archive.h"
#include "system4/cg.h"

#include "3d_internal.h"
#include "rq_glb.h"
#include "rq_layout.h"
#include "rq_pixels.h"
#include "rb3d.h"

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

void rb3d_layout_game(struct aar_archive *red, struct rq_layout_game *out)
{
	out->ctx = red;
	out->picture = game_picture;
	out->picture_alpha = game_alpha;
	out->model = game_model;
	out->free_model = game_free_model;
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
	struct rq_layout_game game;
	struct rq_glb_report rep = { 0 };
	struct rq_layout_info li;
	const struct rq_glb_marks *marks;
	const uint8_t *built;
	size_t built_size = 0;
	uint64_t t0 = SDL_GetPerformanceCounter();

	memset(out, 0, sizeof *out);
	rb3d_layout_game(red, &game);
	/* model_layout_stage: the layout built, the room it built read as a room's file */
	out->layout = rq_layout_build(json, size, name, red ? &game : NULL, NULL, &rep);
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
	if (red) {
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

/* The round trip (rb3d.h): a game model written by the export (rb3d_export.c), read back by the copy
 * of RQ MOD's reader of a mod's model (rq_glb.c) and loaded by the engine's own model_load from it,
 * then compared with the engine's load of the game's own files, as the engine draws the two.
 *
 * What the export changes on purpose is what the comparison lets through: the UVs carry their
 * material's tiling and may be moved by whole squares (one move a mesh, which a repeating texture
 * does not see); an alpha map is baked into its colour picture's alpha, so a picture's alpha is
 * compared only where the export writes it as the game draws it, and the drawings judge the rest; a
 * triangle the export leaves out (its report's "dropped", the walk mesh's too) is left out here.
 * What the engine does not draw is not compared: a tangent where its triangle's UVs make no area (the
 * engine's guess), a rim's colour without its exponent. Anything else that differs is a difference.
 *
 * A file another program wrote again (from: Blender's importer and exporter) is compared loosely, by
 * what such a program keeps rather than by how it lays a file out: its meshes are matched with the
 * game's by name (in order among meshes of one name), wherever its list puts them; a triangle is
 * matched with the game's at the same places, wherever its mesh puts it and from whichever corner,
 * and one whose corners go the other way round is turned over; the bones are matched by name, and
 * their binds are left to the program (Blender turns a bone's axes and writes the bind to match), so
 * that the skin matrices, which the engine draws with, are what is compared; a normal Blender made
 * again around a triangle of the game's with two corners at one place is counted, not a difference
 * (at_doubled); and the numbers may move by what the program's rounding moves (a colour by a byte's
 * step). */
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <cglm/cglm.h>

#include "system4.h"
#include "system4/archive.h"
#include "system4/file.h"
#include "system4/hashtable.h"
#include "system4/utfsjis.h"

#include "3d_internal.h"
#include "reign.h"
#include "rq_glb.h"
#include "../cJSON.h"
#include "rb3d.h"
#include "rb3d_private.h"

#define MAX_SHOWN 3            /* the differences of one kind written out */
#define TOL_POS 1e-5f          /* a place, in metres (relative past 1) */
#define TOL_UV 1e-4f           /* a UV (relative past 1) */
#define TOL_DIR 1e-4f          /* 1 less the cosine between two directions */
#define TOL_COLOR 2e-3f
#define TOL_WEIGHT 1e-4f
#define TOL_BIND 1e-4f         /* a bind matrix's numbers (relative past 1) */
#define TOL_SKIN 1e-3f         /* a posed bone's skin matrix's numbers (relative past 1) */
#define TOL_VALUE 1e-5f        /* a material's or a mesh's number */
#define PIXEL_DIFF 24          /* a drawn pixel that differs by more in a channel differs */
#define DRAWN_PART 0.01        /* the part of the drawn pixels that may differ */
/* a file another program wrote again */
#define LOOSE_COLOR (1.0f / 255 + 1e-4f)   /* a colour kept in bytes */
/* a bone's weight: Blender leaves out a weight under 1e-4 and shares it among the others (three of
 * a point's four at most) */
#define LOOSE_WEIGHT 4e-4f

/* ---- the differences ---- */

struct kind {
	char *what;
	int count;
	cJSON *first;
};

struct rt {
	struct kind *kinds;
	int nkinds;
	int ndiffs;
	double max_pos, max_uv, max_dir, max_color, max_weight, max_bind, max_skin;
	int corners, triangles, skipped, textures, frames, animations;
	int tangents_guessed;   /* corners whose triangle's UVs make no area: not compared */
	int walk_left_out;      /* the game's walk mesh's triangles the file lacks */
	/* the textures compared, by their GL names, so a shared one is read once */
	GLuint (*seen)[2];
	int nseen;
	/* where a drawing that differs is kept as a picture: <keep>-<rest|posed>.png */
	const char *keep;
	/* a file another program wrote again: compared loosely (the file's comment) */
	bool loose;
	float tol_color, tol_weight;
	int meshes_moved;       /* the file's meshes at another place in its list than the game's */
	int bones_moved;        /* the file's bones at another number than the game's */
	int triangles_moved;    /* triangles at another place in their mesh, or from another corner */
	int normals_rebuilt;    /* normals the program made again: beside a triangle of no area (at_doubled), or straight up (straight_up) */
	/* put before each difference's kind: the file read as an animations file (compare_moves) */
	const char *prefix;
};

static void diff(struct rt *r, const char *what, const char *fmt, ...)
{
	r->ndiffs++;
	char key[200];
	snprintf(key, sizeof key, "%s%s", r->prefix ? r->prefix : "", what);
	struct kind *k = NULL;
	for (int i = 0; i < r->nkinds; i++) {
		if (!strcmp(r->kinds[i].what, key))
			k = &r->kinds[i];
	}
	if (!k) {
		r->kinds = xrealloc(r->kinds, (r->nkinds + 1) * sizeof *r->kinds);
		k = &r->kinds[r->nkinds++];
		k->what = xstrdup(key);
		k->count = 0;
		k->first = cJSON_CreateArray();
	}
	if (k->count++ < MAX_SHOWN) {
		char buf[700];
		va_list ap;
		va_start(ap, fmt);
		vsnprintf(buf, sizeof buf, fmt, ap);
		va_end(ap);
		cJSON_AddItemToArray(k->first, cJSON_CreateString(buf));
	}
}

static void rt_free(struct rt *r)
{
	for (int i = 0; i < r->nkinds; i++) {
		cJSON_Delete(r->kinds[i].first);
		free(r->kinds[i].what);
	}
	free(r->kinds);
	free(r->seen);
}

/* How far a is from b, relative past 1. */
static double off(double a, double b)
{
	double m = fabs(a) > 1 ? fabs(a) : 1;
	return fabs(a - b) / m;
}

static void note_max(double *max, double v)
{
	if (v > *max || isnan(v))
		*max = isnan(v) ? INFINITY : v;
}

/* A name of the game's bytes as UTF-8 for the messages; free it. */
static char *utf(const char *sjis)
{
	return sjis ? sjis2utf(sjis, 0) : xstrdup("");
}

/* ---- a mesh's corners, as the engine's buffer holds them (model.c's add_mesh) ---- */

struct layout {
	int stride;
	int luv, col, tan, ids, w, blend;   /* offsets in a corner, -1 when the mesh has none */
};

struct corner {
	float pos[3], nrm[3], uv[2], luv[2], col[4], tan[4];
	int ids[4];
	float w[4];
	bool has_luv, has_tan, has_bones;
};

static int attrib_offset(int loc)
{
	GLint on = 0;
	glGetVertexAttribiv(loc, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &on);
	if (!on)
		return -1;
	void *p = NULL;
	glGetVertexAttribPointerv(loc, GL_VERTEX_ATTRIB_ARRAY_POINTER, &p);
	return (int)(intptr_t)p;
}

static uint8_t *read_mesh(const struct mesh *em, struct layout *lo)
{
	glBindVertexArray(em->vao);
	GLint stride = 0;
	glGetVertexAttribiv(VATTR_POS, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
	lo->stride = stride;
	lo->luv = attrib_offset(VATTR_LIGHT_UV);
	lo->col = attrib_offset(VATTR_COLOR);
	lo->tan = attrib_offset(VATTR_TANGENT);
	lo->ids = attrib_offset(VATTR_BONE_INDEX);
	lo->w = attrib_offset(VATTR_BONE_WEIGHT);
	lo->blend = attrib_offset(VATTR_BLEND_WEIGHT);
	glBindVertexArray(0);
	size_t size = (size_t)em->nr_vertices * (size_t)stride;
	uint8_t *buf = xmalloc(size ? size : 1);
	if (size) {
		glBindBuffer(GL_ARRAY_BUFFER, em->attr_buffer);
		glGetBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)size, buf);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}
	return buf;
}

static void corner_at(const uint8_t *buf, const struct layout *lo, int i, struct corner *c)
{
	const uint8_t *v = buf + (size_t)i * lo->stride;
	memset(c, 0, sizeof *c);
	memcpy(c->pos, v, 12);
	memcpy(c->nrm, v + 12, 12);
	memcpy(c->uv, v + 24, 8);
	if (lo->luv >= 0) {
		memcpy(c->luv, v + lo->luv, 8);
		c->has_luv = true;
	}
	if (lo->col >= 0) {
		memcpy(c->col, v + lo->col, 16);
	} else {
		/* the attribute's constant when the mesh has none (add_mesh) */
		c->col[0] = c->col[1] = c->col[2] = c->col[3] = 1;
	}
	if (lo->tan >= 0) {
		memcpy(c->tan, v + lo->tan, 16);
		c->has_tan = true;
	}
	if (lo->ids >= 0 && lo->w >= 0) {
		memcpy(c->ids, v + lo->ids, 16);
		memcpy(c->w, v + lo->w, 16);
		c->has_bones = true;
	}
}

static bool same_place(const struct corner *a, const struct corner *b)
{
	for (int k = 0; k < 3; k++) {
		if (!(off(a->pos[k], b->pos[k]) <= TOL_POS))
			return false;
	}
	return true;
}

static double dot3(const double a[3], const double b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* Whether the engine's tangent at corner c of triangle t (calc_tangent in model.c, from the game's
 * points, the UVs times the material's tiling as a file holds them) is more than its guess: the
 * triangle's UVs make an area (no side as short as a float's rounding of them, not along a line), the
 * direction left after taking out the normal is not a rounding's, and the handedness is the sign of
 * more than nothing. Where it is not, the rounding of a file's numbers turns it. */
static bool tangent_defined(const struct corner t[3], int c, const float tile[2])
{
	double v1[3], v2[3], w1[2], w2[2], big = 1;
	for (int k = 0; k < 3; k++) {
		v1[k] = (double)t[1].pos[k] - t[0].pos[k];
		v2[k] = (double)t[2].pos[k] - t[0].pos[k];
	}
	for (int k = 0; k < 2; k++) {
		w1[k] = ((double)t[1].uv[k] - t[0].uv[k]) * tile[k];
		w2[k] = ((double)t[2].uv[k] - t[0].uv[k]) * tile[k];
		for (int j = 0; j < 3; j++)
			big = fmax(big, fabs((double)t[j].uv[k] * tile[k]));
	}
	double l1 = hypot(w1[0], w1[1]), l2 = hypot(w2[0], w2[1]), l3 = hypot(w2[0] - w1[0], w2[1] - w1[1]);
	if (!(fmin(l1, fmin(l2, l3)) >= 1e-5 * big))
		return false;
	double det = w1[0] * w2[1] - w2[0] * w1[1];
	if (!(fabs(det) >= 1e-3 * l1 * l2))
		return false;
	double sdir[3], tdir[3], n[3], s[3], x[3];
	for (int k = 0; k < 3; k++) {
		sdir[k] = (v1[k] * w2[1] - v2[k] * w1[1]) / det;
		tdir[k] = (v2[k] * w1[0] - v1[k] * w2[0]) / det;
		n[k] = t[c].nrm[k];
	}
	double ns = dot3(n, sdir);
	for (int k = 0; k < 3; k++)
		s[k] = sdir[k] - n[k] * ns;
	double ls = sqrt(dot3(sdir, sdir)), lt = sqrt(dot3(tdir, tdir));
	if (!(sqrt(dot3(s, s)) >= 1e-3 * ls))
		return false;
	x[0] = n[1] * sdir[2] - n[2] * sdir[1];
	x[1] = n[2] * sdir[0] - n[0] * sdir[2];
	x[2] = n[0] * sdir[1] - n[1] * sdir[0];
	return fabs(dot3(x, tdir)) >= 1e-3 * ls * lt;
}

/* The largest difference in a bone's weight between two corners, b's bones named by a's numbers
 * through b_to_a. A bone the shader skips (a number past the model's) weighs nothing. */
static float weight_diff(const struct corner *a, const struct corner *b, const int *b_to_a, int na, int nb)
{
	struct { int id; float a, b; } e[8];
	int n = 0;
	for (int side = 0; side < 2; side++) {
		const struct corner *c = side ? b : a;
		for (int k = 0; k < 4; k++) {
			int id = c->ids[k];
			if (side)
				id = id >= 0 && id < nb ? b_to_a[id] : -1;
			else if (id >= na)
				id = -1;
			if (id < 0 || c->w[k] == 0)
				continue;
			int i;
			for (i = 0; i < n && e[i].id != id; i++)
				;
			if (i == n) {
				e[n].id = id;
				e[n].a = e[n].b = 0;
				n++;
			}
			if (side)
				e[i].b += c->w[k];
			else
				e[i].a += c->w[k];
		}
	}
	float worst = 0;
	for (int i = 0; i < n; i++) {
		float d = fabsf(e[i].a - e[i].b);
		if (d > worst || isnan(d))
			worst = isnan(d) ? INFINITY : d;
	}
	return worst;
}

/* ---- the textures ---- */

static uint8_t *texture_rgba(GLuint tex, int *w, int *h)
{
	glBindTexture(GL_TEXTURE_2D, tex);
	GLint tw = 0, th = 0;
	glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &tw);
	glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &th);
	uint8_t *px = NULL;
	if (tw > 0 && th > 0) {
		px = xmalloc((size_t)tw * th * 4);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	*w = tw;
	*h = th;
	return px;
}

enum { ALPHA_SKIP, ALPHA_SAME, ALPHA_SAME_OR_SOLID };

/* The engine's two textures of one picture: their sizes and colours the same, their alpha as `alpha`
 * says (ALPHA_SAME_OR_SOLID: the same, or solid where the game's is 0.75 or more, which the shader's
 * cut at 0.75 draws solid either way). */
static void compare_texture(struct rt *r, GLuint ta, GLuint tb, int alpha, const char *what, const char *where)
{
	if (!ta || !tb)
		return;
	for (int i = 0; i < r->nseen; i++) {
		if (r->seen[i][0] == ta && r->seen[i][1] == tb)
			return;
	}
	r->seen = xrealloc(r->seen, (r->nseen + 1) * sizeof *r->seen);
	r->seen[r->nseen][0] = ta;
	r->seen[r->nseen][1] = tb;
	r->nseen++;
	r->textures++;
	int wa, ha, wb, hb;
	uint8_t *a = texture_rgba(ta, &wa, &ha);
	uint8_t *b = texture_rgba(tb, &wb, &hb);
	if (!a || !b || wa != wb || ha != hb) {
		diff(r, "pictures of another size", "%s, %s: the game's is %dx%d, the file's %dx%d", where, what, wa, ha, wb, hb);
	} else {
		size_t n = (size_t)wa * ha;
		int worst = 0, worst_alpha = 0;
		size_t bad = 0, bad_alpha = 0;
		for (size_t i = 0; i < n; i++) {
			const uint8_t *p = a + i * 4, *q = b + i * 4;
			int d = 0;
			for (int c = 0; c < 3; c++) {
				int e = abs(p[c] - q[c]);
				if (e > d)
					d = e;
			}
			if (d > worst)
				worst = d;
			if (d > 1)
				bad++;
			int da = abs(p[3] - q[3]);
			bool ok = alpha == ALPHA_SKIP || da <= 1 || (alpha == ALPHA_SAME_OR_SOLID && q[3] == 255 && p[3] >= 191);
			if (!ok) {
				bad_alpha++;
				if (da > worst_alpha)
					worst_alpha = da;
			}
		}
		if (bad)
			diff(r, "pictures whose colours differ", "%s, %s: %zu of %zu pixels, by up to %d", where, what, bad, n, worst);
		if (bad_alpha)
			diff(r, "pictures whose alpha differs", "%s, %s: %zu of %zu pixels, by up to %d", where, what, bad_alpha, n,
			     worst_alpha);
	}
	free(a);
	free(b);
}

/* ---- the models ---- */

/* The textures and numbers of material a (the game's) and b (the file's) of mesh `where`. */
static void compare_material(struct rt *r, const struct material *a, const struct material *b, bool transparent,
                             const char *where)
{
	if (a->flags != b->flags)
		diff(r, "materials with other flags", "%s: the game's material has flags 0x%x, the file's 0x%x", where, a->flags,
		     b->flags);
	if (a->nr_color_maps != b->nr_color_maps)
		diff(r, "materials with another number of colour pictures", "%s: the game's has %d, the file's %d", where,
		     a->nr_color_maps, b->nr_color_maps);
	if (!a->specular_map != !b->specular_map || !a->light_map != !b->light_map || !a->normal_map != !b->normal_map)
		diff(r, "materials with other maps", "%s: the game's has%s%s%s, the file's%s%s%s", where,
		     a->specular_map ? " specular" : "", a->light_map ? " light" : "", a->normal_map ? " normal" : "",
		     b->specular_map ? " specular" : "", b->light_map ? " light" : "", b->normal_map ? " normal" : "");
	if (a->blend_texture && !b->blend_texture)
		diff(r, "blend pictures left out", "%s: the game's material blends a second picture, the file's does not", where);
	if (b->uv_tiling[0] != 1 || b->uv_tiling[1] != 1)
		diff(r, "file materials with a tiling", "%s: the file's material tiles its UVs by %g, %g", where,
		     b->uv_tiling[0], b->uv_tiling[1]);
	float va[7] = { a->specular_strength, a->specular_shininess, a->shadow_darkness, a->rim_exponent,
	                a->rim_color[0], a->rim_color[1], a->rim_color[2] };
	float vb[7] = { b->specular_strength, b->specular_shininess, b->shadow_darkness, b->rim_exponent,
	                b->rim_color[0], b->rim_color[1], b->rim_color[2] };
	static const char *const names[7] = { "specular strength", "shininess", "shadow darkness", "rim exponent",
	                                      "rim red", "rim green", "rim blue" };
	/* the rim's colour is drawn only with an exponent (reign.f.glsl) */
	int nv = a->rim_exponent == 0 && b->rim_exponent == 0 ? 4 : 7;
	for (int i = 0; i < nv; i++) {
		if (!(off(va[i], vb[i]) <= TOL_VALUE))
			diff(r, "materials with other numbers", "%s: its %s is %g in the game, %g in the file", where, names[i],
			     va[i], vb[i]);
	}
	/* The colour's alpha: as the game's when the export writes it so (no alpha map, blended); with no
	 * alpha map and the alpha cut at 0.75, the same or solid where the cut leaves it whole. */
	int alpha = a->alpha_map ? ALPHA_SKIP : transparent ? ALPHA_SAME : ALPHA_SAME_OR_SOLID;
	int nc = a->nr_color_maps < b->nr_color_maps ? a->nr_color_maps : b->nr_color_maps;
	for (int k = 0; k < nc; k++) {
		char what[32];
		snprintf(what, sizeof what, "colour picture %d", k);
		compare_texture(r, a->color_maps[k], b->color_maps[k], alpha, what, where);
	}
	compare_texture(r, a->normal_map, b->normal_map, ALPHA_SKIP, "normal map", where);
	compare_texture(r, a->light_map, b->light_map, ALPHA_SKIP, "light map", where);
	compare_texture(r, a->specular_map, b->specular_map, ALPHA_SKIP, "specular map", where);
}

/* b's bones by a's numbers, by their names (the same order when the names are); -1 for one a lacks.
 * Bones of one name (AngelKnight has two "cardinalpoints") are told apart by the bone each is under,
 * as a program that writes the file again may put them in another order. */
static int *map_bones(struct rt *r, const struct model *a, const struct model *b)
{
	int *to_a = xmalloc((b->nr_bones ? b->nr_bones : 1) * sizeof *to_a);
	bool *taken = xcalloc(a->nr_bones ? a->nr_bones : 1, sizeof *taken);
	for (int i = 0; i < b->nr_bones; i++) {
		to_a[i] = -1;
		if (!r->loose && i < a->nr_bones && !strcmp(a->bones[i].name, b->bones[i].name)) {
			to_a[i] = i;
			taken[i] = true;
		}
	}
	/* by the name and the bone above, from the roots down, while that settles one */
	for (bool more = true; more;) {
		more = false;
		for (int i = 0; i < b->nr_bones; i++) {
			int pb = b->bones[i].parent;
			if (to_a[i] >= 0 || (pb >= 0 && to_a[pb] < 0))
				continue;
			int above = pb >= 0 ? to_a[pb] : -1, found = -1, n = 0;
			for (int k = 0; k < a->nr_bones; k++) {
				if (!taken[k] && a->bones[k].parent == above && !strcmp(a->bones[k].name, b->bones[i].name)) {
					found = k;
					n++;
				}
			}
			if (n == 1) {
				to_a[i] = found;
				taken[found] = true;
				more = true;
			}
		}
	}
	/* the rest by the name alone */
	for (int i = 0; i < b->nr_bones; i++) {
		for (int k = 0; to_a[i] < 0 && k < a->nr_bones; k++) {
			if (!taken[k] && !strcmp(a->bones[k].name, b->bones[i].name)) {
				to_a[i] = k;
				taken[k] = true;
			}
		}
		if (to_a[i] < 0) {
			char *u = utf(b->bones[i].name);
			diff(r, "bones the game's model lacks", "the file's bone %d \"%s\" is none of the game's", i, u);
			free(u);
		} else if (to_a[i] != i && r->loose) {
			r->bones_moved++;   /* the engine names a bone by its number in the file's own list */
		} else if (to_a[i] != i) {
			diff(r, "bones in another order", "the file's bone %d is the game's %d", i, to_a[i]);
		}
	}
	free(taken);
	return to_a;
}

static void compare_bones(struct rt *r, const struct model *a, const struct model *b, const int *to_a)
{
	if (a->nr_bones != b->nr_bones)
		diff(r, "models with another number of bones", "the game's model has %d bones, the file's %d", a->nr_bones,
		     b->nr_bones);
	for (int i = 0; i < b->nr_bones; i++) {
		int k = to_a[i];
		if (k < 0)
			continue;
		int pa = a->bones[k].parent, pb = b->bones[i].parent;
		int pbm = pb >= 0 ? to_a[pb] : -1;
		if (pa != pbm) {
			char *u = utf(a->bones[k].name);
			diff(r, "bones under another bone", "bone \"%s\": under the game's bone %d in the game, %d in the file", u, pa,
			     pbm);
			free(u);
		}
		if (r->loose)
			continue;   /* the bind is the program's: the skin matrices are compared */
		double worst = 0;
		for (int c = 0; c < 4; c++) {
			for (int e = 0; e < 4; e++)
				note_max(&worst, off(a->bones[k].inverse_bind_matrix[c][e], b->bones[i].inverse_bind_matrix[c][e]));
		}
		note_max(&r->max_bind, worst);
		if (!(worst <= TOL_BIND)) {
			char *u = utf(a->bones[k].name);
			diff(r, "bones bound elsewhere", "bone \"%s\": its inverse bind matrix differs by %.3g", u, worst);
			free(u);
		}
	}
}

/* What the corners of one mesh's triangles add up to. */
struct acc {
	const float *tile;           /* the game's material's tiling of its UVs */
	bool shift_set, lshift_set;
	float shift[2], lshift[2];   /* the whole squares the mesh's UVs and light UVs moved by */
	int moved, lmoved;
	double worst_pos, worst_uv, worst_dir, worst_color, worst_weight;
	int bad_uv, bad_dir, bad_color, bad_weight, bad_tan;
	/* loose: the places where a triangle of the game's mesh has two corners (no area) */
	float (*doubled)[3];
	int ndoubled;
};

/* Whether pos is at one of the mesh's doubled places. Blender cannot keep a normal of its own on the
 * corners around an edge of no length (its importer makes one of a triangle with two corners at one
 * place, which the game's outline opens into a sliver where a hard edge splits a point): it draws
 * them with the normal its faces make. */
static bool at_doubled(const struct acc *m, const float pos[3])
{
	for (int i = 0; i < m->ndoubled; i++) {
		if (off(pos[0], m->doubled[i][0]) <= TOL_POS && off(pos[1], m->doubled[i][1]) <= TOL_POS
		    && off(pos[2], m->doubled[i][2]) <= TOL_POS)
			return true;
	}
	return false;
}

/* Blender's normal on a corner it could not keep one on: straight up (its own z), exactly. It writes it
 * on the corners of a triangle of no area (three points on a line) and, now and then, around a point
 * where a thin shell folds back (one of Aizakku's two sides, not the other). */
static bool straight_up(const float n[3])
{
	return n[0] == 0.0f && n[1] == 1.0f && n[2] == 0.0f;
}

/* The places where a triangle of the mesh (ta of them in buf) has two corners. */
static void find_doubled(struct acc *m, const uint8_t *buf, const struct layout *lo, int ta)
{
	for (int t = 0; t < ta; t++) {
		struct corner c[3];
		for (int k = 0; k < 3; k++)
			corner_at(buf, lo, t * 3 + k, &c[k]);
		for (int k = 0; k < 3; k++) {
			const float *a = c[k].pos, *b = c[(k + 1) % 3].pos;
			if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) {
				m->doubled = xrealloc(m->doubled, (m->ndoubled + 1) * sizeof *m->doubled);
				memcpy(m->doubled[m->ndoubled++], a, sizeof m->doubled[0]);
				break;
			}
		}
	}
}

/* How far the file's UV gb is from the game's ga past whole squares, relative past 1, with the whole
 * squares in *whole. */
static double uv_off(double ga, double gb, double *whole)
{
	double s = gb - ga, w = round(s);
	*whole = w;
	return fabs(s - w) / (fabs(ga) > 1 ? fabs(ga) : 1);
}

/* Corner c of the game's triangle ca against q, the file's corner at its place. */
static void compare_corner(struct rt *r, struct acc *m, const struct corner ca[3], int c, const struct corner *q,
                           const int *to_a, int na, int nb)
{
	const struct corner *p = &ca[c];
	r->corners++;
	for (int k = 0; k < 3; k++)
		note_max(&m->worst_pos, off(p->pos[k], q->pos[k]));
	/* the normal's direction (the export makes a normal of no length point up) */
	float lp = glm_vec3_norm((float *)p->nrm), lq = glm_vec3_norm((float *)q->nrm);
	if (lp > 1e-12f && lq > 1e-12f) {
		double d = 1.0 - glm_vec3_dot((float *)p->nrm, (float *)q->nrm) / ((double)lp * lq);
		if (!(d <= TOL_DIR) && r->loose && (at_doubled(m, p->pos) || straight_up(q->nrm))) {
			r->normals_rebuilt++;
		} else {
			note_max(&m->worst_dir, d);
			if (!(d <= TOL_DIR))
				m->bad_dir++;
		}
	}
	/* the UVs: the game's times its tiling, moved by whole squares, one move a mesh */
	for (int k = 0; k < 2; k++) {
		double w, e = uv_off((double)p->uv[k] * m->tile[k], q->uv[k], &w);
		note_max(&m->worst_uv, e);
		if (!(e <= TOL_UV))
			m->bad_uv++;
		if (!m->shift_set)
			m->shift[k] = (float)w;
		else if ((float)w != m->shift[k])
			m->moved++;
	}
	m->shift_set = true;
	if (p->has_luv && q->has_luv) {
		for (int k = 0; k < 2; k++) {
			double w, e = uv_off(p->luv[k], q->luv[k], &w);
			note_max(&m->worst_uv, e);
			if (!(e <= TOL_UV))
				m->bad_uv++;
			if (!m->lshift_set)
				m->lshift[k] = (float)w;
			else if ((float)w != m->lshift[k])
				m->lmoved++;
		}
		m->lshift_set = true;
	}
	for (int k = 0; k < 4; k++) {
		double e = fabs((double)p->col[k] - q->col[k]);
		note_max(&m->worst_color, e);
		if (!(e <= r->tol_color)) {
			m->bad_color++;
			break;
		}
	}
	if (p->has_tan && q->has_tan && !tangent_defined(ca, c, m->tile)) {
		r->tangents_guessed++;
	} else if (p->has_tan && q->has_tan) {
		double d = 1.0 - glm_vec3_dot((float *)p->tan, (float *)q->tan)
		                 / ((double)glm_vec3_norm((float *)p->tan) * glm_vec3_norm((float *)q->tan) + 1e-30);
		if (!(d <= 1e-3) || p->tan[3] != q->tan[3])
			m->bad_tan++;
	}
	if (p->has_bones && q->has_bones) {
		float e = weight_diff(p, q, to_a, na, nb);
		note_max(&m->worst_weight, e);
		if (!(e <= r->tol_weight))
			m->bad_weight++;
	}
}

/* A file triangle for the search by places: its centre. */
struct tri {
	float c[3];
	int t;
};

static int tri_cmp(const void *p, const void *q)
{
	float a = ((const struct tri *)p)->c[0], b = ((const struct tri *)q)->c[0];
	return a < b ? -1 : a > b ? 1 : 0;
}

static void centre(const struct corner t[3], float c[3])
{
	for (int k = 0; k < 3; k++) {
		c[k] = (t[0].pos[k] + t[1].pos[k] + t[2].pos[k]) / 3;
		if (isnan(c[k]))
			c[k] = INFINITY;
	}
}

/* How near a file triangle at the game's places (q[c] at the game's corner c) comes to the game's
 * past them: its UVs past whole squares, its normals and colours; the choice among triangles at the
 * same places (a mesh drawn twice over itself). */
static double closeness(const struct corner p[3], const struct corner *const q[3], const float tile[2])
{
	double s = 0, w;
	for (int c = 0; c < 3; c++) {
		for (int k = 0; k < 2; k++)
			s += uv_off((double)p[c].uv[k] * tile[k], q[c]->uv[k], &w);
		for (int k = 0; k < 3; k++)
			s += fabs((double)p[c].nrm[k] - q[c]->nrm[k]);
		for (int k = 0; k < 4; k++)
			s += fabs((double)p[c].col[k] - q[c]->col[k]);
	}
	return s;
}

/* The loose match: each of the game's triangles (ta of them in ba) with the file's at its places (tb_n
 * in bb), wherever the file's mesh puts it and from whichever corner; the nearest past the places
 * when several are at them. Returns the file's triangles matched; *turned_out gets those whose
 * corners go the other way round. */
static int match_by_places(struct rt *r, struct acc *m, const uint8_t *ba, const struct layout *la, int ta,
                           const uint8_t *bb, const struct layout *lb, int tb_n, const int *to_a, int na, int nb,
                           int *turned_out)
{
	struct corner *fc = xmalloc((size_t)(tb_n ? tb_n : 1) * 3 * sizeof *fc);
	struct tri *keys = xmalloc((size_t)(tb_n ? tb_n : 1) * sizeof *keys);
	bool *used = xcalloc(tb_n ? tb_n : 1, sizeof *used);
	for (int t = 0; t < tb_n; t++) {
		for (int c = 0; c < 3; c++)
			corner_at(bb, lb, t * 3 + c, &fc[t * 3 + c]);
		centre(&fc[t * 3], keys[t].c);
		keys[t].t = t;
	}
	qsort(keys, tb_n, sizeof *keys, tri_cmp);
	int matched = 0, turned = 0;
	for (int t = 0; t < ta; t++) {
		struct corner ca[3];
		float cc[3], span[3];
		for (int c = 0; c < 3; c++)
			corner_at(ba, la, t * 3 + c, &ca[c]);
		centre(ca, cc);
		/* how far a centre may be when each corner is within TOL_POS */
		for (int k = 0; k < 3; k++) {
			float big = 1;
			for (int c = 0; c < 3; c++)
				big = fmaxf(big, fabsf(ca[c].pos[k]));
			span[k] = TOL_POS * big * 1.01f;
		}
		int lo = 0, hi = tb_n;
		while (lo < hi) {
			int mid = lo + (hi - lo) / 2;
			if (keys[mid].c[0] < cc[0] - span[0])
				lo = mid + 1;
			else
				hi = mid;
		}
		int best = -1, best_rot = 0, flipped = -1;
		double best_s = INFINITY;
		for (int i = lo; i < tb_n && keys[i].c[0] <= cc[0] + span[0]; i++) {
			int j = keys[i].t;
			if (used[j] || !(fabsf(keys[i].c[1] - cc[1]) <= span[1]) || !(fabsf(keys[i].c[2] - cc[2]) <= span[2]))
				continue;
			const struct corner *f = &fc[j * 3];
			for (int rot = 0; rot < 3; rot++) {
				const struct corner *q[3] = { &f[rot], &f[(rot + 1) % 3], &f[(rot + 2) % 3] };
				if (!same_place(&ca[0], q[0]) || !same_place(&ca[1], q[1]) || !same_place(&ca[2], q[2])) {
					if (flipped < 0 && same_place(&ca[0], &f[rot]) && same_place(&ca[1], &f[(rot + 2) % 3])
					    && same_place(&ca[2], &f[(rot + 1) % 3]))
						flipped = j;
					continue;
				}
				double s = closeness(ca, q, m->tile);
				if (s < best_s) {
					best_s = s;
					best = j;
					best_rot = rot;
				}
			}
			if (best >= 0 && best_s == 0)
				break;
		}
		if (best >= 0) {
			used[best] = true;
			matched++;
			r->triangles++;
			if (best != t || best_rot)
				r->triangles_moved++;
			const struct corner *f = &fc[best * 3];
			for (int c = 0; c < 3; c++)
				compare_corner(r, m, ca, c, &f[(best_rot + c) % 3], to_a, na, nb);
		} else if (flipped >= 0) {
			used[flipped] = true;
			turned++;
		} else {
			r->skipped++;   /* a triangle the export left out, or a difference the counts show */
		}
	}
	free(fc);
	free(keys);
	free(used);
	*turned_out = turned;
	return matched;
}

/* Mesh i of the game's model and mesh j of the file's (the same i in a file the export wrote): their
 * numbers, their materials, and their triangles corner by corner. */
static void compare_mesh(struct rt *r, const struct model *a, const struct model *b, int i, int j, const int *to_a)
{
	const struct mesh *ma = &a->meshes[i], *mb = &b->meshes[j];
	char *mname = utf(ma->name);
	char where[300];
	snprintf(where, sizeof where, "mesh %d \"%s\"", i, mname);
	free(mname);
	if (strcmp(ma->name, mb->name)) {
		char *u = utf(mb->name);
		diff(r, "meshes named otherwise", "%s is \"%s\" in the file", where, u);
		free(u);
	}
	if (ma->flags != mb->flags)
		diff(r, "meshes with other flags", "%s: flags 0x%x in the game, 0x%x in the file", where, ma->flags, mb->flags);
	if (ma->is_transparent != mb->is_transparent)
		diff(r, "meshes blended in one and not the other", "%s is %sblended in the game, %sin the file", where,
		     ma->is_transparent ? "" : "not ", mb->is_transparent ? "" : "not ");
	if (ma->hidden != mb->hidden)
		diff(r, "meshes hidden in one and not the other", "%s", where);
	float va[10] = { ma->outline_color[0], ma->outline_color[1], ma->outline_color[2], ma->outline_thickness,
	                 ma->uv_scroll[0], ma->uv_scroll[1], ma->specular_color[0], ma->specular_color[1],
	                 ma->specular_color[2], ma->specular_power };
	float vb[10] = { mb->outline_color[0], mb->outline_color[1], mb->outline_color[2], mb->outline_thickness,
	                 mb->uv_scroll[0], mb->uv_scroll[1], mb->specular_color[0], mb->specular_color[1],
	                 mb->specular_color[2], mb->specular_power };
	static const char *const names[10] = { "outline red", "outline green", "outline blue", "outline width",
	                                       "UV scroll u", "UV scroll v", "specular red", "specular green",
	                                       "specular blue", "specular power" };
	for (int k = 0; k < 10; k++) {
		if (!(off(va[k], vb[k]) <= TOL_VALUE))
			diff(r, "meshes with other numbers", "%s: its %s is %g in the game, %g in the file", where, names[k], va[k],
			     vb[k]);
	}
	const struct material *mat_a = &a->materials[ma->material], *mat_b = &b->materials[mb->material];
	compare_material(r, mat_a, mat_b, ma->is_transparent, where);

	struct layout la, lb;
	uint8_t *ba = read_mesh(ma, &la), *bb = read_mesh(mb, &lb);
	if ((la.luv >= 0) != (lb.luv >= 0))
		diff(r, "meshes with light UVs in one and not the other", "%s: %s in the game, %s in the file", where,
		     la.luv >= 0 ? "light UVs" : "none", lb.luv >= 0 ? "light UVs" : "none");
	if ((la.tan >= 0) != (lb.tan >= 0))
		diff(r, "meshes with tangents in one and not the other", "%s", where);
	if ((la.ids >= 0) != (lb.ids >= 0))
		diff(r, "meshes with bones in one and not the other", "%s", where);
	if (la.blend >= 0 && lb.blend < 0)
		diff(r, "blend pictures left out", "%s: the game's mesh blends a second picture by its points", where);

	struct acc m = { .tile = mat_a->uv_tiling };
	int ta = ma->nr_vertices / 3, tb_n = mb->nr_vertices / 3, tb = 0, turned = 0;
	if (r->loose) {
		find_doubled(&m, ba, &la, ta);
		tb = match_by_places(r, &m, ba, &la, ta, bb, &lb, tb_n, to_a, a->nr_bones, b->nr_bones, &turned);
	} else {
		for (int t = 0; t < ta; t++) {
			struct corner ca[3], cb[3];
			if (tb >= tb_n) {
				r->skipped += ta - t;
				break;
			}
			bool match = true;
			for (int c = 0; c < 3; c++) {
				corner_at(ba, &la, t * 3 + c, &ca[c]);
				corner_at(bb, &lb, tb * 3 + c, &cb[c]);
				if (!same_place(&ca[c], &cb[c]))
					match = false;
			}
			if (!match) {
				r->skipped++;   /* a triangle the export left out, or a difference the counts show */
				continue;
			}
			tb++;
			r->triangles++;
			for (int c = 0; c < 3; c++)
				compare_corner(r, &m, ca, c, &cb[c], to_a, a->nr_bones, b->nr_bones);
		}
	}
	if (turned)
		diff(r, "triangles turned over", "%s: %d triangles go round the other way in the file (their front is the "
		     "game's back)", where, turned);
	if (tb + turned < tb_n)
		diff(r, "triangles the game's model lacks", "%s: %d of the file's %d triangles match none of the game's", where,
		     tb_n - tb - turned, tb_n);
	if (!(m.worst_pos <= TOL_POS))
		diff(r, "points elsewhere", "%s: a point is off by %.3g", where, m.worst_pos);
	if (m.bad_dir)
		diff(r, "normals turned", "%s: %d normals, up to %.3g off", where, m.bad_dir, m.worst_dir);
	if (m.bad_uv)
		diff(r, "UVs elsewhere", "%s: %d UVs, up to %.3g off (past whole squares)", where, m.bad_uv, m.worst_uv);
	if (m.moved || m.lmoved)
		diff(r, "UVs moved by whole squares unevenly", "%s: %d UVs and %d light UVs moved by other whole squares than "
		     "the mesh's first", where, m.moved, m.lmoved);
	if (m.bad_color)
		diff(r, "colours that differ", "%s: %d points, up to %.3g off", where, m.bad_color, m.worst_color);
	if (m.bad_tan)
		diff(r, "tangents that differ", "%s: %d points", where, m.bad_tan);
	if (m.bad_weight)
		diff(r, "weights that differ", "%s: %d points, a bone's weight up to %.3g off", where, m.bad_weight,
		     m.worst_weight);
	note_max(&r->max_pos, m.worst_pos);
	note_max(&r->max_uv, m.worst_uv);
	note_max(&r->max_dir, m.worst_dir);
	note_max(&r->max_color, m.worst_color);
	note_max(&r->max_weight, m.worst_weight);
	free(m.doubled);
	free(ba);
	free(bb);
}

/* The file's meshes matched with the game's by name, in order among meshes of one name (loose). */
static void compare_meshes_by_name(struct rt *r, const struct model *a, const struct model *b, const int *to_a)
{
	bool *taken = xcalloc(b->nr_meshes ? b->nr_meshes : 1, sizeof *taken);
	for (int i = 0; i < a->nr_meshes; i++) {
		int j = 0;
		while (j < b->nr_meshes && (taken[j] || strcmp(a->meshes[i].name, b->meshes[j].name)))
			j++;
		if (j == b->nr_meshes) {
			char *u = utf(a->meshes[i].name);
			diff(r, "meshes the file lacks", "mesh %d \"%s\": the file has no mesh of its name left", i, u);
			free(u);
			continue;
		}
		taken[j] = true;
		if (j != i)
			r->meshes_moved++;
		compare_mesh(r, a, b, i, j, to_a);
	}
	for (int j = 0; j < b->nr_meshes; j++) {
		if (!taken[j]) {
			char *u = utf(b->meshes[j].name);
			diff(r, "meshes the game's model lacks", "the file's mesh %d \"%s\" is none of the game's", j, u);
			free(u);
		}
	}
	free(taken);
}

/* ---- the walk mesh ---- */

/* The reader's rules for a walk mesh (rq_glb.c's build_walk): a point within WALK_WELD of a point
 * before it in the file is welded into it, then a triangle whose corners repeat, or of less area
 * than WALK_NO_AREA, is left out. */
#define WALK_WELD 0.001
#define WALK_NO_AREA 1e-6
/* two corners at one place: a weld moves a point by 1 mm at most, and a chain of points each within
 * 1 mm of the next may weld another way in another program's order */
#define WALK_NEAR 2e-3

struct walk_cell {
	int64_t k[3];
	int first;             /* the first point kept in this cubic millimetre, -1: none */
};

static uint64_t walk_hash(const int64_t k[3])
{
	uint64_t h = (uint64_t)k[0] * 0x9E3779B97F4A7C15ull ^ (uint64_t)k[1] * 0xC2B2AE3D27D4EB4Full
	             ^ (uint64_t)k[2] * 0x165667B19E3779F9ull;
	return h ^ (h >> 31);
}

static struct walk_cell *walk_cell(struct walk_cell *cells, size_t cap, const int64_t k[3], bool add)
{
	for (size_t i = (size_t)walk_hash(k) & (cap - 1);; i = (i + 1) & (cap - 1)) {
		struct walk_cell *c = &cells[i];
		if (c->first < 0) {
			if (!add)
				return NULL;
			memcpy(c->k, k, sizeof c->k);
			return c;
		}
		if (c->k[0] == k[0] && c->k[1] == k[1] && c->k[2] == k[2])
			return c;
	}
}

/* The reader's weld (rq_glb.c's weld_points): map[i] is the first point before i within WALK_WELD
 * of it that is its own, or i. The points welded into others. */
static int walk_weld(const float (*pos)[3], int n, int *map)
{
	size_t cap = 16;
	while (cap < (size_t)n * 2 + 16)
		cap *= 2;
	struct walk_cell *cells = xmalloc(cap * sizeof *cells);
	for (size_t i = 0; i < cap; i++)
		cells[i].first = -1;
	int *next = xmalloc((n ? n : 1) * sizeof *next);
	int joined = 0;
	for (int i = 0; i < n; i++) {
		const float *p = pos[i];
		map[i] = i;
		next[i] = -1;
		int64_t k[3];
		for (int a = 0; a < 3; a++)
			k[a] = (int64_t)floor((double)p[a] / WALK_WELD);
		int best = -1;
		for (int dx = -1; dx <= 1; dx++) {
			for (int dy = -1; dy <= 1; dy++) {
				for (int dz = -1; dz <= 1; dz++) {
					int64_t q[3] = { k[0] + dx, k[1] + dy, k[2] + dz };
					struct walk_cell *c = walk_cell(cells, cap, q, false);
					for (int s = c ? c->first : -1; s >= 0; s = next[s]) {
						double d = 0;
						for (int a = 0; a < 3; a++)
							d += ((double)pos[s][a] - p[a]) * ((double)pos[s][a] - p[a]);
						if (d <= WALK_WELD * WALK_WELD && (best < 0 || s < best))
							best = s;
					}
				}
			}
		}
		if (best >= 0) {
			map[i] = best;
			joined++;
			continue;
		}
		struct walk_cell *c = walk_cell(cells, cap, k, true);
		next[i] = c->first;
		c->first = i;
	}
	free(next);
	free(cells);
	return joined;
}

static double walk_area(const float *a, const float *b, const float *c)
{
	double e1[3], e2[3];
	for (int k = 0; k < 3; k++) {
		e1[k] = (double)b[k] - a[k];
		e2[k] = (double)c[k] - a[k];
	}
	double n0 = e1[1] * e2[2] - e1[2] * e2[1], n1 = e1[2] * e2[0] - e1[0] * e2[2], n2 = e1[0] * e2[1] - e1[1] * e2[0];
	return sqrt(n0 * n0 + n1 * n1 + n2 * n2) / 2;
}

static void sort3(uint32_t t[3])
{
	uint32_t s;
	if (t[0] > t[1]) { s = t[0]; t[0] = t[1]; t[1] = s; }
	if (t[1] > t[2]) { s = t[1]; t[1] = t[2]; t[2] = s; }
	if (t[0] > t[1]) { s = t[0]; t[0] = t[1]; t[1] = s; }
}

/* The game's walk mesh as the file should bring it: the export's rules on the game's .POL meshes
 * named "collision", in their order (a triangle with an index past its list, a number that is not
 * one or two corners at one place left out; each place one point, in the order the triangles name
 * them), then the reader's (the weld, the triangles of no area). orig[t]: the game's triangle (its
 * number in the engine's collider, which takes the first mesh alone) that triangle t is, or -1;
 * key[t]: its three points sorted, which triangles at one place share. */
struct walk_expect {
	struct pol_mesh mesh;
	int *orig;
	uint32_t (*key)[3];
	int meshes, export_dropped, joined, dropped;
};

struct walk_place_slot {
	float p[3];
	int id;                /* -1: empty */
};

static int walk_point(struct walk_place_slot *slots, uint32_t mask, float (*pos)[3], int *np, const float p[3])
{
	uint32_t h = 2166136261u;
	const uint8_t *b = (const uint8_t *)p;
	for (size_t i = 0; i < 3 * sizeof(float); i++)
		h = (h ^ b[i]) * 16777619u;
	for (h &= mask; slots[h].id >= 0; h = (h + 1) & mask) {
		if (!memcmp(slots[h].p, p, 3 * sizeof(float)))
			return slots[h].id;
	}
	memcpy(slots[h].p, p, 3 * sizeof(float));
	memcpy(pos[*np], p, 3 * sizeof(float));
	return slots[h].id = (*np)++;
}

static bool expect_walk(const struct pol *pol, struct walk_expect *w)
{
	memset(w, 0, sizeof *w);
	int nt = 0;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		if (pol->meshes[i] && !strcmp(pol->meshes[i]->name, "collision")) {
			nt += (int)pol->meshes[i]->nr_triangles;
			w->meshes++;
		}
	}
	if (!w->meshes)
		return false;
	float (*pos)[3] = xmalloc(((size_t)nt * 3 + 1) * sizeof *pos);
	uint32_t (*tc)[3] = xmalloc(((size_t)nt + 1) * sizeof *tc);
	int *torig = xmalloc(((size_t)nt + 1) * sizeof *torig);
	uint32_t cap = 16;
	while (cap < (uint32_t)nt * 6 + 16)
		cap *= 2;
	struct walk_place_slot *slots = xmalloc(cap * sizeof *slots);
	for (uint32_t i = 0; i < cap; i++)
		slots[i].id = -1;
	int np = 0, nk = 0;
	bool first = true;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		const struct pol_mesh *m = pol->meshes[i];
		if (!m || strcmp(m->name, "collision"))
			continue;
		for (uint32_t t = 0; t < m->nr_triangles; t++) {
			const struct pol_triangle *tr = &m->triangles[t];
			float p[3][3];
			bool bad = false;
			for (int c = 0; c < 3 && !bad; c++) {
				if (tr->vert_index[c] >= m->nr_vertices) {
					bad = true;
					break;
				}
				for (int a = 0; a < 3; a++) {
					float f = m->vertices[tr->vert_index[c]].pos[a];
					p[c][a] = f == 0.f ? 0.f : f;   /* -0 as 0, as the export takes it */
					bad |= !isfinite(f);
				}
			}
			if (bad || !memcmp(p[0], p[1], sizeof p[0]) || !memcmp(p[1], p[2], sizeof p[0])
			    || !memcmp(p[0], p[2], sizeof p[0])) {
				w->export_dropped++;
				continue;
			}
			for (int c = 0; c < 3; c++)
				tc[nk][c] = (uint32_t)walk_point(slots, cap - 1, pos, &np, p[c]);
			torig[nk++] = first ? (int)t : -1;
		}
		first = false;
	}
	free(slots);
	int *map = xmalloc(((size_t)np + 1) * sizeof *map);
	w->joined = walk_weld((const float (*)[3])pos, np, map);
	int *to = xmalloc(((size_t)np + 1) * sizeof *to);
	for (int i = 0; i < np; i++)
		to[i] = -1;
	w->mesh.name = "collision";
	w->mesh.triangles = xcalloc((size_t)nk + 1, sizeof *w->mesh.triangles);
	w->mesh.vertices = xcalloc((size_t)np + 1, sizeof *w->mesh.vertices);
	w->orig = xmalloc(((size_t)nk + 1) * sizeof *w->orig);
	w->key = xmalloc(((size_t)nk + 1) * sizeof *w->key);
	int ne = 0, nv = 0;
	for (int t = 0; t < nk; t++) {
		uint32_t c[3];
		for (int k = 0; k < 3; k++)
			c[k] = (uint32_t)map[tc[t][k]];
		if (c[0] == c[1] || c[1] == c[2] || c[0] == c[2] || !(walk_area(pos[c[0]], pos[c[1]], pos[c[2]]) >= WALK_NO_AREA)) {
			w->dropped++;
			continue;
		}
		for (int k = 0; k < 3; k++) {
			if (to[c[k]] < 0) {
				to[c[k]] = nv;
				memcpy(w->mesh.vertices[nv++].pos, pos[c[k]], sizeof w->mesh.vertices[0].pos);
			}
			w->mesh.triangles[ne].vert_index[k] = (uint32_t)to[c[k]];
			w->key[ne][k] = (uint32_t)to[c[k]];
		}
		sort3(w->key[ne]);
		w->orig[ne++] = torig[t];
	}
	w->mesh.nr_vertices = (uint32_t)nv;
	w->mesh.nr_triangles = (uint32_t)ne;
	free(pos);
	free(tc);
	free(torig);
	free(map);
	free(to);
	return true;
}

static void expect_free(struct walk_expect *w)
{
	free(w->mesh.vertices);
	free(w->mesh.triangles);
	free(w->orig);
	free(w->key);
}

/* A walk triangle's place for the messages, in Blender's terms (X east, Y north) with its cell. */
static const char *walk_where(const float c[3][3], char *buf, size_t n)
{
	double x = ((double)c[0][0] + c[1][0] + c[2][0]) / 3, y = -((double)c[0][2] + c[1][2] + c[2][2]) / 3;
	snprintf(buf, n, "the walk triangle at X %.2f, Y %.2f (cell %d,%d)", x, y, (int)floor(x / 4), (int)floor(y / 4));
	return buf;
}

static bool walk_near(const float a[3], const float b[3])
{
	return fabsf(a[0] - b[0]) <= WALK_NEAR && fabsf(a[1] - b[1]) <= WALK_NEAR && fabsf(a[2] - b[2]) <= WALK_NEAR;
}

/* 1: b's corners are at a's, from some corner on; -1: the other way round; 0: elsewhere. */
static int walk_same_place(const float a[3][3], const float b[3][3])
{
	for (int k = 0; k < 3; k++) {
		if (walk_near(a[0], b[k]) && walk_near(a[1], b[(k + 1) % 3]) && walk_near(a[2], b[(k + 2) % 3]))
			return 1;
	}
	for (int k = 0; k < 3; k++) {
		if (walk_near(a[0], b[k]) && walk_near(a[1], b[(k + 2) % 3]) && walk_near(a[2], b[(k + 1) % 3]))
			return -1;
	}
	return 0;
}

struct walk_order {
	double x;
	int i;
};

static int walk_order_cmp(const void *p, const void *q)
{
	const struct walk_order *a = p, *b = q;
	if (a->x != b->x)
		return a->x < b->x ? -1 : 1;
	return a->i - b->i;
}

/* The first of ord (sorted by x) at x or past it. */
static int walk_from(const struct walk_order *ord, int n, double x)
{
	int lo = 0, hi = n;
	while (lo < hi) {
		int mid = (lo + hi) / 2;
		if (ord[mid].x < x)
			lo = mid + 1;
		else
			hi = mid;
	}
	return lo;
}

/* Triangle t's neighbours in collider c by their places (key of the expected triangle each is at:
 * to_e maps c's numbers to the expected's, NULL when c is the expected), sorted: a neighbour at no
 * expected place is { -2, ... }, none { -1, ... }. The links. */
static int walk_links(struct collider *c, int t, const int *to_e, const uint32_t (*key)[3], uint32_t out[3][3])
{
	int nb[3], links = 0;
	collider_neighbors(c, t, nb);
	for (int i = 0; i < 3; i++) {
		int e = nb[i] < 0 ? -1 : to_e ? to_e[nb[i]] : nb[i];
		if (nb[i] < 0) {
			out[i][0] = out[i][1] = out[i][2] = UINT32_MAX;
			continue;
		}
		links++;
		if (e < 0)
			out[i][0] = out[i][1] = out[i][2] = UINT32_MAX - 1;
		else
			memcpy(out[i], key[e], sizeof out[i]);
	}
	for (int i = 0; i < 2; i++) {
		for (int j = 0; j < 2 - i; j++) {
			if (memcmp(out[j], out[j + 1], sizeof out[j]) > 0) {
				uint32_t s[3];
				memcpy(s, out[j], sizeof s);
				memcpy(out[j], out[j + 1], sizeof s);
				memcpy(out[j + 1], s, sizeof s);
			}
		}
	}
	return links;
}

/* The links in a and not in b (each sorted, as walk_links gives them; none left out). */
static int walk_links_not_in(const uint32_t a[3][3], const uint32_t b[3][3])
{
	bool used[3] = { false };
	int n = 0;
	for (int i = 0; i < 3; i++) {
		if (a[i][0] == UINT32_MAX)
			continue;
		bool found = false;
		for (int j = 0; j < 3 && !found; j++) {
			if (!used[j] && !memcmp(a[i], b[j], sizeof a[i]))
				used[j] = found = true;
		}
		n += !found;
	}
	return n;
}

/* The boundary edges of ce and cb matched by place in x and z, either way round: the ones of each
 * at no place of the other's counted (and the first few named). */
static void compare_walk_edges(struct rt *r, struct collider *ce, struct collider *cb)
{
	int ne = (int)ce->nr_edges, nb = (int)cb->nr_edges;
	float (*es)[4] = xmalloc(((size_t)ne + 1) * sizeof *es);
	struct walk_order *ord = xmalloc(((size_t)ne + 1) * sizeof *ord);
	bool *taken = xcalloc((size_t)ne + 1, sizeof *taken);
	for (int i = 0; i < ne; i++) {
		collider_edge(ce, i, es[i]);
		ord[i] = (struct walk_order){ ((double)es[i][0] + es[i][2]) / 2, i };
	}
	qsort(ord, ne, sizeof *ord, walk_order_cmp);
	for (int i = 0; i < nb; i++) {
		float s[4];
		collider_edge(cb, i, s);
		double x = ((double)s[0] + s[2]) / 2;
		int found = -1;
		for (int k = walk_from(ord, ne, x - WALK_NEAR * 1.5); k < ne && ord[k].x <= x + WALK_NEAR * 1.5; k++) {
			const float *e = es[ord[k].i];
			if (taken[ord[k].i])
				continue;
			bool same = fabsf(e[0] - s[0]) <= WALK_NEAR && fabsf(e[1] - s[1]) <= WALK_NEAR
			            && fabsf(e[2] - s[2]) <= WALK_NEAR && fabsf(e[3] - s[3]) <= WALK_NEAR;
			bool back = fabsf(e[0] - s[2]) <= WALK_NEAR && fabsf(e[1] - s[3]) <= WALK_NEAR
			            && fabsf(e[2] - s[0]) <= WALK_NEAR && fabsf(e[3] - s[1]) <= WALK_NEAR;
			if (same || back) {
				found = ord[k].i;
				break;
			}
		}
		if (found >= 0)
			taken[found] = true;
		else
			diff(r, "walk mesh edges at no place of the game's", "the file's walk mesh ends at the edge from X %.2f, Y %.2f "
			     "to X %.2f, Y %.2f (cell %d,%d), where the game's does not", s[0], -s[1], s[2], -s[3],
			     (int)floor(x / 4), (int)floor(-((double)s[1] + s[3]) / 2 / 4));
	}
	for (int i = 0; i < ne; i++) {
		if (!taken[i])
			diff(r, "walk mesh edges the file lacks", "the game's walk mesh ends at the edge from X %.2f, Y %.2f to "
			     "X %.2f, Y %.2f (cell %d,%d), where the file's does not", es[i][0], -es[i][1], es[i][2], -es[i][3],
			     (int)floor(((double)es[i][0] + es[i][2]) / 2 / 4), (int)floor(-((double)es[i][1] + es[i][3]) / 2 / 4));
	}
	free(es);
	free(ord);
	free(taken);
}

/* The walk mesh, which the engine's collider takes (the party's floor, its paths and its walls):
 * the file's triangles matched with the expected's (struct walk_expect) by their places, wherever
 * the file's list puts them and from whichever corner; each one's neighbours, by their places, and
 * the edges where the floor ends, the same. The links the reader's weld makes or loses against the
 * game's own (points the game keeps apart within 1 mm, which it does not link across; triangles of
 * no area) are counted, not differences: the reader is made so. out gets "walk". */
static void compare_walk(struct rt *r, struct rb3d_view *game, const struct rb3d_model *m, struct collider *ca,
                         struct collider *cb, const struct rq_glb_info *info, cJSON *out)
{
	struct archive *aar = rb3d_view_plugin(game)->aar;
	const char *base = strrchr(m->path, '\\');
	struct archive_data *f = RE_get_aar_entry(aar, m->path, base ? base + 1 : m->path, ".POL");
	struct pol *pol = f ? pol_parse(f->data, f->size) : NULL;
	if (f)
		archive_free_data(f);
	if (!pol) {
		diff(r, "game models whose .POL does not read", "%s.POL does not read", m->path);
		return;
	}
	struct walk_expect w;
	if (!expect_walk(pol, &w)) {
		pol_free(pol);
		return;
	}
	pol_free(pol);
	r->walk_left_out = w.export_dropped;
	struct collider *ce = collider_create(&w.mesh);
	int ne = (int)ce->nr_triangles, nb = (int)cb->nr_triangles, na = (int)ca->nr_triangles;
	cJSON *o = cJSON_AddObjectToObject(out, "walk");
	cJSON_AddNumberToObject(o, "game_meshes", w.meshes);
	cJSON_AddNumberToObject(o, "game_triangles", na);
	cJSON_AddNumberToObject(o, "left_out_by_the_export", w.export_dropped);
	cJSON_AddNumberToObject(o, "expected_points_welded", w.joined);
	cJSON_AddNumberToObject(o, "expected_triangles_dropped", w.dropped);
	cJSON_AddNumberToObject(o, "expected_triangles", ne);
	cJSON_AddNumberToObject(o, "file_points_welded", info->walk_joined);
	cJSON_AddNumberToObject(o, "file_triangles_dropped", info->walk_dropped);
	cJSON_AddNumberToObject(o, "file_triangles", nb);
	if (ne != nb)
		diff(r, "walk meshes of another size", "the game's walk mesh, welded and its triangles of no area left out as the "
		     "reader does, has %d triangles, the file's %d", ne, nb);

	/* the file's triangles at the expected's places: the same number first (an export read back keeps
	 * the order, and Blender mostly does), else the first at that place */
	float (*ec)[3][3] = xmalloc(((size_t)ne + 1) * sizeof *ec);
	struct walk_order *ord = xmalloc(((size_t)ne + 1) * sizeof *ord);
	bool *taken = xcalloc((size_t)ne + 1, sizeof *taken);
	for (int e = 0; e < ne; e++) {
		collider_corners(ce, e, ec[e]);
		ord[e] = (struct walk_order){ ((double)ec[e][0][0] + ec[e][1][0] + ec[e][2][0]) / 3, e };
	}
	qsort(ord, ne, sizeof *ord, walk_order_cmp);
	int *to_e = xmalloc(((size_t)nb + 1) * sizeof *to_e);
	int moved = 0;
	char pa[200], pb[200];
	for (int b = 0; b < nb; b++) {
		float c[3][3];
		collider_corners(cb, b, c);
		to_e[b] = -1;
		if (b < ne && !taken[b] && walk_same_place(ec[b], c) == 1) {
			to_e[b] = b;
			taken[b] = true;
			continue;
		}
		double x = ((double)c[0][0] + c[1][0] + c[2][0]) / 3;
		int turned = -1;
		for (int k = walk_from(ord, ne, x - WALK_NEAR * 1.5); k < ne && ord[k].x <= x + WALK_NEAR * 1.5; k++) {
			int e = ord[k].i;
			if (taken[e])
				continue;
			int s = walk_same_place(ec[e], c);
			if (s == 1) {
				to_e[b] = e;
				break;
			}
			if (s < 0 && turned < 0)
				turned = e;
		}
		if (to_e[b] < 0 && turned >= 0) {
			to_e[b] = turned;
			diff(r, "walk triangles turned over", "%s faces down in the file: the party cannot walk on it",
			     walk_where(c, pa, sizeof pa));
		}
		if (to_e[b] < 0) {
			diff(r, "walk triangles at no place of the game's", "the file's %s is at no place of the game's",
			     walk_where(c, pa, sizeof pa) + 4);
			continue;
		}
		taken[to_e[b]] = true;
		moved++;
	}
	for (int e = 0; e < ne; e++) {
		if (!taken[e])
			diff(r, "walk triangles the file lacks", "the game's %s is not in the file", walk_where(ec[e], pa, sizeof pa) + 4);
	}
	cJSON_AddNumberToObject(o, "moved", moved);

	/* each one's neighbours, by their places */
	int links = 0;
	for (int b = 0; b < nb; b++) {
		if (to_e[b] < 0)
			continue;
		uint32_t lb[3][3], le[3][3];
		int nlb = walk_links(cb, b, to_e, (const uint32_t (*)[3])w.key, lb);
		int nle = walk_links(ce, to_e[b], NULL, (const uint32_t (*)[3])w.key, le);
		links += nlb;
		if (memcmp(lb, le, sizeof lb))
			diff(r, "walk triangles with other neighbours", "%s has %d neighbours in the game's walk mesh, welded as the "
			     "reader welds it, and %d in the file's, %d of them elsewhere", walk_where(ec[to_e[b]], pa, sizeof pa), nle,
			     nlb, walk_links_not_in((const uint32_t (*)[3])lb, (const uint32_t (*)[3])le));
	}
	cJSON_AddNumberToObject(o, "links", links / 2);
	compare_walk_edges(r, ce, cb);
	cJSON_AddNumberToObject(o, "edges", cb->nr_edges);

	/* what the reader's weld changes against the game's own collider, by places */
	int *a_to_e = xmalloc(((size_t)na + 1) * sizeof *a_to_e);
	for (int a = 0; a < na; a++)
		a_to_e[a] = -1;
	for (int e = 0; e < ne; e++) {
		if (w.orig[e] >= 0 && w.orig[e] < na)
			a_to_e[w.orig[e]] = e;
	}
	int made = 0, lost = 0, game_links = 0;
	cJSON *weld = cJSON_AddObjectToObject(o, "weld");
	cJSON *first = cJSON_CreateArray();
	for (int a = 0; a < na; a++) {
		uint32_t la[3][3];
		int nla = walk_links(ca, a, a_to_e, (const uint32_t (*)[3])w.key, la);
		game_links += nla;
		float c[3][3];
		collider_corners(ca, a, c);
		if (a_to_e[a] < 0) {
			lost += nla;
			if (nla && cJSON_GetArraySize(first) < MAX_SHOWN * 2) {
				char line[400];
				snprintf(line, sizeof line, "%s, of no area once welded, is left out with its %d links",
				         walk_where(c, pa, sizeof pa), nla);
				cJSON_AddItemToArray(first, cJSON_CreateString(line));
			}
			continue;
		}
		uint32_t le[3][3];
		walk_links(ce, a_to_e[a], NULL, (const uint32_t (*)[3])w.key, le);
		int lost_here = walk_links_not_in((const uint32_t (*)[3])la, (const uint32_t (*)[3])le);
		int made_here = walk_links_not_in((const uint32_t (*)[3])le, (const uint32_t (*)[3])la);
		lost += lost_here;
		made += made_here;
		if ((lost_here || made_here) && cJSON_GetArraySize(first) < MAX_SHOWN * 2) {
			char line[400];
			snprintf(line, sizeof line, "%s: %d links made, %d lost", walk_where(c, pb, sizeof pb), made_here, lost_here);
			cJSON_AddItemToArray(first, cJSON_CreateString(line));
		}
	}
	cJSON_AddNumberToObject(o, "game_links", game_links / 2);
	cJSON_AddNumberToObject(weld, "links_made", made / 2);
	cJSON_AddNumberToObject(weld, "links_lost", lost / 2);
	cJSON_AddItemToObject(weld, "first", first);
	free(a_to_e);
	free(to_e);
	free(ec);
	free(ord);
	free(taken);
	collider_free(ce);
	expect_free(&w);
}

/* A game room read as a mod's room (rq_glb_open_room): taken or refused by the rules a mod's room
 * keeps, with its walk mesh and its floor cells. The game's markers are its code's, so a room's
 * own check (rq_glb_room_check) is not made. out gets "room". */
static void room_verdict(const uint8_t *data, size_t size, const char *name, cJSON *out)
{
	struct rq_glb_report report = { 0 };
	struct rq_glb *glb = rq_glb_open_room(data, size, name, NULL, NULL, &report);
	cJSON *o = cJSON_AddObjectToObject(out, "room");
	cJSON_AddBoolToObject(o, "taken", glb != NULL);
	cJSON_AddNumberToObject(o, "errors", report.nerrors);
	cJSON *errs = cJSON_AddArrayToObject(o, "first");
	cJSON *notes = cJSON_AddArrayToObject(o, "notes");
	for (int i = 0; i < report.nproblems; i++) {
		if (report.problems[i].error && cJSON_GetArraySize(errs) < MAX_SHOWN * 2)
			cJSON_AddItemToArray(errs, cJSON_CreateString(report.problems[i].text));
		else if (!report.problems[i].error)
			cJSON_AddItemToArray(notes, cJSON_CreateString(report.problems[i].text));
	}
	if (glb) {
		struct rq_glb_info info;
		rq_glb_info(glb, &info);
		cJSON_AddNumberToObject(o, "floor", info.floor);
		cJSON_AddNumberToObject(o, "walk_triangles", info.walk_triangles);
		cJSON_AddNumberToObject(o, "walk_points", info.walk_points);
		rq_glb_free(glb);
	}
	rq_glb_report_free(&report);
}

static void compare_models(struct rt *r, const struct model *a, const struct model *b, int **to_a_out)
{
	int *to_a = map_bones(r, a, b);
	*to_a_out = to_a;
	compare_bones(r, a, b, to_a);
	if (r->loose) {
		compare_meshes_by_name(r, a, b, to_a);
	} else {
		if (a->nr_meshes != b->nr_meshes) {
			diff(r, "models with another number of meshes", "the game's model draws %d meshes, the file's %d",
			     a->nr_meshes, b->nr_meshes);
		}
		int nm = a->nr_meshes < b->nr_meshes ? a->nr_meshes : b->nr_meshes;
		for (int i = 0; i < nm; i++)
			compare_mesh(r, a, b, i, i, to_a);
	}
	if (a->has_transparent_mesh != b->has_transparent_mesh)
		diff(r, "models blended in one and not the other", "the game's model has%s a blended mesh, the file's%s",
		     a->has_transparent_mesh ? "" : " no", b->has_transparent_mesh ? "" : " no");
	/* the walk meshes themselves: compare_walk */
	if (!a->collider != !b->collider)
		diff(r, "walk meshes in one and not the other", "the game's model %s, the file's %s",
		     a->collider ? "has one" : "has none", b->collider ? "has one" : "has none");
	double worst = 0;
	for (int s = 0; s < 2; s++) {
		for (int k = 0; k < 3; k++)
			note_max(&worst, off(a->aabb[s][k], b->aabb[s][k]));
	}
	if (!(worst <= TOL_POS))
		diff(r, "boxes of another size", "the box around the model differs by %.3g (game %.4g %.4g %.4g to %.4g %.4g %.4g, "
		     "file %.4g %.4g %.4g to %.4g %.4g %.4g)", worst, a->aabb[0][0], a->aabb[0][1], a->aabb[0][2], a->aabb[1][0],
		     a->aabb[1][1], a->aabb[1][2], b->aabb[0][0], b->aabb[0][1], b->aabb[0][2], b->aabb[1][0], b->aabb[1][1],
		     b->aabb[1][2]);
}

/* ---- the motions ---- */

/* Each bone's skin matrix on frame f of mot, as update_bones makes it (reign.c). */
static void pose(const struct model *mdl, const struct mot *mot, int f, mat4 *skin, mat4 *posed)
{
	for (int i = 0; i < mdl->nr_bones; i++) {
		const struct mot_frame *mf = &mot->motions[i]->frames[f];
		mat4 t;
		glm_translate_make(t, (float *)mf->pos);
		glm_quat_rotate(t, (float *)mf->rotq, t);
		int p = mdl->bones[i].parent;
		if (p >= 0 && p < i)
			glm_mat4_mul(posed[p], t, t);
		glm_mat4_copy(t, posed[i]);
		glm_mat4_mul(t, (vec4 *)mdl->bones[i].inverse_bind_matrix, skin[i]);
	}
}

/* The game's MOT and the file's animation of the same motion: their frames, texture frames, and every
 * bone's skin matrix on every frame. */
static void compare_mots(struct rt *r, const struct model *a, const struct model *b, const struct mot *ma,
                         const struct mot *mb, const int *to_a, const char *where)
{
	if (ma->nr_frames != mb->nr_frames) {
		diff(r, "animations of another length", "%s: %u frames in the game, %u in the file", where, ma->nr_frames,
		     mb->nr_frames);
	}
	if (ma->nr_texture_indices != mb->nr_texture_indices) {
		diff(r, "texture frames that differ", "%s: %u texture frames in the game, %u in the file", where,
		     ma->nr_texture_indices, mb->nr_texture_indices);
	} else {
		for (uint32_t k = 0; k < ma->nr_texture_indices; k++) {
			if (ma->texture_indices[k] != mb->texture_indices[k]) {
				diff(r, "texture frames that differ", "%s, frame %u: picture %u in the game, %u in the file", where, k,
				     ma->texture_indices[k], mb->texture_indices[k]);
				break;
			}
		}
	}
	if (a->nr_bones != b->nr_bones || a->nr_bones <= 0 || (int)ma->nr_bones != a->nr_bones
	    || (int)mb->nr_bones != b->nr_bones)
		return;
	int nb = a->nr_bones;
	if (nb > MAX_BONES)
		return;
	int nf = (int)(ma->nr_frames < mb->nr_frames ? ma->nr_frames : mb->nr_frames);
	/* static, as cglm's matrices want their alignment (the engine's set_motion_box does the same) */
	static mat4 skin_a[MAX_BONES], skin_b[MAX_BONES], posed_a[MAX_BONES], posed_b[MAX_BONES];
	double worst = 0;
	int bad = 0, bad_frame = -1, bad_bone = -1;
	for (int f = 0; f < nf; f++) {
		pose(a, ma, f, skin_a, posed_a);
		pose(b, mb, f, skin_b, posed_b);
		r->frames++;
		for (int i = 0; i < nb; i++) {
			int k = to_a[i];
			if (k < 0)
				continue;
			double w = 0;
			for (int c = 0; c < 4; c++) {
				for (int e = 0; e < 4; e++)
					note_max(&w, off(skin_a[k][c][e], skin_b[i][c][e]));
			}
			note_max(&worst, w);
			if (!(w <= TOL_SKIN)) {
				if (!bad++) {
					bad_frame = f;
					bad_bone = k;
				}
			}
		}
	}
	note_max(&r->max_skin, worst);
	if (bad) {
		char *u = utf(a->bones[bad_bone].name);
		diff(r, "poses that differ", "%s: %d bones over its frames, up to %.3g off (first frame %d, bone \"%s\")", where,
		     bad, worst, bad_frame, u);
		free(u);
	}
}

/* The game's motion name (the archive's bytes) of an animation of the report, by its MOT's file. */
static const char *game_motion(const struct rb3d_model *m, const char *file)
{
	for (int k = 0; k < m->nmots; k++) {
		size_t n = strlen(m->mots[k]);
		if (!strncmp(file, m->mots[k], n) && !strcmp(file + n, ".MOT"))
			return m->mots_raw[k];
	}
	return NULL;
}

static void compare_motions(struct rt *r, struct rb3d_view *game, struct rb3d_view *mod, const struct rb3d_model *m,
                            const cJSON *rep, const int *to_a)
{
	struct RE_instance *ia = rb3d_view_instance(game), *ib = rb3d_view_instance(mod);
	const cJSON *anims = cJSON_GetObjectItemCaseSensitive(rep, "animations");
	const cJSON *an;
	cJSON_ArrayForEach(an, anims) {
		const cJSON *jn = cJSON_GetObjectItemCaseSensitive(an, "name");
		const cJSON *jf = cJSON_GetObjectItemCaseSensitive(an, "file");
		if (!cJSON_IsString(jn) || !cJSON_IsString(jf))
			continue;
		r->animations++;
		char where[400];
		snprintf(where, sizeof where, "animation \"%s\" (%s)", jn->valuestring, jf->valuestring);
		const char *raw = game_motion(m, jf->valuestring);
		char *sjis = utf2sjis(jn->valuestring, 0);
		struct motion *mo_a = raw ? motion_load(raw, ia, rb3d_view_plugin(game)->aar) : NULL;
		struct motion *mo_b = motion_load(sjis, ib, rb3d_view_plugin(mod)->aar);
		free(sjis);
		if (!mo_a || !mo_b || !mo_a->mot || !mo_b->mot) {
			diff(r, "animations that do not load", "%s: it does not load from the %s", where,
			     !mo_a || !mo_a->mot ? "game's files" : "file");
		} else {
			compare_mots(r, ia->model, ib->model, mo_a->mot, mo_b->mot, to_a, where);
		}
		if (mo_a)
			motion_free(mo_a);
		if (mo_b)
			motion_free(mo_b);
	}
}

/* ---- the file as an animations file ---- */

static cJSON *number_or_null(double v)
{
	return isfinite(v) ? cJSON_CreateNumber(v) : cJSON_CreateNull();
}

/* The file another program wrote again read as an animations file for the game model, as RQ MOD
 * reads one for rq.monster.model's animations (rq_glb_open_moves, the game's .POL its skeleton),
 * and the game model loaded with its animations by the engine's model_load in the view mod; each
 * of the game's motions then compared with the file's animation of its name as compare_motions
 * compares them, every bone on every frame (one skin matrix, the game's bind: nothing is left to
 * the program here). Its differences are the round trip's, under "as an animations file: ". A
 * game model with no bone or no motion is not compared (the reader refuses an animations file for
 * it). out gets "moves": what was compared, or "skipped" and why. */
static void compare_moves(struct rt *r, struct rb3d_view *game, struct rb3d_view *mod, const struct rb3d_model *m,
                          const cJSON *rep, const char *from, const char *name, cJSON *out)
{
	struct RE_instance *ia = rb3d_view_instance(game);
	cJSON *mv = cJSON_AddObjectToObject(out, "moves");
	const cJSON *anims = cJSON_GetObjectItemCaseSensitive(rep, "animations");
	if (!ia->model->nr_bones) {
		cJSON_AddStringToObject(mv, "skipped", "the game model has no bone");
		return;
	}
	if (!cJSON_GetArraySize(anims)) {
		cJSON_AddStringToObject(mv, "skipped", "the game model has no motion");
		return;
	}
	r->prefix = "as an animations file: ";
	struct archive *aar = rb3d_view_plugin(game)->aar;
	const char *base = strrchr(m->path, '\\');
	struct archive_data *f = RE_get_aar_entry(aar, m->path, base ? base + 1 : m->path, ".POL");
	struct pol *pol = f ? pol_parse(f->data, f->size) : NULL;
	if (f)
		archive_free_data(f);
	if (!pol) {
		diff(r, "game models whose .POL does not read", "%s.POL does not read", m->path);
		r->prefix = NULL;
		return;
	}
	int nb = 0;
	struct rq_glb_bone *bones = rq_glb_pol_bones(pol, &nb);
	size_t size = 0;
	uint8_t *data = file_read(from, &size);
	struct rq_glb_report report = { 0 };
	struct rq_glb *glb = data ? rq_glb_open_moves(data, size, name, NULL, NULL, bones, nb, &report) : NULL;
	free(data);
	cJSON *said = cJSON_AddArrayToObject(mv, "reader");
	const char *first_error = NULL;
	for (int i = 0; i < report.nproblems; i++) {
		char line[900];
		snprintf(line, sizeof line, "%s: %s", report.problems[i].error ? "error" : "note", report.problems[i].text);
		cJSON_AddItemToArray(said, cJSON_CreateString(line));
		if (report.problems[i].error && !first_error)
			first_error = report.problems[i].text;
	}
	int *to_a = NULL;
	if (!glb) {
		diff(r, "files the reader refused", "%s", first_error ? first_error : "(no reason given)");
		goto done;
	}
	struct rq_glb_info info;
	rq_glb_info(glb, &info);
	cJSON_AddNumberToObject(mv, "bones", info.bones);
	cJSON_AddNumberToObject(mv, "moved", info.moved);
	char marked[600], err[600];
	rb3d_moves_path(m->path, marked, sizeof marked);
	rb3d_set_mod_moves(marked, glb);
	bool loaded = rb3d_view_load(mod, marked, err, sizeof err);
	struct RE_instance *ib = loaded ? rb3d_view_instance(mod) : NULL;
	rb3d_set_mod_moves(NULL, NULL);
	if (!ib || !ib->model || ib->model->nr_bones != ia->model->nr_bones) {
		diff(r, "game models that do not load", "%s", !loaded ? err : "the engine did not load the game's model with it");
		goto done;
	}
	/* one .POL, so one order of bones */
	to_a = xcalloc(ia->model->nr_bones, sizeof *to_a);
	for (int i = 0; i < ia->model->nr_bones; i++)
		to_a[i] = i;
	int frames0 = r->frames, compared = 0;
	double skin0 = r->max_skin;
	r->max_skin = 0;
	const cJSON *an;
	cJSON_ArrayForEach(an, anims) {
		const cJSON *jn = cJSON_GetObjectItemCaseSensitive(an, "name");
		const cJSON *jf = cJSON_GetObjectItemCaseSensitive(an, "file");
		if (!cJSON_IsString(jn) || !cJSON_IsString(jf))
			continue;
		char where[400];
		snprintf(where, sizeof where, "animation \"%s\" (%s)", jn->valuestring, jf->valuestring);
		int k = rq_glb_animation_find(glb, jn->valuestring);
		const char *sjis = k >= 0 ? rq_glb_animation_mot_name(glb, k) : NULL;
		/* the file's, which model_load put in the motion cache: never the archive's of that name */
		if (!sjis || !ht_get(ib->model->mot_cache, sjis, NULL)) {
			diff(r, "animations the model does not play", "%s: %s", where,
			     k < 0 ? "the file has no animation of that name" : "model_load did not take it");
			continue;
		}
		const char *raw = game_motion(m, jf->valuestring);
		struct motion *mo_a = raw ? motion_load(raw, ia, aar) : NULL;
		struct motion *mo_b = motion_load(sjis, ib, rb3d_view_plugin(mod)->aar);
		if (!mo_a || !mo_b || !mo_a->mot || !mo_b->mot)
			diff(r, "animations that do not load", "%s: it does not load from the %s", where,
			     !mo_a || !mo_a->mot ? "game's files" : "file");
		else
			compare_mots(r, ia->model, ib->model, mo_a->mot, mo_b->mot, to_a, where);
		compared++;
		if (mo_a)
			motion_free(mo_a);
		if (mo_b)
			motion_free(mo_b);
	}
	cJSON_AddNumberToObject(mv, "animations", compared);
	cJSON_AddNumberToObject(mv, "frames", r->frames - frames0);
	cJSON_AddItemToObject(mv, "largest_skin", number_or_null(r->max_skin));
	r->frames = frames0;
	r->max_skin = skin0;
done:
	r->prefix = NULL;
	free(to_a);
	rq_glb_report_free(&report);
	if (glb)
		rq_glb_free(glb);
	free(bones);
	pol_free(pol);
}

/* ---- the drawings ---- */

static bool pixel_differs(const uint8_t *p, const uint8_t *q)
{
	for (int c = 0; c < 3; c++) {
		if (abs(p[c] - q[c]) > PIXEL_DIFF)
			return true;
	}
	return false;
}

/* A drawing that differs kept for a person to look at: the game's, the file's and where they differ
 * side by side (red: a pixel that differs; grey: drawn the same), at <keep>-<tag>.png. a and b are
 * as rb3d_view_rgba reads them, top row first. */
static void keep_drawing(const struct rt *r, const char *tag, const uint8_t *a, const uint8_t *b, int w, int h)
{
	if (!r->keep)
		return;
	int W = w * 3;
	uint8_t *px = xmalloc((size_t)W * h * 4);
	for (int y = 0; y < h; y++) {
		const uint8_t *ra = a + (size_t)y * w * 4, *rb = b + (size_t)y * w * 4;
		uint8_t *o = px + (size_t)y * W * 4;
		for (int x = 0; x < w; x++) {
			const uint8_t *p = ra + x * 4, *q = rb + x * 4;
			uint8_t *oa = o + x * 4, *ob = o + (w + x) * 4, *od = o + (2 * w + x) * 4;
			memcpy(oa, p, 3);
			memcpy(ob, q, 3);
			oa[3] = ob[3] = od[3] = 255;
			bool drawn = p[0] | p[1] | p[2] | q[0] | q[1] | q[2];
			bool differ = drawn && pixel_differs(p, q);
			od[0] = differ ? 255 : drawn ? 64 : 0;
			od[1] = od[2] = differ ? 0 : drawn ? 64 : 0;
		}
	}
	char path[1200];
	snprintf(path, sizeof path, "%s-%s.png", r->keep, tag);
	rb3d_png_write(path, px, W, h);
	free(px);
}

/* Both views drawn by the same camera: the part of the drawn pixels that differ (*drawn_out: how many
 * were drawn; none on both sides is no difference). -1 when a draw fails. */
static double compare_drawing(struct rt *r, struct rb3d_view *game, struct rb3d_view *mod, int kind, const char *when,
                              const char *tag, size_t *drawn_out)
{
	*drawn_out = 0;
	struct rb3d_draw d;
	rb3d_draw_default(&d, kind);
	d.back = RB3D_BACK_BLACK;
	char err[512];
	if (!rb3d_view_draw(game, 1000, &d, err, sizeof err) || !rb3d_view_draw(mod, 1000, &d, err, sizeof err)) {
		diff(r, "drawings that fail", "%s: %s", when, err);
		return -1;
	}
	int wa, ha, wb, hb;
	uint8_t *a = rb3d_view_rgba(game, &wa, &ha), *b = rb3d_view_rgba(mod, &wb, &hb);
	double part = -1;
	if (a && b && wa == wb && ha == hb) {
		size_t drawn = 0, differ = 0;
		for (size_t i = 0; i < (size_t)wa * ha; i++) {
			const uint8_t *p = a + i * 4, *q = b + i * 4;
			if (!(p[0] | p[1] | p[2] | q[0] | q[1] | q[2]))
				continue;
			drawn++;
			if (pixel_differs(p, q))
				differ++;
		}
		part = drawn ? (double)differ / drawn : 0;
		*drawn_out = drawn;
		if (part > DRAWN_PART) {
			diff(r, "drawings that differ", "%s: %.2f%% of the %zu drawn pixels differ", when, part * 100, drawn);
			keep_drawing(r, tag, a, b, wa, ha);
		}
	} else {
		diff(r, "drawings that fail", "%s: the drawings could not be read", when);
	}
	free(a);
	free(b);
	return part;
}

static void compare_drawings(struct rt *r, struct rb3d_view *game, struct rb3d_view *mod, const struct rb3d_model *m,
                             const cJSON *rep, cJSON *out)
{
	char err[512];
	cJSON *dr = cJSON_AddObjectToObject(out, "drawn");
	/* at rest */
	rb3d_view_motion(game, NULL, err, sizeof err);
	rb3d_view_motion(mod, NULL, err, sizeof err);
	size_t drawn = 0;
	cJSON_AddNumberToObject(dr, "rest", compare_drawing(r, game, mod, m->kind, "at rest", "rest", &drawn));
	cJSON_AddNumberToObject(dr, "rest_pixels", (double)drawn);
	/* the first animation, on its middle frame */
	const cJSON *an = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(rep, "animations"), 0);
	const cJSON *jn = an ? cJSON_GetObjectItemCaseSensitive(an, "name") : NULL;
	const cJSON *jf = an ? cJSON_GetObjectItemCaseSensitive(an, "file") : NULL;
	const cJSON *fr = an ? cJSON_GetObjectItemCaseSensitive(an, "frames") : NULL;
	const char *raw = cJSON_IsString(jf) ? game_motion(m, jf->valuestring) : NULL;
	if (raw && cJSON_IsString(jn) && cJSON_IsNumber(fr)) {
		char *sjis = utf2sjis(jn->valuestring, 0);
		bool ok = rb3d_view_motion(game, raw, err, sizeof err) && rb3d_view_motion(mod, sjis, err, sizeof err);
		free(sjis);
		if (ok) {
			float f = (float)((fr->valueint - 1) / 2);
			rb3d_view_set_frame(game, f);
			rb3d_view_set_frame(mod, f);
			/* one camera: each view frames the box its motion fills, made from its POL's points, which
			 * holds points no triangle draws in some of the game's */
			rb3d_view_share_box(mod, game);
			char when[300];
			snprintf(when, sizeof when, "posed (\"%s\", frame %g)", jn->valuestring, f);
			cJSON_AddNumberToObject(dr, "posed", compare_drawing(r, game, mod, m->kind, when, "posed", &drawn));
			cJSON_AddNumberToObject(dr, "posed_pixels", (double)drawn);
		} else {
			diff(r, "drawings that fail", "posed: %s", err);
		}
		rb3d_view_motion(game, NULL, err, sizeof err);
		rb3d_view_motion(mod, NULL, err, sizeof err);
	}
}

/* ---- the whole ---- */

/* The path of the game's model with RQ MOD's mark for a mod's model before its folder:
 * Data\PolyData\Chara\*g1\gokiburi. */
static void marked_path(const char *path, char *out, size_t n)
{
	const char *base = strrchr(path, '\\');
	if (base)
		snprintf(out, n, "%.*s\\*g1\\%s", (int)(base - path), path, base + 1);
	else
		snprintf(out, n, "*g1\\%s", path);
}

bool rb3d_roundtrip(struct rb3d_view *game, struct rb3d_view *mod, const struct rb3d_list *l,
                    const struct rb3d_model *m, const char *glb_path, const char *from, cJSON *out, char *err,
                    size_t n)
{
	struct RE_instance *ia = rb3d_view_instance(game);
	if (!ia || !ia->model) {
		snprintf(err, n, "the view shows no model");
		return false;
	}
	cJSON *rep = cJSON_CreateObject();
	if (!rb3d_export_glb(game, l, m, glb_path, "Rance Browser round trip", rep, err, n)) {
		cJSON_Delete(rep);
		return false;
	}
	size_t size = 0;
	uint8_t *data = file_read(from ? from : glb_path, &size);
	if (!data) {
		snprintf(err, n, from ? "%s: the file does not read" : "%s: the file written does not read",
		         from ? from : glb_path);
		cJSON_Delete(rep);
		return false;
	}
	char name[300];
	snprintf(name, sizeof name, "%s/%s.glb", rb3d_kind_folders[m->kind], m->folder);
	struct rq_glb_report report = { 0 };
	struct rq_glb *glb = rq_glb_open(data, size, name, NULL, NULL, &report);
	if (m->kind == RB3D_MAP)
		room_verdict(data, size, name, out);
	free(data);
	cJSON_AddNumberToObject(out, "bytes", (double)size);
	cJSON *said = cJSON_AddArrayToObject(out, "reader");
	const char *first_error = NULL;
	for (int i = 0; i < report.nproblems; i++) {
		char line[900];
		snprintf(line, sizeof line, "%s: %s", report.problems[i].error ? "error" : "note", report.problems[i].text);
		cJSON_AddItemToArray(said, cJSON_CreateString(line));
		if (report.problems[i].error && !first_error)
			first_error = report.problems[i].text;
	}
	if (!glb) {
		snprintf(err, n, "the reader refused the file: %s", first_error ? first_error : "(no reason given)");
		rq_glb_report_free(&report);
		cJSON_Delete(rep);
		return false;
	}
	rq_glb_report_free(&report);

	char marked[600];
	marked_path(m->path, marked, sizeof marked);
	rb3d_set_mod_model(marked, glb);
	bool loaded = rb3d_view_load(mod, marked, err, n);
	struct RE_instance *ib = loaded ? rb3d_view_instance(mod) : NULL;
	if (!ib || !ib->model) {
		if (loaded)
			snprintf(err, n, "the engine did not load the file's model");
		rb3d_set_mod_model(NULL, NULL);
		rq_glb_free(glb);
		cJSON_Delete(rep);
		return false;
	}

	struct rt r = { .loose = from != NULL, .tol_color = from ? LOOSE_COLOR : TOL_COLOR,
	                .tol_weight = from ? LOOSE_WEIGHT : TOL_WEIGHT };
	char keep[1200];
	size_t gl = strlen(glb_path);
	if (gl > 4 && !strcasecmp(glb_path + gl - 4, ".glb"))
		gl -= 4;
	snprintf(keep, sizeof keep, "%.*s", (int)gl, glb_path);
	r.keep = keep;
	int *to_a = NULL;
	compare_models(&r, ia->model, ib->model, &to_a);
	struct rq_glb_info info;
	rq_glb_info(glb, &info);
	if (ia->model->collider && ib->model->collider)
		compare_walk(&r, game, m, ia->model->collider, ib->model->collider, &info, out);
	compare_motions(&r, game, mod, m, rep, to_a);
	compare_drawings(&r, game, mod, m, rep, out);
	free(to_a);
	rb3d_set_mod_model(NULL, NULL);
	rq_glb_free(glb);
	if (from)
		compare_moves(&r, game, mod, m, rep, from, name, out);

	/* what the export left out on purpose: those triangles are not in the file */
	const cJSON *dropped = cJSON_GetObjectItemCaseSensitive(rep, "dropped");
	int left_out = 0;
	static const char *const dropped_keys[] = { "triangles_with_an_index_past_its_list",
	                                            "triangles_with_a_number_that_is_not_one",
	                                            "triangles_whose_corners_weld_into_one" };
	for (size_t i = 0; i < sizeof dropped_keys / sizeof dropped_keys[0]; i++) {
		const cJSON *v = cJSON_GetObjectItemCaseSensitive(dropped, dropped_keys[i]);
		if (cJSON_IsNumber(v))
			left_out += v->valueint;
	}
	if (r.skipped + r.walk_left_out > left_out)
		diff(&r, "triangles left out", "%d of the game's triangles match none of the file's and its walk mesh lacks %d; "
		     "the export left out %d", r.skipped, r.walk_left_out, left_out);

	cJSON_AddBoolToObject(out, "ok", r.ndiffs == 0);
	cJSON_AddNumberToObject(out, "meshes", ia->model->nr_meshes);
	cJSON_AddNumberToObject(out, "triangles", r.triangles);
	cJSON_AddNumberToObject(out, "corners", r.corners);
	cJSON_AddNumberToObject(out, "left_out_by_the_export", left_out);
	cJSON_AddNumberToObject(out, "skipped", r.skipped);
	cJSON_AddNumberToObject(out, "walk_left_out", r.walk_left_out);
	cJSON_AddNumberToObject(out, "tangents_guessed", r.tangents_guessed);
	if (r.loose) {
		cJSON_AddNumberToObject(out, "meshes_moved", r.meshes_moved);
		cJSON_AddNumberToObject(out, "bones_moved", r.bones_moved);
		cJSON_AddNumberToObject(out, "triangles_moved", r.triangles_moved);
		cJSON_AddNumberToObject(out, "normals_rebuilt", r.normals_rebuilt);
	}
	cJSON_AddNumberToObject(out, "bones", ia->model->nr_bones);
	cJSON_AddNumberToObject(out, "animations", r.animations);
	cJSON_AddNumberToObject(out, "frames", r.frames);
	cJSON_AddNumberToObject(out, "textures", r.textures);
	cJSON *mx = cJSON_AddObjectToObject(out, "largest");
	cJSON_AddItemToObject(mx, "place", number_or_null(r.max_pos));
	cJSON_AddItemToObject(mx, "uv", number_or_null(r.max_uv));
	cJSON_AddItemToObject(mx, "normal", number_or_null(r.max_dir));
	cJSON_AddItemToObject(mx, "colour", number_or_null(r.max_color));
	cJSON_AddItemToObject(mx, "weight", number_or_null(r.max_weight));
	cJSON_AddItemToObject(mx, "bind", number_or_null(r.max_bind));
	cJSON_AddItemToObject(mx, "skin", number_or_null(r.max_skin));
	cJSON *ds = cJSON_AddObjectToObject(out, "differences");
	for (int i = 0; i < r.nkinds; i++) {
		cJSON *o = cJSON_AddObjectToObject(ds, r.kinds[i].what);
		cJSON_AddNumberToObject(o, "count", r.kinds[i].count);
		cJSON_AddItemToObject(o, "first", r.kinds[i].first);
		r.kinds[i].first = NULL;
	}
	rt_free(&r);
	cJSON_Delete(rep);
	return true;
}

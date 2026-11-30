/* A mod's room in the view, as the 3D tab and RQ Map Editor show one: loaded from its file (or from
 * the room a layout built) as RQ MOD's engine builds a mod's room, its cells and markers over it, and
 * Rance's figure at its start, as the game makes the party's figure on a quest's map. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"

#include "rq_glb.h"
#include "rb3d.h"

bool rb3d_view_room_load(struct rb3d_view *v, struct rq_glb *glb, char *err, size_t n)
{
	rb3d_set_mod_model(RB3D_MOD_ROOM_PATH, glb);
	return rb3d_view_load(v, RB3D_MOD_ROOM_PATH, err, n);
}

bool rb3d_view_room_show(struct rb3d_view *v, const struct rq_glb *glb, const struct rq_glb_marks *marks,
                         const struct rb3d_list *l, bool figure, char *err, size_t n)
{
	const int N = RB3D_ROOM_CELLS;
	if (!v)
		return true;
	if (!marks && glb)
		marks = rq_glb_room_marks(glb);
	uint8_t *cells = xmalloc((size_t)N * N);
	float *height = xmalloc((size_t)N * N * sizeof *height);
	bool room = glb && marks && rq_glb_room_cells(glb, marks, cells, height);
	if (room)
		rb3d_view_set_room(v, cells, height, marks);   /* the view copies them */
	else
		rb3d_view_set_room(v, NULL, NULL, NULL);
	free(cells);
	free(height);

	float at[3], scale;
	int fig;
	const char *mot;
	struct rb3d_play play;
	if (!room || !figure || !l || !rb3d_view_room_start(v, at) || !rb3d_list_figure(l, &fig, &mot, &play, &scale)) {
		rb3d_view_figure(v, NULL, 1, NULL, 'S', NULL, NULL, NULL, 0);
		return true;
	}
	char ferr[512] = "";
	if (!rb3d_view_figure(v, l->m[fig].path, scale, at, marks->facing, mot, mot ? &play : NULL, ferr, sizeof ferr)) {
		snprintf(err, n, "Rance's figure (%s): %s", l->m[fig].folder, ferr);
		return false;
	}
	return true;
}

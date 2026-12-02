/* The Events tab: the game's scenes (scenes.c), read only. On the left each scene by its name's parts
 * (カオル > 出会い) with its pages, and a search over the names and over every page's text, the hits
 * listed with their page. In the middle a scene's steps in order: each page with its face's picture,
 * its name plate and its lines as the game breaks them; a picture step with its thumbnail (a click
 * opens it in the CGs tab); music and sounds with ▶ (the mixer); a choice's rows; the commands the
 * profile names and the calls it does not, with their arguments; the tests, loops and switches with
 * their branches indented; what the reader could not read as code lines. Above it the functions that
 * start the scene and its source file. The steps of a long scene are measured once and then only the
 * ones in view are drawn. Nothing is written. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/file.h"
#include "browser.h"

#define SLASH "\xEF\xBC\x8F"   /* ／, between a scene name's parts */

static const ImVec4_c C_LINK = { 0.45f, 0.75f, 1.0f, 1 };
static const ImVec4_c C_PLATE = { 1.0f, 0.82f, 0.45f, 1 };
static const ImVec4_c C_STEP = { 0.55f, 0.85f, 0.6f, 1 };
static const ImVec4_c C_CODE = { 0.62f, 0.66f, 0.78f, 1 };
static const ImVec4_c C_KEY = { 0.8f, 0.62f, 1.0f, 1 };
static const ImVec4_c C_UNREAD = { 1.0f, 0.6f, 0.35f, 1 };
static const ImVec4_c C_CHOICE = { 0.95f, 0.75f, 0.9f, 1 };

/* The list's groups: a name's first part, in the code's order; a scene with no second part in the
 * group of its name, or alone. */
struct group {
	char *name;
	int *scenes, n;
};

static struct {
	bool made;
	struct group *groups;
	int ngroups;
	int *group_of;          /* per scene */
	int *scene_of_line;     /* per line of scene_lines */
	int32_t *faces;         /* the faces that speak, in order, with their plates */
	const char **plates;
	int nfaces;
	int32_t *found_faces;   /* those whose plate the search has */
	bool *in;               /* per scene, for the search */
	int sel;                /* the scene shown, or -1 */
	char find[128];
	char found_for[128];
	bool found_made;
	int *hit_scenes, nhit_scenes;
	int *hit_lines, nhit_lines;   /* places in scene_lines */
	bool list_to_sel;       /* scroll the list to the scene shown (--select) */
	/* the scene shown */
	struct scene_doc *doc;
	int doc_for;
	float *h;               /* each step's height, 0 until drawn */
	float h_width;          /* the width they were measured at */
	bool h_ready;           /* every step measured */
	int mark_msg;           /* a hit's message: its page marked and scrolled to, or -1 */
	bool want_mark;
	char *copy;             /* the scene as text, for Copy */
} E = { .sel = -1, .doc_for = -1, .mark_msg = -1 };

static const char *after_slash(const char *name)
{
	const char *p = strstr(name, SLASH);
	return p ? p + strlen(SLASH) : NULL;
}

static int cmp_face(const void *a, const void *b)
{
	int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
	return (x > y) - (x < y);
}

static void make_groups(void)
{
	if (E.made)
		return;
	E.made = true;
	int n = scenes_count();
	E.group_of = xmalloc((n ? n : 1) * sizeof *E.group_of);
	E.groups = xmalloc((n ? n : 1) * sizeof *E.groups);
	int nlines = 0;
	for (int i = 0; i < n; i++) {
		const struct scene_info *si = scene_get(i);
		if (si->first_line + si->lines > nlines)
			nlines = si->first_line + si->lines;
		const char *rest = after_slash(si->name);
		size_t len = rest ? (size_t)(rest - si->name - strlen(SLASH)) : strlen(si->name);
		int g = -1;
		for (int k = 0; k < E.ngroups && g < 0; k++)
			if (strlen(E.groups[k].name) == len && !strncmp(E.groups[k].name, si->name, len))
				g = k;
		if (g < 0) {
			g = E.ngroups++;
			E.groups[g].name = xmalloc(len + 1);
			memcpy(E.groups[g].name, si->name, len);
			E.groups[g].name[len] = 0;
			E.groups[g].scenes = xmalloc(sizeof(int));
			E.groups[g].n = 0;
		} else {
			E.groups[g].scenes = xrealloc(E.groups[g].scenes, (E.groups[g].n + 1) * sizeof(int));
		}
		E.groups[g].scenes[E.groups[g].n++] = i;
		E.group_of[i] = g;
	}
	E.scene_of_line = xmalloc((nlines ? nlines : 1) * sizeof *E.scene_of_line);
	for (int i = 0; i < n; i++) {
		const struct scene_info *si = scene_get(i);
		for (int l = 0; l < si->lines; l++)
			E.scene_of_line[si->first_line + l] = i;
	}
	/* the faces that speak, each once, sorted, with their plates */
	const struct scene_line *lines = scene_lines();
	E.faces = xmalloc((nlines ? nlines : 1) * sizeof *E.faces);
	for (int l = 0; l < nlines; l++)
		if (lines[l].face > 0)
			E.faces[E.nfaces++] = lines[l].face;
	qsort(E.faces, E.nfaces, sizeof *E.faces, cmp_face);
	int u = 0;
	for (int k = 0; k < E.nfaces; k++)
		if (!u || E.faces[u - 1] != E.faces[k])
			E.faces[u++] = E.faces[k];
	E.nfaces = u;
	E.plates = xmalloc((u ? u : 1) * sizeof *E.plates);
	for (int k = 0; k < u; k++)
		E.plates[k] = scene_plate(E.faces[k]);
	E.found_faces = xmalloc((u ? u : 1) * sizeof *E.found_faces);
	E.in = xmalloc(n ? n : 1);
}

/* The search: the scenes whose name has it or in which a face whose plate has it speaks ("Kaoru"),
 * and every line that has it, in the scenes' order. */
static void find(void)
{
	if (E.found_made && !strcmp(E.found_for, E.find))
		return;
	E.found_made = true;
	snprintf(E.found_for, sizeof E.found_for, "%s", E.find);
	E.nhit_scenes = E.nhit_lines = 0;
	if (!E.find[0])
		return;
	int n = scenes_count();
	const struct scene_line *lines = scene_lines();
	int nfound = 0;
	for (int k = 0; k < E.nfaces; k++)
		if (E.plates[k] && ui_match(E.plates[k], E.find))
			E.found_faces[nfound++] = E.faces[k];
	int nlines = 0;
	for (int i = 0; i < n; i++) {
		const struct scene_info *si = scene_get(i);
		E.in[i] = ui_match(si->name, E.find);
		nlines += si->lines;
	}
	E.hit_lines = xrealloc(E.hit_lines, (nlines ? nlines : 1) * sizeof *E.hit_lines);
	for (int i = 0; i < n; i++) {
		const struct scene_info *si = scene_get(i);
		for (int l = si->first_line; l < si->first_line + si->lines; l++) {
			if (ui_match(scene_message(lines[l].msg), E.find))
				E.hit_lines[E.nhit_lines++] = l;
			if (nfound && !E.in[i] && lines[l].face > 0 &&
			    bsearch(&lines[l].face, E.found_faces, nfound, sizeof *E.found_faces, cmp_face))
				E.in[i] = true;
		}
	}
	E.hit_scenes = xrealloc(E.hit_scenes, (n ? n : 1) * sizeof *E.hit_scenes);
	for (int i = 0; i < n; i++)
		if (E.in[i])
			E.hit_scenes[E.nhit_scenes++] = i;
}

static void pick(int i, int mark_msg)
{
	E.sel = i;
	E.mark_msg = mark_msg;
	E.want_mark = mark_msg >= 0;
}

/* ---- the list ---- */

/* A scene's row: a leaf of the tree, its label lined up with the groups' (tree), or a plain row (the
 * search's hits). */
static void scene_row(int i, const char *label, bool leaf)
{
	const struct scene_info *si = scene_get(i);
	char l[512];
	snprintf(l, sizeof l, "%s##s%d", label, i);
	if (leaf) {
		igTreeNodeEx_Str(l, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
		                    (E.sel == i ? ImGuiTreeNodeFlags_Selected : 0));
		if (igIsItemClicked(ImGuiMouseButton_Left) && E.sel != i)
			pick(i, -1);
	} else if (igSelectable_Bool(l, E.sel == i, 0, v2(0, 0)) && E.sel != i) {
		pick(i, -1);
	}
	if (E.list_to_sel && E.sel == i) {
		igSetScrollHereY(0.3f);
		E.list_to_sel = false;
	}
	if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("%s\n%s\n%d pages, %d lines", si->name, si->file, si->pages, si->lines);
	igSameLine(0, S(6));
	igTextDisabled("%d", si->pages);
}

static void tree(void)
{
	for (int g = 0; g < E.ngroups; g++) {
		const struct group *gr = &E.groups[g];
		if (gr->n == 1 && !after_slash(scene_get(gr->scenes[0])->name)) {
			scene_row(gr->scenes[0], gr->name, true);   /* a scene with one part, alone */
			continue;
		}
		if (E.list_to_sel && E.sel >= 0 && E.group_of[E.sel] == g)
			igSetNextItemOpen(true, ImGuiCond_Always);
		char label[400];
		snprintf(label, sizeof label, "%s  (%d)###g%d", gr->name, gr->n, g);
		if (igTreeNodeEx_Str(label, ImGuiTreeNodeFlags_SpanAvailWidth)) {
			for (int k = 0; k < gr->n; k++) {
				const char *rest = after_slash(scene_get(gr->scenes[k])->name);
				scene_row(gr->scenes[k], rest ? rest : gr->name, true);
			}
			igTreePop();
		}
	}
}

static void hits(void)
{
	char head[96];
	snprintf(head, sizeof head, "Scenes (%d)", E.nhit_scenes);
	igSeparatorText(head);
	if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("The scenes whose name has it, or in which someone whose name plate has it speaks");
	for (int k = 0; k < E.nhit_scenes; k++)
		scene_row(E.hit_scenes[k], scene_get(E.hit_scenes[k])->name, false);
	if (!E.nhit_scenes)
		igTextDisabled("No scene's name or speaker has it.");
	snprintf(head, sizeof head, "Lines (%d)", E.nhit_lines);
	igSeparatorText(head);
	if (!E.nhit_lines)
		igTextDisabled("No line has it.");
	const struct scene_line *lines = scene_lines();
	ImGuiListClipper *clip = ImGuiListClipper_ImGuiListClipper();
	ImGuiListClipper_Begin(clip, E.nhit_lines, igGetTextLineHeightWithSpacing());
	while (ImGuiListClipper_Step(clip))
		for (int k = clip->DisplayStart; k < clip->DisplayEnd; k++) {
			int l = E.hit_lines[k], i = E.scene_of_line[l];
			const struct scene_info *si = scene_get(i);
			const char *text = scene_message(lines[l].msg);
			char label[700];
			snprintf(label, sizeof label, "%.200s  p. %d: %.400s##h%d", si->name, lines[l].page, text, k);
			bool on = E.sel == i && E.mark_msg == lines[l].msg;
			if (igSelectable_Bool(label, on, 0, v2(0, 0)))
				pick(i, lines[l].msg);
			if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
				igSetTooltip("%s, page %d\n%s", si->name, lines[l].page, text);
		}
	ImGuiListClipper_End(clip);
	ImGuiListClipper_destroy(clip);
}

static void list(void)
{
	igSetNextItemWidth(-1);
	ui_search_box("##find", "Search the names and the text", E.find, sizeof E.find);
	find();
	if (E.find[0])
		igTextDisabled("%d scenes, %d lines", E.nhit_scenes, E.nhit_lines);
	else
		igTextDisabled("%d scenes", scenes_count());
	igBeginChild_Str("scenes", v2(0, 0), ImGuiChildFlags_None, 0);
	if (E.find[0])
		hits();
	else
		tree();
	igEndChild();
}

/* ---- a scene ---- */

static void load_doc(void)
{
	if (E.doc_for == E.sel)
		return;
	scene_doc_free(E.doc);
	free(E.copy);
	E.copy = NULL;
	E.doc = E.sel >= 0 ? scene_doc_read(E.sel) : NULL;
	E.doc_for = E.sel;
	free(E.h);
	E.h = E.doc ? xcalloc(E.doc->n ? E.doc->n : 1, sizeof *E.h) : NULL;
	E.h_ready = false;
	E.h_width = 0;
}

static bool pic_role(const char *role)
{
	static const char *const roles[] = { "cg", "wallpaper", "background", "portrait", "mini" };
	for (size_t k = 0; k < sizeof roles / sizeof roles[0]; k++)
		if (role && !strcmp(role, roles[k]))
			return true;
	return false;
}

static const struct audio_entry *audio_of(bool music, int no)
{
	const struct audio_entry *list = music ? G.music : G.sounds;
	int n = music ? G.nmusic : G.nsounds;
	for (int k = 0; k < n; k++)
		if (list[k].no == no)
			return &list[k];
	return NULL;
}

/* A step's arguments as the scene's text shows them: each with its role, the ones the profile hides
 * left out. */
static void args_text(char *buf, size_t n, const struct scene_step *s)
{
	const struct scene_cmd *c = scene_cmd(s->cmd);
	size_t len = 0;
	buf[0] = 0;
	for (int k = 0; k < s->nargs && len + 8 < n; k++) {
		if (s->args[k].kind == SV_PAD)
			continue;
		const char *role = c && k < c->nroles ? c->roles[k] : NULL;
		if (c && (!role || !role[0]))
			continue;
		const char *q = s->args[k].kind == SV_STR ? "\"" : "";
		len += snprintf(buf + len, n - len, "%s%s%s%s%s%s", len ? ", " : "", role ? role : "", role ? " " : "", q,
		                s->args[k].text, q);
		if (len >= n)
			len = n - 1;
	}
}

static int arg_int(const struct scene_step *s, int k, bool *ok)
{
	*ok = k >= 0 && k < s->nargs && s->args[k].kind == SV_INT;
	return *ok ? s->args[k].v : 0;
}

static void play_button(bool music, int no, int k)
{
	const struct audio_entry *a = audio_of(music, no);
	if (!a)
		return;
	igSameLine(0, S(8));
	char id[48];
	if (music && mixer_music_now() == no) {
		snprintf(id, sizeof id, "\xE2\x96\xA0##stop%d", k);   /* ■ */
		if (igSmallButton(id))
			mixer_stop(300);
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("Stop");
	} else {
		snprintf(id, sizeof id, "\xE2\x96\xB6##play%d", k);   /* ▶ */
		if (igSmallButton(id)) {
			if (music)
				mixer_music(no, -1, -1);
			else
				mixer_sound(no);
		}
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("Play %s %d%s%s", music ? "track" : "sound", a->shown_no, a->name ? ": " : "",
			             a->name ? a->name : "");
	}
	if (a->name) {
		igSameLine(0, S(6));
		igTextDisabled("%s", a->name);
	}
}

/* A picture: its thumbnail, a click opening it in the CGs tab. Measured without being made when out
 * of view. */
static void picture(int no, int k, int r, float box)
{
	int at = game_find_cg(no);
	V2 pos = igGetCursorScreenPos();
	char id[48];
	snprintf(id, sizeof id, "##pic%d_%d", k, r);
	if (at < 0) {
		igDummy(v2(box, box));
		return;
	}
	if (igInvisibleButton(id, v2(box, box), 0))
		tab_cgs_select(no);
	if (igIsItemVisible()) {
		struct thumb *th = pics_thumb(PK_CG, at);
		if (th && th->tex)
			draw_fit_image(th->tex, th->w, th->h, pos, box);
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("CG %d%s%s\nOpen in the CGs tab", no, G.cgs[at].use ? ", " : "", G.cgs[at].use ? G.cgs[at].use : "");
	}
}

static void page(int k)
{
	const struct scene_step *s = &E.doc->steps[k];
	const struct scene_cmd *c = scene_cmd(s->cmd);
	const struct scene_step *f = s->frame >= 0 ? &E.doc->steps[s->frame] : NULL;
	bool ok = false;
	int face = f && c ? arg_int(f, scene_role(c, "face"), &ok) : 0;
	bool has_face = ok && face > 0 && !scene_opt(c, "hide_face");
	const char *plate = NULL;
	int name = c ? scene_role(c, "name") : -1;
	if (f && name >= 0 && name < f->nargs && f->args[name].kind == SV_STR && f->args[name].text[0])
		plate = f->args[name].text;
	else if (ok)
		plate = scene_plate(face);
	V2 top = igGetCursorScreenPos();
	float box = S(64);
	igTextDisabled("%d", s->page);
	igSameLine(S(34) + s->depth * S(18), 0);
	if (has_face) {
		picture(face, k, 0, box);
		igSameLine(0, S(8));
	} else {
		igDummy(v2(box, S(1)));
		igSameLine(0, S(8));
	}
	igBeginGroup();
	const char *step = c ? c->step : "";
	if (plate) {
		igTextColored(C_PLATE, "%s", plate);
		if (!strcmp(step, "think")) {
			igSameLine(0, S(6));
			igTextDisabled("(thinks)");
		}
	} else if (!strcmp(step, "narrate")) {
		igTextDisabled(scene_opt(c, "paper") ? "Narration, on paper" : "Narration");
	} else if (has_face) {
		igTextDisabled("Face %d", face);
	} else if (f && c) {
		/* a face or a character the code works out (セリフ／総合's character, a face in a variable) */
		int who = scene_role(c, "face") >= 0 ? scene_role(c, "face") : scene_role(c, "chara");
		if (who >= 0 && who < f->nargs && f->args[who].kind != SV_INT)
			igTextDisabled("%s %s", scene_role(c, "face") >= 0 ? "Face" : "Character", f->args[who].text);
		else if (who >= 0 && who < f->nargs && scene_role(c, "face") < 0)
			igTextDisabled("Character %d", f->args[who].v);
	}
	if (has_face && igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("Face %d", face);
	igPushTextWrapPos(0);
	for (const char *t = s->text; *t; ) {
		const char *e = strchr(t, '\n');
		int len = e ? (int)(e - t) : (int)strlen(t);
		igText("%.*s", len, t);
		t += len + (e != NULL);
	}
	igPopTextWrapPos();
	if (s->wait < 0)
		igTextDisabled("(on to the next without a wait)");
	igEndGroup();
	V2 end = igGetCursorScreenPos();
	float bottom = end.y > top.y + box ? end.y : top.y + box;
	if (end.y < top.y + box)
		igDummy(v2(1, top.y + box - end.y));
	if (E.mark_msg >= 0 && s->msg0 >= 0 && E.mark_msg >= s->msg0 && E.mark_msg <= s->msg1) {
		V2 mn = { top.x - S(4), top.y - S(2) }, mx = { top.x + igGetContentRegionAvail().x, bottom + S(2) };
		ImDrawList_AddRectFilled(igGetWindowDrawList(), mn, mx, igGetColorU32_Vec4(v4(1, 0.85f, 0.3f, 0.12f)), S(4), 0);
	}
	igDummy(v2(1, S(4)));
}

static void command(int k)
{
	const struct scene_step *s = &E.doc->steps[k];
	const struct scene_cmd *c = scene_cmd(s->cmd);
	char args[1024];
	args_text(args, sizeof args, s);
	igSetCursorPosX(S(34) + s->depth * S(18));
	if (!strcmp(c->step, "choice_row")) {
		int t = scene_role(c, "text"), id = scene_role(c, "id");
		igTextColored(C_CHOICE, "\xE2\x97\x87 %s", t >= 0 && t < s->nargs ? s->args[t].text : "(code)");   /* ◇ */
		if (id >= 0 && id < s->nargs) {
			igSameLine(0, S(8));
			igTextDisabled("row %s", s->args[id].text);
		}
		bool ok;
		int snd = arg_int(s, scene_role(c, "sound"), &ok);
		if (ok && snd > 0)
			play_button(false, snd, k);
		return;
	}
	igTextColored(C_STEP, "%s", c->step);
	igSameLine(0, 0);
	igPushTextWrapPos(0);
	igText("(%s)%s%s", args, s->into ? " -> " : "", s->into ? s->into : "");
	igPopTextWrapPos();
	if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("%s", c->name);
	/* its pictures, music and sound */
	int pics = 0;
	for (int r = 0; r < c->nroles; r++) {
		bool ok;
		int no = arg_int(s, r, &ok);
		if (!ok || no <= 0)
			continue;
		if (pic_role(c->roles[r]) && game_find_cg(no) >= 0) {
			if (!pics)
				igSetCursorPosX(S(34) + s->depth * S(18) + S(12));
			else
				igSameLine(0, S(6));
			picture(no, k, r, S(96));
			pics++;
		}
	}
	for (int r = 0; r < c->nroles; r++) {
		bool ok;
		int no = arg_int(s, r, &ok);
		if (!ok || no <= 0)
			continue;
		if (!strcmp(c->roles[r], "track") || !strcmp(c->roles[r], "sound")) {
			bool music = !strcmp(c->roles[r], "track");
			if (!audio_of(music, no))
				continue;
			igSetCursorPosX(S(34) + s->depth * S(18) + S(12));
			igTextDisabled("%s %d", music ? "Track" : "Sound", audio_of(music, no)->shown_no);
			play_button(music, no, k * 16 + r);
		}
	}
}

static void step(int k)
{
	const struct scene_step *s = &E.doc->steps[k];
	if (s->kind == SS_PAGE) {
		page(k);
		return;
	}
	if (s->kind == SS_STEP) {
		command(k);
		return;
	}
	igSetCursorPosX(S(34) + s->depth * S(18));
	const char *text = s->text ? s->text : "(code)";
	igPushTextWrapPos(0);
	switch (s->kind) {
	case SS_IF: igTextColored(C_KEY, "if"); igSameLine(0, S(6)); igText("(%s)", text); break;
	case SS_ELSE: igTextColored(C_KEY, "else"); break;
	case SS_BREAK: igTextColored(C_KEY, "break"); break;
	case SS_CONTINUE: igTextColored(C_KEY, "%s", s->text ? s->text : "continue"); break;
	case SS_LOOP:
	case SS_SWITCH:
	case SS_CASE:
	case SS_RETURN: igTextColored(C_KEY, "%s", text); break;
	case SS_CALL:
		igTextColored(C_CODE, "%s%s%s", text, s->into ? " -> " : "", s->into ? s->into : "");
		break;
	default:
		if (s->unread) {
			igTextColored(C_UNREAD, "code: %s", text);
			if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
				igSetTooltip("A statement the reader could not read, shown as far as it goes");
		} else {
			igTextColored(C_CODE, "%s", text);   /* an assignment, x++ */
		}
		break;
	}
	igPopTextWrapPos();
}

static bool shown_step(int k)
{
	const struct scene_step *s = &E.doc->steps[k];
	return !(s->kind == SS_STEP && s->used);   /* a frame its page shows */
}

static int mark_step(void)
{
	for (int k = 0; k < E.doc->n; k++) {
		const struct scene_step *s = &E.doc->steps[k];
		if (s->kind == SS_PAGE && s->msg0 >= 0 && E.mark_msg >= s->msg0 && E.mark_msg <= s->msg1)
			return k;
	}
	return -1;
}

/* The steps, each measured once at this width; those out of view skipped by their height. */
static void steps(void)
{
	float w = igGetContentRegionAvail().x;
	if (w != E.h_width) {
		memset(E.h, 0, (E.doc->n ? E.doc->n : 1) * sizeof *E.h);
		E.h_width = w;
		E.h_ready = false;
	}
	if (E.want_mark && E.h_ready) {
		int mk = mark_step();
		float y = igGetCursorPosY();
		for (int k = 0; k < mk; k++)
			y += E.h[k];
		if (mk >= 0)
			igSetScrollY_Float(y - igGetWindowHeight() * 0.3f);   /* the page a third of the way down */
		E.want_mark = false;
	}
	float view_top = igGetScrollY(), view_bottom = view_top + igGetWindowHeight();
	float y = igGetCursorPosY();
	bool all = true;
	for (int k = 0; k < E.doc->n; k++) {
		if (!shown_step(k)) {
			E.h[k] = 0;
			continue;
		}
		if (E.h[k] > 0 && (y + E.h[k] < view_top || y > view_bottom)) {
			y += E.h[k];
			continue;
		}
		igSetCursorPosY(y);
		igPushID_Int(k);
		step(k);
		igPopID();
		float ny = igGetCursorPosY();
		E.h[k] = ny - y > 0 ? ny - y : 1;
		y += E.h[k];
	}
	for (int k = 0; k < E.doc->n && all; k++)
		all = !shown_step(k) || E.h[k] > 0;
	E.h_ready = all;
	igSetCursorPosY(y);
	igDummy(v2(1, S(8)));
}

/* The scene as a scene file of RQ MOD's, where the player picks. */
static void export_scene(int i, const char *name)
{
	char file[64], path[2048];
	scene_export_name(i, file, sizeof file);
	if (!win_pick_save("Export the scene as a scene file of RQ MOD's", file, "json", path, sizeof path))
		return;
	struct scene_export e;
	char *text = scene_export(i, &e);
	if (!text) {
		ui_status("Could not read %s", name);
		return;
	}
	FILE *f = file_open_utf8(path, "wb");
	size_t len = strlen(text);
	bool ok = f && fwrite(text, 1, len, f) == len;
	if (f && fclose(f))
		ok = false;
	free(text);
	if (!ok) {
		ui_status("Could not write %s", path);
		return;
	}
	win_last_dir(path);
	ui_status("Exported %s to %s: %d steps, %d of them cmd and %d notes, in %.1f ms", name, path, e.steps, e.cmds,
	          e.notes, e.ms);
}

static void header(void)
{
	const struct scene_info *si = scene_get(E.sel);
	igSeparatorText(si->name);
	igTextDisabled("%s   \xC2\xB7   %d pages, %d lines   \xC2\xB7   %d steps, read in %.1f ms", si->file[0] ? si->file : "(no file)",
	               si->pages, si->lines, E.doc->n, E.doc->ms);
	if (E.doc->unread) {
		igSameLine(0, S(6));
		igTextColored(C_UNREAD, "\xC2\xB7   %d statements shown as code", E.doc->unread);
	}
	int callers[64];
	int nc = scene_callers(E.sel, callers, 64);
	igTextDisabled(nc ? "Started by:" : "Started by no function of the code (the game calls it by name, or nothing does)");
	for (int k = 0; k < nc; k++) {
		const char *name = code_function_name(callers[k]);
		int sc = scene_find(name);
		igSameLine(0, S(8));
		if (sc >= 0) {
			char label[400];
			snprintf(label, sizeof label, "%s##c%d", name, k);
			igPushStyleColor_Vec4(ImGuiCol_Text, C_LINK);
			if (igSelectable_Bool(label, false, 0, igCalcTextSize(name, NULL, false, -1))) {
				pick(sc, -1);
				E.list_to_sel = true;
			}
			igPopStyleColor(1);
			if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
				igSetTooltip("Open this scene");
		} else {
			igText("%s", name);
		}
		if (k + 1 < nc) {
			igSameLine(0, 0);
			igTextDisabled(",");
		}
	}
	if (igSmallButton("Copy the scene as text")) {
		if (!E.copy)
			E.copy = scene_doc_text(E.doc);
		ui_copy(E.copy);
		ui_status("Copied %s as text", si->name);
	}
	igSameLine(0, S(8));
	if (igSmallButton("Export as a scene file..."))
		export_scene(E.sel, si->name);
	if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
		igSetTooltip("The scene as a scene file of RQ MOD's, to start one of your own from (into your mod's\n"
		             "scenes folder): its lines, pictures, music, choices and tests as the file's steps, what a\n"
		             "scene file cannot do as notes. Its text and pictures are the game's, for your own use:\n"
		             "a mod ships its own work.");
	igSeparator();
}

void tab_events(void)
{
	const struct scene_stats *st = scenes_read();
	if (!st->read || !scenes_count()) {
		igTextDisabled("%s", st->error[0] ? st->error : "The game's code has no scene the profile's scene lines find.");
		return;
	}
	make_groups();
	if (E.sel < 0 && E.ngroups)
		E.sel = E.groups[0].scenes[0];
	igBeginChild_Str("left", v2(S(330), 0), ImGuiChildFlags_Borders, 0);
	list();
	igEndChild();
	igSameLine(0, -1);
	igBeginChild_Str("middle", v2(0, 0), ImGuiChildFlags_Borders, 0);
	load_doc();
	if (E.doc) {
		header();
		igBeginChild_Str("steps", v2(0, 0), ImGuiChildFlags_None, 0);
		steps();
		igEndChild();
	}
	igEndChild();
}

/* --shot events: a scene by its name or its place in the code's order (from 0), else the first in the
 * list; with a search, its hits listed and, without a scene named, the first hit's scene shown at its
 * page. */
bool events_select(int at, const char *name, const char *search)
{
	scenes_read();
	if (!scenes_count())
		return false;
	make_groups();
	snprintf(E.find, sizeof E.find, "%s", search ? search : "");
	E.found_made = false;
	find();
	int i = name ? scene_find(name) : at;
	if ((name && i < 0) || i >= scenes_count())
		return false;
	if (i >= 0)
		pick(i, -1);
	else if (E.nhit_lines && !E.nhit_scenes)
		pick(E.scene_of_line[E.hit_lines[0]], scene_lines()[E.hit_lines[0]].msg);
	else if (E.nhit_scenes)
		pick(E.hit_scenes[0], -1);
	else
		pick(E.groups[0].scenes[0], -1);
	E.list_to_sel = true;
	return true;
}

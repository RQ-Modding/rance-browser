/* The Data tab: the game's tables (data.c) as rows and columns: its .ex files' blocks, its .acx files,
 * Rance Quest's MonsterInfo.txt and the calls of its code's functions (code.c: the profile's titled,
 * every other under All functions), titled and their columns named by the game's profile. A search
 * over the tables' names, one over a table's cells, a column sorted by a click on its title, the rows
 * clipped so a table of 17,913 rows draws as fast as one of 9. A cell that names one of the game's
 * files (a CG, by its name or its number; a track; a voice; a 3D model's folder) shows it and opens it
 * in its tab. A table, or the rows a search keeps, saved as TSV for a spreadsheet or a wiki. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/file.h"
#include "browser.h"

static struct {
	int *order, norder;   /* the tables in the list's order: each file's titled ones first */
	int sel;              /* the table shown, or -1 */
	char find[96];        /* over the tables' names */
	char search[96];      /* over the shown table's cells */
	int *rows, n;         /* the rows the search keeps, in the sort's order */
	int rows_for;         /* the table they were made for */
	bool dirty, top, scroll;
	int sort_col;         /* the column sorted by, or -1: the file's order */
	bool sort_desc;
	int row;              /* the row picked, a row of the table, or -1 */
	float *widths;        /* the columns' first widths */
	int widths_for;       /* the table they were measured for */
} D = { .sel = -1, .rows_for = -1, .dirty = true, .sort_col = -1, .row = -1, .widths_for = -1 };

/* All functions: the code's tables the find keeps, by their place in code_name's list. */
static struct {
	int *idx, n;
	char made_for[96];
	bool made;
	bool open;
	int want;   /* a place in code_name's list to scroll the list to, or -1 */
} F = { .want = -1 };

static void fn_filter(void)
{
	if (F.made && !strcmp(F.made_for, D.find))
		return;
	F.made = true;
	snprintf(F.made_for, sizeof F.made_for, "%s", D.find);
	int n = code_count();
	free(F.idx);
	F.idx = xmalloc((n ? n : 1) * sizeof *F.idx);
	F.n = 0;
	for (int i = 0; i < n; i++)
		if (!D.find[0] || ui_match(code_name(i, NULL), D.find))
			F.idx[F.n++] = i;
}

static void make_order(void)
{
	if (D.order)
		return;
	D.order = xmalloc((DATA.n ? DATA.n : 1) * sizeof *D.order);
	D.norder = 0;
	bool *done = xcalloc(DATA.n ? DATA.n : 1, 1);
	for (int i = 0; i < DATA.n; i++) {
		if (done[i])
			continue;
		const char *file = DATA.t[i].file;
		for (int pass = 0; pass < 2; pass++)
			for (int k = i; k < DATA.n; k++)
				if (!done[k] && !strcmp(DATA.t[k].file, file) && (pass == 0) == (DATA.t[k].title != NULL)) {
					D.order[D.norder++] = k;
					done[k] = true;
				}
	}
	free(done);
}

/* ---- the rows: the search's, in the sort's order ---- */

static const struct dt_table *sort_t;
static int sort_c;
static bool sort_desc;

static int cmp_rows(const void *a, const void *b)
{
	int ra = *(const int *)a, rb = *(const int *)b;
	const char *x = data_cell(sort_t, ra, sort_c), *y = data_cell(sort_t, rb, sort_c);
	int r;
	if (sort_t->cols[sort_c].number) {
		/* an empty cell before every number */
		double dx = x[0] ? strtod(x, NULL) : -1e300, dy = y[0] ? strtod(y, NULL) : -1e300;
		r = dx < dy ? -1 : dx > dy;
	} else {
		r = strcmp(x, y);
	}
	if (sort_desc)
		r = -r;
	return r ? r : (ra > rb) - (ra < rb);
}

static void refilter(void)
{
	if (D.sel < 0 || D.sel >= DATA.n)
		return;
	if (D.sel != D.rows_for) {
		D.dirty = true;
		D.top = true;
		D.sort_col = -1;
		D.row = -1;
	}
	if (!D.dirty)
		return;
	const struct dt_table *t = &DATA.t[D.sel];
	free(D.rows);
	D.rows = xmalloc((t->nrows ? t->nrows : 1) * sizeof *D.rows);
	D.n = 0;
	for (int r = 0; r < t->nrows; r++) {
		bool keep = !D.search[0];
		for (int c = 0; c < t->ncols && !keep; c++)
			keep = ui_match(data_cell(t, r, c), D.search);
		if (keep)
			D.rows[D.n++] = r;
	}
	if (D.sort_col >= 0 && D.sort_col < t->ncols) {
		sort_t = t;
		sort_c = D.sort_col;
		sort_desc = D.sort_desc;
		qsort(D.rows, D.n, sizeof *D.rows, cmp_rows);
	}
	D.rows_for = D.sel;
	D.dirty = false;
}

/* A link whose cells show a picture: a CG's, a 3D folder's or a 3D model's by its number. */
static bool pic_link(int link)
{
	return link == DL_CG || link == DL_CG_NO || link == DL_3D || link == DL_MODEL;
}

/* Each column as wide as its title or its first rows' text, up to a limit; measured in a frame, as
 * the font is. */
static void make_widths(const struct dt_table *t)
{
	if (D.widths_for == D.sel)
		return;
	D.widths_for = D.sel;
	free(D.widths);
	D.widths = xmalloc((t->ncols ? t->ncols : 1) * sizeof *D.widths);
	for (int c = 0; c < t->ncols; c++) {
		float w = igCalcTextSize(t->cols[c].name, NULL, false, -1).x + S(24);
		for (int r = 0; r < t->nrows && r < 40; r++) {
			float cw = igCalcTextSize(data_cell(t, r, c), NULL, false, -1).x + S(12);
			if (pic_link(t->cols[c].link))
				cw += S(30);   /* the picture before the text */
			w = cw > w ? cw : w;
		}
		D.widths[c] = w < S(40) ? S(40) : w > S(320) ? S(320) : w;
	}
}

static int pos_of(int row)
{
	for (int k = 0; k < D.n; k++)
		if (D.rows[k] == row)
			return k;
	return -1;
}

/* ---- the files a cell names ---- */

/* A column whose cells show a picture: a CG's, or a 3D model's. */
static bool has_pic_column(const struct dt_table *t)
{
	for (int c = 0; c < t->ncols; c++)
		if (t->links && pic_link(t->cols[c].link))
			return true;
	return false;
}

/* A 3D folder's kind, from its column's list ("Chara,Etc") by the place data_link gives. */
static const char *link_kind(const struct dt_table *t, int col, int at, char *buf, size_t n)
{
	snprintf(buf, n, "%s", t->cols[col].arg ? t->cols[col].arg : "");
	char *kind = buf;
	for (int k = 0; k < at && kind; k++) {
		kind = strchr(kind, ',');
		if (kind)
			kind++;
	}
	if (!kind)
		return "";
	char *end = strchr(kind, ',');
	if (end)
		*end = 0;
	return kind;
}

/* A 3D folder's or model's picture: px by px, kept once drawn (the 3D tab draws it at the end of a
 * frame). */
static struct thumb *model_pic(const struct dt_table *t, int row, int col, int at, int px)
{
	if (t->cols[col].link == DL_MODEL)
		return tab3d_model_pic(atoi(data_cell(t, row, col)), px);
	char kind[64];
	return tab3d_folder_pic(link_kind(t, col, at, kind, sizeof kind), data_cell(t, row, col), px);
}

/* Opens the file a cell names in its tab. */
static void open_link(const struct dt_table *t, int row, int col)
{
	int at = data_link(t, row, col);
	if (at < 0)
		return;
	switch (t->cols[col].link) {
	case DL_CG:
	case DL_CG_NO:
		tab_cgs_select(G.cgs[at].no);
		break;
	case DL_MUSIC:
		music_select(G.music[at].shown_no);
		UI.want_tab = TAB_MUSIC;
		break;
	case DL_VOICE:
		voices_select(G.voices[at].shown_no);
		UI.want_tab = TAB_VOICES;
		break;
	case DL_3D: {
		/* the kind that has it, from the column's list */
		char kind[64], name[512];
		snprintf(name, sizeof name, "%s/%s", link_kind(t, col, at, kind, sizeof kind), data_cell(t, row, col));
		if (tab3d_select_name(name))
			UI.want_tab = TAB_3D;
		else
			ui_status("The 3D tab has no model %s", name);
		break;
	}
	case DL_MODEL:
		tab3d_open_model(atoi(data_cell(t, row, col)));
		break;
	}
}

static const char *open_words(int link)
{
	switch (link) {
	case DL_CG:
	case DL_CG_NO: return "Open in the CGs tab";
	case DL_MUSIC: return "Open in the Music tab";
	case DL_VOICE: return "Open in the Voices tab";
	case DL_3D:
	case DL_MODEL: return "Open in the 3D tab";
	}
	return "";
}

static void tip_text(const char *text, bool cut)
{
	if (!igIsItemHovered(ImGuiHoveredFlags_DelayShort) || (!cut && strlen(text) < 24))
		return;
	igBeginTooltip();
	igPushTextWrapPos(S(520));
	igTextUnformatted(text, NULL);
	igPopTextWrapPos();
	igEndTooltip();
}

/* A cell: its text, and the file it names (a CG's or a 3D model's picture before it), in the links'
 * colour and clickable. Its text's first line only, so every row is as tall as the clipper counts it;
 * the row on the right shows it whole. */
static void cell(const struct dt_table *t, int row, int col, float rh)
{
	const char *text = data_cell(t, row, col);
	int len = (int)strcspn(text, "\r\n");
	bool cut = text[len] != 0;
	int at = data_link(t, row, col);
	int link = t->cols[col].link;
	if (at >= 0 && pic_link(link)) {
		struct thumb *th = link == DL_3D || link == DL_MODEL ? model_pic(t, row, col, at, (int)S(64))
		                                                     : pics_thumb(PK_CG, at);
		V2 pos = igGetCursorScreenPos();
		float box = rh - S(4);
		if (th && th->tex)
			draw_fit_image(th->tex, th->w, th->h, pos, box);
		igDummy(v2(box, box));
		igSameLine(0, S(4));
	}
	if (at >= 0) {
		igPushStyleColor_Vec4(ImGuiCol_Text, v4(0.45f, 0.75f, 1.0f, 1));
		char id[48];
		snprintf(id, sizeof id, "##l%d_%d", row, col);
		char label[600];
		snprintf(label, sizeof label, "%.*s%s%s", len < 500 ? len : 500, text, cut ? " ..." : "", id);
		if (igSelectable_Bool(label, false, ImGuiSelectableFlags_None, v2(0, 0))) {
			D.row = row;
			open_link(t, row, col);
		}
		igPopStyleColor(1);
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("%s", open_words(link));
		return;
	}
	if (link && text[0] && !(t->cols[col].link == DL_CG_NO && !strcmp(text, "0")))
		igTextDisabled("%.*s%s", len, text, cut ? " ..." : "");   /* names a file the game does not have */
	else if (cut)
		igText("%.*s ...", len, text);
	else
		igTextUnformatted(text, NULL);
	tip_text(text, cut);
}

/* ---- the table ---- */

static void table_view(void)
{
	const struct dt_table *t = &DATA.t[D.sel];
	if (!t->ncols) {
		igTextDisabled("This table has no columns.");
		return;
	}
	make_widths(t);
	/* Each row exactly rh tall, the height the clipper counts: the table adds its cell padding above
	 * and below the row's selectable, and a row taller than rh would leave the table's last rows past
	 * its end, out of reach of its scroll bar. */
	float rh = has_pic_column(t) ? S(30) : igGetTextLineHeightWithSpacing() + S(2);
	float sel_h = rh - 2 * igGetStyle()->CellPadding.y;
	ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY |
	                        ImGuiTableFlags_ScrollX | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable |
	                        ImGuiTableFlags_SortTristate | ImGuiTableFlags_SizingFixedFit;   /* the file's order first */
	char id[32];
	snprintf(id, sizeof id, "table%d", D.sel);
	if (!igBeginTable(id, t->ncols > 512 ? 512 : t->ncols, flags, v2(0, 0), 0))
		return;
	if (D.top) {
		igSetScrollY_Float(0);
		D.top = false;
	}
	igTableSetupScrollFreeze(1, 1);
	for (int c = 0; c < t->ncols && c < 512; c++)
		igTableSetupColumn(t->cols[c].name, ImGuiTableColumnFlags_WidthFixed, D.widths[c], c);
	igTableHeadersRow();
	ImGuiTableSortSpecs *specs = igTableGetSortSpecs();
	if (specs && specs->SpecsDirty) {
		if (specs->SpecsCount > 0) {
			D.sort_col = specs->Specs[0].ColumnIndex;
			D.sort_desc = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
		} else {
			D.sort_col = -1;
		}
		specs->SpecsDirty = false;
		D.dirty = true;
		refilter();
	}
	ImGuiListClipper *clip = ImGuiListClipper_ImGuiListClipper();
	ImGuiListClipper_Begin(clip, D.n, rh);
	int want = D.scroll ? pos_of(D.row) : -1;
	if (want >= 0)
		ImGuiListClipper_IncludeItemByIndex(clip, want);
	while (ImGuiListClipper_Step(clip)) {
		for (int k = clip->DisplayStart; k < clip->DisplayEnd; k++) {
			int r = D.rows[k];
			igTableNextRow(0, rh);
			for (int c = 0; c < t->ncols && c < 512; c++) {
				igTableNextColumn();
				if (c == 0) {
					/* the row picked by a click anywhere on it; the links over it still click */
					char sid[32];
					snprintf(sid, sizeof sid, "##row%d", r);
					V2 at = igGetCursorPos();
					if (igSelectable_Bool(sid, D.row == r, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
					                      v2(0, sel_h)))
						D.row = r;
					igSetCursorPos(at);
					if (k == want) {
						igSetScrollHereY(0.5f);
						D.scroll = false;
					}
				}
				cell(t, r, c, rh);
			}
		}
	}
	ImGuiListClipper_End(clip);
	ImGuiListClipper_destroy(clip);
	igEndTable();
}

/* ---- saving ---- */

static void safe_name(char *s)
{
	for (; *s; s++)
		if (strchr("\\/:*?\"<>|", *s) || (unsigned char)*s < 0x20)
			*s = '_';
}

static void save_table(void)
{
	const struct dt_table *t = &DATA.t[D.sel];
	char name[300], path[2048];
	snprintf(name, sizeof name, "%s", t->name);
	safe_name(name);
	if (!win_pick_save("Save the table as TSV", name, "tsv", path, sizeof path))
		return;
	bool all = D.n == t->nrows && D.sort_col < 0;
	if (data_save_tsv(t, all ? NULL : D.rows, D.n, path)) {
		win_last_dir(path);
		ui_status("Saved %d rows to %s", D.n, path);
	} else {
		ui_status("Could not write %s", path);
	}
}

/* Each table as DIR\<its file>\<its name>.tsv. */
static void save_all(void)
{
	char dir[1024];
	if (!win_pick_folder("Save every table as TSV into a folder", dir, sizeof dir))
		return;
	int saved = 0, failed = 0;
	for (int i = 0; i < DATA.n; i++) {
		const struct dt_table *t = &DATA.t[i];
		const char *colon = strstr(t->file, ": ");   /* "sound archive: timemap_sound2.ex" */
		const char *file = colon ? colon + 2 : t->file;
		char sub[300], name[300];
		snprintf(sub, sizeof sub, "%s", base_name(file));
		safe_name(sub);
		snprintf(name, sizeof name, "%s.tsv", t->name);
		safe_name(name);
		char *folder = join(dir, sub);
		mkdir_p(folder);
		char *path = join(folder, name);
		if (data_save_tsv(t, NULL, 0, path))
			saved++;
		else
			failed++;
		free(path);
		free(folder);
	}
	if (failed)
		ui_status("Saved %d tables to %s; %d could not be written", saved, dir, failed);
	else
		ui_status("Saved %d tables to %s", saved, dir);
}

/* ---- the panes ---- */

static void table_list(void)
{
	igSetNextItemWidth(-1);
	ui_search_box("##find", "Find a table", D.find, sizeof D.find);
	igBeginChild_Str("tables", v2(0, 0), ImGuiChildFlags_None, 0);
	const char *file = NULL;
	for (int k = 0; k < D.norder; k++) {
		int i = D.order[k];
		const struct dt_table *t = &DATA.t[i];
		if (D.find[0] && !ui_match(t->name, D.find) && !ui_match(t->title, D.find) && !ui_match(t->file, D.find))
			continue;
		if (!file || strcmp(file, t->file)) {
			file = t->file;
			igSeparatorText(file);
		}
		char label[400];
		snprintf(label, sizeof label, "%s##t%d", t->title ? t->title : t->name, i);
		if (igSelectable_Bool(label, D.sel == i, 0, v2(0, 0)) && D.sel != i)
			D.sel = i;
		if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
			igSetTooltip("%s\n%d rows, %d columns", t->name, t->nrows, t->ncols);
		igSameLine(0, S(6));
		igTextDisabled("%d", t->nrows);
	}
	/* every function the code calls, and every one that answers constants, made a table when picked */
	const struct code_stats *cs = code_read();
	if (cs->read && code_count()) {
		fn_filter();
		char head[96];
		snprintf(head, sizeof head, "All functions (%d)###allfn", F.n);
		if (D.find[0] && F.n)
			igSetNextItemOpen(true, ImGuiCond_Always);
		else if (F.open)
			igSetNextItemOpen(true, ImGuiCond_Once);
		if (igCollapsingHeader_TreeNodeFlags(head, 0)) {
			if (igIsItemHovered(ImGuiHoveredFlags_DelayShort))
				igSetTooltip("Each function of %s.ain with its calls, most first, and each that answers numbers or\n"
				             "texts by a block (NAME (returns)); %d calls read in %.0f ms",
				             G.code, cs->calls, cs->ms);
			float rh = igGetTextLineHeightWithSpacing();
			int want = -1;
			for (int k = 0; k < F.n && F.want >= 0 && want < 0; k++)
				if (F.idx[k] == F.want)
					want = k;
			F.want = -1;
			ImGuiListClipper *clip = ImGuiListClipper_ImGuiListClipper();
			ImGuiListClipper_Begin(clip, F.n, rh);
			if (want >= 0)
				ImGuiListClipper_IncludeItemByIndex(clip, want);
			while (ImGuiListClipper_Step(clip))
				for (int k = clip->DisplayStart; k < clip->DisplayEnd; k++) {
					if (k == want)
						igSetScrollHereY(0.3f);
					int i = F.idx[k], rows = 0;
					const char *name = code_name(i, &rows);
					int ti = code_table_of(i);
					char label[400];
					snprintf(label, sizeof label, "%s##f%d", name, i);
					if (igSelectable_Bool(label, ti >= 0 && D.sel == ti, 0, v2(0, 0))) {
						int made = code_table(i);
						if (made >= 0)
							D.sel = made;
					}
					igSameLine(0, S(6));
					igTextDisabled("%d", rows);
				}
			ImGuiListClipper_End(clip);
			ImGuiListClipper_destroy(clip);
		}
	} else if (cs->error[0]) {
		igSeparatorText("All functions");
		igPushTextWrapPos(0);
		igTextDisabled("%s", cs->error);
		igPopTextWrapPos();
	}
	igEndChild();
}

static void header(void)
{
	const struct dt_table *t = &DATA.t[D.sel];
	igSeparatorText(t->title ? t->title : t->name);
	igTextDisabled("%s%s%s   ·   %d rows, %d columns", t->file, t->title ? "   ·   " : "", t->title ? t->name : "",
	               t->nrows, t->ncols);
	if (t->nlink_cells) {
		igSameLine(0, S(6));
		igTextDisabled("·   %d of %d cells name a file the browser has", t->nlinks, t->nlink_cells);
	}
	if (t->mixed) {
		igSameLine(0, S(6));
		igTextDisabled("·   %d cells of another type than their column's", t->mixed);
	}
	char before[96];
	memcpy(before, D.search, sizeof before);
	igSetNextItemWidth(S(320));
	igInputTextWithHint("##search", "Search the cells", D.search, sizeof D.search, 0, NULL, NULL);
	if (strcmp(before, D.search))
		D.dirty = true;
	igSameLine(0, S(8));
	if (D.search[0])
		igTextDisabled("%d of %d rows", D.n, t->nrows);
	else
		igTextDisabled(" ");
	igSameLine(0, S(16));
	char label[64];
	if (D.n == t->nrows)
		snprintf(label, sizeof label, "Save the table (.tsv)...");
	else
		snprintf(label, sizeof label, "Save the %d rows shown (.tsv)...", D.n);
	if (igButton(label, v2(0, 0)))
		save_table();
	igSameLine(0, S(8));
	if (igButton("Save all the tables...", v2(0, 0)))
		save_all();
}

static void row_details(void)
{
	if (D.sel < 0 || D.sel >= DATA.n) {
		igTextDisabled("Pick a table.");
		return;
	}
	const struct dt_table *t = &DATA.t[D.sel];
	if (D.row < 0 || D.row >= t->nrows) {
		igTextDisabled("Pick a row.");
		return;
	}
	char title[64];
	snprintf(title, sizeof title, "Row %d", D.row + 1);
	igSeparatorText(title);
	for (int c = 0; c < t->ncols; c++) {
		const char *text = data_cell(t, D.row, c);
		igTextDisabled("%s", t->cols[c].name);
		if (t->cols[c].own && strcmp(t->cols[c].own, t->cols[c].name)) {
			igSameLine(0, S(6));
			igTextDisabled("(%s)", t->cols[c].own);
		}
		igIndent(S(12));
		igPushTextWrapPos(0);
		igTextUnformatted(text[0] ? text : " ", NULL);
		igPopTextWrapPos();
		int at = data_link(t, D.row, c);
		if (at >= 0) {
			int link = t->cols[c].link;
			if (link == DL_CG || link == DL_CG_NO) {
				struct thumb *th = pics_thumb(PK_CG, at);
				V2 pos = igGetCursorScreenPos();
				igDummy(v2(S(120), S(120)));
				if (th && th->tex)
					draw_fit_image(th->tex, th->w, th->h, pos, S(120));
				igTextDisabled("CG %d%s%s", G.cgs[at].no, G.cgs[at].use ? ", " : "", G.cgs[at].use ? G.cgs[at].use : "");
			} else if (link == DL_MUSIC) {
				igTextDisabled("Track %d%s%s", G.music[at].shown_no, G.music[at].name ? ": " : "", G.music[at].name ? G.music[at].name : "");
			} else if (link == DL_VOICE) {
				igTextDisabled("Voice %d", G.voices[at].shown_no);
			} else if (link == DL_3D || link == DL_MODEL) {
				struct thumb *th = model_pic(t, D.row, c, at, (int)S(160));
				V2 pos = igGetCursorScreenPos();
				igDummy(v2(S(160), S(160)));
				if (th && th->tex)
					draw_fit_image(th->tex, th->w, th->h, pos, S(160));
				char kind[64];
				if (link == DL_3D) {
					igTextDisabled("%s/%s", link_kind(t, c, at, kind, sizeof kind), text);
				} else {
					const char *folder = tab3d_model_folder(atoi(text));
					igTextDisabled("Model %s%s%s", text, folder ? ", " : "", folder ? folder : "");
				}
			}
			char bid[96];
			snprintf(bid, sizeof bid, "%s##o%d", open_words(link), c);
			if (igSmallButton(bid))
				open_link(t, D.row, c);
		}
		igUnindent(S(12));
	}
}

void tab_data(void)
{
	data_read();
	if (!DATA.n && !code_count()) {
		igTextDisabled("%s has no table files (an .ex or .acx) and no code to read.", G.title);
		if (DATA.errors[0])
			igTextColored(v4(1, 0.45f, 0.4f, 1), "%s", DATA.errors);
		return;
	}
	make_order();
	if (D.sel < 0 && D.norder)
		D.sel = D.order[0];
	if (D.sel < 0)
		F.open = true;   /* no table files: All functions open */
	refilter();
	if (D.n) {
		int pos = pos_of(D.row);
		if (ui_nav_keys(&pos, D.n)) {
			D.row = D.rows[pos < 0 ? 0 : pos];
			D.scroll = true;
		}
	}
	V2 av = igGetContentRegionAvail();
	igBeginChild_Str("left", v2(S(280), 0), ImGuiChildFlags_Borders, 0);
	table_list();
	igEndChild();
	igSameLine(0, -1);
	igBeginChild_Str("middle", v2(av.x - S(280) - S(360) - S(16), 0), ImGuiChildFlags_Borders, 0);
	refilter();   /* the list may have picked another table */
	if (D.sel >= 0) {
		header();
		refilter();   /* the search may have changed */
		table_view();
	} else {
		igTextDisabled("%s has no table files; pick a function under All functions to see its calls.", G.title);
	}
	igEndChild();
	igSameLine(0, -1);
	igBeginChild_Str("right", v2(0, 0), ImGuiChildFlags_Borders, 0);
	row_details();
	if (DATA.errors[0]) {
		igSeparatorText("Problems");
		igPushTextWrapPos(0);
		igTextColored(v4(1, 0.45f, 0.4f, 1), "%s", DATA.errors);
		igPopTextWrapPos();
	}
	igEndChild();
	tab3d_pics_make();   /* the 3D pictures this frame asked for, about 12 ms of them */
}

/* --shot data: a table by its place in the list (from 0) or its name or title, with a search over
 * its cells, its first row picked. */
bool data_select(int i, const char *name, const char *search)
{
	data_read();
	make_order();
	int t = name ? data_find(name) : i >= 0 && i < D.norder ? D.order[i] : D.norder ? D.order[0] : -1;
	if (name && t >= 0 && !strcmp(DATA.t[t].kind, "code") && !DATA.t[t].title) {
		F.open = true;   /* a function's the profile does not name: shown in All functions */
		F.want = code_place(DATA.t[t].name);
	}
	if (t < 0)
		return false;
	D.sel = t;
	snprintf(D.search, sizeof D.search, "%s", search ? search : "");
	D.rows_for = -1;
	refilter();
	D.row = D.n ? D.rows[0] : -1;
	return true;
}

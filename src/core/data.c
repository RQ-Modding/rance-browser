/* The game's tables, for the Data tab: its .ex files (Rance 01 and 03, in its folder and inside its
 * sound archives), its .acx files (Rance Quest's in Data, Rance VI's in data) and the text table in
 * Rance Quest's ReignData.red (Data\MonsterInfo.txt), each read with libsys4 as the game reads it and
 * laid out as rows and columns of text. A cell that names one of the game's CGs (by its name, or by
 * its number where the profile says so), a track or a 3D model links to it. The profile names the
 * tables and their columns in English, and may name the game's files from them (a CG's use, a track's
 * name, a voice's speaker and line). Read once: when the tab first opens, or at the game's opening
 * when the profile names files from them. Nothing is written. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "system4.h"
#include "system4/acx.h"
#include "system4/archive.h"
#include "system4/aar.h"
#include "system4/ex.h"
#include "system4/file.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "core.h"

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#define NUL_DEVICE "NUL"
#else
#include <fcntl.h>
#include <unistd.h>
#define _dup dup
#define _dup2 dup2
#define _close close
#define _open open
#define _O_WRONLY O_WRONLY
#define NUL_DEVICE "/dev/null"
#endif

struct dt_data DATA;

/* libsys4 prints a warning on stderr for each cell of an .ex table whose type is not its field's
 * (Rance 03 has 247): the table counts them (mixed), so the prints are kept off while an .ex reads.
 * The descriptor to give back, or -1. */
static int quiet_begin(void)
{
	fflush(stderr);
	int fd = fileno(stderr);
	if (fd < 0)
		return -1;
	int saved = _dup(fd);
	int nul = _open(NUL_DEVICE, _O_WRONLY);
	if (saved < 0 || nul < 0) {
		if (saved >= 0)
			_close(saved);
		if (nul >= 0)
			_close(nul);
		return -1;
	}
	_dup2(nul, fd);
	_close(nul);
	return saved;
}

static void quiet_end(int saved)
{
	if (saved < 0)
		return;
	fflush(stderr);
	_dup2(saved, fileno(stderr));
	_close(saved);
}

/* ---- text ---- */

struct sbuf {
	char *s;
	size_t n, cap;
};

static void sb_put(struct sbuf *b, const char *s, size_t n)
{
	if (b->n + n + 1 > b->cap) {
		b->cap = (b->n + n + 1) * 2 + 32;
		b->s = xrealloc(b->s, b->cap);
	}
	memcpy(b->s + b->n, s, n);
	b->n += n;
	b->s[b->n] = 0;
}

static void sb_str(struct sbuf *b, const char *s)
{
	sb_put(b, s, strlen(s));
}

static void sb_fmt(struct sbuf *b, const char *fmt, ...)
{
	char tmp[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
	va_end(ap);
	if (n > 0)
		sb_put(b, tmp, (size_t)n < sizeof tmp ? (size_t)n : sizeof tmp - 1);
}

static char *sb_take(struct sbuf *b)
{
	char *s = b->s ? b->s : xstrdup("");
	b->s = NULL;
	b->n = b->cap = 0;
	return s;
}

/* A string of the game's files in UTF-8, with the control bytes some of them end with cut off (Rance
 * 03's tables pad some names with a 0x01). */
static struct string *conv_utf(const char *s, size_t n)
{
	char *u = sjis2utf(s, n);
	size_t len = strlen(u);
	while (len && (unsigned char)u[len - 1] < 0x20)
		u[--len] = 0;
	struct string *r = make_string(u, len);
	free(u);
	return r;
}

static void error_add(const char *fmt, ...)
{
	size_t len = strlen(DATA.errors);
	if (len + 4 >= sizeof DATA.errors)
		return;
	if (len)
		len += snprintf(DATA.errors + len, sizeof DATA.errors - len, "; ");
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(DATA.errors + len, sizeof DATA.errors - len, fmt, ap);
	va_end(ap);
}

/* ---- a table being built: columns found as rows come ---- */

struct trow {
	char **v;
	int n;
};

struct tbuild {
	char **cols;
	int ncols, capc;
	struct trow *rows;
	int nrows, capr;
};

static int tb_col(struct tbuild *b, const char *name)
{
	for (int i = 0; i < b->ncols; i++)
		if (!strcmp(b->cols[i], name))
			return i;
	if (b->ncols == b->capc) {
		b->capc = b->capc ? b->capc * 2 : 16;
		b->cols = xrealloc(b->cols, b->capc * sizeof *b->cols);
	}
	b->cols[b->ncols] = xstrdup(name);
	return b->ncols++;
}

/* A new column, named "name (2)" when one is already so named. */
static int tb_add_col(struct tbuild *b, const char *name)
{
	char own[300];
	snprintf(own, sizeof own, "%s", name);
	for (int k = 2; ; k++) {
		bool taken = false;
		for (int i = 0; i < b->ncols && !taken; i++)
			taken = !strcmp(b->cols[i], own);
		if (!taken)
			break;
		snprintf(own, sizeof own, "%s (%d)", name, k);
	}
	return tb_col(b, own);
}

static int tb_row(struct tbuild *b)
{
	if (b->nrows == b->capr) {
		b->capr = b->capr ? b->capr * 2 : 64;
		b->rows = xrealloc(b->rows, b->capr * sizeof *b->rows);
	}
	b->rows[b->nrows].v = NULL;
	b->rows[b->nrows].n = 0;
	return b->nrows++;
}

/* Puts text (taken) in a row's cell; a cell given twice keeps the last. */
static void tb_set(struct tbuild *b, int row, int col, char *text)
{
	struct trow *r = &b->rows[row];
	if (col >= r->n) {
		r->v = xrealloc(r->v, (col + 1) * sizeof *r->v);
		for (int i = r->n; i <= col; i++)
			r->v[i] = NULL;
		r->n = col + 1;
	}
	free(r->v[col]);
	r->v[col] = text;
}

static struct dt_table *table_new(const char *file, const char *name, const char *kind)
{
	DATA.t = xrealloc(DATA.t, (DATA.n + 1) * sizeof *DATA.t);
	struct dt_table *t = &DATA.t[DATA.n++];
	memset(t, 0, sizeof *t);
	t->file = xstrdup(file);
	t->name = xstrdup(name);
	t->kind = kind;
	return t;
}

struct dt_table *data_table_new(const char *file, const char *name, const char *kind, int ncols, int nrows)
{
	struct dt_table *t = table_new(file, name, kind);
	t->ncols = ncols;
	t->nrows = nrows;
	t->cols = xcalloc(ncols ? ncols : 1, sizeof *t->cols);
	t->cells = xcalloc((size_t)nrows * ncols + 1, sizeof *t->cells);
	return t;
}

static void resolve_links(struct dt_table *t);

void data_table_done(struct dt_table *t)
{
	resolve_links(t);
}

/* The built table into t: its columns as named, its cells "" where a row has none. */
static void tb_finish(struct tbuild *b, struct dt_table *t)
{
	t->ncols = b->ncols;
	t->nrows = b->nrows;
	t->cols = xcalloc(t->ncols ? t->ncols : 1, sizeof *t->cols);
	for (int c = 0; c < t->ncols; c++)
		t->cols[c].own = b->cols[c];
	t->cells = xcalloc((size_t)t->nrows * t->ncols + 1, sizeof *t->cells);
	for (int r = 0; r < t->nrows; r++) {
		struct trow *row = &b->rows[r];
		for (int c = 0; c < t->ncols; c++)
			t->cells[(size_t)r * t->ncols + c] = c < row->n && row->v[c] ? row->v[c] : xstrdup("");
		free(row->v);
	}
	free(b->cols);
	free(b->rows);
	memset(b, 0, sizeof *b);
}

/* ---- .ex ---- */

static void ex_text(struct sbuf *b, const struct ex_value *v);

static void ex_table_text(struct sbuf *b, const struct ex_table *t)
{
	sb_str(b, "{");
	for (unsigned r = 0; r < t->nr_rows; r++) {
		if (r)
			sb_str(b, "; ");
		for (unsigned c = 0; c < t->nr_columns; c++) {
			if (c)
				sb_str(b, ", ");
			ex_text(b, &t->rows[r][c]);
		}
	}
	sb_str(b, "}");
}

static void ex_text(struct sbuf *b, const struct ex_value *v)
{
	switch (v->type) {
	case EX_INT: sb_fmt(b, "%d", v->i); break;
	case EX_FLOAT: sb_fmt(b, "%g", v->f); break;
	case EX_STRING: if (v->s) sb_put(b, v->s->text, v->s->size); break;
	case EX_TABLE: if (v->t) ex_table_text(b, v->t); break;
	case EX_LIST:
		sb_str(b, "[");
		for (unsigned i = 0; v->list && i < v->list->nr_items; i++) {
			if (i)
				sb_str(b, ", ");
			ex_text(b, &v->list->items[i].value);
		}
		sb_str(b, "]");
		break;
	case EX_TREE: sb_str(b, "(tree)"); break;
	}
}

static char *ex_cell(const struct ex_value *v)
{
	struct sbuf b = { 0 };
	ex_text(&b, v);
	return sb_take(&b);
}

static void ex_tree_rows(struct tbuild *b, const struct ex_tree *t, const char *path)
{
	char p[1024];
	snprintf(p, sizeof p, "%s%s%s", path, path[0] ? "/" : "", t->name ? t->name->text : "");
	if (t->is_leaf) {
		int r = tb_row(b);
		tb_set(b, r, 0, xstrdup(p));
		tb_set(b, r, 1, ex_cell(&t->leaf.value));
		return;
	}
	for (unsigned i = 0; i < t->nr_children; i++)
		ex_tree_rows(b, &t->children[i], p);
}

/* An .ex file's blocks: a table as its own table, a list as a column of items, a tree as its leaves
 * by their paths; the single values of a file together in one table. */
static void read_ex(struct ex *ex, const char *file)
{
	struct tbuild values = { 0 };
	for (unsigned i = 0; i < ex->nr_blocks; i++) {
		struct ex_block *bl = &ex->blocks[i];
		const char *name = bl->name ? bl->name->text : "";
		struct tbuild b = { 0 };
		if (bl->val.type == EX_TABLE && bl->val.t) {
			struct ex_table *et = bl->val.t;
			for (unsigned c = 0; c < et->nr_columns; c++) {
				const char *fname = c < et->nr_fields && et->fields[c].name ? et->fields[c].name->text : "";
				tb_add_col(&b, fname[0] ? fname : "?");
			}
			int mixed = 0;
			for (unsigned r = 0; r < et->nr_rows; r++) {
				int row = tb_row(&b);
				for (unsigned c = 0; c < et->nr_columns; c++) {
					tb_set(&b, row, (int)c, ex_cell(&et->rows[r][c]));
					/* a cell of another type than its field's (libsys4 warns; Rance 03 has some) */
					if (c < et->nr_fields && et->rows[r][c].type != et->fields[c].type)
						mixed++;
				}
			}
			struct dt_table *t = table_new(file, name, "table");
			tb_finish(&b, t);
			t->mixed = mixed;
		} else if (bl->val.type == EX_LIST && bl->val.list) {
			tb_col(&b, "Item");
			for (unsigned k = 0; k < bl->val.list->nr_items; k++)
				tb_set(&b, tb_row(&b), 0, ex_cell(&bl->val.list->items[k].value));
			tb_finish(&b, table_new(file, name, "list"));
		} else if (bl->val.type == EX_TREE && bl->val.tree) {
			tb_col(&b, "Path");
			tb_col(&b, "Value");
			ex_tree_rows(&b, bl->val.tree, "");
			tb_finish(&b, table_new(file, name, "tree"));
		} else {
			if (!values.ncols) {
				tb_col(&values, "Name");
				tb_col(&values, "Value");
			}
			int row = tb_row(&values);
			tb_set(&values, row, 0, xstrdup(name));
			tb_set(&values, row, 1, ex_cell(&bl->val));
		}
	}
	if (values.nrows) {
		char name[300];
		snprintf(name, sizeof name, "%s's values", base_name(file));
		tb_finish(&values, table_new(file, name, "values"));
	}
}

static bool is_ext(const char *name, const char *ext)
{
	const char *e = file_extension(name);
	return e && !strcasecmp(e, ext);
}

/* An .ex in memory, its strings in UTF-8; the archive's are plain, the folder's encrypted, which
 * libsys4's reader takes both of. */
static void read_ex_bytes(const uint8_t *data, size_t size, const char *file)
{
	/* libsys4's reader ends the program on a file that is not one: its markers first */
	if (size < 32 || memcmp(data, "HEAD", 4) || memcmp(data + 8, "EXTF", 4) || memcmp(data + 20, "DATA", 4)) {
		error_add("%s is not an .ex file", file);
		return;
	}
	int quiet = quiet_begin();
	struct ex *ex = ex_read_conv(data, size, conv_utf);
	quiet_end(quiet);
	if (!ex) {
		error_add("%s does not read", file);
		return;
	}
	read_ex(ex, file);
	ex_free(ex);
	DATA.files++;
	DATA.bytes += size;
}

struct ex_in_archive {
	int *nos;
	int n;
};

static void ex_iter(struct archive_data *d, void *user)
{
	struct ex_in_archive *l = user;
	if (d->name && is_ext(d->name, "ex")) {
		l->nos = xrealloc(l->nos, (l->n + 1) * sizeof *l->nos);
		l->nos[l->n++] = d->no;
	}
}

static void read_archive_ex(struct archive *ar, const char *archive)
{
	if (!ar)
		return;
	struct ex_in_archive l = { 0 };
	archive_for_each(ar, ex_iter, &l);
	for (int i = 0; i < l.n; i++) {
		struct archive_data *d = archive_get(ar, l.nos[i]);
		if (!d)
			continue;
		char *name = sjis2utf(d->name ? d->name : "", 0);
		char file[600];
		snprintf(file, sizeof file, "%s: %s", archive, name);
		read_ex_bytes(d->data, d->size, file);
		free(name);
		archive_free_data(d);
	}
	free(l.nos);
}

/* ---- .acx ---- */

static void read_acx(const char *path, const char *shown)
{
	int err = 0;
	struct acx *a = acx_load_conv(path, &err, conv_utf);
	if (!a) {
		error_add("%s does not read", shown);
		return;
	}
	char stem[256];
	snprintf(stem, sizeof stem, "%s", base_name(shown));
	char *dot = strrchr(stem, '.');
	if (dot)
		*dot = 0;
	struct tbuild b = { 0 };
	for (int c = 0; c < a->nr_columns; c++) {
		char own[16];
		snprintf(own, sizeof own, "%d", c + 1);
		tb_col(&b, own);
	}
	for (int r = 0; r < a->nr_lines; r++) {
		int row = tb_row(&b);
		for (int c = 0; c < a->nr_columns; c++) {
			if (a->column_types[c] == ACX_STRING) {
				struct string *s = acx_get_string(a, r, c);
				tb_set(&b, row, c, xstrdup(s ? s->text : ""));
			} else {
				char num[16];
				snprintf(num, sizeof num, "%d", acx_get_int(a, r, c));
				tb_set(&b, row, c, xstrdup(num));
			}
		}
	}
	struct dt_table *t = table_new(shown, stem, "acx");
	tb_finish(&b, t);
	/* an .acx names no column: the profile's names, else their numbers */
	for (int c = 0; c < t->ncols; c++) {
		t->cols[c].name = t->cols[c].own;
		t->cols[c].own = NULL;
	}
	acx_free(a);
	DATA.files++;
	DATA.bytes += (size_t)file_size(path);
}

static void read_folder(const char *dir, const char *shown_dir)
{
	UDIR *d = opendir_utf8(dir);
	if (!d)
		return;
	char **names = NULL;
	int n = 0;
	char *name;
	while ((name = readdir_utf8(d))) {
		if (is_ext(name, "ex") || is_ext(name, "acx")) {
			names = xrealloc(names, (n + 1) * sizeof *names);
			names[n++] = name;
		} else {
			free(name);
		}
	}
	closedir_utf8(d);
	/* by name, so the list is the same on every PC */
	for (int i = 1; i < n; i++)
		for (int j = i; j > 0 && strcasecmp(names[j - 1], names[j]) > 0; j--) {
			char *x = names[j];
			names[j] = names[j - 1];
			names[j - 1] = x;
		}
	for (int i = 0; i < n; i++) {
		char *path = join(dir, names[i]);
		char shown[600];
		snprintf(shown, sizeof shown, "%s%s%s", shown_dir, shown_dir[0] ? "\\" : "", names[i]);
		if (is_ext(names[i], "acx")) {
			read_acx(path, shown);
		} else {
			size_t size = 0;
			uint8_t *data = file_read(path, &size);
			if (data)
				read_ex_bytes(data, size, shown);
			else
				error_add("%s does not read", shown);
			free(data);
		}
		free(path);
		free(names[i]);
	}
	free(names);
}

/* ---- a text table: blocks "KEY [N] = {" of "key = value" lines, blocks inside ---- */

static char *trim(char *s)
{
	while (*s == ' ' || *s == '\t' || *s == '\r')
		s++;
	size_t n = strlen(s);
	while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r'))
		s[--n] = 0;
	return s;
}

/* "KEY [N] = {": the key and N, or false. */
static bool block_open(char *s, char *key, size_t kn, int *no)
{
	char *br = strchr(s, '[');
	char *brace = strrchr(s, '{');
	if (!br || !brace || brace < br)
		return false;
	char *end;
	long v = strtol(br + 1, &end, 10);
	if (end == br + 1 || *end != ']')
		return false;
	size_t len = (size_t)(br - s);
	while (len && (s[len - 1] == ' ' || s[len - 1] == '\t'))
		len--;
	if (!len || len >= kn)
		return false;
	memcpy(key, s, len);
	key[len] = 0;
	*no = (int)v;
	return true;
}

static void read_text_table(char *text, const char *file)
{
	struct tbuild b = { 0 };
	char top_key[128] = "";
	tb_col(&b, "No");
	int row = -1, depth = 0;
	char sub[160] = "";
	for (char *line = text; line && *line; ) {
		char *nl = strchr(line, '\n');
		if (nl)
			*nl = 0;
		char *s = trim(line);
		line = nl ? nl + 1 : NULL;
		if (!*s || !strncmp(s, "//", 2))
			continue;
		char key[128];
		int no;
		if (!strcmp(s, "}")) {
			if (depth == 2)
				sub[0] = 0;
			if (depth > 0)
				depth--;
			continue;
		}
		if (block_open(s, key, sizeof key, &no)) {
			if (depth == 0) {
				if (!top_key[0])
					snprintf(top_key, sizeof top_key, "%s", key);
				row = tb_row(&b);
				char num[16];
				snprintf(num, sizeof num, "%d", no);
				tb_set(&b, row, 0, xstrdup(num));
			} else if (depth == 1) {
				snprintf(sub, sizeof sub, "%s %d", key, no);
			}
			depth++;
			continue;
		}
		/* a comment after the value, outside quotes */
		bool quoted = false;
		for (char *c = s; *c; c++) {
			if (*c == '"')
				quoted = !quoted;
			else if (!quoted && c[0] == '/' && c[1] == '/') {
				*c = 0;
				s = trim(s);
				break;
			}
		}
		char *eq = strchr(s, '=');
		if (!eq || row < 0 || depth < 1)
			continue;
		*eq = 0;
		char *k = trim(s), *v = trim(eq + 1);
		size_t vn = strlen(v);
		if (vn >= 2 && v[0] == '"' && v[vn - 1] == '"') {
			v[vn - 1] = 0;
			v++;
		}
		char col[320];
		if (depth == 2 && sub[0])
			snprintf(col, sizeof col, "%s.%s", sub, k);
		else
			snprintf(col, sizeof col, "%s", k);
		tb_set(&b, row, tb_col(&b, col), xstrdup(v));
	}
	char name[200];
	snprintf(name, sizeof name, "%s", top_key[0] ? top_key : base_name(file));
	tb_finish(&b, table_new(file, name, "text"));
	DATA.files++;
}

static void read_red_tables(void)
{
	if (!G.h.red)
		return;
	static const char *const names[] = { "Data\\MonsterInfo.txt" };
	for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
		struct archive_data *d = archive_get_by_name(&G.h.red->ar, names[i]);
		if (!d)
			continue;
		char *raw = xmalloc(d->size + 1);
		memcpy(raw, d->data, d->size);
		raw[d->size] = 0;
		char *text = sjis2utf(raw, d->size);
		free(raw);
		char shown[300];
		snprintf(shown, sizeof shown, "ReignData.red: %s", names[i]);
		read_text_table(text, shown);
		DATA.bytes += d->size;
		free(text);
		archive_free_data(d);
	}
}

/* ---- the profile's names and links ---- */

/* A CG's name as the tables write it: without its extension, ASCII letters in lower case. */
struct cg_name {
	char *key;
	int index;
};
static struct cg_name *cg_names;
static int ncg_names;

static char *name_key(const char *s, size_t n)
{
	char *k = xmalloc(n + 1);
	for (size_t i = 0; i < n; i++)
		k[i] = (char)tolower((unsigned char)s[i]);
	k[n] = 0;
	/* without the extension: a dot after the last folder separator */
	char *dot = strrchr(k, '.');
	if (dot && !strchr(dot, '\\') && !strstr(dot, "\xef\xbc\x8f"))
		*dot = 0;
	return k;
}

static int cmp_cg_name(const void *a, const void *b)
{
	return strcmp(((const struct cg_name *)a)->key, ((const struct cg_name *)b)->key);
}

static void cg_names_make(void)
{
	cg_names = xcalloc(G.ncg ? G.ncg : 1, sizeof *cg_names);
	ncg_names = 0;
	for (int i = 0; i < G.ncg; i++) {
		if (!G.cgs[i].name || !G.cgs[i].name[0])
			continue;
		cg_names[ncg_names].key = name_key(G.cgs[i].name, strlen(G.cgs[i].name));
		cg_names[ncg_names].index = i;
		ncg_names++;
	}
	qsort(cg_names, ncg_names, sizeof *cg_names, cmp_cg_name);
}

static int cg_by_key(const char *key)
{
	struct cg_name k = { (char *)key, 0 };
	struct cg_name *f = bsearch(&k, cg_names, ncg_names, sizeof *cg_names, cmp_cg_name);
	return f ? f->index : -1;
}

/* A CG by its name with a prefix the archive puts before it ("trim_", "_"), or with the prefix the
 * cell has taken away. */
static int cg_with_prefix(const char *k, const char *prefix)
{
	size_t pn = strlen(prefix);
	if (!strncasecmp(k, prefix, pn))
		return cg_by_key(k + pn);
	char *pk = xmalloc(pn + strlen(k) + 1);
	for (size_t i = 0; i < pn; i++)
		pk[i] = (char)tolower((unsigned char)prefix[i]);
	strcpy(pk + pn, k);
	int ci = cg_by_key(pk);
	free(pk);
	return ci;
}

/* The CG a cell names: the name itself, else with the prefix given, else (none given) with the
 * archives' own prefixes, Rance 03's "trim_" and Rance 01's "_". */
static int cg_named(const char *cell, const char *prefix)
{
	if (!cell[0] || !ncg_names)
		return -1;
	char *k = name_key(cell, strlen(cell));
	int ci = cg_by_key(k);
	if (ci < 0 && prefix && prefix[0])
		ci = cg_with_prefix(k, prefix);
	if (ci < 0 && !prefix) {
		static const char *const own[] = { "trim_", "_" };
		for (size_t i = 0; i < sizeof own / sizeof *own && ci < 0; i++)
			ci = cg_with_prefix(k, own[i]);
	}
	free(k);
	return ci;
}

static bool is_number(const char *s)
{
	if (!*s)
		return false;
	char *end;
	strtod(s, &end);
	return !*end;
}

static int music_by_no(int no)
{
	for (int i = 0; i < G.nmusic; i++)
		if (G.music[i].no == no || G.music[i].shown_no == no)
			return i;
	return -1;
}

/* A track by its file's name without its extension, or by the name the list shows. */
static int music_by_name(const char *name)
{
	if (!name[0])
		return -1;
	char *k = name_key(name, strlen(name));
	int found = -1;
	for (int i = 0; i < G.nmusic && found < 0; i++) {
		char *f = name_key(G.music[i].file, strlen(G.music[i].file));
		if (!strcmp(f, k))
			found = i;
		free(f);
		if (found < 0 && G.music[i].name && !strcasecmp(G.music[i].name, name))
			found = i;
	}
	free(k);
	return found;
}

static int voice_by_no(int no)
{
	for (int i = 0; i < G.nvoices; i++)
		if (G.voices[i].shown_no == no)
			return i;
	return -1;
}

bool (*data_has_model)(const char *kind, const char *folder);
bool (*data_has_model_no)(int model);

/* A cell that names no file: empty, 0 or -1 where a number names one (Rance VI's actions without an
 * effect), or no number there (a variable or "(code)" in a table of the code's, which also names a
 * track only by its number). */
static bool no_file(const struct dt_table *t, const struct dt_col *c, const char *cell)
{
	if (!cell[0])
		return true;
	bool code = !strcmp(t->kind, "code");
	bool by_number = c->link == DL_CG_NO || c->link == DL_VOICE || c->link == DL_MODEL ||
	                 (c->link == DL_MUSIC && (is_number(cell) || code));
	if (by_number && !is_number(cell))
		return true;
	return by_number && (!strcmp(cell, "0") || !strcmp(cell, "-1"));
}

static int col_find(const struct dt_table *t, const char *name);

/* What a cell of a linking column names: a CG's index, a track's or voice's place, 0 for a 3D model's
 * folder that the program has (data_has_model; any cell with text without one), or -1. A CG named by a
 * base in another column and this cell after it ("cgname+COLUMN": the CG mode's base name and its
 * numbers) joins the two. */
static int link_of(const struct dt_table *t, int row, int col, const struct dt_col *c)
{
	const char *cell = data_cell(t, row, col);
	if (no_file(t, c, cell))
		return -1;
	switch (c->link) {
	case DL_CG:
		if (c->arg && c->arg[0] == '+') {
			int bc = col_find(t, c->arg + 1);
			char joined[600];
			snprintf(joined, sizeof joined, "%s%s", bc >= 0 ? data_cell(t, row, bc) : "", cell);
			return cg_named(joined, NULL);
		}
		return cg_named(cell, c->arg);
	case DL_CG_NO: return is_number(cell) ? game_find_cg(atoi(cell)) : -1;
	case DL_MUSIC: return is_number(cell) ? music_by_no(atoi(cell)) : music_by_name(cell);
	case DL_VOICE: return is_number(cell) ? voice_by_no(atoi(cell)) : -1;
	case DL_MODEL: return is_number(cell) && (!data_has_model_no || data_has_model_no(atoi(cell))) ? 0 : -1;
	case DL_3D: {
		/* "Chara,Etc": the first kind that has the folder, by its place in the list */
		if (!data_has_model)
			return 0;
		char kinds[64];
		snprintf(kinds, sizeof kinds, "%s", c->arg ? c->arg : "");
		int k = 0;
		for (char *kind = strtok(kinds, ","); kind; kind = strtok(NULL, ","), k++)
			if (data_has_model(kind, cell))
				return k;
		return -1;
	}
	}
	return -1;
}

/* A table by the name the profile gives it: its own (the .ex block's, the .acx file's stem, a function
 * of the code's), or its title. A function of the code's not yet a table is made one. */
int data_find(const char *name)
{
	for (int i = 0; i < DATA.n; i++) {
		struct dt_table *t = &DATA.t[i];
		if (!strcmp(t->name, name) || (t->title && !strcasecmp(t->title, name)))
			return i;
	}
	int f = code_place(name);
	return f >= 0 ? code_table(f) : -1;
}

/* A column by its own name, its title, or its number from 1. */
static int col_find(const struct dt_table *t, const char *name)
{
	for (int c = 0; c < t->ncols; c++)
		if ((t->cols[c].own && !strcmp(t->cols[c].own, name)) || (t->cols[c].name && !strcmp(t->cols[c].name, name)))
			return c;
	if (is_number(name) && atoi(name) >= 1 && atoi(name) <= t->ncols)
		return atoi(name) - 1;
	return -1;
}

static int link_kind(const char *s, char **arg)
{
	*arg = NULL;
	if (!strcmp(s, "cg"))
		return DL_CG_NO;
	if (!strcmp(s, "cgname"))
		return DL_CG;
	if (!strncmp(s, "cgname=", 7)) {
		*arg = xstrdup(s + 7);
		return DL_CG;
	}
	if (!strncmp(s, "cgname+", 7)) {
		*arg = xstrdup(s + 6);
		return DL_CG;
	}
	if (!strcmp(s, "music"))
		return DL_MUSIC;
	if (!strcmp(s, "voice"))
		return DL_VOICE;
	if (!strcmp(s, "model"))
		return DL_MODEL;
	if (!strncmp(s, "3d=", 3)) {
		*arg = xstrdup(s + 3);
		return DL_3D;
	}
	return DL_NONE;
}

/* A column's title and link from the profile: "title", "title:link", or "-" (or "-:link") to keep its
 * name. */
static void col_set(struct dt_col *c, const char *v)
{
	char tmp[256];
	snprintf(tmp, sizeof tmp, "%s", v);
	char *colon = strchr(tmp, ':');
	if (colon) {
		*colon = 0;
		free(c->arg);
		c->link = link_kind(colon + 1, &c->arg);
	}
	if (strcmp(tmp, "-")) {
		free(c->name);
		c->name = xstrdup(tmp);
	}
}

/* The profile's lines: "table NAME TITLE", "columns NAME COL..." (each column in order) and "column
 * NAME OWN COL" (the column the file names OWN). */
static void apply_profile(void)
{
	const struct profile *p = G.prof;
	for (int i = 0; p && i < p->ndata; i++) {
		const struct prof_line *l = &p->data[i];
		/* only these three: the others (scene, answers, join, hide) are read where they are used, and
		 * a function they name is not made a table */
		if (strcmp(l->key, "table") && strcmp(l->key, "columns") && strcmp(l->key, "column"))
			continue;
		int ti = l->n >= 2 ? data_find(l->v[0]) : -1;
		if (ti < 0) {
			if (l->n >= 1)
				error_add("the profile names a table %s the game does not have", l->v[0]);
			continue;
		}
		struct dt_table *t = &DATA.t[ti];
		if (!strcmp(l->key, "table")) {
			t->title = l->v[1];
		} else if (!strcmp(l->key, "columns")) {
			for (int k = 1; k < l->n && k - 1 < t->ncols; k++)
				col_set(&t->cols[k - 1], l->v[k]);
		} else if (!strcmp(l->key, "column") && l->n >= 3) {
			int c = col_find(t, l->v[1]);
			if (c < 0)
				error_add("the profile names a column %s that %s does not have", l->v[1], l->v[0]);
			else
				col_set(&t->cols[c], l->v[2]);
		}
	}
}

/* A string column of an .ex whose cells name CGs (half of the cells with text, two at least) links to
 * them by itself. */
static void find_cg_columns(struct dt_table *t)
{
	if (!ncg_names || strcmp(t->kind, "table"))
		return;
	for (int c = 0; c < t->ncols; c++) {
		if (t->cols[c].link)
			continue;
		int text = 0, named = 0;
		for (int r = 0; r < t->nrows; r++) {
			const char *cell = t->cells[(size_t)r * t->ncols + c];
			if (!cell[0] || is_number(cell))
				continue;
			text++;
			if (cg_named(cell, NULL) >= 0)
				named++;
		}
		if (named >= 2 && named * 2 >= text)
			t->cols[c].link = DL_CG;
	}
}

static void resolve_links(struct dt_table *t)
{
	bool any = false;
	for (int c = 0; c < t->ncols; c++) {
		struct dt_col *col = &t->cols[c];
		if (!col->name)
			col->name = xstrdup(col->own ? col->own : "?");
		any = any || col->link;
		bool num = true;
		for (int r = 0; r < t->nrows && num; r++) {
			const char *cell = t->cells[(size_t)r * t->ncols + c];
			num = !cell[0] || is_number(cell);
		}
		col->number = num && t->nrows;
	}
	free(t->links);
	t->links = NULL;
	t->nlinks = t->nlink_cells = 0;
	if (!any)
		return;
	t->links = xmalloc(((size_t)t->nrows * t->ncols + 1) * sizeof *t->links);
	for (int r = 0; r < t->nrows; r++)
		for (int c = 0; c < t->ncols; c++) {
			size_t at = (size_t)r * t->ncols + c;
			const char *cell = t->cells[at];
			t->links[at] = t->cols[c].link ? link_of(t, r, c, &t->cols[c]) : -1;
			if (t->cols[c].link && !no_file(t, &t->cols[c], cell)) {
				t->nlink_cells++;
				if (t->links[at] >= 0)
					t->nlinks++;
			}
		}
}

/* The profile's "name TABLE KEYCOL NAMECOL KIND [WHAT]" lines: the files the key cells name get the
 * name cells' text (a CG's use, "name: what" with a WHAT; a track's name; a voice's, "name: what" with
 * the WHAT column's text). */
static void name_files(void)
{
	const struct profile *p = G.prof;
	for (int i = 0; p && i < p->ndata; i++) {
		const struct prof_line *l = &p->data[i];
		if (strcmp(l->key, "name") || l->n < 4)
			continue;
		int ti = data_find(l->v[0]);
		struct dt_table *t = ti >= 0 ? &DATA.t[ti] : NULL;
		int kc = t ? col_find(t, l->v[1]) : -1, nc = t ? col_find(t, l->v[2]) : -1;
		int wc = t && l->n >= 5 && !strcmp(l->v[3], "voice") ? col_find(t, l->v[4]) : -1;
		if (kc < 0 || nc < 0) {
			error_add("the profile's names from %s: no such table or column", l->v[0]);
			continue;
		}
		const char *kind = l->v[3];
		struct dt_col key = t->cols[kc];
		key.link = !strcmp(kind, "music") ? DL_MUSIC : !strcmp(kind, "voice") ? DL_VOICE :
		           t->cols[kc].link == DL_CG_NO ? DL_CG_NO : DL_CG;
		for (int r = 0; r < t->nrows; r++) {
			const char *ncell = t->cells[(size_t)r * t->ncols + nc];
			if (!ncell[0])
				continue;
			int at = link_of(t, r, kc, &key);
			if (at < 0)
				continue;
			char label[512];
			if (key.link == DL_MUSIC) {
				if (!G.music[at].label) {
					G.music[at].label = xstrdup(ncell);
					DATA.named++;
				}
			} else if (key.link == DL_VOICE) {
				const char *what = wc >= 0 ? t->cells[(size_t)r * t->ncols + wc] : "";
				snprintf(label, sizeof label, "%s%s%s", ncell, what[0] ? ": " : "", what);
				if (!G.voices[at].label) {
					G.voices[at].label = xstrdup(label);
					DATA.named++;
				}
			} else {
				snprintf(label, sizeof label, "%s%s%s", ncell, l->n >= 5 ? ": " : "", l->n >= 5 ? l->v[4] : "");
				if (!G.cgs[at].use) {
					G.cgs[at].use = xstrdup(label);
					DATA.named++;
				}
			}
		}
	}
}

bool data_profile_names(void)
{
	const struct profile *p = G.prof;
	for (int i = 0; p && i < p->ndata; i++)
		if (!strcmp(p->data[i].key, "name"))
			return true;
	return false;
}

void data_read(void)
{
	if (DATA.read)
		return;
	DATA.read = true;
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	read_folder(G.dir, "");
	char *data = join(G.dir, "Data");
	read_folder(data, "Data");
	free(data);
	read_archive_ex(G.h.wa, "sound archive");
	if (G.h.voice && G.h.voice != G.h.wa)
		read_archive_ex(G.h.voice, "voice archive");
	read_red_tables();
	code_profile_tables();
	cg_names_make();
	apply_profile();
	for (int i = 0; i < DATA.n; i++) {
		find_cg_columns(&DATA.t[i]);
		resolve_links(&DATA.t[i]);
	}
	name_files();
	for (int i = 0; i < ncg_names; i++)
		free(cg_names[i].key);
	free(cg_names);
	cg_names = NULL;
	ncg_names = 0;
	DATA.ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000;
}

const char *data_cell(const struct dt_table *t, int row, int col)
{
	if (row < 0 || row >= t->nrows || col < 0 || col >= t->ncols)
		return "";
	return t->cells[(size_t)row * t->ncols + col];
}

int data_link(const struct dt_table *t, int row, int col)
{
	if (!t->links || row < 0 || row >= t->nrows || col < 0 || col >= t->ncols)
		return -1;
	return t->links[(size_t)row * t->ncols + col];
}

/* A cell for a TSV file: quoted when it holds a tab, a line break or a quote, as spreadsheets read it. */
static void tsv_cell(FILE *f, const char *s)
{
	if (!strpbrk(s, "\t\r\n\"")) {
		fputs(s, f);
		return;
	}
	fputc('"', f);
	for (; *s; s++) {
		if (*s == '"')
			fputc('"', f);
		fputc(*s, f);
	}
	fputc('"', f);
}

bool data_save_tsv(const struct dt_table *t, const int *rows, int nrows, const char *path)
{
	FILE *f = file_open_utf8(path, "wb");
	if (!f)
		return false;
	for (int c = 0; c < t->ncols; c++) {
		if (c)
			fputc('\t', f);
		tsv_cell(f, t->cols[c].name ? t->cols[c].name : "");
	}
	fputc('\n', f);
	int n = rows ? nrows : t->nrows;
	for (int k = 0; k < n; k++) {
		int r = rows ? rows[k] : k;
		for (int c = 0; c < t->ncols; c++) {
			if (c)
				fputc('\t', f);
			tsv_cell(f, data_cell(t, r, c));
		}
		fputc('\n', f);
	}
	bool ok = !ferror(f);
	return fclose(f) == 0 && ok;
}

/* The game's text for a translation into another language: RQ MOD's language packs (2.90.0), for
 * RQ Scene Editor's Translate mode.
 *
 * RQ MOD keys a pack's text by the English it takes the place of: the FNV-1a 64-bit hash of the text
 * in the game's own bytes. A scene's line is a message of the .ain, kept with the first function that
 * holds it (a pack file's "scene"); a text of the code is a string the game shows and never uses as a
 * name. So the .ain is read again here as the game holds it (code.c's copy is UTF-8, its code freed)
 * and walked by RQ MOD's own walk (rq_texts_walk.c, the engine's file), and each text turned into
 * UTF-8 by RQ MOD's own conversion (rq_letters.c), as rq.game.texts gives it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"

#include "core.h"
#include "rq_texts_walk.h"
#include "rq_letters.h"

static struct {
	bool tried;
	struct lang_stats s;
	struct lang_scene *scenes;
	int nscenes;
	struct lang_line *lines;
	int nlines;
	struct lang_text *texts;
	int ntexts;
	char **files;          /* the source files' names, UTF-8 */
	int nfiles;
	int *scene_of_fn;      /* per function: its scene, or -1 */
	int nfn;
	char **fn_names;       /* per function that holds a line or a text: its name, UTF-8 (else NULL) */
	/* the texts by key, and each scene's lines by key: open addressing */
	int *text_slot;
	uint32_t text_cap;
	int *line_slot;
	uint32_t line_cap;
} L;

uint64_t lang_key(const char *bytes, size_t n)
{
	uint64_t h = 0xcbf29ce484222325ull;
	for (size_t i = 0; i < n; i++) {
		h ^= (unsigned char)bytes[i];
		h *= 0x100000001b3ull;
	}
	return h;
}

static int count_q(const char *s, size_t n)
{
	int q = 0;
	for (size_t i = 0; i < n; i++)
		q += s[i] == '?';
	return q;
}

char *lang_game_bytes(const char *utf8, size_t *n, uint32_t *bad)
{
	if (bad)
		*bad = 0;
	size_t len = strlen(utf8);
	char *s = rq_utf2sjis(utf8, len);
	if (!s)
		return NULL;
	size_t sn = strlen(s);
	/* A character the game's text cannot hold comes out as '?' (never a byte of another
	   character), as RQ MOD reads a pack. */
	if (count_q(s, sn) == count_q(utf8, len)) {
		if (n)
			*n = sn;
		return s;
	}
	free(s);
	if (bad) {
		for (const char *p = utf8; *p; ) {
			int k = 1;
			unsigned char c = (unsigned char)*p;
			if (c >= 0xF0) k = 4; else if (c >= 0xE0) k = 3; else if (c >= 0xC0) k = 2;
			char one[8] = { 0 };
			memcpy(one, p, (size_t)k);
			char *t = rq_utf2sjis(one, (size_t)k);
			bool lost = t && strchr(t, '?') && *p != '?';
			free(t);
			if (lost) {
				uint32_t cp = c;
				if (k == 2) cp = (c & 0x1F) << 6 | (p[1] & 0x3F);
				else if (k == 3) cp = (c & 0x0F) << 12 | (p[1] & 0x3F) << 6 | (p[2] & 0x3F);
				else if (k == 4) cp = (c & 0x07) << 18 | (p[1] & 0x3F) << 12 | (p[2] & 0x3F) << 6 | (p[3] & 0x3F);
				*bad = cp;
				break;
			}
			p += k;
		}
	}
	return NULL;
}

uint64_t lang_key_of(const char *utf8)
{
	size_t n = 0;
	char *s = lang_game_bytes(utf8, &n, NULL);
	if (!s)
		return 0;
	uint64_t k = lang_key(s, n);
	free(s);
	return k;
}

#include <ctype.h>
/* "90% with" is prose. Keep isolated conversions such as "% d", widths,
 * and all codes without a preceding digit. A word may start with an
 * accented letter (UTF-8 in the editor, game bytes at runtime). */
static bool percent_in_prose(const char *start, const char *pct)
{
	if (pct == start || pct[-1] < '0' || pct[-1] > '9' || pct[1] != ' ')
		return false;
	const unsigned char *word = (const unsigned char *)pct + 2;
	return (isalpha(word[0]) || word[0] >= 128)
	    && (isalpha(word[1]) || word[1] >= 128);
}

/* The format codes in order, as RQ MOD compares them (%d, %s; %% none). */
static char next_code(const char *start, const char **pp, bool prose)
{
	const char *p = *pp;
	while (*p) {
		if (*p++ != '%')
			continue;
		if (*p == '%') {
			p++;
			continue;
		}
		if (prose && percent_in_prose(start, p - 1))
			continue;
		const char *x = p;
		while (*x && strchr("-+ #0123456789.", *x))
			x++;
		if ((*x >= 'a' && *x <= 'z') || (*x >= 'A' && *x <= 'Z')) {
			*pp = x + 1;
			return *x;
		}
	}
	*pp = p;
	return 0;
}

static bool compare_codes(const char *a, const char *b, bool prose)
{
	const char *sa = a, *sb = b;
	for (;;) {
		char ca = next_code(sa, &a, prose), cb = next_code(sb, &b, prose);
		if (ca != cb)
			return false;
		if (!ca)
			return true;
	}
}

bool lang_same_codes(const char *a, const char *b)
{
	return compare_codes(a, b, false) || compare_codes(a, b, true);
}

bool lang_has_words(const char *s)
{
	for (; *s; s++)
		if ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z'))
			return true;
	return false;
}

static char *to_utf8(const char *sjis, size_t n)
{
	char *u = rq_sjis2utf(sjis, n);
	return u ? u : xstrdup("");
}

/* ---- the look-ups ---- */

static uint32_t hash_slot(uint64_t key, int32_t scene, uint32_t cap)
{
	uint64_t h = key ^ ((uint64_t)(uint32_t)scene * 0x9E3779B97F4A7C15ull);
	return (uint32_t)(h ^ (h >> 32)) & (cap - 1);
}

int lang_text_find(uint64_t key)
{
	if (!L.text_cap)
		return -1;
	for (uint32_t i = hash_slot(key, -1, L.text_cap); L.text_slot[i] >= 0; i = (i + 1) & (L.text_cap - 1))
		if (L.texts[L.text_slot[i]].key == key)
			return L.text_slot[i];
	return -1;
}

int lang_line_find(int scene, uint64_t key)
{
	if (!L.line_cap)
		return -1;
	for (uint32_t i = hash_slot(key, scene, L.line_cap); L.line_slot[i] >= 0; i = (i + 1) & (L.line_cap - 1)) {
		const struct lang_line *l = &L.lines[L.line_slot[i]];
		if (l->key == key && l->scene == scene)
			return L.line_slot[i];
	}
	return -1;
}

static uint32_t pow2_over(int n)
{
	uint32_t c = 1024;
	while (c < (uint32_t)n * 2)
		c <<= 1;
	return c;
}

/* ---- reading ---- */

static int cmp_scene_first(const void *a, const void *b)
{
	const struct lang_scene *x = a, *y = b;
	return x->first_msg - y->first_msg;
}

/* Each function's source file, from the code's FUNC and EOF. */
static int *function_files(struct ain *ain)
{
	int *ff = xmalloc(((size_t)ain->nr_functions + 1) * sizeof *ff);
	for (int f = 0; f <= ain->nr_functions; f++)
		ff[f] = -1;
	int *unfiled = xmalloc(((size_t)ain->nr_functions + 1) * sizeof *unfiled), nun = 0;
	const uint8_t *c = ain->code;
	size_t size = ain->code_size;
	for (size_t p = 0; p + 2 <= size; ) {
		int op = c[p] | c[p + 1] << 8;
		if (op >= NR_OPCODES)
			break;
		int width = instruction_width(op);
		if (width <= 0 || p + (size_t)width > size)
			break;
		const uint8_t *arg = c + p + 2;
		int32_t v = (int32_t)(arg[0] | arg[1] << 8 | arg[2] << 16 | (uint32_t)arg[3] << 24);
		if (op == FUNC && v >= 0 && v < ain->nr_functions && nun < ain->nr_functions + 1)
			unfiled[nun++] = v;
		else if (op == _EOF) {
			for (int k = 0; k < nun; k++)
				ff[unfiled[k]] = v >= 0 && v < ain->nr_filenames ? v : -1;
			nun = 0;
		}
		p += (size_t)width;
	}
	free(unfiled);
	return ff;
}

int lang_scene_of_function(int fn);

static const char *fn_name(struct ain *ain, int fn)
{
	if (fn < 0 || fn >= L.nfn)
		return "";
	if (!L.fn_names[fn])
		L.fn_names[fn] = to_utf8(ain->functions[fn].name, strlen(ain->functions[fn].name));
	return L.fn_names[fn];
}

const struct lang_stats *lang_read(void)
{
	if (L.tried)
		return &L.s;
	L.tried = true;
	if (!G.code[0]) {
		snprintf(L.s.error, sizeof L.s.error, "the game has no code (.ain)");
		return &L.s;
	}
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	char name[300];
	snprintf(name, sizeof name, "%s.ain", G.code);
	char *path = join(G.dir, name);
	int err = 0;
	struct ain *ain = ain_open(path, &err);
	free(path);
	if (!ain) {
		snprintf(L.s.error, sizeof L.s.error, "%.200s does not read (%s)", name, ain_strerror(err));
		return &L.s;
	}
	struct rq_texts_walk w;
	if (!rq_texts_walk_code(ain, &w)) {
		snprintf(L.s.error, sizeof L.s.error, "%.200s's code could not be walked", name);
		ain_free(ain);
		return &L.s;
	}
	int *ff = function_files(ain);
	L.nfn = ain->nr_functions;
	L.fn_names = xcalloc((size_t)L.nfn + 1, sizeof *L.fn_names);
	L.nfiles = ain->nr_filenames;
	L.files = xcalloc((size_t)L.nfiles + 1, sizeof *L.files);
	for (int i = 0; i < L.nfiles; i++)
		L.files[i] = to_utf8(ain->filenames[i], strlen(ain->filenames[i]));

	/* The scenes: each function that holds a line, in the order of its first line. */
	L.scene_of_fn = xmalloc(((size_t)L.nfn + 1) * sizeof *L.scene_of_fn);
	for (int f = 0; f <= L.nfn; f++)
		L.scene_of_fn[f] = -1;
	int nscenes = 0, outside = 0;
	for (int i = 0; i < ain->nr_messages; i++) {
		int f = w.msg_fn[i];
		if (f < 0 || f >= L.nfn) {
			outside++;
			continue;
		}
		if (L.scene_of_fn[f] < 0)
			L.scene_of_fn[f] = nscenes++;
	}
	L.scenes = xcalloc((size_t)nscenes + 1, sizeof *L.scenes);
	for (int f = 0; f < L.nfn; f++) {
		int s = L.scene_of_fn[f];
		if (s < 0)
			continue;
		L.scenes[s].fn = f;
		L.scenes[s].first_msg = ain->nr_messages;
	}
	for (int i = 0; i < ain->nr_messages; i++) {
		int f = w.msg_fn[i];
		if (f < 0 || f >= L.nfn)
			continue;
		struct lang_scene *sc = &L.scenes[L.scene_of_fn[f]];
		if (i < sc->first_msg)
			sc->first_msg = i;
		sc->n++;
	}
	qsort(L.scenes, (size_t)nscenes, sizeof *L.scenes, cmp_scene_first);
	L.nscenes = nscenes;
	int at = 0;
	for (int s = 0; s < nscenes; s++) {
		struct lang_scene *sc = &L.scenes[s];
		L.scene_of_fn[sc->fn] = s;
		sc->name = fn_name(ain, sc->fn);
		int file = ff[sc->fn];
		sc->file = file >= 0 ? L.files[file] : "";
		sc->first = at;
		at += sc->n;
		sc->n = 0;
		sc->scene = -1;
	}
	L.nlines = at;
	L.lines = xcalloc((size_t)at + 1, sizeof *L.lines);
	L.line_cap = pow2_over(at);
	L.line_slot = xmalloc(L.line_cap * sizeof *L.line_slot);
	memset(L.line_slot, 0xff, L.line_cap * sizeof *L.line_slot);
	for (int i = 0; i < ain->nr_messages; i++) {
		int f = w.msg_fn[i];
		if (f < 0 || f >= L.nfn)
			continue;
		struct lang_scene *sc = &L.scenes[L.scene_of_fn[f]];
		struct lang_line *l = &L.lines[sc->first + sc->n++];
		struct string *m = ain->messages[i];
		l->msg = i;
		l->scene = L.scene_of_fn[f];
		l->key = m ? lang_key(m->text, (size_t)m->size) : lang_key("", 0);
		l->en = m ? to_utf8(m->text, (size_t)m->size) : xstrdup("");
		l->page = 0;
		l->face = 0;
		l->words = lang_has_words(l->en);
		int first = lang_line_find(l->scene, l->key);
		l->same_as = first;
		if (first < 0) {
			uint32_t k = hash_slot(l->key, l->scene, L.line_cap);
			while (L.line_slot[k] >= 0)
				k = (k + 1) & (L.line_cap - 1);
			L.line_slot[k] = (int)(l - L.lines);
			sc->keys++;
			L.s.keys++;
			if (l->words)
				sc->to_do++;
		}
	}

	/* The texts: each string shown somewhere, by key; its places that are names counted apart. */
	int cap = 1024;
	L.texts = xmalloc((size_t)cap * sizeof *L.texts);
	L.text_cap = pow2_over(w.nsites);
	L.text_slot = xmalloc(L.text_cap * sizeof *L.text_slot);
	memset(L.text_slot, 0xff, L.text_cap * sizeof *L.text_slot);
	for (int i = 0; i < w.nsites; i++) {
		const struct rq_text_site *st = &w.sites[i];
		if (st->why != RQ_WHY_SHOWN || st->orig < 0 || st->orig >= ain->nr_strings)
			continue;
		struct string *s = ain->strings[st->orig];
		uint64_t key = lang_key(s->text, (size_t)s->size);
		int t = lang_text_find(key);
		if (t < 0) {
			if (L.ntexts == cap) {
				cap *= 2;
				L.texts = xrealloc(L.texts, (size_t)cap * sizeof *L.texts);
			}
			t = L.ntexts++;
			struct lang_text *x = &L.texts[t];
			memset(x, 0, sizeof *x);
			x->key = key;
			x->en = to_utf8(s->text, (size_t)s->size);
			x->fn = st->fn;
			x->fn_name = fn_name(ain, st->fn);
			int file = st->fn >= 0 && st->fn < L.nfn ? ff[st->fn] : -1;
			x->file = file >= 0 ? L.files[file] : "";
			x->words = lang_has_words(x->en);
			uint32_t k = hash_slot(key, -1, L.text_cap);
			while (L.text_slot[k] >= 0)
				k = (k + 1) & (L.text_cap - 1);
			L.text_slot[k] = t;
		}
		L.texts[t].places++;
	}
	for (int i = 0; i < w.nsites; i++) {
		const struct rq_text_site *st = &w.sites[i];
		if (st->why == RQ_WHY_SHOWN || st->orig < 0 || st->orig >= ain->nr_strings)
			continue;
		struct string *s = ain->strings[st->orig];
		int t = lang_text_find(lang_key(s->text, (size_t)s->size));
		if (t >= 0)
			L.texts[t].elsewhere++;
	}
	for (int t = 0; t < L.ntexts; t++)
		if (L.texts[t].words)
			L.s.texts_to_do++;

	L.s.read = true;
	L.s.scenes = L.nscenes;
	L.s.lines = L.nlines;
	L.s.outside = outside;
	L.s.texts = L.ntexts;
	for (int s = 0; s < L.nscenes; s++)
		L.s.lines_to_do += L.scenes[s].to_do;
	L.s.shown = w.shown;
	L.s.names = w.names;
	L.s.places = w.nsites;
	int nmsg = ain->nr_messages;
	free(ff);
	rq_texts_walk_free(&w);
	ain_free(ain);
	L.s.ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000.0;

	/* The game's scenes' pages and faces, where scenes.c reads them (the same messages). */
	if (scenes_in_profile()) {
		const struct scene_stats *ss = scenes_read();
		if (ss && ss->read) {
			int *line_of = xmalloc(((size_t)nmsg + 1) * sizeof *line_of);
			for (int i = 0; i <= nmsg; i++)
				line_of[i] = -1;
			for (int i = 0; i < L.nlines; i++)
				if (L.lines[i].msg >= 0 && L.lines[i].msg < nmsg)
					line_of[L.lines[i].msg] = i;
			const struct scene_line *sl = scene_lines();
			for (int i = 0; i < scenes_count(); i++) {
				const struct scene_info *si = scene_get(i);
				int s = lang_scene_of_function(si->fn);
				if (s >= 0)
					L.scenes[s].scene = i;
				for (int k = 0; k < si->lines; k++) {
					const struct scene_line *x = &sl[si->first_line + k];
					int li = x->msg >= 0 && x->msg < nmsg ? line_of[x->msg] : -1;
					if (li >= 0) {
						L.lines[li].page = x->page;
						L.lines[li].face = x->face;
					}
				}
			}
			free(line_of);
		}
	}
	return &L.s;
}

int lang_nscenes(void) { return L.nscenes; }
const struct lang_scene *lang_scene(int i) { return i >= 0 && i < L.nscenes ? &L.scenes[i] : NULL; }
int lang_nlines(void) { return L.nlines; }
const struct lang_line *lang_line(int i) { return i >= 0 && i < L.nlines ? &L.lines[i] : NULL; }
int lang_ntexts(void) { return L.ntexts; }
const struct lang_text *lang_text(int i) { return i >= 0 && i < L.ntexts ? &L.texts[i] : NULL; }

int lang_scene_find(const char *name)
{
	for (int i = 0; i < L.nscenes; i++)
		if (!strcmp(L.scenes[i].name, name))
			return i;
	return -1;
}

int lang_scene_of_function(int fn)
{
	return fn >= 0 && fn < L.nfn ? L.scene_of_fn[fn] : -1;
}

void lang_key_hex(uint64_t key, char out[17])
{
	snprintf(out, 17, "%016llx", (unsigned long long)key);
}

bool lang_key_parse(const char *s, uint64_t *key)
{
	if (!s || strlen(s) != 16)
		return false;
	uint64_t v = 0;
	for (int i = 0; i < 16; i++) {
		char c = s[i];
		int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
		if (d < 0)
			return false;
		v = v << 4 | (uint64_t)d;
	}
	*key = v;
	return true;
}

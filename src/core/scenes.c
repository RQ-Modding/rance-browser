/* The game's scenes, for the Events tab: each function of the game's code that opens the message
 * window (a call of a command the profile's "scene" lines mark begin, Rance Quest's ADVON) read as
 * the game shows it: pages of text with the frame before them (a face and a name, or the narration's),
 * the pictures, music and sounds it puts up, a choice's rows, the commands the profile does not name
 * with their arguments, and the code around them (a test with its branches, a loop, a switch) as the
 * code writes it.
 *
 * code.c keeps each scene's code when it reads the .ain. Here a scene is walked with a stack of values,
 * each instruction taking and giving as libsys4's table says: a value is a number, a text, a variable,
 * a call's answer or an expression written out ("Ｃ性別(◆ＡＡ, -1) == 2"). A statement it cannot read
 * shows as "(code)" with the instruction, never a guess. The list of scenes (their pages and lines, for
 * the search) is read once over every scene's code; a scene's steps when it is picked. Nothing is
 * written. */
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"

#include "core.h"

/* ---- the profile's scene lines ---- */

#define MAX_CMDS 128

static struct {
	bool tried;
	struct scene_stats s;
	struct scene_cmd cmds[MAX_CMDS];
	int ncmds;
	int *cmd_of;            /* per function: its scene line, or -1 */
	int plate_fn, plate_face, plate_name;   /* the plate command, its face's and name's slots */
	struct scene_info *scenes;
	int n;
	struct scene_line *lines;
	int nlines;
	/* the faces' plates, made when first asked */
	struct { int32_t face; char *name; } *plates;
	int nplates;
	bool plates_made;
} S;

static int at32(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

static char *fmt(const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	char *s = xmalloc(n + 1);
	va_start(ap, f);
	vsnprintf(s, n + 1, f, ap);
	va_end(ap);
	return s;
}

/* "scene COMMAND STEP [ROLES [OPTIONS]]": ROLES and OPTIONS each words split by spaces. */
static void read_cmds(void)
{
	const struct profile *p = G.prof;
	struct ain *ain = code_ain();
	S.cmd_of = xmalloc((ain->nr_functions + 1) * sizeof *S.cmd_of);
	for (int f = 0; f <= ain->nr_functions; f++)
		S.cmd_of[f] = -1;
	S.plate_fn = -1;
	for (int l = 0; p && l < p->ndata && S.ncmds < MAX_CMDS; l++) {
		const struct prof_line *pl = &p->data[l];
		if (strcmp(pl->key, "scene") || pl->n < 2)
			continue;
		int fn = code_function(pl->v[0]);
		if (fn < 0)
			continue;   /* a command this game's code lacks */
		struct scene_cmd *c = &S.cmds[S.ncmds];
		memset(c, 0, sizeof *c);
		c->name = pl->v[0];
		c->step = pl->v[1];
		c->fn = fn;
		for (int k = 2; k < pl->n && k < 4; k++) {
			char *copy = xstrdup(pl->v[k]);
			for (char *w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
				if (k == 2 && c->nroles < SCENE_MAX_ROLES)
					c->roles[c->nroles++] = xstrdup(strcmp(w, "-") ? w : "");
				else if (k == 3 && c->nopts < 4)
					c->opts[c->nopts++] = xstrdup(w);
			}
			free(copy);
		}
		S.cmd_of[fn] = S.ncmds;
		if (!strcmp(c->step, "plate")) {
			S.plate_fn = fn;
			S.plate_face = scene_role(c, "face");
			S.plate_name = scene_role(c, "name");
		}
		S.ncmds++;
	}
}

int scene_role(const struct scene_cmd *c, const char *role)
{
	for (int k = 0; c && k < c->nroles; k++)
		if (!strcmp(c->roles[k], role))
			return k;
	return -1;
}

bool scene_opt(const struct scene_cmd *c, const char *opt)
{
	for (int k = 0; c && k < c->nopts; k++)
		if (!strcmp(c->opts[k], opt))
			return true;
	return false;
}

const struct scene_cmd *scene_cmd(int c)
{
	return c >= 0 && c < S.ncmds ? &S.cmds[c] : NULL;
}

static bool is_step(int fn, const char *step)
{
	return fn >= 0 && S.cmd_of[fn] >= 0 && !strcmp(S.cmds[S.cmd_of[fn]].step, step);
}

/* A command that ends a page: waits for a click (A), or shows it without (B). */
static bool ends_page(int fn)
{
	return is_step(fn, "wait") || is_step(fn, "show");
}

/* ---- the list ---- */

/* A frame's face, when its arguments are each one push of a constant (セリフ(2000, "")): the push
 * of its face argument, counted back from the call; else -1. */
static int32_t frame_face(int fn, const int *ops, const int32_t *args, int nback)
{
	const struct scene_cmd *c = &S.cmds[S.cmd_of[fn]];
	int face = scene_role(c, "face");
	int n = code_ain()->functions[fn].nr_args;
	if (face < 0 || n > nback)
		return face < 0 ? 0 : -1;
	for (int k = 0; k < n; k++) {
		int op = ops[nback - n + k];
		if (op != PUSH && op != S_PUSH && op != F_PUSH)
			return -1;
	}
	return ops[nback - n + face] == PUSH ? args[nback - n + face] : -1;
}

/* One pass over a scene's code: its text's messages with their pages (a page ends at a wait) and
 * their frames' faces. */
static void list_scene(struct scene_info *si, const uint8_t *code, uint32_t size)
{
	int page = 1;
	bool text = false;
	int32_t face = 0;
	enum { BACK = 8 };
	int ops[BACK];
	int32_t args[BACK];
	int nback = 0;
	si->first_line = S.nlines;
	for (uint32_t p = 0; p + 2 <= size; ) {
		int op = code[p] | code[p + 1] << 8;
		if (op >= NR_OPCODES)
			break;
		int width = instruction_width(op);
		if (width <= 0 || p + (uint32_t)width > size)
			break;
		if (op == _MSG) {
			S.lines = xrealloc(S.lines, (S.nlines + 1) * sizeof *S.lines);
			S.lines[S.nlines++] = (struct scene_line){ at32(code + p + 2), page, face };
			text = true;
		} else if (op == CALLFUNC) {
			int fn = at32(code + p + 2);
			if (ends_page(fn)) {
				page++;
				text = false;
			} else if (is_step(fn, "say") || is_step(fn, "think") || is_step(fn, "narrate")) {
				face = frame_face(fn, ops, args, nback);
			}
		}
		/* the last instructions, for a frame's arguments */
		if (nback == BACK) {
			memmove(ops, ops + 1, (BACK - 1) * sizeof *ops);
			memmove(args, args + 1, (BACK - 1) * sizeof *args);
			nback--;
		}
		ops[nback] = op;
		args[nback] = instructions[op].nr_args ? at32(code + p + 2) : 0;
		nback++;
		p += (uint32_t)width;
	}
	si->pages = page - 1 + (text ? 1 : 0);
	si->lines = S.nlines - si->first_line;
}

bool scenes_in_profile(void)
{
	const struct profile *p = G.prof;
	for (int l = 0; p && l < p->ndata; l++)
		if (!strcmp(p->data[l].key, "scene") && p->data[l].n >= 2 && !strcmp(p->data[l].v[1], "begin"))
			return true;
	return false;
}

const struct scene_stats *scenes_read(void)
{
	if (S.tried)
		return &S.s;
	S.tried = true;
	const struct code_stats *cs = code_read();
	if (!cs->read) {
		snprintf(S.s.error, sizeof S.s.error, "%s", cs->error[0] ? cs->error : "the game has no code to read");
		return &S.s;
	}
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	read_cmds();
	S.s.commands = S.ncmds;
	int n = code_nscenes();
	S.scenes = xcalloc(n ? n : 1, sizeof *S.scenes);
	struct ain *ain = code_ain();
	for (int i = 0; i < n; i++) {
		struct scene_info *si = &S.scenes[S.n];
		uint32_t base, size;
		const uint8_t *code = code_scene(i, &si->fn, &base, &size, &si->file);
		if (!code)
			continue;
		si->name = ain->functions[si->fn].name;
		list_scene(si, code, size);
		S.s.pages += si->pages;
		S.n++;
	}
	S.s.read = true;
	S.s.scenes = S.n;
	S.s.lines = S.nlines;
	S.s.ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000;
	S.s.mb = cs->scene_mb + ((double)S.nlines * sizeof *S.lines + (double)S.n * sizeof *S.scenes) / (1024 * 1024);
	return &S.s;
}

int scenes_count(void)
{
	scenes_read();
	return S.n;
}

const struct scene_info *scene_get(int i)
{
	return i >= 0 && i < S.n ? &S.scenes[i] : NULL;
}

const struct scene_line *scene_lines(void)
{
	return S.lines;
}

/* A text in the place of the game's for each message the steps read (RQ Scene Editor's translation),
 * or NULL. */
static const char *(*text_hook)(int msg, void *ud);
static void *text_hook_ud;

void scenes_set_text(const char *(*text)(int msg, void *ud), void *ud)
{
	text_hook = text;
	text_hook_ud = ud;
}

static const char *step_message(int msg)
{
	const char *t = text_hook ? text_hook(msg, text_hook_ud) : NULL;
	return t ? t : scene_message(msg);
}

const char *scene_message(int msg)
{
	struct ain *ain = code_ain();
	return ain && msg >= 0 && msg < ain->nr_messages ? ain->messages[msg]->text : "";
}

int scene_find(const char *name)
{
	scenes_read();
	for (int i = 0; i < S.n; i++)
		if (!strcmp(S.scenes[i].name, name))
			return i;
	return -1;
}

int scene_callers(int i, int *out, int max)
{
	const struct scene_info *si = scene_get(i);
	return si ? code_callers(si->fn, out, max) : 0;
}

const char *scene_plate(int32_t face)
{
	if (!S.plates_made) {
		S.plates_made = true;
		if (S.plate_fn >= 0 && S.plate_face >= 0 && S.plate_name >= 0) {
			int n = code_ncalls(S.plate_fn);
			S.plates = xcalloc(n ? n : 1, sizeof *S.plates);
			for (int k = 0; k < n; k++) {
				int32_t f;
				if (!code_call_int(S.plate_fn, k, S.plate_face, &f))
					continue;
				S.plates[S.nplates].face = f;
				S.plates[S.nplates].name = code_call_text(S.plate_fn, k, S.plate_name);
				S.nplates++;
			}
		}
	}
	for (int k = 0; k < S.nplates; k++)
		if (S.plates[k].face == face)
			return S.plates[k].name;
	return NULL;
}

/* ---- a scene's steps ---- */

enum { V_CODE, V_INT, V_FLOAT, V_STR, V_VAR, V_LPAGE, V_GPAGE, V_SPAGE, V_PAD, V_CALL, V_DONE };

/* A value on the walk's stack. */
struct val {
	int kind;
	int32_t v;              /* V_INT, V_FLOAT's bits, V_STR's string */
	char *s;                /* V_VAR's name, V_CODE's expression (NULL: "(code)"), V_CALL's text */
	bool op;                /* an operation: in parentheses inside another */
	/* V_CALL: the call, shown as a step when its answer is dropped */
	int fn;
	struct scene_val *args;
	int nargs;
};

enum { B_IF, B_ELSE, B_LOOP, B_SWITCH, B_CASE };

struct blk {
	int kind;
	uint32_t end;           /* the address after it */
	uint32_t top;           /* B_LOOP: its first address */
	uint32_t cont;          /* B_LOOP: a for's step (where a continue goes), or 0 */
	char *inc;              /* B_LOOP: a for's step as code, or NULL */
	int step;               /* B_LOOP: its step (for "while") */
	int sw;                 /* B_SWITCH: its switch */
	bool cased;             /* B_SWITCH: a case met */
};

#define MAX_DEPTH 64

struct sw {
	struct ain *ain;
	const struct ain_function *f;
	const uint8_t *code;
	uint32_t base, size;
	struct val *st;
	int depth, cap;
	struct blk blocks[MAX_DEPTH];
	int nb;
	struct scene_doc *d;
	int capsteps;
	/* the page being written */
	char *text;
	size_t tlen, tcap;
	bool has_text;
	int msg0, msg1;
	int frame;              /* the step of the last frame (say, think, narrate), or -1 */
	int page;               /* the page number: 1 + the waits before */
	/* the loops: each backward jump's target and the address after the jump; a for's step from inc to
	   body (its jump back to top just before body), the jump over it at inc - 6 */
	struct { uint32_t top, end, inc, body; } *loops;
	int nloops;
	/* "a && b" and "a || b": each test that jumps to the same tail ("PUSH 1; JUMP L2; L1: PUSH 0"), its
	   operands' texts until the tail is met */
	struct logic { uint32_t to; bool or; char **parts; int n; } *logic;
	int nlogic;
	/* "c ? a : b" inside an expression: "c IFZ else; a; JUMP end; else: b; end:" with values under it */
	struct tern { uint32_t els, end; char *cond, *a; } terns[16];
	int nterns;
};

static const char *vtext(struct sw *w, const struct val *v, char *buf, size_t n)
{
	switch (v->kind) {
	case V_INT: snprintf(buf, n, "%d", v->v); return buf;
	case V_FLOAT: {
		union { int32_t i; float f; } u = { .i = v->v };
		snprintf(buf, n, "%g", (double)u.f);
		return buf;
	}
	case V_STR:
		snprintf(buf, n, "\"%s\"", v->v >= 0 && v->v < w->ain->nr_strings ? w->ain->strings[v->v]->text : "");
		return buf;
	case V_VAR:
	case V_CALL:
		return v->s ? v->s : "(code)";
	case V_CODE:
		return v->s ? v->s : "(code)";
	}
	return "(code)";
}

/* The value's text, in parentheses when it is an operation. */
static char *vdup(struct sw *w, const struct val *v, bool paren)
{
	char buf[1024];
	const char *t = vtext(w, v, buf, sizeof buf);
	return paren && v->op ? fmt("(%s)", t) : xstrdup(t);
}

static void val_free(struct val *v)
{
	free(v->s);
	for (int k = 0; k < v->nargs; k++)
		free(v->args[k].text);
	free(v->args);
	memset(v, 0, sizeof *v);
}

static void push(struct sw *w, struct val v)
{
	if (w->depth == w->cap) {
		w->cap = w->cap ? w->cap * 2 : 64;
		w->st = xrealloc(w->st, w->cap * sizeof *w->st);
	}
	w->st[w->depth++] = v;
}

static void push_int(struct sw *w, int kind, int32_t v)
{
	push(w, (struct val){ .kind = kind, .v = v });
}

static void push_code(struct sw *w, char *s, bool op)
{
	push(w, (struct val){ .kind = V_CODE, .s = s, .op = op });
}

/* A copy of a value (a call's answer as its text). */
static struct val copy_of_val(const struct val *v)
{
	return (struct val){ .kind = v->kind == V_CALL ? V_CODE : v->kind, .v = v->v, .s = v->s ? xstrdup(v->s) : NULL,
	                     .op = v->op };
}

/* A copy of the value k below the top (0 the top), "(code)" when the stack is shorter. */
static struct val copy_of(struct sw *w, int k)
{
	if (w->depth <= k)
		return (struct val){ .kind = V_CODE };
	return copy_of_val(&w->st[w->depth - 1 - k]);
}

/* A value the walk did not see, under the stack (pushed by code before the scene's). */
static void shift_in(struct sw *w)
{
	push(w, (struct val){ .kind = V_CODE });
	memmove(w->st + 1, w->st, (w->depth - 1) * sizeof *w->st);
	w->st[0] = (struct val){ .kind = V_CODE };
}

static struct val pop(struct sw *w)
{
	if (w->depth > 0)
		return w->st[--w->depth];
	return (struct val){ .kind = V_CODE };
}

static void drop(struct sw *w, int n)
{
	for (int i = 0; i < n; i++) {
		struct val v = pop(w);
		val_free(&v);
	}
}

static void clear_stack(struct sw *w)
{
	drop(w, w->depth);
}

static const char *local_name(struct sw *w, int k)
{
	return k >= 0 && k < w->f->nr_vars ? w->f->vars[k].name : NULL;
}

static const char *global_name(struct sw *w, int g)
{
	return g >= 0 && g < w->ain->nr_globals ? w->ain->globals[g].name : NULL;
}

static const char *member_name(struct sw *w, int m)
{
	int st = w->f->struct_type;
	if (st < 0 || st >= w->ain->nr_structures || m < 0 || m >= w->ain->structures[st].nr_members)
		return NULL;
	return w->ain->structures[st].members[m].name;
}

static void push_var(struct sw *w, const char *name)
{
	push(w, (struct val){ .kind = name ? V_VAR : V_CODE, .s = name ? xstrdup(name) : NULL });
}

/* A variable of a page and an index: a local, a global, a member, or an array's element. */
static void push_ref(struct sw *w, struct val page, struct val idx)
{
	if (page.kind == V_LPAGE && idx.kind == V_INT)
		push_var(w, local_name(w, idx.v));
	else if (page.kind == V_GPAGE && idx.kind == V_INT)
		push_var(w, global_name(w, idx.v));
	else if (page.kind == V_SPAGE && idx.kind == V_INT)
		push_var(w, member_name(w, idx.v));
	else if (page.kind == V_VAR || (page.kind == V_CODE && page.s)) {
		char *a = vdup(w, &page, true), *b = vdup(w, &idx, false);
		push(w, (struct val){ .kind = V_VAR, .s = fmt("%s[%s]", a, b) });
		free(a);
		free(b);
	} else {
		push_code(w, NULL, false);
	}
	val_free(&page);
	val_free(&idx);
}

static void binop(struct sw *w, const char *op)
{
	struct val b = pop(w), a = pop(w);
	char *x = vdup(w, &a, true), *y = vdup(w, &b, true);
	bool known = !(a.kind == V_CODE && !a.s) && !(b.kind == V_CODE && !b.s);
	push_code(w, known ? fmt("%s %s %s", x, op, y) : NULL, true);
	free(x);
	free(y);
	val_free(&a);
	val_free(&b);
}

static void unop(struct sw *w, const char *op)
{
	struct val a = pop(w);
	char *x = vdup(w, &a, true);
	bool known = !(a.kind == V_CODE && !a.s);
	push_code(w, known ? fmt("%s%s", op, x) : NULL, false);
	free(x);
	val_free(&a);
}

/* ---- the steps ---- */

static struct scene_step *step_new(struct sw *w, int kind)
{
	if (w->d->n == w->capsteps) {
		w->capsteps = w->capsteps ? w->capsteps * 2 : 64;
		w->d->steps = xrealloc(w->d->steps, w->capsteps * sizeof *w->d->steps);
	}
	struct scene_step *s = &w->d->steps[w->d->n++];
	memset(s, 0, sizeof *s);
	s->kind = kind;
	s->depth = w->nb;
	s->cmd = -1;
	s->fn = -1;
	s->page = w->page;
	s->frame = -1;
	s->wait = -1;
	s->msg0 = s->msg1 = -1;
	return s;
}

/* The last step is a statement the reader could not read. */
static void mark_unread(struct sw *w)
{
	if (w->d->n)
		w->d->steps[w->d->n - 1].unread = true;
	w->d->unread++;
}

static void step_text(struct sw *w, int kind, char *text)
{
	struct scene_step *s = step_new(w, kind);
	s->text = text;
	if (kind == SS_CODE && (text == NULL || strstr(text, "(code") != NULL))
		mark_unread(w);
}

static void text_add(struct sw *w, const char *t)
{
	size_t n = strlen(t);
	if (w->tlen + n + 1 > w->tcap) {
		w->tcap = (w->tlen + n + 1) * 2;
		w->text = xrealloc(w->text, w->tcap);
	}
	memcpy(w->text + w->tlen, t, n + 1);
	w->tlen += n;
	w->has_text = true;
}

/* The page written so far, ended by the wait command (or -1: by another step). */
static void flush_page(struct sw *w, int wait)
{
	if (!w->has_text && wait < 0)
		return;
	struct scene_step *s = step_new(w, SS_PAGE);
	s->text = w->has_text ? xstrdup(w->text) : xstrdup("");
	s->frame = w->frame;
	s->wait = wait;
	s->msg0 = w->msg0;
	s->msg1 = w->msg1;
	if (w->frame >= 0) {
		struct scene_step *f = &w->d->steps[w->frame];
		f->used = true;
		s->cmd = f->cmd;
		s->fn = f->fn;
	}
	w->tlen = 0;
	if (w->text)
		w->text[0] = 0;
	w->has_text = false;
	w->msg0 = w->msg1 = -1;
}

/* A value as a step's argument. */
static void val_arg(struct sw *w, const struct val *v, struct scene_val *out)
{
	char buf[1024];
	memset(out, 0, sizeof *out);
	switch (v->kind) {
	case V_INT: out->kind = SV_INT; out->v = v->v; break;
	case V_FLOAT: out->kind = SV_FLOAT; out->v = v->v; break;
	case V_STR:
		out->kind = SV_STR;
		out->v = v->v;
		out->text = xstrdup(v->v >= 0 && v->v < w->ain->nr_strings ? w->ain->strings[v->v]->text : "");
		return;
	case V_VAR: out->kind = SV_VAR; break;
	case V_PAD: out->kind = SV_PAD; out->text = xstrdup(""); return;
	default: out->kind = SV_CODE; break;
	}
	out->text = xstrdup(vtext(w, v, buf, sizeof buf));
}

/* A text as code writes it: its line breaks and quotes escaped. */
static char *escaped(const char *t)
{
	size_t n = 0;
	for (const char *c = t; *c; c++)
		n += *c == '\n' || *c == '\t' || *c == '"' || *c == '\\' ? 2 : 1;
	char *s = xmalloc(n + 1), *o = s;
	for (const char *c = t; *c; c++) {
		if (*c == '\n' || *c == '\t' || *c == '"' || *c == '\\') {
			*o++ = '\\';
			*o++ = *c == '\n' ? 'n' : *c == '\t' ? 't' : *c;
		} else {
			*o++ = *c;
		}
	}
	*o = 0;
	return s;
}

/* A call's text: NAME(ARG, ...), a reference's padding left out. */
static char *call_text(struct sw *w, const char *name, const struct scene_val *a, int n)
{
	size_t cap = strlen(name) + 3, len = 0;
	for (int k = 0; k < n; k++)
		cap += strlen(a[k].text) + 4;
	char *s = xmalloc(cap);
	len = (size_t)sprintf(s, "%s(", name);
	bool first = true;
	for (int k = 0; k < n; k++) {
		if (a[k].kind == SV_PAD)
			continue;
		if (a[k].kind == SV_STR) {
			char *e = escaped(a[k].text);
			cap += strlen(e);
			s = xrealloc(s, cap);
			len += (size_t)sprintf(s + len, "%s\"%s\"", first ? "" : ", ", e);
			free(e);
		} else {
			len += (size_t)sprintf(s + len, "%s%s", first ? "" : ", ", a[k].text);
		}
		first = false;
	}
	sprintf(s + len, ")");
	return s;
}

/* The top n values as arguments, the first deepest. */
static struct scene_val *take_args(struct sw *w, int n)
{
	struct scene_val *a = xcalloc(n ? n : 1, sizeof *a);
	int have = w->depth < n ? w->depth : n;
	for (int k = 0; k < n - have; k++) {
		a[k].kind = SV_CODE;
		a[k].text = xstrdup("(code)");
	}
	for (int k = 0; k < have; k++)
		val_arg(w, &w->st[w->depth - have + k], &a[n - have + k]);
	drop(w, have);
	return a;
}

/* A call shown as a step: a command of the profile's (a page's frame, a picture, music), else a call. */
static void call_step(struct sw *w, int fn, struct scene_val *args, int nargs, char *text, char *into)
{
	int c = fn >= 0 ? S.cmd_of[fn] : -1;
	const struct scene_cmd *cmd = scene_cmd(c);
	if (cmd && !strcmp(cmd->step, "text")) {
		/* a text a function gives, in the page's line */
		const char *t = nargs ? args[0].text : "";
		if (nargs && args[0].kind == SV_STR)
			text_add(w, t);
		else {
			char *v = fmt("{%s}", t);
			text_add(w, v);
			free(v);
		}
		goto done;
	}
	if (cmd && !strcmp(cmd->step, "br")) {
		text_add(w, "\n");
		goto done;
	}
	if (cmd && (!strcmp(cmd->step, "wait") || !strcmp(cmd->step, "show"))) {
		flush_page(w, c);
		w->page++;
		goto done;
	}
	flush_page(w, -1);
	struct scene_step *s = step_new(w, cmd ? SS_STEP : SS_CALL);
	s->cmd = c;
	s->fn = fn;
	s->args = args;
	s->nargs = nargs;
	s->text = text;
	s->into = into;
	if (cmd && (!strcmp(cmd->step, "say") || !strcmp(cmd->step, "think") || !strcmp(cmd->step, "narrate")))
		w->frame = (int)(s - w->d->steps);
	return;
done:
	for (int k = 0; k < nargs; k++)
		free(args[k].text);
	free(args);
	free(text);
	free(into);
}

static void settle(struct sw *w);

static void call_func(struct sw *w, int fn)
{
	const struct ain_function *f = &w->ain->functions[fn];
	int n = f->nr_args;
	struct scene_val *args = take_args(w, n);
	char *text = call_text(w, f->name, args, n);
	if (f->return_type.data == AIN_VOID) {
		call_step(w, fn, args, n, text, NULL);
		settle(w);
		return;
	}
	push(w, (struct val){ .kind = V_CALL, .s = text, .fn = fn, .args = args, .nargs = n });
}

/* At a statement's end: nothing on the stack belongs to the next one (unless an expression is pending). */
static void settle(struct sw *w)
{
	if (!w->nterns && !w->nlogic)
		clear_stack(w);
}

/* A value dropped: a call whose answer is not used is a step. A call's answer or an assignment's
 * dropped ends a statement; another value (a copy "x++" leaves) does not. */
static void drop_top(struct sw *w)
{
	struct val v = pop(w);
	bool ends = v.kind == V_CALL || v.kind == V_DONE;
	if (v.kind == V_CALL)
		call_step(w, v.fn, v.args, v.nargs, v.s, NULL);
	else
		val_free(&v);
	if (ends)
		settle(w);
}

/* "target = value": a call kept in a variable is the call's step, else code. */
static void assign(struct sw *w, char *target, const char *op)
{
	struct val v = pop(w);
	if (v.kind == V_CALL && !strcmp(op, "=") && target) {
		call_step(w, v.fn, v.args, v.nargs, v.s, target);
		push(w, (struct val){ .kind = V_DONE });
		return;
	}
	flush_page(w, -1);
	char *x = vdup(w, &v, false);
	step_text(w, SS_CODE, target ? fmt("%s %s %s", target, op, x) : NULL);
	free(x);
	free(target);
	val_free(&v);
	push(w, (struct val){ .kind = V_DONE });   /* the value an assignment leaves, which a POP drops */
}

/* The target the top values (a page and an index, or a reference) name, taken off the stack. */
static char *target_of(struct sw *w, int nvals)
{
	if (nvals == 2) {
		struct val idx = pop(w), page = pop(w);
		push_ref(w, page, idx);
	}
	struct val t = pop(w);
	char *s = t.kind == V_VAR || (t.kind == V_CODE && t.s) ? xstrdup(t.s) : NULL;
	val_free(&t);
	return s;
}

static struct blk *top_block(struct sw *w)
{
	return w->nb ? &w->blocks[w->nb - 1] : NULL;
}

static void block_push(struct sw *w, struct blk b)
{
	if (w->nb < MAX_DEPTH)
		w->blocks[w->nb++] = b;
}

/* The innermost loop or switch, for a break; NULL when none. */
static struct blk *breakable(struct sw *w)
{
	for (int i = w->nb - 1; i >= 0; i--)
		if (w->blocks[i].kind == B_LOOP || w->blocks[i].kind == B_SWITCH)
			return &w->blocks[i];
	return NULL;
}

/* A loop around the innermost one whose start (or for's step) is `to`. */
static bool outer_loop(struct sw *w, uint32_t to)
{
	bool inner = true;
	for (int i = w->nb - 1; i >= 0; i--) {
		if (w->blocks[i].kind != B_LOOP)
			continue;
		if (!inner && (w->blocks[i].top == to || (w->blocks[i].cont && w->blocks[i].cont == to)))
			return true;
		inner = false;
	}
	return false;
}

static struct blk *loop_of(struct sw *w)
{
	for (int i = w->nb - 1; i >= 0; i--)
		if (w->blocks[i].kind == B_LOOP)
			return &w->blocks[i];
	return NULL;
}

/* An if on the condition: a block up to `to`, or a break out of the loop or switch it leaves. */
static void open_if(struct sw *w, char *cond, uint32_t here, uint32_t to)
{
	flush_page(w, -1);
	struct blk *br = breakable(w);
	if (br && to == br->end) {
		/* "if (!cond) break": a loop's first test is its while */
		struct blk *lp = br->kind == B_LOOP ? br : NULL;
		if (lp && lp->step == w->d->n - 1) {
			struct scene_step *s = &w->d->steps[lp->step];
			free(s->text);
			s->text = lp->inc ? fmt("for (; %s; %s)", cond ? cond : "(code)", lp->inc)
			                  : fmt("while (%s)", cond ? cond : "(code)");
			free(cond);
			return;
		}
		step_text(w, SS_IF, cond ? fmt("!(%s)", cond) : NULL);
		w->d->steps[w->d->n - 1].depth = w->nb;
		struct scene_step *b = step_new(w, SS_BREAK);
		b->depth = w->nb + 1;
		free(cond);
		return;
	}
	if (to <= here) {
		step_text(w, SS_CODE, cond ? fmt("if (%s) goto back", cond) : NULL);
		free(cond);
		return;
	}
	step_text(w, SS_IF, cond ? cond : NULL);
	if (!cond)
		mark_unread(w);
	block_push(w, (struct blk){ .kind = B_IF, .end = to });
}

static char *cond_of(struct sw *w, bool negate)
{
	struct val v = pop(w);
	char *c = NULL;
	if (!(v.kind == V_CODE && !v.s)) {
		char *x = vdup(w, &v, negate);
		c = negate ? fmt("!%s", x) : xstrdup(x);
		free(x);
	}
	val_free(&v);
	return c;
}

static void do_jump(struct sw *w, uint32_t here, uint32_t next, uint32_t to)
{
	if (to == next)
		return;   /* over an if's empty else */
	flush_page(w, -1);
	if (to < next) {
		struct blk *lp = loop_of(w);
		if (lp && (lp->top == to || (lp->cont && lp->cont == to))) {
			if (next != lp->end)
				step_new(w, SS_CONTINUE);
		} else if (outer_loop(w, to)) {
			step_text(w, SS_CONTINUE, xstrdup("continue (the loop around this one)"));
		} else {
			step_text(w, SS_CODE, xstrdup("goto (back)"));
			mark_unread(w);
		}
		return;
	}
	struct blk *br = breakable(w);
	if (br && to == br->end) {
		/* the jump a switch makes when no case is met */
		if (!(br->kind == B_SWITCH && top_block(w) == br && !br->cased))
			step_new(w, SS_BREAK);
		return;
	}
	struct blk *t = top_block(w);
	if (t && t->kind == B_IF && t->end == next && to > next) {
		/* the end of an if's branch, over its else */
		w->nb--;
		struct scene_step *s = step_new(w, SS_ELSE);
		(void)s;
		block_push(w, (struct blk){ .kind = B_ELSE, .end = to });
		return;
	}
	step_text(w, SS_CODE, xstrdup("goto"));
	mark_unread(w);
	(void)here;
}

/* The end of a switch: the furthest a jump between its start and its last case leaves to (the jump
 * after it when no case is met, its cases' breaks), else the function's end. */
static uint32_t switch_end(struct sw *w, int s, uint32_t next)
{
	struct ain_switch *sw = &w->ain->switches[s];
	uint32_t hi = next;
	for (int k = 0; k < sw->nr_cases; k++)
		if (sw->cases[k].address >= 0 && (uint32_t)sw->cases[k].address > hi)
			hi = (uint32_t)sw->cases[k].address;
	if (sw->default_address > 0 && (uint32_t)sw->default_address > hi)
		hi = (uint32_t)sw->default_address;
	uint32_t far = 0;
	for (uint32_t p = next; p < hi && p - w->base + 2 <= w->size; ) {
		const uint8_t *c = w->code + (p - w->base);
		int op = c[0] | c[1] << 8;
		if (op >= NR_OPCODES || instruction_width(op) <= 0)
			break;
		if (op == JUMP) {
			uint32_t to = (uint32_t)at32(c + 2);
			if (to > hi && to > far)
				far = to;
		}
		p += (uint32_t)instruction_width(op);
	}
	return far ? far : w->base + w->size;
}

static void open_switch(struct sw *w, int s, uint32_t next, bool str)
{
	flush_page(w, -1);
	char *x = NULL;
	struct val v = pop(w);
	x = vdup(w, &v, false);
	val_free(&v);
	step_text(w, SS_SWITCH, fmt("switch (%s)", x));
	free(x);
	if (s < 0 || s >= w->ain->nr_switches) {
		mark_unread(w);
		return;
	}
	block_push(w, (struct blk){ .kind = B_SWITCH, .end = switch_end(w, s, next), .sw = s });
	(void)str;
}

/* At a case's address: the case before it closed, this one opened. */
static void case_at(struct sw *w, uint32_t here)
{
	for (int i = w->nb - 1; i >= 0; i--) {
		if (w->blocks[i].kind != B_SWITCH)
			continue;
		struct ain_switch *sw = &w->ain->switches[w->blocks[i].sw];
		bool def = sw->default_address > 0 && (uint32_t)sw->default_address == here;
		char *label = NULL;
		for (int k = 0; k < sw->nr_cases; k++) {
			if (sw->cases[k].address < 0 || (uint32_t)sw->cases[k].address != here)
				continue;
			char *v = sw->case_type == AIN_SWITCH_STRING
			              ? fmt("\"%s\"", sw->cases[k].value >= 0 && sw->cases[k].value < w->ain->nr_strings
			                                  ? w->ain->strings[sw->cases[k].value]->text : "")
			              : fmt("%d", sw->cases[k].value);
			char *l = label ? fmt("%s, %s", label, v) : xstrdup(v);
			free(label);
			free(v);
			label = l;
		}
		if (!label && !def)
			return;
		flush_page(w, -1);
		while (w->nb > i + 1)   /* the case before closed */
			free(w->blocks[--w->nb].inc);
		w->blocks[i].cased = true;
		char *text = label && def ? fmt("case %s, default:", label) : label ? fmt("case %s:", label) : xstrdup("default:");
		free(label);
		step_text(w, SS_CASE, text);
		/* up to the next case, or the switch's end */
		uint32_t end = w->blocks[i].end;
		for (int k = 0; k < sw->nr_cases; k++)
			if (sw->cases[k].address >= 0 && (uint32_t)sw->cases[k].address > here &&
			    (uint32_t)sw->cases[k].address < end)
				end = (uint32_t)sw->cases[k].address;
		if (sw->default_address > 0 && (uint32_t)sw->default_address > here && (uint32_t)sw->default_address < end)
			end = (uint32_t)sw->default_address;
		block_push(w, (struct blk){ .kind = B_CASE, .end = end });
		return;
	}
}

static int op_at(struct sw *w, uint32_t a)
{
	if (a < w->base || a - w->base + 6 > w->size)
		return -1;
	const uint8_t *c = w->code + (a - w->base);
	return c[0] | c[1] << 8;
}

static int32_t arg_at(struct sw *w, uint32_t a)
{
	return at32(w->code + (a - w->base) + 2);
}

/* Whether a test that jumps to `to` is an operand of "&&" (jumping when zero, or) or "||": the code
 * there is "PUSH 1; JUMP to+6; to: PUSH 0" ("&&"), or the same with 0 and 1 the other way ("||"). */
static bool logic_tail(struct sw *w, uint32_t to, bool or)
{
	return to >= w->base + 12 && op_at(w, to) == PUSH && arg_at(w, to) == (or ? 1 : 0) && op_at(w, to - 6) == JUMP &&
	       (uint32_t)arg_at(w, to - 6) == to + 6 && op_at(w, to - 12) == PUSH && arg_at(w, to - 12) == (or ? 0 : 1);
}

static void logic_add(struct sw *w, uint32_t to, bool or, char *part)
{
	int k;
	for (k = 0; k < w->nlogic && w->logic[k].to != to; k++)
		;
	if (k == w->nlogic) {
		w->logic = xrealloc(w->logic, (w->nlogic + 1) * sizeof *w->logic);
		w->logic[w->nlogic++] = (struct logic){ to, or, NULL, 0 };
	}
	struct logic *l = &w->logic[k];
	l->parts = xrealloc(l->parts, (l->n + 1) * sizeof *l->parts);
	l->parts[l->n++] = part;
}

/* At a tail's "PUSH 1": the operands joined, the tail skipped; the address after it, or 0. */
static uint32_t logic_end(struct sw *w, uint32_t here)
{
	for (int k = 0; k < w->nlogic; k++) {
		struct logic *l = &w->logic[k];
		if (l->to != here + 12)
			continue;
		size_t n = 1;
		bool known = true;
		for (int i = 0; i < l->n; i++) {
			n += (l->parts[i] ? strlen(l->parts[i]) : 0) + 6;
			known = known && l->parts[i];
		}
		char *t = NULL;
		if (known) {
			t = xmalloc(n);
			t[0] = 0;
			for (int i = 0; i < l->n; i++) {
				if (i)
					strcat(t, l->or ? " || " : " && ");
				strcat(t, l->parts[i]);
			}
		}
		for (int i = 0; i < l->n; i++)
			free(l->parts[i]);
		free(l->parts);
		*l = w->logic[--w->nlogic];
		push_code(w, t, true);
		return here + 18;
	}
	return 0;
}

/* An array's instruction as its method: "a.Numof()", "a.PushBack(x)". */
static void array_op(struct sw *w, int op)
{
	int nargs = op == A_NUMOF || op == A_ERASE || op == A_SORT ? 1 : op == A_FIND ? 4 : op == A_PUSHBACK ? 1 : 0;
	struct val a[4];
	for (int k = nargs - 1; k >= 0; k--)
		a[k] = pop(w);
	char *arr = op == OBJSWAP ? NULL : target_of(w, 2);
	if (op == OBJSWAP) {
		drop(w, 1);   /* the type */
		char *b = target_of(w, 2), *x = target_of(w, 2);
		flush_page(w, -1);
		step_text(w, SS_CODE, x && b ? fmt("swap(%s, %s)", x, b) : NULL);
		free(x);
		free(b);
		return;
	}
	char *args = xstrdup("");
	/* the rank (A_NUMOF) and a function number (A_SORT, A_FIND) are not shown */
	int shown = op == A_ERASE || op == A_PUSHBACK ? nargs : op == A_FIND ? 3 : 0;
	for (int k = 0; k < shown; k++) {
		char *x = vdup(w, &a[k], false), *t = fmt("%s%s%s", args, k ? ", " : "", x);
		free(x);
		free(args);
		args = t;
	}
	for (int k = 0; k < nargs; k++)
		val_free(&a[k]);
	const char *m = op == A_NUMOF ? "Numof" : op == A_EMPTY ? "Empty" : op == A_ERASE ? "Erase" : op == A_FIND ? "Find"
	              : op == A_PUSHBACK ? "PushBack" : op == A_FREE ? "Free" : "Sort";
	char *text = arr ? fmt("%s.%s(%s)", arr, m, args) : NULL;
	free(arr);
	free(args);
	if (op == A_PUSHBACK || op == A_FREE || op == A_SORT) {
		flush_page(w, -1);
		step_text(w, SS_CODE, text);
	} else {
		push_code(w, text, false);
	}
}

static void walk(struct sw *w);

/* A for loop's step (from its first address to the jump back to the top) as code: "i++". */
static char *for_step(struct sw *w, uint32_t from, uint32_t to)
{
	struct scene_doc d = { 0 };
	struct sw t = { .ain = w->ain, .f = w->f, .code = w->code + (from - w->base), .base = from, .size = to - from,
	                .d = &d, .frame = -1, .page = 1, .msg0 = -1, .msg1 = -1 };
	walk(&t);
	free(t.st);
	free(t.text);
	free(t.loops);
	free(t.logic);
	size_t n = 1;
	for (int k = 0; k < d.n; k++)
		n += (d.steps[k].text ? strlen(d.steps[k].text) : 6) + 2;
	char *s = xmalloc(n);
	s[0] = 0;
	for (int k = 0; k < d.n; k++) {
		if (k)
			strcat(s, ", ");
		strcat(s, d.steps[k].text ? d.steps[k].text : "(code)");
	}
	w->d->unread += d.unread;
	for (int k = 0; k < d.n; k++) {
		free(d.steps[k].text);
		free(d.steps[k].into);
		for (int a = 0; a < d.steps[k].nargs; a++)
			free(d.steps[k].args[a].text);
		free(d.steps[k].args);
	}
	free(d.steps);
	return s;
}

static void unread_op(struct sw *w, int op)
{
	const struct instruction *in = &instructions[op];
	drop(w, in->nr_stack_args);
	for (int i = 0; i < in->nr_stack_out; i++)
		push_code(w, NULL, false);
	if (!in->nr_stack_out) {
		flush_page(w, -1);
		step_text(w, SS_CODE, fmt("(code: %s)", in->name));
	}
	w->d->unread_ops++;
}

static void walk(struct sw *w)
{
	/* the loops: a backward jump's target is a loop's first address. A for loop is "top: test; JUMP
	   body; inc: step; JUMP top; body: ...; JUMP inc; end": its last jump goes back to its step, just
	   after a jump over the step, whose end jumps back to the top. */
	for (uint32_t p = w->base; p - w->base + 2 <= w->size; ) {
		const uint8_t *c = w->code + (p - w->base);
		int op = c[0] | c[1] << 8;
		if (op >= NR_OPCODES || instruction_width(op) <= 0)
			break;
		uint32_t next = p + (uint32_t)instruction_width(op);
		if (op == JUMP) {
			uint32_t to = (uint32_t)at32(c + 2), top = to, inc = 0, body = 0;
			if (to <= p && to >= w->base) {
				if (op_at(w, to - 6) == JUMP) {
					uint32_t b = (uint32_t)arg_at(w, to - 6);
					if (b > to && b <= p && op_at(w, b - 6) == JUMP && (uint32_t)arg_at(w, b - 6) < to - 6 &&
					    (uint32_t)arg_at(w, b - 6) >= w->base) {
						top = (uint32_t)arg_at(w, b - 6);
						inc = to;
						body = b;
					}
				}
				int k;
				for (k = 0; k < w->nloops && w->loops[k].top != top; k++)
					;
				if (k == w->nloops) {
					w->loops = xrealloc(w->loops, (w->nloops + 1) * sizeof *w->loops);
					w->loops[w->nloops++] = (__typeof__(*w->loops)){ top, next, inc, body };
				} else {
					if (next > w->loops[k].end)
						w->loops[k].end = next;
					if (inc) {
						w->loops[k].inc = inc;
						w->loops[k].body = body;
					}
				}
			}
		}
		p = next;
	}
	for (uint32_t p = w->base; p - w->base + 2 <= w->size; ) {
		const uint8_t *c = w->code + (p - w->base);
		int op = c[0] | c[1] << 8;
		if (op >= NR_OPCODES || instruction_width(op) <= 0) {
			step_text(w, SS_CODE, xstrdup("(code: an instruction not known; the rest is not read)"));
			w->d->unread_ops++;
			break;
		}
		uint32_t here = p, next = p + (uint32_t)instruction_width(op);
		const uint8_t *arg = c + 2;
		/* the blocks that end here */
		while (w->nb && w->blocks[w->nb - 1].end <= here) {
			if (w->blocks[w->nb - 1].kind != B_CASE)
				flush_page(w, -1);
			free(w->blocks[--w->nb].inc);
		}
		/* a case first: a loop may start at its label */
		case_at(w, here);
		for (int k = 0; k < w->nloops; k++)
			if (w->loops[k].top == here) {
				flush_page(w, -1);
				char *inc = w->loops[k].inc ? for_step(w, w->loops[k].inc, w->loops[k].body - 6) : NULL;
				step_text(w, SS_LOOP, inc ? fmt("for (;; %s)", inc) : xstrdup("loop"));
				block_push(w, (struct blk){ .kind = B_LOOP, .end = w->loops[k].end, .top = here, .step = w->d->n - 1,
				                            .cont = w->loops[k].inc, .inc = inc });
			}
		/* a for's jump over its step: on to its body */
		bool skipped = false;
		for (int i = w->nb - 1; i >= 0 && !skipped; i--)
			if (w->blocks[i].kind == B_LOOP && w->blocks[i].cont && here == w->blocks[i].cont - 6 && op == JUMP) {
				for (int k = 0; k < w->nloops; k++)
					if (w->loops[k].top == w->blocks[i].top)
						p = w->loops[k].body;
				clear_stack(w);
				skipped = true;
			}
		if (skipped)
			continue;
		if (w->nterns) {
			struct tern *t = &w->terns[w->nterns - 1];
			if (op == JUMP && here == t->els - 6 && !t->a) {
				struct val v = pop(w);
				t->a = vdup(w, &v, true);
				val_free(&v);
				p = next;
				continue;
			}
			if (here == t->end && t->a) {
				struct val v = pop(w);
				char *b = vdup(w, &v, true);
				val_free(&v);
				push_code(w, t->cond ? fmt("%s ? %s : %s", t->cond, t->a, b) : NULL, true);
				free(b);
				free(t->cond);
				free(t->a);
				w->nterns--;
			}
		}
		if (w->nlogic && op == PUSH) {
			uint32_t after = logic_end(w, here);
			if (after) {
				p = after;
				continue;
			}
		}
		switch (op) {
		case PUSH: push_int(w, V_INT, at32(arg)); break;
		case F_PUSH: push_int(w, V_FLOAT, at32(arg)); break;
		case S_PUSH: push_int(w, V_STR, at32(arg)); break;
		case POP:
		case S_POP:
		case SR_POP:
			drop_top(w);
			break;
		case PUSHLOCALPAGE: push_int(w, V_LPAGE, 0); break;
		case PUSHGLOBALPAGE: push_int(w, V_GPAGE, 0); break;
		case PUSHSTRUCTPAGE: push_int(w, V_SPAGE, 0); break;
		case SH_LOCALREF: push_var(w, local_name(w, at32(arg))); break;
		case SH_GLOBALREF: push_var(w, global_name(w, at32(arg))); break;
		case SH_STRUCTREF: push_var(w, member_name(w, at32(arg))); break;
		case SH_LOCALREFREF:
			push_var(w, local_name(w, at32(arg)));
			push_int(w, V_PAD, 0);
			break;
		case REF:
		case S_REF:
		case SR_REF: {
			struct val idx = pop(w), page = pop(w);
			push_ref(w, page, idx);
			break;
		}
		case REFREF:
		case S_REFREF: {
			struct val idx = pop(w), page = pop(w);
			push_ref(w, page, idx);
			push_int(w, V_PAD, 0);
			break;
		}
		case DUP:
			push(w, copy_of(w, 0));
			break;
		case DUP2: {
			/* AB -> ABAB */
			struct val a = copy_of(w, 1), b = copy_of(w, 0);
			push(w, a);
			push(w, b);
			break;
		}
		case DUP_U2:
			/* AB -> ABA */
			push(w, copy_of(w, 1));
			break;
		case DUP_X2:
		case DUP2_X1: {
			/* ABC -> CABC, or ABC -> BCABC */
			while (w->depth < 3)
				shift_in(w);
			struct val c3 = w->st[w->depth - 1], b2 = w->st[w->depth - 2], a1 = w->st[w->depth - 3];
			w->depth -= 3;
			if (op == DUP_X2) {
				push(w, copy_of_val(&c3));
				push(w, a1);
				push(w, b2);
				push(w, c3);
			} else {
				push(w, copy_of_val(&b2));
				push(w, copy_of_val(&c3));
				push(w, a1);
				push(w, b2);
				push(w, c3);
			}
			break;
		}
		case SWAP:
			if (w->depth >= 2) {
				struct val t = w->st[w->depth - 1];
				w->st[w->depth - 1] = w->st[w->depth - 2];
				w->st[w->depth - 2] = t;
			}
			break;
		case ASSIGN:
		case F_ASSIGN:
		case LI_ASSIGN: {
			struct val v = pop(w);
			char *t = target_of(w, 2);
			push(w, v);
			assign(w, t, "=");
			break;
		}
		case S_ASSIGN:
		case SR_ASSIGN: {
			struct val v = pop(w);
			char *t = target_of(w, 1);
			push(w, v);
			assign(w, t, "=");
			break;
		}
		/* The shorthands for texts an older build of the game's code has: each read as the
		   instructions it stands for. */
		case SH_S_ASSIGN_STR0: {
			/* "s = TEXT": the string under it, the text in the instruction; it leaves nothing */
			char *t = target_of(w, 1);
			push_int(w, V_STR, at32(arg));
			assign(w, t, "=");
			drop_top(w);
			break;
		}
		case SH_S_ASSIGN_REF: {
			/* "page[var] = s": the text under the reference */
			char *t = target_of(w, 2);
			assign(w, t, "=");
			drop_top(w);
			break;
		}
		case SH_SASSIGN_LOCALSREF:
		case SH_SASSIGN_GLOBALSREF: {
			/* "local = s" */
			const char *n = op == SH_SASSIGN_LOCALSREF ? local_name(w, at32(arg)) : global_name(w, at32(arg));
			assign(w, n ? xstrdup(n) : NULL, "=");
			drop_top(w);
			break;
		}
		case SH_LOCAL_S_REF: push_var(w, local_name(w, at32(arg))); break;
		case SH_GLOBAL_S_REF: push_var(w, global_name(w, at32(arg))); break;
		case SH_LOCALSREF_EQ_STR0:
		case SH_LOCALSREF_NE_STR0:
		case SH_GLOBALSREF_NE_STR0:
			push_var(w, op == SH_GLOBALSREF_NE_STR0 ? global_name(w, at32(arg)) : local_name(w, at32(arg)));
			push_int(w, V_STR, at32(arg + 4));
			binop(w, op == SH_LOCALSREF_EQ_STR0 ? "==" : "!=");
			break;
		case PLUSA: case F_PLUSA: case LI_PLUSA: case S_PLUSA: case S_PLUSA2:
		case MINUSA: case F_MINUSA: case LI_MINUSA:
		case MULA: case F_MULA: case LI_MULA:
		case DIVA: case F_DIVA: case LI_DIVA:
		case MODA: case LI_MODA: {
			const char *o = op == PLUSA || op == F_PLUSA || op == LI_PLUSA || op == S_PLUSA || op == S_PLUSA2 ? "+="
			              : op == MINUSA || op == F_MINUSA || op == LI_MINUSA ? "-="
			              : op == MULA || op == F_MULA || op == LI_MULA ? "*="
			              : op == DIVA || op == F_DIVA || op == LI_DIVA ? "/=" : "%=";
			int nt = instructions[op].nr_stack_args - 1;
			struct val v = pop(w);
			char *t = target_of(w, nt >= 2 ? 2 : 1);
			push(w, v);
			assign(w, t, o);
			break;
		}
		case INC:
		case DEC:
		case LI_INC:
		case LI_DEC: {
			char *t = target_of(w, 2);
			flush_page(w, -1);
			step_text(w, SS_CODE, t ? fmt("%s%s", t, op == INC || op == LI_INC ? "++" : "--") : NULL);
			free(t);
			break;
		}
		case SH_LOCALASSIGN: {
			flush_page(w, -1);
			const char *n = local_name(w, at32(arg));
			step_text(w, SS_CODE, n ? fmt("%s = %d", n, at32(arg + 4)) : NULL);
			break;
		}
		case SH_LOCALINC:
		case SH_LOCALDEC: {
			flush_page(w, -1);
			const char *n = local_name(w, at32(arg));
			step_text(w, SS_CODE, n ? fmt("%s%s", n, op == SH_LOCALINC ? "++" : "--") : NULL);
			break;
		}
		case SH_GLOBAL_ASSIGN_IMM: {
			flush_page(w, -1);
			const char *n = global_name(w, at32(arg));
			step_text(w, SS_CODE, n ? fmt("%s = %d", n, at32(arg + 4)) : NULL);
			break;
		}
		case SH_GLOBAL_ASSIGN_LOCAL: {
			flush_page(w, -1);
			const char *n = global_name(w, at32(arg)), *l = local_name(w, at32(arg + 4));
			step_text(w, SS_CODE, n && l ? fmt("%s = %s", n, l) : NULL);
			break;
		}
		case A_NUMOF:
		case A_EMPTY:
		case A_ERASE:
		case A_FIND:
		case A_PUSHBACK:
		case A_FREE:
		case A_SORT:
		case OBJSWAP:
			array_op(w, op);
			break;
		case SH_LOCALCREATE:
		case SH_LOCALDELETE:
			break;   /* a local struct made or let go: no statement of the scene's */
		case ADD: case F_ADD: case LI_ADD: case S_ADD: binop(w, "+"); break;
		case SUB: case F_SUB: case LI_SUB: binop(w, "-"); break;
		case MUL: case F_MUL: case LI_MUL: binop(w, "*"); break;
		case DIV: case F_DIV: case LI_DIV: binop(w, "/"); break;
		case MOD: case LI_MOD: binop(w, "%"); break;
		case S_MOD:
			/* "FORMAT % value": the value's type under it, or in the instruction */
			if (!instructions[S_MOD].nr_args)
				drop(w, 1);
			binop(w, "%");
			break;
		case S_FIND: {
			struct val k = pop(w), t = pop(w);
			char *a = vdup(w, &t, true), *b = vdup(w, &k, false);
			push_code(w, fmt("%s.Find(%s)", a, b), false);
			free(a);
			free(b);
			val_free(&k);
			val_free(&t);
			break;
		}
		case S_GETPART: {
			struct val n = pop(w), i = pop(w), t = pop(w);
			char *a = vdup(w, &t, true), *b = vdup(w, &i, false), *c3 = vdup(w, &n, false);
			push_code(w, fmt("%s.GetPart(%s, %s)", a, b, c3), false);
			free(a);
			free(b);
			free(c3);
			val_free(&n);
			val_free(&i);
			val_free(&t);
			break;
		}
		case AND: binop(w, "&"); break;
		case OR: binop(w, "|"); break;
		case XOR: binop(w, "^"); break;
		case LSHIFT: binop(w, "<<"); break;
		case RSHIFT: binop(w, ">>"); break;
		case LT: case F_LT: case S_LT: binop(w, "<"); break;
		case GT: case F_GT: case S_GT: binop(w, ">"); break;
		case LTE: case F_LTE: case S_LTE: binop(w, "<="); break;
		case GTE: case F_GTE: case S_GTE: binop(w, ">="); break;
		case NOTE: case F_NOTE: case S_NOTE: case R_NOTE: binop(w, "!="); break;
		case EQUALE: case F_EQUALE: case S_EQUALE: case R_EQUALE: binop(w, "=="); break;
		case NOT: unop(w, "!"); break;
		case INV: case F_INV:
			if (w->depth && (w->st[w->depth - 1].kind == V_INT))
				w->st[w->depth - 1].v = (int32_t)(0u - (uint32_t)w->st[w->depth - 1].v);
			else if (w->depth && w->st[w->depth - 1].kind == V_FLOAT)
				w->st[w->depth - 1].v ^= INT32_MIN;
			else
				unop(w, "-");
			break;
		case COMPL: unop(w, "~"); break;
		case ITOB:
			if (w->depth && w->st[w->depth - 1].kind == V_INT)
				w->st[w->depth - 1].v = w->st[w->depth - 1].v != 0;
			break;
		case ITOLI:
		case ITOF:
		case FTOI:
		case STOI:
		case I_STRING:
		case FTOS:
			break;   /* the value as written (its type is the parameter's) */
		case SH_LOC_LT_IMM_OR_LOC_GE_IMM: {
			const char *n = local_name(w, at32(arg));
			push_code(w, n ? fmt("%s < %d || %s >= %d", n, at32(arg + 4), n, at32(arg + 8)) : NULL, true);
			break;
		}
		case _MSG: {
			int m = at32(arg);
			text_add(w, step_message(m));
			if (w->msg0 < 0)
				w->msg0 = m;
			w->msg1 = m;
			clear_stack(w);
			break;
		}
		case CALLFUNC: {
			int f = at32(arg);
			if (f < 0 || f >= w->ain->nr_functions) {
				unread_op(w, op);
				break;
			}
			call_func(w, f);
			break;
		}
		case CALLMETHOD: {
			int f = at32(arg);
			if (f < 0 || f >= w->ain->nr_functions) {
				unread_op(w, op);
				break;
			}
			/* the arguments over the struct's page */
			const struct ain_function *fn = &w->ain->functions[f];
			struct scene_val *args = take_args(w, fn->nr_args);
			drop(w, 1);
			char *text = call_text(w, fn->name, args, fn->nr_args);
			if (fn->return_type.data == AIN_VOID)
				call_step(w, f, args, fn->nr_args, text, NULL);
			else
				push(w, (struct val){ .kind = V_CALL, .s = text, .fn = f, .args = args, .nargs = fn->nr_args });
			break;
		}
		case CALLHLL: {
			int lib = at32(arg), f = at32(arg + 4);
			if (lib < 0 || lib >= w->ain->nr_libraries || f < 0 || f >= w->ain->libraries[lib].nr_functions) {
				unread_op(w, op);
				break;
			}
			const struct ain_hll_function *h = &w->ain->libraries[lib].functions[f];
			int n = 0;
			for (int i = 0; i < h->nr_arguments; i++)
				n += h->arguments[i].type.data == AIN_REF_INT || h->arguments[i].type.data == AIN_REF_FLOAT ||
				     h->arguments[i].type.data == AIN_REF_BOOL || h->arguments[i].type.data == AIN_REF_LONG_INT ? 2 : 1;
			struct scene_val *args = take_args(w, n);
			char *name = fmt("%s.%s", w->ain->libraries[lib].name, h->name);
			char *text = call_text(w, name, args, n);
			free(name);
			for (int k = 0; k < n; k++)
				free(args[k].text);
			free(args);
			if (h->return_type.data == AIN_VOID) {
				flush_page(w, -1);
				step_text(w, SS_CALL, text);
			} else {
				push_code(w, text, false);
			}
			break;
		}
		case CALLSYS: {
			int s = at32(arg);
			if (s < 0 || s >= NR_SYSCALLS) {
				unread_op(w, op);
				break;
			}
			int n = (int)syscalls[s].nr_args;
			struct scene_val *args = take_args(w, n);
			char *text = call_text(w, syscalls[s].name, args, n);
			for (int k = 0; k < n; k++)
				free(args[k].text);
			free(args);
			if (syscalls[s].return_type.data == AIN_VOID) {
				flush_page(w, -1);
				step_text(w, SS_CALL, text);
			} else {
				push_code(w, text, false);
			}
			break;
		}
		case IFZ:
		case IFNZ: {
			uint32_t to = (uint32_t)at32(arg);
			if (to > here && w->depth > 1 && w->nterns < 16 && op_at(w, to - 6) == JUMP &&
			    (uint32_t)arg_at(w, to - 6) > to && !logic_tail(w, to, op == IFNZ)) {
				/* "c ? a : b": a value under the test, an else after it */
				struct tern *t = &w->terns[w->nterns++];
				t->cond = cond_of(w, op == IFNZ);
				t->els = to;
				t->end = (uint32_t)arg_at(w, to - 6);
				t->a = NULL;
				break;
			}
			if (to > here && logic_tail(w, to, op == IFNZ)) {
				/* an operand of "a && b" (or "a || b"): in parentheses when it is an operation */
				struct val v = pop(w);
				logic_add(w, to, op == IFNZ, v.kind == V_CODE && !v.s ? NULL : vdup(w, &v, true));
				val_free(&v);
				break;
			}
			open_if(w, cond_of(w, op == IFNZ), here, to);
			break;
		}
		case SH_IF_LOC_NE_IMM:
		case SH_IF_LOC_LT_IMM:
		case SH_IF_LOC_GE_IMM:
		case SH_IF_LOC_GT_IMM: {
			/* jumps when the test holds: the block runs when it does not */
			const char *n = local_name(w, at32(arg));
			const char *o = op == SH_IF_LOC_NE_IMM ? "==" : op == SH_IF_LOC_LT_IMM ? ">=" : op == SH_IF_LOC_GE_IMM ? "<" : "<=";
			open_if(w, n ? fmt("%s %s %d", n, o, at32(arg + 4)) : NULL, here, (uint32_t)at32(arg + 8));
			break;
		}
		case SH_IF_STRUCTREF_NE_IMM:
		case SH_IF_STRUCTREF_EQ_IMM:
		case SH_IF_STRUCTREF_GT_IMM: {
			const char *n = member_name(w, at32(arg));
			const char *o = op == SH_IF_STRUCTREF_NE_IMM ? "==" : op == SH_IF_STRUCTREF_EQ_IMM ? "!=" : "<=";
			open_if(w, n ? fmt("%s %s %d", n, o, at32(arg + 4)) : NULL, here, (uint32_t)at32(arg + 8));
			break;
		}
		case SH_IF_STRUCTREF_Z: {
			const char *n = member_name(w, at32(arg));
			open_if(w, n ? xstrdup(n) : NULL, here, (uint32_t)at32(arg + 4));
			break;
		}
		case SH_IF_SREF_NE_STR0: {
			struct val v = pop(w);
			char *x = vdup(w, &v, true);
			int si = at32(arg);
			bool known = !(v.kind == V_CODE && !v.s);
			open_if(w, known ? fmt("%s == \"%s\"", x, si >= 0 && si < w->ain->nr_strings ? w->ain->strings[si]->text : "")
			                 : NULL, here, (uint32_t)at32(arg + 4));
			free(x);
			val_free(&v);
			break;
		}
		case JUMP:
			clear_stack(w);
			do_jump(w, here, next, (uint32_t)at32(arg));
			break;
		case SWITCH:
		case STRSWITCH:
			open_switch(w, at32(arg), next, op == STRSWITCH);
			clear_stack(w);
			break;
		case RETURN: {
			flush_page(w, -1);
			bool last_step_return = w->d->n && w->d->steps[w->d->n - 1].kind == SS_RETURN &&
			                        w->d->steps[w->d->n - 1].depth == 0;
			if (op_at(w, next) == ENDFUNC && !w->nb && (w->f->return_type.data == AIN_VOID || last_step_return)) {
				clear_stack(w);   /* the return every function ends with */
				break;
			}
			char *v = NULL;
			if (w->f->return_type.data != AIN_VOID && w->depth) {
				struct val r = pop(w);
				char *x = vdup(w, &r, false);
				v = fmt("return %s", x);
				free(x);
				val_free(&r);
			}
			step_text(w, SS_RETURN, v ? v : xstrdup("return"));
			clear_stack(w);
			break;
		}
		case FUNC:
		case ENDFUNC:
		case _EOF:
			break;
		default:
			unread_op(w, op);
			break;
		}
		p = next;
	}
	flush_page(w, -1);
	clear_stack(w);
	while (w->nb)
		free(w->blocks[--w->nb].inc);
}

struct scene_doc *scene_doc_read(int i)
{
	const struct scene_info *si = scene_get(i);
	if (!si)
		return NULL;
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	int fn;
	uint32_t base, size;
	const char *file;
	const uint8_t *code = code_scene(i, &fn, &base, &size, &file);
	struct scene_doc *d = xcalloc(1, sizeof *d);
	d->scene = i;
	struct sw w = { .ain = code_ain(), .code = code, .base = base, .size = size, .d = d, .frame = -1, .page = 1,
	                .msg0 = -1, .msg1 = -1 };
	w.f = &w.ain->functions[fn];
	walk(&w);
	free(w.st);
	free(w.text);
	free(w.loops);
	for (int k = 0; k < w.nlogic; k++) {
		for (int i = 0; i < w.logic[k].n; i++)
			free(w.logic[k].parts[i]);
		free(w.logic[k].parts);
	}
	free(w.logic);
	for (int k = 0; k < w.nterns; k++) {
		free(w.terns[k].cond);
		free(w.terns[k].a);
	}
	d->ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000;
	return d;
}

void scene_doc_free(struct scene_doc *d)
{
	if (!d)
		return;
	for (int k = 0; k < d->n; k++) {
		struct scene_step *s = &d->steps[k];
		for (int a = 0; a < s->nargs; a++)
			free(s->args[a].text);
		free(s->args);
		free(s->text);
		free(s->into);
	}
	free(d->steps);
	free(d);
}

/* ---- a scene as text (--scene) ---- */

struct tbuf {
	char *s;
	size_t len, cap;
};

static void tb_add(struct tbuf *b, const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	if (b->len + n + 1 > b->cap) {
		b->cap = (b->len + n + 1) * 2;
		b->s = xrealloc(b->s, b->cap);
	}
	va_start(ap, f);
	vsnprintf(b->s + b->len, n + 1, f, ap);
	va_end(ap);
	b->len += n;
}

static void tb_args(struct tbuf *b, const struct scene_step *s)
{
	const struct scene_cmd *c = scene_cmd(s->cmd);
	bool first = true;
	for (int k = 0; k < s->nargs; k++) {
		if (s->args[k].kind == SV_PAD)
			continue;
		const char *role = c && k < c->nroles ? c->roles[k] : NULL;
		if (c && (!role || !role[0]))
			continue;   /* an argument the profile does not show */
		tb_add(b, first ? "" : ", ");
		if (role)
			tb_add(b, "%s ", role);
		tb_add(b, s->args[k].kind == SV_STR ? "\"%s\"" : "%s", s->args[k].text);
		first = false;
	}
}

char *scene_doc_text(const struct scene_doc *d)
{
	struct tbuf b = { 0 };
	tb_add(&b, "");
	for (int k = 0; k < d->n; k++) {
		const struct scene_step *s = &d->steps[k];
		if (s->kind == SS_STEP && s->used)
			continue;   /* a frame its pages show */
		for (int i = 0; i < s->depth; i++)
			tb_add(&b, "  ");
		const struct scene_cmd *c = scene_cmd(s->cmd);
		switch (s->kind) {
		case SS_PAGE: {
			tb_add(&b, "page %d", s->page);
			const struct scene_step *f = s->frame >= 0 ? &d->steps[s->frame] : NULL;
			if (f && c) {
				tb_add(&b, " (%s", c->step);
				int face = scene_role(c, "face"), name = scene_role(c, "name");
				if (face >= 0 && face < f->nargs) {
					tb_add(&b, ", face %s", f->args[face].text);
					const char *plate = name >= 0 && name < f->nargs && f->args[name].text[0] ? f->args[name].text
					                  : f->args[face].kind == SV_INT ? scene_plate(f->args[face].v) : NULL;
					if (plate)
						tb_add(&b, ", %s", plate);
				}
				for (int o = 0; o < c->nopts; o++)
					tb_add(&b, ", %s", c->opts[o]);
				tb_add(&b, ")");
			}
			const struct scene_cmd *wc = scene_cmd(s->wait);
			tb_add(&b, "%s: ", wc ? "" : " (no wait)");
			for (const char *t = s->text; *t; t++) {
				if (*t == '\n') {
					tb_add(&b, "\n");
					for (int i = 0; i < s->depth + 1; i++)
						tb_add(&b, "  ");
				} else {
					tb_add(&b, "%c", *t);
				}
			}
			tb_add(&b, "\n");
			break;
		}
		case SS_STEP:
			tb_add(&b, "%s(", c->step);
			tb_args(&b, s);
			tb_add(&b, ")%s%s\n", s->into ? " -> " : "", s->into ? s->into : "");
			break;
		case SS_ELSE: tb_add(&b, "else\n"); break;
		case SS_BREAK: tb_add(&b, "break\n"); break;
		case SS_CONTINUE: tb_add(&b, "continue\n"); break;
		case SS_IF: tb_add(&b, "if (%s)\n", s->text ? s->text : "(code)"); break;
		case SS_CALL:
			tb_add(&b, "%s%s%s\n", s->text ? s->text : "(code)", s->into ? " -> " : "", s->into ? s->into : "");
			break;
		default: tb_add(&b, "%s\n", s->text ? s->text : "(code)"); break;
		}
	}
	return b.s;
}

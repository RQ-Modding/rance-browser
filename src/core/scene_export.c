/* A game scene as a scene file of RQ MOD's: the steps scene_doc_read reads from Rance Quest's code
 * written as the steps of the docs' scene.schema.json, in RQ Scene Editor's layout (scene_file.c), for a
 * creator to read, play in the editor, learn from and rewrite. The file's first step says that its text
 * and pictures are the game's: a mod ships its own work.
 *
 *   - Pages: a run of pages in one frame (the same command, face and name), each waiting for the
 *     click but the last, is one "say", "think" or "narrate" with a list of pages; the frame's options
 *     (セリフ２ hide_face, the E frames page, the paper) as the step's. The last page shown without a
 *     wait (B, or another step before it) "wait": false. A face the code works out: face 0 and a note.
 *   - A text the game works out in a line ({Ｃ名前(iic, "")}) is {game_text_1}, a value Play can give,
 *     with a note giving the game's code; a number written in the code is the number.
 *   - Pictures, the screen, music and sounds: their steps when the call is the one RQ MOD's scene makes
 *     (a default left out), else a "cmd". A picture or a track the code works out: a note, no step.
 *   - The game's other calls with values written in the code: "cmd" (a bool parameter true or false, as
 *     RQ MOD hands Lua's values to the game); one with a value the code works out, or whose answer the
 *     code keeps: a note with the game's code.
 *   - Left out: the scene's seen test (EV's question and "if (イベント(0)) return"), ADVON and
 *     ADVOFF (RQ MOD's scene opens and closes the window), the log (LOG, LOG_TADA). EV(name, 1) is
 *     "flag", EV(name, 0) "unflag".
 *   - Tests: the ones a scene file's conditions name (a character in the party, an item held, a quest
 *     cleared, RAND(n) as a chance, an event seen); another is a value named after it ("rr", else
 *     game_value_1) with a note giving the game's test, so Play's values pick the branch.
 *   - A choice: its rows (a row inside a test with that test as its "if"), x and y; the tests of its
 *     answer right after it ("if (rr == 1)", a switch on it) become the rows' steps.
 *   - A switch: an "if" for each case on its value (the cases after one with no break added), the
 *     default after them. A loop: a note and its steps once. A break or a continue: a goto to a label
 *     after the loop or switch.
 *   - A return: "end" with its value. Code the reader wrote out (x = 1, MM[50] = 1): a note. */
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/ain.h"

#include "cJSON.h"
#include "core.h"

#define SCENE_SCHEMA "https://rq-modding.github.io/rq-modding-docs/schemas/scene.schema.json"
#define SEEN_ASK INT32_MIN    /* EV's flag that asks whether an event was seen */

static char *fmt(const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	char *s = xmalloc((size_t)n + 1);
	va_start(ap, f);
	vsnprintf(s, (size_t)n + 1, f, ap);
	va_end(ap);
	return s;
}

/* ---- a test as the code writes it, parsed ---- */

enum { T_END, T_INT, T_NUM, T_STR, T_NAME, T_OP };
struct tok {
	int kind;
	int start, end;
	int32_t ival;
	char op[3];
	char *str;
};
enum { P_INT, P_NUM, P_STR, P_NAME, P_CALL, P_INDEX, P_MEMBER, P_UNARY, P_BIN, P_TERN, P_PAREN };
struct pnode {
	int kind;
	char op[3];
	int a, b, c;          /* operands; P_CALL: a the callee */
	int *args;            /* P_CALL */
	int nargs;
	int start, end;       /* its text in the source */
	int32_t ival;         /* P_INT */
	const char *str;      /* P_STR: the text, unescaped (the token's) */
};
struct parser {
	const char *src;
	struct tok *t;
	int nt, pos;
	struct pnode *n;
	int nn, cap;
	bool bad;
};

static bool name_byte(unsigned char c, bool first)
{
	return c >= 0x80 || c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (!first && c >= '0' && c <= '9');
}

static void tokenize(struct parser *p)
{
	const char *s = p->src;
	int cap = 0;
	for (int i = 0;;) {
		while (s[i] == ' ' || s[i] == '\t' || s[i] == '\n')
			i++;
		if (p->nt == cap) {
			cap = cap ? cap * 2 : 32;
			p->t = xrealloc(p->t, (size_t)cap * sizeof *p->t);
		}
		struct tok *t = &p->t[p->nt++];
		memset(t, 0, sizeof *t);
		t->start = i;
		unsigned char c = (unsigned char)s[i];
		if (!c) {
			t->kind = T_END;
			t->end = i;
			return;
		}
		if (c >= '0' && c <= '9') {
			int j = i;
			bool num = false;
			while ((s[j] >= '0' && s[j] <= '9') || s[j] == '.' || s[j] == 'e' || s[j] == 'E' ||
			       ((s[j] == '+' || s[j] == '-') && (s[j - 1] == 'e' || s[j - 1] == 'E'))) {
				if (s[j] == '.' || s[j] == 'e' || s[j] == 'E')
					num = true;
				j++;
			}
			t->kind = num ? T_NUM : T_INT;
			if (!num) {
				long long v = strtoll(s + i, NULL, 10);
				if (v > INT32_MAX + 1LL)
					p->bad = true;
				t->ival = (int32_t)(v > INT32_MAX ? INT32_MIN : v);   /* 2147483648 after a minus */
			}
			i = j;
		} else if (c == '"') {
			int j = i + 1;
			size_t cap2 = 16, len = 0;
			char *str = xmalloc(cap2);
			while (s[j] && s[j] != '"') {
				char ch = s[j];
				if (ch == '\\' && s[j + 1]) {
					j++;
					ch = s[j] == 'n' ? '\n' : s[j] == 't' ? '\t' : s[j];
				}
				if (len + 2 > cap2)
					str = xrealloc(str, cap2 *= 2);
				str[len++] = ch;
				j++;
			}
			str[len] = 0;
			if (s[j] != '"')
				p->bad = true;
			else
				j++;
			t->kind = T_STR;
			t->str = str;
			i = j;
		} else if (name_byte(c, true)) {
			int j = i;
			while (s[j] && name_byte((unsigned char)s[j], false))
				j++;
			t->kind = T_NAME;
			i = j;
		} else {
			static const char *const two[] = { "==", "!=", "<=", ">=", "&&", "||", "<<", ">>", NULL };
			t->kind = T_OP;
			int k;
			for (k = 0; two[k] && strncmp(s + i, two[k], 2); k++)
				;
			if (two[k]) {
				memcpy(t->op, two[k], 2);
				i += 2;
			} else if (strchr("!<>+-*/%&|^~()[],?:.=", c)) {
				t->op[0] = (char)c;
				i++;
			} else {
				p->bad = true;
				t->kind = T_END;
				t->end = i;
				return;
			}
		}
		t->end = i;
	}
}

static int mk(struct parser *p, int kind, int start, int end)
{
	if (p->nn == p->cap) {
		p->cap = p->cap ? p->cap * 2 : 32;
		p->n = xrealloc(p->n, (size_t)p->cap * sizeof *p->n);
	}
	struct pnode *n = &p->n[p->nn];
	memset(n, 0, sizeof *n);
	n->kind = kind;
	n->a = n->b = n->c = -1;
	n->start = start;
	n->end = end;
	return p->nn++;
}

static struct tok *peek(struct parser *p)
{
	return &p->t[p->pos < p->nt ? p->pos : p->nt - 1];
}

static bool is_op(struct parser *p, const char *op)
{
	struct tok *t = peek(p);
	return t->kind == T_OP && !strcmp(t->op, op);
}

static bool accept(struct parser *p, const char *op)
{
	if (!is_op(p, op))
		return false;
	p->pos++;
	return true;
}

static int p_expr(struct parser *p);

static int p_primary(struct parser *p)
{
	struct tok *t = peek(p);
	int start = t->start;
	switch (t->kind) {
	case T_INT: {
		p->pos++;
		int n = mk(p, P_INT, start, t->end);
		p->n[n].ival = t->ival;
		return n;
	}
	case T_NUM:
		p->pos++;
		return mk(p, P_NUM, start, t->end);
	case T_STR: {
		p->pos++;
		int n = mk(p, P_STR, start, t->end);
		p->n[n].str = t->str;
		return n;
	}
	case T_NAME:
		p->pos++;
		return mk(p, P_NAME, start, t->end);
	}
	if (accept(p, "(")) {
		int in = p_expr(p);
		int end = peek(p)->end;
		if (!accept(p, ")"))
			p->bad = true;
		int n = mk(p, P_PAREN, start, end);
		p->n[n].a = in;
		return n;
	}
	p->bad = true;
	p->pos++;
	return mk(p, P_NAME, start, t->end);
}

static int p_postfix(struct parser *p)
{
	int a = p_primary(p);
	while (!p->bad) {
		int start = p->n[a].start;
		if (accept(p, "(")) {
			int n = mk(p, P_CALL, start, start);
			int *args = NULL, nargs = 0;
			if (!is_op(p, ")")) {
				do {
					int x = p_expr(p);
					args = xrealloc(args, (size_t)(nargs + 1) * sizeof *args);
					args[nargs++] = x;
				} while (accept(p, ",") && !p->bad);
			}
			int end = peek(p)->end;
			if (!accept(p, ")"))
				p->bad = true;
			p->n[n].a = a;
			p->n[n].args = args;
			p->n[n].nargs = nargs;
			p->n[n].end = end;
			a = n;
		} else if (accept(p, "[")) {
			int i = p_expr(p);
			int end = peek(p)->end;
			if (!accept(p, "]"))
				p->bad = true;
			int n = mk(p, P_INDEX, start, end);
			p->n[n].a = a;
			p->n[n].b = i;
			a = n;
		} else if (accept(p, ".")) {
			struct tok *t = peek(p);
			if (t->kind != T_NAME) {
				p->bad = true;
				break;
			}
			p->pos++;
			int n = mk(p, P_MEMBER, start, t->end);
			p->n[n].a = a;
			a = n;
		} else {
			break;
		}
	}
	return a;
}

static int p_unary(struct parser *p)
{
	struct tok *t = peek(p);
	if (t->kind == T_OP && (!strcmp(t->op, "!") || !strcmp(t->op, "-") || !strcmp(t->op, "~") || !strcmp(t->op, "+"))) {
		p->pos++;
		int x = p_unary(p);
		int n = mk(p, P_UNARY, t->start, p->n[x].end);
		strcpy(p->n[n].op, t->op);
		p->n[n].a = x;
		return n;
	}
	return p_postfix(p);
}

static int prec_of(const struct tok *t)
{
	static const struct { const char *op; int prec; } ops[] = {
		{ "||", 1 }, { "&&", 2 }, { "|", 3 }, { "^", 4 }, { "&", 5 }, { "==", 6 }, { "!=", 6 }, { "<", 7 },
		{ "<=", 7 }, { ">", 7 }, { ">=", 7 }, { "<<", 8 }, { ">>", 8 }, { "+", 9 }, { "-", 9 }, { "*", 10 },
		{ "/", 10 }, { "%", 10 },
	};
	if (t->kind != T_OP)
		return 0;
	for (size_t i = 0; i < sizeof ops / sizeof *ops; i++)
		if (!strcmp(ops[i].op, t->op))
			return ops[i].prec;
	return 0;
}

static int p_bin(struct parser *p, int min)
{
	int a = p_unary(p);
	for (;;) {
		struct tok *t = peek(p);
		int pr = prec_of(t);
		if (!pr || pr < min || p->bad)
			return a;
		char op[3];
		strcpy(op, t->op);
		p->pos++;
		int b = p_bin(p, pr + 1);
		int n = mk(p, P_BIN, p->n[a].start, p->n[b].end);
		strcpy(p->n[n].op, op);
		p->n[n].a = a;
		p->n[n].b = b;
		a = n;
	}
}

static int p_expr(struct parser *p)
{
	int c = p_bin(p, 1);
	if (accept(p, "?")) {
		int a = p_expr(p);
		if (!accept(p, ":"))
			p->bad = true;
		int b = p_expr(p);
		int n = mk(p, P_TERN, p->n[c].start, p->n[b].end);
		p->n[n].a = c;
		p->n[n].b = a;
		p->n[n].c = b;
		return n;
	}
	return c;
}

/* The text parsed into p (free with parser_free); -1 when it is not an expression the reader writes. */
static int parse(struct parser *p, const char *text)
{
	memset(p, 0, sizeof *p);
	p->src = text;
	tokenize(p);
	if (p->bad)
		return -1;
	int root = p_expr(p);
	if (p->bad || peek(p)->kind != T_END)
		return -1;
	return root;
}

static void parser_free(struct parser *p)
{
	for (int i = 0; i < p->nt; i++)
		free(p->t[i].str);
	for (int i = 0; i < p->nn; i++)
		free(p->n[i].args);
	free(p->t);
	free(p->n);
}

static int unparen(const struct parser *p, int n)
{
	while (n >= 0 && p->n[n].kind == P_PAREN)
		n = p->n[n].a;
	return n;
}

static char *node_text(const struct parser *p, int n)
{
	n = unparen(p, n);
	const struct pnode *x = &p->n[n];
	return fmt("%.*s", x->end - x->start, p->src + x->start);
}

static bool const_int(const struct parser *p, int n, int32_t *v)
{
	n = unparen(p, n);
	if (n < 0)
		return false;
	const struct pnode *x = &p->n[n];
	if (x->kind == P_INT) {
		*v = x->ival;
		return true;
	}
	if (x->kind == P_UNARY && (!strcmp(x->op, "-") || !strcmp(x->op, "+"))) {
		int32_t a;
		if (!const_int(p, x->a, &a))
			return false;
		*v = !strcmp(x->op, "-") ? (int32_t)(0u - (uint32_t)a) : a;
		return true;
	}
	return false;
}

/* A call's callee by its name, or NULL. */
static char *callee(const struct parser *p, int n)
{
	n = unparen(p, n);
	if (n < 0 || p->n[n].kind != P_CALL || p->n[p->n[n].a].kind != P_NAME)
		return NULL;
	const struct pnode *c = &p->n[p->n[n].a];
	return fmt("%.*s", c->end - c->start, p->src + c->start);
}

/* ---- the export ---- */

/* A step of the doc with the steps of its block. */
struct node {
	int s;
	struct node *kids;
	int nkids;
};

/* A value Play can give: a test's value or a text the game works out, by the game's code. */
struct value {
	char *code, *name;
	bool text;
	bool chosen;          /* a choice's answer: the file sets it */
};

/* A loop or a switch around the step, for a break or a continue: its label after it. */
struct brk {
	bool loop;
	int label;
	bool used;
};

struct ex {
	const struct scene_doc *d;
	const struct scene_info *si;
	struct ain *ain;
	struct scene_export *st;
	struct value *vals;
	int nvals;
	int nvalue, ntext, ntest;
	struct brk brk[64];
	int nbrk;
	int nlabels;
};

static struct node *build(const struct scene_doc *d, int *i, int level, int *n)
{
	struct node *v = NULL;
	int cap = 0;
	*n = 0;
	while (*i < d->n && d->steps[*i].depth >= level) {
		if (d->steps[*i].depth > level && *n > 0 && !v[*n - 1].kids) {
			struct node *last = &v[*n - 1];
			last->kids = build(d, i, d->steps[*i].depth, &last->nkids);
			continue;
		}
		if (*n == cap) {
			cap = cap ? cap * 2 : 16;
			v = xrealloc(v, (size_t)cap * sizeof *v);
		}
		v[(*n)++] = (struct node){ .s = *i };
		(*i)++;
	}
	return v;
}

static void nodes_free(struct node *v, int n)
{
	for (int k = 0; k < n; k++)
		nodes_free(v[k].kids, v[k].nkids);
	free(v);
}

static const struct scene_step *step_of(struct ex *x, const struct node *n)
{
	return &x->d->steps[n->s];
}

static const char *cmd_step(const struct scene_step *s)
{
	const struct scene_cmd *c = scene_cmd(s->cmd);
	return s->kind == SS_STEP && c ? c->step : "";
}

static bool is_cmd(const struct scene_step *s, const char *step)
{
	return s->kind == SS_STEP && !strcmp(cmd_step(s), step);
}

static const struct scene_val *arg_of(const struct scene_step *s, const char *role)
{
	int k = scene_role(scene_cmd(s->cmd), role);
	return k >= 0 && k < s->nargs ? &s->args[k] : NULL;
}

static bool arg_int(const struct scene_step *s, const char *role, int32_t *v)
{
	const struct scene_val *a = arg_of(s, role);
	if (!a || a->kind != SV_INT)
		return false;
	*v = a->v;
	return true;
}

static const char *arg_str(const struct scene_step *s, const char *role)
{
	const struct scene_val *a = arg_of(s, role);
	return a && a->kind == SV_STR ? a->text : NULL;
}

static void note(struct ex *x, cJSON *out, const char *f, ...)
{
	va_list ap;
	va_start(ap, f);
	int n = vsnprintf(NULL, 0, f, ap);
	va_end(ap);
	char *s = xmalloc((size_t)n + 1);
	va_start(ap, f);
	vsnprintf(s, (size_t)n + 1, f, ap);
	va_end(ap);
	cJSON *st = cJSON_CreateObject();
	cJSON_AddStringToObject(st, "note", s);
	cJSON_AddItemToArray(out, st);
	free(s);
}

/* The game's code of a call step: "x = NAME(args)". */
static char *code_of(const struct scene_step *s)
{
	const char *t = s->text ? s->text : "(code)";
	return s->into ? fmt("%s = %s", s->into, t) : xstrdup(t);
}

static bool ascii_name(const char *s)
{
	if (!*s || !(isalpha((unsigned char)*s) || *s == '_'))
		return false;
	for (; *s; s++)
		if (!(isalnum((unsigned char)*s) || *s == '_') || (unsigned char)*s >= 0x80)
			return false;
	return true;
}

/* The value Play can give for the game's code: its own name when it is one ("rr"), else game_value_N
 * (game_text_N for a text in a line); the same code, the same name. *fresh when made now. */
static const char *value_name(struct ex *x, const char *code, bool text, bool *fresh)
{
	if (fresh)
		*fresh = false;
	for (int k = 0; k < x->nvals; k++)
		if (x->vals[k].text == text && !strcmp(x->vals[k].code, code))
			return x->vals[k].name;
	x->vals = xrealloc(x->vals, (size_t)(x->nvals + 1) * sizeof *x->vals);
	char *name = !text && ascii_name(code) ? xstrdup(code)
	           : text ? fmt("game_text_%d", ++x->ntext) : fmt("game_value_%d", ++x->nvalue);
	x->vals[x->nvals++] = (struct value){ xstrdup(code), name, text, false };
	if (fresh)
		*fresh = true;
	return name;
}

/* A line's text with each text the game works out ("{Ｃ名前(iic, \"\")}") as {game_text_N}, a note for
 * each new one going into notes. */
static char *line_text(struct ex *x, const char *t, cJSON *notes)
{
	size_t cap = strlen(t) + 64, len = 0;
	char *o = xmalloc(cap);
	for (const char *c = t; *c;) {
		const char *close = *c == '{' ? strchr(c, '}') : NULL;
		char *piece;
		if (close) {
			char *code = fmt("%.*s", (int)(close - c - 1), c + 1);
			char *end;
			long v = strtol(code, &end, 10);
			if (*code && !*end) {
				piece = fmt("%ld", v);
			} else {
				bool fresh;
				const char *name = value_name(x, code, true, &fresh);
				if (fresh)
					note(x, notes, "{%s} is a text the game works out here: %s", name, code);
				piece = fmt("{%s}", name);
			}
			free(code);
			c = close + 1;
		} else {
			piece = fmt("%c", *c);
			c++;
		}
		size_t n = strlen(piece);
		if (len + n + 1 > cap)
			o = xrealloc(o, cap = (len + n + 1) * 2);
		memcpy(o + len, piece, n + 1);
		len += n;
		free(piece);
	}
	o[len] = 0;
	return o;
}

/* The steps added to out by appending in: what one emit made. */
static void append(cJSON *out, cJSON *in)
{
	while (in->child) {
		cJSON *c = cJSON_DetachItemViaPointer(in, in->child);
		cJSON_AddItemToArray(out, c);
	}
	cJSON_Delete(in);
}

/* ---- the game's calls ---- */

static bool constant(const struct scene_val *a)
{
	return a->kind == SV_INT || a->kind == SV_FLOAT || a->kind == SV_STR;
}

/* A "cmd" calling the game's function as the scene does, or a note with its code. */
static void cmd_or_note(struct ex *x, const struct scene_step *s, cJSON *out)
{
	bool ok = s->fn >= 0 && s->fn < x->ain->nr_functions && !s->into;
	for (int k = 0; ok && k < s->nargs; k++)
		ok = constant(&s->args[k]);
	const struct ain_function *f = ok ? &x->ain->functions[s->fn] : NULL;
	if (ok && f->nr_args != s->nargs)
		ok = false;
	if (!ok) {
		char *c = code_of(s);
		note(x, out, "The game's code: %s", c);
		free(c);
		return;
	}
	cJSON *st = cJSON_CreateObject();
	cJSON_AddStringToObject(st, "cmd", code_function_name(s->fn));
	if (s->nargs) {
		cJSON *args = cJSON_AddArrayToObject(st, "args");
		for (int k = 0; k < s->nargs; k++) {
			const struct scene_val *a = &s->args[k];
			if (a->kind == SV_STR) {
				cJSON_AddItemToArray(args, cJSON_CreateString(a->text));
			} else if (a->kind == SV_FLOAT) {
				union { int32_t i; float f; } u = { .i = a->v };
				cJSON_AddItemToArray(args, cJSON_CreateNumber((double)u.f));
			} else if (f->vars[k].type.data == AIN_BOOL) {
				cJSON_AddItemToArray(args, cJSON_CreateBool(a->v != 0));
			} else {
				cJSON_AddItemToArray(args, cJSON_CreateNumber(a->v));
			}
		}
	}
	cJSON_AddItemToArray(out, st);
}

/* The step's values in roles, each a whole number written in the code; false when one is not. */
static bool ints(const struct scene_step *s, const char *const *roles, int32_t *v)
{
	for (int k = 0; roles[k]; k++)
		if (!arg_int(s, roles[k], &v[k]))
			return false;
	return true;
}

static cJSON *step_obj(const char *key, cJSON *value)
{
	cJSON *st = cJSON_CreateObject();
	cJSON_AddItemToObject(st, key, value);
	return st;
}

static void opt_int(cJSON *st, const char *key, int32_t v, int32_t def)
{
	if (v != def)
		cJSON_AddNumberToObject(st, key, v);
}

/* A picture or a sound the code works out: a note, no step. */
static bool worked_out(struct ex *x, const struct scene_step *s, const char *role, const char *what, cJSON *out)
{
	const struct scene_val *a = arg_of(s, role);
	if (!a || a->kind == SV_INT)
		return false;
	char *c = code_of(s);
	note(x, out, "The game %s here: %s", what, c);
	free(c);
	return true;
}

/* A command of the profile's (not a page's frame, not a choice's). */
static void emit_cmd(struct ex *x, const struct scene_step *s, cJSON *out)
{
	const char *k = cmd_step(s);
	int32_t v[8];
	if (s->into) {
		cmd_or_note(x, s, out);
		return;
	}
	if (!strcmp(k, "begin") || !strcmp(k, "end")) {
		x->st->left_out++;
		return;
	}
	if (!strcmp(k, "seen")) {
		int32_t flag;
		const char *name = arg_str(s, "name");
		if (!arg_int(s, "flag", &flag) || (!name && arg_of(s, "name"))) {
			cmd_or_note(x, s, out);
		} else if (flag == SEEN_ASK) {
			x->st->left_out++;
		} else if (name && (flag == 0 || flag == 1)) {
			cJSON_AddItemToArray(out, step_obj(flag ? "flag" : "unflag", cJSON_CreateString(*name ? name : x->si->name)));
		} else {
			cmd_or_note(x, s, out);
		}
		return;
	}
	static const char *const pic3[] = { "cg", "effect", "time", NULL };
	if (!strcmp(k, "wallpaper") || !strcmp(k, "mask_wallpaper") || !strcmp(k, "portrait") || !strcmp(k, "mini") ||
	    !strcmp(k, "cg") || !strcmp(k, "background")) {
		if (worked_out(x, s, "cg", "shows a picture its code works out", out))
			return;
		bool plain = ints(s, pic3, v) && v[0] >= 0 && v[1] >= 0 && v[2] >= 0;
		if (plain && !strcmp(k, "background")) {
			int32_t flag;
			const char *name = arg_str(s, "name");
			plain = name && !*name && arg_int(s, "flag", &flag) && flag == 0;
		}
		if (!plain) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateNumber(v[0]));
		opt_int(st, "effect", v[1], 1);
		opt_int(st, "time", v[2], !strcmp(k, "portrait") || !strcmp(k, "mini") ? 200 : 500);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "background_in")) {
		static const char *const r[] = { "cg", "time", NULL };
		if (worked_out(x, s, "cg", "shows a picture its code works out", out))
			return;
		int32_t flag;
		const char *name = arg_str(s, "name");
		if (!ints(s, r, v) || v[0] < 0 || v[1] < 0 || !name || *name || !arg_int(s, "flag", &flag) || flag) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateNumber(v[0]));
		opt_int(st, "time", v[1], 500);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "background_out") || !strcmp(k, "flash")) {
		static const char *const r[] = { "time", NULL };
		if (!ints(s, r, v) || v[0] < 0) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateTrue());
		opt_int(st, "time", v[0], !strcmp(k, "flash") ? 200 : 500);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "set")) {
		static const char *const layers[] = { "wallpaper", "background", "portrait", "mini", "cg" };
		bool effect = arg_of(s, "effect") != NULL;
		int32_t e = 1;
		bool ok = !effect || (arg_int(s, "effect", &e) && e >= 0);
		for (int l = 0; ok && l < 5; l++) {
			const struct scene_val *a = arg_of(s, layers[l]);
			if (a && a->kind != SV_INT) {
				char *c = code_of(s);
				note(x, out, "The game shows a picture its code works out here: %s", c);
				free(c);
				return;
			}
			ok = !a || a->v >= 0;
		}
		if (!ok) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *set = cJSON_CreateObject();
		for (int l = 0; l < 5; l++) {
			const struct scene_val *a = arg_of(s, layers[l]);
			if (a && a->v)
				cJSON_AddNumberToObject(set, layers[l], a->v);
		}
		if (!set->child)
			cJSON_AddNumberToObject(set, "wallpaper", 0);
		cJSON *st = step_obj("set", set);
		if (effect)
			cJSON_AddNumberToObject(st, "effect", e);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "black") || !strcmp(k, "white")) {
		static const char *const r[] = { "effect", "time", NULL };
		if (!ints(s, r, v) || v[0] < 0 || v[1] < 0) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateTrue());
		opt_int(st, "effect", v[0], 1);
		opt_int(st, "time", v[1], 500);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "clear") || !strcmp(k, "clear_text") || !strcmp(k, "wait_click")) {
		if (s->nargs) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON_AddItemToArray(out, step_obj(k, cJSON_CreateTrue()));
		return;
	}
	if (!strcmp(k, "shake") || !strcmp(k, "shake_face") || !strcmp(k, "shake_portrait")) {
		static const char *const r[] = { "mode", "flag", NULL };
		if (!ints(s, r, v) || v[0] < 0 || v[1]) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateTrue());
		opt_int(st, "mode", v[0], 1);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "music")) {
		static const char *const r[] = { "track", "effect", "time", NULL };
		if (worked_out(x, s, "track", "plays music its code works out", out))
			return;
		if (!ints(s, r, v) || v[0] < 0) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateNumber(v[0]));
		opt_int(st, "effect", v[1], -1);
		opt_int(st, "time", v[2], -1);
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "sound") || !strcmp(k, "jingle")) {
		static const char *const r[] = { "sound", NULL };
		if (worked_out(x, s, "sound", "plays a sound its code works out", out))
			return;
		int32_t wait = 0;
		if (!ints(s, r, v) || v[0] < 0 || (!strcmp(k, "jingle") && !arg_int(s, "wait", &wait))) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON *st = step_obj(k, cJSON_CreateNumber(v[0]));
		if (wait)
			cJSON_AddTrueToObject(st, "wait");
		cJSON_AddItemToArray(out, st);
		return;
	}
	if (!strcmp(k, "speed")) {
		static const char *const r[] = { "ms", NULL };
		if (!ints(s, r, v) || v[0] < -1) {
			cmd_or_note(x, s, out);
			return;
		}
		cJSON_AddItemToArray(out, step_obj(k, cJSON_CreateNumber(v[0])));
		return;
	}
	if (!strcmp(k, "world_map")) {
		static const char *const r[] = { "place", "x", "y", NULL };
		const char *name = arg_str(s, "text");
		if (ints(s, r, v) && name) {
			if (v[0] >= 1 && v[0] <= 40 && !*name && !v[1] && !v[2]) {
				cJSON_AddItemToArray(out, step_obj(k, cJSON_CreateNumber(v[0])));
				return;
			}
			if (!v[0] && *name && v[1] >= 0 && v[1] <= 1023 && v[2] >= 0 && v[2] <= 767) {
				cJSON *pt = cJSON_CreateObject();
				cJSON_AddNumberToObject(pt, "x", v[1]);
				cJSON_AddNumberToObject(pt, "y", v[2]);
				cJSON_AddStringToObject(pt, "name", name);
				cJSON_AddItemToArray(out, step_obj(k, pt));
				return;
			}
		}
		cmd_or_note(x, s, out);
		return;
	}
	cmd_or_note(x, s, out);
}

/* ---- tests ---- */

static cJSON *var_test(const char *name, const char *op, int32_t k)
{
	cJSON *c = cJSON_CreateObject();
	cJSON_AddStringToObject(c, "var", name);
	if (!strcmp(op, "==") || !strcmp(op, "!=")) {
		cJSON_AddNumberToObject(c, "is", k);
	} else if (!strcmp(op, "<")) {
		cJSON_AddNumberToObject(c, "at_most", (double)k - 1);
	} else if (!strcmp(op, "<=")) {
		cJSON_AddNumberToObject(c, "at_most", k);
	} else if (!strcmp(op, ">")) {
		cJSON_AddNumberToObject(c, "at_least", (double)k + 1);
	} else {
		cJSON_AddNumberToObject(c, "at_least", k);
	}
	if (!strcmp(op, "!=")) {
		cJSON *n = cJSON_CreateObject();
		cJSON_AddItemToObject(n, "not", c);
		return n;
	}
	return c;
}

static cJSON *not_of(cJSON *c)
{
	cJSON *n = cJSON_CreateObject();
	cJSON_AddItemToObject(n, "not", c);
	return n;
}

static const char *flip(const char *op)
{
	return !strcmp(op, "<") ? ">" : !strcmp(op, ">") ? "<" : !strcmp(op, "<=") ? ">=" : !strcmp(op, ">=") ? "<=" : op;
}

static bool holds(const char *op, int64_t a, int64_t b)
{
	return !strcmp(op, "==") ? a == b : !strcmp(op, "!=") ? a != b : !strcmp(op, "<") ? a < b
	     : !strcmp(op, "<=") ? a <= b : !strcmp(op, ">") ? a > b : a >= b;
}

/* "E op k" true for a function that answers 0 or 1 (or 0 and more): 1 when it holds for every answer
 * of 1 and more and not for 0, 0 the other way, -1 when it depends. */
static int truth(const char *op, int32_t k)
{
	bool at0 = holds(op, 0, k), at1 = holds(op, 1, k), at5 = holds(op, 5, k);
	if (!at0 && at1 && at5)
		return 1;
	if (at0 && !at1 && !at5)
		return 0;
	return -1;
}

struct ctest {
	struct ex *x;
	struct parser *p;
	bool values;          /* a value of the game's code was named */
	char *rand_note;      /* RAND's chance rounded */
};

static cJSON *test_of(struct ctest *t, int n);

/* "E op k", E the game's code. */
static cJSON *compare(struct ctest *t, int e, const char *op, int32_t k)
{
	struct parser *p = t->p;
	e = unparen(p, e);
	char *fn = callee(p, e);
	const struct pnode *c = &p->n[e];
	int32_t a0 = 0, a1 = 0;
	cJSON *r = NULL;
	if (fn && c->nargs >= 1 && const_int(p, c->args[0], &a0)) {
		int yes = truth(op, k);
		if (!strcmp(fn, "ＰＴＡ有無／固有") && c->nargs == 1 && a0 >= 1 && yes >= 0) {
			r = step_obj("in_party", cJSON_CreateNumber(a0));
		} else if (!strcmp(fn, "Ｉ有無") && c->nargs == 3 && a0 >= 1 && const_int(p, c->args[1], &a1) && !a1 &&
		           p->n[unparen(p, c->args[2])].kind == P_STR && !*p->n[unparen(p, c->args[2])].str && yes >= 0) {
			r = step_obj("has_item", cJSON_CreateNumber(a0));
		} else if (!strcmp(fn, "クリア確認") && c->nargs == 1 && a0 >= 1 && yes >= 0) {
			r = step_obj("cleared", cJSON_CreateNumber(a0));
		} else if (!strcmp(fn, "RAND") && c->nargs == 1 && a0 >= 1 && a0 <= 100000) {
			int hits = 0;
			for (int64_t v = 1; v <= a0; v++)
				hits += holds(op, v, k);
			int pc = (int)floor(100.0 * hits / a0 + 0.5);
			if ((100 * hits) % a0 && !t->rand_note)
				t->rand_note = fmt("RAND(%d) %s %d holds %d times in %d, %d in 100 here", a0, op, k, hits, a0, pc);
			free(fn);
			return step_obj("chance", cJSON_CreateNumber(pc));
		}
		if (r) {
			free(fn);
			return yes ? r : not_of(r);
		}
	}
	if (fn && !strcmp(fn, "EV") && c->nargs == 2 && p->n[unparen(p, c->args[0])].kind == P_STR &&
	    const_int(p, c->args[1], &a1) && a1 == SEEN_ASK && truth(op, k) >= 0) {
		const char *name = p->n[unparen(p, c->args[0])].str;
		r = step_obj("seen", cJSON_CreateString(*name ? name : t->x->si->name));
		free(fn);
		return truth(op, k) ? r : not_of(r);
	}
	free(fn);
	char *code = node_text(p, e);
	const char *name = value_name(t->x, code, false, NULL);
	free(code);
	t->values = true;
	return var_test(name, op, k);
}

static bool is_cmp(const char *op)
{
	return !strcmp(op, "==") || !strcmp(op, "!=") || !strcmp(op, "<") || !strcmp(op, "<=") || !strcmp(op, ">") ||
	       !strcmp(op, ">=");
}

/* A test no condition names: a value that is 1 when the game's test holds. */
static cJSON *test_value(struct ctest *t, const char *code)
{
	bool fresh;
	const char *name = value_name(t->x, code, false, &fresh);
	if (fresh && !strncmp(name, "game_value_", 11)) {
		/* named as a test: game_test_N */
		struct ex *x = t->x;
		free(x->vals[x->nvals - 1].name);
		x->nvalue--;
		x->vals[x->nvals - 1].name = fmt("game_test_%d", ++x->ntest);
		name = x->vals[x->nvals - 1].name;
	}
	t->values = true;
	cJSON *c = cJSON_CreateObject();
	cJSON_AddStringToObject(c, "var", name);
	cJSON_AddNumberToObject(c, "at_least", 1);
	return c;
}

static void list_into(struct ctest *t, int n, const char *op, cJSON *list)
{
	n = unparen(t->p, n);
	const struct pnode *x = &t->p->n[n];
	if (x->kind == P_BIN && !strcmp(x->op, op)) {
		list_into(t, x->a, op, list);
		list_into(t, x->b, op, list);
	} else {
		cJSON_AddItemToArray(list, test_of(t, n));
	}
}

static cJSON *test_of(struct ctest *t, int n)
{
	struct parser *p = t->p;
	n = unparen(p, n);
	const struct pnode *x = &p->n[n];
	if (x->kind == P_BIN && (!strcmp(x->op, "&&") || !strcmp(x->op, "||"))) {
		cJSON *c = cJSON_CreateObject();
		cJSON *list = cJSON_AddArrayToObject(c, !strcmp(x->op, "&&") ? "all" : "any");
		list_into(t, n, x->op, list);
		return c;
	}
	if (x->kind == P_UNARY && !strcmp(x->op, "!")) {
		cJSON *in = test_of(t, x->a);
		/* !(not X) is X */
		if (cJSON_GetObjectItemCaseSensitive(in, "not") && !in->child->next) {
			cJSON *y = cJSON_DetachItemFromObjectCaseSensitive(in, "not");
			cJSON_Delete(in);
			return y;
		}
		return not_of(in);
	}
	if (x->kind == P_BIN && is_cmp(x->op)) {
		int32_t ka, kb;
		bool ca = const_int(p, x->a, &ka), cb = const_int(p, x->b, &kb);
		if (cb && !ca)
			return compare(t, x->a, x->op, kb);
		if (ca && !cb)
			return compare(t, x->b, flip(x->op), ka);
		int s = unparen(p, x->b);
		if ((!strcmp(x->op, "==") || !strcmp(x->op, "!=")) && p->n[s].kind == P_STR) {
			char *code = node_text(p, x->a);
			const char *name = value_name(t->x, code, false, NULL);
			free(code);
			t->values = true;
			cJSON *c = cJSON_CreateObject();
			cJSON_AddStringToObject(c, "var", name);
			cJSON_AddStringToObject(c, "is", p->n[s].str);
			return !strcmp(x->op, "!=") ? not_of(c) : c;
		}
		char *code = node_text(p, n);
		cJSON *c = test_value(t, code);
		free(code);
		return c;
	}
	/* a value tested as true: not 0 */
	return compare(t, n, "!=", 0);
}

/* The game's test (its code, or NULL when not read) as a condition; a note before it in out when it
 * names a value of the game's. */
static cJSON *condition(struct ex *x, const char *code, cJSON *out)
{
	struct parser p;
	memset(&p, 0, sizeof p);
	struct ctest t = { .x = x, .p = &p };
	cJSON *c;
	int root = code ? parse(&p, code) : -1;
	if (root < 0) {
		c = test_value(&t, code ? code : "(code)");
	} else {
		c = test_of(&t, root);
	}
	if (t.values)
		note(x, out, "The game tests: %s", code ? code : "(code the reader could not read)");
	if (t.rand_note)
		note(x, out, "The game's chance: %s", t.rand_note);
	free(t.rand_note);
	parser_free(&p);
	return c;
}

/* ---- the steps ---- */

static void emit_list(struct ex *x, struct node *v, int n, cJSON *out);

static cJSON *emit_block(struct ex *x, struct node *v, int n)
{
	cJSON *a = cJSON_CreateArray();
	emit_list(x, v, n, a);
	return a;
}

/* A page's frame: its command, face and name, for joining pages. */
static char *frame_key(struct ex *x, const struct scene_step *pg)
{
	if (pg->frame < 0)
		return xstrdup("-");
	const struct scene_step *f = &x->d->steps[pg->frame];
	size_t cap = 32, len = 0;
	char *k = xmalloc(cap);
	len = (size_t)snprintf(k, cap, "%d", f->cmd);
	for (int i = 0; i < f->nargs; i++) {
		size_t n = strlen(f->args[i].text) + 8;
		if (len + n + 1 > cap)
			k = xrealloc(k, cap = (len + n + 1) * 2);
		len += (size_t)sprintf(k + len, "|%d:%s", f->args[i].kind, f->args[i].text);
	}
	return k;
}

static bool waits(const struct scene_step *pg)
{
	const struct scene_cmd *w = scene_cmd(pg->wait);
	return w && !strcmp(w->step, "wait");
}

/* The pages from v[k]: one step for the run in one frame. The node after the run. */
static int emit_pages(struct ex *x, struct node *v, int n, int k, cJSON *out)
{
	const struct scene_step *first = step_of(x, &v[k]);
	char *key = frame_key(x, first);
	int idx[512], np = 0;
	idx[np++] = k;
	int j = k + 1;
	while (np < 512 && waits(step_of(x, &v[idx[np - 1]]))) {
		int jj = j;
		while (jj < n) {
			const struct scene_step *s = step_of(x, &v[jj]);
			if (s->kind != SS_STEP || !s->used || v[jj].kids)
				break;
			const struct scene_step pg = { .frame = v[jj].s };
			char *fk = frame_key(x, &pg);
			bool same = !strcmp(fk, key);
			free(fk);
			if (!same)
				break;
			jj++;
		}
		if (jj >= n || step_of(x, &v[jj])->kind != SS_PAGE || v[jj].kids)
			break;
		char *k2 = frame_key(x, step_of(x, &v[jj]));
		bool same = !strcmp(k2, key);
		free(k2);
		if (!same)
			break;
		idx[np++] = jj;
		j = jj + 1;
	}
	free(key);

	const struct scene_step *f = first->frame >= 0 ? &x->d->steps[first->frame] : NULL;
	const struct scene_cmd *c = f ? scene_cmd(f->cmd) : NULL;
	const char *kind = c ? c->step : "narrate";
	cJSON *notes = cJSON_CreateArray();
	cJSON *st = cJSON_CreateObject();
	cJSON *text = np > 1 ? cJSON_CreateArray() : NULL;
	for (int i = 0; i < np; i++) {
		char *t = line_text(x, step_of(x, &v[idx[i]])->text, notes);
		if (text)
			cJSON_AddItemToArray(text, cJSON_CreateString(t));
		else
			text = cJSON_CreateString(t);
		free(t);
	}
	x->st->pages += np;
	if (!strcmp(kind, "narrate")) {
		cJSON_AddItemToObject(st, "narrate", text);
	} else {
		int32_t face = 0;
		if (!arg_int(f, "face", &face) || face < 0) {
			char *code = code_of(f);
			note(x, notes, "The game picks the face here: %s", code);
			free(code);
			face = 0;
		}
		cJSON_AddNumberToObject(st, kind, face);
		cJSON_AddItemToObject(st, "text", text);
		const struct scene_val *name = arg_of(f, "name");
		if (name && name->kind == SV_STR && name->text[0]) {
			cJSON_AddStringToObject(st, "name", name->text);
		} else if (name && name->kind != SV_STR) {
			char *braced = fmt("{%s}", name->text);
			char *t = line_text(x, braced, notes);
			cJSON_AddStringToObject(st, "name", t);
			free(t);
			free(braced);
		}
		if (scene_opt(c, "hide_face"))
			cJSON_AddTrueToObject(st, "hide_face");
	}
	if (c && scene_opt(c, "paper"))
		cJSON_AddTrueToObject(st, "paper");
	if (c && scene_opt(c, "page"))
		cJSON_AddTrueToObject(st, "page");
	if (!waits(step_of(x, &v[idx[np - 1]])))
		cJSON_AddFalseToObject(st, "wait");
	append(out, notes);
	cJSON_AddItemToArray(out, st);
	return idx[np - 1] + 1;
}

/* "if (V == k)", V the variable code: k, else INT32_MIN. */
static int32_t tests_var(struct ex *x, const struct scene_step *s, const char *var)
{
	if (s->kind != SS_IF || !s->text)
		return INT32_MIN;
	struct parser p;
	int root = parse(&p, s->text);
	int32_t k = INT32_MIN;
	if (root >= 0) {
		const struct pnode *b = &p.n[unparen(&p, root)];
		if (b->kind == P_BIN && !strcmp(b->op, "==")) {
			char *a = node_text(&p, b->a);
			if (!strcmp(a, var) && const_int(&p, b->b, &k)) {
				/* k */
			} else {
				k = INT32_MIN;
			}
			free(a);
		}
	}
	parser_free(&p);
	return k;
}

/* A switch's case labels: whole numbers and texts, and default. False when not read. */
struct labels {
	int32_t v[64];
	char *s[64];
	int n;
	bool def;
};

static bool case_labels(const char *text, struct labels *l)
{
	memset(l, 0, sizeof *l);
	if (!text)
		return false;
	if (!strcmp(text, "default:")) {
		l->def = true;
		return true;
	}
	if (strncmp(text, "case ", 5))
		return false;
	size_t len = strlen(text);
	if (len < 7 || text[len - 1] != ':')
		return false;
	char *in = fmt("%.*s", (int)(len - 6), text + 5);
	struct parser p;
	memset(&p, 0, sizeof p);
	p.src = in;
	tokenize(&p);
	bool ok = !p.bad;
	for (int i = 0; ok && i < p.nt && p.t[i].kind != T_END;) {
		struct tok *t = &p.t[i];
		bool neg = t->kind == T_OP && !strcmp(t->op, "-");
		if (neg)
			t = &p.t[++i];
		if (l->n >= 64) {
			ok = false;
		} else if (t->kind == T_INT) {
			l->v[l->n] = neg ? (int32_t)(0u - (uint32_t)t->ival) : t->ival;
			l->s[l->n++] = NULL;
		} else if (t->kind == T_STR && !neg) {
			l->s[l->n++] = xstrdup(t->str);
		} else if (t->kind == T_NAME && !neg && t->end - t->start == 7 && !strncmp(in + t->start, "default", 7)) {
			l->def = true;
		} else {
			ok = false;
		}
		i++;
		if (ok && p.t[i].kind != T_END) {
			if (p.t[i].kind == T_OP && !strcmp(p.t[i].op, ","))
				i++;
			else
				ok = false;
		}
	}
	parser_free(&p);
	free(in);
	if (!ok) {
		for (int i = 0; i < l->n; i++)
			free(l->s[i]);
		l->n = 0;
	}
	return ok;
}

static void labels_free(struct labels *l)
{
	for (int i = 0; i < l->n; i++)
		free(l->s[i]);
}

static bool ends_flow(struct ex *x, const struct node *v, int n)
{
	if (!n)
		return false;
	int k = step_of(x, &v[n - 1])->kind;
	return k == SS_BREAK || k == SS_RETURN || k == SS_CONTINUE;
}

/* A switch's cases, each with its steps and the steps the reader left at the case's own depth after
 * it (the last case's, where the switch ends with the function's code); c NULL for steps before the
 * first case. Free with groups_free. */
struct case_grp {
	const struct scene_step *c;
	struct node *body;
	int n;
};

static struct case_grp *case_groups(struct ex *x, const struct node *sw, int *ng)
{
	struct case_grp *g = xcalloc(sw->nkids ? sw->nkids : 1, sizeof *g);
	*ng = 0;
	for (int i = 0; i < sw->nkids; i++) {
		const struct node *k = &sw->kids[i];
		const struct scene_step *s = step_of(x, k);
		if (s->kind == SS_CASE) {
			struct case_grp *c = &g[(*ng)++];
			c->c = s;
			c->n = k->nkids;
			c->body = xmalloc((size_t)(k->nkids ? k->nkids : 1) * sizeof *c->body);
			if (k->nkids)
				memcpy(c->body, k->kids, (size_t)k->nkids * sizeof *c->body);
			continue;
		}
		if (!*ng)
			(*ng)++;
		struct case_grp *c = &g[*ng - 1];
		c->body = xrealloc(c->body, (size_t)(c->n + 1) * sizeof *c->body);
		c->body[c->n++] = *k;
	}
	return g;
}

static void groups_free(struct case_grp *g, int ng)
{
	for (int i = 0; i < ng; i++)
		free(g[i].body);
	free(g);
}

/* A case's steps (its last break left out), then the next cases' while one ends with none. */
static void case_steps(struct ex *x, struct case_grp *g, int ng, int i, cJSON *out)
{
	for (int j = i; j < ng; j++) {
		struct node *body = g[j].body;
		int n = g[j].n;
		bool brk = n && step_of(x, &body[n - 1])->kind == SS_BREAK;
		emit_list(x, body, brk ? n - 1 : n, out);
		if (ends_flow(x, body, n))
			return;
	}
}

static bool last_is_end(cJSON *list)
{
	cJSON *last = list ? cJSON_GetArrayItem(list, cJSON_GetArraySize(list) - 1) : NULL;
	return last && (cJSON_GetObjectItemCaseSensitive(last, "end") || cJSON_GetObjectItemCaseSensitive(last, "goto"));
}

/* A switch on V: an "if" for each case, the default after them. */
static void emit_switch(struct ex *x, const struct node *sw, cJSON *out)
{
	const struct scene_step *s = step_of(x, sw);
	const char *t = s->text ? s->text : "";
	size_t len = strlen(t);
	if (strncmp(t, "switch (", 8) || len < 10 || t[len - 1] != ')') {
		note(x, out, "The game's code: %s", t);
		emit_list(x, sw->kids, sw->nkids, out);
		return;
	}
	char *code = fmt("%.*s", (int)(len - 9), t + 8);
	struct parser p;
	int root = parse(&p, code);
	char *vcode = root >= 0 ? node_text(&p, root) : xstrdup(code);
	parser_free(&p);
	const char *name = value_name(x, vcode, false, NULL);
	if (strcmp(name, vcode))
		note(x, out, "The game picks one of these by %s (as %s)", vcode, name);
	else
		note(x, out, "The game picks one of these by %s", vcode);
	free(code);
	free(vcode);

	int label = ++x->nlabels;
	x->brk[x->nbrk++] = (struct brk){ .loop = false, .label = label };
	int def = -1, ng;
	struct case_grp *g = case_groups(x, sw, &ng);
	cJSON *ifs = cJSON_CreateArray();
	struct labels pend;      /* the values of empty cases before this one, which run its steps */
	memset(&pend, 0, sizeof pend);
	for (int i = 0; i < ng; i++) {
		const struct scene_step *c = g[i].c;
		struct labels l;
		if (!c) {
			note(x, ifs, "The game's code before the switch's first case, never run:");
			emit_list(x, g[i].body, g[i].n, ifs);
			continue;
		}
		if (!case_labels(c->text, &l)) {
			note(x, ifs, "The game's code: %s", c->text ? c->text : "(code)");
			continue;
		}
		if (l.def) {
			/* the empty cases before it match no "if", so they reach the default's steps too */
			def = i;
			labels_free(&l);
			labels_free(&pend);
			memset(&pend, 0, sizeof pend);
			continue;
		} else if (!g[i].n && i + 1 < ng && g[i + 1].c && pend.n + l.n <= 64) {
			for (int k = 0; k < l.n; k++) {
				pend.v[pend.n] = l.v[k];
				pend.s[pend.n++] = l.s[k];
			}
			continue;
		} else if (pend.n && pend.n + l.n <= 64) {
			for (int k = 0; k < l.n; k++) {
				pend.v[pend.n] = l.v[k];
				pend.s[pend.n++] = l.s[k];
			}
			l = pend;
			memset(&pend, 0, sizeof pend);
		} else {
			labels_free(&pend);
			memset(&pend, 0, sizeof pend);
		}
		cJSON *cond;
		if (l.n == 1) {
			cond = cJSON_CreateObject();
			cJSON_AddStringToObject(cond, "var", name);
			cJSON_AddItemToObject(cond, "is", l.s[0] ? cJSON_CreateString(l.s[0]) : cJSON_CreateNumber(l.v[0]));
		} else {
			cond = cJSON_CreateObject();
			cJSON *any = cJSON_AddArrayToObject(cond, "any");
			for (int k = 0; k < l.n; k++) {
				cJSON *one = cJSON_CreateObject();
				cJSON_AddStringToObject(one, "var", name);
				cJSON_AddItemToObject(one, "is", l.s[k] ? cJSON_CreateString(l.s[k]) : cJSON_CreateNumber(l.v[k]));
				cJSON_AddItemToArray(any, one);
			}
		}
		labels_free(&l);
		cJSON *then = cJSON_CreateArray();
		case_steps(x, g, ng, i, then);
		cJSON *st = cJSON_CreateObject();
		cJSON_AddItemToObject(st, "if", cond);
		cJSON_AddItemToObject(st, "then", then);
		cJSON_AddItemToArray(ifs, st);
	}
	labels_free(&pend);
	cJSON *dflt = cJSON_CreateArray();
	if (def >= 0)
		case_steps(x, g, ng, def, dflt);
	groups_free(g, ng);
	if (cJSON_GetArraySize(dflt)) {
		/* each case leaves before the default */
		for (cJSON *st = ifs->child; st; st = st->next) {
			cJSON *then = cJSON_GetObjectItemCaseSensitive(st, "then");
			if (then && !last_is_end(then)) {
				char *l = fmt("after_switch_%d", label);
				cJSON_AddItemToArray(then, step_obj("goto", cJSON_CreateString(l)));
				free(l);
				x->brk[x->nbrk - 1].used = true;
			}
		}
	}
	for (cJSON *st = ifs->child; st; st = st->next) {
		cJSON *then = cJSON_GetObjectItemCaseSensitive(st, "then");
		if (then && !cJSON_GetArraySize(then))
			cJSON_AddItemToArray(then, step_obj("note", cJSON_CreateString("The game does nothing here")));
	}
	append(out, ifs);
	append(out, dflt);
	bool used = x->brk[--x->nbrk].used;
	if (used) {
		char *l = fmt("after_switch_%d", label);
		cJSON_AddItemToArray(out, step_obj("label", cJSON_CreateString(l)));
		free(l);
	}
}

/* A goto to the label L in these steps or the steps inside them. */
static bool goes_to(const cJSON *v, const char *l)
{
	if (cJSON_IsString(v))
		return false;
	for (const cJSON *c = v ? v->child : NULL; c; c = c->next) {
		if (c->string && !strcmp(c->string, "goto") && cJSON_IsString(c) && !strcmp(c->valuestring, l))
			return true;
		if ((cJSON_IsArray(c) || cJSON_IsObject(c)) && goes_to(c, l))
			return true;
	}
	return false;
}

static void emit_loop(struct ex *x, const struct node *lp, cJSON *out)
{
	const struct scene_step *s = step_of(x, lp);
	const char *t = s->text ? s->text : "loop";
	char *cond = NULL;
	size_t len = strlen(t);
	if (!strncmp(t, "while (", 7) && len > 8 && t[len - 1] == ')') {
		cond = fmt("%.*s", (int)(len - 8), t + 7);
	} else if (!strncmp(t, "for (; ", 7)) {
		const char *semi = strstr(t + 7, "; ");
		if (semi)
			cond = fmt("%.*s", (int)(semi - t - 7), t + 7);
	}
	note(x, out, "The game repeats these steps (%s); here they play once", t);
	bool cond_given = cond != NULL;
	int label = ++x->nlabels;
	x->brk[x->nbrk++] = (struct brk){ .loop = true, .label = label };
	if (cond) {
		cJSON *st = cJSON_CreateObject();
		cJSON_AddItemToObject(st, "if", condition(x, cond, out));
		cJSON *then = emit_block(x, lp->kids, lp->nkids);
		if (!cJSON_GetArraySize(then))
			cJSON_AddItemToArray(then, step_obj("note", cJSON_CreateString("The game does nothing here")));
		cJSON_AddItemToObject(st, "then", then);
		cJSON_AddItemToArray(out, st);
	} else {
		emit_list(x, lp->kids, lp->nkids, out);
	}
	free(cond);
	if (x->brk[--x->nbrk].used) {
		char *l = fmt("after_loop_%d", label);
		/* a break as the body's last step goes where the steps go anyway */
		cJSON *body = cJSON_GetArrayItem(out, cJSON_GetArraySize(out) - 1);
		cJSON *then = cJSON_GetObjectItemCaseSensitive(body, "then");
		cJSON *arr = then && cond_given ? then : out;
		cJSON *last = cJSON_GetArrayItem(arr, cJSON_GetArraySize(arr) - 1);
		cJSON *to = cJSON_GetObjectItemCaseSensitive(last, "goto");
		if (cJSON_IsString(to) && !strcmp(to->valuestring, l)) {
			cJSON_DeleteItemFromArray(arr, cJSON_GetArraySize(arr) - 1);
			if (!cJSON_GetArraySize(arr))
				cJSON_AddItemToArray(arr, step_obj("note", cJSON_CreateString("The game does nothing here")));
		}
		if (goes_to(out, l))
			cJSON_AddItemToArray(out, step_obj("label", cJSON_CreateString(l)));
		free(l);
	}
}

/* A break, or a continue (the loop is played once: after it). */
static void emit_leave(struct ex *x, const struct scene_step *s, cJSON *out)
{
	int k = x->nbrk - 1;
	if (s->kind == SS_CONTINUE) {
		int skip = s->text ? 1 : 0;   /* "continue (the loop around this one)" */
		for (; k >= 0; k--)
			if (x->brk[k].loop && skip-- == 0)
				break;
	}
	if (k < 0) {
		note(x, out, "The game's code: %s", s->kind == SS_BREAK ? "break" : s->text ? s->text : "continue");
		return;
	}
	x->brk[k].used = true;
	char *l = fmt("after_%s_%d", x->brk[k].loop ? "loop" : "switch", x->brk[k].label);
	cJSON_AddItemToArray(out, step_obj("goto", cJSON_CreateString(l)));
	free(l);
}

/* A seen test: "if (イベント(0)) return" (or the same on EV's question). */
static bool seen_test(struct ex *x, const struct node *n)
{
	const struct scene_step *s = step_of(x, n);
	if (s->kind != SS_IF || !s->text || n->nkids != 1 || step_of(x, &n->kids[0])->kind != SS_RETURN)
		return false;
	return !strcmp(s->text, "イベント(0)") || !strncmp(s->text, "EV(\"\", -2147483648)", 19);
}

/* A row of a choice: its id, text and look. */
static cJSON *choice_row(struct ex *x, const struct scene_step *s, int place, cJSON *cond, cJSON *notes, int32_t *id)
{
	static const char *const opt[] = { "r", "g", "b", NULL };
	const struct scene_val *t = arg_of(s, "text");
	if (!arg_int(s, "id", id) || !t)
		return NULL;
	char *text;
	if (t->kind == SV_STR) {
		text = xstrdup(t->text);
	} else {
		char *braced = fmt("{%s}", t->text);
		text = line_text(x, braced, notes);
		free(braced);
	}
	int32_t rgb[3] = { -1, -1, -1 }, sound = -1;
	for (int k = 0; opt[k]; k++)
		if (!arg_int(s, opt[k], &rgb[k]) && arg_of(s, opt[k]))
			rgb[k] = -2;
	const struct scene_val *comment = arg_of(s, "comment");
	if (arg_of(s, "sound") && !arg_int(s, "sound", &sound))
		sound = -2;
	bool plain = *id == place && !cond && rgb[0] == -1 && rgb[1] == -1 && rgb[2] == -1 && sound == -1 &&
	             (!comment || (comment->kind == SV_STR && !comment->text[0])) && strcmp(text, "-");
	if (plain) {
		cJSON *r = cJSON_CreateString(text);
		free(text);
		return r;
	}
	cJSON *r = cJSON_CreateObject();
	cJSON_AddStringToObject(r, "text", text);
	free(text);
	if (*id != place)
		cJSON_AddNumberToObject(r, "id", *id);
	if (comment && (comment->kind != SV_STR || comment->text[0])) {
		if (comment->kind == SV_STR) {
			cJSON_AddStringToObject(r, "comment", comment->text);
		} else {
			char *braced = fmt("{%s}", comment->text);
			char *c = line_text(x, braced, notes);
			cJSON_AddStringToObject(r, "comment", c);
			free(c);
			free(braced);
		}
	}
	const char *names[3] = { "r", "g", "b" };
	for (int k = 0; k < 3; k++)
		if (rgb[k] >= 0 && rgb[k] <= 255)
			cJSON_AddNumberToObject(r, names[k], rgb[k]);
	if (sound >= 0)
		cJSON_AddNumberToObject(r, "sound", sound);
	if (cond)
		cJSON_AddItemToObject(r, "if", cond);
	return r;
}

struct rows {
	cJSON *list;
	int32_t ids[256];
	cJSON *items[256];
	bool given[256];   /* steps given */
	int n;          /* rows that pick, in ids and items */
	int place;      /* the rows and lines so far */
	bool bad;
};

/* The rows in v (a test around some), into r; other steps into before. */
static void collect_rows(struct ex *x, struct node *v, int n, cJSON *cond, struct rows *r, cJSON *before)
{
	for (int k = 0; k < n; k++) {
		const struct scene_step *s = step_of(x, &v[k]);
		if (is_cmd(s, "choice_line") && !v[k].kids) {
			cJSON_AddItemToArray(r->list, cJSON_CreateString("-"));
			r->place++;
		} else if (is_cmd(s, "choice_row") && !v[k].kids && !s->into) {
			int32_t id = INT32_MIN;
			cJSON *rc = cond ? cJSON_Duplicate(cond, 1) : NULL;
			cJSON *row = choice_row(x, s, r->place + 1, rc, before, &id);
			bool dup = false;
			for (int i = 0; i < r->n; i++)
				dup = dup || r->ids[i] == id;
			if (!row || dup || r->n >= 256) {
				if (row)
					cJSON_Delete(row);
				else if (rc)
					cJSON_Delete(rc);
				r->bad = true;
				cmd_or_note(x, s, before);
				continue;
			}
			r->place++;
			cJSON_AddItemToArray(r->list, row);
			r->ids[r->n] = id;
			r->items[r->n++] = row;
		} else if (s->kind == SS_IF && k + 1 < n && step_of(x, &v[k + 1])->kind == SS_ELSE) {
			emit_list(x, &v[k], 2, before);
			k++;
		} else if (s->kind == SS_IF && v[k].nkids) {
			bool rows_only = true;
			for (int i = 0; rows_only && i < v[k].nkids; i++) {
				const struct scene_step *c = step_of(x, &v[k].kids[i]);
				rows_only = (is_cmd(c, "choice_row") || is_cmd(c, "choice_line")) && !v[k].kids[i].kids;
			}
			if (!rows_only) {
				emit_list(x, &v[k], 1, before);
				continue;
			}
			cJSON *c = condition(x, s->text, before);
			if (cond) {
				cJSON *all = cJSON_CreateObject();
				cJSON *list = cJSON_AddArrayToObject(all, "all");
				cJSON_AddItemToArray(list, cJSON_Duplicate(cond, 1));
				cJSON_AddItemToArray(list, c);
				c = all;
			}
			collect_rows(x, v[k].kids, v[k].nkids, c, r, before);
			cJSON_Delete(c);
		} else {
			emit_list(x, &v[k], 1, before);
		}
	}
}

/* The row of the id that has no steps yet, or -1. */
static int row_of(const struct rows *r, int32_t id)
{
	for (int i = 0; i < r->n; i++)
		if (r->ids[i] == id)
			return r->given[i] ? -1 : i;
	return -1;
}

/* The row's steps (taken; an empty list dropped). */
static void row_steps(struct rows *r, int i, cJSON *steps)
{
	r->given[i] = true;
	if (!cJSON_GetArraySize(steps)) {
		cJSON_Delete(steps);
		return;
	}
	cJSON *row = r->items[i];
	if (cJSON_IsString(row)) {
		/* a plain row given steps: an object */
		cJSON *o = cJSON_CreateObject();
		cJSON_AddStringToObject(o, "text", row->valuestring);
		cJSON_ReplaceItemViaPointer(r->list, row, o);
		r->items[i] = row = o;
	}
	cJSON_AddItemToObject(row, "steps", steps);
}

/* A choice from v[k] (its begin): its rows, then the choice; the tests of its answer after it as its
 * rows' steps. The node after what it took. */
static int emit_choice(struct ex *x, struct node *v, int n, int k, cJSON *out)
{
	int end = -1;
	for (int j = k + 1; j < n; j++) {
		const struct scene_step *s = step_of(x, &v[j]);
		if (is_cmd(s, "choice_begin"))
			break;
		if (is_cmd(s, "choice")) {
			end = j;
			break;
		}
	}
	const struct scene_step *b = step_of(x, &v[k]);
	if (end < 0 || v[k].kids) {
		cmd_or_note(x, b, out);
		return k + 1;
	}
	struct rows r = { .list = cJSON_CreateArray() };
	cJSON *before = cJSON_CreateArray();
	collect_rows(x, v + k + 1, end - k - 1, NULL, &r, before);
	const struct scene_step *ch = step_of(x, &v[end]);
	append(out, before);
	if (!r.n) {
		cJSON_Delete(r.list);
		note(x, out, "The game's choice has no row of its own here");
		cmd_or_note(x, b, out);
		cmd_or_note(x, ch, out);
		return end + 1;
	}
	cJSON *st = cJSON_CreateObject();
	cJSON_AddItemToObject(st, "choice", r.list);
	int32_t xy[2];
	if (arg_int(b, "x", &xy[0]) && arg_int(b, "y", &xy[1])) {
		cJSON_AddNumberToObject(st, "x", xy[0]);
		cJSON_AddNumberToObject(st, "y", xy[1]);
	} else if (arg_of(b, "x")) {
		char *c = code_of(b);
		note(x, out, "The game places the choice here: %s", c);
		free(c);
	}
	static const char *const opts[] = { "cancel", "effect", "speed", "auto", NULL };
	for (int o = 0; opts[o]; o++) {
		int32_t val;
		if (arg_of(ch, opts[o]) && (!arg_int(ch, opts[o], &val) || val)) {
			char *c = code_of(ch);
			note(x, out, "The game's choice: %s (RQ MOD's has no cancel and shows its rows at once)", c);
			free(c);
			break;
		}
	}
	const char *var = ch->into;
	if (var) {
		cJSON_AddStringToObject(st, "into", value_name(x, var, false, NULL));
		for (int k = 0; k < x->nvals; k++)
			if (!x->vals[k].text && !strcmp(x->vals[k].code, var))
				x->vals[k].chosen = true;
	}
	cJSON_AddItemToArray(out, st);
	int next = end + 1;
	if (!var)
		return next;
	/* the answer's tests right after it: if (rr == 1) {...} if (rr == 2) {...} */
	while (next < n) {
		const struct scene_step *s = step_of(x, &v[next]);
		if (next + 1 < n && step_of(x, &v[next + 1])->kind == SS_ELSE)
			break;
		int32_t id = tests_var(x, s, var);
		int row = id != INT32_MIN ? row_of(&r, id) : -1;
		if (row < 0)
			break;
		row_steps(&r, row, emit_block(x, v[next].kids, v[next].nkids));
		next++;
	}
	/* or a switch on it */
	if (next == end + 1 && next < n) {
		const struct scene_step *s = step_of(x, &v[next]);
		char *want = fmt("switch (%s)", var);
		bool on = s->kind == SS_SWITCH && s->text && !strcmp(s->text, want);
		free(want);
		int ng = 0;
		struct case_grp *g = on ? case_groups(x, &v[next], &ng) : NULL;
		bool ok = on;
		for (int i = 0; ok && i < ng; i++) {
			struct labels l;
			ok = g[i].c && case_labels(g[i].c->text, &l);
			if (ok) {
				for (int j = 0; j < l.n; j++)
					ok = ok && !l.s[j];
				ok = ok && !l.def;
				labels_free(&l);
			}
		}
		if (ok) {
			for (int i = 0; i < ng; i++) {
				struct labels l;
				case_labels(g[i].c->text, &l);
				cJSON *steps = cJSON_CreateArray();
				x->brk[x->nbrk++] = (struct brk){ .loop = false, .label = ++x->nlabels };
				case_steps(x, g, ng, i, steps);
				bool used = x->brk[--x->nbrk].used;
				if (used) {
					/* a break inside: leave the row */
					char *lb = fmt("after_switch_%d", x->brk[x->nbrk].label);
					cJSON_AddItemToArray(steps, step_obj("label", cJSON_CreateString(lb)));
					free(lb);
				}
				for (int j = 0; j < l.n; j++) {
					int row = row_of(&r, l.v[j]);
					if (row >= 0)
						row_steps(&r, row, cJSON_Duplicate(steps, 1));
				}
				cJSON_Delete(steps);
				labels_free(&l);
			}
			next++;
		}
		if (g)
			groups_free(g, ng);
	}
	return next;
}

static void emit_list(struct ex *x, struct node *v, int n, cJSON *out)
{
	for (int k = 0; k < n;) {
		const struct scene_step *s = step_of(x, &v[k]);
		switch (s->kind) {
		case SS_PAGE:
			k = emit_pages(x, v, n, k, out);
			continue;
		case SS_STEP: {
			const char *c = cmd_step(s);
			if ((!strcmp(c, "say") || !strcmp(c, "think") || !strcmp(c, "narrate")) && s->used) {
				break;   /* its pages show it */
			}
			if (!strcmp(c, "choice_begin")) {
				k = emit_choice(x, v, n, k, out);
				continue;
			}
			emit_cmd(x, s, out);
			break;
		}
		case SS_CALL: {
			const char *name = s->fn >= 0 ? code_function_name(s->fn) : "";
			if (!s->into && (!strcmp(name, "LOG") || !strcmp(name, "LOG_TADA"))) {
				x->st->left_out++;
				break;
			}
			cmd_or_note(x, s, out);
			break;
		}
		case SS_IF: {
			if (seen_test(x, &v[k])) {
				x->st->left_out++;
				k++;
				continue;
			}
			cJSON *notes = cJSON_CreateArray();
			cJSON *cond = condition(x, s->text, notes);
			cJSON *then = emit_block(x, v[k].kids, v[k].nkids);
			cJSON *els = NULL;
			if (k + 1 < n && step_of(x, &v[k + 1])->kind == SS_ELSE) {
				els = emit_block(x, v[k + 1].kids, v[k + 1].nkids);
				k++;
			}
			if (els && !cJSON_GetArraySize(els)) {
				cJSON_Delete(els);
				els = NULL;
			}
			if (!cJSON_GetArraySize(then)) {
				cJSON_Delete(then);
				if (!els) {
					cJSON_Delete(cond);
					cJSON_Delete(notes);
					k++;
					continue;
				}
				then = els;
				els = NULL;
				cond = not_of(cond);
			}
			append(out, notes);
			cJSON *st = cJSON_CreateObject();
			cJSON_AddItemToObject(st, "if", cond);
			cJSON_AddItemToObject(st, "then", then);
			if (els)
				cJSON_AddItemToObject(st, "else", els);
			cJSON_AddItemToArray(out, st);
			k++;
			continue;
		}
		case SS_ELSE:
			note(x, out, "The game's code: else");
			break;
		case SS_LOOP:
			emit_loop(x, &v[k], out);
			k++;
			continue;
		case SS_SWITCH:
			emit_switch(x, &v[k], out);
			k++;
			continue;
		case SS_CASE:
			note(x, out, "The game's code: %s", s->text ? s->text : "(code)");
			break;
		case SS_BREAK:
		case SS_CONTINUE:
			emit_leave(x, s, out);
			break;
		case SS_RETURN: {
			const char *t = s->text ? s->text : "return";
			if (!strcmp(t, "return")) {
				cJSON_AddItemToArray(out, step_obj("end", cJSON_CreateNull()));
				break;
			}
			struct parser p;
			memset(&p, 0, sizeof p);
			int root = !strncmp(t, "return ", 7) ? parse(&p, t + 7) : -1;
			int32_t v32;
			int u = root >= 0 ? unparen(&p, root) : -1;
			if (u >= 0 && const_int(&p, u, &v32)) {
				cJSON_AddItemToArray(out, step_obj("end", cJSON_CreateNumber(v32)));
			} else if (u >= 0 && p.n[u].kind == P_STR) {
				cJSON_AddItemToArray(out, step_obj("end", cJSON_CreateString(p.n[u].str)));
			} else {
				note(x, out, "The game's code: %s", t);
				cJSON_AddItemToArray(out, step_obj("end", cJSON_CreateNull()));
			}
			parser_free(&p);
			break;
		}
		case SS_CODE:
		default:
			note(x, out, "The game's code: %s", s->text ? s->text : "(code the reader could not read)");
			break;
		}
		/* a step that is no block, with steps under it: they follow it */
		if (v[k].kids && s->kind != SS_IF && s->kind != SS_LOOP && s->kind != SS_SWITCH)
			emit_list(x, v[k].kids, v[k].nkids, out);
		k++;
	}
}

static void count(struct scene_export *e, const cJSON *list)
{
	for (const cJSON *st = list ? list->child : NULL; st; st = st->next) {
		e->steps++;
		if (cJSON_GetObjectItemCaseSensitive(st, "cmd"))
			e->cmds++;
		if (cJSON_GetObjectItemCaseSensitive(st, "note"))
			e->notes++;
		count(e, cJSON_GetObjectItemCaseSensitive(st, "then"));
		count(e, cJSON_GetObjectItemCaseSensitive(st, "else"));
		const cJSON *rows = cJSON_GetObjectItemCaseSensitive(st, "choice");
		for (const cJSON *r = cJSON_IsArray(rows) ? rows->child : NULL; r; r = r->next)
			count(e, cJSON_GetObjectItemCaseSensitive(r, "steps"));
	}
}

void scene_export_name(int i, char *buf, size_t n)
{
	snprintf(buf, n, "game-scene-%04d", i);
}

char *scene_export(int i, struct scene_export *e)
{
	struct scene_export dummy;
	if (!e)
		e = &dummy;
	memset(e, 0, sizeof *e);
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	const struct scene_info *si = scene_get(i);
	struct scene_doc *d = si ? scene_doc_read(i) : NULL;
	if (!d)
		return NULL;
	struct ex x = { .d = d, .si = si, .ain = code_ain(), .st = e };
	int at = 0, total;
	struct node *v = build(d, &at, 0, &total);
	int nn = total;
	/* the function's last "return" of nothing: its end */
	if (nn && d->steps[v[nn - 1].s].kind == SS_RETURN && d->steps[v[nn - 1].s].text &&
	    !strcmp(d->steps[v[nn - 1].s].text, "return") && !v[nn - 1].kids)
		nn--;
	cJSON *body = cJSON_CreateArray();
	emit_list(&x, v, nn, body);
	nodes_free(v, total);

	/* the notes at the top */
	cJSON *top = cJSON_CreateArray();
	note(&x, top, "Exported from Rance Quest's scene %s by Rance Browser. Its text and pictures are the game's: "
	              "for your own use, to learn from or rewrite. A mod ships its own work.", si->name);
	count(e, body);
	if (e->cmds == 1)
		note(&x, top, "Its \"cmd\" step calls a function of the game's as the scene does (it may change the save): "
		              "read it before you play the file.");
	else if (e->cmds)
		note(&x, top, "Its %d \"cmd\" steps call the game's own functions as the scene does (some change the "
		              "save): read them before you play the file.", e->cmds);
	int given = 0;
	for (int k = 0; k < x.nvals; k++)
		given += !x.vals[k].chosen;
	if (given) {
		size_t cap = 256, len = 0;
		char *s = xmalloc(cap);
		len = (size_t)snprintf(s, cap, "The values Play can give, each for the game's code:");
		for (int k = 0, at = 0; k < x.nvals; k++) {
			if (x.vals[k].chosen)
				continue;
			at++;
			char *one = strcmp(x.vals[k].name, x.vals[k].code)
			                ? fmt(" %s is %s%s", x.vals[k].name, x.vals[k].code, at < given ? ";" : ".")
			                : fmt(" %s%s", x.vals[k].name, at < given ? ";" : ".");
			size_t n = strlen(one);
			if (len + n + 1 > cap)
				s = xrealloc(s, cap = (len + n + 1) * 2);
			memcpy(s + len, one, n + 1);
			len += n;
			free(one);
		}
		note(&x, top, "%s", s);
		free(s);
	}
	e->values = given;
	for (cJSON *c = top->child; c; c = c->next) {
		e->steps++;
		e->notes++;
	}
	cJSON *steps = cJSON_CreateArray();
	append(steps, top);
	append(steps, body);

	cJSON *root = cJSON_CreateObject();
	cJSON_AddStringToObject(root, "$schema", SCENE_SCHEMA);
	cJSON_AddNumberToObject(root, "format", 1);
	cJSON_AddItemToObject(root, "steps", steps);
	char *text = sfile_write(root);
	cJSON_Delete(root);
	for (int k = 0; k < x.nvals; k++) {
		free(x.vals[k].code);
		free(x.vals[k].name);
	}
	free(x.vals);
	scene_doc_free(d);
	e->ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000;
	return text;
}

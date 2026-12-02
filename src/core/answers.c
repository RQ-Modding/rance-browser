/* What a function of the game's code gives back for each value of its first parameter: the constants
 * it assigns to its reference parameters and the one it returns, in each block on that parameter
 * (if (no == N), or a switch's case), read from its code while code.c holds it. The profile's
 * "answers FUNCTION ROLE" lines name the functions and what they are: Rance Quest's world map places
 * (世界地図データ取得: for a number, its name and point) and its faces' beeps (メッセージ効果音番号:
 * for a face, a sound and the waits of the two), which RQ Scene Editor shows and plays.
 *
 * The values are followed on a stack, so both ways the compiler writes an assignment to a reference
 * parameter read the same: SH_LOCALREFREF 2; PUSH 620; ASSIGN, and PUSHLOCALPAGE; PUSH 2; REFREF;
 * PUSH 620; ASSIGN (and SH_S_ASSIGN_STR0 "Cidade" or S_PUSH "Cidade"; S_ASSIGN for a text). */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "core.h"

#define VARS 16
#define STACK 32
#define STEPS 4096

/* A row: the value of the first parameter it answers, what it assigns, what it returns. */
struct arow {
	int32_t no;
	bool dflt;            /* the default: the switch's, or the code before any block */
	int32_t iv[VARS];
	char *sv[VARS];
	uint32_t has_i, has_s;
	bool ret;
	int32_t rv;
};

struct answers {
	int fn;               /* the function, or -1 */
	int ints[VARS];       /* its reference int parameters in order (their locals) */
	int nints;
	int str;              /* its first reference string parameter's local, or -1 */
	struct arow *rows;
	int nrows;
	bool known;           /* read: its blocks or its switch found */
};

static struct answers A_places = { .fn = -1, .str = -1 }, A_beeps = { .fn = -1, .str = -1 };

enum { AV_CODE, AV_INT, AV_STR, AV_LOCAL, AV_LPAGE, AV_REF, AV_IDX, AV_TEST };
struct aval {
	int kind;
	int32_t v;            /* AV_INT the number, AV_LOCAL and AV_REF the local, AV_TEST the number tested */
	const char *s;        /* AV_STR */
};

struct astack {
	struct aval v[STACK];
	int n;
};

static void apush(struct astack *s, int kind, int32_t v, const char *str)
{
	if (s->n < STACK)
		s->v[s->n++] = (struct aval){ kind, v, str };
}

static struct aval apop(struct astack *s)
{
	return s->n ? s->v[--s->n] : (struct aval){ AV_CODE, 0, NULL };
}

static int32_t at32(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

static void set_int(struct arow *r, int var, int32_t v)
{
	if (var >= 0 && var < VARS) {
		r->iv[var] = v;
		r->has_i |= 1u << var;
	}
}

static void set_str(struct arow *r, int var, const char *s)
{
	if (var >= 0 && var < VARS && s) {
		free(r->sv[var]);
		r->sv[var] = xstrdup(s);
		r->has_s |= 1u << var;
	}
}

static const char *str_at(struct ain *ain, int32_t i)
{
	return i >= 0 && i < ain->nr_strings ? ain->strings[i]->text : NULL;
}

enum stop { GO_ON, STOP_RETURN, STOP_JUMP, STOP_END, STOP_LOST };

/* One instruction on the stack, its assignments into ROW (none when NULL). */
static enum stop step(struct ain *ain, int op, const uint8_t *arg, struct astack *s, struct arow *row)
{
	switch (op) {
	case PUSH:
		apush(s, AV_INT, at32(arg), NULL);
		break;
	case S_PUSH:
		apush(s, AV_STR, 0, str_at(ain, at32(arg)));
		break;
	case PUSHLOCALPAGE:
		apush(s, AV_LPAGE, 0, NULL);
		break;
	case SH_LOCALREF:
		apush(s, AV_LOCAL, at32(arg), NULL);
		break;
	case SH_LOCALREFREF:
		apush(s, AV_REF, at32(arg), NULL);
		apush(s, AV_IDX, 0, NULL);
		break;
	case REFREF: {
		struct aval i = apop(s), p = apop(s);
		bool ok = p.kind == AV_LPAGE && i.kind == AV_INT;
		apush(s, ok ? AV_REF : AV_CODE, i.v, NULL);
		apush(s, ok ? AV_IDX : AV_CODE, 0, NULL);
		break;
	}
	case ASSIGN: {
		struct aval v = apop(s), i = apop(s), p = apop(s);
		if (row && p.kind == AV_REF && i.kind == AV_IDX && v.kind == AV_INT)
			set_int(row, p.v, v.v);
		apush(s, v.kind == AV_INT ? AV_INT : AV_CODE, v.v, NULL);
		break;
	}
	case S_ASSIGN: {
		struct aval v = apop(s), t = apop(s);
		if (row && t.kind == AV_LOCAL && v.kind == AV_STR)
			set_str(row, t.v, v.s);
		apush(s, v.kind == AV_STR ? AV_STR : AV_CODE, 0, v.s);
		break;
	}
	case SH_S_ASSIGN_STR0: {
		struct aval t = apop(s);
		if (row && t.kind == AV_LOCAL)
			set_str(row, t.v, str_at(ain, at32(arg)));
		break;
	}
	case EQUALE: {
		struct aval b = apop(s), a = apop(s);
		if (a.kind == AV_LOCAL && a.v == 0 && b.kind == AV_INT)
			apush(s, AV_TEST, b.v, NULL);
		else if (b.kind == AV_LOCAL && b.v == 0 && a.kind == AV_INT)
			apush(s, AV_TEST, a.v, NULL);
		else
			apush(s, AV_CODE, 0, NULL);
		break;
	}
	case RETURN: {
		struct aval v = apop(s);
		if (row && v.kind == AV_INT) {
			row->ret = true;
			row->rv = v.v;
		}
		return STOP_RETURN;
	}
	case JUMP:
		return STOP_JUMP;
	case ENDFUNC:
		return STOP_END;
	default: {
		if (op == CALLFUNC2 || op == A_ALLOC || op == A_REALLOC || op == CALLONJUMP || op == SJUMP || op == _MSG ||
		    op == CALLFUNC || op == CALLMETHOD || op == CALLHLL || op == CALLSYS || op == SWITCH || op == STRSWITCH)
			return STOP_LOST;   /* a call or a jump of its own: not a plain answer */
		const struct instruction *in = &instructions[op];
		for (int i = 0; i < in->nr_stack_args; i++)
			apop(s);
		for (int i = 0; i < in->nr_stack_out; i++)
			apush(s, AV_CODE, 0, NULL);
		break;
	}
	}
	return GO_ON;
}

static bool decode(struct ain *ain, size_t p, int *op, int *width)
{
	if (p + 2 > ain->code_size)
		return false;
	*op = ain->code[p] | ain->code[p + 1] << 8;
	if (*op < 0 || *op >= NR_OPCODES)
		return false;
	*width = instruction_width(*op);
	return *width > 0 && p + (size_t)*width <= ain->code_size;
}

/* A switch's case from its address to its return. */
static bool run_case(struct ain *ain, size_t p, struct arow *row)
{
	struct astack s = { .n = 0 };
	for (int n = 0; n < STEPS; n++) {
		int op, width;
		if (!decode(ain, p, &op, &width))
			return false;
		enum stop r = step(ain, op, ain->code + p + 2, &s, row);
		if (r == STOP_RETURN)
			return true;
		if (r != GO_ON)
			return false;
		p += (size_t)width;
	}
	return false;
}

static struct arow *row_new(struct answers *a, int32_t no, bool dflt)
{
	a->rows = xrealloc(a->rows, (a->nrows + 1) * sizeof *a->rows);
	struct arow *r = &a->rows[a->nrows++];
	memset(r, 0, sizeof *r);
	r->no = no;
	r->dflt = dflt;
	return r;
}

static void read_function(struct ain *ain, struct answers *a)
{
	const struct ain_function *f = &ain->functions[a->fn];
	for (int k = 1; k < f->nr_args && k < VARS; k++) {
		int t = f->vars[k].type.data;
		if (t == AIN_REF_INT && a->nints < VARS)
			a->ints[a->nints++] = k;
		else if (t == AIN_REF_STRING && a->str < 0)
			a->str = k;
	}
	size_t p = (size_t)f->address, end = 0;
	struct astack s = { .n = 0 };
	row_new(a, 0, true);                       /* rows[0]: the code before any block, or the default */
	int block = -1;                            /* the row of the block open, or -1 */
	for (int n = 0; n < 1 << 20; n++) {
		if (block >= 0 && p >= end) {
			block = -1;
			s.n = 0;
		}
		int op, width;
		if (!decode(ain, p, &op, &width))
			break;
		const uint8_t *arg = ain->code + p + 2;
		if (op == SH_IF_LOC_NE_IMM && at32(arg) == 0 && block < 0) {
			/* if (no == N): its block up to where the test jumps */
			uint32_t to = (uint32_t)at32(arg + 8);
			if (to > p) {
				row_new(a, at32(arg + 4), false);
				block = a->nrows - 1;
				end = to;
				a->known = true;
			}
			p += (size_t)width;
			continue;
		}
		if (op == IFZ && block < 0 && s.n && s.v[s.n - 1].kind == AV_TEST) {
			uint32_t to = (uint32_t)at32(arg);
			int32_t no = s.v[s.n - 1].v;
			s.n--;
			if (to > p) {
				row_new(a, no, false);
				block = a->nrows - 1;
				end = to;
				a->known = true;
			}
			p += (size_t)width;
			continue;
		}
		if (op == SWITCH) {
			struct aval v = apop(&s);
			int sw = at32(arg);
			if (v.kind != AV_LOCAL || v.v != 0 || sw < 0 || sw >= ain->nr_switches)
				break;
			const struct ain_switch *t = &ain->switches[sw];
			if (t->default_address >= 0) {
				a->rows[0].dflt = true;
				if (!run_case(ain, (size_t)t->default_address, &a->rows[0]))
					break;
			}
			bool all = true;
			for (int k = 0; k < t->nr_cases && all; k++) {
				struct arow *r = row_new(a, t->cases[k].value, false);
				all = t->cases[k].address >= 0 && run_case(ain, (size_t)t->cases[k].address, r);
			}
			a->known = all && t->default_address >= 0;
			break;
		}
		enum stop r = step(ain, op, arg, &s, &a->rows[block >= 0 ? block : 0]);
		if (r == STOP_END || (r == STOP_RETURN && block < 0))
			break;
		if (r != GO_ON)
			s.n = 0;   /* a jump out of a block, or a call: nothing on the stack goes on */
		p += (size_t)width;
	}
}

static void answers_free(struct answers *a)
{
	for (int i = 0; i < a->nrows; i++)
		for (int k = 0; k < VARS; k++)
			free(a->rows[i].sv[k]);
	free(a->rows);
	*a = (struct answers){ .fn = -1, .str = -1 };
}

void answers_read(struct ain *ain)
{
	answers_free(&A_places);
	answers_free(&A_beeps);
	const struct profile *p = G.prof;
	for (int l = 0; p && l < p->ndata; l++) {
		const struct prof_line *pl = &p->data[l];
		if (strcmp(pl->key, "answers") || pl->n < 2)
			continue;
		struct answers *a = !strcmp(pl->v[1], "places") ? &A_places : !strcmp(pl->v[1], "beeps") ? &A_beeps : NULL;
		if (!a)
			continue;
		a->fn = code_function(pl->v[0]);
		if (a->fn >= 0 && ain->functions[a->fn].nr_args >= 1)
			read_function(ain, a);
		else
			a->fn = -1;
	}
}

/* The last row for NO (the game runs every block, the last assignment staying), or NULL. */
static const struct arow *row_of(const struct answers *a, int32_t no)
{
	for (int i = a->nrows - 1; i >= 0; i--)
		if (!a->rows[i].dflt && a->rows[i].no == no)
			return &a->rows[i];
	return NULL;
}

bool scene_world_place(int no, int *x, int *y, const char **name)
{
	code_read();
	const struct answers *a = &A_places;
	const struct arow *r = a->known ? row_of(a, no) : NULL;
	if (!r || a->str < 0 || a->nints < 2 || !(r->has_s & 1u << a->str) || !(r->has_i & 1u << a->ints[0]) ||
	    !(r->has_i & 1u << a->ints[1]))
		return false;
	*name = r->sv[a->str];
	*x = r->iv[a->ints[0]];
	*y = r->iv[a->ints[1]];
	return true;
}

bool scene_beeps_known(void)
{
	code_read();
	return A_beeps.known;
}

bool scene_face_beeps(int face, int32_t *sound, int32_t *wait1, int32_t *wait2)
{
	code_read();
	const struct answers *a = &A_beeps;
	if (!a->known || !a->nrows)
		return false;
	const struct arow *r = row_of(a, face);
	if (!r)
		r = &a->rows[0];
	*sound = r->ret ? r->rv : 0;
	*wait1 = a->nints > 0 && r->has_i & 1u << a->ints[0] ? r->iv[a->ints[0]] : -1;
	*wait2 = a->nints > 1 && r->has_i & 1u << a->ints[1] ? r->iv[a->ints[1]] : -1;
	return true;
}

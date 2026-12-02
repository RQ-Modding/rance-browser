/* The game's code (its .ain), for the Data tab: each call of the game's functions with the arguments
 * it is given, and each constant a function answers inside a block. Rance Quest writes nearly all its
 * data so: a function called once per monster, item, skill or quest with constant arguments, in a
 * block "if (no == N)" or after a local is set to the number ("iis = 100; Ｓ物理登録(iis, ...)"), and
 * a character's name as "if (no == 1) return "Rance";".
 *
 * One walk over the code keeps the stack of values the code pushes, each instruction taking and
 * giving as many as libsys4's table says (a call takes its function's parameters), so a call's
 * arguments are the values it takes: a number, a float, a text, a variable, or "(code)" for a value
 * worked out. A local the code has just set to a constant is that constant until it changes or a jump
 * lands on the code; a local a block tests against N is N inside the block. Blocks nest: a call keeps
 * the numbers of up to three blocks it is in, each about another variable ("a variable = N" is no
 * block of a call's: a call that reads the variable shows the number). A value the walk cannot follow
 * is "(code)", never a wrong number; an instruction it does not know ends its walk of that function.
 *
 * Read once, when the Data or the Events tab first opens; the .ain stays open for its names, its code
 * freed after the walk but for the scenes' (the functions that call a command the profile's scene
 * lines mark "begin", kept for scenes.c). Each function's calls (and its answers, as "NAME (returns)")
 * are made into a table of DATA when asked for (the profile's when the tables are read). Nothing is
 * written. */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system4.h"
#include "system4/ain.h"
#include "system4/instructions.h"
#include "system4/string.h"
#include "system4/utfsjis.h"

#include "core.h"

enum {
	TK_CODE,     /* worked out */
	TK_INT,      /* v: the number */
	TK_FLOAT,    /* v: the float's bits */
	TK_STR,      /* v: the string's index */
	TK_LOCAL,    /* v: the caller's variable */
	TK_GLOBAL,   /* v: the global */
	TK_LPAGE,    /* the local page, for a reference */
	TK_GPAGE,    /* the global page */
};

struct tok {
	int32_t kind, v;
};

/* A call of a function (callee < nr_functions), or a constant a function answers (callee =
 * nr_functions + the function, one argument: the answer). */
#define CALL_BLOCKS 3

struct call {
	int32_t callee, caller;
	int32_t nb;                     /* the blocks it is in, the innermost first, each of another variable */
	int32_t bvar[CALL_BLOCKS], bn[CALL_BLOCKS];   /* their variables (the caller's) and numbers */
	int32_t arg, nargs;             /* its argument slots in C.toks */
};

static struct {
	struct code_stats s;
	bool tried;
	struct ain *ain;
	int nf;                 /* the .ain's functions; the tables are 2 * nf: calls, then answers */
	struct call *calls;
	int ncalls, capcalls;
	struct tok *toks;
	int ntoks, captoks;
	int *by_callee;         /* the calls' indices by callee, each callee's in the code's order */
	int *first;             /* per table, its first place in by_callee; first[2 * nf] = ncalls */
	int *order;             /* the tables with a row at least, most rows first */
	int norder;
	int *table;             /* per table, its index in DATA, or -1 */
	char **names;           /* per table, an answers table's name, "NAME (returns)" */
	/* per function, while the code is read: its code's first address, the one after its ENDFUNC, its
	   source file (ain->filenames) */
	uint32_t *fstart, *fend;
	int32_t *ffile;
	/* the scenes, in the code's order, with their code */
	struct kept_scene { int fn, file; uint32_t base, size; size_t off; } *scenes;
	int nscenes;
	uint8_t *scode;
	size_t scode_size;
} C;

static char *to_utf8(const char *s)
{
	return sjis2utf(s, strlen(s));
}

static int32_t at32(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

/* ---- the walk ---- */

struct label {
	uint32_t addr;
	int depth;
	bool from_jump;
};

/* A block the code is in: "if (var == n)" up to end, a switch's case, or "var = n" (set) up to the
 * next jump's landing or the variable's next change. */
struct blk {
	int32_t var, n;
	uint32_t end;
	bool set;
};

#define MAX_BLOCKS 16

struct walk {
	struct tok *stack;
	int depth, cap;
	int fn;                 /* the function walked, or -1 */
	int32_t *known;         /* per local of fn: the constant it holds, when has_known */
	bool *has_known;
	bool *assigned;         /* per local of fn: given a value before (a declaration gives 0 first) */
	int nlocals;
	struct blk blocks[MAX_BLOCKS];
	int nblocks;
	int32_t pend_var, pend_n;   /* a test "local == N" waiting for its IFZ */
	uint32_t pend_at;
	struct label *labels;   /* forward jumps' targets in fn, with the depth they leave */
	int nlabels, caplabels;
	struct { uint32_t addr; int32_t value; uint32_t end; } *cases;   /* fn's switch on a local */
	int ncases, case_var;
};

static void push(struct walk *w, int32_t kind, int32_t v)
{
	if (w->depth == w->cap) {
		w->cap = w->cap ? w->cap * 2 : 256;
		w->stack = xrealloc(w->stack, w->cap * sizeof *w->stack);
	}
	w->stack[w->depth].kind = kind;
	w->stack[w->depth].v = v;
	w->depth++;
}

static struct tok pop(struct walk *w)
{
	if (w->depth > 0)
		return w->stack[--w->depth];
	return (struct tok){ TK_CODE, 0 };
}

/* The top value worked out (an operation on it the walk does not follow). */
static void top_code(struct walk *w)
{
	if (w->depth > 0)
		w->stack[w->depth - 1].kind = TK_CODE;
}

/* The "var = n" blocks gone: all of them (var -1), or the variable's. */
static void drop_sets(struct walk *w, int var)
{
	int n = 0;
	for (int i = 0; i < w->nblocks; i++)
		if (!w->blocks[i].set || (var >= 0 && w->blocks[i].var != var))
			w->blocks[n++] = w->blocks[i];
	w->nblocks = n;
}

static void forget(struct walk *w)
{
	for (int i = 0; i < w->nlocals; i++)
		w->has_known[i] = false;
	drop_sets(w, -1);
}

static void begin_function(struct walk *w, int fn)
{
	w->fn = fn;
	w->depth = 0;
	w->nlabels = 0;
	w->ncases = 0;
	w->nblocks = 0;
	w->pend_var = -1;
	int n = fn >= 0 ? C.ain->functions[fn].nr_vars : 0;
	if (n > w->nlocals) {
		w->known = xrealloc(w->known, n * sizeof *w->known);
		w->has_known = xrealloc(w->has_known, n * sizeof *w->has_known);
		w->assigned = xrealloc(w->assigned, n * sizeof *w->assigned);
	}
	w->nlocals = n;
	for (int i = 0; i < n; i++)
		w->assigned[i] = false;
	forget(w);
}

static void block_push(struct walk *w, int32_t var, int32_t n, uint32_t end, bool set)
{
	if (w->nblocks < MAX_BLOCKS)
		w->blocks[w->nblocks++] = (struct blk){ var, n, end, set };
}

/* A local pushed for its value: the constant it holds, the number its block tests, or the variable. */
static void push_local(struct walk *w, int k)
{
	if (k >= 0 && k < w->nlocals && w->has_known[k]) {
		push(w, TK_INT, w->known[k]);
		return;
	}
	for (int i = w->nblocks - 1; i >= 0; i--)
		if (w->blocks[i].var == k) {
			push(w, TK_INT, w->blocks[i].n);
			return;
		}
	push(w, TK_LOCAL, k);
}

static void set_local(struct walk *w, int k, const struct tok *v)
{
	if (k < 0 || k >= w->nlocals)
		return;
	drop_sets(w, k);
	w->has_known[k] = v && v->kind == TK_INT;
	bool declared = !w->assigned[k] && v && v->kind == TK_INT && v->v == 0;   /* "int x;" */
	w->assigned[k] = true;
	if (w->has_known[k]) {
		w->known[k] = v->v;
		if (declared)
			return;
		/* "iis = 100": a block of its own, the number the calls after it are about */
		if (w->nblocks && w->blocks[w->nblocks - 1].set)
			w->nblocks--;
		block_push(w, k, v->v, UINT32_MAX, true);
	}
}

static void label_add(struct walk *w, uint32_t addr, bool from_jump)
{
	if (w->nlabels == w->caplabels) {
		w->caplabels = w->caplabels ? w->caplabels * 2 : 64;
		w->labels = xrealloc(w->labels, w->caplabels * sizeof *w->labels);
	}
	w->labels[w->nlabels].addr = addr;
	w->labels[w->nlabels].depth = w->depth;
	w->labels[w->nlabels].from_jump = from_jump;
	w->nlabels++;
}

/* At an address a forward jump lands on: the stack as the jump left it (a branch's values gone), and
 * a value two branches give worked out. */
static void at_label(struct walk *w, uint32_t p)
{
	int depth = INT_MAX;
	bool merged = false;
	for (int i = 0; i < w->nlabels; i++) {
		if (w->labels[i].addr != p)
			continue;
		if (w->labels[i].depth < depth)
			depth = w->labels[i].depth;
		merged = merged || w->labels[i].from_jump;
		w->labels[i] = w->labels[--w->nlabels];
		i--;
	}
	if (depth != INT_MAX && depth <= w->depth) {
		w->depth = depth;
		if (merged)
			top_code(w);
	}
}

static int slots_of_type(enum ain_data_type t)
{
	switch (t) {
	case AIN_REF_INT:
	case AIN_REF_LONG_INT:
	case AIN_REF_BOOL:
	case AIN_REF_FLOAT:
		return 2;
	case AIN_VOID:
		return 0;
	default:
		return 1;
	}
}

static struct call *call_new(struct walk *w, int callee, int nslots)
{
	if (C.ncalls == C.capcalls) {
		C.capcalls = C.capcalls ? C.capcalls * 2 : 4096;
		C.calls = xrealloc(C.calls, C.capcalls * sizeof *C.calls);
	}
	if (C.ntoks + nslots > C.captoks) {
		while (C.ntoks + nslots > C.captoks)
			C.captoks = C.captoks ? C.captoks * 2 : 16384;
		C.toks = xrealloc(C.toks, C.captoks * sizeof *C.toks);
	}
	struct call *c = &C.calls[C.ncalls++];
	c->callee = callee;
	c->caller = w->fn;
	c->nb = 0;
	/* a "var = n" block is left out: a call that reads the variable shows its number already */
	for (int i = w->nblocks - 1; i >= 0 && c->nb < CALL_BLOCKS; i--) {
		if (w->blocks[i].set)
			continue;
		bool seen = false;
		for (int k = 0; k < c->nb && !seen; k++)
			seen = c->bvar[k] == w->blocks[i].var;
		if (!seen) {
			c->bvar[c->nb] = w->blocks[i].var;
			c->bn[c->nb] = w->blocks[i].n;
			c->nb++;
		}
	}
	c->arg = C.ntoks;
	c->nargs = nslots;
	return c;
}

static void record_call(struct walk *w, int callee, int nslots)
{
	struct call *c = call_new(w, callee, nslots);
	/* the arguments are the top nslots values, the first deepest */
	int have = w->depth < nslots ? w->depth : nslots;
	for (int i = 0; i < nslots - have; i++)
		C.toks[C.ntoks++] = (struct tok){ TK_CODE, 0 };
	for (int i = w->depth - have; i < w->depth; i++)
		C.toks[C.ntoks++] = w->stack[i];
	w->depth -= have;
	C.s.calls++;
	C.s.args += nslots;
	if (c->nb)
		C.s.in_blocks++;
	for (int i = 0; i < nslots; i++)
		if (C.toks[c->arg + i].kind != TK_CODE)
			C.s.known++;
}

/* "return CONSTANT" inside a block: a row of the function's answers. */
static void record_return(struct walk *w)
{
	const struct ain_function *f = &C.ain->functions[w->fn];
	if (!w->nblocks || w->depth < 1 || slots_of_type(f->return_type.data) != 1)
		return;
	struct tok v = w->stack[w->depth - 1];
	if (v.kind != TK_INT && v.kind != TK_FLOAT && v.kind != TK_STR)
		return;
	call_new(w, C.nf + w->fn, 1);
	C.toks[C.ntoks++] = v;
	C.s.returns++;
}

static void push_return(struct walk *w, enum ain_data_type t)
{
	int n = slots_of_type(t);
	for (int i = 0; i < n; i++)
		push(w, TK_CODE, 0);
}

/* A test "a == b" of a local against a number, for the IFZ after it. */
static void equale(struct walk *w, uint32_t next)
{
	struct tok b = pop(w), a = pop(w);
	w->pend_var = -1;
	if (a.kind == TK_LOCAL && b.kind == TK_INT) {
		w->pend_var = a.v;
		w->pend_n = b.v;
	} else if (b.kind == TK_LOCAL && a.kind == TK_INT) {
		w->pend_var = b.v;
		w->pend_n = a.v;
	}
	w->pend_at = next;
	push(w, TK_CODE, 0);
}

static void open_block(struct walk *w, int var, int32_t n, uint32_t end)
{
	block_push(w, var, n, end, false);
	if (var >= 0 && var < w->nlocals)
		w->has_known[var] = false;
}

/* A switch on a local: each case a block of its value, up to the next case or the switch's end (the
 * furthest place a jump between its cases leaves to). */
static void switch_cases(struct walk *w, int s, const struct tok *v, const uint8_t *code, size_t size)
{
	w->ncases = 0;
	if (v->kind != TK_LOCAL || s < 0 || s >= C.ain->nr_switches)
		return;
	struct ain_switch *sw = &C.ain->switches[s];
	w->cases = xrealloc(w->cases, (sw->nr_cases + 1) * sizeof *w->cases);
	uint32_t lo = UINT32_MAX, hi = 0;
	for (int k = 0; k < sw->nr_cases; k++) {
		if (sw->cases[k].address < 0)
			continue;
		uint32_t a = (uint32_t)sw->cases[k].address;
		w->cases[w->ncases].addr = a;
		w->cases[w->ncases].value = sw->cases[k].value;
		w->ncases++;
		if (a < lo)
			lo = a;
		if (a > hi)
			hi = a;
	}
	if (sw->default_address > 0 && (uint32_t)sw->default_address > hi)
		hi = (uint32_t)sw->default_address;
	uint32_t out = UINT32_MAX - 1;
	if (w->ncases) {
		uint32_t far = 0;
		for (size_t p = lo; p + 2 <= size && p < hi; ) {
			int op = code[p] | code[p + 1] << 8;
			if (op >= NR_OPCODES)
				break;
			if (op == JUMP) {
				uint32_t to = (uint32_t)at32(code + p + 2);
				if (to > hi && to > far)
					far = to;
			}
			p += (size_t)instruction_width(op);
		}
		if (far)
			out = far;
	}
	for (int k = 0; k < w->ncases; k++) {
		uint32_t end = out;
		for (int j = 0; j < w->ncases; j++)
			if (w->cases[j].addr > w->cases[k].addr && w->cases[j].addr < end)
				end = w->cases[j].addr;
		if (sw->default_address > 0 && (uint32_t)sw->default_address > w->cases[k].addr &&
		    (uint32_t)sw->default_address < end)
			end = (uint32_t)sw->default_address;
		w->cases[k].end = end;
	}
	w->case_var = v->v;
}

static char *tok_text(const struct call *c, int slot);
static int rows_of(int f);
static const struct call *row_call(int f, int r);
int code_function(const char *name);

static void walk_code(void)
{
	struct ain *ain = C.ain;
	const uint8_t *c = ain->code;
	size_t size = ain->code_size;
	/* every address a jump lands on: a local's constant is not known there */
	uint8_t *targets = xcalloc(size / 8 + 1, 1);
	for (size_t p = 0; p + 2 <= size; ) {
		int op = c[p] | c[p + 1] << 8;
		if (op >= NR_OPCODES)
			break;
		int width = instruction_width(op);
		if (width <= 0 || p + (size_t)width > size)
			break;
		const struct instruction *in = &instructions[op];
		for (int a = 0; a < in->nr_args; a++)
			if (in->args[a] == T_ADDR) {
				int32_t t = at32(c + p + 2 + a * 4);
				if (t >= 0 && (size_t)t < size)
					targets[t >> 3] |= (uint8_t)(1 << (t & 7));
			}
		p += (size_t)width;
	}
	struct walk w = { .fn = -1 };
	begin_function(&w, -1);
	bool lost = false;      /* an instruction not known: skip to the next function */
	/* the functions begun since the last end of a source file */
	int *unfiled = NULL, nunfiled = 0;
	for (size_t p = 0; p + 2 <= size; ) {
		int op = c[p] | c[p + 1] << 8;
		if (op >= NR_OPCODES) {
			C.s.unknown_ops++;
			break;
		}
		int width = instruction_width(op);
		if (width <= 0 || p + (size_t)width > size) {
			C.s.unknown_ops++;
			break;
		}
		uint32_t next = (uint32_t)(p + width);
		const uint8_t *arg = c + p + 2;
		if (op == FUNC) {
			int fn = at32(arg);
			begin_function(&w, fn >= 0 && fn < ain->nr_functions ? fn : -1);
			lost = false;
			if (w.fn >= 0) {
				C.fstart[w.fn] = next;
				unfiled = xrealloc(unfiled, (nunfiled + 1) * sizeof *unfiled);
				unfiled[nunfiled++] = w.fn;
			}
			p = next;
			continue;
		}
		if (op == ENDFUNC) {
			int fn = at32(arg);
			if (fn >= 0 && fn < ain->nr_functions)
				C.fend[fn] = next;
		} else if (op == _EOF) {
			int file = at32(arg);
			for (int k = 0; k < nunfiled; k++)
				C.ffile[unfiled[k]] = file >= 0 && file < ain->nr_filenames ? file : -1;
			nunfiled = 0;
			p = next;
			continue;
		}
		if (lost || w.fn < 0) {
			p = next;
			continue;
		}
		uint32_t here = (uint32_t)p;
		if (targets[here >> 3] & (1 << (here & 7))) {
			forget(&w);   /* "x = N" lasts to the next jump's landing */
			at_label(&w, here);
		}
		while (w.nblocks && !w.blocks[w.nblocks - 1].set && here >= w.blocks[w.nblocks - 1].end)
			w.nblocks--;
		for (int k = 0; k < w.ncases; k++)
			if (w.cases[k].addr == here) {
				open_block(&w, w.case_var, w.cases[k].value, w.cases[k].end);
				break;
			}
		switch (op) {
		case PUSH: push(&w, TK_INT, at32(arg)); break;
		case F_PUSH: push(&w, TK_FLOAT, at32(arg)); break;
		case S_PUSH: push(&w, TK_STR, at32(arg)); break;
		case PUSHLOCALPAGE: push(&w, TK_LPAGE, 0); break;
		case PUSHGLOBALPAGE: push(&w, TK_GPAGE, 0); break;
		case SH_LOCALREF: push_local(&w, at32(arg)); break;
		case SH_GLOBALREF: push(&w, TK_GLOBAL, at32(arg)); break;
		case REF:
		case S_REF: {
			struct tok v = pop(&w), page = pop(&w);
			if (page.kind == TK_LPAGE && v.kind == TK_INT)
				push_local(&w, v.v);
			else if (page.kind == TK_GPAGE && v.kind == TK_INT)
				push(&w, TK_GLOBAL, v.v);
			else
				push(&w, TK_CODE, 0);
			break;
		}
		case ASSIGN:
		case F_ASSIGN: {
			struct tok v = pop(&w), var = pop(&w), page = pop(&w);
			if (page.kind == TK_LPAGE && var.kind == TK_INT)
				set_local(&w, var.v, &v);
			push(&w, TK_CODE, 0);
			break;
		}
		case SH_LOCALASSIGN: {
			struct tok v = { TK_INT, at32(arg + 4) };
			set_local(&w, at32(arg), &v);
			break;
		}
		case SH_LOCALINC:
		case SH_LOCALDEC:
			set_local(&w, at32(arg), NULL);
			break;
		case INC:
		case DEC:
		case PLUSA: case MINUSA: case MULA: case DIVA: case MODA: case ANDA: case ORA: case XORA:
		case LSHIFTA: case RSHIFTA: case F_PLUSA: case F_MINUSA: case F_MULA: case F_DIVA: {
			/* the variable changes: its constant is gone */
			int n = instructions[op].nr_stack_args;
			struct tok t[3] = { { TK_CODE, 0 }, { TK_CODE, 0 }, { TK_CODE, 0 } };
			for (int i = n - 1; i >= 0; i--)
				t[i < 3 ? i : 2] = pop(&w);
			if (t[0].kind == TK_LPAGE && t[1].kind == TK_INT)
				set_local(&w, t[1].v, NULL);
			for (int i = 0; i < instructions[op].nr_stack_out; i++)
				push(&w, TK_CODE, 0);
			break;
		}
		case EQUALE:
			equale(&w, next);
			break;
		case NOT:
			/* "if (x == 0)" written as "if (!x)" */
			w.pend_var = -1;
			if (w.depth > 0 && w.stack[w.depth - 1].kind == TK_LOCAL) {
				w.pend_var = w.stack[w.depth - 1].v;
				w.pend_n = 0;
				w.pend_at = next;
			}
			top_code(&w);
			break;
		case ITOLI:
		case ITOF:
			break;   /* a number stays the number (shown as its parameter's type) */
		case ITOB:
			if (w.depth > 0 && w.stack[w.depth - 1].kind == TK_INT)
				w.stack[w.depth - 1].v = w.stack[w.depth - 1].v != 0;
			else
				top_code(&w);
			break;
		case INV:
			if (w.depth > 0 && w.stack[w.depth - 1].kind == TK_INT)
				w.stack[w.depth - 1].v = (int32_t)(0u - (uint32_t)w.stack[w.depth - 1].v);
			else
				top_code(&w);
			break;
		case F_INV:
			if (w.depth > 0 && w.stack[w.depth - 1].kind == TK_FLOAT)
				w.stack[w.depth - 1].v ^= INT32_MIN;
			else
				top_code(&w);
			break;
		case FTOI:
			if (w.depth > 0 && w.stack[w.depth - 1].kind == TK_FLOAT) {
				union { int32_t i; float f; } u = { .i = w.stack[w.depth - 1].v };
				w.stack[w.depth - 1].kind = TK_INT;
				w.stack[w.depth - 1].v = (int32_t)u.f;
			} else {
				top_code(&w);
			}
			break;
		case IFZ:
		case IFNZ: {
			pop(&w);
			uint32_t to = (uint32_t)at32(arg);
			if (op == IFZ && w.pend_var >= 0 && w.pend_at == here && to > here)
				open_block(&w, w.pend_var, w.pend_n, to);
			w.pend_var = -1;
			if (to > here)
				label_add(&w, to, false);
			break;
		}
		case JUMP: {
			uint32_t to = (uint32_t)at32(arg);
			if (to > here)
				label_add(&w, to, true);
			w.depth = 0;   /* nothing falls through */
			break;
		}
		case SH_IF_LOC_NE_IMM: {
			/* "if (local != N) goto end": the block of N up to end */
			uint32_t to = (uint32_t)at32(arg + 8);
			if (to > here)
				open_block(&w, at32(arg), at32(arg + 4), to);
			break;
		}
		case SWITCH: {
			struct tok v = pop(&w);
			switch_cases(&w, at32(arg), &v, c, size);
			w.depth = 0;
			break;
		}
		case CALLFUNC:
		case CALLMETHOD: {
			int f = at32(arg);
			if (f < 0 || f >= ain->nr_functions) {
				lost = true;
				break;
			}
			const struct ain_function *fn = &ain->functions[f];
			record_call(&w, f, fn->nr_args);
			if (op == CALLMETHOD)
				pop(&w);   /* the struct's page */
			push_return(&w, fn->return_type.data);
			break;
		}
		case CALLHLL: {
			int lib = at32(arg), f = at32(arg + 4);
			if (lib < 0 || lib >= ain->nr_libraries || f < 0 || f >= ain->libraries[lib].nr_functions) {
				lost = true;
				break;
			}
			const struct ain_hll_function *h = &ain->libraries[lib].functions[f];
			for (int i = 0; i < h->nr_arguments; i++)
				for (int s = slots_of_type(h->arguments[i].type.data); s > 0; s--)
					pop(&w);
			push_return(&w, h->return_type.data);
			break;
		}
		case CALLSYS: {
			int s = at32(arg);
			if (s < 0 || s >= NR_SYSCALLS) {
				lost = true;
				break;
			}
			for (unsigned i = 0; i < syscalls[s].nr_args; i++)
				pop(&w);
			push_return(&w, syscalls[s].return_type.data);
			break;
		}
		case RETURN:
			record_return(&w);
			w.depth = 0;
			break;
		case ENDFUNC:
			w.depth = 0;
			break;
		default: {
			const struct instruction *in = &instructions[op];
			bool varies = op == CALLFUNC2 || op == A_ALLOC || op == A_REALLOC || op == CALLONJUMP ||
			              op == SJUMP || op == _MSG;
			if (varies) {
				w.depth = 0;
				break;
			}
			for (int i = 0; i < in->nr_stack_args; i++)
				pop(&w);
			for (int i = 0; i < in->nr_stack_out; i++)
				push(&w, TK_CODE, 0);
			break;
		}
		}
		p = next;
	}
	free(w.stack);
	free(w.known);
	free(w.has_known);
	free(w.assigned);
	free(w.labels);
	free(w.cases);
	free(targets);
	free(unfiled);
}

/* The functions that call a command the profile's "scene COMMAND begin" lines name (Rance Quest's
 * ADVON, which opens the message window): their code kept, in the code's order, for scenes.c. */
static int cmp_scene(const void *a, const void *b)
{
	uint32_t x = ((const struct kept_scene *)a)->base, y = ((const struct kept_scene *)b)->base;
	return (x > y) - (x < y);
}

static void keep_scenes(void)
{
	const struct profile *p = G.prof;
	bool *begin = xcalloc(C.nf + 1, 1), any = false;
	for (int l = 0; p && l < p->ndata; l++) {
		const struct prof_line *pl = &p->data[l];
		if (strcmp(pl->key, "scene") || pl->n < 2 || strcmp(pl->v[1], "begin"))
			continue;
		int fn = code_function(pl->v[0]);
		if (fn >= 0)
			begin[fn] = any = true;
	}
	if (!any) {
		free(begin);
		return;
	}
	bool *scene = xcalloc(C.nf + 1, 1);
	for (int i = 0; i < C.ncalls; i++)
		if (C.calls[i].callee < C.nf && begin[C.calls[i].callee] && C.calls[i].caller >= 0)
			scene[C.calls[i].caller] = true;
	size_t total = 0;
	for (int f = 0; f < C.nf; f++)
		if (scene[f] && C.fend[f] > C.fstart[f] && C.fend[f] <= C.ain->code_size) {
			C.scenes = xrealloc(C.scenes, (C.nscenes + 1) * sizeof *C.scenes);
			C.scenes[C.nscenes++] = (struct kept_scene){ f, C.ffile[f], C.fstart[f], C.fend[f] - C.fstart[f], 0 };
			total += C.fend[f] - C.fstart[f];
		}
	qsort(C.scenes, C.nscenes, sizeof *C.scenes, cmp_scene);
	C.scode = xmalloc(total ? total : 1);
	for (int i = 0; i < C.nscenes; i++) {
		C.scenes[i].off = C.scode_size;
		memcpy(C.scode + C.scode_size, C.ain->code + C.scenes[i].base, C.scenes[i].size);
		C.scode_size += C.scenes[i].size;
	}
	free(scene);
	free(begin);
}

/* ---- the tables: a function's calls (f < nf), or its answers (nf + the function) ---- */

static const char *tab_name(int f)
{
	return f < C.nf ? C.ain->functions[f].name : C.names[f];
}

static int nparams(int f)
{
	return f < C.nf ? C.ain->functions[f].nr_args : 1;
}

static const char *param_name(int f, int k)
{
	return f < C.nf ? C.ain->functions[f].vars[k].name : "returns";
}

static enum ain_data_type param_type(int f, int k)
{
	return f < C.nf ? C.ain->functions[f].vars[k].type.data : C.ain->functions[f - C.nf].return_type.data;
}

/* A parameter shown as a column: each but the second slot of a reference. */
static bool shown_param(int f, int k)
{
	return param_type(f, k) != AIN_VOID;
}

static int rows_of(int f)
{
	return C.first[f + 1] - C.first[f];
}

static const struct call *row_call(int f, int r)
{
	return &C.calls[C.by_callee[C.first[f] + r]];
}

static int cmp_by_rows(const void *a, const void *b)
{
	int fa = *(const int *)a, fb = *(const int *)b;
	int na = rows_of(fa), nb = rows_of(fb);
	if (na != nb)
		return nb - na;
	return strcmp(tab_name(fa), tab_name(fb));
}

const struct code_stats *code_read(void)
{
	if (C.tried)
		return &C.s;
	C.tried = true;
	if (!G.code[0])
		return &C.s;
	double t0 = SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency();
	char name[300];
	snprintf(name, sizeof name, "%s.ain", G.code);
	char *path = join(G.dir, name);
	int err = 0;
	C.ain = ain_open_conv(path, to_utf8, &err);
	free(path);
	if (!C.ain) {
		snprintf(C.s.error, sizeof C.s.error, "%.200s does not read (%s)", name, ain_strerror(err));
		return &C.s;
	}
	C.s.read = true;
	C.s.functions = C.nf = C.ain->nr_functions;
	C.fstart = xcalloc(C.nf + 1, sizeof *C.fstart);
	C.fend = xcalloc(C.nf + 1, sizeof *C.fend);
	C.ffile = xmalloc((C.nf + 1) * sizeof *C.ffile);
	for (int f = 0; f <= C.nf; f++)
		C.ffile[f] = -1;
	walk_code();
	keep_scenes();
	answers_read(C.ain);
	free(C.fstart);
	free(C.fend);
	free(C.ffile);
	C.fstart = C.fend = NULL;
	C.ffile = NULL;
	/* the code itself is not needed after the walk (its names, strings and variables are; the scenes'
	   code is kept apart) */
	free(C.ain->code);
	C.ain->code = NULL;
	C.ain->code_size = 0;
	/* kept at their size: the walk grew them by doubling */
	C.calls = xrealloc(C.calls, (C.ncalls + 1) * sizeof *C.calls);
	C.capcalls = C.ncalls + 1;
	C.toks = xrealloc(C.toks, (C.ntoks + 1) * sizeof *C.toks);
	C.captoks = C.ntoks + 1;
	/* the rows by table, each table's in the code's order */
	int nt = 2 * C.nf;
	C.first = xcalloc(nt + 1, sizeof *C.first);
	for (int i = 0; i < C.ncalls; i++)
		C.first[C.calls[i].callee + 1]++;
	for (int f = 0; f < nt; f++)
		C.first[f + 1] += C.first[f];
	C.by_callee = xmalloc((C.ncalls + 1) * sizeof *C.by_callee);
	int *fill = xmalloc((nt + 1) * sizeof *fill);
	memcpy(fill, C.first, (nt + 1) * sizeof *fill);
	for (int i = 0; i < C.ncalls; i++)
		C.by_callee[fill[C.calls[i].callee]++] = i;
	free(fill);
	C.names = xcalloc(nt + 1, sizeof *C.names);
	C.order = xmalloc((nt + 1) * sizeof *C.order);
	for (int f = 0; f < nt; f++)
		if (rows_of(f)) {
			if (f >= C.nf) {
				const char *fn = C.ain->functions[f - C.nf].name;
				C.names[f] = xmalloc(strlen(fn) + 12);
				sprintf(C.names[f], "%s (returns)", fn);
			} else {
				C.s.called++;
			}
			C.order[C.norder++] = f;
		}
	qsort(C.order, C.norder, sizeof *C.order, cmp_by_rows);
	C.table = xmalloc((nt + 1) * sizeof *C.table);
	for (int f = 0; f < nt; f++)
		C.table[f] = -1;
	C.s.ms = (SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency() - t0) * 1000;
	C.s.mb = ((double)C.capcalls * sizeof *C.calls + (double)C.captoks * sizeof *C.toks +
	          (double)(C.ncalls + 1) * sizeof *C.by_callee + (double)(nt + 1) * (3 * sizeof(int) + sizeof(char *))) /
	         (1024 * 1024);
	C.s.scenes = C.nscenes;
	C.s.scene_mb = ((double)C.scode_size + (double)C.nscenes * sizeof *C.scenes) / (1024 * 1024);
	return &C.s;
}

/* ---- for scenes.c ---- */

struct ain *code_ain(void)
{
	return C.s.read ? C.ain : NULL;
}

int code_function(const char *name)
{
	if (!C.ain || !name || !name[0])
		return -1;
	char *copy = xstrdup(name);   /* ain_get_function cuts a "#N" off in place */
	int fn = ain_get_function(C.ain, copy);
	free(copy);
	return fn >= 0 && fn < C.nf ? fn : -1;
}

const char *code_function_name(int fn)
{
	return C.s.read && fn >= 0 && fn < C.nf ? C.ain->functions[fn].name : "";
}

int code_callers(int fn, int *out, int max)
{
	if (!C.s.read || fn < 0 || fn >= C.nf)
		return 0;
	int n = 0;
	for (int r = 0; r < rows_of(fn); r++) {
		int caller = row_call(fn, r)->caller;
		bool seen = caller < 0;
		for (int k = 0; k < n && !seen; k++)
			seen = out[k] == caller;
		if (!seen && n < max)
			out[n++] = caller;
	}
	return n;
}

int code_ncalls(int fn)
{
	return C.s.read && fn >= 0 && fn < C.nf ? rows_of(fn) : 0;
}

bool code_call_int(int fn, int i, int slot, int32_t *v)
{
	if (i < 0 || i >= code_ncalls(fn))
		return false;
	const struct call *c = row_call(fn, i);
	if (slot < 0 || slot >= c->nargs || C.toks[c->arg + slot].kind != TK_INT)
		return false;
	*v = C.toks[c->arg + slot].v;
	return true;
}

char *code_call_text(int fn, int i, int slot)
{
	if (i < 0 || i >= code_ncalls(fn))
		return xstrdup("");
	const struct call *c = row_call(fn, i);
	if (slot < 0 || slot >= c->nargs)
		return xstrdup("");
	return tok_text(c, slot);
}

int code_nscenes(void)
{
	return C.nscenes;
}

const uint8_t *code_scene(int i, int *fn, uint32_t *base, uint32_t *size, const char **file)
{
	if (i < 0 || i >= C.nscenes)
		return NULL;
	const struct kept_scene *k = &C.scenes[i];
	*fn = k->fn;
	*base = k->base;
	*size = k->size;
	*file = k->file >= 0 ? C.ain->filenames[k->file] : "";
	return C.scode + k->off;
}

int code_count(void)
{
	code_read();
	return C.norder;
}

const char *code_name(int i, int *calls)
{
	if (i < 0 || i >= C.norder)
		return NULL;
	int f = C.order[i];
	if (calls)
		*calls = rows_of(f);
	return tab_name(f);
}

int code_place(const char *name)
{
	code_read();
	for (int i = 0; i < C.norder; i++)
		if (!strcmp(tab_name(C.order[i]), name))
			return i;
	return -1;
}

int code_table_of(int i)
{
	return i >= 0 && i < C.norder ? C.table[C.order[i]] : -1;
}

/* ---- a table's cells ---- */

static char *tok_text(const struct call *c, int slot)
{
	const struct tok *t = &C.toks[c->arg + slot];
	const struct ain_function *caller = c->caller >= 0 ? &C.ain->functions[c->caller] : NULL;
	char buf[64];
	switch (t->kind) {
	case TK_INT:
		snprintf(buf, sizeof buf, "%d", t->v);
		return xstrdup(buf);
	case TK_FLOAT: {
		union { int32_t i; float f; } u = { .i = t->v };
		snprintf(buf, sizeof buf, "%g", (double)u.f);
		return xstrdup(buf);
	}
	case TK_STR:
		if (t->v >= 0 && t->v < C.ain->nr_strings)
			return xstrdup(C.ain->strings[t->v]->text);
		break;
	case TK_LOCAL:
		if (caller && t->v >= 0 && t->v < caller->nr_vars)
			return xstrdup(caller->vars[t->v].name);
		break;
	case TK_GLOBAL:
		if (t->v >= 0 && t->v < C.ain->nr_globals)
			return xstrdup(C.ain->globals[t->v].name);
		break;
	case TK_LPAGE:
	case TK_GPAGE: {
		/* a reference: its page, then its variable in the next slot */
		const struct tok *v = slot + 1 < c->nargs ? &C.toks[c->arg + slot + 1] : NULL;
		if (v && v->kind == TK_INT) {
			if (t->kind == TK_LPAGE && caller && v->v >= 0 && v->v < caller->nr_vars)
				return xstrdup(caller->vars[v->v].name);
			if (t->kind == TK_GPAGE && v->v >= 0 && v->v < C.ain->nr_globals)
				return xstrdup(C.ain->globals[v->v].name);
		}
		break;
	}
	}
	return xstrdup("(code)");
}

/* A column of a table: a parameter's slot (the answer's, 0, in an answers table), the number of the
 * block about a variable so named (or the innermost block, block NULL), or the caller. */
enum { COL_BLOCK = -1, COL_CALLER = -2, COL_NONE = -3 };

struct colref {
	int what;
	const char *block;
};

static const char *block_var_name(const struct call *c, int k)
{
	if (c->caller < 0 || c->bvar[k] < 0 || c->bvar[k] >= C.ain->functions[c->caller].nr_vars)
		return NULL;
	return C.ain->functions[c->caller].vars[c->bvar[k]].name;
}

/* The number of the call's block about the variable so named (the innermost for NULL), or INT_MIN. */
static int32_t call_block(const struct call *c, const char *name)
{
	if (!name)
		return c->nb ? c->bn[0] : INT_MIN;
	for (int k = 0; k < c->nb; k++) {
		const char *v = block_var_name(c, k);
		if (v && !strcmp(v, name))
			return c->bn[k];
	}
	return INT_MIN;
}

static char *col_text(const struct call *c, const struct colref *r)
{
	if (r->what == COL_BLOCK) {
		int32_t n = call_block(c, r->block);
		char buf[32];
		if (n == INT_MIN)
			return xstrdup("");
		snprintf(buf, sizeof buf, "%d", n);
		return xstrdup(buf);
	}
	if (r->what == COL_CALLER)
		return xstrdup(c->caller >= 0 ? C.ain->functions[c->caller].name : "");
	return tok_text(c, r->what);
}

/* A table's block variables by name, each row's from its outermost block in, in the order they first
 * come: the names, how many. */
#define MAX_BLOCK_COLS 4

static int block_names(int f, const char **names)
{
	int n = 0;
	for (int r = 0; r < rows_of(f); r++) {
		const struct call *c = row_call(f, r);
		for (int k = c->nb - 1; k >= 0; k--) {
			const char *v = block_var_name(c, k);
			bool seen = !v;
			for (int i = 0; i < n && !seen; i++)
				seen = !strcmp(names[i], v);
			if (!seen && n < MAX_BLOCK_COLS)
				names[n++] = v;
		}
	}
	return n;
}

/* A table's column by name: a parameter's, a block variable's, or "block" for the innermost block. */
static struct colref col_named(int f, const char *name)
{
	for (int k = 0; k < nparams(f); k++)
		if (shown_param(f, k) && !strcmp(param_name(f, k), name))
			return (struct colref){ k, NULL };
	if (!strcmp(name, "block"))
		return (struct colref){ COL_BLOCK, NULL };
	const char *names[MAX_BLOCK_COLS];
	int n = block_names(f, names);
	for (int i = 0; i < n; i++)
		if (!strcmp(names[i], name))
			return (struct colref){ COL_BLOCK, names[i] };
	return (struct colref){ COL_NONE, NULL };
}

/* A block variable's column is left out when a parameter always gives its number. */
static bool block_shown(int f, const char *name)
{
	struct colref b = { COL_BLOCK, name };
	for (int k = 0; k < nparams(f); k++) {
		if (!shown_param(f, k))
			continue;
		bool same = true;
		for (int r = 0; r < rows_of(f) && same; r++) {
			const struct call *c = row_call(f, r);
			if (call_block(c, name) == INT_MIN)
				continue;
			struct colref v = { k, NULL };
			char *bt = col_text(c, &b), *vt = col_text(c, &v);
			same = !strcmp(bt, vt);
			free(bt);
			free(vt);
		}
		if (same)
			return false;
	}
	return true;
}

/* A profile's "join TABLE OTHER [KEY [OTHERKEY]] [COL=VALUE ...] [after=COL]": OTHER's columns TABLE
 * lacks, from OTHER's row for each of TABLE's rows. With no KEY, the row in the same function and
 * innermost block; with one, the first whose OTHERKEY (KEY by default) gives the same text, from any
 * function, among the rows whose COL gives VALUE. The columns go after TABLE's column COL (by default
 * after KEY, or at the end with no KEY). */
#define MAX_JOINS 8
#define MAX_FILTERS 4

struct join {
	int f;
	bool keyed;
	struct colref key, okey;
	int nfilters;
	struct { struct colref col; const char *value; } filters[MAX_FILTERS];
	bool placed;            /* after a column of the table's: after */
	struct colref after;
};

static const struct call *join_find(const struct call *c, const struct join *j)
{
	if (!j->keyed) {
		for (int r = 0; r < rows_of(j->f); r++) {
			const struct call *o = row_call(j->f, r);
			if (o->caller == c->caller && c->nb && o->nb && o->bvar[0] == c->bvar[0] && o->bn[0] == c->bn[0])
				return o;
		}
		return NULL;
	}
	char *want = col_text(c, &j->key);
	const struct call *found = NULL;
	for (int r = 0; r < rows_of(j->f) && !found && want[0]; r++) {
		const struct call *o = row_call(j->f, r);
		bool pass = true;
		for (int k = 0; k < j->nfilters && pass; k++) {
			char *v = col_text(o, &j->filters[k].col);
			pass = !strcmp(v, j->filters[k].value);
			free(v);
		}
		if (!pass)
			continue;
		char *have = col_text(o, &j->okey);
		if (!strcmp(want, have))
			found = o;
		free(have);
	}
	free(want);
	return found;
}

struct colsrc {
	int f;      /* the table whose rows fill it (this one, or a joined one) */
	struct colref r;
};

static void col_add(struct colsrc **cols, int *n, int *cap, int f, struct colref r)
{
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 32;
		*cols = xrealloc(*cols, *cap * sizeof **cols);
	}
	(*cols)[(*n)++] = (struct colsrc){ f, r };
}

/* A join line read: false (and an error) when it names a table or column the code lacks. */
static bool join_read(int f, const struct prof_line *pl, struct join *j)
{
	memset(j, 0, sizeof *j);
	int o = code_place(pl->v[1]);
	if (o < 0)
		return false;
	j->f = C.order[o];
	const char *key = NULL, *okey = NULL;
	for (int k = 2; k < pl->n; k++) {
		const char *eq = strchr(pl->v[k], '=');
		if (!eq) {
			/* KEY, then OTHERKEY */
			if (!key)
				key = pl->v[k];
			else if (!okey)
				okey = pl->v[k];
			else
				return false;
			continue;
		}
		char col[128];
		if (eq - pl->v[k] >= (int)sizeof col)
			return false;
		snprintf(col, sizeof col, "%.*s", (int)(eq - pl->v[k]), pl->v[k]);
		if (!strcmp(col, "after")) {
			j->after = col_named(f, eq + 1);
			j->placed = true;
			if (j->after.what == COL_NONE)
				return false;
			continue;
		}
		if (j->nfilters == MAX_FILTERS)
			return false;
		j->filters[j->nfilters].col = col_named(j->f, col);
		j->filters[j->nfilters].value = eq + 1;
		if (j->filters[j->nfilters].col.what == COL_NONE)
			return false;
		j->nfilters++;
	}
	j->keyed = key != NULL;
	if (!j->keyed)
		return !j->nfilters;   /* a filter needs a key */
	j->key = col_named(f, key);
	j->okey = col_named(j->f, okey ? okey : key);
	if (j->key.what == COL_NONE || j->okey.what == COL_NONE)
		return false;
	if (!j->placed) {
		j->after = j->key;
		j->placed = true;
	}
	return true;
}

/* A profile's "hide TABLE COL ...": columns of a table of the code's left out (a variable every call
 * passes, a block of other functions'). */
static bool hidden(int f, const char *own)
{
	const struct profile *p = G.prof;
	for (int l = 0; p && l < p->ndata; l++) {
		const struct prof_line *pl = &p->data[l];
		if (strcmp(pl->key, "hide") || pl->n < 2 || strcmp(pl->v[0], tab_name(f)))
			continue;
		for (int k = 1; k < pl->n; k++)
			if (!strcmp(pl->v[k], own))
				return true;
	}
	return false;
}

static bool same_colref(const struct colref *a, const struct colref *b)
{
	return a->what == b->what && (a->block == b->block || (a->block && b->block && !strcmp(a->block, b->block)));
}

int code_table(int i)
{
	if (i < 0 || i >= C.norder)
		return -1;
	int f = C.order[i];
	if (C.table[f] >= 0)
		return C.table[f];
	int nr = rows_of(f);
	/* the columns: the blocks' numbers by variable, each parameter (or the answer), each joined
	   table's columns this one lacks, the caller */
	struct colsrc *cols = NULL;
	int ncols = 0, capcols = 0;
	const char *names[MAX_BLOCK_COLS];
	int nnames = block_names(f, names);
	for (int k = 0; k < nnames; k++)
		if (block_shown(f, names[k]) && !hidden(f, names[k]))
			col_add(&cols, &ncols, &capcols, f, (struct colref){ COL_BLOCK, names[k] });
	for (int k = 0; k < nparams(f); k++)
		if (shown_param(f, k) && !hidden(f, param_name(f, k)))
			col_add(&cols, &ncols, &capcols, f, (struct colref){ k, NULL });
	struct join joins[MAX_JOINS];
	int njoins = 0;
	const struct profile *p = G.prof;
	for (int l = 0; p && l < p->ndata && njoins < MAX_JOINS; l++) {
		const struct prof_line *pl = &p->data[l];
		if (strcmp(pl->key, "join") || pl->n < 2 || strcmp(pl->v[0], tab_name(f)))
			continue;
		struct join *j = &joins[njoins];
		if (!join_read(f, pl, j)) {
			game_error("the profile's join of %s to %s names a table or column the code does not have",
			           pl->v[1], pl->v[0]);
			continue;
		}
		njoins++;
		/* after the column named, else at the end */
		int at = ncols;
		for (int c = 0; c < ncols && j->placed; c++)
			if (cols[c].f == f && same_colref(&cols[c].r, &j->after))
				at = c + 1;
		for (int k = 0; k < nparams(j->f); k++) {
			if (!shown_param(j->f, k) || (j->keyed && j->okey.what == k) ||
			    col_named(f, param_name(j->f, k)).what != COL_NONE || hidden(f, param_name(j->f, k)))
				continue;
			col_add(&cols, &ncols, &capcols, j->f, (struct colref){ k, NULL });
			struct colsrc moved = cols[ncols - 1];
			memmove(&cols[at + 1], &cols[at], (size_t)(ncols - 1 - at) * sizeof *cols);
			cols[at++] = moved;
		}
	}
	if (f < C.nf)
		col_add(&cols, &ncols, &capcols, f, (struct colref){ COL_CALLER, NULL });
	char file[300];
	snprintf(file, sizeof file, "%s.ain", G.code);
	struct dt_table *t = data_table_new(file, tab_name(f), "code", ncols, nr);
	for (int c = 0; c < ncols; c++) {
		const char *own;
		if (cols[c].r.what == COL_BLOCK)
			own = cols[c].r.block ? cols[c].r.block : "block";
		else if (cols[c].r.what == COL_CALLER)
			own = "called from";
		else
			own = param_name(cols[c].f, cols[c].r.what);
		/* "name (2)" for a name taken */
		char name[300];
		snprintf(name, sizeof name, "%s", own);
		for (int k = 2; ; k++) {
			bool taken = false;
			for (int j = 0; j < c && !taken; j++)
				taken = !strcmp(t->cols[j].own, name);
			if (!taken)
				break;
			snprintf(name, sizeof name, "%s (%d)", own, k);
		}
		t->cols[c].own = xstrdup(name);
	}
	for (int r = 0; r < nr; r++) {
		const struct call *cl = row_call(f, r);
		const struct call *joined[MAX_JOINS];
		for (int j = 0; j < njoins; j++)
			joined[j] = join_find(cl, &joins[j]);
		for (int c = 0; c < ncols; c++) {
			const struct call *src = cl;
			if (cols[c].f != f) {
				src = NULL;
				for (int j = 0; j < njoins; j++)
					if (joins[j].f == cols[c].f)
						src = joined[j];
			}
			t->cells[(size_t)r * ncols + c] = src ? col_text(src, &cols[c].r) : xstrdup("");
		}
	}
	free(cols);
	C.table[f] = (int)(t - DATA.t);
	data_table_done(t);
	return C.table[f];
}

/* The functions the profile's table lines name, as tables, in the profile's order. */
void code_profile_tables(void)
{
	const struct profile *p = G.prof;
	for (int l = 0; p && l < p->ndata; l++)
		if (!strcmp(p->data[l].key, "table") && p->data[l].n >= 1) {
			/* a table of the game's files: the code is not read for it */
			bool file = false;
			for (int k = 0; k < DATA.n && !file; k++)
				file = !strcmp(DATA.t[k].name, p->data[l].v[0]);
			if (file)
				continue;
			int i = code_place(p->data[l].v[0]);
			if (i >= 0)
				code_table(i);
		}
}

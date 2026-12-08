/* The browser's side of the copy of RQ MOD's 3D renderer (the other files of this folder, the
 * engine's own, unchanged): the calls the copied files make into the rest of the engine (OpenGL
 * past 1.1, the shaders by path, a sprite's texture, the clock, the game's folder), a guard that
 * turns the engine's fatal errors into messages, and the view of rb3d.h. */
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>
#include <cglm/cglm.h>

#include "system4.h"
#include "system4/aar.h"
#include "system4/archive.h"
#include "system4/cg.h"
#include "system4/hashtable.h"
#include "system4/utfsjis.h"

#include "3d_internal.h"
#include "asset_manager.h"
#include "audio.h"
#include "reign.h"
#include "sact.h"
#include "vm.h"
#include "xsystem4.h"

#include "rb3d.h"
#include "rb3d_private.h"
#include "rq_glb.h"
#include "rq_effect.h"

/* ---- OpenGL past 1.1 (gfx/gl.h) ---- */

#define RB3D_GL_DEFINE(type, name) type rb3d_##name;
RB3D_GL_CALLS(RB3D_GL_DEFINE)
#undef RB3D_GL_DEFINE

static bool gl_load(char *why, size_t n)
{
#define RB3D_GL_LOAD(type, name) \
	if (!(rb3d_##name = (type)SDL_GL_GetProcAddress(#name))) { \
		snprintf(why, n, "OpenGL has no %s", #name); \
		return false; \
	}
	RB3D_GL_CALLS(RB3D_GL_LOAD)
#undef RB3D_GL_LOAD
	return true;
}

/* ---- the guard ---- */

static struct {
	jmp_buf *jmp;
	SDL_threadID thread;
	void (*prev)(const char *msg);
	char msg[1024];
} guard;

static void guard_on_error(const char *msg)
{
	if (guard.jmp && SDL_ThreadID() == guard.thread) {
		snprintf(guard.msg, sizeof guard.msg, "%s", msg);
		longjmp(*guard.jmp, 1);
	}
	if (guard.prev)
		guard.prev(msg);
}

/* libsys4's "*ERROR*(path:function:line): text\n" as "text (file.c:line)". */
static void tidy_error(const char *msg, char *out, size_t n)
{
	const char *text = msg, *end;
	char where[160] = "";
	if (!strncmp(msg, "*ERROR*(", 8) && (end = strstr(msg, "): "))) {
		const char *in = msg + 8;
		const char *line = end, *func;
		while (line > in && line[-1] != ':')
			line--;
		func = line > in ? line - 1 : in;
		while (func > in && func[-1] != ':')
			func--;
		if (line > in && func > in) {
			const char *file = in, *s;
			for (s = in; s < func; s++)
				if (*s == '/' || *s == '\\')
					file = s + 1;
			snprintf(where, sizeof where, " (%.*s:%.*s)", (int)(func - file - 1), file,
			         (int)(end - line), line);
		}
		text = end + 3;
	}
	size_t len = strlen(text);
	while (len && (text[len - 1] == '\n' || text[len - 1] == '\r'))
		len--;
	snprintf(out, n, "%.*s%s", (int)len, text, where);
}

bool rb3d_guard(void (*fn)(void *arg), void *arg, char *err, size_t n)
{
	if (guard.jmp) {
		fn(arg);
		return true;
	}
	jmp_buf jmp;
	guard.prev = sys_error_handler;
	guard.thread = SDL_ThreadID();
	guard.msg[0] = 0;
	if (setjmp(jmp)) {
		guard.jmp = NULL;
		sys_error_handler = guard.prev;
		if (err && n)
			tidy_error(guard.msg, err, n);
		return false;
	}
	guard.jmp = &jmp;
	sys_error_handler = guard_on_error;
	fn(arg);
	guard.jmp = NULL;
	sys_error_handler = guard.prev;
	return true;
}

/* ---- the shaders (gfx/gfx.h), built into the program ---- */

extern const char rb3d_reign_v_glsl[], rb3d_reign_f_glsl[];
extern const char rb3d_reign_outline_v_glsl[], rb3d_reign_outline_f_glsl[];
extern const char rb3d_reign_shadow_v_glsl[], rb3d_reign_shadow_f_glsl[];

static const struct { const char *path, *text; } shader_files[] = {
	{ "shaders/reign.v.glsl", rb3d_reign_v_glsl },
	{ "shaders/reign.f.glsl", rb3d_reign_f_glsl },
	{ "shaders/reign_outline.v.glsl", rb3d_reign_outline_v_glsl },
	{ "shaders/reign_outline.f.glsl", rb3d_reign_outline_f_glsl },
	{ "shaders/reign_shadow.v.glsl", rb3d_reign_shadow_v_glsl },
	{ "shaders/reign_shadow.f.glsl", rb3d_reign_shadow_f_glsl },
};

/* As the engine's video.c builds a shader: its GLSL version, the defines, the file. */
GLuint gfx_load_shader_file(const char *path, GLenum type, const char *defines)
{
	const char *text = NULL;
	for (size_t i = 0; i < sizeof shader_files / sizeof shader_files[0]; i++)
		if (!strcmp(shader_files[i].path, path))
			text = shader_files[i].text;
	if (!text)
		ERROR("Failed to load shader file %s", path);
	const GLchar *source[3] = { "#version 140\n", defines ? defines : "", text };
	GLuint shader = glCreateShader(type);
	glShaderSource(shader, 3, source, NULL);
	glCompileShader(shader);
	GLint ok = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		GLint len = 0;
		glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
		char *log = xmalloc(len + 1);
		log[0] = 0;
		glGetShaderInfoLog(shader, len, NULL, log);
		ERROR("Failed to compile shader %s: %s", path, log);
	}
	return shader;
}

/* ---- textures and framebuffers (gfx/gfx.h) ---- */

static GLuint draw_fbo;
static GLint saved_fb, saved_vp[4];

/* Draws into t, as the engine's does; gfx_reset_framebuffer puts back the framebuffer and the
 * viewport that were bound before. */
GLuint gfx_set_framebuffer(GLenum target, Texture *t, int x, int y, int w, int h)
{
	glGetIntegerv(target == GL_READ_FRAMEBUFFER ? GL_READ_FRAMEBUFFER_BINDING : GL_DRAW_FRAMEBUFFER_BINDING, &saved_fb);
	glGetIntegerv(GL_VIEWPORT, saved_vp);
	if (!draw_fbo)
		glGenFramebuffers(1, &draw_fbo);
	glBindFramebuffer(target, draw_fbo);
	glFramebufferTexture2D(target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->handle, 0);
	if (glCheckFramebufferStatus(target) != GL_FRAMEBUFFER_COMPLETE)
		ERROR("Incomplete framebuffer");
	glViewport(x, y, w, h);
	return draw_fbo;
}

void gfx_reset_framebuffer(GLenum target, GLuint fbo)
{
	glBindFramebuffer(target, (GLuint)saved_fb);
	glViewport(saved_vp[0], saved_vp[1], saved_vp[2], saved_vp[3]);
}

/* The engine's 3D at the window's size (RQ MOD 2.67.0) is the game window's: the browser's views
 * are drawn at their own size, so the renderer never asks for another picture. */
float gfx_sharp_3d_scale(void)
{
	return 1.f;
}

struct texture *gfx_sharp_3d_target(int w, int h)
{
	(void)w;
	(void)h;
	return NULL;
}

void gfx_sharp_3d_drawn(void *key)
{
	(void)key;
}

/* The wide frame (RQ MOD 2.87.0) is the game window's too: the browser's views are never drawn
 * wider. */
bool gfx_wide_3d_plan(int x, int w, float scale, int *left_px, int *right_px)
{
	(void)x;
	(void)w;
	(void)scale;
	*left_px = *right_px = 0;
	return false;
}

void gfx_init_texture_with_cg(struct texture *t, struct cg *cg)
{
	GLint prev = 0;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
	glGenTextures(1, &t->handle);
	glBindTexture(GL_TEXTURE_2D, t->handle);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, cg->metrics.w, cg->metrics.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, cg->pixels);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
	t->w = cg->metrics.w;
	t->h = cg->metrics.h;
}

void gfx_delete_texture(struct texture *t)
{
	if (t->handle)
		glDeleteTextures(1, &t->handle);
	t->handle = 0;
	t->w = t->h = 0;
}

/* While a view draws over white (white_back), its first background picture is plain white. */
static bool white_back;

/* Draws a background picture the game's code sets under a 3D view. The browser's view sets one
 * only to draw over white: the renderer calls this between its clear and the models, into the
 * frame being drawn. */
void gfx_copy_stretch_blend_amap_alpha(struct texture *dst, int dx, int dy, int dw, int dh,
                                       struct texture *src, int sx, int sy, int sw, int sh, int a)
{
	if (!white_back)
		return;
	glClearColor(1.f, 1.f, 1.f, 1.f);
	glClear(GL_COLOR_BUFFER_BIT);
	glClearColor(0.f, 0.f, 0.f, 1.f);
}

/* ---- the sprites (sact.h): one per view, numbered from 1 as the engine's are ---- */

#define MAX_VIEWS 8

static struct sact_sprite sprites[MAX_VIEWS + 1];
static bool sprite_taken[MAX_VIEWS + 1];

struct sact_sprite *sact_try_get_sprite(int sp)
{
	return sp >= 1 && sp <= MAX_VIEWS && sprite_taken[sp] ? &sprites[sp] : NULL;
}

void sprite_bind_plugin(struct sact_sprite *sp, struct draw_plugin *plugin)
{
	sp->plugin = plugin;
}

struct texture *sprite_get_texture(struct sact_sprite *sp)
{
	return &sp->texture;
}

void sprite_init_color(struct sact_sprite *sp, int w, int h, int r, int g, int b, int a)
{
	if (w < 1) w = 1;
	if (h < 1) h = 1;
	uint8_t *px = xmalloc((size_t)w * h * 4);
	for (size_t i = 0; i < (size_t)w * h; i++) {
		px[i * 4 + 0] = (uint8_t)r;
		px[i * 4 + 1] = (uint8_t)g;
		px[i * 4 + 2] = (uint8_t)b;
		px[i * 4 + 3] = (uint8_t)a;
	}
	GLint prev = 0;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
	if (sp->texture.handle)
		glDeleteTextures(1, &sp->texture.handle);
	glGenTextures(1, &sp->texture.handle);
	glBindTexture(GL_TEXTURE_2D, sp->texture.handle);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, (GLuint)prev);
	free(px);
	sp->texture.w = w;
	sp->texture.h = h;
}

void sprite_set_pos(struct sact_sprite *sp, int x, int y)
{
	sp->x = x;
	sp->y = y;
}

/* ---- the rest of the engine ---- */

/* The clock of the view being drawn, in milliseconds (vm.h). */
static uint64_t view_ticks;

uint64_t vm_game_ticks(void)
{
	return view_ticks;
}

/* The archive a view opens (xsystem4.h): the renderer asks for Data/ReignData.red by name. */
static const char *red_path;

char *gamedir_path(const char *path)
{
	return strdup(red_path ? red_path : path);
}

const char *display_utf0(const char *utf)
{
	return utf;
}

/* The game's 3D options (reign.h): the views draw without anti-aliasing, as a game whose Config
 * leaves it off. */
struct RE_options RE_options;

struct cg *asset_cg_load(int no)
{
	return NULL;
}

int wav_unprepare(int id) { return 0; }
int wav_play(int id) { return 0; }
int wav_stop(int id) { return 0; }
int wav_seek(int id, int pos) { return 0; }
int wav_get_unused_channel(void) { return -1; }
int wav_prepare_from_archive_data(int id, int metadata_no, struct archive_data *dfile) { return 0; }

/* The tries of the load under way (rb3d_view_load sets them around its guarded load), or NULL. */
static struct rb3d_tries *load_tries;

/* The engine's modloader_texture.c (left out): a mod's picture on one of a model's textures, here
 * the view's tries (rb3d_textures.c), by the engine's rule. */
struct cg *RE_mod_texture(struct archive_data *game, const char *path, const char *name, int kind)
{
	return load_tries ? rb3d_tries_answer(load_tries, game, path, name, kind) : NULL;
}

/* The engine's modloader_model.c (left out): a model of a mod's own, here the one set for its path. */
static char *mod_model_path;
static struct rq_glb *mod_model_glb;

void rb3d_set_mod_model(const char *path, struct rq_glb *glb)
{
	free(mod_model_path);
	mod_model_path = path && glb ? xstrdup(path) : NULL;
	mod_model_glb = path ? glb : NULL;
}

struct rq_glb *RE_mod_model(const char *path)
{
	return mod_model_path && path && !strcmp(path, mod_model_path) ? mod_model_glb : NULL;
}

/* The engine's modloader_model.c too: a game model playing an animations file, here the one set
 * for its path. */
static char *mod_moves_path;
static struct rq_glb *mod_moves_glb;

void rb3d_set_mod_moves(const char *path, struct rq_glb *glb)
{
	free(mod_moves_path);
	mod_moves_path = path && glb ? xstrdup(path) : NULL;
	mod_moves_glb = path ? glb : NULL;
}

struct rq_glb *RE_mod_moves(const char *path)
{
	return mod_moves_path && path && !strcmp(path, mod_moves_path) ? mod_moves_glb : NULL;
}

void rb3d_moves_path(const char *path, char *out, size_t n)
{
	const char *base = strrchr(path, '\\');
	if (base)
		snprintf(out, n, "%.*s\\*1\\%s", (int)(base - path), path, base + 1);
	else
		snprintf(out, n, "*1\\%s", path);
}

struct rq_glb *rb3d_open_moves(struct aar_archive *red, const struct rb3d_model *m, const void *data, size_t size,
                               const char *name, uint8_t *(*read)(void *ctx, const char *path, size_t *size),
                               void *ctx, struct rq_glb_report *report, char *why, size_t n)
{
	const char *base = strrchr(m->path, '\\');
	struct archive_data *d = red ? RE_get_aar_entry(&red->ar, m->path, base ? base + 1 : m->path, ".POL") : NULL;
	struct pol *pol = d ? pol_parse(d->data, d->size) : NULL;
	if (d)
		archive_free_data(d);
	if (!pol) {
		snprintf(why, n, "the game model %s has no .POL that reads", m->folder);
		return NULL;
	}
	int nb = 0;
	struct rq_glb_bone *bones = rq_glb_pol_bones(pol, &nb);
	struct rq_glb *glb = rq_glb_open_moves(data, size, name, read, ctx, bones, nb, report);
	free(bones);
	pol_free(pol);
	return glb;
}

/* The engine's debug.c (left out): its JSON of a sprite and its debugger's hooks. */
void re_debug_init(void)
{
}

cJSON *RE_to_json(struct sact_sprite *sp, bool verbose)
{
	return NULL;
}

/* ---- the browser's own drawing: the see-through picture and the lines ---- */

/* The alpha from a frame drawn over black and the same frame over white: what lets the white
 * through is see-through by that much, and the colour over black is the colour times the alpha. */
static const char matte_vs[] =
	"#version 140\n"
	"void main() {\n"
	"	vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
	"	gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
	"}\n";
static const char matte_fs[] =
	"#version 140\n"
	"uniform sampler2D black_tex;\n"
	"uniform sampler2D white_tex;\n"
	"out vec4 color;\n"
	"void main() {\n"
	"	ivec2 p = ivec2(gl_FragCoord.xy);\n"
	"	vec3 b = texelFetch(black_tex, p, 0).rgb;\n"
	"	vec3 w = texelFetch(white_tex, p, 0).rgb;\n"
	"	float a = clamp(1.0 - max(max(w.r - b.r, w.g - b.g), w.b - b.b), 0.0, 1.0);\n"
	"	color = a > 0.0 ? vec4(clamp(b / a, 0.0, 1.0), a) : vec4(0.0);\n"
	"}\n";
static const char line_vs[] =
	"#version 140\n"
	"in vec3 pos;\n"
	"uniform mat4 mvp;\n"
	"void main() { gl_Position = mvp * vec4(pos, 1.0); }\n";
static const char line_fs[] =
	"#version 140\n"
	"uniform vec4 color;\n"
	"out vec4 out_color;\n"
	"void main() { out_color = color; }\n";

static struct {
	bool ok;
	GLuint matte, line;      /* the programs */
	GLint line_mvp, line_color;
	GLuint vao, line_vao, line_vbo, fbo;
} own;

static GLuint own_shader(GLenum type, const char *src, char *log, size_t n)
{
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &src, NULL);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		glGetShaderInfoLog(sh, (GLsizei)n, NULL, log);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

static GLuint own_program(const char *vs, const char *fs, char *log, size_t n)
{
	GLuint v = own_shader(GL_VERTEX_SHADER, vs, log, n);
	GLuint f = v ? own_shader(GL_FRAGMENT_SHADER, fs, log, n) : 0;
	if (!f) {
		if (v)
			glDeleteShader(v);
		return 0;
	}
	GLuint p = glCreateProgram();
	glAttachShader(p, v);
	glAttachShader(p, f);
	glBindAttribLocation(p, 0, "pos");
	glLinkProgram(p);
	glDeleteShader(v);
	glDeleteShader(f);
	GLint ok = 0;
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok) {
		glGetProgramInfoLog(p, (GLsizei)n, NULL, log);
		glDeleteProgram(p);
		return 0;
	}
	return p;
}

/* False when a program does not build: the view then draws over black only, with no lines. */
static bool own_init(char *log, size_t n)
{
	GLint prog = 0, vao = 0, buf = 0;
	glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf);
	own.matte = own_program(matte_vs, matte_fs, log, n);
	own.line = own.matte ? own_program(line_vs, line_fs, log, n) : 0;
	if (!own.line)
		return false;
	glUseProgram(own.matte);
	glUniform1i(glGetUniformLocation(own.matte, "black_tex"), 0);
	glUniform1i(glGetUniformLocation(own.matte, "white_tex"), 1);
	own.line_mvp = glGetUniformLocation(own.line, "mvp");
	own.line_color = glGetUniformLocation(own.line, "color");
	glGenVertexArrays(1, &own.vao);
	glGenVertexArrays(1, &own.line_vao);
	glGenBuffers(1, &own.line_vbo);
	glBindVertexArray(own.line_vao);
	glBindBuffer(GL_ARRAY_BUFFER, own.line_vbo);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), NULL);
	glGenFramebuffers(1, &own.fbo);
	glUseProgram((GLuint)prog);
	glBindVertexArray((GLuint)vao);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)buf);
	return true;
}

/* ---- whether the view can draw ---- */

static void build_renderer(void *arg)
{
	re_plugin_version = RE_TAPIR_PLUGIN;
	RE_renderer_free(RE_renderer_new());
}

static bool version_at_least(const char *s, int major, int minor)
{
	int a = 0, b = 0;
	if (!s || sscanf(s, "%d.%d", &a, &b) < 2)
		return false;
	return a > major || (a == major && b >= minor);
}

bool rb3d_ready(char *why, size_t n)
{
	static int state;  /* 0: not asked; 1: yes; -1: no, for ready_why */
	static char ready_why[512];
	if (!state) {
		const char *ver = (const char *)glGetString(GL_VERSION);
		const char *glsl = (const char *)glGetString(GL_SHADING_LANGUAGE_VERSION);
		if (!version_at_least(ver, 3, 1)) {
			snprintf(ready_why, sizeof ready_why, "The 3D view needs OpenGL 3.1; this PC's is %s",
			         ver ? ver : "unknown");
		} else if (!version_at_least(glsl, 1, 40)) {
			snprintf(ready_why, sizeof ready_why, "The 3D view needs GLSL 1.40; this PC's is %s",
			         glsl ? glsl : "unknown");
		} else if (gl_load(ready_why, sizeof ready_why)) {
			char err[400];
			if (rb3d_guard(build_renderer, NULL, err, sizeof err)) {
				state = 1;
				char log[512] = "";
				own.ok = own_init(log, sizeof log);
				if (!own.ok)
					WARNING("The 3D view's own shaders do not build here (no see-through pictures, no lines): %s", log);
			} else {
				snprintf(ready_why, sizeof ready_why, "The 3D view's shaders do not build here: %s", err);
			}
		}
		if (!state)
			state = -1;
	}
	if (state < 0 && why && n)
		snprintf(why, n, "%s", ready_why);
	return state > 0;
}

/* ---- the view ---- */

struct rb3d_view {
	int sprite;
	struct RE_plugin *plugin;
	int inst;                 /* the model's instance, or -1 */
	int bg;                   /* the fight background's instance, or -1 */
	int beside;               /* a game monster beside the model in the fight (rb3d_view_beside), or -1 */
	char *bg_path;            /* its path, kept in the plugin's cache when another model loads */
	/* the motion */
	int play_state;           /* how it plays: RE_MOTION_STATE_LOOP or _NOLOOP */
	bool hold;                /* the next draw shows the frame as it is */
	float frame;              /* the frame the last draw showed */
	uint32_t last_ms;         /* the clock at the last draw */
	bool clock_set;
	/* the pictures */
	GLuint tex_white, tex_matte;
	int tw, th;
	unsigned shown;           /* the texture of the last draw */
	/* what the model is */
	struct rb3d_info info;
	float *walk;              /* the walk mesh's edges, 6 floats each, in the model's space */
	int nwalk;
	float *heads;             /* each bone's head in the rest pose, 3 floats each */
	vec3 (*bone_boxes)[2];    /* each bone's box: the vertices it moves, at rest (invalid: none) */
	vec3 motion_box[2];       /* the box the model fills through its motion's frames, in its space */
	bool has_motion_box;
	struct rb3d_tries *tries; /* PNGs tried on the model's textures (rb3d_view_set_tries), or NULL */
	/* a room of a mod's own (rb3d_view_set_room) */
	uint8_t *room_cells;      /* RQ_GLB_ROOM_CELLS squared, or NULL */
	float *room_height;
	struct rq_glb_marks room_marks;   /* its spots and wide spots the view's own copies */
	int figure;               /* a game model standing on the room (rb3d_view_figure), or -1 */
	/* a fight (rb3d_view_crowd, rb3d_view_fight_look, rb3d_view_set_places) */
	int crowd[RB3D_PLACES];   /* the monsters on the five places, or -1 */
	bool has_look;
	struct rb3d_fight_look look;
	int light;                /* the look's sun, a directional light, or -1 */
	vec3 ambient0;            /* the plugin's own ambient and fog, put back when the look goes */
	int fog_mode0, fog_type0;
	bool has_places;
	bool place_floor[RB3D_PLACES];
	/* an effect file of a mod's own played on the model (rb3d_view_effect) */
	int fx;                   /* its instance, or -1 */
};

static struct RE_instance *instance_at(const struct rb3d_view *v, int i)
{
	return i >= 0 && i < v->plugin->nr_instances ? v->plugin->instances[i] : NULL;
}

static struct RE_instance *view_inst(const struct rb3d_view *v)
{
	return instance_at(v, v->inst);
}

struct RE_plugin *rb3d_view_plugin(struct rb3d_view *v)
{
	return v->plugin;
}

struct RE_instance *rb3d_view_instance(struct rb3d_view *v)
{
	return view_inst(v);
}

struct view_new_args {
	struct rb3d_view *v;
	const char *red;
	int w, h;
};

static void view_new_fn(void *arg)
{
	struct view_new_args *a = arg;
	struct rb3d_view *v = a->v;
	red_path = a->red;
	v->plugin = RE_plugin_new(RE_TAPIR_PLUGIN);
	red_path = NULL;
	if (!v->plugin)
		return;
	/* The game's 3D level 3 (its default): the light maps on, the outline on (the plugin's own
	 * default), the shadow straight down with its bias (a fight's SetShadowParam). */
	v->plugin->light_map_mode = 1;
	v->plugin->shadow_bias = 0.01f;
	glm_vec3_copy((vec3){ 0.f, -1.f, 0.f }, v->plugin->shadow_map_light_dir);
	glm_vec3_copy(v->plugin->global_ambient, v->ambient0);
	v->fog_mode0 = v->plugin->fog_mode;
	v->fog_type0 = v->plugin->fog_type;
	view_ticks = 0;
	sprite_init_color(&sprites[v->sprite], a->w, a->h, 0, 0, 0, 255);
	RE_plugin_bind(v->plugin, v->sprite);
	RE_set_viewport(v->plugin, 0, 0, a->w, a->h);
}

struct rb3d_view *rb3d_view_new(const char *red_path_in, int w, int h, char *err, size_t n)
{
	if (!rb3d_ready(err, n))
		return NULL;
	if (w < 1) w = 1;
	if (h < 1) h = 1;
	int sp = 0;
	for (int i = 1; i <= MAX_VIEWS && !sp; i++)
		if (!sprite_taken[i])
			sp = i;
	if (!sp) {
		snprintf(err, n, "Too many 3D views");
		return NULL;
	}
	struct rb3d_view *v = xcalloc(1, sizeof *v);
	v->sprite = sp;
	v->inst = v->bg = v->beside = v->figure = v->light = v->fx = -1;
	for (int i = 0; i < RB3D_PLACES; i++)
		v->crowd[i] = -1;
	v->play_state = RE_MOTION_STATE_LOOP;
	sprite_taken[sp] = true;
	memset(&sprites[sp], 0, sizeof sprites[sp]);
	struct view_new_args a = { v, red_path_in, w, h };
	bool ok = rb3d_guard(view_new_fn, &a, err, n);
	red_path = NULL;
	if (ok && !v->plugin)
		snprintf(err, n, "Could not open %s", red_path_in);
	if (!ok || !v->plugin) {
		/* A plugin half bound is left as it is; its sprite stays taken, so nothing draws with it. */
		if (!v->plugin) {
			gfx_delete_texture(&sprites[sp].texture);
			sprite_taken[sp] = false;
		}
		free(v);
		return NULL;
	}
	return v;
}

static void forget_room(struct rb3d_view *v)
{
	free(v->room_cells);
	free(v->room_height);
	free(v->room_marks.spots);
	free(v->room_marks.wide);
	v->room_cells = NULL;
	v->room_height = NULL;
	memset(&v->room_marks, 0, sizeof v->room_marks);
}

static void forget_overlays(struct rb3d_view *v)
{
	forget_room(v);
	free(v->walk);
	free(v->heads);
	free(v->bone_boxes);
	v->walk = v->heads = NULL;
	v->bone_boxes = NULL;
	v->nwalk = 0;
}

void rb3d_view_free(struct rb3d_view *v)
{
	if (!v)
		return;
	RE_plugin_free(v->plugin);
	gfx_delete_texture(&sprites[v->sprite].texture);
	sprite_taken[v->sprite] = false;
	if (v->tex_white)
		glDeleteTextures(1, &v->tex_white);
	if (v->tex_matte)
		glDeleteTextures(1, &v->tex_matte);
	forget_overlays(v);
	free(v->bg_path);
	rb3d_tries_free(v->tries);
	free(v);
}

void rb3d_view_set_tries(struct rb3d_view *v, struct rb3d_tries *t)
{
	if (v->tries != t)
		rb3d_tries_free(v->tries);
	v->tries = t;
}

struct rb3d_tries *rb3d_view_tries(struct rb3d_view *v)
{
	return v->tries;
}

struct resize_args {
	struct rb3d_view *v;
	int w, h;
};

static void resize_fn(void *arg)
{
	struct resize_args *a = arg;
	RE_set_viewport(a->v->plugin, 0, 0, a->w, a->h);
}

bool rb3d_view_resize(struct rb3d_view *v, int w, int h, char *err, size_t n)
{
	if (w < 1) w = 1;
	if (h < 1) h = 1;
	struct texture *t = &sprites[v->sprite].texture;
	if (t->w == w && t->h == h)
		return true;
	struct resize_args a = { v, w, h };
	bool ok = rb3d_guard(resize_fn, &a, err, n);
	v->shown = 0;
	return ok;
}

/* The bones of a model with no motion, as identity: its rest pose. The renderer's outline reads them
 * for a boned model whether a motion plays or not. */
static void rest_bones(struct RE_instance *inst)
{
	if (!inst->model || inst->model->nr_bones <= 0 || !inst->bone_transforms_ubo)
		return;
	for (int i = 0; i < inst->model->nr_bones; i++) {
		memset(inst->bone_transforms[i], 0, sizeof(mat3x4));
		inst->bone_transforms[i][0][0] = inst->bone_transforms[i][1][1] = inst->bone_transforms[i][2][2] = 1.0f;
	}
	glBindBuffer(GL_UNIFORM_BUFFER, inst->bone_transforms_ubo);
	glBufferSubData(GL_UNIFORM_BUFFER, 0, inst->model->nr_bones * sizeof(mat3x4), inst->bone_transforms);
	glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

static void drop_background(struct rb3d_view *v)
{
	if (v->bg >= 0)
		RE_release_instance(v->plugin, v->bg);
	v->bg = -1;
}

static void drop_beside(struct rb3d_view *v)
{
	if (v->beside >= 0)
		RE_release_instance(v->plugin, v->beside);
	v->beside = -1;
}

static void drop_crowd(struct rb3d_view *v)
{
	for (int i = 0; i < RB3D_PLACES; i++) {
		if (v->crowd[i] >= 0)
			RE_release_instance(v->plugin, v->crowd[i]);
		v->crowd[i] = -1;
	}
}

static bool has_crowd(const struct rb3d_view *v)
{
	for (int i = 0; i < RB3D_PLACES; i++)
		if (v->crowd[i] >= 0)
			return true;
	return false;
}

static void drop_figure(struct rb3d_view *v)
{
	if (v->figure >= 0)
		RE_release_instance(v->plugin, v->figure);
	v->figure = -1;
}

static void drop_fx(struct rb3d_view *v)
{
	if (v->fx >= 0)
		RE_release_instance(v->plugin, v->fx);
	v->fx = -1;
}

static void drop_model(struct rb3d_view *v)
{
	/* an effect on the model goes with it: rb3d_view_effect plays it again on the next */
	drop_fx(v);
	if (v->inst >= 0)
		RE_release_instance(v->plugin, v->inst);
	v->inst = -1;
	forget_overlays(v);
	memset(&v->info, 0, sizeof v->info);
	v->has_motion_box = false;
}

/* The box the model fills through the frames first to last of its motion, for the orbit camera, so
 * a motion that carries the model away (a monster's leap at the camera) stays in the frame: each
 * frame's bones posed as the engine's update_bones poses them, each bone's box moved by its skin
 * matrix (a vertex lies between the places its bones move it to, so their boxes hold it), and the
 * model's own box at rest. */
static void set_motion_box(struct rb3d_view *v, struct RE_instance *inst, int first, int last)
{
	v->has_motion_box = false;
	if (!inst || !inst->model || !inst->motion || !inst->motion->mot || !v->bone_boxes)
		return;
	struct model *mdl = inst->model;
	struct mot *mot = inst->motion->mot;
	int nb = mdl->nr_bones;
	if (nb <= 0 || nb > MAX_BONES || (int)mot->nr_bones != nb || mot->nr_frames == 0)
		return;
	if (first < 0)
		first = 0;
	if (last > (int)mot->nr_frames - 1)
		last = (int)mot->nr_frames - 1;
	glm_vec3_copy(mdl->aabb[0], v->motion_box[0]);
	glm_vec3_copy(mdl->aabb[1], v->motion_box[1]);
	static mat4 posed[MAX_BONES];
	for (int f = first; f <= last; f++) {
		for (int i = 0; i < nb; i++) {
			const struct mot_frame *mf = &mot->motions[i]->frames[f];
			mat4 t;
			glm_translate_make(t, (float *)mf->pos);
			glm_quat_rotate(t, (float *)mf->rotq, t);
			int parent = mdl->bones[i].parent;
			if (parent >= 0 && parent < i)
				glm_mat4_mul(posed[parent], t, t);
			glm_mat4_copy(t, posed[i]);
			if (!glm_aabb_isvalid(v->bone_boxes[i]))
				continue;
			mat4 skin;
			vec3 moved[2];
			glm_mat4_mul(t, mdl->bones[i].inverse_bind_matrix, skin);
			glm_aabb_transform(v->bone_boxes[i], skin, moved);
			glm_aabb_merge(v->motion_box, moved, v->motion_box);
		}
	}
	v->has_motion_box = true;
}

void rb3d_view_share_box(struct rb3d_view *dst, const struct rb3d_view *src)
{
	dst->has_motion_box = src->has_motion_box;
	glm_vec3_copy((float *)src->motion_box[0], dst->motion_box[0]);
	glm_vec3_copy((float *)src->motion_box[1], dst->motion_box[1]);
}

struct keep_model {
	struct model *keep;
};

static void free_cached_model(struct ht_slot *slot, void *data)
{
	struct keep_model *k = data;
	if (slot->value && slot->value != k->keep)
		model_free(slot->value);
}

/* The plugin caches each model it loads until it is freed (every model at once would be gigabytes
 * of textures): before another model loads, the cache keeps only the fight background's. */
static void forget_models(struct rb3d_view *v)
{
	struct RE_plugin *p = v->plugin;
	struct keep_model k = { NULL };
	if (v->bg_path)
		k.keep = ht_get(p->model_cache, v->bg_path, NULL);
	ht_foreach(p->model_cache, free_cached_model, &k);
	ht_free(p->model_cache);
	p->model_cache = ht_create(32);
	if (k.keep)
		ht_put(p->model_cache, v->bg_path, NULL)->value = k.keep;
}

static void count_texture(const char ***names, int *n, const char *name)
{
	if (!name || !name[0])
		return;
	for (int i = 0; i < *n; i++)
		if (!strcmp((*names)[i], name))
			return;
	*names = xrealloc(*names, (*n + 1) * sizeof **names);
	(*names)[(*n)++] = name;
}

static void count_material_textures(const char ***names, int *n, const struct pol_material_group *g, int depth)
{
	for (int t = 0; t < MAX_TEXTURE_TYPE; t++)
		count_texture(names, n, g->m.textures[t]);
	if (depth < 4)
		for (uint32_t c = 0; c < g->nr_children; c++)
			count_material_textures(names, n, &g->children[c], depth + 1);
}

/* What the POL holds beyond the drawn model: its version, its triangles, the walk mesh and the
 * pictures its materials name. A mod's model: the POL its file is read into. */
static void read_pol_facts(struct rb3d_view *v, const char *path)
{
	struct rq_glb *glb = RE_mod_model(path);
	struct pol *pol;
	if (glb) {
		pol = rq_glb_pol(glb);
	} else {
		const char *base = strrchr(path, '\\');
		base = base ? base + 1 : path;
		struct archive_data *d = RE_get_aar_entry(v->plugin->aar, path, base, ".POL");
		if (!d)
			return;
		pol = pol_parse(d->data, d->size);
		archive_free_data(d);
	}
	if (!pol)
		return;
	v->info.pol_version = pol->version;
	struct RE_instance *inst = view_inst(v);
	struct model *mdl = inst ? inst->model : NULL;
	if (mdl && mdl->bone_map && mdl->nr_bones > 0) {
		v->bone_boxes = xmalloc((size_t)mdl->nr_bones * sizeof *v->bone_boxes);
		for (int b = 0; b < mdl->nr_bones; b++)
			glm_aabb_invalidate(v->bone_boxes[b]);
	}
	int lines = 0;
	for (uint32_t i = 0; i < pol->nr_meshes; i++) {
		struct pol_mesh *m = pol->meshes[i];
		if (!m)
			continue;
		if (strcmp(m->name, "collision")) {
			v->info.triangles += (int)m->nr_triangles;
			/* each bone's box: the vertices it has a weight on, as the model's bone map names it */
			for (uint32_t k = 0; v->bone_boxes && k < m->nr_vertices; k++) {
				const struct pol_vertex *pv = &m->vertices[k];
				for (uint32_t w = 0; w < pv->nr_weights; w++) {
					struct bone *b = pv->weights[w].weight > 0 ? ht_get_int(mdl->bone_map, (int)pv->weights[w].bone, NULL) : NULL;
					if (b && b->index >= 0 && b->index < mdl->nr_bones) {
						glm_vec3_minv(v->bone_boxes[b->index][0], (float *)pv->pos, v->bone_boxes[b->index][0]);
						glm_vec3_maxv(v->bone_boxes[b->index][1], (float *)pv->pos, v->bone_boxes[b->index][1]);
					}
				}
			}
			continue;
		}
		if (m->nr_triangles == 0)
			continue;   /* xrealloc to 0 bytes would free the lines and call it a failure */
		v->info.walk_triangles += (int)m->nr_triangles;
		v->walk = xrealloc(v->walk, ((size_t)lines + 3 * (size_t)m->nr_triangles) * 6 * sizeof(float));
		for (uint32_t t = 0; t < m->nr_triangles; t++) {
			for (int e = 0; e < 3; e++) {
				uint32_t a = m->triangles[t].vert_index[e], b = m->triangles[t].vert_index[(e + 1) % 3];
				if (a >= m->nr_vertices || b >= m->nr_vertices)
					continue;
				float *out = &v->walk[(size_t)lines * 6];
				memcpy(out, m->vertices[a].pos, 3 * sizeof(float));
				memcpy(out + 3, m->vertices[b].pos, 3 * sizeof(float));
				lines++;
			}
		}
	}
	v->nwalk = lines;
	const char **names = NULL;
	int nnames = 0;
	for (uint32_t i = 0; i < pol->nr_materials; i++)
		count_material_textures(&names, &nnames, &pol->materials[i], 0);
	v->info.textures = nnames;
	free(names);
	pol_free(pol);
}

struct load_args {
	struct rb3d_view *v;
	const char *path;
	bool ok;
};

/* A model with bones as a skinned instance, else as a static one, as the game's code makes them. */
static void load_fn(void *arg)
{
	struct load_args *a = arg;
	struct rb3d_view *v = a->v;
	struct RE_plugin *p = v->plugin;
	forget_models(v);
	int no = RE_create_instance(p);
	struct RE_instance *inst = p->instances[no];
	v->inst = no;
	RE_instance_set_type(inst, RE_ITYPE_SKINNED);
	if (!RE_instance_load(inst, a->path) || !inst->model)
		return;
	if (inst->model->nr_bones == 0) {
		RE_release_instance(p, no);
		no = RE_create_instance(p);
		inst = p->instances[no];
		v->inst = no;
		RE_instance_set_type(inst, RE_ITYPE_STATIC);
		if (!RE_instance_load(inst, a->path) || !inst->model)
			return;
	}
	inst->draw = true;
	rest_bones(inst);
	struct model *m = inst->model;
	v->info.loaded = true;
	v->info.meshes = m->nr_meshes;
	v->info.materials = m->nr_materials;
	v->info.bones = m->nr_bones;
	for (int k = 0; k < 3; k++)
		v->info.size[k] = m->aabb[1][k] - m->aabb[0][k];
	if (m->nr_bones > 0) {
		v->heads = xmalloc((size_t)m->nr_bones * 3 * sizeof(float));
		for (int i = 0; i < m->nr_bones; i++) {
			mat4 inv;
			glm_mat4_inv(m->bones[i].inverse_bind_matrix, inv);
			memcpy(&v->heads[i * 3], inv[3], 3 * sizeof(float));
		}
	}
	read_pol_facts(v, a->path);
	a->ok = true;
}

bool rb3d_view_load(struct rb3d_view *v, const char *path, char *err, size_t n)
{
	/* the load frees every model the plugin keeps but the background's: the monster beside and a
	 * figure on a room go too */
	drop_figure(v);
	drop_beside(v);
	drop_crowd(v);
	drop_background(v);
	drop_model(v);
	v->has_places = false;
	v->plugin->shadow_mode = 0;
	v->play_state = RE_MOTION_STATE_LOOP;
	v->hold = true;
	v->frame = 0;
	v->shown = 0;
	struct load_args a = { v, path, false };
	/* bg_path goes only after the load, so the cache keeps the background's model for the fight
	 * that is set again on the next model. The tries are the model's only: set just around its load
	 * (a fight background loads without them). */
	load_tries = rb3d_tries_for(v->tries, path) ? v->tries : NULL;
	bool ok = rb3d_guard(load_fn, &a, err, n);
	load_tries = NULL;
	free(v->bg_path);
	v->bg_path = NULL;
	if (!ok) {
		drop_model(v);
		return false;
	}
	if (!a.ok) {
		drop_model(v);
		snprintf(err, n, "%s: no model there, or it does not read", path);
		return false;
	}
	return true;
}

struct fight_args {
	struct rb3d_view *v;
	const char *bg_path;
	float scale;
	vec3 offset;
	bool make_shadow;
	float radius;
	bool ok;
};

/* As CBattleMode sets a fight with one monster: the background a static instance that receives the
 * shadow and casts none, with no outline at level 3; the monster in the middle place, (0, 0.004, 0)
 * with its offset and 0.004 more on y, angle 0, at its scale, receiving no shadow. The engine's
 * SetInstancePos turns the game's z over. */
static void fight_fn(void *arg)
{
	struct fight_args *a = arg;
	struct rb3d_view *v = a->v;
	struct RE_plugin *p = v->plugin;
	struct RE_instance *inst = view_inst(v);
	drop_beside(v);
	drop_background(v);
	free(v->bg_path);
	v->bg_path = NULL;
	if (inst) {
		glm_vec3_zero(inst->pos);
		glm_vec3_one(inst->scale);
		inst->pitch = inst->yaw = inst->roll = 0;
		inst->draw_shadow = false;
		inst->make_shadow = false;
		inst->shadow_volume_bone_radius = 0.1f;
		inst->local_transform_needs_update = true;
	}
	if (!a->bg_path) {
		a->ok = true;
		return;
	}
	int no = RE_create_instance(p);
	struct RE_instance *bg = p->instances[no];
	v->bg = no;
	RE_instance_set_type(bg, RE_ITYPE_STATIC);
	if (!RE_instance_load(bg, a->bg_path) || !bg->model)
		return;
	v->bg_path = xstrdup(a->bg_path);
	bg->draw = true;
	bg->draw_shadow = true;
	bg->make_shadow = false;
	bg->draw_edge = false;
	glm_vec3_zero(bg->ambient);
	if (inst) {
		inst->pos[0] = a->offset[0];
		inst->pos[1] = 0.004f + a->offset[1] + 0.004f;
		inst->pos[2] = -a->offset[2];
		glm_vec3_broadcast(a->scale, inst->scale);
		inst->make_shadow = a->make_shadow;
		inst->shadow_volume_bone_radius = a->radius;
		inst->local_transform_needs_update = true;
	}
	a->ok = true;
}

bool rb3d_view_fight(struct rb3d_view *v, const char *bg_path, float scale, const float offset[3],
                     bool make_shadow, float shadow_bone_radius, char *err, size_t n)
{
	struct fight_args a = { v, bg_path, scale > 0 ? scale : 1, { 0, 0, 0 }, make_shadow, shadow_bone_radius, false };
	if (offset)
		glm_vec3_copy((float *)offset, a.offset);
	if (err && n)
		err[0] = 0;
	if (!rb3d_guard(fight_fn, &a, err, n) || !a.ok) {
		drop_background(v);
		if (err && n && !err[0])
			snprintf(err, n, "%s: no fight background there, or it does not read", bg_path);
		return false;
	}
	return true;
}

struct beside_args {
	struct rb3d_view *v;
	const char *path;
	float scale;
	vec3 offset;
	bool make_shadow;
	float radius;
	const char *motion;
	const struct rb3d_play *play;
	bool ok;
};

/* A monster as CMonsterList's Align sets one on a place of a fight: at (x, 0.004, z) in the world
 * (the game's place, its z turned over) with its offset and 0.004 more on y, at its scale, turned by
 * yaw (the place's angle, which the engine's SetInstanceAngle turns over), receiving no shadow; its
 * instance in *slot. False when it or its motion does not load. */
static bool stand_monster(struct rb3d_view *v, int *slot, const struct beside_args *a, float x, float z, float yaw)
{
	struct RE_plugin *p = v->plugin;
	int no = RE_create_instance(p);
	struct RE_instance *inst = p->instances[no];
	*slot = no;
	RE_instance_set_type(inst, RE_ITYPE_SKINNED);
	if (!RE_instance_load(inst, a->path) || !inst->model)
		return false;
	if (inst->model->nr_bones == 0) {
		RE_release_instance(p, no);
		no = RE_create_instance(p);
		inst = p->instances[no];
		*slot = no;
		RE_instance_set_type(inst, RE_ITYPE_STATIC);
		if (!RE_instance_load(inst, a->path) || !inst->model)
			return false;
	}
	inst->draw = true;
	inst->draw_shadow = false;
	inst->pos[0] = x + a->offset[0];
	inst->pos[1] = 0.004f + a->offset[1] + 0.004f;
	inst->pos[2] = z - a->offset[2];
	inst->yaw = yaw;
	glm_vec3_broadcast(a->scale, inst->scale);
	inst->shadow_volume_bone_radius = a->radius;
	inst->local_transform_needs_update = true;
	rest_bones(inst);
	/* a boned model in its rest pose has no sphere to cast its shadow from: it casts one only while
	 * its motion plays, as in a fight */
	inst->make_shadow = false;
	if (a->motion && a->motion[0] && a->play && inst->type == RE_ITYPE_SKINNED) {
		if (!RE_instance_load_motion(inst, a->motion) || !inst->motion)
			return false;
		RE_motion_set_frame_range(inst->motion, (float)a->play->begin, (float)a->play->end);
		RE_motion_set_loop_frame_range(inst->motion, (float)a->play->loop_begin, (float)a->play->loop_end);
		RE_motion_set_state(inst->motion, a->play->loop ? RE_MOTION_STATE_LOOP : RE_MOTION_STATE_NOLOOP);
		RE_motion_set_frame(inst->motion, (float)a->play->start);
		inst->make_shadow = a->make_shadow;
	} else if (inst->type == RE_ITYPE_STATIC) {
		inst->make_shadow = a->make_shadow;
	}
	return true;
}

/* As CMonsterList's Align sets the first enemy of a fight of three: in the left place, (-1, 0.004, 0),
 * turned by the place's angle, -15. */
static void beside_fn(void *arg)
{
	struct beside_args *a = arg;
	struct rb3d_view *v = a->v;
	drop_beside(v);
	if (!a->path) {
		a->ok = true;
		return;
	}
	a->ok = stand_monster(v, &v->beside, a, -1.0f, 0.0f, 15.0f);
}

bool rb3d_view_beside(struct rb3d_view *v, const char *path, float scale, const float offset[3], bool make_shadow,
                      float shadow_bone_radius, const char *motion, const struct rb3d_play *play, char *err, size_t n)
{
	struct beside_args a = { v, path, scale > 0 ? scale : 1, { 0, 0, 0 }, make_shadow, shadow_bone_radius, motion, play,
	                         false };
	if (offset)
		glm_vec3_copy((float *)offset, a.offset);
	if (err && n)
		err[0] = 0;
	if (path && v->bg < 0) {
		snprintf(err, n, "a monster stands beside the model only in a fight: set a fight background first");
		return false;
	}
	if (!rb3d_guard(beside_fn, &a, err, n) || !a.ok) {
		drop_beside(v);
		if (err && n && !err[0])
			snprintf(err, n, "%s: no model there, or it or its motion does not read", path);
		return false;
	}
	return true;
}

bool rb3d_view_has_beside(const struct rb3d_view *v)
{
	return instance_at(v, v->beside) != NULL;
}

/* The game's angles of the five places of a fight of five (CMonsterList's Align), as the yaw the
 * engine's SetInstanceAngle makes of them. */
static const float place_yaw[RB3D_PLACES] = { 15.f, 8.f, 0.f, -8.f, -15.f };

static void crowd_fn(void *arg)
{
	struct beside_args *a = arg;
	struct rb3d_view *v = a->v;
	drop_crowd(v);
	if (!a->path) {
		a->ok = true;
		return;
	}
	/* the view's model the fight's background, as fight_fn sets one */
	struct RE_instance *bg = view_inst(v);
	if (bg && bg->model) {
		bg->draw_shadow = true;
		bg->make_shadow = false;
		bg->draw_edge = false;
		glm_vec3_zero(bg->ambient);
	}
	for (int i = 0; i < RB3D_PLACES; i++)
		if (!stand_monster(v, &v->crowd[i], a, rq_glb_fight_places[i][0], rq_glb_fight_places[i][1], place_yaw[i]))
			return;
	a->ok = true;
}

bool rb3d_view_crowd(struct rb3d_view *v, const char *path, float scale, const float offset[3], bool make_shadow,
                     float shadow_bone_radius, const char *motion, const struct rb3d_play *play, char *err, size_t n)
{
	struct beside_args a = { v, path, scale > 0 ? scale : 1, { 0, 0, 0 }, make_shadow, shadow_bone_radius, motion, play,
	                         false };
	if (offset)
		glm_vec3_copy((float *)offset, a.offset);
	if (err && n)
		err[0] = 0;
	if (!rb3d_guard(crowd_fn, &a, err, n) || !a.ok) {
		drop_crowd(v);
		if (err && n && !err[0])
			snprintf(err, n, "%s: no model there, or it or its motion does not read", path);
		return false;
	}
	return true;
}

void rb3d_fight_look_default(struct rb3d_fight_look *look)
{
	memset(look, 0, sizeof *look);
	look->dir[0] = -0.7f;
	look->dir[1] = -1.3f;
	look->dir[2] = 0.8f;
	glm_vec3_one(look->sun);
	glm_vec3_broadcast(0.4f, look->ambient);
	look->fog_near = 10.f;
	look->fog_far = 50.f;
	glm_vec3_one(look->fog_color);
}

bool rb3d_fight_look_of(const struct rb3d_model *m, struct rb3d_fight_look *look)
{
	rb3d_fight_look_default(look);
	if (!m || m->kind != RB3D_BG || m->bg_filter < 0)
		return false;
	for (int k = 0; k < 3; k++)
		look->color[k] = m->bg_color[k];
	look->alpha = m->bg_color[3];
	if (m->bg_filter == 2)
		look->color_mode = RB3D_COLOR_MULTIPLY;
	else if (m->bg_filter == 1)
		look->color_mode = RB3D_COLOR_ADD;
	else if (m->bg_filter == 0 && m->bg_color[3] > 0)
		look->color_mode = RB3D_COLOR_NORMAL;
	return look->color_mode != RB3D_COLOR_NONE;
}

void rb3d_view_fight_look(struct rb3d_view *v, const struct rb3d_fight_look *look)
{
	v->has_look = look != NULL;
	if (look)
		v->look = *look;
}

void rb3d_view_set_places(struct rb3d_view *v, const bool floor[RB3D_PLACES])
{
	v->has_places = floor != NULL;
	if (floor)
		memcpy(v->place_floor, floor, sizeof v->place_floor);
}

/* The look's sun, ambient and fog on the plugin for a draw, as RQ MOD's engine sets a mod's background's
 * (the sun a directional light, the plugin marked lit); without a look, the plugin's own. */
static void apply_look(struct rb3d_view *v)
{
	struct RE_plugin *p = v->plugin;
	const struct rb3d_fight_look *l = v->has_look ? &v->look : NULL;
	struct RE_instance *sun = instance_at(v, v->light);
	if (sun && sun->type != RE_ITYPE_DIRECTIONAL_LIGHT)
		sun = NULL;
	p->rq_lit = l && l->lit;
	if (p->rq_lit) {
		if (!sun) {
			v->light = RE_create_instance(p);
			sun = p->instances[v->light];
			RE_instance_set_type(sun, RE_ITYPE_DIRECTIONAL_LIGHT);
		}
		/* ReignEngine's SetInstanceVector: the game's z turned over, made a unit */
		sun->vec[0] = l->dir[0];
		sun->vec[1] = l->dir[1];
		sun->vec[2] = -l->dir[2];
		glm_vec3_normalize(sun->vec);
		glm_vec3_copy((float *)l->sun, sun->diffuse);
		glm_vec3_copy((float *)l->ambient, p->global_ambient);
	} else {
		if (sun)
			RE_release_instance(p, v->light);
		v->light = -1;
		glm_vec3_copy(v->ambient0, p->global_ambient);
	}
	if (l && l->fog) {
		p->fog_mode = 1;
		p->fog_type = RE_FOG_LINEAR;
		p->fog_near = l->fog_near;
		p->fog_far = l->fog_far;
		glm_vec3_copy((float *)l->fog_color, p->fog_color);
	} else {
		p->fog_mode = v->fog_mode0;
		p->fog_type = v->fog_type0;
	}
}

void rb3d_view_set_room(struct rb3d_view *v, const uint8_t *cells, const float *height,
                        const struct rq_glb_marks *marks)
{
	const int NC = RQ_GLB_ROOM_CELLS * RQ_GLB_ROOM_CELLS;
	forget_room(v);
	if (!cells)
		return;
	v->room_cells = xmalloc(NC);
	memcpy(v->room_cells, cells, NC);
	v->room_height = xcalloc(NC, sizeof *v->room_height);
	if (height)
		memcpy(v->room_height, height, NC * sizeof *v->room_height);
	if (!marks)
		return;
	v->room_marks = *marks;
	v->room_marks.spots = v->room_marks.wide = NULL;
	if (marks->nspots > 0) {
		v->room_marks.spots = xmalloc(marks->nspots * sizeof *marks->spots);
		memcpy(v->room_marks.spots, marks->spots, marks->nspots * sizeof *marks->spots);
	}
	if (marks->nwide > 0) {
		v->room_marks.wide = xmalloc(marks->nwide * sizeof *marks->wide);
		memcpy(v->room_marks.wide, marks->wide, marks->nwide * sizeof *marks->wide);
	}
}

/* The floor's height under cell x, z of the room (0 off it or off the room). */
static float room_floor_at(const struct rb3d_view *v, int x, int z)
{
	const int N = RQ_GLB_ROOM_CELLS;
	if (!v->room_cells || x < 0 || x >= N || z < 0 || z >= N || v->room_cells[x + z * N] == RQ_GLB_CELL_OFF)
		return 0;
	return v->room_height[x + z * N];
}

bool rb3d_view_room_start(const struct rb3d_view *v, float out[3])
{
	const int N = RQ_GLB_ROOM_CELLS;
	const struct rq_glb_mark *s = &v->room_marks.start;
	if (!v->room_cells || !v->room_marks.has_start || s->x < 0 || s->x >= N || s->z < 0 || s->z >= N ||
	    v->room_cells[s->x + s->z * N] == RQ_GLB_CELL_OFF)
		return false;
	vec3 at = { 4.f * s->x + 2.f, room_floor_at(v, s->x, s->z), -(4.f * s->z + 2.f) };
	struct RE_instance *inst = view_inst(v);
	if (inst && inst->model) {
		if (inst->local_transform_needs_update)
			RE_instance_update_local_transform(inst);
		glm_mat4_mulv3(inst->local_transform, at, 1.0f, at);
	}
	glm_vec3_copy(at, out);
	return true;
}

bool rb3d_view_cell_at(const struct rb3d_view *v, int x, int z, float *u, float *t)
{
	struct RE_instance *inst = view_inst(v);
	if (!v->room_cells || !inst || !inst->model)
		return false;
	mat4 view, proj, mvp;
	RE_calc_view_matrix(&v->plugin->camera, NULL, view);
	glm_mat4_copy(v->plugin->proj_transform, proj);
	proj[1][1] *= -1;
	glm_mat4_mul(proj, view, mvp);
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	vec3 p = { 4.f * x + 2.f, room_floor_at(v, x, z), -(4.f * z + 2.f) };
	glm_mat4_mulv3(inst->local_transform, p, 1.0f, p);
	vec4 c = { p[0], p[1], p[2], 1 };
	glm_mat4_mulv(mvp, c, c);
	if (c[3] <= 1e-9f)
		return false;
	*u = (c[0] / c[3] + 1) / 2;
	*t = (c[1] / c[3] + 1) / 2;
	return true;
}

bool rb3d_view_pick_cell(const struct rb3d_view *v, float u, float t, int *x, int *z)
{
	const int N = RQ_GLB_ROOM_CELLS;
	struct RE_instance *inst = view_inst(v);
	if (!v->room_cells || !inst || !inst->model)
		return false;
	/* the ray through the point, as the last frame drew it (its rows from the top: overlays()), in the
	 * room's own space */
	mat4 view, proj, mvp, inv, local_inv;
	RE_calc_view_matrix(&v->plugin->camera, NULL, view);
	glm_mat4_copy(v->plugin->proj_transform, proj);
	proj[1][1] *= -1;
	glm_mat4_mul(proj, view, mvp);
	glm_mat4_inv(mvp, inv);
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	glm_mat4_inv(inst->local_transform, local_inv);
	vec4 ends[2] = { { 2 * u - 1, 2 * t - 1, -1, 1 }, { 2 * u - 1, 2 * t - 1, 1, 1 } };
	vec3 p[2];
	for (int k = 0; k < 2; k++) {
		vec4 w;
		glm_mat4_mulv(inv, ends[k], w);
		if (fabsf(w[3]) < 1e-12f)
			return false;
		vec3 world = { w[0] / w[3], w[1] / w[3], w[2] / w[3] };
		glm_mat4_mulv3(local_inv, world, 1.0f, p[k]);
	}
	float dy = p[1][1] - p[0][1];
	if (fabsf(dy) < 1e-9f)
		return false;
	/* each floor cell's square at its height: the first along the ray */
	float best = 2;
	int bx = -1, bz = -1;
	for (int i = 0; i < N * N; i++) {
		if (v->room_cells[i] == RQ_GLB_CELL_OFF)
			continue;
		float s = (v->room_height[i] - p[0][1]) / dy;
		if (s < 0 || s >= best)
			continue;
		float hx = p[0][0] + s * (p[1][0] - p[0][0]), hz = p[0][2] + s * (p[1][2] - p[0][2]);
		int cx = i % N, cz = i / N;
		if (hx >= 4.f * cx && hx < 4.f * cx + 4 && -hz >= 4.f * cz && -hz < 4.f * cz + 4) {
			best = s;
			bx = cx;
			bz = cz;
		}
	}
	if (bx < 0) {
		float s = -p[0][1] / dy;
		if (s < 0)
			return false;
		float hx = p[0][0] + s * (p[1][0] - p[0][0]), hz = p[0][2] + s * (p[1][2] - p[0][2]);
		bx = (int)floorf(hx / 4);
		bz = (int)floorf(-hz / 4);
		if (bx < 0 || bx >= N || bz < 0 || bz >= N)
			return false;
	}
	*x = bx;
	*z = bz;
	return true;
}

struct figure_args {
	struct rb3d_view *v;
	const char *path;
	float scale;
	vec3 pos;
	char facing;
	const char *motion;
	const struct rb3d_play *play;
	bool ok;
};

/* As the game stands its figure on a map: a model facing south at angle 0 (the game's models face
 * the camera of a fight, south of them), turned to its facing, receiving and casting no shadow. */
static void figure_fn(void *arg)
{
	struct figure_args *a = arg;
	struct rb3d_view *v = a->v;
	struct RE_plugin *p = v->plugin;
	drop_figure(v);
	if (!a->path) {
		a->ok = true;
		return;
	}
	int no = RE_create_instance(p);
	struct RE_instance *inst = p->instances[no];
	v->figure = no;
	RE_instance_set_type(inst, RE_ITYPE_SKINNED);
	if (!RE_instance_load(inst, a->path) || !inst->model)
		return;
	if (inst->model->nr_bones == 0) {
		RE_release_instance(p, no);
		no = RE_create_instance(p);
		inst = p->instances[no];
		v->figure = no;
		RE_instance_set_type(inst, RE_ITYPE_STATIC);
		if (!RE_instance_load(inst, a->path) || !inst->model)
			return;
	}
	inst->draw = true;
	inst->draw_shadow = false;
	inst->make_shadow = false;
	glm_vec3_copy(a->pos, inst->pos);
	inst->yaw = a->facing == 'N' ? 180.f : a->facing == 'E' ? 90.f : a->facing == 'W' ? -90.f : 0.f;
	glm_vec3_broadcast(a->scale, inst->scale);
	inst->local_transform_needs_update = true;
	rest_bones(inst);
	if (a->motion && a->motion[0] && a->play && inst->type == RE_ITYPE_SKINNED) {
		if (!RE_instance_load_motion(inst, a->motion) || !inst->motion)
			return;
		RE_motion_set_frame_range(inst->motion, (float)a->play->begin, (float)a->play->end);
		RE_motion_set_loop_frame_range(inst->motion, (float)a->play->loop_begin, (float)a->play->loop_end);
		RE_motion_set_state(inst->motion, a->play->loop ? RE_MOTION_STATE_LOOP : RE_MOTION_STATE_NOLOOP);
		RE_motion_set_frame(inst->motion, (float)a->play->start);
	}
	a->ok = true;
}

bool rb3d_view_figure(struct rb3d_view *v, const char *path, float scale, const float pos[3], char facing,
                      const char *motion, const struct rb3d_play *play, char *err, size_t n)
{
	struct figure_args a = { v, path, scale > 0 ? scale : 1, { 0, 0, 0 }, facing, motion, play, false };
	if (pos)
		glm_vec3_copy((float *)pos, a.pos);
	if (err && n)
		err[0] = 0;
	if (!rb3d_guard(figure_fn, &a, err, n) || !a.ok) {
		drop_figure(v);
		if (err && n && !err[0])
			snprintf(err, n, "%s: no model there, or it or its motion does not read", path);
		return false;
	}
	return true;
}

struct motion_args {
	struct rb3d_view *v;
	const char *name;
	bool ok;
};

static void motion_fn(void *arg)
{
	struct motion_args *a = arg;
	struct rb3d_view *v = a->v;
	struct RE_instance *inst = view_inst(v);
	if (!inst || !inst->model)
		return;
	v->has_motion_box = false;
	if (!a->name || !a->name[0]) {
		if (inst->motion)
			motion_free(inst->motion);
		inst->motion = NULL;
		rest_bones(inst);
		a->ok = true;
		return;
	}
	if (inst->type != RE_ITYPE_SKINNED)
		return;   /* a model without bones has no motion to play */
	if (!RE_instance_load_motion(inst, a->name) || !inst->motion)
		return;
	float last = inst->motion->mot->nr_frames > 0 ? (float)(inst->motion->mot->nr_frames - 1) : 0.0f;
	RE_motion_set_frame_range(inst->motion, 0, last);
	RE_motion_set_loop_frame_range(inst->motion, 0, last);
	RE_motion_set_frame(inst->motion, 0);
	RE_motion_set_state(inst->motion, RE_MOTION_STATE_LOOP);
	v->play_state = RE_MOTION_STATE_LOOP;
	v->hold = true;
	set_motion_box(v, inst, 0, (int)last);
	a->ok = true;
}

bool rb3d_view_motion(struct rb3d_view *v, const char *name, char *err, size_t n)
{
	struct motion_args a = { v, name, false };
	if (!rb3d_guard(motion_fn, &a, err, n)) {
		/* RE_instance_load_motion frees the motion before it reads the new one: what is left is
		 * the rest pose. */
		struct RE_instance *inst = view_inst(v);
		if (inst) {
			inst->motion = NULL;
			rest_bones(inst);
		}
		return false;
	}
	if (!a.ok) {
		snprintf(err, n, "%s: no motion there, or it does not read", name ? name : "");
		return false;
	}
	return true;
}

void rb3d_view_play(struct rb3d_view *v, const struct rb3d_play *p)
{
	struct RE_instance *inst = view_inst(v);
	if (!inst || !inst->motion)
		return;
	RE_motion_set_frame_range(inst->motion, (float)p->begin, (float)p->end);
	RE_motion_set_loop_frame_range(inst->motion, (float)p->loop_begin, (float)p->loop_end);
	v->play_state = p->loop ? RE_MOTION_STATE_LOOP : RE_MOTION_STATE_NOLOOP;
	RE_motion_set_state(inst->motion, v->play_state);
	RE_motion_set_frame(inst->motion, (float)p->start);
	v->hold = true;
	int first, last;
	rb3d_play_frames(p, &first, &last);
	if (p->loop && p->loop_begin < first)
		first = p->loop_begin;
	set_motion_box(v, inst, first, last);
}

int rb3d_view_mot_frames(const struct rb3d_view *v)
{
	struct RE_instance *inst = view_inst(v);
	return inst && inst->motion && inst->motion->mot ? (int)inst->motion->mot->nr_frames : 0;
}

bool rb3d_view_has_bones(const struct rb3d_view *v)
{
	struct RE_instance *inst = view_inst(v);
	return inst && inst->model && inst->model->nr_bones > 0;
}

void rb3d_view_set_frame(struct rb3d_view *v, float frame)
{
	struct RE_instance *inst = view_inst(v);
	if (!inst || !inst->motion)
		return;
	RE_motion_set_state(inst->motion, v->play_state);
	RE_motion_set_frame(inst->motion, frame);
	v->hold = true;
}

float rb3d_view_frame(const struct rb3d_view *v)
{
	return v->frame;
}

bool rb3d_view_stopped(const struct rb3d_view *v)
{
	struct RE_instance *inst = view_inst(v);
	return inst && inst->motion && inst->motion->state == RE_MOTION_STATE_STOP;
}

void rb3d_draw_default(struct rb3d_draw *d, int kind)
{
	memset(d, 0, sizeof *d);
	d->outline = true;
	d->light_map = true;
	d->shadow = true;
	d->places = true;
	d->back = RB3D_BACK_BLACK;
	d->zoom = 1;
	d->fov = 30;
	switch (kind) {
	case RB3D_CHARA: d->yaw = 0; d->pitch = -8; break;           /* from the front, as a fight sees it */
	case RB3D_MAP: d->yaw = 30; d->pitch = -50; break;           /* from above, at an angle */
	case RB3D_BG: d->yaw = 0; d->pitch = -5; d->fight_camera = true; break;   /* where a fight sees it from */
	default: d->yaw = 30; d->pitch = -20; break;
	}
}

/* The model's box in the world: its own box through its place, its angles and its scale. */
static void world_box(struct RE_instance *inst, vec3 out[2])
{
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	glm_aabb_transform(inst->model->aabb, inst->local_transform, out);
}

/* The box the orbit camera frames: a room's walk mesh when it has one, as a room's model can hold
 * a ground far wider than the room (380 units across for some), else the model's own box. */
static bool walk_box(struct rb3d_view *v, struct RE_instance *inst, vec3 out[2])
{
	if (v->nwalk <= 0)
		return false;
	vec3 box[2];
	glm_aabb_invalidate(box);
	for (int i = 0; i < v->nwalk * 2; i++) {
		glm_vec3_minv(box[0], &v->walk[(size_t)i * 3], box[0]);
		glm_vec3_maxv(box[1], &v->walk[(size_t)i * 3], box[1]);
	}
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	glm_aabb_transform(box, inst->local_transform, out);
	return true;
}

/* A moving model's box through its motion (set_motion_box), in the world. */
static bool moving_box(struct rb3d_view *v, struct RE_instance *inst, vec3 out[2])
{
	if (!v->has_motion_box || !inst->motion)
		return false;
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	glm_aabb_transform(v->motion_box, inst->local_transform, out);
	return true;
}

/* The clip planes widened so a box the frame leaves out is drawn whole: far enough for all of it,
 * near enough for what comes closer than the framed part. */
static void clip_for(const vec3 pos, vec3 box[2], float dist, float *znear, float *zfar)
{
	vec3 c;
	glm_vec3_center(box[0], box[1], c);
	float far = glm_vec3_distance((float *)pos, c) + glm_vec3_distance(box[0], box[1]) / 2;
	if (far > *zfar)
		*zfar = far;
	if (*znear > dist * 0.05f)
		*znear = dist * 0.05f;
}

/* The orbit camera around the model's box, or the game's own camera for a fight. */
static void place_camera(struct rb3d_view *v, const struct rb3d_draw *d, int w, int h)
{
	struct RE_plugin *p = v->plugin;
	if (d->fight_camera) {
		/* CBattleMode's InitCamera: (0, 0.7, -3.4) in the game's space, yaw 0, pitch -4.8, and its
		 * projection: 40 degrees across, from 0.5 to 50. */
		glm_vec3_copy((vec3){ 0.f, 0.7f, 3.4f }, p->camera.pos);
		p->camera.pitch = -4.8f;
		p->camera.yaw = 0;
		p->camera.roll = 0;
		RE_set_projection(p, (float)w, (float)h, 0.5f, 50.f, 40.f);
		return;
	}
	float at[3];
	if (d->map_camera && rb3d_view_room_start(v, at)) {
		/* The camera of a quest's map as the game sets it (CMapMode, read from its calls in RQ MOD's
		 * engine): on the party, 35 m from it (the distance it locks to on an area's first visit),
		 * 52 degrees down, facing north; its projection 60 degrees across, from 5 to 200 m. */
		const float dist = 35.f, down = 52.f;
		p->camera.pos[0] = at[0];
		p->camera.pos[1] = at[1] + dist * sinf(glm_rad(down));
		p->camera.pos[2] = at[2] + dist * cosf(glm_rad(down));
		p->camera.pitch = -down;
		p->camera.yaw = 0;
		p->camera.roll = 0;
		RE_set_projection(p, (float)w, (float)h, 5.f, 200.f, 60.f);
		return;
	}
	struct RE_instance *inst = view_inst(v), *bg = instance_at(v, v->bg);
	vec3 box[2] = { { -1, 0, -1 }, { 1, 2, 1 } };
	bool by_walk = false;
	if (inst && inst->model) {
		by_walk = walk_box(v, inst, box);
		if (!by_walk && !moving_box(v, inst, box))
			world_box(inst, box);
	}
	/* the monster beside it in the frame too: the two side by side are the point */
	struct RE_instance *beside = instance_at(v, v->beside);
	if (beside && beside->model && inst && inst->model && !by_walk) {
		vec3 other[2];
		world_box(beside, other);
		glm_aabb_merge(box, other, box);
	}
	vec3 c;
	glm_vec3_center(box[0], box[1], c);
	float r = glm_vec3_distance(box[0], box[1]) / 2;
	if (r < 0.01f)
		r = 0.01f;
	float fov = d->fov > 1 ? d->fov : 30;
	float hfov = glm_rad(fov);
	float vfov = 2 * atanf(tanf(hfov / 2) * h / w);
	float zoom = d->zoom > 0.05f ? d->zoom : 0.05f;
	float dist = r / sinf((hfov < vfov ? hfov : vfov) / 2) * 1.05f / zoom;
	vec3 euler = { glm_rad(d->pitch), glm_rad(d->yaw), 0 };
	mat4 rot;
	glm_euler_yxz(euler, rot);
	vec3 front = { 0, 0, -1 }, right = { 1, 0, 0 }, up = { 0, 1, 0 };
	glm_mat4_mulv3(rot, front, 0.0f, front);
	glm_mat4_mulv3(rot, right, 0.0f, right);
	glm_mat4_mulv3(rot, up, 0.0f, up);
	glm_vec3_muladds(right, d->pan_x * r, c);
	glm_vec3_muladds(up, d->pan_y * r, c);
	p->camera.pitch = d->pitch;
	p->camera.yaw = d->yaw;
	p->camera.roll = 0;
	vec3 back;
	glm_vec3_scale(front, -dist, back);
	glm_vec3_add(c, back, p->camera.pos);
	float zfar = dist + 1.2f * r;
	float znear = dist - 1.2f * r;
	if (by_walk) {
		vec3 whole[2];
		world_box(inst, whole);
		clip_for(p->camera.pos, whole, dist, &znear, &zfar);
	}
	if (bg && bg->model) {
		vec3 bbox[2];
		world_box(bg, bbox);
		clip_for(p->camera.pos, bbox, dist, &znear, &zfar);
	}
	if (znear < zfar * 0.0005f)
		znear = zfar * 0.0005f;
	RE_set_projection(p, (float)w, (float)h, znear, zfar, fov);
}

static void make_texture(GLuint *t, int w, int h)
{
	if (!*t)
		glGenTextures(1, t);
	glBindTexture(GL_TEXTURE_2D, *t);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
}

static bool bind_own_fbo(GLuint tex, int w, int h)
{
	glBindFramebuffer(GL_FRAMEBUFFER, own.fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		return false;
	glViewport(0, 0, w, h);
	return true;
}

/* The see-through picture into tex_matte, from black (the frame over black) and tex_white. */
static void matte(struct rb3d_view *v, GLuint black, int w, int h)
{
	if (!bind_own_fbo(v->tex_matte, w, h))
		ERROR("Incomplete framebuffer");
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glUseProgram(own.matte);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, v->tex_white);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, black);
	glBindVertexArray(own.vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glUseProgram(0);
}

static void place_point(mat4 m, const float *in, float *out)
{
	vec3 p;
	glm_mat4_mulv3(m, (float *)in, 1.0f, p);
	memcpy(out, p, sizeof p);
}

/* What the overlays draw: points (3 floats each, in the world) in parts, each lines or triangles of
 * one colour, drawn in their order. */
#define OV_PARTS 16
struct ov {
	float *pts;
	int n, cap;
	struct { GLenum mode; int first; float c[4]; } part[OV_PARTS];
	int nparts;
};

static void ov_point(struct ov *o, float x, float y, float z)
{
	if (o->n == o->cap) {
		o->cap = o->cap ? o->cap * 2 : 4096;
		o->pts = xrealloc(o->pts, (size_t)o->cap * 3 * sizeof(float));
	}
	float *p = &o->pts[(size_t)o->n * 3];
	p[0] = x;
	p[1] = y;
	p[2] = z;
	o->n++;
}

/* What is added from here to the next part is drawn as mode (GL_LINES, GL_TRIANGLES) in r, g, b, a. */
static void ov_part(struct ov *o, GLenum mode, float r, float g, float b, float a)
{
	if (o->nparts == OV_PARTS)
		return;
	o->part[o->nparts].mode = mode;
	o->part[o->nparts].first = o->n;
	o->part[o->nparts].c[0] = r;
	o->part[o->nparts].c[1] = g;
	o->part[o->nparts].c[2] = b;
	o->part[o->nparts].c[3] = a;
	o->nparts++;
}

/* A flat quad on the floor, x0..x1 and z0..z1 at height y (two triangles). */
static void ov_quad(struct ov *o, float x0, float z0, float x1, float z1, float y)
{
	ov_point(o, x0, y, z0);
	ov_point(o, x1, y, z0);
	ov_point(o, x1, y, z1);
	ov_point(o, x0, y, z0);
	ov_point(o, x1, y, z1);
	ov_point(o, x0, y, z1);
}

/* A stroke from (x0, z0) to (x1, z1) on the floor at height y, w wide (two triangles), its ends
 * reaching w / 2 past its points so that strokes meet. */
static void ov_stroke(struct ov *o, float x0, float z0, float x1, float z1, float y, float w)
{
	float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
	if (len < 1e-6f)
		return;
	dx /= len;
	dz /= len;
	float h = w / 2, px = -dz * h, pz = dx * h;
	float ax = x0 - dx * h, az = z0 - dz * h, bx = x1 + dx * h, bz = z1 + dz * h;
	ov_point(o, ax + px, y, az + pz);
	ov_point(o, bx + px, y, bz + pz);
	ov_point(o, bx - px, y, bz - pz);
	ov_point(o, ax + px, y, az + pz);
	ov_point(o, bx - px, y, bz - pz);
	ov_point(o, ax - px, y, az - pz);
}

/* The strokes of the letters the markers use, in a box of 1 by 1, y up (north): each a list of
 * segments x0 y0 x1 y1, then its width. Digits as seven segments. */
static const struct glyph {
	char c;
	float w;
	int n;
	float seg[5][4];
} glyphs[] = {
	{ '0', 0.6f, 4, { { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0 } } },
	{ '1', 0.6f, 1, { { 1, 0, 1, 1 } } },
	{ '2', 0.6f, 5, { { 0, 1, 1, 1 }, { 1, 1, 1, 0.5f }, { 1, 0.5f, 0, 0.5f }, { 0, 0.5f, 0, 0 }, { 0, 0, 1, 0 } } },
	{ '3', 0.6f, 4, { { 0, 1, 1, 1 }, { 1, 1, 1, 0 }, { 1, 0, 0, 0 }, { 0.15f, 0.5f, 1, 0.5f } } },
	{ '4', 0.6f, 3, { { 0, 1, 0, 0.5f }, { 0, 0.5f, 1, 0.5f }, { 1, 1, 1, 0 } } },
	{ '5', 0.6f, 5, { { 1, 1, 0, 1 }, { 0, 1, 0, 0.5f }, { 0, 0.5f, 1, 0.5f }, { 1, 0.5f, 1, 0 }, { 1, 0, 0, 0 } } },
	{ '6', 0.6f, 5, { { 1, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 1, 0, 1, 0.5f }, { 1, 0.5f, 0, 0.5f } } },
	{ '7', 0.6f, 2, { { 0, 1, 1, 1 }, { 1, 1, 1, 0 } } },
	{ '8', 0.6f, 5, { { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 0.5f, 1, 0.5f } } },
	{ '9', 0.6f, 5, { { 0, 0, 1, 0 }, { 1, 0, 1, 1 }, { 1, 1, 0, 1 }, { 0, 1, 0, 0.5f }, { 0, 0.5f, 1, 0.5f } } },
	{ 'N', 0.75f, 3, { { 0, 0, 0, 1 }, { 0, 1, 1, 0 }, { 1, 0, 1, 1 } } },
	{ 'S', 0.65f, 5, { { 1, 1, 0, 1 }, { 0, 1, 0, 0.5f }, { 0, 0.5f, 1, 0.5f }, { 1, 0.5f, 1, 0 }, { 1, 0, 0, 0 } } },
	{ 'E', 0.6f, 4, { { 1, 1, 0, 1 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0.5f, 0.75f, 0.5f } } },
	{ 'W', 0.95f, 4, { { 0, 1, 0.22f, 0 }, { 0.22f, 0, 0.5f, 0.6f }, { 0.5f, 0.6f, 0.78f, 0 }, { 0.78f, 0, 1, 1 } } },
};

static const struct glyph *glyph_of(char c)
{
	for (size_t i = 0; i < sizeof glyphs / sizeof glyphs[0]; i++)
		if (glyphs[i].c == c)
			return &glyphs[i];
	return NULL;
}

/* text flat on the floor, h tall, centred on (x, z) at height y, north up. */
static void ov_text(struct ov *o, const char *text, float x, float z, float y, float h)
{
	const float gap = 0.3f * h, w = 0.16f * h;
	float total = 0;
	for (const char *c = text; *c; c++) {
		const struct glyph *g = glyph_of(*c);
		total += (g ? g->w : 0.6f) * h + (c[1] ? gap : 0);
	}
	float left = x - total / 2;
	for (const char *c = text; *c; c++) {
		const struct glyph *g = glyph_of(*c);
		float gw = (g ? g->w : 0.6f) * h;
		for (int k = 0; g && k < g->n; k++) {
			const float *sg = g->seg[k];
			ov_stroke(o, left + sg[0] * gw, z + h / 2 - sg[1] * h, left + sg[2] * gw, z + h / 2 - sg[3] * h, y, w);
		}
		left += gw + gap;
	}
}

/* A cell's outline, inset by in, w wide. */
static void ov_cell_box(struct ov *o, int cx, int cz, float y, float in, float w)
{
	float x0 = 4.f * cx + in, x1 = 4.f * cx + 4 - in, z0 = -(4.f * cz + in), z1 = -(4.f * cz + 4 - in);
	ov_stroke(o, x0, z0, x1, z0, y, w);
	ov_stroke(o, x1, z0, x1, z1, y, w);
	ov_stroke(o, x1, z1, x0, z1, y, w);
	ov_stroke(o, x0, z1, x0, z0, y, w);
}

/* The room's cells: a quad on each floor cell at its height, inset so the grid shows between them;
 * green where the start reaches, orange where it does not. */
static void room_cells(struct rb3d_view *v, struct ov *o)
{
	const int N = RQ_GLB_ROOM_CELLS;
	for (int pass = 0; pass < 2; pass++) {
		int want = pass ? RQ_GLB_CELL_FLOOR : RQ_GLB_CELL_REACHED;
		if (pass)
			ov_part(o, GL_TRIANGLES, 1.0f, 0.45f, 0.15f, 0.5f);
		else
			ov_part(o, GL_TRIANGLES, 0.3f, 0.9f, 0.4f, 0.3f);
		for (int i = 0; i < N * N; i++) {
			if (v->room_cells[i] != want)
				continue;
			int cx = i % N, cz = i / N;
			float y = v->room_height[i] + 0.08f;
			ov_quad(o, 4.f * cx + 0.3f, -(4.f * cz + 0.3f), 4.f * cx + 3.7f, -(4.f * cz + 3.7f), y);
		}
	}
}

/* The room's markers on their cells: the start's arrow toward its facing in white, each exit's letter
 * in cyan with a dot on the cell the party arrives on, the spots' numbers (from 1, in their order) in
 * yellow, the wide spots' rings and numbers in pink. */
static void room_marks(struct rb3d_view *v, struct ov *o)
{
	const struct rq_glb_marks *m = &v->room_marks;
	const float lift = 0.15f;
	if (m->has_start) {
		ov_part(o, GL_TRIANGLES, 1.0f, 1.0f, 1.0f, 1.0f);
		int x = m->start.x, z = m->start.z;
		float y = room_floor_at(v, x, z) + lift, cx = 4.f * x + 2, cz = -(4.f * z + 2);
		/* forward and right in the file's x and z: north is -z */
		float fx = m->facing == 'E' ? 1.f : m->facing == 'W' ? -1.f : 0.f;
		float fz = m->facing == 'N' ? -1.f : m->facing == 'S' ? 1.f : 0.f;
		float rx = -fz, rz = fx;
		ov_stroke(o, cx - fx * 1.4f, cz - fz * 1.4f, cx + fx * 1.4f, cz + fz * 1.4f, y, 0.4f);
		ov_stroke(o, cx + fx * 1.4f, cz + fz * 1.4f, cx + fx * 0.3f + rx * 1.0f, cz + fz * 0.3f + rz * 1.0f, y, 0.4f);
		ov_stroke(o, cx + fx * 1.4f, cz + fz * 1.4f, cx + fx * 0.3f - rx * 1.0f, cz + fz * 0.3f - rz * 1.0f, y, 0.4f);
		ov_cell_box(o, x, z, y, 0.15f, 0.2f);
	}
	static const char sides[4] = { 'N', 'S', 'E', 'W' };
	static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };   /* toward the room, as the check's */
	ov_part(o, GL_TRIANGLES, 0.35f, 0.85f, 1.0f, 1.0f);
	for (int s = 0; s < 4; s++) {
		if (!m->has_exit[s])
			continue;
		int x = m->exits[s].x, z = m->exits[s].z;
		float y = room_floor_at(v, x, z) + lift;
		char t[2] = { sides[s], 0 };
		ov_text(o, t, 4.f * x + 2, -(4.f * z + 2), y, 2.4f);
		ov_cell_box(o, x, z, y, 0.15f, 0.2f);
		int ax = x + dx[s], az = z + dz[s];
		float ay = room_floor_at(v, ax, az) + lift;
		ov_quad(o, 4.f * ax + 1.6f, -(4.f * az + 1.6f), 4.f * ax + 2.4f, -(4.f * az + 2.4f), ay);
	}
	char num[16];
	ov_part(o, GL_TRIANGLES, 1.0f, 0.85f, 0.25f, 1.0f);
	for (int i = 0; i < m->nspots; i++) {
		int x = m->spots[i].x, z = m->spots[i].z;
		snprintf(num, sizeof num, "%d", i + 1);
		ov_text(o, num, 4.f * x + 2, -(4.f * z + 2), room_floor_at(v, x, z) + lift, 2.0f);
	}
	ov_part(o, GL_TRIANGLES, 1.0f, 0.45f, 0.95f, 1.0f);
	for (int i = 0; i < m->nwide; i++) {
		int x = m->wide[i].x, z = m->wide[i].z;
		float y = room_floor_at(v, x, z) + lift, cx = 4.f * x + 2, cz = -(4.f * z + 2);
		for (int k = 0; k < 8; k++) {
			float a0 = (float)k * 3.14159265f / 4, a1 = (float)(k + 1) * 3.14159265f / 4;
			ov_stroke(o, cx + 1.8f * cosf(a0), cz + 1.8f * sinf(a0), cx + 1.8f * cosf(a1), cz + 1.8f * sinf(a1), y, 0.22f);
		}
		snprintf(num, sizeof num, "%d", i + 1);
		ov_text(o, num, cx, cz, y, 1.6f);
	}
}

/* The room's cells, the walk mesh and the skeleton as lines, and the room's markers, over the
 * picture tex in the frame's camera. */
/* A ring on each of the fight's five places at 0 m, in the world: green with a floor under it, red
 * without (rb3d_view_set_places). */
static void place_rings(struct rb3d_view *v, struct ov *o)
{
	const int SEG = 32;
	const float R = 0.4f, W = 0.06f, Y = 0.02f;
	for (int pass = 0; pass < 2; pass++) {
		bool any = false;
		for (int i = 0; i < RB3D_PLACES; i++)
			any = any || v->place_floor[i] == (pass == 0);
		if (!any)
			continue;
		if (pass == 0)
			ov_part(o, GL_TRIANGLES, 0.35f, 0.95f, 0.45f, 0.9f);
		else
			ov_part(o, GL_TRIANGLES, 1.0f, 0.3f, 0.25f, 0.95f);
		for (int i = 0; i < RB3D_PLACES; i++) {
			if (v->place_floor[i] != (pass == 0))
				continue;
			float cx = rq_glb_fight_places[i][0], cz = rq_glb_fight_places[i][1];
			for (int k = 0; k < SEG; k++) {
				float a0 = 6.2831853f * k / SEG, a1 = 6.2831853f * (k + 1) / SEG;
				ov_stroke(o, cx + R * cosf(a0), cz + R * sinf(a0), cx + R * cosf(a1), cz + R * sinf(a1), Y, W);
			}
		}
	}
}

/* The look's colour over the frame in tex, as the game lays its background row's sprite over the 3D
 * view: multiplied, added, or at its alpha; the frame's alpha kept. */
static void color_layer(struct rb3d_view *v, GLuint tex, int w, int h)
{
	const struct rb3d_fight_look *l = &v->look;
	if (!v->has_look || l->color_mode == RB3D_COLOR_NONE || !own.ok || !tex)
		return;
	if (!bind_own_fbo(tex, w, h))
		ERROR("Incomplete framebuffer");
	static const float quad[] = { -1, -1, 0, 1, -1, 0, -1, 1, 0, 1, 1, 0 };
	float a = 1;
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	switch (l->color_mode) {
	case RB3D_COLOR_MULTIPLY:
		glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
		break;
	case RB3D_COLOR_ADD:
		glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
		break;
	default:
		a = l->alpha / 255.f;
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
		break;
	}
	mat4 id;
	glm_mat4_identity(id);
	glUseProgram(own.line);
	glUniformMatrix4fv(own.line_mvp, 1, GL_FALSE, id[0]);
	glUniform4f(own.line_color, l->color[0] / 255.f, l->color[1] / 255.f, l->color[2] / 255.f, a);
	glBindVertexArray(own.line_vao);
	glBindBuffer(GL_ARRAY_BUFFER, own.line_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindVertexArray(0);
	glUseProgram(0);
}

static void overlays(struct rb3d_view *v, const struct rb3d_draw *d, GLuint tex, int w, int h)
{
	struct RE_instance *inst = view_inst(v);
	if (!own.ok || !inst || !inst->model)
		return;
	bool skel = d->skeleton && v->heads && inst->model->nr_bones > 0;
	bool walk = d->walk && v->nwalk > 0;
	bool cells = d->cells && v->room_cells;
	bool marks = d->marks && v->room_cells;
	bool places = d->places && v->has_places;
	if (!skel && !walk && !cells && !marks && !places)
		return;
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	struct ov o = { 0 };
	if (cells)
		room_cells(v, &o);
	if (walk) {
		ov_part(&o, GL_LINES, 0.35f, 0.85f, 1.0f, 0.75f);
		for (int i = 0; i < v->nwalk; i++)
			for (int e = 0; e < 2; e++)
				ov_point(&o, v->walk[(size_t)i * 6 + e * 3], v->walk[(size_t)i * 6 + e * 3 + 1],
				         v->walk[(size_t)i * 6 + e * 3 + 2]);
	}
	if (skel) {
		/* Each bone's head now: its skin matrix (row-major, from the frame or the rest pose's
		 * identity) applied to its head in the rest pose. */
		int nb = inst->model->nr_bones;
		float *now = xmalloc((size_t)nb * 3 * sizeof(float));
		for (int i = 0; i < nb; i++) {
			float h3[3];
			const float *rest = &v->heads[i * 3];
			const float (*bt)[4] = (const float (*)[4])inst->bone_transforms[i];
			for (int r = 0; r < 3; r++)
				h3[r] = bt[r][0] * rest[0] + bt[r][1] * rest[1] + bt[r][2] * rest[2] + bt[r][3];
			memcpy(&now[i * 3], h3, sizeof h3);
		}
		ov_part(&o, GL_LINES, 1.0f, 0.82f, 0.25f, 1.0f);
		for (int i = 0; i < nb; i++) {
			int parent = inst->model->bones[i].parent;
			if (parent < 0)
				continue;
			ov_point(&o, now[parent * 3], now[parent * 3 + 1], now[parent * 3 + 2]);
			ov_point(&o, now[i * 3], now[i * 3 + 1], now[i * 3 + 2]);
		}
		free(now);
	}
	if (marks)
		room_marks(v, &o);
	/* every point is in the model's space: through its place, angles and scale into the world */
	for (int i = 0; i < o.n; i++)
		place_point(inst->local_transform, &o.pts[(size_t)i * 3], &o.pts[(size_t)i * 3]);
	if (places)
		place_rings(v, &o);   /* in the world */
	mat4 view, proj, mvp;
	RE_calc_view_matrix(&v->plugin->camera, NULL, view);
	glm_mat4_copy(v->plugin->proj_transform, proj);
	proj[1][1] *= -1;   /* the picture's rows run from the top, as the renderer draws them */
	glm_mat4_mul(proj, view, mvp);
	if (!bind_own_fbo(tex, w, h))
		ERROR("Incomplete framebuffer");
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(own.line);
	glUniformMatrix4fv(own.line_mvp, 1, GL_FALSE, mvp[0]);
	glBindVertexArray(own.line_vao);
	glBindBuffer(GL_ARRAY_BUFFER, own.line_vbo);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)(o.n ? o.n : 1) * 3 * sizeof(float)), o.pts, GL_STREAM_DRAW);
	for (int k = 0; k < o.nparts; k++) {
		int first = o.part[k].first, end = k + 1 < o.nparts ? o.part[k + 1].first : o.n;
		if (end <= first)
			continue;
		glUniform4f(own.line_color, o.part[k].c[0], o.part[k].c[1], o.part[k].c[2], o.part[k].c[3]);
		glDrawArrays(o.part[k].mode, first, end - first);
	}
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	glBindVertexArray(0);
	glUseProgram(0);
	free(o.pts);
}

/* A boned model in its rest pose casts its shadow from the sphere the engine works out while a
 * motion plays (its bones' box, at its scale, and the bone radius). */
static void rest_sphere(struct rb3d_view *v, struct RE_instance *inst)
{
	if (!inst || !inst->model || inst->motion || inst->type != RE_ITYPE_SKINNED || !v->heads)
		return;
	vec3 aabb[2];
	glm_aabb_invalidate(aabb);
	for (int i = 0; i < inst->model->nr_bones; i++) {
		glm_vec3_minv(aabb[0], &v->heads[i * 3], aabb[0]);
		glm_vec3_maxv(aabb[1], &v->heads[i * 3], aabb[1]);
	}
	vec3 center;
	glm_aabb_center(aabb, center);
	if (inst->local_transform_needs_update)
		RE_instance_update_local_transform(inst);
	glm_mat4_mulv3(inst->local_transform, center, 1.0f, inst->bounding_sphere);
	inst->bounding_sphere[3] = glm_aabb_radius(aabb) * inst->scale[0] + inst->shadow_volume_bone_radius;
}

struct draw_args {
	struct rb3d_view *v;
	uint64_t ms;
	const struct rb3d_draw *d;
};

static void draw_fn(void *arg)
{
	struct draw_args *a = arg;
	struct rb3d_view *v = a->v;
	const struct rb3d_draw *d = a->d;
	struct RE_plugin *p = v->plugin;
	struct sact_sprite *sp = &sprites[v->sprite];
	int w = sp->texture.w, h = sp->texture.h;
	p->draw_options[RE_DRAW_OPTION_EDGE] = d->outline ? 1 : 0;
	p->light_map_mode = d->light_map ? 1 : 0;
	p->shadow_mode = d->shadow && (v->bg >= 0 || has_crowd(v)) ? 2 : 0;
	apply_look(v);

	/* The clock moves the motion by the time since the last draw, as the engine's RE_update_model
	 * does; a draw whose clock stands still shows the frame as it is. */
	uint32_t now = (uint32_t)a->ms;
	int delta = !v->clock_set || v->hold || now < v->last_ms ? 0 : (int)(now - v->last_ms);
	struct RE_instance *inst = view_inst(v);
	struct motion *m = inst ? inst->motion : NULL;
	int saved = -1;
	float saved_end = 0;
	if (m && !delta && m->state != RE_MOTION_STATE_STOP) {
		/* Held for this update: once, with its end past the frame, so the engine's update neither
		 * wraps the frame round the loop nor stops it at the end (a loop may run past it). */
		saved = m->state;
		saved_end = m->frame_end;
		m->state = RE_MOTION_STATE_NOLOOP;
		if (m->frame_end < m->current_frame)
			m->frame_end = m->current_frame;
	}
	view_ticks = now;
	p->renderer->last_frame_timestamp = now - (uint32_t)delta;
	RE_update_model(p);
	if (m && saved >= 0) {
		m->state = saved;
		m->frame_end = saved_end;
	}
	v->hold = false;
	v->clock_set = true;
	v->last_ms = now;
	v->frame = m ? m->current_frame : 0;
	if (v->bg >= 0)
		rest_sphere(v, inst);

	place_camera(v, d, w, h);
	GLuint black = sp->texture.handle;
	if (d->back == RB3D_BACK_ALPHA && own.ok) {
		if (v->tw != w || v->th != h) {
			make_texture(&v->tex_white, w, h);
			make_texture(&v->tex_matte, w, h);
			v->tw = w;
			v->th = h;
		}
		sp->texture.handle = v->tex_white;
		white_back = true;
		RE_render(sp);
		white_back = false;
		sp->texture.handle = black;
		RE_render(sp);
		matte(v, black, w, h);
		v->shown = v->tex_matte;
	} else {
		white_back = d->back == RB3D_BACK_WHITE;
		RE_render(sp);
		white_back = false;
		v->shown = black;
	}
	color_layer(v, v->shown, w, h);
	overlays(v, d, v->shown, w, h);
}

bool rb3d_view_draw(struct rb3d_view *v, uint64_t ms, const struct rb3d_draw *d, char *err, size_t n)
{
	GLint fb = 0, vp[4], vao = 0, prog = 0, tex = 0, active = 0, buf = 0;
	GLboolean blend = glIsEnabled(GL_BLEND), scissor = glIsEnabled(GL_SCISSOR_TEST);
	GLboolean depth_mask = GL_TRUE;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
	glGetIntegerv(GL_VIEWPORT, vp);
	glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
	glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf);
	glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
	glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
	glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask);
	glActiveTexture(GL_TEXTURE0);
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
	glDisable(GL_SCISSOR_TEST);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	/* A background picture makes the renderer call the shim between its clear and the models (see
	 * gfx_copy_stretch_blend_amap_alpha); it is taken away after the draw whatever happens, so the
	 * plugin never frees it. */
	struct RE_back_cg *bcg = &v->plugin->back_cg[0];
	struct sact_sprite *sp = &sprites[v->sprite];
	GLuint black = sp->texture.handle;
	bool white = d->back == RB3D_BACK_WHITE || (d->back == RB3D_BACK_ALPHA && own.ok);
	if (white) {
		bcg->show = true;
		bcg->texture.handle = 1;
		bcg->texture.w = bcg->texture.h = 1;
	}
	struct draw_args a = { v, ms, d };
	bool ok = rb3d_guard(draw_fn, &a, err, n);
	white_back = false;
	bcg->show = false;
	bcg->texture.handle = 0;
	bcg->texture.w = bcg->texture.h = 0;
	sp->texture.handle = black;

	glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
	glViewport(vp[0], vp[1], vp[2], vp[3]);
	glBindVertexArray((GLuint)vao);
	glBindBuffer(GL_ARRAY_BUFFER, (GLuint)buf);
	glUseProgram((GLuint)prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
	glActiveTexture((GLenum)active);
	glDepthMask(depth_mask);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glFrontFace(GL_CCW);
	glClearColor(0.f, 0.f, 0.f, 1.f);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	if (blend)
		glEnable(GL_BLEND);
	else
		glDisable(GL_BLEND);
	if (scissor)
		glEnable(GL_SCISSOR_TEST);
	if (!ok) {
		drop_crowd(v);
		drop_background(v);
		drop_model(v);
		v->shown = 0;
	}
	return ok;
}

unsigned rb3d_view_texture(const struct rb3d_view *v, int *w, int *h)
{
	const struct texture *t = &sprites[v->sprite].texture;
	if (w)
		*w = t->w;
	if (h)
		*h = t->h;
	return v->shown ? v->shown : t->handle;
}

uint8_t *rb3d_view_rgba(struct rb3d_view *v, int *w, int *h)
{
	const struct texture *t = &sprites[v->sprite].texture;
	int tw = t->w, th = t->h;
	GLuint tex = v->shown ? v->shown : t->handle;
	if (!own.ok || !tex || tw < 1 || th < 1)
		return NULL;
	GLint fb = 0, vp[4];
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb);
	glGetIntegerv(GL_VIEWPORT, vp);
	uint8_t *px = NULL;
	if (bind_own_fbo(tex, tw, th)) {
		px = xmalloc((size_t)tw * th * 4);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glReadPixels(0, 0, tw, th, GL_RGBA, GL_UNSIGNED_BYTE, px);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
	glViewport(vp[0], vp[1], vp[2], vp[3]);
	if (px) {
		*w = tw;
		*h = th;
	}
	return px;
}

void rb3d_view_info(const struct rb3d_view *v, struct rb3d_info *out)
{
	*out = v->info;
}

/* ---- an effect file of a mod's own (rq.battle.effect), played as RQ MOD plays one ---- */

/* The key the plugin's effect cache keeps it under, as RQ MOD keeps a mod's (Data\Effect\*f<n>\...). */
#define FX_KEY "Data\\Effect\\*rb\\effect"

struct fx_copy {
	struct hash_table *ht;
	const char *skip;
};

static void fx_copy_slot(struct ht_slot *slot, void *data)
{
	struct fx_copy *c = data;
	if (strcmp(slot->key, c->skip))
		ht_put(c->ht, slot->key, slot->value);
}

/* The effect's instance and what the cache built for it (its pictures and models), as RQ MOD drops a
 * mod's effect from a plugin. */
static void forget_fx(struct rb3d_view *v)
{
	drop_fx(v);
	struct RE_plugin *p = v->plugin;
	struct pae *pae = p && p->effect_cache ? ht_get(p->effect_cache, FX_KEY, NULL) : NULL;
	if (!pae)
		return;
	struct fx_copy c = { ht_create(32), FX_KEY };
	ht_foreach(p->effect_cache, fx_copy_slot, &c);
	ht_free(p->effect_cache);
	p->effect_cache = c.ht;
	pae_free(pae);
}

struct fx_args {
	struct rb3d_view *v;
	const struct rq_effect *e;
	const char *bone;
	const float *at;
	char *why;
	size_t n;
	bool ok;
};

static void fx_fn(void *arg)
{
	struct fx_args *a = arg;
	struct rb3d_view *v = a->v;
	struct RE_plugin *p = v->plugin;
	forget_fx(v);
	struct pae *pae = rq_effect_pae(a->e, p->aar, FX_KEY, a->why, a->n);
	if (!pae)
		return;
	ht_put(p->effect_cache, FX_KEY, pae);
	int index = RE_create_instance(p);
	struct RE_instance *inst = instance_at(v, index);
	if (!inst || !RE_instance_set_type(inst, RE_ITYPE_PARTICLE_EFFECT) || !RE_instance_load(inst, FX_KEY) ||
	    !inst->effect || !inst->motion) {
		if (inst)
			RE_release_instance(p, index);
		snprintf(a->why, a->n, "the engine made no instance of it");
		return;
	}
	/* on the model, or at the point (its target itself), as RQ MOD's effect_play */
	struct RE_instance *t = a->at ? NULL : view_inst(v);
	inst->target[0] = t ? v->inst : index;
	if (t) {
		glm_vec3_copy(t->pos, inst->pos);
	} else {
		inst->pos[0] = a->at ? a->at[0] : 0.f;
		inst->pos[1] = a->at ? a->at[1] : 0.f;
		inst->pos[2] = a->at ? -a->at[2] : 0.f;
	}
	inst->local_transform_needs_update = true;
	if (a->bone && a->bone[0])
		inst->effect->rq_bone = utf2sjis(a->bone, 0);
	inst->motion->current_frame = inst->motion->frame_begin;
	inst->motion->state = RE_MOTION_STATE_NOLOOP;
	v->fx = index;
	a->ok = true;
}

bool rb3d_view_effect(struct rb3d_view *v, const struct rq_effect *e, const char *bone, const float at[3], char *err,
                      size_t n)
{
	char why[600] = "";
	struct fx_args a = { v, e, bone, at, why, sizeof why, false };
	if (!rb3d_guard(fx_fn, &a, err, n))
		return false;
	if (!a.ok) {
		snprintf(err, n, "%s", why[0] ? why : "it could not be built");
		return false;
	}
	return true;
}

void rb3d_view_effect_drop(struct rb3d_view *v)
{
	if (v)
		forget_fx(v);
}

static struct RE_instance *fx_inst(const struct rb3d_view *v)
{
	struct RE_instance *inst = instance_at(v, v->fx);
	return inst && inst->type == RE_ITYPE_PARTICLE_EFFECT && inst->motion ? inst : NULL;
}

bool rb3d_view_effect_range(const struct rb3d_view *v, int *first, int *last)
{
	struct RE_instance *inst = fx_inst(v);
	if (!inst)
		return false;
	*first = (int)inst->motion->frame_begin;
	*last = (int)inst->motion->frame_end;
	return true;
}

float rb3d_view_effect_frame(const struct rb3d_view *v)
{
	struct RE_instance *inst = fx_inst(v);
	if (!inst || inst->motion->state == RE_MOTION_STATE_STOP)
		return -1.f;
	return inst->motion->current_frame;
}

void rb3d_view_effect_seek(struct rb3d_view *v, float frame)
{
	struct RE_instance *inst = fx_inst(v);
	if (!inst)
		return;
	struct motion *m = inst->motion;
	if (frame < m->frame_begin)
		frame = m->frame_begin;
	if (frame > m->frame_end)
		frame = m->frame_end;
	m->current_frame = frame;
	m->state = RE_MOTION_STATE_NOLOOP;
	v->hold = true;
}

int rb3d_view_bones(const struct rb3d_view *v, char ***out)
{
	*out = NULL;
	struct RE_instance *inst = view_inst(v);
	if (!inst || !inst->model || inst->model->nr_bones <= 0)
		return 0;
	int nb = inst->model->nr_bones;
	char **names = xcalloc(nb, sizeof *names);
	for (int i = 0; i < nb; i++) {
		const char *s = inst->model->bones[i].name;
		names[i] = s && s[0] ? sjis2utf(s, 0) : xstrdup("");
	}
	*out = names;
	return nb;
}

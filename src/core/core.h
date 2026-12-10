/* Rance Browser's readers (the rance_core library): a System 4 game's folder and its files, read-only.
 *
 * A game's profile, the game folder found from its ini as the engine finds it, the CGs, the Flash
 * files, the music, the sounds, the textures and other pictures, RQ MOD's names (rq.ids) for Rance
 * Quest Magnum, GL textures and thumbnails of the pictures, a player for the music and sounds, a
 * mixer that plays several sounds at once, and a Flash player that plays a Flash file as RQ MOD's
 * engine does, with the checker of the engine's rules (swf_check.h). They read with libsys4 and
 * xsystem4's own readers, so a picture or a loop point reads as the game reads it. Rance Browser is
 * one program over them; another (a scene editor) can link them too, as the dependency
 * rance_core_dep of this project. The thumbnails and the drawing helpers take Dear ImGui (cimgui)
 * and OpenGL 3, as the program's window does. */
#ifndef RANCE_CORE_H
#define RANCE_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CIMGUI_DEFINE_ENUMS_AND_STRUCTS
#define CIMGUI_USE_SDL2
#define CIMGUI_USE_OPENGL3
#ifndef CIMGUI_NO_EXPORT
#define CIMGUI_NO_EXPORT
#endif
#include <SDL.h>
#include "cimgui.h"
#include "cimgui_impl.h"

struct afa_archive;
struct aar_archive;
struct alk_archive;
struct archive;
struct cg;

typedef ImVec2_c V2;
static inline ImVec2_c v2(float x, float y) { ImVec2_c r = { x, y }; return r; }
static inline ImVec4_c v4(float x, float y, float z, float w) { ImVec4_c r = { x, y, z, w }; return r; }

/* ---- what the program gives the readers (core.c) ---- */

struct core_host {
	float scale;                       /* the display's scale: 1 at 100 %, 1.5 at 150 % */
	void (*status)(const char *text);  /* where a reader's message goes (a status line), or NULL */
};
extern struct core_host CORE;

void core_status(const char *fmt, ...);   /* a message to CORE.status */

/* ---- the window's frames (frame.c) ---- */

/* Which GPU draws the window and which shows it. Windows draws an OpenGL program on its main
 * display's GPU, so on a monitor another GPU drives every frame is copied from one to the other. */
struct frame_gpu {
	char drawn_by[128];   /* the GPU that draws (GL_RENDERER) */
	char shown_by[128];   /* the GPU of the monitor the window is mostly on */
	char main_gpu[128];   /* the GPU of Windows' main display */
	int display;          /* SDL's index of that monitor, -1 before the first look */
	int refresh;          /* its refresh rate, 0 when unknown */
	bool on_main;         /* that monitor is Windows' main display */
	bool copied;          /* drawn by one GPU and shown by another */
};
void frame_look(SDL_Window *win);            /* once the GL context is made, and again when the window moves */
const struct frame_gpu *frame_gpu(void);
/* When the frames are copied between GPUs: a few words for a status line and a tooltip that says
 * why, with what to do about it. False (both empty) when they are not. */
bool frame_copied(char *line, size_t ln, char *tip, size_t tn);
/* After the swap: the rest of the frame waited, so a window draws 60 frames a second at most (its
 * monitor's refresh rate when lower), with VSync held or not. */
void frame_pace(void);
/* The frame's first event, as SDL_PollEvent. With may_wait (nothing moves on its own) and no event,
 * no mouse button down and no event for 0.6 s, it waits for the next event up to half a second (a
 * fifth while a text field takes the keys), so a still window draws two frames a second. */
int frame_event(SDL_Event *ev, bool may_wait);

/* ---- a game's profile (games.c, from games/<code>.tsv) ---- */

struct profile {
	const char *code;   /* the .ain's name without .ain: "RanceQuest", "Rance6" */
	char *title;        /* "Rance Quest Magnum" */
	bool tested;        /* someone checked this game's files with the browser */
	bool rq;            /* RQ MOD's game: its names (rq.ids) and Lua lines */
	char *font;         /* a font in the game's folder for the window, or NULL */
	struct { char *name, *label; } folders[64];        /* labels for a CG archive's folders */
	int nfolders;
	struct { int lo, hi; char *label; } ranges[128];   /* labels for CG number ranges */
	int nranges;
	struct { int lo, hi, offset; } masks[8];   /* CGs whose see-through is another CG (CG + offset) */
	int nmasks;
	struct { int object; char *name; } looks[32];   /* RQ MOD's looks for a map's props: MapObject.acx's number, the look */
	int nlooks;
	struct prof_line *data;   /* the lines about the game's tables: table, columns, name */
	int ndata;
};

#define PROF_MAX_FIELDS 64

/* A profile's line as its fields after the key. */
struct prof_line {
	char *key;
	char *v[PROF_MAX_FIELDS];
	int n;
};

const struct profile *profile_find(const char *code);

/* ---- the game folder (game.c) ---- */

struct cg_folder {
	char *jp;          /* the archive's folder name, UTF-8, or the numbers ("7000-7999") */
	const char *en;    /* our English label */
	int count;
	int lo;            /* a range's first number, to sort by */
};

struct cg_entry {
	int no;            /* the CG number, as the game (and rq.image.replace) takes it */
	int folder;        /* index in G.cg_folders */
	int index;         /* index in the archive: the AFA's table, or the ALD's number - 1 */
	uint32_t size;
	char *name;        /* the file's name in the archive, UTF-8 */
	char *title;       /* the list's line where the archive names its files in words (Rance 01's
	                      "アイ／基本"), or NULL: "CG <no>" */
	const char *use;   /* "Rance: face", from the names' pictures, or NULL */
};

enum { FLASH_BATTLE, FLASH_MONSTER, FLASH_SYSTEM, FLASH_OTHER, FLASH_NFOLDERS };

struct flash_entry {
	char *path;        /* Data\Flash\Battle\x.aff, UTF-8 */
	char *base;        /* x */
	int folder;
	int afa_index;
	uint32_t size;
};

struct audio_entry {
	int no;            /* the archive's number, which reads it (game_read_audio) */
	int shown_no;      /* the number the list shows: no, or a voice file's own (10001.ogg) */
	uint32_t size;
	char *file;        /* 00012.ogg, or 効果音／お腹.ogg */
	const char *name;  /* rq.ids.music's name, the file's name in words without its folder, or NULL */
	const char *folder;   /* the archive's first folder (効果音), a voice's thousand, or NULL */
	char *label;       /* what the game's tables call it (the profile's name lines), or NULL */
	bool has_loop;     /* a line in the .bgi, or a row of the sound archive's SoundInfo table */
	int loop_count, loop_start, loop_end, volume;
};

/* The picture kinds: the CGs, and three sets of other pictures (sets.c). */
enum pic_kind { PK_CG, PK_TEX, PK_ALK, PK_DTX, PK_NKINDS };

enum { TEX_CHARA, TEX_MAP, TEX_BG, TEX_ETC, TEX_TEXTURE, TEX_OTHER, TEX_NFOLDERS };

/* One picture of a set: a 3D texture of ReignData.red, a picture in an .alk file, or a dungeon's
 * texture in a .dlf file. */
struct pic_entry {
	char *path;        /* where it is, shown in the details: Data\PolyData\Chara\x\tex1.png */
	char *title;       /* the list's line: tex1.png */
	char *group;       /* a second level shown beside the folder (a model), or "" */
	char *save;        /* the file name to save as, without .png */
	char *save_dir;    /* a folder under the one picked for "Save the shown", or "" */
	int folder;        /* index in the set's folders */
	uint32_t size;
	char *raw;         /* RED: the archive's key, in Shift-JIS */
	int src;           /* ALK: which file; DTX: the dungeon's slot in the .dlf */
	int index;         /* ALK: the entry */
	int64_t off;       /* DTX: where the texture starts in the .dlf */
};

#define SET_MAX_FOLDERS 128

struct pic_set {
	char *folders[SET_MAX_FOLDERS];
	int counts[SET_MAX_FOLDERS];
	int nfolders;
	struct pic_entry *e;
	int n;
};

struct id_entry {
	int no;
	char *name, *key, *detail;
	int cg;            /* a picture from pictures.tsv, or 0 */
	char *use;         /* what that picture is ("face"), or NULL */
	int model;         /* a 3D model from models.tsv (rq.Chara's model: 100000 plus its MonsterInfo
	                      entry), or 0 */
};

struct id_kind {
	char *kind, *title, *what;
	struct id_entry *e;
	int n;
};

#define MAX_ALK 16

/* Where the game keeps each kind of file, found from its ini as the engine finds them (game.c). */
struct game_files {
	char ini[64];                /* "System40.ini" or "AliceStart.ini" */
	char *cg_afa;                /* RanceQuestCG.afa, or NULL */
	char *cg_ald[26];            /* Rance6GA.ald ... by the volume's letter */
	int ncg_ald;
	char *ba_afa, *wa_afa;
	char *ba_ald[26], *wa_ald[26];
	int nba_ald, nwa_ald;
	bool sound_afa;              /* wa_afa is <code>Sound.afa: the newer games keep the music in it too */
	char *voice_afa;             /* <code>Voice.afa (Rance 03), or NULL */
	char *aff;
	char *red;
	char *bgi;
	char *alk[MAX_ALK];          /* the .alk files that hold pictures */
	int nalk;
	char *dlf;
};

/* One set of open archives. The thumbnail thread has its own, since an archive reads through one
 * FILE*. */
struct handles {
	struct archive *cg;          /* the CGs: an AFA or an ALD archive */
	struct afa_archive *cg_afa;  /* the same when it is an AFA (its table has the folders) */
	struct afa_archive *aff;
	struct aar_archive *red;
	struct archive *ba, *wa;     /* ba is wa when the music is in the sound archive (Sound.afa) */
	struct archive *voice;
	struct alk_archive *alk[MAX_ALK];
	void *dlf;                   /* the .dlf's FILE* */
};

/* A row of Rance Quest's effect table (T_BattleEffectDataManager): for each of an attack's motions 1
 * to 4 (1 the attack, 2 the big attack; 3 and 4 the game's own, for a skill of three monsters) the
 * name of a Flash file in Data/Flash/Monster (UTF-8, "" for none) and its kind, 0 played at the
 * monster's place, 1 over the screen from its top left. */
struct fx_row {
	int model;           /* 100000 plus its entry in the game's model table */
	char *name[4];
	int kind[4];
};

struct game {
	char dir[1024];
	char code[256];      /* the .ain's name without .ain */
	char name[256];      /* the ini's GameName, UTF-8 */
	char title[256];     /* the profile's title, else the ini's name */
	const struct profile *prof;   /* NULL: no profile */
	bool tested;         /* the profile says the game was checked */
	bool rq;             /* Rance Quest Magnum: RQ MOD's names and Lua lines */
	struct game_files f;
	struct handles h;
	struct cg_entry *cgs; int ncg;
	struct cg_folder cg_folders[256]; int ncg_folders;
	struct flash_entry *flash; int nflash;
	struct audio_entry *music; int nmusic;
	struct audio_entry *sounds; int nsounds;
	struct audio_entry *voices; int nvoices;
	char *loop_table;    /* the sound archive's file with the loops (timemap_sound2.ex), or NULL */
	struct pic_set sets[PK_NKINDS];   /* PK_TEX, PK_ALK and PK_DTX; PK_CG's is unused */
	int ndungeons;       /* dungeons with textures */
	struct id_kind *kinds; int nkinds;
	int npictures;       /* names with a picture */
	int npicture_lines;  /* pictures.tsv lines read */
	int npicture_missing; /* lines whose CG the game does not have */
	int nmodels;         /* names with a 3D model (models.tsv) */
	struct fx_row *fx; int nfx;   /* the game's attack effects of its monsters' models (effects.tsv) */
	char font[1024];   /* the game's font, or "" */
	char errors[2048]; /* what failed to open, for the status line */
};

extern struct game G;
extern const char *const flash_folder_names[FLASH_NFOLDERS];
extern const char *const tex_folder_names[TEX_NFOLDERS];

bool game_dir_ok(const char *dir);
bool game_open(const char *dir);
bool handles_open(struct handles *h, const char *dir);
void handles_close(struct handles *h);
struct cg *game_load_cg(struct handles *h, int i);
uint8_t *game_read_flash(struct handles *h, int i, size_t *size);
uint8_t *game_read_audio(struct archive *ar, int no, size_t *size);
int game_find_cg(int no);
const struct fx_row *game_effects(int model);   /* Rance Quest's effects of a model, or NULL: none */
int game_mask_of(int no);   /* the CG whose mask gives CG no its see-through, or 0 */
void game_error(const char *fmt, ...);
char *join(const char *dir, const char *name);
const char *base_name(const char *path);   /* after the last \ or / */

/* ---- the game's tables (data.c) ---- */

/* What a column's cells name: a CG by its name or its number, a track, a voice, a 3D model's folder, a
 * 3D model by its number (Rance Quest's: 100000 plus its MonsterInfo entry). */
enum { DL_NONE, DL_CG, DL_CG_NO, DL_MUSIC, DL_VOICE, DL_3D, DL_MODEL };

struct dt_col {
	char *name;        /* the profile's title, else the file's own name, else its number from 1 */
	char *own;         /* the file's own name (an .ex field's, a text table's key), or NULL */
	int link;          /* DL_* */
	char *arg;         /* DL_CG: a prefix the game adds ("trim_"), or "+COLUMN"; DL_3D: the models'
	                      kinds, "Map" or "Chara,Etc" */
	bool number;       /* every cell with text is a number: sorted as numbers */
};

struct dt_table {
	char *file;        /* "Rance03.ex", "Data\MapInfo.acx", "ReignData.red: Data\MonsterInfo.txt" */
	char *name;        /* the .ex block's, the .acx's stem, the text table's first key */
	const char *title; /* the profile's English title, or NULL */
	const char *kind;  /* "table", "list", "tree", "values", "acx", "text" */
	int ncols, nrows;
	struct dt_col *cols;
	char **cells;      /* nrows * ncols, UTF-8, never NULL */
	int *links;        /* nrows * ncols: a CG's index, a track's or voice's place, a 3D folder's kind
	                      by its place in the column's list of kinds, -1 for none; NULL when no column
	                      links */
	int nlinks, nlink_cells;   /* linking cells that found their file, and all linking cells with text */
	int mixed;         /* an .ex table's cells of another type than their column's */
};

struct dt_data {
	bool read;
	struct dt_table *t;
	int n;
	int files;         /* table files read */
	size_t bytes;      /* their size */
	int named;         /* the game's files named from them (the profile's name lines) */
	double ms;         /* how long the reading took */
	char errors[1024];
};

extern struct dt_data DATA;
void data_read(void);            /* once; again does nothing */
bool data_profile_names(void);   /* the profile names files from the tables: read them at the opening */
/* Set by a program that draws 3D models: whether a model's folder of that kind ("Chara", "Map", "BG",
 * "Etc") is in the game, for a column the profile marks "3d=KIND". NULL: every folder counts. */
extern bool (*data_has_model)(const char *kind, const char *folder);
/* And whether a model number draws a model, for a column marked "model". NULL: every number counts. */
extern bool (*data_has_model_no)(int model);
int data_find(const char *name); /* a table by its name or title (a function of the code's too), or -1 */
const char *data_cell(const struct dt_table *t, int row, int col);
int data_link(const struct dt_table *t, int row, int col);
/* The table as TSV in UTF-8, its columns' names first; only `rows` (n of them) when not NULL. */
bool data_save_tsv(const struct dt_table *t, const int *rows, int nrows, const char *path);
/* For code.c: a new table of DATA, its columns and cells to fill; then its links (after the profile). */
struct dt_table *data_table_new(const char *file, const char *name, const char *kind, int ncols, int nrows);
void data_table_done(struct dt_table *t);

/* ---- the game's code (code.c) ---- */

/* Each call of the game's functions with the arguments it is given, read from its .ain by one walk over
 * the code: a number, a float, a text, a variable (by the constant the code just gave it, or the
 * number its block tests it against), or "(code)" for a value worked out; and each constant a function
 * answers inside a block ("if (no == 1) return "Rance";"), as the table "NAME (returns)". */
struct code_stats {
	bool read;         /* the .ain read */
	int functions;     /* its functions */
	int called;        /* those called at least once */
	int calls;         /* the calls of a function of the code (not the engine's) */
	int args;          /* their arguments */
	int known;         /* those read as a value or a variable */
	int in_blocks;     /* calls in a block "if (x == N)" or a case */
	int returns;       /* constants answered inside a block */
	int unknown_ops;   /* instructions the walk did not know (it stops the function there) */
	double ms;         /* the reading and the walk */
	double mb;         /* the calls and their arguments kept (the .ain's own not counted) */
	int scenes;        /* the scenes found (the functions that call a scene command marked begin) */
	double scene_mb;   /* their code, kept for scenes.c */
	char error[256];
};
const struct code_stats *code_read(void);   /* once; .read false when the game has no .ain */
int code_count(void);                       /* the tables: functions called, functions that answer */
const char *code_name(int i, int *rows);    /* the i-th, most rows first: its name, its rows */
int code_place(const char *name);           /* a table's place in that list, or -1 */
int code_table(int i);                      /* its rows as a table of DATA, made once: its index */
int code_table_of(int i);                   /* that table's index if made, else -1 */
void code_profile_tables(void);             /* the functions the profile names, as tables */
/* For scenes.c: the .ain read (its names, messages, strings and variables; its code freed), or NULL. */
struct ain;
struct ain *code_ain(void);
int code_function(const char *name);        /* a function by its name (UTF-8), or -1 */
const char *code_function_name(int fn);     /* its name, UTF-8 ("" for none) */
int code_callers(int fn, int *out, int max);   /* the functions that call fn, each once, in the code's order */
int code_ncalls(int fn);                    /* fn's calls, in the code's order */
bool code_call_int(int fn, int i, int slot, int32_t *v);   /* the i-th call's argument slot, when a number */
char *code_call_text(int fn, int i, int slot);            /* the same as a table's cell shows it (to free) */
int code_nscenes(void);                     /* the scenes' functions kept, in the code's order */
/* The i-th's code (its first address base, size bytes), its function and its source file ("" for none). */
const uint8_t *code_scene(int i, int *fn, uint32_t *base, uint32_t *size, const char **file);

/* ---- the game's scenes (scenes.c): the Events tab ---- */

/* A profile's "scene COMMAND STEP [ROLES [OPTIONS]]" line: a command of the game's scenes, the step of a
 * scene file it is ("say", "background", "music", "wait"; "begin", "seen", "plate" and the like for
 * what a scene file has no step for), its arguments' roles in order ("face", "name", "cg", "track",
 * "sound", "effect", "time"; "" for one not shown) and its options ("page", "hide_face", "paper"). */
#define SCENE_MAX_ROLES 16
struct scene_cmd {
	const char *name;
	const char *step;
	int fn;
	const char *roles[SCENE_MAX_ROLES];
	int nroles;
	const char *opts[4];
	int nopts;
};
const struct scene_cmd *scene_cmd(int c);
int scene_role(const struct scene_cmd *c, const char *role);   /* its argument's place, or -1 */
bool scene_opt(const struct scene_cmd *c, const char *opt);

/* A scene: a function of the code that calls a command marked begin (Rance Quest's ADVON). */
struct scene_info {
	int fn;
	const char *name;     /* its function's name, UTF-8: "カオル／出会い" */
	const char *file;     /* its source file, or "" */
	int pages;            /* its text's pages: each ended by a wait, and text after the last */
	int lines;            /* its text's lines (the game's messages) */
	int first_line;       /* its first in scene_lines */
};
/* A line of a scene's text: a message of the .ain and its page, for the search. */
struct scene_line {
	int msg;
	int page;             /* from 1 */
	int32_t face;         /* its frame's face: 0 none (narration), -1 one the code works out */
};
struct scene_stats {
	bool read;
	int scenes, pages, lines;
	int commands;         /* the profile's scene lines the code has */
	double ms;            /* the list read (the code's reading not counted) */
	double mb;            /* the scenes' code and the list kept */
	char error[256];
};
bool scenes_in_profile(void);                  /* the profile names a command that begins a scene */
const struct scene_stats *scenes_read(void);   /* once: reads the code first */
int scenes_count(void);
const struct scene_info *scene_get(int i);
const struct scene_line *scene_lines(void);
const char *scene_message(int msg);           /* a message's text, UTF-8 */
/* A text in the place of each message's in the steps scene_doc_read and scene_export read (a
 * translation's, UTF-8; NULL for the game's), until it is set to NULL. */
void scenes_set_text(const char *(*text)(int msg, void *ud), void *ud);
int scene_find(const char *name);             /* a scene by its function's name, or -1 */
int scene_callers(int i, int *out, int max);  /* the functions that start it */
const char *scene_plate(int32_t face);        /* a face's name plate (the profile's plate command), or NULL */

/* A scene's step: a page of text, a command of the profile's, another call, or the code around them. */
enum { SS_PAGE, SS_STEP, SS_CALL, SS_IF, SS_ELSE, SS_LOOP, SS_SWITCH, SS_CASE, SS_BREAK, SS_CONTINUE, SS_RETURN,
       SS_CODE };
/* An argument: a number, a float, a text, a variable, worked out by the code, or a reference's second slot. */
enum { SV_CODE, SV_INT, SV_FLOAT, SV_STR, SV_VAR, SV_PAD };
struct scene_val {
	int kind;
	int32_t v;            /* SV_INT; SV_FLOAT's bits */
	char *text;           /* as the code writes it (a text without its quotes); never NULL */
};
struct scene_step {
	int kind;
	int depth;            /* the blocks it is in (if, else, loop, switch, case) */
	int cmd;              /* SS_STEP: its command (scene_cmd); SS_PAGE: its frame's; else -1 */
	int fn;               /* the function called (SS_PAGE: its frame's), or -1 */
	struct scene_val *args;
	int nargs;
	char *text;           /* SS_PAGE: its lines, split by \n; else the code (NULL: "(code)") */
	char *into;           /* the variable a call's answer goes into, or NULL */
	int page;             /* the page it is on, from 1 (1 + the waits before it) */
	int frame;            /* SS_PAGE: its frame's step (say, think, narrate), or -1 */
	int wait;             /* SS_PAGE: the command that ended it (wait or show), or -1 */
	int msg0, msg1;       /* SS_PAGE: its first and last message, or -1 */
	bool used;            /* a frame's step that a page shows */
	bool unread;          /* a statement the reader could not read (counted in the doc's unread) */
};
struct scene_doc {
	int scene;
	struct scene_step *steps;
	int n;
	int unread;           /* statements read as "(code)" */
	int unread_ops;       /* instructions the reader does not follow */
	double ms;
};
struct scene_doc *scene_doc_read(int i);      /* a scene's steps; free with scene_doc_free */
void scene_doc_free(struct scene_doc *d);
char *scene_doc_text(const struct scene_doc *d);   /* its steps as text, a line each, indented (to free) */

/* What the functions the profile's "answers" lines name give back for each value of their first
 * parameter (answers.c, read with the code): the world map's places and the faces' beeps. */
bool scene_world_place(int no, int *x, int *y, const char **name);   /* place NO's name and point */
bool scene_beeps_known(void);                                        /* the beeps' function read */
/* A face's beeps as the game's function gives them (its case, else the default): the sound (0 for
 * none; the game plays it and the next) and the two waits in ms (-1 for none). */
bool scene_face_beeps(int face, int32_t *sound, int32_t *wait1, int32_t *wait2);
struct ain;
void answers_read(struct ain *ain);                                  /* code.c, while it has the code */

/* ---- the game's text for a translation (lang.c): RQ MOD's language packs ---- */

/* RQ MOD (2.90.0) keys a language pack's text by the English it takes the place of: the FNV-1a 64-bit
 * hash of that text in the game's own bytes, written as 16 hexadecimal digits. A scene's line is a
 * message of the .ain, kept with the first function that holds it (the pack file's "scene"); a text
 * of the code is a string the game shows and never uses as a name, by RQ MOD's own walk of the code
 * (rq_texts_walk.c). */
struct lang_scene {
	int fn;
	const char *name;     /* the function's name, UTF-8: a pack file's "scene" */
	const char *file;     /* its source file, or "" */
	int first, n;         /* its lines in lang_line, in the code's order */
	int keys;             /* its lines' keys, each once (a line said twice is translated once) */
	int to_do;            /* those with English words in them */
	int scene;            /* scenes.c's scene of the same function, or -1 */
	int first_msg;
};
struct lang_line {
	int msg;              /* its message in the .ain */
	int scene;            /* in lang_scene */
	uint64_t key;
	const char *en;       /* its English, UTF-8, as rq.game.texts gives it */
	int same_as;          /* an earlier line of its scene with its key, or -1 */
	int page;             /* its page in scenes.c's scene (from 1), or 0 */
	int32_t face;         /* its page's face: 0 none (narration), -1 worked out by the code */
	bool words;           /* it has English words (a line of dots or signs is not translated) */
};
struct lang_text {
	uint64_t key;
	const char *en;
	int places;           /* the places of the code that show it */
	int elsewhere;        /* places of the same string that are names or not shown: they stay English */
	int fn;               /* the first function that shows it */
	const char *fn_name;
	const char *file;     /* that function's source file, or "" */
	bool words;
};
struct lang_stats {
	bool read;
	int scenes, lines, keys, lines_to_do;
	int outside;          /* messages no function holds (RQ MOD takes them from a pack's texts) */
	int texts, texts_to_do;
	int places, shown, names;   /* the code's strings, as RQ MOD's walk sees them */
	double ms;            /* the code read and walked */
	char error[256];
};
const struct lang_stats *lang_read(void);   /* once: the .ain read again as the game holds it */
int lang_nscenes(void);
const struct lang_scene *lang_scene(int i);
int lang_scene_find(const char *name);       /* by its function's name (UTF-8), or -1 */
int lang_scene_of_function(int fn);
int lang_nlines(void);
const struct lang_line *lang_line(int i);
int lang_line_find(int scene, uint64_t key); /* a scene's first line with the key, or -1 */
int lang_ntexts(void);
const struct lang_text *lang_text(int i);
int lang_text_find(uint64_t key);
uint64_t lang_key(const char *bytes, size_t n);   /* of the game's bytes */
uint64_t lang_key_of(const char *utf8);           /* of a text in UTF-8, through RQ MOD's conversion; 0 when it cannot be */
void lang_key_hex(uint64_t key, char out[17]);
bool lang_key_parse(const char *s, uint64_t *key);
/* A text in the game's bytes as RQ MOD converts a pack's (Shift JIS and its added letters), to free;
 * NULL when a character cannot be held, its code point in *bad. */
char *lang_game_bytes(const char *utf8, size_t *n, uint32_t *bad);
bool lang_same_codes(const char *a, const char *b);   /* the same format codes (%d, %s) in order */
bool lang_has_words(const char *s);                   /* an English letter in it */

/* ---- a game scene as a scene file of RQ MOD's (scene_export.c, scene_file.c) ---- */

/* A scene's steps as the steps of RQ MOD's scene files (the docs' scene.schema.json), in RQ Scene
 * Editor's layout: its lines, pictures, music, choices and tests as the file's steps, the game's other
 * calls as "cmd" steps, what a scene file cannot do as notes with the game's code. The file's first
 * step is a note saying that its text and pictures are the game's, for the maker's own use. */
struct scene_export {
	int steps;      /* the file's steps, those inside others counted */
	int cmds;       /* its "cmd" steps */
	int notes;      /* its "note" steps */
	int values;     /* the values Play can give: the game's tests and texts its code works out */
	int pages;      /* the game's pages in its say, think and narrate steps */
	int left_out;   /* the game's steps left out: its seen test, the window's opening and closing, its log */
	double ms;      /* the scene read and written */
};
char *scene_export(int i, struct scene_export *e);   /* the file's text (to free), or NULL */
void scene_export_name(int i, char *buf, size_t n);  /* its file's name for a mod, "game-scene-0101" (ASCII) */

/* RQ MOD's scene files written in RQ Scene Editor's one layout (cJSON values). */
struct cJSON;
char *sfile_write(const struct cJSON *root);          /* a file (to free) */
char *sfile_step_write(const struct cJSON *step);     /* a step alone, as the file writes it */
char *sfile_row_write(const struct cJSON *row);       /* a choice's row alone */
char *sfile_inline(const struct cJSON *v);            /* a value on one line */
bool sfile_same(const struct cJSON *a, const struct cJSON *b);   /* the same values (fields in any order) */
bool sfile_is_step(const char *key);                  /* a step's key ("say", "choice") */
const char *sfile_step_kind(const struct cJSON *st);  /* a step's key, or NULL */
int sfile_columns(const char *s);                     /* a text's columns (its UTF-8 characters) */

/* ---- the picture sets (sets.c) ---- */

extern const char *const set_titles[PK_NKINDS];
void sets_list(void);
int pic_count(int kind);
struct cg *game_load_pic(struct handles *h, int kind, int i);   /* any kind, PK_CG too */
void sets_open(struct handles *h);
void sets_close(struct handles *h);

/* ---- pictures and thumbnails (pics.c) ---- */

struct thumb {
	unsigned tex;      /* GL texture, or 0 */
	int w, h;          /* the thumbnail's size */
	int state;         /* 0 none, 1 asked, 2 ready, 3 failed */
	unsigned last;     /* the frame it was last drawn */
};

void pics_init(void);                  /* after game_open, with CORE.scale set */
void pics_frame(void);                 /* once a frame: upload what the thread made; forget the oldest */
bool pics_idle(void);
struct thumb *pics_thumb(int kind, int i);
unsigned tex_from_rgba(const uint8_t *rgba, int w, int h);
void tex_free(unsigned tex);
void draw_checker(ImDrawList *dl, V2 a, V2 b, float cell, unsigned dark, unsigned light);
void draw_sampler_nearest(ImDrawList *dl, bool nearest);
bool save_png(const char *path, const uint8_t *rgba, int w, int h);
bool save_cg_png(const char *path, struct cg *cg);
bool save_bytes(const char *path, const uint8_t *data, size_t size);
void draw_fit_image(unsigned tex, int w, int h, V2 pos, float box);
ImTextureRef_c texref(unsigned tex);

/* ---- the player (player.c) ---- */

void player_init(void);
bool player_load(const uint8_t *data, size_t size, const char *title);
bool player_load_pcm(const uint8_t *pcm, size_t len, int rate, int channels, int bits, const char *title);
void player_close(void);
void player_set_loop(bool on, int start, int end);
void player_play(void);
void player_pause(void);
void player_stop(void);
void player_seek(int64_t frame);
bool player_playing(void);
bool player_loaded(void);
int64_t player_pos(void);
int64_t player_frames(void);
int player_rate(void);
int player_channels(void);
void player_set_volume(float v);
float player_volume(void);
const char *player_title(void);
bool player_probe(const uint8_t *data, size_t size, bool full, int64_t *frames_out, int *rate_out, int *channels_out);

/* ---- the mixer: several sounds at once (mixer.c) ---- */

void mixer_sound(int no);                        /* a game sound, over what plays */
void mixer_music(int no, int effect, int ms);    /* as SYS_PlayBGM; effect and ms -1: the game's defaults (at once) */
int mixer_music_now(void);
void mixer_stop(int fade_ms);                    /* everything, over fade_ms */
double mixer_sound_ms(int no);                   /* a sound's length in ms, 0 when unknown */
/* A Flash file's sound: its samples as the file holds them (8 or 16 bits, little-endian), over
 * what plays, at vol (0 to 1). */
void mixer_pcm(const uint8_t *pcm, size_t len, int rate, int channels, int bits, float vol);
/* A sound file's bytes (WAV, OGG, FLAC, Opus or MP3, as libsndfile reads them; copied), over what
 * plays, as a mod's file from RQ MOD's rq.sound.add plays in the game; false when it is not one. */
bool mixer_file(const uint8_t *data, size_t size);
int mixer_voices(void);                          /* the sounds playing now */
void mixer_shutdown(void);
int mixer_check(void);                           /* the mixer's own checks, without a device: 0 when every one holds */

/* ---- the Flash player (flash_player.c) ---- */

struct swf;
struct swfc;
struct fplay;

/* What is under a drawn frame: nothing (the colours multiplied by the alpha, for fplay_image), a
 * checkerboard, black or white. */
enum { FPLAY_CLEAR, FPLAY_CHECKER, FPLAY_BLACK, FPLAY_WHITE };

/* Checks a Flash file by the engine's rules into *c (swf_check.h), and opens it when the game plays
 * it: an .aff, or a SWF uncompressed or compressed with zlib. NULL when the game would not (c says
 * why; *code, when given, is swfc_check's answer). Free c with swfc_free whatever this returns; the
 * player keeps nothing of data or c. It starts before its first frame: fplay_seek(p, 1) shows it. */
struct fplay *fplay_open(const uint8_t *data, size_t size, struct swfc *c, int *code);
void fplay_close(struct fplay *p);
const struct swf *fplay_swf(const struct fplay *p);   /* the file as read (swf.h) */
int fplay_width(const struct fplay *p);     /* the stage, as the engine sizes it: x_max / 20 */
int fplay_height(const struct fplay *p);
int fplay_frames(const struct fplay *p);    /* the header's frame count: the game's players play this many */
double fplay_rate(const struct fplay *p);   /* the header's frames a second (the game plays at 30) */
int fplay_frame(const struct fplay *p);     /* the frame shown, from 1; 0 before the first */
bool fplay_ended(const struct fplay *p);    /* a stop action, or the file's end, was met */
/* The engine's seek, as the game's T_PartsFlash calls it for a frame by the clock: a frame ahead
 * walks the tags between (their sounds play), one behind walks again from the start with the
 * sounds before it quiet. A gotoFrame on the way moves the frame shown. False when it was there. */
bool fplay_seek(struct fplay *p, int frame);
int fplay_goto(struct fplay *p, int frame); /* as rq.sprite's: a stop forgotten, then the seek; the frame shown */
int fplay_next(struct fplay *p);            /* the next frame's tags; the frame shown */
void fplay_sound(struct fplay *p, bool on, float volume);   /* each StartSound through the mixer; off at first */
int fplay_objects(const struct fplay *p);   /* on the display list now */
int fplay_started(const struct fplay *p);   /* sounds started so far (with the sound off too) */
int fplay_jumps(const struct fplay *p);     /* gotoFrame actions followed so far */
/* The frame shown, drawn as the engine draws it into a texture of the player's (stage size times
 * scale, the stage's top row first) over `back`. Drawn again only when something changed; 0
 * without OpenGL. */
unsigned fplay_render(struct fplay *p, float scale, int back);
/* The frame shown at the stage's size (*w by *h), clear around it, as straight-alpha RGBA to free. */
uint8_t *fplay_rgba(struct fplay *p, int *w, int *h);
/* A texture of FPLAY_CLEAR drawn over what is under it, as the engine blends it. */
void fplay_image(ImDrawList *dl, unsigned tex, V2 a, V2 b);

#endif /* RANCE_CORE_H */

/* Rance Browser: a window over the files of AliceSoft's System 4 games.
 *
 * It opens the player's own game folder read-only: the CGs, the Flash files, the music, the sounds,
 * the textures and other pictures. It reads them with libsys4 and xsystem4's own readers, so a
 * picture or a loop point reads as the game reads it. Nothing of a game ships with it. For Rance
 * Quest Magnum it also shows RQ MOD's names (rq.ids) and the Lua line that uses each file. Dear ImGui
 * (through cimgui) draws the window. The readers are a library of their own (core/core.h). */
#ifndef BROWSER_H
#define BROWSER_H

#include "core.h"

#define APP_NAME "Rance Browser"
#define APP_EXE "rance-browser"

/* ---- --check (check.c) ---- */

int run_check(const char *dir, const char *out_path);
int run_table(const char *dir, const char *name, const char *out);
int run_scene(const char *dir, const char *name, const char *out);
int run_export_scene(const char *dir, const char *name, const char *out);
int run_export_scenes(const char *dir, const char *out_dir);
bool font_has_japanese(const char *path);
/* --decode FILE.png OUT.rgba: RQ MOD's PNG reader (rq_pixels), or libsys4's (libsys4 true); the raw
 * RGBA written to out and "WxH alpha=0|1" printed. 0, or 1 with the reason on stderr. */
int run_decode(const char *in, const char *out, bool libsys4);
/* --recolor FILE.png OUT.rgba HUE,SATURATION,LIGHTNESS: the PNG read by RQ MOD's reader, then its
 * colours turned by RQ MOD's rule, written raw; 1 with RQ MOD's text for numbers out of range. */
int run_recolor(const char *in, const char *out, double hue, double saturation, double lightness);

/* ---- --export, --uv-map, --save-texture and the tries of the command line (export.c) ---- */

/* --texture NAME=FILE.png[,FILE2.png,...]: PNGs tried on a model's texture, and --colors
 * NAME=HUE[,SATURATION[,LIGHTNESS]]: colours by numbers on it ("*": every colour texture), for
 * --shot 3d and --export. */
struct try_arg {
	const char *arg;      /* as given */
	char *name;           /* the texture, UTF-8 */
	char **files;         /* the PNGs, in order */
	int nfiles;
	bool colors;          /* --colors: the numbers instead of files */
	double hue, saturation, lightness;
};
/* Splits a --texture argument; false when it is not NAME=FILE[,FILE...]. */
bool try_arg_parse(const char *arg, struct try_arg *out);
/* Reads HUE[,SATURATION[,LIGHTNESS]] (saturation and lightness 1 when left out); false when it is not
 * one to three numbers. */
bool colors_parse(const char *s, double *hue, double *saturation, double *lightness);
/* Splits a --colors argument; false when it is not NAME=HUE[,SATURATION[,LIGHTNESS]]. */
bool colors_arg_parse(const char *arg, struct try_arg *out);
struct rb3d_tries;
/* The tries for the model at path (its folder in the archive's bytes), made from the arguments by
 * RQ MOD's rules; NULL with RQ MOD's text in why for the first it would refuse. */
struct rb3d_tries *tries_from_args(const char *path, const struct try_arg *a, int n, char *why, size_t wn);

struct export_args {
	const char *out;      /* a .glb file (one model), else a folder */
	const char *select;   /* a model's folder, or Kind/folder */
	const char *kind;     /* chara, map, bg or etc */
	bool all;
	const struct try_arg *tries;   /* --texture, with one model only */
	int ntries;
	const char *from;     /* --roundtrip's --from: a folder of files another program wrote again */
};
int run_export(const char *dir, const struct export_args *a);
/* --roundtrip DIR: out is the folder (select, kind and all as for --export; no tries); from, when
 * given, holds each model's file as another program wrote it again, at from\Kind\folder.glb. */
int run_roundtrip(const char *dir, const struct export_args *a);
/* --uv-map NAME OUT.png or --save-texture NAME OUT.png (uv false: the game's picture) of the model
 * select names (a folder, or Kind/folder), no window. 0, or 1 with the reason on stderr. */
int run_texture_file(const char *dir, const char *select, const char *name, const char *out, bool uv);
/* --layout-of OUT: a game room as a layout of cells (rb3d_room_layout), the room select names in OUT
 * (a .json), or with all each of the skins' stock rooms in the folder OUT as <folder>.json; skin a
 * skin's name (NULL: each room's own), props false leaving its props out. 0, or 1 with the reason on
 * stderr; a line a room on stdout. */
int run_layout_of(const char *dir, const char *out, const char *select, bool all, const char *skin, bool props);

/* ---- Windows: dialogs, paths, settings (win.c) ---- */

void win_init(void);
bool win_exe_dir(char *out, size_t n);
bool win_temp_dir(char *out, size_t n);   /* the user's temporary folder (UTF-8), without a \ at its end */
/* The file at path (UTF-8) as a number its writes and its size change, or 0 when it is not there (or
 * is a folder). */
unsigned long long win_file_stamp(const char *path);
bool win_pick_folder(const char *title, char *out, size_t n);
bool win_pick_save(const char *title, const char *name, const char *ext, char *out, size_t n);
/* A file to open: what (the filter's name) and patterns ("*.aff;*.swf"). */
bool win_pick_open(const char *title, const char *what, const char *patterns, char *out, size_t n);
/* Several files to open, as for win_pick_open: their paths (UTF-8) in *out, sorted by name in
 * natural order (numbers by their value: 2 before 10), *n of them. Free each and the array. */
bool win_pick_open_many(const char *title, const char *what, const char *patterns, char ***out, int *n);
/* Whether a goes before b by name in natural order. */
int natural_cmp(const char *a, const char *b);
void win_message(const char *title, const char *text);
void win_attach_console(void);
bool win_relaunch(const char *game_dir);   /* start the program again on another game */
const char *settings_get(const char *key);
void settings_set(const char *key, const char *value);
void win_last_dir(const char *path);   /* remember the folder of a saved file */

/* ---- the tabs ---- */

enum tab { TAB_CGS, TAB_FLASH, TAB_MUSIC, TAB_SOUNDS, TAB_VOICES, TAB_3D, TAB_TEXTURES, TAB_PICTURES,
           TAB_DUNGEONS, TAB_NAMES, TAB_DATA, TAB_EVENTS, TAB_COUNT };
extern const char *const tab_keys[TAB_COUNT];
bool tab_shown(int tab);   /* the game has this kind of file */

struct ui {
	unsigned frame;
	int want_tab;      /* a tab to open next frame, or -1 */
	int shot_select;   /* --select for --shot, or -1 */
	bool shot_grid;    /* --grid for --shot: the pictures' grid instead of one picture */
	char status[512];  /* a message for the status line */
	double status_until;
};
extern struct ui UI;

/* A size in the layout at the display's scale, so the window is as large on a 150 % screen as on a
 * 100 % one, drawn sharp instead of stretched by Windows. */
#define S(x) ((float)(x) * CORE.scale)   /* CORE.scale is 1 for --shot */

void ui_status(const char *fmt, ...);
void ui_copy(const char *text);
void ui_lua_line(const char *id, const char *line);
void ui_search_box(const char *id, const char *hint, char *buf, size_t n);
bool ui_match(const char *text, const char *needle);
bool ui_number_match(int no, const char *needle);
bool ui_nav_keys(int *sel, int count);

void tab_cgs(void);
void tab_textures(void);
void tab_alk(void);
void tab_dungeons(void);
void tab_flash(void);
void tab_music(void);
void tab_sounds(void);
void tab_voices(void);
void tab_names(void);
void tab_cgs_select(int no);           /* from the Names tab: open CG no in the CGs tab */
/* What --shot --select picks; with -1 the first one. */
void cgs_select_first(int no);
void set_select(int kind, int i);
void pictures_grid(int kind, bool on);
void flash_select(int i);
bool flash_select_name(const char *name);  /* by the file's name, without its folder; false: none */
bool flash_select_in(int folder, const char *name);   /* the same in one folder (FLASH_MONSTER...) */
void flash_shot(int frame, bool grid);     /* --shot: paused on frame (from 1), or the pictures */
bool flash_open_file(const char *path);    /* a .swf or .aff from disk, shown in the Flash tab */
bool flash_has_file(void);                 /* one was opened */
void flash_leave(void);                    /* another tab: its playing and its sounds stop */
void music_select(int no);
void sounds_select(int no);
void voices_select(int no);
void names_select(int kind);
/* The Data tab (tab_data.c): the game's tables. */
void tab_data(void);
bool data_select(int i, const char *name, const char *search);   /* --shot data; false: no such table */
/* The Events tab (tab_events.c): the game's scenes. */
void tab_events(void);
bool events_select(int at, const char *name, const char *search);   /* --shot events; false: no such scene */
/* The 3D tab (tab_3d.c): the game's 3D models, drawn by the 3D view when the build has it. */
void tab_3d(void);
int tab3d_count(void);                     /* the game's 3D models; 0 without the 3D view */
void tab3d_select(int i);                  /* by the place in the list */
/* By the model's folder ("gokiburi"), with its kind's folder when two kinds have one of that name
 * ("Etc/takarabako"); false: none. */
bool tab3d_select_name(const char *name);
bool tab3d_has_model(const char *kind, const char *folder);   /* data_has_model */
/* What --shot draws in the 3D tab. */
struct shot3d {
	const char *motion;   /* a MOT's name or the game's name for one, "none": the rest pose, NULL: the first the game plays */
	int frame;            /* the motion's frame when frame_given, else the one the game puts it on */
	bool frame_given;
	const char *fight;    /* a fight background (a BG folder) under a monster's model, or NULL */
	bool fight_camera;    /* the game's fight camera */
	bool walk, bones;     /* the walk mesh's and the skeleton's lines */
	const struct try_arg *tries;   /* --texture: PNGs tried on the model's textures */
	int ntries;
	bool room;            /* --room: a room's file seen from above, north at the top */
	bool map_camera;      /* --map-camera: a room's file by the game's camera on a quest's map */
	const char *skin;     /* --skin NAME: a game's stock room with its cells built in one of RQ MOD's skins
	                       * beside it ("own": the room's own skin) */
	int monster;          /* --monster: on a fight background's five places, a monster's model (100001...);
	                       * 0 the Cockroach, -1 none */
	const char *light, *ambient, *fog, *color;   /* --light X,Y,Z[,R,G,B], --ambient R,G,B, --fog NEAR,FAR,R,G,B,
	                       * --color R,G,B[,MODE[,ALPHA]]: a background file's look, as its Lua line gives it */
	bool no_places;       /* --no-places: a background file's places not marked */
};
/* Checked against the model picked; false with a message. */
bool tab3d_shot(const struct shot3d *s, char *err, size_t n);
const char *tab3d_error(void);             /* what failed for the model shown, or "" */
/* --view-only: the 3D view's frame saved as "Save this frame as PNG..." saves it; false with a
 * message. */
bool tab3d_save_view(const char *path, char *err, size_t n);
/* For the 3D textures tab: the Lua line that puts a mod's PNG on the picture at raw (its archive key,
 * Shift-JIS), when a model draws it; false (out empty) when no model's .POL names it, or without the
 * 3D view. */
bool tab3d_texture_line(const char *raw, char *out, size_t n);
/* Whether this build has the 3D view (the meson option 3d), so tab3d_texture_line can answer. */
bool tab3d_has_view(void);
/* For the Names tab, a model by its number (rq.Chara's model: 100000 plus its MonsterInfo entry):
 * its folder ("gokiburi"), or NULL when no folder of Chara or Etc draws it (or no 3D view). */
const char *tab3d_model_folder(int model);
/* Its picture at px by px pixels: the model on nothing, on the first frame of its idle as a fight plays
 * it, seen as the 3D tab first shows a monster. Asked here, drawn by tab3d_pics_make (the thumbnail's
 * tex is 0 until then) and kept; NULL when it has none. */
struct thumb *tab3d_model_pic(int model, int px);
/* For the Data tab, a folder's picture at px by px pixels ("Chara", "Map", "BG", "Etc"): a monster or a
 * prop as above (a prop as the map first shows it), a room from above at an angle, a fight background
 * by the fight's camera. Asked and kept as tab3d_model_pic's; NULL when the game has no such folder. */
struct thumb *tab3d_folder_pic(const char *kind, const char *folder, int px);
void tab3d_pics_make(void);                /* draws pictures asked for, about 12 ms of them a call */
bool tab3d_pics_idle(void);                /* none asked and not yet drawn */
void tab3d_open_model(int model);          /* the 3D tab on the model, with its entry's motions */
/* A model of a mod's own, from its glTF file (UTF-8 path), or a room's layout of cells, opened in the
 * 3D tab in the place of the one open before; false (a message in the status line) without the 3D
 * view. */
bool tab3d_open_file(const char *path);
/* An effect file of a mod's own (rq.battle.effect) played on the monster shown, the Cockroach in a fight
 * when none is: false (a status line saying why) when it does not read. */
bool tab3d_open_effect(const char *path);
/* --shot 3d --effect FILE: the effect on the model picked at frame (its middle unless given), on the
 * bone, or at the point at; false with a message. */
bool tab3d_effect_shot(const char *path, int frame, bool frame_given, const char *bone, const float *at, char *err,
                       size_t n);
/* --shot 3d's --model, before tab3d_shot: the file at path opened in the 3D tab, base the game model
 * (100001...) whose attack effects and shadow it takes, beside it in a fight (0: the Cockroach's,
 * -1: none beside it), scale the size its Lua line gives (0: 1); room 1 (--room) read as a room's
 * file (a layout when mod_model_is_layout), 2 (--layout) as a layout, 3 (--background) as a fight
 * background, 0 as the tab reads a file (a layout, a room or a background when it is one). False with
 * a message: the file does not read, RQ MOD refuses it, or the base is no monster's model. */
bool tab3d_file_shot(const char *path, int base, float scale, int room, char *err, size_t n);

/* ---- a model of a mod's own (mod_model.c, with the 3D view) ---- */

/* The moments a fight plays on a monster's model, as rq.monster.model's motions names them, and the
 * name the game gives its own motions for each, which a file's animation takes by default
 * (rq_glb_animation_for: "taiki", or a name ending in "_taiki"). */
enum { MOMENT_IDLE, MOMENT_ATTACK, MOMENT_BIG_ATTACK, MOMENT_DAMAGE, MOMENT_COUNT };
struct moment {
	const char *key;      /* its key in rq.monster.model's motions: "idle" */
	const char *game;     /* the game's name for its motions: "taiki" */
	const char *title;    /* "Idle" */
	int slot;             /* its motion number in the game's model table (MonsterInfo): 0, 1, 2, 4 */
	bool needed;          /* without it the model is refused; a fight plays the attack for a missing big attack */
};
extern const struct moment moments[MOMENT_COUNT];

struct mod_problem {
	bool error;           /* RQ MOD refuses the file; else a note: it loads, something left out */
	char *text;
};
#define ROOM_CELLS 50     /* a room's cells a side, as RQ MOD's rq.dungeon.grid counts them */

/* A glTF file read and checked as RQ MOD reads a mod's model, by the copy of its reader. */
struct rq_glb;
struct rb3d_layout_result;
struct mod_model {
	char *path;               /* UTF-8, as opened */
	char *name;               /* its file's name: slime.glb */
	char *stem;               /* without its extension: slime */
	struct rq_glb *glb;       /* NULL when the reader refused it (its problems say why) */
	struct mod_problem *problems;
	int nproblems, nerrors;
	size_t bytes;
	unsigned long long stamp; /* win_file_stamp when it was read */
	/* what it is, when it loads */
	int bones, meshes, triangles, materials, pictures;
	bool skinned, walk_mesh;
	float size[3];            /* its box at rest, in metres */
	int nanims;
	char **anim_names;        /* UTF-8, in the file's order */
	char **anim_mots;         /* as the 3D view plays them (Shift-JIS) */
	int *anim_frames;
	int moment[MOMENT_COUNT]; /* the animation each moment plays by default, or -1 */
	int others[MOMENT_COUNT]; /* more animations whose names the default left aside for it */
	int walk, walk_others;    /* the same for the walk of the party's figure (aruki) */
	/* an animations file for a game model (mod_model_open_moves); NULL and 0 for a model of its own */
	char *game_folder;        /* the game model's folder: gokiburi */
	char *game_path;          /* its path in the archive's bytes, as the 3D view loads it */
	int moved;                /* the game model's bones the file moves (bones: all of them) */
	/* a room's file (mod_model_open_room), read as RQ MOD reads rq.dungeon.room's file, its markers
	 * checked against its walk mesh as the call checks them (problems has both) */
	bool room;
	bool no_walk;             /* read as a room, it has no walk mesh (so it is no room) */
	int walk_triangles, walk_points, walk_joined, walk_dropped;
	int floor, reached;       /* the cells on its walk mesh, and those the start reaches */
	unsigned char *cells;     /* ROOM_CELLS squared (cells[x + 50 z]): 0 off the walk mesh, 1 floor, 2
	                             floor the start reaches; NULL when the reader refused it */
	float *heights;           /* the walk mesh's height at each floor cell's centre */
	bool start_given;         /* no start in the file: the lines give one, start_x, start_z (the floor
	                             cell nearest the middle of the floor), and the view's reach is from it */
	int start_x, start_z;
	int given_errors;         /* with that start: RQ MOD's errors for the call the line makes */
	/* a layout of cells (mod_model_open_layout), built and checked as rq.dungeon.room's layout by the
	 * copy of RQ MOD's builder on the game's files: room is true, glb the room it built, its markers
	 * the layout's */
	bool layout;
	bool json;                /* the file's text is JSON (a layout, a .gltf) */
	struct rb3d_layout_result *built;   /* the builder's result, which owns glb; NULL for a glTF file */
	/* the layout's mod: the folder above it holding a mod.json, and the file's path from it ("rooms/
	 * hall.json"); "" when no folder above it holds one */
	char mod_dir[1024];
	char rel[700];
	/* a skin file of the mod's own opened alone (a JSON object with base and no cells): the skin as
	 * RQ MOD's builder reads it (rq_layout_read_skin; NULL when refused), and built the room of samples
	 * the 3D tab draws in it (built and glb are that room's; sample its layout's text) */
	bool skin;
	struct rq_layout *skin_file;
	char *sample;
	int sample_left;          /* the skin's floor tiles and props the room of samples leaves out */
	/* a fight background (mod_model_open_background), read and checked as rq.battle.background reads
	 * its file: glb NULL when the check refuses it */
	bool background;
	bool place_floor[5];      /* a floor under each of the monsters' five places (rq_glb_fight_places) */
};
/* The path the 3D view loads a mod's room from: RQ MOD's mark for one, under the rooms' folder (the
 * 3D library's RB3D_MOD_ROOM_PATH). */
#define MOD_ROOM_PATH "Data\\PolyData\\Map\\*g1\\mod_room"
/* The path the 3D view loads a mod's model from (rb3d_set_mod_model): RQ MOD's mark for one. */
#define MOD_MODEL_PATH "Data\\PolyData\\Chara\\*g1\\mod_model"
/* The path the 3D view loads a mod's fight background from: RQ MOD's mark for one, under the
 * backgrounds' folder. */
#define MOD_BG_PATH "Data\\PolyData\\BG\\*g1\\mod_bg"
/* Reads the file at path (UTF-8) and checks it; a .gltf's files are read from its folder, none from
 * outside it, as RQ MOD reads none outside a mod's. False, with the reason in why, when it does not
 * read at all (gone, a folder, too large); else true, with glb NULL when the reader refused it. */
bool mod_model_open(const char *path, struct mod_model *out, char *why, size_t n);
/* The same for a mod's animations file for the game model `game` (a model of the list read from red),
 * read as RQ MOD reads one for rq.monster.model's animations: the game model's own mesh and bones with
 * the file's animations. False with the reason in why also when the game model's .POL does not read. */
struct aar_archive;
struct rb3d_model;
bool mod_model_open_moves(const char *path, struct aar_archive *red, const struct rb3d_model *game,
                          struct mod_model *out, char *why, size_t n);
/* The same as rq.dungeon.room reads a room's file: its walk mesh required, its markers read from its
 * empties and checked as the call checks them. */
bool mod_model_open_room(const char *path, struct mod_model *out, char *why, size_t n);
/* A layout of cells (rq.dungeon.room's layout), built and checked as RQ MOD builds and checks one at
 * the call, by the copy of its builder on the game open (G.h.red; false with why without one): its
 * problems in RQ MOD's words, the room it built as glb, the layout's markers. */
bool mod_model_open_layout(const char *path, struct mod_model *out, char *why, size_t n);
/* Whether the 3D tab reads the file as a layout by itself: its name ends in .json, or it is a JSON
 * object with the keys skin and cells (and no asset, a .gltf's). */
bool mod_model_is_layout(const char *path);
/* The builder's calls on the game's archive with its pictures kept (rb3d_layout_game_kept), for every
 * layout the program builds; NULL with no archive. */
struct rq_layout_game;
const struct rq_layout_game *mod_model_layout_game(void);
/* As rq.battle.background reads its file: a model, checked by the fight's camera and places
 * (rq_glb_background_check): glb NULL when the check refuses it, its problems after the reader's, and
 * floor each place's. */
bool mod_model_open_background(const char *path, struct mod_model *out, char *why, size_t n);
/* As the 3D tab reads a file: as a fight background when room is 3; as a layout when 2; as a glTF room
 * when 1; as a glTF model when 0; -1 by the file: a layout when mod_model_is_layout, a fight background
 * when it is in a folder named backgrounds, a room when it is in a folder named rooms, when its read as
 * a room takes it, or when that read refuses its walk mesh while a model's read takes the file; else a
 * model. */
bool mod_model_open_auto(const char *path, int room, struct mod_model *out, char *why, size_t n);
/* The Lua line that makes the file a fight background of the mod's (rq.battle.background) with the
 * look's light (when light), ambient (when ambient), fog and colour; and a fight on it. */
struct rb3d_fight_look;
void mod_model_background_line(const struct mod_model *m, const struct rb3d_fight_look *look, bool light,
                               bool ambient, char *out, size_t n);
void mod_model_fight_line(const struct mod_model *m, char *out, size_t n);
/* A room's markers as the view and the lines take them: the file's, with the lines' start when the
 * file has none (start_given); out's spots and wide spots are the file's, not to be freed. False for a
 * file that is no room the reader took. */
struct rq_glb_marks;
bool mod_model_room_marks(const struct mod_model *m, struct rq_glb_marks *out);
/* The Lua line that makes the file a room of the mod's (rq.dungeon.room), with a start when the file
 * has none; and an area of a quest's map on it (rq.QuestMap's areas), with the exits it has. */
void mod_model_room_line(const struct mod_model *m, char *out, size_t n);
void mod_model_area_line(const struct mod_model *m, char *out, size_t n);
void mod_model_free(struct mod_model *m);
/* The animation of the file named name (UTF-8, as the file names it), or -1. */
int mod_model_anim(const struct mod_model *m, const char *name);
/* The id a mod would give the model, from the file's name: "slime" (a-z, 0-9 and _). */
void mod_model_id(const struct mod_model *m, char *out, size_t n);
/* The Lua line that makes the file a monster's model (rq.monster.model): base its game model, scale,
 * and the animation each moment plays (anim; motions in the line for those that are not the default). */
void mod_model_monster_line(const struct mod_model *m, int base, double scale, const int anim[MOMENT_COUNT],
                            char *out, size_t n);
/* The Lua line that makes the file the look of a mod's objects on a quest's map (rq.dungeon.look): the
 * idle RQ MOD takes by itself, else the one named (a fight's idle, or the first animation). */
void mod_model_look_line(const struct mod_model *m, char *out, size_t n);
/* The Lua line that makes the file the party's figure on a quest's map (rq.dungeon.figure): the idle
 * and the walk RQ MOD takes by their names, else the ones named (a fight's idle or the first
 * animation; the first other animation, else the idle's, for the walk). */
void mod_model_figure_line(const struct mod_model *m, char *out, size_t n);
/* --check-model FILE: the file read and checked as RQ MOD reads a mod's model, its problems and what it
 * is printed (out_path: also as JSON); with a game folder (dir, may be NULL), also loaded by the 3D
 * view and each animation played and drawn through every frame. room 3 (--background): read as
 * rq.battle.background reads its file, each place's floor printed, and drawn by the fight's camera,
 * then with the Cockroach on its five places. room (--room): read as RQ MOD reads
 * a room's file (rq.dungeon.room), its walk mesh, floor and markers printed, and drawn with its cells
 * and markers from above and by the map's camera. room: 0 by the file (a layout when
 * mod_model_is_layout, else a model), 1 as a room (--room; a layout when mod_model_is_layout), 2 as a
 * layout (--layout): built and checked as
 * rq.dungeon.room's layout (it takes the game: its skin is in its files), then printed and drawn as a
 * room. export_room (may be NULL): a layout's room written there for Blender (rb3d_layout_export)
 * and read back as a room's file, its floor, markers and drawing compared with the layout's. 0 when
 * RQ MOD takes it, 3 when it refuses it (or the view could not draw what the reader took, or the
 * export read back differs), 1 when it could not be checked. */
/* ---- an effect file of a mod's own (mod_effect.c, with the 3D view) ---- */

/* An effect file (rq.battle.effect) read and checked as RQ MOD reads one, by the copy of its reader. */
struct rq_effect;
struct mod_effect {
	char *path;               /* UTF-8, as opened */
	char *name;               /* its file's name: sparks.json */
	char *stem;               /* without its extension: sparks */
	char *rel;                /* its path from its mod's folder ("effects/sparks.json"), or its name */
	bool mod_folder;          /* a folder above it has a mod.json: the files it names are read from there */
	struct rq_effect *e;      /* NULL when the reader refused it (its problems say why) */
	/* what it has when the reader took it (rq_effect_info) */
	int objects, billboards, models, shakes, particles, pictures, model_files, first, last, bones;
	size_t files_bytes;
	bool play_bone;
	struct mod_problem *problems;
	int nproblems, nerrors;
	size_t bytes;
	unsigned long long stamp; /* win_file_stamp when it was read */
	double ms;                /* read and checked in */
};
/* A .json whose top level has "objects" (no "cells", no "base"), or one in a folder named effects
 * that is not JSON. */
bool mod_effect_is_effect(const char *path);
/* Reads and checks the file at path; false with why when it cannot be read at all (a file RQ MOD
 * refuses is read: out->e NULL, its problems saying why). */
bool mod_effect_open(const char *path, struct mod_effect *out, char *why, size_t n);
void mod_effect_free(struct mod_effect *m);
/* The rq.battle.effect line and a rq.battle.play_effect line: on the enemy at place 2 with the bone
 * (NULL or "": none), or at the point at when given. */
void mod_effect_lines(const struct mod_effect *m, const char *bone, const float *at, char *def, size_t dn, char *play,
                      size_t pn);
/* The i-th bone it names (UTF-8). */
const char *mod_effect_bone(const struct mod_effect *m, int i);
/* --check-model on an effect file: exit code 0 taken, 3 refused, 1 not checked. */
int run_check_effect(const char *dir, const char *file, const char *out_path);

int run_check_model(const char *dir, const char *file, const char *out_path, const char *moves_for, int room,
                    const char *export_room);

/* A batch save, a few files per frame with a progress window (tab_pictures.c). */
typedef bool (*batch_fn)(int i, const char *dir);
void batch_start(const char *what, int count, batch_fn fn, const char *dir);
void batch_frame(void);
bool batch_running(void);

#endif /* BROWSER_H */

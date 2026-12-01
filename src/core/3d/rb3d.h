/* The 3D view: RQ MOD's 3D renderer (the files beside this one, copied from the engine) drawing a
 * model of the game's ReignData.red into a texture as Rance Quest's TapirEngine draws it, and the
 * list of the game's models with the names its tables give them (rb3d_models.c). The rest of the
 * browser includes only this header, so no header of the copy (its OpenGL, cglm, the engine's
 * types) reaches it, and rq_glb.h, the copy's reader of a mod's model, which has none of them.
 *
 * Every view call runs on the thread that owns the GL context, with it current. */
#ifndef RB3D_H
#define RB3D_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ---- the game's models (rb3d_models.c), read without OpenGL ---- */

/* The four folders of Data\PolyData. */
enum { RB3D_CHARA, RB3D_MAP, RB3D_BG, RB3D_ETC, RB3D_NKINDS };
extern const char *const rb3d_kind_folders[RB3D_NKINDS];   /* "Chara", "Map", "BG", "Etc" */
extern const char *const rb3d_kind_titles[RB3D_NKINDS];    /* "Monsters and figures", "Rooms"... */

/* A motion of a MonsterInfo entry, as the file gives it (rb3d_fight_play: as a fight plays it). */
struct rb3d_motion {
	int slot;            /* its number in the entry: 0 the idle (待機), 1 an attack... */
	char *name;          /* the game's name for it, UTF-8 */
	char *data;          /* the MOT it plays, without .MOT (gokiburi_taiki), UTF-8 */
	bool loop;           /* タイプ = ループ */
	int begin, end;      /* フレーム, as MOT frames */
	int loop_begin, loop_end;   /* ループフレーム (the same as フレーム when left out) */
	bool has_loop_range;
};

/* An entry of the game's MonsterInfo.txt (in ReignData.red): the model number 100000 + no. */
struct rb3d_entry {
	int no;
	char *name;          /* 名前, UTF-8 */
	char *poly;          /* データ: the Chara folder it draws, UTF-8; NULL for a number the file skips */
	float scale;         /* スケール, 1 when left out */
	float x, y, z;       /* 位置, in the game's space (z away from the camera) */
	bool make_shadow;    /* 影生成, true when left out: it casts a shadow in a fight */
	float shadow_bone_radius;   /* 影ボーン半径, 0 when left out */
	struct rb3d_motion *motions;
	int nmotions;
};

struct rb3d_model {
	int kind;
	char *folder;        /* gokiburi, UTF-8 */
	char *path;          /* Data\PolyData\Chara\gokiburi in the archive's own bytes: what the view loads */
	char *label;         /* the game's name for it, UTF-8, or "" */
	char *en;            /* an English name, or "" (the program sets it) */
	char *look;          /* RQ MOD's look for a prop (rq.dungeon.place), or NULL */
	int entry;           /* the first MonsterInfo entry that draws it (its no), or -1 */
	int nentries;        /* the entries that draw it */
	int bg_no;           /* its number in BattleBackground.acx, or -1 */
	int bg_color[4];     /* BattleBackground.acx: the colour laid over a fight's 3D view on it, r, g, b, a */
	int bg_filter;       /* and how (0 over it at a, 1 added, 2 multiplied), or -1 */
	int *map_nos;        /* a room: its numbers in MapInfo.acx, the map numbers the game loads it by */
	int nmap_nos;
	int object;          /* its number in MapObject.acx, or -1 */
	int obj_state;       /* MapObject.acx: how a map shows its motion (0 still, 1 once, 2 round) */
	int obj_begin, obj_end, obj_loop_begin, obj_loop_end;   /* MapObject.acx: its motion's frames */
	char **mots;         /* the folder's .MOT files, without .MOT, sorted, UTF-8 */
	char **mots_raw;     /* the same in the archive's bytes, for rb3d_view_motion */
	int nmots;
	int ntxa, ntex;      /* its texture animations (.txa) and pictures */
	int other_pols;      /* .POL files not named after the folder */
	int odd;             /* its other files */
	uint32_t pol_size;
	bool has_pol;
	char *raw_folder;
};

struct rb3d_list {
	struct rb3d_model *m;   /* by kind, then by folder */
	int n;
	struct rb3d_entry *e;   /* MonsterInfo's entries, by no */
	int ne;
	int counts[RB3D_NKINDS];
	int nmot, ntxa, nopr, namt;
	int no_pol;             /* folders without a model named after them */
	int entries_without_model;   /* MonsterInfo entries whose データ is no folder */
	int odd;                /* entries of Data\PolyData that are none of the above */
	char errors[512];       /* a table that did not read */
};

/* RQ MOD's look for a prop (rq.dungeon.place's look): its number in MapObject.acx and its name. */
struct rb3d_prop_look {
	int object;
	const char *name;
};

struct aar_archive;

/* The models of red (the game's ReignData.red, opened), with the names of the game's tables:
 * MonsterInfo.txt in the archive, and Data/MapInfo.acx, BattleBackground.acx and MapObject.acx in
 * game_dir. looks name RQ MOD's props (none: NULL, 0). False when red has no 3D models; a table
 * that does not read leaves its names out, with a line in errors. */
bool rb3d_list_read(struct aar_archive *red, const char *game_dir, const struct rb3d_prop_look *looks, int nlooks,
                    struct rb3d_list *out);
/* A model by its folder (any case), in kind (-1: any); its index, or -1. */
int rb3d_list_find(const struct rb3d_list *l, int kind, const char *folder);
/* The entry for model number model (100001...) or entry number no, or NULL. */
const struct rb3d_entry *rb3d_list_entry(const struct rb3d_list *l, int model);
/* A MOT of the model by its name (any case), or -1. */
int rb3d_model_mot(const struct rb3d_model *m, const char *name);

/* How the game plays a motion: the frames and the state its scripts give the engine's motion. */
struct rb3d_play {
	int begin, end;            /* the frames: once, it stops at end; no frame below begin */
	int loop_begin, loop_end;  /* round, it goes on past loop_end from loop_begin (end not read) */
	int start;                 /* the frame the game puts it on */
	bool loop;                 /* round, else once */
};
/* A MonsterInfo motion as a fight plays it (Rance Quest's CMonster): the idle (slot 0) round its loop
 * from the loop's first frame (still on its first frame when its タイプ is not ループ); any other
 * once, from the loop's first frame to its end whatever its タイプ, the fight then going back to
 * the idle. */
void rb3d_fight_play(const struct rb3d_motion *mo, struct rb3d_play *out);
/* A prop's motion as a map shows it (MapObject.acx): from its first frame round (state 2) or once
 * (1), or still on its first frame (0). */
void rb3d_map_play(const struct rb3d_model *m, struct rb3d_play *out);
/* The party's figure on a quest's map, as the game makes it (３Ｄキャラ_作成(200, ...): the model
 * table's 200, Rance's): its model's index in l, its idle's MOT in the archive's bytes (NULL without
 * one) as play plays it, and its size. False when l has no such entry or model. */
#define RB3D_FIGURE_ENTRY 200
bool rb3d_list_figure(const struct rb3d_list *l, int *model, const char **mot, struct rb3d_play *play, float *scale);
/* The frames a play shows: from its start to its end (once) or to its loop's end (round). */
void rb3d_play_frames(const struct rb3d_play *p, int *first, int *last);

/* ---- the view ---- */

/* Whether the view can draw with the current GL context: OpenGL 3.1 and GLSL 1.40, each call past
 * GL 1.1 found, and the renderer's three shader programs built and linked as the engine builds them
 * for Rance Quest. Asked once; later calls give the first answer. *why (may be NULL) says what is
 * missing. */
bool rb3d_ready(char *why, size_t n);

/* Runs fn(arg) so that a fatal error of the 3D code (libsys4's ERROR, which ends the engine) comes
 * back as false with its message in err (may be NULL), the browser still running; what the call
 * had built is left as it was (a viewer can afford the leak). Only on the thread that called it; a
 * guard inside a guard runs fn under the outer one. */
bool rb3d_guard(void (*fn)(void *arg), void *arg, char *err, size_t n);

struct rb3d_view;

/* A view of w by h pixels on the archive at red_path (the game's Data/ReignData.red), set as the
 * game's 3D level 3 sets a fight: the outline and the light maps on. NULL, with a message, when the
 * view cannot draw here or the archive does not open. */
struct rb3d_view *rb3d_view_new(const char *red_path, int w, int h, char *err, size_t n);
void rb3d_view_free(struct rb3d_view *v);
bool rb3d_view_resize(struct rb3d_view *v, int w, int h, char *err, size_t n);

/* Loads a model (its path in the archive's bytes: "Data\\PolyData\\Chara\\gokiburi" reads its .POL,
 * .amt and .opr, as the game names a model) in the place of the one shown, and takes away a fight
 * background. False with a message when it fails; the view then shows nothing. */
bool rb3d_view_load(struct rb3d_view *v, const char *path, char *err, size_t n);

/* The model in a fight as the game sets one (CBattleMode): on the fight background at bg_path (a
 * model's path) receiving the shadow, the model in the middle place at scale and offset (MonsterInfo's
 * スケール and 位置, the game's space), casting a shadow when make_shadow says so, with the shadow's
 * bone radius. bg_path NULL takes the background away and puts the model back at the origin. */
bool rb3d_view_fight(struct rb3d_view *v, const char *bg_path, float scale, const float offset[3],
                     bool make_shadow, float shadow_bone_radius, char *err, size_t n);

/* A game monster beside the model in the fight, as a fight of three sets its first enemy (the model
 * being its second): in the left place, turned as that place turns it, at scale and offset (its
 * MonsterInfo スケール and 位置), playing its motion (a MOT of its folder by its name in the archive's
 * bytes, as rb3d_view_motion takes it; NULL: none) as play says, casting its shadow while the motion
 * plays when make_shadow says so. Only on a fight background. path NULL takes it away, as does
 * rb3d_view_fight and rb3d_view_load. False with a message when it does not load; the fight stays. */
bool rb3d_view_beside(struct rb3d_view *v, const char *path, float scale, const float offset[3], bool make_shadow,
                      float shadow_bone_radius, const char *motion, const struct rb3d_play *play, char *err, size_t n);
bool rb3d_view_has_beside(const struct rb3d_view *v);

/* A fight's monsters on its five places, as CMonsterList's Align sets a fight of five (from the left:
 * the front left, the back left, the middle, the back right, the front right): the model at path on
 * each, turned as its place turns it, at scale and offset (its MonsterInfo スケール and 位置),
 * playing its motion as rb3d_view_beside's does, casting its shadow while the motion plays when
 * make_shadow says so; the view's model is then the fight's background, as a fight sets one
 * (receiving the shadow, casting none, no outline). path NULL takes them away, as does
 * rb3d_view_load. False with a message when it does not load. */
#define RB3D_PLACES 5
bool rb3d_view_crowd(struct rb3d_view *v, const char *path, float scale, const float offset[3], bool make_shadow,
                     float shadow_bone_radius, const char *motion, const struct rb3d_play *play, char *err, size_t n);

/* What a fight lays over its background (rq.battle.background's light, ambient, fog and color; a game
 * background's row's colour). lit: the TapirEngine's lit meshes take the sun (dir, the way it shines
 * in the game's space, as the Lua line gives it; sun, its colour) and the ambient, half-Lambert, as
 * RQ MOD's engine lights a mod's background (Rance Quest's own fights are drawn unlit). fog: linear
 * fog from the camera, nothing at fog_near and all fog_color at fog_far. color_mode: a picture of one
 * colour (color, 0 to 255) over the 3D view, multiplied, added, or laid at alpha (0 to 255), as the
 * game lays its row's sprite. */
enum { RB3D_COLOR_NONE, RB3D_COLOR_MULTIPLY, RB3D_COLOR_ADD, RB3D_COLOR_NORMAL };
struct rb3d_fight_look {
	bool lit;
	float dir[3], sun[3], ambient[3];
	bool fog;
	float fog_near, fog_far, fog_color[3];
	int color_mode;
	int color[3];
	int alpha;
};
/* None of it, with the game's sun and ambient (CBattleMode's CreateLightInfo: the way
 * (-0.7, -1.3, 0.8), white, the ambient 0.4) in the lit fields. */
void rb3d_fight_look_default(struct rb3d_fight_look *look);
/* A game background's row's colour (bg_color, bg_filter) as a look's: false when it lays none. */
bool rb3d_fight_look_of(const struct rb3d_model *m, struct rb3d_fight_look *look);
/* The view's look from its next draw on; NULL: none (as a game's fight draws its own: unlit, no
 * fog, no colour). Kept through rb3d_view_load. */
void rb3d_view_fight_look(struct rb3d_view *v, const struct rb3d_fight_look *look);

/* The five places marked by rb3d_draw's places: a ring on each at 0 m, green where floor says it has a
 * floor (rq_glb_background_check's), red where not. NULL takes them away, as does rb3d_view_load. */
void rb3d_view_set_places(struct rb3d_view *v, const bool floor[RB3D_PLACES]);

/* A model of a mod's own, read from its glTF file by the copy of RQ MOD's reader (rq_glb.h, which
 * holds no OpenGL): rb3d_view_load(v, path) builds it from glb in the place of the game's files, as
 * RQ MOD's engine builds a mod's model, and its animations play by their names in Shift-JIS (as
 * rq_glb_mot names them). path is a model's path no game model has, with RQ MOD's mark for a mod's
 * model ("Data\\PolyData\\Chara\\*g1\\slime"). One at a time; NULL, NULL takes it away. glb stays the
 * caller's, kept while a view may load it or play its animations. */
struct rq_glb;
void rb3d_set_mod_model(const char *path, struct rq_glb *glb);

/* A game model playing a mod's animations file (rq_glb_open_moves), as RQ MOD's engine plays one:
 * rb3d_view_load(v, path) loads the game's model with the file's animations in the place of the
 * game's motions of their names. path is the game model's path with RQ MOD's mark for a model of
 * the mod's ("Data\\PolyData\\Chara\\*1\\gokiburi"). One at a time; NULL, NULL takes it away; glb
 * stays the caller's, as for rb3d_set_mod_model. */
void rb3d_set_mod_moves(const char *path, struct rq_glb *glb);

/* A game model's path with RQ MOD's mark for one playing a mod's animations file, as
 * rb3d_set_mod_moves takes it: "Data\\PolyData\\Chara\\gokiburi" gives
 * "Data\\PolyData\\Chara\\*1\\gokiburi". */
void rb3d_moves_path(const char *path, char *out, size_t n);

/* A mod's animations file for the game model m, read as RQ MOD reads one for rq.monster.model's
 * animations: rq_glb_open_moves on the skeleton of m's .POL, data, size, name, read and ctx as
 * rq_glb_open takes them. NULL with the reason in why, and nothing in report, when m's .POL does not
 * read; else the reader's answer, NULL when it refused the file (its problems in report). */
struct rq_glb_report;
struct rb3d_model;
struct rq_glb *rb3d_open_moves(struct aar_archive *red, const struct rb3d_model *m, const void *data, size_t size,
                               const char *name, uint8_t *(*read)(void *ctx, const char *path, size_t *size),
                               void *ctx, struct rq_glb_report *report, char *why, size_t n);

/* One camera for two views: view dst frames the box src's model fills (its motion's, a room's walk
 * mesh's), as it would frame its own, until it loads another model (the round trip's, a game room and
 * its layout side by side). */
void rb3d_view_share_box(struct rb3d_view *dst, const struct rb3d_view *src);

/* A room of a mod's own (a model read by rq_glb_open_room, loaded with rb3d_set_mod_model) with its
 * cells and markers, drawn over it by rb3d_draw's cells and marks: cells and height as
 * rq_glb_room_cells gives them (50 by 50, cells[x + 50 z]: RQ_GLB_CELL_OFF, _FLOOR or _REACHED) and
 * marks its markers (rq_glb_room_marks, or a mod's call's in their place; NULL: none). The view copies
 * them; NULL cells takes them away, as does rb3d_view_load. */
struct rq_glb_marks;
void rb3d_view_set_room(struct rb3d_view *v, const uint8_t *cells, const float *height,
                        const struct rq_glb_marks *marks);
/* A room's cells across and down: the game's grid, as rq.dungeon.grid counts it. */
#define RB3D_ROOM_CELLS 50
/* The path a view loads a mod's room from: RQ MOD's mark for one, under the rooms' folder. */
#define RB3D_MOD_ROOM_PATH "Data\\PolyData\\Map\\*g1\\mod_room"
/* A mod's room in the view, as RQ MOD's engine builds one: glb (rq_glb_open_room's, or the room a
 * layout built, with its pictures' makers) loaded at RB3D_MOD_ROOM_PATH (rb3d_set_mod_model; glb
 * stays the caller's while the view may load it again). False with a message when it does not load. */
bool rb3d_view_room_load(struct rb3d_view *v, struct rq_glb *glb, char *err, size_t n);
/* The room's cells and markers on the view (rb3d_view_set_room), the cells and their heights as
 * rq_glb_room_cells gives them for marks (the room's own when NULL), and Rance's figure at its start
 * (rb3d_list_figure's, at its size, facing as the start faces, playing its idle) when figure is true
 * and l has it, else none. False with a message when the figure does not load; the cells are shown. */
struct rb3d_list;
bool rb3d_view_room_show(struct rb3d_view *v, const struct rq_glb *glb, const struct rq_glb_marks *marks,
                         const struct rb3d_list *l, bool figure, char *err, size_t n);

/* Where the party stands at a room's start: the centre of the start's cell on the walk mesh, in the
 * world (the room's space through its place, y up, metres). False without a room's start on the
 * floor. */
bool rb3d_view_room_start(const struct rb3d_view *v, float out[3]);
/* The room's cell under the point u, t of the view's last frame (0 to 1 from its top left): the
 * nearest floor cell the ray from the camera meets at its height, else the cell it meets at 0 m;
 * false off the room's 50 by 50 cells, or with no room. */
bool rb3d_view_pick_cell(const struct rb3d_view *v, float u, float t, int *x, int *z);
/* Where the middle of the room's cell x, z (on the floor, else at 0 m) is on the view's last frame:
 * u, t from its top left, 0 to 1 inside it; false behind the camera, or with no room. */
bool rb3d_view_cell_at(const struct rb3d_view *v, int x, int z, float *u, float *t);

/* A game model standing on a room for its size (Rance's figure on a quest's map, the model table's
 * 200): the model at path at scale, at pos (in the world: rb3d_view_room_start), turned to
 * facing ('N', 'E', 'S' or 'W', as a room's start faces), playing its motion (a MOT's name in the
 * archive's bytes; NULL: none) as play says. path NULL takes it away, as does rb3d_view_load. False
 * with a message when it does not load. */
bool rb3d_view_figure(struct rb3d_view *v, const char *path, float scale, const float pos[3], char facing,
                      const char *motion, const struct rb3d_play *play, char *err, size_t n);

/* Plays a motion of the model's folder, by its MOT's name in the archive's bytes ("gokiburi_taiki"),
 * with its .txa if the folder has one; NULL or "" stops it: the model in its rest pose. It plays the
 * whole MOT, round and round, until rb3d_view_play sets the game's frames. */
bool rb3d_view_motion(struct rb3d_view *v, const char *name, char *err, size_t n);
/* The motion's frames and state as the game sets them (rb3d_fight_play, rb3d_map_play), the motion
 * put on the play's start. */
void rb3d_view_play(struct rb3d_view *v, const struct rb3d_play *p);
int rb3d_view_mot_frames(const struct rb3d_view *v);   /* the motion's MOT's frames, 0 for none */
bool rb3d_view_has_bones(const struct rb3d_view *v);

/* Puts the motion on a frame (fractions between frames), shown as it is by the next draw, whose clock
 * then moves the motion from there. A stopped motion plays again. */
void rb3d_view_set_frame(struct rb3d_view *v, float frame);
float rb3d_view_frame(const struct rb3d_view *v);      /* the frame the last draw showed */
bool rb3d_view_stopped(const struct rb3d_view *v);     /* a motion that does not go round met its end */

/* An effect file of a mod's own (rq.battle.effect, read by rq_effect_read) played on the view's model
 * as RQ MOD plays one: built into the plugin's effect cache (its pictures and models), its instance
 * targeting the model (its places on the model and its bones; bone: the bone its "" places name), or
 * the point at (x to the view's right, y up, z away from the camera) when at is given. It runs from
 * its first frame to its last with the view's clock, then stays at its end; the model loaded again
 * takes it away (play it again then). The effect is copied in: e may be freed after. */
struct rq_effect;
bool rb3d_view_effect(struct rb3d_view *v, const struct rq_effect *e, const char *bone, const float at[3], char *err,
                      size_t n);
void rb3d_view_effect_drop(struct rb3d_view *v);
bool rb3d_view_effect_range(const struct rb3d_view *v, int *first, int *last);
float rb3d_view_effect_frame(const struct rb3d_view *v);   /* its frame, -1 when none plays or it has ended */
/* Puts it on a frame (from its first to its last), shown as it is by the next draw, whose clock moves
 * it on from there; an ended one plays again. */
void rb3d_view_effect_seek(struct rb3d_view *v, float frame);
/* The model's bones by their names in UTF-8 (each and the list freed by the caller), in its order. */
int rb3d_view_bones(const struct rb3d_view *v, char ***out);

/* What a draw shows. */
enum { RB3D_BACK_BLACK, RB3D_BACK_WHITE, RB3D_BACK_ALPHA };
struct rb3d_draw {
	bool outline;        /* the game's outlines */
	bool light_map;      /* the baked light */
	bool shadow;         /* with a fight background: the shadow */
	bool skeleton;       /* lines from each bone to its parent */
	bool walk;           /* the walk mesh's edges */
	bool cells;          /* a room's cells (rb3d_view_set_room): the floor tinted, green where the start
	                        reaches it, orange where it does not */
	bool marks;          /* a room's markers: the start's arrow, the exits' letters (each arrival's cell
	                        with a dot), the spots' numbers, the wide spots' rings and numbers */
	bool map_camera;     /* a room: the game's camera on a quest's map, on the party at the start (35 m
	                        from it, 52 degrees down, facing north, 60 degrees across, 5 to 200 m) */
	int back;            /* under the model: black (the renderer's own), white, or see-through
	                        (the frame drawn over black and over white, the alpha from the two) */
	bool fight_camera;   /* with a fight background: the game's camera and projection */
	bool places;         /* the fight's five places (rb3d_view_set_places) */
	float yaw, pitch;    /* the orbit camera, in degrees, around the model's box (a room's: its walk mesh's);
	                        yaw 0 and pitch -90 look straight down with north up */
	float zoom;          /* 1: the whole box in view; 2: twice as close */
	float pan_x, pan_y;  /* the orbit's centre moved, in the box's radii */
	float fov;           /* the orbit camera's horizontal field of view, in degrees */
};
void rb3d_draw_default(struct rb3d_draw *d, int kind);

/* Draws the model with the view's clock at ms: the motion moves on by the time since the last draw
 * at its 30 frames a second, as the engine moves it, and the UV scroll reads the clock. False with a
 * message when the drawing failed; the model is then dropped. */
bool rb3d_view_draw(struct rb3d_view *v, uint64_t ms, const struct rb3d_draw *d, char *err, size_t n);

/* The texture of the last draw (a GL texture name; its rows run from the top, straight alpha) and its
 * size. */
unsigned rb3d_view_texture(const struct rb3d_view *v, int *w, int *h);
/* The last draw's picture as RGBA, top row first: with a see-through back, the alpha from the two
 * draws. Free it. NULL when it fails. */
uint8_t *rb3d_view_rgba(struct rb3d_view *v, int *w, int *h);

/* What the model loaded is. */
struct rb3d_info {
	bool loaded;
	int pol_version;
	int meshes, triangles, materials, bones;
	int walk_triangles;  /* the walk mesh's, 0 for none */
	int textures;        /* the pictures its materials name */
	float size[3];       /* its box, in the model's units (metres) */
};
void rb3d_view_info(const struct rb3d_view *v, struct rb3d_info *out);

/* ---- a model's textures, a mod's pictures tried on them, their UV maps (rb3d_textures.c) ---- */

/* These read the archive without OpenGL. The rows, the checks and their texts are RQ MOD's own
 * (its rq.image.textures and rq.image.texture), from the copy of its rq_textures.c, and a tried PNG
 * is read by the copy of its reader (rq_pixels.c), with its limits, so a picture the browser takes
 * is one the game takes. */

/* How a model's materials use a texture (bits). */
#define RB3D_TEX_COLOR    (1u << 0)
#define RB3D_TEX_ALPHA    (1u << 1)
#define RB3D_TEX_LIGHT    (1u << 2)
#define RB3D_TEX_NORMAL   (1u << 3)
#define RB3D_TEX_SPECULAR (1u << 4)

/* A texture of a model, as rq.image.textures lists it. */
struct rb3d_texture {
	char *name;          /* as the .POL names it, UTF-8 */
	char *raw;           /* the same in the archive's bytes (Shift-JIS) */
	unsigned kinds;      /* RB3D_TEX_* */
	const char *kind;    /* "color" when a material draws its colours from it, else "alpha", "light"... */
	bool alpha_map;      /* a material also uses this colour file as its own alpha map */
	int frames;          /* 1, or a colour map's pictures the game animates (face.png, face[1].png...) */
	bool missing;        /* the archive has no such file: no w, h or alpha */
	int w, h;            /* the game's picture's size */
	bool alpha;          /* the game's picture has alpha */
};
struct rb3d_textures {
	struct rb3d_texture *t;   /* in the order the .POL first names them */
	int n;
};
/* The textures of the model at path (its folder in the archive's bytes, as rb3d_view_load takes it).
 * False when the folder has no model that reads. Free with rb3d_textures_free. */
bool rb3d_textures(struct aar_archive *red, const char *path, struct rb3d_textures *out);
void rb3d_textures_free(struct rb3d_textures *t);
/* For a frame's name as the game makes it ("face[2].png", the archive's bytes): its number, with the
 * base's name in base. 0 for any other name. */
int rb3d_texture_frame(const char *name, char *base, size_t n);

/* A table of tries: PNGs put on a model's textures in the place of the game's pictures, as RQ MOD's
 * rq.image.texture puts them, for the view to draw (rb3d_view_set_tries) and the export to write. */
struct rb3d_tries;
/* For the model at path (its folder in the archive's bytes). */
struct rb3d_tries *rb3d_tries_new(struct aar_archive *red, const char *path);
void rb3d_tries_free(struct rb3d_tries *t);
/* Whether the tries are for the model at path. */
bool rb3d_tries_for(const struct rb3d_tries *t, const char *path);
/* Puts n PNGs (UTF-8 paths; a texture with frames takes one per frame, in order) on the texture
 * name (UTF-8, as the .POL names it, any ASCII case), in the place of what was tried on it. Each file
 * is read and checked now; shown (may be NULL: the paths) is how the texts name each file. False with
 * RQ MOD's own text in why when RQ MOD would refuse it; the table is then as it was. */
bool rb3d_tries_png(struct rb3d_tries *t, const char *name, const char *const *files, const char *const *shown, int n,
                    char *why, size_t wn);
/* Puts colours by numbers on the texture name (UTF-8, any ASCII case), as rq.image.texture's
 * { hue = ..., saturation = ..., lightness = ... } does: the game's own picture, each frame, turned
 * in HSL by RQ MOD's rule (rq_pixels_recolor), on a colour texture only. name "*" puts them on every
 * colour texture of the model, as rq.monster.model's textures["*"] does (a texture tried by its name
 * keeps its own try). False with RQ MOD's own text in why when RQ MOD would refuse them. */
bool rb3d_tries_colors(struct rb3d_tries *t, const char *name, double hue, double saturation, double lightness,
                       char *why, size_t wn);
/* Takes away what was tried on name ("*" for the colours on every colour texture; NULL: every try);
 * false when nothing was. */
bool rb3d_tries_untry(struct rb3d_tries *t, const char *name);
/* What is tried on a texture. */
struct rb3d_try {
	const char *name;                /* the texture, UTF-8, as the .POL names it, or "*" */
	const char *shown;               /* as it was given */
	int nfiles;                      /* 0 for colours */
	const char *const *files;        /* the PNGs' paths, UTF-8 */
	const char *const *given;        /* each as it was given */
	bool colors;                     /* colours by numbers */
	double hue, saturation, lightness;
};
int rb3d_tries_count(const struct rb3d_tries *t);
/* The i-th try, in the order they were made; false past the last. */
bool rb3d_tries_get(const struct rb3d_tries *t, int i, struct rb3d_try *out);
/* The try on name (UTF-8, any ASCII case; "*" for the colours on every colour texture), or -1. */
int rb3d_tries_find(const struct rb3d_tries *t, const char *name);
/* Whether the colours tried on "*" reach the texture name: a colour texture the game has, with no try
 * of its own. */
bool rb3d_tries_reaches(const struct rb3d_tries *t, const char *name);
/* The warnings the loads gave: a tried file gone or broken since it was tried is the game's picture,
 * said once per try. How many, and the text of the i-th (from 0, in the order given), or "". */
int rb3d_tries_warnings(const struct rb3d_tries *t);
const char *rb3d_tries_warning(const struct rb3d_tries *t, int i);

/* The view's tries, for its next rb3d_view_load of the model they are for (and the export of it),
 * in the place of the ones it had (freed); NULL takes them away. The view frees them. A fight
 * background takes none. */
void rb3d_view_set_tries(struct rb3d_view *v, struct rb3d_tries *t);
struct rb3d_tries *rb3d_view_tries(struct rb3d_view *v);

/* The UV map of the texture name (UTF-8, any ASCII case) of the model at path: an RGBA picture at
 * the game's picture's size, see-through, with the triangles the engine draws with that file in
 * white lines over a faint white fill, v = 0 on the top row, the same bytes every time. NULL with
 * RQ MOD's text in why for a name that is not one of the model's textures or a file the game lacks.
 * Free it. */
uint8_t *rb3d_uv_map(struct aar_archive *red, const char *path, const char *name, int *w, int *h, char *why, size_t n);
/* The game's picture of the texture name (its first frame), RGBA as the 3D textures tab saves it;
 * NULL with a text as for rb3d_uv_map. Free it. */
uint8_t *rb3d_texture_rgba(struct aar_archive *red, const char *path, const char *name, int *w, int *h, char *why,
                           size_t n);

/* ---- --check (rb3d_check.c) ---- */

struct cJSON;
/* Every model of the list checked, as JSON: each one's .POL, .amt, .opr, .MOT and .txa read by the
 * copy's readers, the names its materials give looked for, and MonsterInfo's motions against the
 * MOTs they name; with draw (a GL context current, red_path the archive's file), also every model
 * loaded and drawn, every MOT played through all its frames, each game motion as a fight plays it,
 * and each monster on a fight background with its shadow. Each step runs under the guard; a step
 * that fails calls fail(ctx, text). What a game's own files are known to hold (a motion made for
 * other bones, a picture's name that is no file) goes to the lists under "gaps", not to fail. */
struct cJSON *rb3d_check(struct aar_archive *red, const char *red_path, const struct rb3d_list *l, bool draw,
                         void (*fail)(void *ctx, const char *text), void *ctx);

/* ---- the export (rb3d_export.c) ---- */

/* Writes the model the view shows (m, loaded with rb3d_view_load(m->path); l, may be NULL, gives the
 * game's names and motions) as a glTF 2.0 binary file at path (UTF-8): its meshes, materials and
 * pictures, its skeleton and one animation per MOT made for its bones, glTF's axes being the
 * engine's (y up, metres). generator names the program in the file. report (may be NULL) gets the
 * counts, what was left out and why, and numbers from the engine's own code for a checker: bone
 * heads and points at rest and posed on four frames of each animation, UVs, each picture's CRC and
 * each material's alpha. The view's pose is put back. path NULL makes the whole file and writes
 * nothing (the check's test that the view is left as it was). The file is written as path.part and
 * takes path's name once whole. False with a message in err when it fails: path is then as it was,
 * except when the earlier file went and path.part could not take its name (err names path.part). */
bool rb3d_export_glb(struct rb3d_view *v, const struct rb3d_list *l, const struct rb3d_model *m,
                     const char *path, const char *generator, struct cJSON *report, char *err, size_t n);

/* ---- the round trip (rb3d_roundtrip.c) ---- */

/* The model the view game shows (m, loaded with rb3d_view_load(m->path)) written by rb3d_export_glb
 * to the file at glb_path, read back by the copy of RQ MOD's reader of a mod's model (rq_glb.c) and
 * loaded from it by the engine's model_load in the view mod, as RQ MOD loads a mod's model; the two
 * then compared as the engine draws them: each mesh's triangles corner by corner (the place, normal,
 * UVs, colour and bone weights), its numbers and material, each picture's pixels, the bones and
 * their binds, every bone on every frame of each animation, the walk mesh, and both drawn by one
 * camera at rest and posed. out gets "ok", the counts, the largest differences and the differences by
 * kind; a drawing that differs is kept beside glb_path (<name>-rest.png, <name>-posed.png).
 * from (UTF-8, may be NULL): the file read back instead of the export's, as another program wrote it
 * again (Blender's importer and exporter): its meshes matched by name and its triangles by their
 * places, its bones' binds left to the program (only the posed skin compared), its numbers within what
 * such a program's rounding moves (rb3d_roundtrip.c); the export still writes glb_path, for its report.
 * Such a file is also read as an animations file for the game model (rq_glb_open_moves, as RQ MOD
 * reads one for rq.monster.model's animations) and the game's model loaded with its animations,
 * each compared with the game's motion of its name on every bone and frame (out's "moves"; its
 * differences under "as an animations file: ").
 * False with a message in err when the model could not be taken through (the export or the reader
 * refused it, or the engine did not load it). Both views are left showing their models (with from,
 * the view mod the game's model with the file's animations). */
bool rb3d_roundtrip(struct rb3d_view *game, struct rb3d_view *mod, const struct rb3d_list *l,
                    const struct rb3d_model *m, const char *glb_path, const char *from, struct cJSON *out,
                    char *err, size_t n);

/* ---- a room built from a layout of cells (rb3d_layout.c), read without OpenGL ---- */

struct rq_layout;
struct rq_layout_game;
struct rq_glb;

/* A layout's problem as RQ MOD gives it: an error refuses the layout, a note leaves something out.
 * Its cell (x and z as rq.dungeon.grid counts them) is the first "cell X,Z" its text names, or -1. */
struct rb3d_layout_problem {
	bool error;
	char *text;          /* UTF-8, with its place in the layout */
	const char *what;    /* its kind, a fixed text */
	int x, z;
};

struct rb3d_layout_result {
	struct rb3d_layout_problem *problems;   /* in the order RQ MOD finds them */
	int nproblems, nerrors, nnotes;
	bool taken;          /* RQ MOD takes the layout: built, read as a room, no error */
	bool built;          /* the builder built a room */
	int floor, reached;  /* the walk mesh's floor cells and those the start reaches (taken) */
	struct rq_layout *layout;   /* the built layout and the room read from it (rq_layout.h, rq_glb.h), */
	struct rq_glb *glb;         /* for a view to draw; NULL when not built or not read */
	double ms;           /* the check's time, in milliseconds */
};

/* Builds a layout (json of size bytes; name its path from the mod's folder, "rooms/crypt.json") and
 * checks it as RQ MOD does at rq.dungeon.room's call with no markers of the call's: the builder
 * with red's pictures and props (red: the game's ReignData.red, opened; NULL leaves the props out,
 * with notes), the room it built read as a room's file, the skin's picture looked for, the
 * markers checked against the cells, then the walk mesh's errors the cells missed. No picture is
 * decoded. Whether RQ MOD takes it; *out holds the rest (rb3d_layout_result_free). */
bool rb3d_layout_check(struct aar_archive *red, const void *json, size_t size, const char *name,
                       struct rb3d_layout_result *out);
void rb3d_layout_result_free(struct rb3d_layout_result *r);
/* rb3d_layout_check with the builder's calls given (NULL leaves the props out): game, and its ctx,
 * outlive the results, whose room (out->glb) a view may load. rb3d_layout_check gives calls on red
 * that last as long as the program. */
bool rb3d_layout_check_with(struct aar_archive *red, const struct rq_layout_game *game, const void *json, size_t size,
                            const char *name, struct rb3d_layout_result *out);
/* The builder's calls on red, as RQ MOD's on the game's ReignData.red (red must outlive the rooms
 * built with them). */
void rb3d_layout_game(struct aar_archive *red, struct rq_layout_game *out);
/* The same calls with the pictures kept, for a program that builds and loads a room again and again:
 * each of the game's pictures decoded at the first load that asks for it and a copy handed to each
 * load after (no picture is tried on it, as rb3d_layout_game's RE_mod_texture would). The bytes the
 * kept pictures take; rb3d_layout_game_drop lets them go (the calls still work, decoding again). */
void rb3d_layout_game_kept(struct aar_archive *red, struct rq_layout_game *out);
size_t rb3d_layout_game_kept_bytes(const struct rq_layout_game *g);
void rb3d_layout_game_drop(struct rq_layout_game *g);
/* The mod's folder (UTF-8, "/" or "\\" between its parts; NULL or "" none) whose files both sets of
 * calls give the builder for a skin file of the mod's own (rq_layout_game's mod_file), as RQ MOD's
 * sandbox reads them: set it before a build of a layout of that mod. Without one, a layout on a skin
 * file is refused, its reason that the mod's folder is not known. */
void rb3d_layout_mod_folder(const char *dir);
const char *rb3d_layout_mod_folder_now(void);
/* The mod's folder a file is in: the nearest folder above it holding a mod.json (dir), and the
 * file's path from it with "/" (rel, may be NULL); for a relative path whose folders hold none, the
 * current folder when it holds one ("."). False when none holds one. */
bool rb3d_mod_folder_of(const char *file, char *dir, size_t n, char *rel, size_t rn);
/* A game room's floor cells (folder: its folder in the archive, "Data\\PolyData\\Map\\mapE_news01"):
 * cells[x + RB3D_ROOM_CELLS * z] 1 where its walk mesh (the model's mesh "collision", as the engine
 * takes it) is under the cell's centre, 0 elsewhere, x and z as rq.dungeon.grid counts them. The
 * floor cells, or -1 when the room has no model or no walk mesh. */
int rb3d_room_cells(struct aar_archive *red, const char *folder, uint8_t *cells);

/* The note a room exported for Blender carries (its asset's copyright and extras, its scene's
 * extras), and the programs say when they write one. */
#define RB3D_ROOM_EXPORT_NOTE "This file holds the game's own pictures, read from the player's copy of Rance " \
	"Quest Magnum: for its maker's own use, to model a room on it in Blender, never in a mod's release."

/* What an export of a layout's room wrote. */
struct rb3d_room_export {
	int pictures;            /* written as PNG */
	int missing;             /* not made (the player's copy lacks them): left a pixel */
	size_t picture_bytes;    /* the PNGs' */
	int markers;             /* the empties */
	size_t bytes;            /* the file's */
	double ms;               /* the time to make it */
};
/* The room a layout built (r, a result RQ MOD takes; name its path from the mod's folder, as
 * rb3d_layout_check had it) as a glTF file for Blender: the built room's meshes, its walk mesh
 * ("collision") and its materials as RQ MOD reads them, with the pictures a load makes (the skin's
 * and the props' from the player's copy, the light map made from the cells) written in as PNG; the
 * layout's markers as empties named as a room's file names them (start.N, exit.E, spot01..., wide1...)
 * on the floor of their cells; RB3D_ROOM_EXPORT_NOTE in the asset's copyright and extras (with
 * rq_layout and rq_skin) and in the scene's extras. Read again as a room's file it is the same room
 * with the same markers. generator names the program in the file. The file's bytes (free them), or
 * NULL with a message in err; out (may be NULL) gets the counts. */
uint8_t *rb3d_layout_export_bytes(const struct rb3d_layout_result *r, const char *name, const char *generator,
                                  size_t *size, struct rb3d_room_export *out, char *err, size_t n);
/* The same written at path (UTF-8) as path.part, which takes path's name once whole. */
bool rb3d_layout_export(const struct rb3d_layout_result *r, const char *name, const char *path, const char *generator,
                        struct rb3d_room_export *out, char *err, size_t n);

/* The skin whose stock rooms a game room is one of (its model's path, "Data\\PolyData\\Map\\mapE_ew01":
 * the skin's folder with news01 in the place of one of the ten stock rooms' names, ew01, ew02, ns01,
 * ns02, news01 to news04, newsT01 and newsT02): its index for rq_layout_skin, or -1 for a room no skin
 * builds. */
int rb3d_room_skin(const char *path);

/* What rb3d_room_layout read from a game room. */
struct rb3d_room_read {
	int skin;            /* the skin built (rq_layout_skin's index) */
	int own;             /* the room's own skin, rb3d_room_skin's */
	int floor;           /* floor cells */
	int x0, z0, w, h;    /* the cells' box on the grid: the first column, the first row (south), its size */
	int start_x, start_z;   /* the start it gives the layout: the floor cell nearest the box's middle */
	int tiles;           /* floor cells whose tile is not the skin's default */
	int unknown;         /* floor cells on a square no tile of the skin has (written as the default) */
	int patches;         /* the Castle's carpet patches */
	int crowded;         /* patches touching four others, given one of their characters (a layout has four) */
	int props;           /* props written */
	int missed;          /* copies of a prop's mesh with no wall behind them, left out */
	int other;           /* the Building's other wall squares (not a prop's, not its plain wall) */
	double ms;
};

/* A game room's cells as a layout of cells (rq.dungeon.room's layout) in skin (rq_layout_skin's index;
 * -1 the room's own), as a creator would write the room: the floor cells from its walk mesh (each
 * triangle on the cell under its middle), and in the room's own skin, or another of its family (the
 * Castle; Malgrid's three; the Building), each cell's floor tile by the square of the skin's picture
 * its floor takes (the Castle's carpet a nine-patch, each patch with a character of its own where two
 * touch) and, when props is true, its props: each copy of a mesh the skin copies (a torch, a window, a
 * door, a pillar, a plant, a poster) on the wall its box backs onto, and the Building's wall squares
 * that are props. A natural skin's floor its default and its props scattered by the builder; another
 * family's skin the cells alone. The layout's JSON text, its rows from north to south at "at", its
 * start on the floor cell nearest the cells' middle facing north (RQ MOD takes no room without one), no
 * other marker (free it); or NULL with a message in err. */
char *rb3d_room_layout(struct aar_archive *red, const char *path, int skin, bool props, struct rb3d_room_read *out,
                       char *err, size_t n);

#endif /* RB3D_H */

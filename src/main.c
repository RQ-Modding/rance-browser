/* rance-browser.exe: the window, the tabs, and the command line.
 *
 *   rance-browser [--game DIR] [--scale F] [FILE.aff|FILE.swf|FILE.glb|FILE.gltf|FILE.json]
 *                                            the window (--scale: the size of the text and layout,
 *                                            the display's scale by default; a Flash file from disk
 *                                            opens in the Flash tab, a model file in the 3D tab)
 *   rance-browser --check [--game DIR] [--out FILE]
 *                                            read a sample of everything, check and play every Flash
 *                                            file, print the counts as JSON
 *   rance-browser --shot TAB FILE.png [--select N|NAME] [--grid] [--frame N] [--file PATH]
 *                 [--motion NAME] [--fight BG] [--fight-camera] [--walk] [--bones] [--size WxH] [--scale F]
 *                 [--texture NAME=FILE.png[,...]]... [--colors NAME=H[,S[,L]]]... [--view-only]
 *                 [--model FILE.glb [--base N|none] [--model-scale F] [--room] [--map-camera]]
 *                 [--model FILE.glb --background [--monster N|none] [--light X,Y,Z[,R,G,B]] [--ambient R,G,B]
 *                  [--fog NEAR,FAR,R,G,B] [--color R,G,B[,MODE[,ALPHA]]] [--no-places]]
 *                                            draw one tab offscreen and save it (the guides' pictures)
 *                 [--effect FILE.json [--bone NAME | --at X,Y,Z]]
 *   rance-browser --check-model FILE [--game DIR] [--animations-for MODEL | --room | --background]
 *                 [--out FILE.json]
 *                                            a model file of a mod's own checked as RQ MOD reads it
 *                                            (exit 3 when RQ MOD refuses it), drawn with the game;
 *                                            --animations-for: an animations file for a game model;
 *                                            --room: a room's file; --background: a fight background's;
 *                                            an effect file (a .json of objects) as rq.battle.effect's
 *   rance-browser --export OUT.glb --select NAME [--texture NAME=FILE.png[,...]]... [--colors ...]...
 *   rance-browser --export DIR (--select NAME | --kind KIND | --all)
 *                                            3D models as glTF files, a folder's with export.json
 *   rance-browser --roundtrip DIR (--select NAME | --kind KIND | --all) [--from FROM]
 *                                            each through the export and back through RQ MOD's
 *                                            reader of a mod's model, compared with the game's own
 *                                            (--from: as another program wrote the file again)
 *   rance-browser --uv-map NAME OUT.png --select MODEL
 *   rance-browser --save-texture NAME OUT.png --select MODEL
 *                                            a 3D texture's UV map, or the game's picture
 *   rance-browser --decode FILE.png OUT.rgba    RQ MOD's PNG reader on a file (--decode-libsys4: libsys4's)
 *   rance-browser --recolor FILE.png OUT.rgba H,S,L   the same, then RQ MOD's colours by numbers
 *
 * Exit 0 when it worked, 1 when it did not, 2 for a command line that does not make sense (and 3
 * when --check-model's file is one RQ MOD refuses).
 *
 * The game folder: --game, else the folder above the program's own (RQ MOD puts it in the game's
 * xsystem4 folder), else the program's own folder, else the last one used, else a picker. */
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <SDL_opengl.h>

#include "system4.h"
#include "system4/file.h"

#include "browser.h"

#ifndef BROWSER_BUILD_NOTE
#define BROWSER_BUILD_NOTE ""
#endif

SDL_Window *g_window;

static struct {
	const char *game;
	bool check;
	const char *out;
	const char *table;         /* --table: a table of the game's saved as TSV */
	const char *scene;         /* --scene: a scene of the game's as text; --export-scene(s)' scene or folder */
	bool export_scene;         /* --export-scene NAME: the scene as a scene file of RQ MOD's */
	bool export_scenes;        /* --export-scenes DIR: every scene so */
	const char *search;        /* --search: the Data tab's over a table's cells, the Events tab's (--shot) */
	int shot_tab;
	const char *shot_path;
	int select;
	const char *select_name;   /* --select with a name: a Flash file's, a 3D model's, a table's or a scene's */
	bool grid;
	int frame;                 /* --frame: the Flash tab's frame, or the 3D tab's motion's */
	bool frame_given;          /* a 3D motion's frame 0 is a frame */
	const char *file;          /* --file, or a .swf or .aff given alone */
	const char *motion;        /* --motion: the 3D tab's motion */
	const char *fight;         /* --fight: a fight background for the 3D tab's monster */
	bool fight_camera;
	bool walk, bones;          /* --walk, --bones: the 3D tab's lines */
	int w, h;
	bool size_given;
	float scale;   /* --scale, or 0 */
	int display;   /* --display: the monitor the window opens on (SDL's order, from 0) */
	const char *export_out;    /* --export: a .glb file or a folder */
	const char *roundtrip_out; /* --roundtrip: a folder */
	const char *from;          /* --from: --roundtrip's files another program wrote again */
	const char *kind;          /* --kind, for --export and --roundtrip */
	bool all;                  /* --all, for --export and --roundtrip */
	struct try_arg tries[64];  /* --texture and --colors, for --shot 3d and --export */
	int ntries;
	bool view_only;            /* --view-only: --shot 3d saves the 3D view's frame */
	const char *tex_name, *tex_out;   /* --uv-map or --save-texture NAME OUT.png */
	bool uv_map;
	const char *decode_in, *decode_out;   /* --decode or --decode-libsys4 FILE.png OUT.rgba */
	bool decode_libsys4;
	bool recolor;                         /* --recolor FILE.png OUT.rgba H,S,L: decode_in, decode_out */
	double hue, saturation, lightness;
	const char *check_model;   /* --check-model FILE: a model file of a mod's own checked */
	const char *moves_for;     /* --animations-for MODEL: --check-model's file as a game model's animations */
	const char *model;         /* --model FILE: --shot 3d's model file; or a .glb or .gltf given alone */
	int base;                  /* --base: the model file's base (0: the Cockroach's, -1: none beside it) */
	bool base_given;
	float model_scale;         /* --model-scale: the size its Lua line gives, or 0 */
	bool room;                 /* --room: --check-model's or --model's file read as a room's */
	bool layout;               /* --layout: --check-model's or --model's file read as a layout of cells */
	const char *export_room;   /* --export-room OUT.glb: --check-model's layout exported for Blender */
	bool map_camera;           /* --map-camera: --model's room by the map's camera (and --room) */
	const char *layout_of;     /* --layout-of OUT: a game room's layout of cells, or each stock room's */
	const char *skin;          /* --skin NAME: --layout-of's skin, or the skin --shot 3d draws a room's in */
	bool no_props;             /* --no-props: --layout-of's layout without its props */
	bool background;           /* --background: --check-model's or --model's file read as a fight background */
	int monster;               /* --monster N|none: on a fight background's places (0: the Cockroach, -1: none) */
	const char *light, *ambient, *fog, *color;   /* --light, --ambient, --fog, --color: a background file's look */
	bool no_places;            /* --no-places: a background file's places not marked */
	const char *effect;        /* --effect FILE.json: --shot 3d's effect file of a mod's own on the model */
	const char *bone;          /* --bone NAME: the bone its "" places are on */
	bool at_given;             /* --at X,Y,Z: played at the point instead */
	float at[3];
} A = { .shot_tab = -1, .select = -1, .w = 1440, .h = 860 };

/* A model file of a mod's own, or a room's layout of cells, by its name's end. */
static bool model_file_name(const char *path)
{
	size_t n = strlen(path);
	return (n > 4 && !strcasecmp(path + n - 4, ".glb")) || (n > 5 && !strcasecmp(path + n - 5, ".gltf")) ||
	       (n > 5 && !strcasecmp(path + n - 5, ".json"));
}

static void usage(void)
{
	win_attach_console();
	printf(APP_NAME " " BROWSER_VERSION ": the files of AliceSoft's System 4 games.\n\n"
	       "  " APP_EXE " [--game DIR] [--scale F] [FILE.aff|FILE.swf|FILE.glb|FILE.gltf|FILE.json]\n"
	       "  " APP_EXE " --check [--game DIR] [--out FILE]\n"
	       "  " APP_EXE " --check-model FILE [--game DIR] [--animations-for MODEL | --room | --layout | --background]\n"
	       "            [--export-room OUT.glb] [--out FILE.json]\n"
	       "      a model file of a mod's own (.glb, .gltf) checked as RQ MOD reads it: its problems, what it\n"
	       "      is and the animation each moment of a fight plays; with the game, also drawn through every\n"
	       "      frame of each animation and in a fight (exit 3 when RQ MOD refuses it)\n"
	       "      --animations-for MODEL: the file as an animations file for a game model (its folder,\n"
	       "      Kind/folder or a monster's model number: gokiburi, 100122), as RQ MOD reads one for\n"
	       "      rq.monster.model's animations, and drawn on that model (takes the game)\n"
	       "      --room: the file as a room's, as RQ MOD reads one for rq.dungeon.room: its walk mesh, its\n"
	       "      floor cells, its markers and the Lua line; with the game, drawn from above with its cells and\n"
	       "      markers and by the map's camera with Rance at the start (exit 3 when RQ MOD refuses it)\n"
	       "      --layout: the file as a layout of cells (a .json is one by itself, or one with the keys skin\n"
	       "      and cells), built and checked as RQ MOD does for rq.dungeon.room's layout, then as a room\n"
	       "      (takes the game: its skin's pictures and props are in its files)\n"
	       "      --export-room OUT.glb: the layout's room written for Blender (the game's pictures from your\n"
	       "      copy, the markers as empties; for your own use, never in a mod's release), read back as a\n"
	       "      room's file and compared with the layout's (exit 3 when it differs)\n"
	       "      --background: the file as a fight background's, as RQ MOD reads one for rq.battle.background:\n"
	       "      what the fight's camera sees, a floor under each of the monsters' five places, the Lua line;\n"
	       "      with the game, drawn by the fight's camera, then with the Cockroach on each place\n"
	       "      An effect file (a .json whose top level has objects) is read as rq.battle.effect reads one:\n"
	       "      its problems, what it has, the bones it names and the Lua lines; with the game, played on\n"
	       "      the Cockroach in a fight, every frame drawn (exit 3 when RQ MOD refuses it)\n"
	       "  " APP_EXE " --shot TAB FILE.png [--game DIR] [--select N|NAME] [--grid] [--frame N] [--file PATH]\n"
	       "            [--motion NAME] [--fight BG] [--fight-camera] [--walk] [--bones] [--size WxH] [--scale F]\n"
	       "      TAB: cgs, flash, music, sounds, voices, 3d, textures, pictures, dungeons, names, data or\n"
	       "      events\n"
	       "      --select N: the CG number (cgs), else the place in the list; a Flash file's name (flash),\n"
	       "      a model's folder, Kind/folder (3d: Chara/gokiburi, Etc/takarabako) or a model's number\n"
	       "      (3d: 100122, rq.Chara's model, with that MonsterInfo entry's motions)\n"
	       "      --select N or NAME: a table (data) by its place in the list (from 0), its name or its title;\n"
	       "      --search TEXT: its rows that have TEXT in a cell (data)\n"
	       "      --select N or NAME: a scene (events) by its place in the code's order (from 0) or its\n"
	       "      function's name (カオル／出会い); --search TEXT: the scenes and the lines that have it,\n"
	       "      the first line's scene shown at its page when no scene is picked\n"
	       "      --grid: the grid of pictures; --frame N: the Flash file's frame (from 1), or the motion's\n"
	       "      (3d; default: the frame the game puts it on)\n"
	       "      --file PATH: a .swf or .aff from disk in the Flash tab\n"
	       "      --motion NAME: a MOT of the model's folder, or none (3d; default: the first the game plays);\n"
	       "      --fight BG: a monster on a fight background (a BG folder), --fight-camera: the game's camera;\n"
		       "      --walk, --bones: the walk mesh's and the skeleton's lines (3d)\n"
	       "      --texture NAME=FILE.png[,FILE2.png,...]: a PNG tried on the model's texture NAME as RQ MOD\n"
	       "      draws it (a texture's frames: a PNG each, in order); repeatable, 64 in all (3d)\n"
	       "      --colors NAME=HUE[,SATURATION[,LIGHTNESS]]: colours by numbers on the texture NAME as RQ MOD\n"
	       "      turns them (hue -360 to 360 degrees, saturation and lightness 0 to 4, default 1; NAME *:\n"
	       "      every colour texture); repeatable, 64 in all with --texture (3d)\n"
	       "      --view-only: the 3D view's frame alone, see-through where nothing is drawn (3d)\n"
	       "      --model FILE: a model file of a mod's own (.glb, .gltf) or a room's layout (.json) in the place\n"
	       "      of --select (3d);\n"
	       "      --motion then takes its animation's name, a moment (idle, attack, big_attack, damage) or none;\n"
	       "      --base N: the game monster's model it is based on, beside it in a fight (default\n"
	       "      100122, the Cockroach; none: alone); --model-scale F: the size its Lua line gives it\n"
	       "      --room: the file read as a room's (a file in a folder named rooms, or with a walk mesh, is\n"
	       "      one by itself), seen from above, north at the top, with its cells, markers and Rance at its\n"
	       "      start; --map-camera: by the game's camera on a quest's map, on the party at the start;\n"
	       "      --layout: the file read as a layout of cells (a .json is one by itself)\n"
	       "      --skin NAME: a stock room of one of RQ MOD's skins (--select mapE_news01) with its cells\n"
	       "      built in the skin NAME beside it, by one camera (own: the room's own skin; 3d)\n"
	       "      --background: the file read as a fight background's (a file in a folder named backgrounds is\n"
	       "      one by itself), by the fight's camera with its places marked and a monster on each;\n"
	       "      --monster N: that monster's model on the places (default 100122, the Cockroach; none: no\n"
	       "      monster; also on one of the game's backgrounds, --select bgA_00_douk); its light, fog and\n"
	       "      colour as its Lua line gives them: --light X,Y,Z[,R,G,B] (the way, then its colour),\n"
	       "      --ambient R,G,B, --fog NEAR,FAR,R,G,B, --color R,G,B[,MODE[,ALPHA]] (MODE multiply, add or\n"
	       "      normal, with its ALPHA); --no-places: the places not marked\n"
	       "      --effect FILE.json: an effect file of a mod's own (rq.battle.effect) played on the model\n"
	       "      picked (default the Cockroach, gokiburi, in a fight on bgA_00_douk by the fight's camera),\n"
	       "      --frame N its frame (default its middle); --bone NAME: the bone its places named \"\" are\n"
	       "      on; --at X,Y,Z: played at that point (metres: x right, y up, z away from the camera)\n"
	       "  " APP_EXE " --table NAME --out FILE.tsv [--game DIR]\n"
	       "  " APP_EXE " --table list [--game DIR]\n"
	       "  " APP_EXE " --table functions [--game DIR]\n"
	       "      one of the game's tables (the Data tab's: an .ex block, an .acx file, MonsterInfo.txt, a\n"
	       "      function of the code's) by its name or title, as TSV in UTF-8 with its columns' names first;\n"
	       "      list: a line a table (its file, name, title, rows, columns, the cells that name a file the\n"
	       "      browser has, and all such cells), then the code's counts; functions: a line a function of the\n"
	       "      code's, its calls (or NAME (returns), its answers), most first\n"
	       "  " APP_EXE " --scene NAME|list|all|answers [--out FILE] [--game DIR]\n"
	       "      the game's scenes (the Events tab's), read from its code by the profile's scene lines:\n"
	       "      NAME, a scene by its function's name, as text (the functions that start it, then its steps:\n"
	       "      each page with its frame and its lines, each command with its arguments, the code around\n"
	       "      them); list: a line a scene (its name, source file, pages and lines); all: every scene read,\n"
	       "      its steps counted by kind and the calls the profile does not name, the statements not read\n"
	       "      written to --out; answers: what RQ Scene Editor reads from the code (each face's name\n"
	       "      plate, the world map's places, each face's beeps: the default's as face -1)\n"
	       "  " APP_EXE " --export-scene NAME [--out FILE.json] [--game DIR]\n"
	       "  " APP_EXE " --export-scenes DIR [--game DIR]\n"
	       "      a scene of the game's (or each, as DIR\\game-scene-NNNN.json by its place in the code's\n"
	       "      order, the name the Events tab gives it, with\n"
	       "      DIR\\scenes.tsv naming them) as a scene file of RQ MOD's, in RQ Scene Editor's layout: its\n"
	       "      lines, pictures, music, choices and tests as the file's steps, the game's other calls as\n"
	       "      \"cmd\" steps, what a scene file cannot do as notes with the game's code; its first note says\n"
	       "      that its text and pictures are the game's, for your own use (to stdout without --out)\n"
	       "  " APP_EXE " --layout-of OUT.json --select NAME [--skin NAME] [--no-props] [--game DIR]\n"
	       "  " APP_EXE " --layout-of DIR --all [--skin NAME] [--no-props] [--game DIR]\n"
	       "      a stock room of one of RQ MOD's skins read as a layout of cells (rq.dungeon.room's layout):\n"
	       "      its floor cells, floor tiles and props, and a start, in its own skin or the one --skin\n"
	       "      names (another family's: the cells alone); --all: each stock room as DIR\\folder.json\n"
	       "  " APP_EXE " --export OUT.glb --select NAME [--game DIR] [--texture NAME=FILE.png[,...]]...\n"
	       "            [--colors NAME=H[,S[,L]]]...\n"
	       "  " APP_EXE " --export DIR (--select NAME | --kind KIND | --all) [--game DIR]\n"
	       "      a 3D model as a glTF file (NAME as for --shot 3d); to a folder, each as DIR\\Kind\\folder.glb\n"
	       "      with DIR\\export.json (KIND: chara, map, bg or etc, or a list: chara,map); --texture and\n"
	       "      --colors with one model only\n"
	       "  " APP_EXE " --roundtrip DIR (--select NAME | --kind KIND | --all) [--from FROM] [--game DIR]\n"
	       "      each model through the export and back through RQ MOD's reader of a mod's model, compared\n"
	       "      with the game's own as the engine draws them: DIR\\roundtrip.json, and the file of each\n"
	       "      model that differs as DIR\\Kind\\folder.glb\n"
	       "      --from FROM: each model's file read from FROM\\Kind\\folder.glb, as another program wrote\n"
	       "      the export's again (Blender), and compared by what such a program keeps: meshes by name,\n"
	       "      triangles by their places, the posed skin instead of the binds; and each read as an\n"
	       "      animations file for the game model, its animations compared with the game's motions\n"
	       "  " APP_EXE " --uv-map NAME OUT.png --select MODEL [--game DIR]\n"
	       "  " APP_EXE " --save-texture NAME OUT.png --select MODEL [--game DIR]\n"
	       "      the UV map of a model's texture NAME at its size, or the game's picture (its first frame)\n"
	       "  " APP_EXE " --decode FILE.png OUT.rgba    (--decode-libsys4 FILE.png OUT.rgba)\n"
	       "      a PNG read by RQ MOD's reader (or libsys4's), its RGBA written raw; prints WxH alpha=0|1\n"
	       "  " APP_EXE " --recolor FILE.png OUT.rgba HUE[,SATURATION[,LIGHTNESS]]\n"
	       "      the same, then its colours turned by RQ MOD's colours by numbers\n"
	       "  --scale F: the size of the text and the layout, 1 to 4 (default: the display's scale;\n"
	       "      1 for --shot)\n"
	       "  --display N: the window on monitor N (from 0), for the window or --shot (its status line says\n"
	       "      when another GPU than the one drawing shows that monitor)\n"
	       "  Exit 0 when it worked, 1 when it did not, 2 for a command line that does not make sense,\n"
	       "  3 when --check-model's file is one RQ MOD refuses.\n");
}

static void on_error(const char *msg)
{
	if (A.check || A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.decode_in || A.check_model ||
	    A.layout_of || A.table || A.scene) {
		fprintf(stderr, "%s\n", msg);
		return;
	}
	win_message(APP_NAME, msg);
}

static void parent_of(char *dir)
{
	char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\');
	char *s = a > b ? a : b;
	if (s)
		*s = 0;
}

static bool pick_game(char *out, size_t n)
{
	while (win_pick_folder("Pick a game's folder (the one with System40.ini or AliceStart.ini)", out, n)) {
		if (game_dir_ok(out))
			return true;
		win_message(APP_NAME, "That folder is not a System 4 game's: it needs System40.ini or AliceStart.ini "
		            "and the game's CG archive (a .afa or .ald file named after the game). Pick the game's own folder.");
	}
	return false;
}

static bool find_game(char *out, size_t n)
{
	if (A.game) {
		snprintf(out, n, "%s", A.game);
		return game_dir_ok(out);
	}
	char dir[1024];
	if (win_exe_dir(dir, sizeof dir)) {
		char up[1024];
		snprintf(up, sizeof up, "%s", dir);
		parent_of(up);
		if (game_dir_ok(up)) {
			snprintf(out, n, "%s", up);
			return true;
		}
		if (game_dir_ok(dir)) {
			snprintf(out, n, "%s", dir);
			return true;
		}
	}
	const char *last = settings_get("game");
	if (last && game_dir_ok(last)) {
		snprintf(out, n, "%s", last);
		return true;
	}
	if (A.check || A.shot_path || A.export_out || A.tex_out || A.check_model || A.layout_of || A.table || A.scene)
		return false;
	return pick_game(out, n);
}

static void parse_args(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (!strcmp(a, "--game") && i + 1 < argc) {
			A.game = argv[++i];
		} else if (!strcmp(a, "--check")) {
			A.check = true;
		} else if (!strcmp(a, "--table") && i + 1 < argc) {
			A.table = argv[++i];
		} else if (!strcmp(a, "--scene") && i + 1 < argc) {
			A.scene = argv[++i];
		} else if (!strcmp(a, "--export-scene") && i + 1 < argc) {
			A.scene = argv[++i];
			A.export_scene = true;
		} else if (!strcmp(a, "--export-scenes") && i + 1 < argc) {
			A.scene = argv[++i];
			A.export_scenes = true;
		} else if (!strcmp(a, "--out") && i + 1 < argc) {
			A.out = argv[++i];
		} else if (!strcmp(a, "--shot") && i + 2 < argc) {
			const char *tab = argv[++i];
			A.shot_path = argv[++i];
			for (int t = 0; t < TAB_COUNT; t++)
				if (!strcmp(tab, tab_keys[t]))
					A.shot_tab = t;
		} else if (!strcmp(a, "--select") && i + 1 < argc) {
			const char *v = argv[++i];
			char *end = NULL;
			long n = strtol(v, &end, 10);
			if (end && end != v && !*end)
				A.select = (int)n;
			else
				A.select_name = v;
		} else if (!strcmp(a, "--search") && i + 1 < argc) {
			A.search = argv[++i];
		} else if (!strcmp(a, "--grid")) {
			A.grid = true;
		} else if (!strcmp(a, "--frame") && i + 1 < argc) {
			long n = strtol(argv[++i], NULL, 10);
			A.frame = n < -1000000 ? -1000000 : n > 1000000 ? 1000000 : (int)n;
			A.frame_given = true;
		} else if (!strcmp(a, "--motion") && i + 1 < argc) {
			A.motion = argv[++i];
		} else if (!strcmp(a, "--fight") && i + 1 < argc) {
			A.fight = argv[++i];
		} else if (!strcmp(a, "--fight-camera")) {
			A.fight_camera = true;
		} else if (!strcmp(a, "--walk")) {
			A.walk = true;
		} else if (!strcmp(a, "--bones")) {
			A.bones = true;
		} else if (!strcmp(a, "--file") && i + 1 < argc) {
			A.file = argv[++i];
		} else if (!strcmp(a, "--export") && i + 1 < argc) {
			A.export_out = argv[++i];
		} else if (!strcmp(a, "--roundtrip") && i + 1 < argc) {
			A.roundtrip_out = argv[++i];
		} else if (!strcmp(a, "--from") && i + 1 < argc) {
			A.from = argv[++i];
		} else if (!strcmp(a, "--kind") && i + 1 < argc) {
			A.kind = argv[++i];
		} else if (!strcmp(a, "--all")) {
			A.all = true;
		} else if ((!strcmp(a, "--texture") || !strcmp(a, "--colors")) && i + 1 < argc &&
		           A.ntries == (int)(sizeof A.tries / sizeof A.tries[0])) {
			win_attach_console();
			fprintf(stderr, APP_EXE ": at most %d --texture and --colors: %s %s\n",
			        (int)(sizeof A.tries / sizeof A.tries[0]), a, argv[i + 1]);
			exit(2);
		} else if (!strcmp(a, "--texture") && i + 1 < argc) {
			if (!try_arg_parse(argv[++i], &A.tries[A.ntries])) {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --texture takes NAME=FILE.png[,FILE2.png,...]: %s\n", argv[i]);
				exit(2);
			}
			A.ntries++;
		} else if (!strcmp(a, "--colors") && i + 1 < argc) {
			if (!colors_arg_parse(argv[++i], &A.tries[A.ntries])) {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --colors takes NAME=HUE[,SATURATION[,LIGHTNESS]]: %s\n", argv[i]);
				exit(2);
			}
			A.ntries++;
		} else if (!strcmp(a, "--recolor") && i + 3 < argc) {
			A.recolor = true;
			A.decode_in = argv[++i];
			A.decode_out = argv[++i];
			if (!colors_parse(argv[++i], &A.hue, &A.saturation, &A.lightness)) {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --recolor takes FILE.png OUT.rgba HUE[,SATURATION[,LIGHTNESS]]: %s\n", argv[i]);
				exit(2);
			}
		} else if (!strcmp(a, "--view-only")) {
			A.view_only = true;
		} else if ((!strcmp(a, "--uv-map") || !strcmp(a, "--save-texture")) && i + 2 < argc) {
			A.uv_map = !strcmp(a, "--uv-map");
			A.tex_name = argv[++i];
			A.tex_out = argv[++i];
		} else if ((!strcmp(a, "--decode") || !strcmp(a, "--decode-libsys4")) && i + 2 < argc) {
			A.decode_libsys4 = !strcmp(a, "--decode-libsys4");
			A.decode_in = argv[++i];
			A.decode_out = argv[++i];
		} else if (!strcmp(a, "--check-model") && i + 1 < argc) {
			A.check_model = argv[++i];
		} else if (!strcmp(a, "--animations-for") && i + 1 < argc) {
			A.moves_for = argv[++i];
		} else if (!strcmp(a, "--model") && i + 1 < argc) {
			A.model = argv[++i];
		} else if (!strcmp(a, "--room")) {
			A.room = true;
		} else if (!strcmp(a, "--background")) {
			A.background = true;
		} else if (!strcmp(a, "--monster") && i + 1 < argc) {
			const char *v = argv[++i];
			char *end = NULL;
			long n = strtol(v, &end, 10);
			if (!strcmp(v, "none")) {
				A.monster = -1;
			} else if (end && end != v && !*end && n > 100000 && n < 1000000) {
				A.monster = (int)n;
			} else {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --monster takes a monster's model number (100001...) or none: %s\n", v);
				exit(2);
			}
		} else if (!strcmp(a, "--no-places")) {
			A.no_places = true;
		} else if (!strcmp(a, "--effect") && i + 1 < argc) {
			A.effect = argv[++i];
		} else if (!strcmp(a, "--bone") && i + 1 < argc) {
			A.bone = argv[++i];
		} else if (!strcmp(a, "--at") && i + 1 < argc) {
			const char *v = argv[++i];
			if (sscanf(v, "%f,%f,%f", &A.at[0], &A.at[1], &A.at[2]) != 3 || fabsf(A.at[0]) > 100 ||
			    fabsf(A.at[1]) > 100 || fabsf(A.at[2]) > 100) {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --at takes a point X,Y,Z in metres, each -100 to 100: %s\n", v);
				exit(2);
			}
			A.at_given = true;
		} else if (!strcmp(a, "--light") && i + 1 < argc) {
			A.light = argv[++i];
		} else if (!strcmp(a, "--ambient") && i + 1 < argc) {
			A.ambient = argv[++i];
		} else if (!strcmp(a, "--fog") && i + 1 < argc) {
			A.fog = argv[++i];
		} else if (!strcmp(a, "--color") && i + 1 < argc) {
			A.color = argv[++i];
		} else if (!strcmp(a, "--layout")) {
			A.layout = true;
		} else if (!strcmp(a, "--layout-of") && i + 1 < argc) {
			A.layout_of = argv[++i];
		} else if (!strcmp(a, "--skin") && i + 1 < argc) {
			A.skin = argv[++i];
		} else if (!strcmp(a, "--no-props")) {
			A.no_props = true;
		} else if (!strcmp(a, "--export-room") && i + 1 < argc) {
			A.export_room = argv[++i];
		} else if (!strcmp(a, "--map-camera")) {
			A.room = A.map_camera = true;
		} else if (!strcmp(a, "--base") && i + 1 < argc) {
			const char *v = argv[++i];
			char *end = NULL;
			long n = strtol(v, &end, 10);
			if (!strcmp(v, "none")) {
				A.base = -1;
			} else if (end && end != v && !*end && n > 100000 && n < 1000000) {
				A.base = (int)n;
			} else {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --base takes a monster's model number (100001...) or none: %s\n", v);
				exit(2);
			}
			A.base_given = true;
		} else if (!strcmp(a, "--model-scale") && i + 1 < argc) {
			const char *v = argv[++i];
			char *end = NULL;
			double s = strtod(v, &end);
			if (!end || end == v || *end || !(s > 0 && s <= 50)) {
				win_attach_console();
				fprintf(stderr, APP_EXE ": --model-scale takes a size above 0, up to 50: %s\n", v);
				exit(2);
			}
			A.model_scale = (float)s;
		} else if (a[0] != '-' && model_file_name(a)) {
			A.model = a;
		} else if (a[0] != '-' && strlen(a) > 4 && (!strcasecmp(a + strlen(a) - 4, ".aff") || !strcasecmp(a + strlen(a) - 4, ".swf"))) {
			A.file = a;
		} else if (!strcmp(a, "--size") && i + 1 < argc) {
			sscanf(argv[++i], "%dx%d", &A.w, &A.h);
			A.size_given = true;
		} else if (!strcmp(a, "--display") && i + 1 < argc) {
			A.display = atoi(argv[++i]);
			if (A.display < 0)
				A.display = 0;
		} else if (!strcmp(a, "--scale") && i + 1 < argc) {
			A.scale = (float)atof(argv[++i]);
			if (A.scale < 1 || A.scale > 4)
				A.scale = 0;
		} else if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
			usage();
			exit(0);
		} else {
			usage();
			exit(2);
		}
	}
}

/* ---- the fonts ---- */

/* The text: the game's own font when its profile names one (Rance Quest's), else Windows' Segoe
 * UI. Glyphs it lacks (Japanese names) come from Windows' Japanese font. */
static const char *ui_fonts[] = {
	"C:/Windows/Fonts/segoeui.ttf",
	"C:/Windows/Fonts/arial.ttf",
};

static const char *jp_fallbacks[] = {
	"C:/Windows/Fonts/YuGothM.ttc",
	"C:/Windows/Fonts/meiryo.ttc",
	"C:/Windows/Fonts/msgothic.ttc",
};

static void load_fonts(float size)
{
	ImGuiIO *io = igGetIO_Nil();
	ImFont *font = NULL;
	if (G.font[0])
		font = ImFontAtlas_AddFontFromFileTTF(io->Fonts, G.font, size, NULL, NULL);
	for (size_t i = 0; !font && i < sizeof ui_fonts / sizeof ui_fonts[0]; i++)
		if (file_exists(ui_fonts[i]))
			font = ImFontAtlas_AddFontFromFileTTF(io->Fonts, ui_fonts[i], size, NULL, NULL);
	if (!font)
		ImFontAtlas_AddFontDefault(io->Fonts, NULL);
	for (size_t i = 0; i < sizeof jp_fallbacks / sizeof jp_fallbacks[0]; i++) {
		if (!file_exists(jp_fallbacks[i]))
			continue;
		ImFontConfig *cfg = ImFontConfig_ImFontConfig();
		cfg->MergeMode = true;
		ImFontAtlas_AddFontFromFileTTF(io->Fonts, jp_fallbacks[i], size, cfg, NULL);
		ImFontConfig_destroy(cfg);
		break;
	}
}

bool font_has_japanese(const char *path)
{
	ImGuiContext *ctx = igCreateContext(NULL);
	ImGuiIO *io = igGetIO_Nil();
	ImFont *f = ImFontAtlas_AddFontFromFileTTF(io->Fonts, path, 18, NULL, NULL);
	bool ok = f && ImFont_IsGlyphInFont(f, 0x30A2) && ImFont_IsGlyphInFont(f, 0x9854);
	igDestroyContext(ctx);
	return ok;
}

static void style(void)
{
	/* From ImGui's defaults each time, so a new scale does not multiply the last one. */
	ImGuiStyle *fresh = ImGuiStyle_ImGuiStyle();
	*igGetStyle() = *fresh;
	ImGuiStyle_destroy(fresh);
	igStyleColorsDark(NULL);
	ImGuiStyle *s = igGetStyle();
	s->WindowRounding = 0;
	s->ChildRounding = 4;
	s->FrameRounding = 4;
	s->GrabRounding = 4;
	s->TabRounding = 4;
	s->WindowPadding = v2(10, 8);
	s->FramePadding = v2(8, 5);
	s->ItemSpacing = v2(8, 6);
	/* The sizes and the text at the display's scale; ImGui 1.92 draws the font's glyphs at that size. */
	ImGuiStyle_ScaleAllSizes(s, CORE.scale);
	s->FontScaleDpi = CORE.scale;
}

/* The display's scale, 1 at 100 % (96 DPI). The program is per-monitor DPI aware, so Windows does
 * not stretch it: it draws at the screen's own pixels, and the layout grows by this. */
static float display_scale(int display)
{
	float s = ImGui_ImplSDL2_GetContentScaleForDisplay(display < 0 ? 0 : display);
	return s >= 1 && s <= 4 ? s : 1;
}

/* ---- one frame ---- */

static const char *tab_labels[TAB_COUNT] = { "CGs", "Flash", "Music", "Sounds", "Voices", "3D models", "3D textures",
                                             "Other pictures", "Dungeon textures", "Names", "Data", "Events" };
static void (*const tab_fns[TAB_COUNT])(void) = { tab_cgs, tab_flash, tab_music, tab_sounds, tab_voices, tab_3d,
                                                  tab_textures, tab_alk, tab_dungeons, tab_names, tab_data,
                                                  tab_events };

bool tab_shown(int t)
{
	switch (t) {
	case TAB_CGS: return true;
	case TAB_FLASH: return G.nflash > 0 || flash_has_file();
	case TAB_MUSIC: return G.nmusic > 0;
	case TAB_SOUNDS: return G.nsounds > 0;
	case TAB_VOICES: return G.nvoices > 0;
	case TAB_3D: return tab3d_count() > 0;
	case TAB_TEXTURES: return G.sets[PK_TEX].n > 0;
	case TAB_PICTURES: return G.sets[PK_ALK].n > 0;
	case TAB_DUNGEONS: return G.sets[PK_DTX].n > 0;
	case TAB_NAMES: return G.rq && G.nkinds > 0;
	case TAB_DATA: return true;   /* read when it opens; it says when the game has no tables */
	case TAB_EVENTS: return scenes_in_profile();   /* its code read when it opens */
	}
	return false;
}

static void add_count(char *buf, size_t n, int count, const char *one, const char *many)
{
	if (!count)
		return;
	size_t len = strlen(buf);
	snprintf(buf + len, n - len, "%s%d %s", len ? " · " : "", count, count == 1 ? one : many);
}

static int tab_now = -1;   /* the tab shown */

static void status_line(void)
{
	igSeparator();
	char copied[80], why[900];
	if (frame_copied(copied, sizeof copied, why, sizeof why)) {
		igTextColored(v4(1.0f, 0.75f, 0.35f, 1), "%s", copied);
		if (igIsItemHovered(0))
			igSetTooltip("%s", why);
		igSameLine(0, S(12));
	}
	if (igSmallButton("Open another game...")) {
		char dir[1024];
		if (pick_game(dir, sizeof dir)) {
			settings_set("game", dir);
			if (win_relaunch(dir))
				exit(0);
			ui_status("Could not start the program again; it opens that game next time");
		}
	}
	igSameLine(0, S(12));
	if (UI.status[0] && igGetTime() < UI.status_until) {
		igTextColored(v4(1.0f, 0.85f, 0.4f, 1), "%s", UI.status);
		return;
	}
	char counts[512] = "";
	add_count(counts, sizeof counts, G.ncg, "CG", "CGs");
	add_count(counts, sizeof counts, G.nflash, "Flash file", "Flash files");
	add_count(counts, sizeof counts, G.nmusic, "track", "tracks");
	add_count(counts, sizeof counts, G.nsounds, "sound", "sounds");
	add_count(counts, sizeof counts, G.nvoices, "voice", "voices");
	add_count(counts, sizeof counts, tab3d_count(), "3D model", "3D models");
	add_count(counts, sizeof counts, G.sets[PK_TEX].n, "texture", "textures");
	add_count(counts, sizeof counts, G.sets[PK_ALK].n, "other picture", "other pictures");
	add_count(counts, sizeof counts, G.sets[PK_DTX].n, "dungeon texture", "dungeon textures");
	if (G.rq)
		add_count(counts, sizeof counts, G.npictures, "name with a picture", "names with a picture");
	igText("%s", G.title);
	if (!G.tested) {
		igSameLine(0, S(8));
		igTextColored(v4(1.0f, 0.75f, 0.35f, 1), "(not tested)");
		if (igIsItemHovered(0))
			igSetTooltip("The browser opens this game by the rules every System 4 game follows, but nobody has\n"
			             "checked its files with it yet. Some kinds of file may be missing or read wrong.");
	}
	igSameLine(0, S(12));
	igTextDisabled("%s   ·   %s", G.dir, counts);
	if (G.errors[0]) {
		igSameLine(0, S(16));
		igTextColored(v4(1, 0.45f, 0.4f, 1), "%s", G.errors);
	}
}

static void frame_ui(void)
{
	ImGuiIO *io = igGetIO_Nil();
	igSetNextWindowPos(v2(0, 0), ImGuiCond_Always, v2(0, 0));
	igSetNextWindowSize(io->DisplaySize, ImGuiCond_Always);
	igBegin("##root", NULL, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoBringToFrontOnFocus);
	float status_h = igGetFrameHeightWithSpacing() + 4;
	int want = UI.want_tab;
	UI.want_tab = -1;
	if (igBeginTabBar("tabs", 0)) {
		for (int t = 0; t < TAB_COUNT; t++) {
			if (!tab_shown(t))
				continue;
			char label[64];
			snprintf(label, sizeof label, "%s###%s", tab_labels[t], tab_keys[t]);
			if (igBeginTabItem(label, NULL, want == t ? ImGuiTabItemFlags_SetSelected : 0)) {
				/* Music, a sound or a Flash file's sounds stop when another tab opens. */
				if (tab_now != t) {
					if (tab_now >= 0) {
						player_stop();
						flash_leave();
					}
					tab_now = t;
				}
				igBeginChild_Str("tab", v2(0, -status_h), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
				tab_fns[t]();
				igEndChild();
				igEndTabItem();
			}
		}
		igEndTabBar();
	}
	status_line();
	batch_frame();
	igEnd();
}

/* ---- --shot: draw into a framebuffer of our own and save it ---- */

static PFNGLGENFRAMEBUFFERSPROC p_gen_fb;
static PFNGLBINDFRAMEBUFFERPROC p_bind_fb;
static PFNGLFRAMEBUFFERTEXTURE2DPROC p_fb_tex;
static PFNGLCHECKFRAMEBUFFERSTATUSPROC p_fb_status;

static GLuint shot_fbo(int w, int h)
{
	p_gen_fb = (PFNGLGENFRAMEBUFFERSPROC)SDL_GL_GetProcAddress("glGenFramebuffers");
	p_bind_fb = (PFNGLBINDFRAMEBUFFERPROC)SDL_GL_GetProcAddress("glBindFramebuffer");
	p_fb_tex = (PFNGLFRAMEBUFFERTEXTURE2DPROC)SDL_GL_GetProcAddress("glFramebufferTexture2D");
	p_fb_status = (PFNGLCHECKFRAMEBUFFERSTATUSPROC)SDL_GL_GetProcAddress("glCheckFramebufferStatus");
	if (!p_gen_fb || !p_bind_fb || !p_fb_tex || !p_fb_status)
		return 0;
	GLuint tex, fbo;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glBindTexture(GL_TEXTURE_2D, 0);
	p_gen_fb(1, &fbo);
	p_bind_fb(GL_FRAMEBUFFER, fbo);
	p_fb_tex(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	bool ok = p_fb_status(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	p_bind_fb(GL_FRAMEBUFFER, 0);
	return ok ? fbo : 0;
}

static bool shot_save(int w, int h, const char *path)
{
	uint8_t *px = xmalloc((size_t)w * h * 4), *row = xmalloc((size_t)w * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
	for (int y = 0; y < h / 2; y++) {
		memcpy(row, px + (size_t)y * w * 4, (size_t)w * 4);
		memcpy(px + (size_t)y * w * 4, px + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
		memcpy(px + (size_t)(h - 1 - y) * w * 4, row, (size_t)w * 4);
	}
	for (size_t i = 0; i < (size_t)w * h; i++)
		px[i * 4 + 3] = 255;
	bool ok = save_png(path, px, w, h);
	free(px);
	free(row);
	return ok;
}

static void select_for_shot(void)
{
	switch (A.shot_tab) {
	case TAB_CGS: cgs_select_first(A.select); pictures_grid(PK_CG, A.grid); break;
	case TAB_FLASH:
		if (A.file)
			flash_open_file(A.file);
		else if (A.select_name)
			flash_select_name(A.select_name);
		else
			flash_select(A.select);
		flash_shot(A.frame, A.grid);
		break;
	case TAB_MUSIC: music_select(A.select); break;
	case TAB_SOUNDS: sounds_select(A.select); break;
	case TAB_VOICES: voices_select(A.select); break;
	case TAB_3D: break;   /* picked and checked before the window opened (main) */
	case TAB_TEXTURES: set_select(PK_TEX, A.select); pictures_grid(PK_TEX, A.grid); break;
	case TAB_PICTURES: set_select(PK_ALK, A.select); pictures_grid(PK_ALK, A.grid); break;
	case TAB_DUNGEONS: set_select(PK_DTX, A.select); pictures_grid(PK_DTX, A.grid); break;
	case TAB_NAMES: names_select(A.select); break;
	case TAB_DATA: data_select(A.select, A.select_name, A.search); break;
	case TAB_EVENTS: events_select(A.select, A.select_name, A.search); break;
	}
	UI.want_tab = A.shot_tab;
}

/* ---- main ---- */

/* A reader's message (the player's, core.h) goes to the status line. */
static void core_message(const char *text)
{
	ui_status("%s", text);
}

/* A 3D model by its number, for the Data tab's links (every number without the 3D view, as for a
 * folder). */
static bool has_model_no(int model)
{
	return !tab3d_has_view() || tab3d_model_folder(model) != NULL;
}

int main(int argc, char **argv)
{
	parse_args(argc, argv);
	if (A.check || A.export_out || A.roundtrip_out || A.tex_out || A.decode_in || A.ntries || A.view_only || A.check_model ||
	    A.layout_of || A.table || A.scene)
		win_attach_console();
	sys_silent = true;
	sys_error_handler = on_error;
	win_init();
	CORE.status = core_message;
	data_has_model = tab3d_has_model;
	data_has_model_no = has_model_no;
	/* the command line's options that go together, before anything opens */
	bool shot3d = A.shot_path && A.shot_tab == TAB_3D;
	if ((A.ntries && !(A.export_out || shot3d)) || (A.view_only && !shot3d) ||
	    (A.tex_out && (A.shot_path || A.export_out || A.check)) || (A.decode_in && (A.shot_path || A.export_out || A.check || A.tex_out)) ||
	    (A.check_model && (A.check || A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.decode_in || A.model)) ||
	    (A.moves_for && !A.check_model) || (A.room && A.moves_for) ||
	    (A.room && !(A.check_model || (A.model && shot3d))) || (A.map_camera && A.check_model) ||
	    (A.layout && !(A.check_model || (A.model && shot3d))) || (A.layout && A.moves_for) ||
	    (A.export_room && !A.check_model) || (A.no_props && !A.layout_of) || (A.skin && !(A.layout_of || shot3d)) ||
	    (A.layout_of && (A.check || A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.check_model || A.model)) ||
	    ((A.base_given || A.model_scale) && !(A.model && shot3d)) || (A.model && A.shot_path && !shot3d) ||
	    (A.model && shot3d && (A.select >= 0 || A.select_name)) || (A.model && (A.export_out || A.roundtrip_out || A.tex_out)) ||
	    (A.background && !(A.check_model || (A.model && shot3d))) || (A.background && (A.room || A.layout || A.moves_for)) ||
	    (A.monster && !shot3d) || (A.effect && (!shot3d || A.model)) || ((A.bone || A.at_given) && !A.effect) ||
	    (A.bone && A.at_given) || (A.search && !(A.shot_path && (A.shot_tab == TAB_DATA || A.shot_tab == TAB_EVENTS))) ||
	    (A.table && (A.check || A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.check_model)) ||
	    (A.scene && (A.table || A.check || A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.check_model)) ||
	    (A.export_scene && A.export_scenes) || (A.export_scenes && A.out) ||
	    ((A.light || A.ambient || A.fog || A.color || A.no_places) && !(A.model && shot3d && A.background))) {
		usage();
		return 2;
	}
	if (A.decode_in && A.recolor)
		return run_recolor(A.decode_in, A.decode_out, A.hue, A.saturation, A.lightness);
	if (A.decode_in)
		return run_decode(A.decode_in, A.decode_out, A.decode_libsys4);

	/* an effect file, by what it holds (no other way to read a .json given) */
	bool effect_check = A.check_model && !A.moves_for && !A.room && !A.layout && !A.background && !A.export_room &&
	                    mod_effect_is_effect(A.check_model);
	char dir[1024] = "";
	if (!find_game(dir, sizeof dir)) {
		/* a model file is checked without a game too: then not drawn */
		if (effect_check)
			return run_check_effect(NULL, A.check_model, A.out);
		if (A.check_model)
			return run_check_model(NULL, A.check_model, A.out, A.moves_for,
			                       A.background ? 3 : A.layout ? 2 : A.room ? 1 : 0, A.export_room);
		if (A.check)
			return run_check(dir[0] ? dir : "(none)", A.out);
		if (A.shot_path || A.export_out || A.roundtrip_out || A.tex_out || A.layout_of || A.table || A.scene)
			fprintf(stderr, APP_EXE ": no game folder (use --game DIR)\n");
		return 1;
	}
	if (effect_check)
		return run_check_effect(dir, A.check_model, A.out);
	if (A.check_model)
		return run_check_model(dir, A.check_model, A.out, A.moves_for, A.background ? 3 : A.layout ? 2 : A.room ? 1 : 0,
		                       A.export_room);
	if (A.layout_of) {
		char num[32];
		const char *select = A.select_name;
		if (!select && A.select >= 0) {
			snprintf(num, sizeof num, "%d", A.select);
			select = num;
		}
		return run_layout_of(dir, A.layout_of, select, A.all, A.skin, !A.no_props);
	}
	if (A.check)
		return run_check(dir, A.out);
	if (A.table)
		return run_table(dir, A.table, A.out);
	if (A.scene && A.export_scenes)
		return run_export_scenes(dir, A.scene);
	if (A.scene && A.export_scene)
		return run_export_scene(dir, A.scene, A.out);
	if (A.scene)
		return run_scene(dir, A.scene, A.out);
	if (A.tex_out) {
		char num[32];
		const char *select = A.select_name;
		if (!select && A.select >= 0) {
			snprintf(num, sizeof num, "%d", A.select);
			select = num;
		}
		return run_texture_file(dir, select, A.tex_name, A.tex_out, A.uv_map);
	}
	if (A.from && !A.roundtrip_out) {
		usage();   /* --from is --roundtrip's */
		return 2;
	}
	if (A.export_out) {
		if (A.shot_path || A.file) {
			usage();
			return 2;
		}
		/* a number for --select is a folder's name too */
		char num[32];
		const char *select = A.select_name;
		if (!select && A.select >= 0) {
			snprintf(num, sizeof num, "%d", A.select);
			select = num;
		}
		struct export_args ea = { A.export_out, select, A.kind, A.all, A.tries, A.ntries };
		return run_export(dir, &ea);
	}
	if (A.roundtrip_out) {
		if (A.shot_path || A.file || A.check || A.tex_out) {
			usage();
			return 2;
		}
		char num[32];
		const char *select = A.select_name;
		if (!select && A.select >= 0) {
			snprintf(num, sizeof num, "%d", A.select);
			select = num;
		}
		struct export_args ea = { A.roundtrip_out, select, A.kind, A.all, A.tries, A.ntries, A.from };
		return run_roundtrip(dir, &ea);
	}
	if (A.shot_path && A.shot_tab < 0) {
		usage();
		return 2;
	}

	SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
		on_error(SDL_GetError());
		return 1;
	}
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
		ui_status("No sound: %s", SDL_GetError());
	if (!game_open(dir)) {
		char msg[4200];
		snprintf(msg, sizeof msg, "Could not open the game in %s: %s", dir, G.errors);
		on_error(msg);
		return 1;
	}
	/* A Flash file from disk opens the Flash tab, a game with none of its own too. */
	if (A.file) {
		if (flash_open_file(A.file))
			UI.want_tab = TAB_FLASH;
		else if (A.shot_path) {
			fprintf(stderr, APP_EXE ": %s is not a .swf or .aff file\n", A.file);
			return 1;
		} else
			ui_status("Not a .swf or .aff file: %s", A.file);
	}
	if (A.shot_path && !tab_shown(A.shot_tab)) {
		fprintf(stderr, APP_EXE ": %s has no %s tab\n", G.title, tab_keys[A.shot_tab]);
		return 1;
	}
	/* A name is a Flash file's, a 3D model's or a table's: a shot of another would pass for it. */
	if (A.shot_path && A.select_name) {
		bool found = A.shot_tab == TAB_FLASH ? (A.file || flash_select_name(A.select_name))
		           : A.shot_tab == TAB_3D ? tab3d_select_name(A.select_name)
		           : A.shot_tab == TAB_DATA ? data_select(-1, A.select_name, A.search)
		           : A.shot_tab == TAB_EVENTS ? events_select(-1, A.select_name, A.search) : false;
		if (!found) {
			if (A.shot_tab != TAB_FLASH && A.shot_tab != TAB_3D && A.shot_tab != TAB_DATA && A.shot_tab != TAB_EVENTS)
				fprintf(stderr, APP_EXE ": --select takes a name only for the flash, 3d, data and events tabs\n");
			else if (A.shot_tab == TAB_EVENTS)
				fprintf(stderr, APP_EXE ": %s has no scene named %s (--scene list names them)\n", G.title, A.select_name);
			else if (A.shot_tab == TAB_FLASH)
				fprintf(stderr, APP_EXE ": %s has no Flash file named %s\n", G.title, A.select_name);
			else if (A.shot_tab == TAB_DATA)
				fprintf(stderr, APP_EXE ": %s has no table named %s (--table list names them)\n", G.title, A.select_name);
			else
				fprintf(stderr, APP_EXE ": %s has no 3D model named %s\n", G.title, A.select_name);
			return 1;
		}
	}
	/* A model file given alone opens in the 3D tab. */
	if (A.model && !A.shot_path)
		tab3d_open_file(A.model);
	/* The 3D tab's model, motion, frame and fight, checked before the window opens. */
	if (A.shot_path && A.shot_tab == TAB_3D) {
		char why[1200] = "";
		if (A.model) {
			if (!tab3d_file_shot(A.model, A.base_given ? A.base : 0, A.model_scale,
			                     A.background ? 3 : A.layout ? 2 : A.room ? 1 : 0, why, sizeof why)) {
				fprintf(stderr, APP_EXE ": %s\n", why);
				return 1;
			}
		} else if (!A.select_name && A.select > 100000) {
			/* a model's number, opened as the Names tab's "Open in the 3D tab" opens it */
			if (!tab3d_model_folder(A.select)) {
				fprintf(stderr, APP_EXE ": %s has no 3D model numbered %d\n", G.title, A.select);
				return 1;
			}
			tab3d_open_model(A.select);
		} else if (!A.select_name && A.select >= tab3d_count()) {
			fprintf(stderr, APP_EXE ": --select %d: %s has %d 3D models (0 to %d), or a model's number from 100001\n",
			        A.select, G.title, tab3d_count(), tab3d_count() - 1);
			return 1;
		} else if (!A.select_name) {
			tab3d_select(A.select);
		}
		/* an effect: on the Cockroach in a fight on the Cave's background unless given, --frame its own */
		if (A.effect && !A.select_name && A.select < 0)
			tab3d_select_name("gokiburi");
		if (A.effect && !A.fight) {
			A.fight = "bgA_00_douk";
			A.fight_camera = true;
		}
		int frame = A.frame;
		bool frame_given = A.frame_given;
		if (A.effect)
			A.frame_given = false;
		struct shot3d s = { A.motion, A.frame, A.frame_given, A.fight, A.fight_camera, A.walk, A.bones, A.tries, A.ntries,
		                    A.room || A.layout, A.map_camera, A.skin, A.monster, A.light, A.ambient, A.fog, A.color,
		                    A.no_places };
		if (!tab3d_shot(&s, why, sizeof why)) {
			fprintf(stderr, APP_EXE ": %s\n", why);
			return 1;
		}
		if (A.effect && !tab3d_effect_shot(A.effect, frame, frame_given, A.bone, A.at_given ? A.at : NULL, why,
		                                   sizeof why)) {
			fprintf(stderr, APP_EXE ": %s\n", why);
			return 1;
		}
	}
	settings_set("game", dir);

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	char title[1600];
	snprintf(title, sizeof title, APP_NAME " " BROWSER_VERSION "%s%s%s  -  %s%s  -  %s",
	         BROWSER_BUILD_NOTE[0] ? " (" : "", BROWSER_BUILD_NOTE, BROWSER_BUILD_NOTE[0] ? ")" : "",
	         G.title, G.tested ? "" : " (not tested)", dir);
	Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
	if (A.shot_path)
		flags |= SDL_WINDOW_HIDDEN;
	int ww = A.w, wh = A.h;
	if (A.shot_path) {
		CORE.scale = A.scale > 0 ? A.scale : 1;
	} else {
		CORE.scale = A.scale > 0 ? A.scale : display_scale(A.display);
		if (!A.size_given) {
			ww = (int)(A.w * CORE.scale);
			wh = (int)(A.h * CORE.scale);
		}
		SDL_Rect r;
		if (SDL_GetDisplayUsableBounds(A.display, &r) == 0) {
			if (ww > r.w - 40) ww = r.w - 40;
			if (wh > r.h - 60) wh = r.h - 60;
		}
	}
	if (A.display >= SDL_GetNumVideoDisplays())
		A.display = 0;
	g_window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED_DISPLAY(A.display), SDL_WINDOWPOS_CENTERED_DISPLAY(A.display),
	                            ww, wh, flags);
	if (!g_window) {
		on_error(SDL_GetError());
		return 1;
	}
	SDL_GLContext gl = SDL_GL_CreateContext(g_window);
	if (!gl) {
		on_error(SDL_GetError());
		return 1;
	}
	SDL_GL_MakeCurrent(g_window, gl);
	SDL_GL_SetSwapInterval(A.shot_path ? 0 : 1);
	frame_look(g_window);

	igCreateContext(NULL);
	ImGuiIO *io = igGetIO_Nil();
	io->IniFilename = NULL;
	style();
	load_fonts(18);
	ImGui_ImplSDL2_InitForOpenGL(g_window, gl);
	ImGui_ImplOpenGL3_Init("#version 130");

	pics_init();
	player_init();

	GLuint fbo = 0;
	if (A.shot_path) {
		fbo = shot_fbo(A.w, A.h);
		if (!fbo) {
			fprintf(stderr, APP_EXE ": no framebuffer for --shot\n");
			return 1;
		}
		select_for_shot();
	}

	int code = 0, quiet = 0;
	for (bool run = true; run; UI.frame++) {
		SDL_Event ev;
		/* A still window draws two frames a second: none of the Flash and 3D tabs' motion, no sound
		 * playing, no pictures being made, no tables being saved (frame.c). */
		bool still = !fbo && tab_now != TAB_FLASH && tab_now != TAB_3D && !player_playing() && !mixer_voices()
		          && pics_idle() && tab3d_pics_idle() && !batch_running();
		for (int have = frame_event(&ev, still); have; have = SDL_PollEvent(&ev)) {
			ImGui_ImplSDL2_ProcessEvent(&ev);
			if (ev.type == SDL_QUIT)
				run = false;
			if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_CLOSE)
				run = false;
			/* A .swf or .aff dropped on the window plays in the Flash tab; a .glb or .gltf opens in
			 * the 3D tab. */
			if (ev.type == SDL_DROPFILE) {
				if (model_file_name(ev.drop.file))
					tab3d_open_file(ev.drop.file);
				else if (flash_open_file(ev.drop.file))
					UI.want_tab = TAB_FLASH;
				else
					ui_status("Drop a .swf or .aff file to play it, or a .glb or .gltf model to see it: %s",
					          base_name(ev.drop.file));
				SDL_free(ev.drop.file);
			}
			/* Moved to another monitor: its GPU and refresh rate, and its scale. */
			if (ev.type == SDL_WINDOWEVENT && (ev.window.event == SDL_WINDOWEVENT_MOVED || ev.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED))
				frame_look(g_window);
			if (!A.shot_path && !A.scale && ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) {
				float s = display_scale(ev.window.data1);
				if (s != CORE.scale) {
					CORE.scale = s;
					style();
				}
			}
		}
		pics_frame();
		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		igNewFrame();
		frame_ui();
		igRender();
		if (fbo)
			p_bind_fb(GL_FRAMEBUFFER, fbo);
		glViewport(0, 0, (int)(io->DisplaySize.x * io->DisplayFramebufferScale.x), (int)(io->DisplaySize.y * io->DisplayFramebufferScale.y));
		glClearColor(0.08f, 0.08f, 0.09f, 1);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(igGetDrawData());
		if (fbo) {
			/* Wait until the thumbnails on screen are made (the Names tab's 3D pictures too) and the
			 * frame stays the same. */
			quiet = pics_idle() && tab3d_pics_idle() ? quiet + 1 : 0;
			if ((UI.frame > 30 && quiet > 20) || UI.frame > 1500) {
				char why[600] = "";
				if (A.view_only) {
					code = tab3d_save_view(A.shot_path, why, sizeof why) ? 0 : 1;
					if (code)
						fprintf(stderr, APP_EXE ": %s\n", why);
				} else {
					code = shot_save(A.w, A.h, A.shot_path) ? 0 : 1;
					if (code)
						fprintf(stderr, APP_EXE ": could not write %s\n", A.shot_path);
				}
				/* A 3D model that did not load or draw: the picture shows why, and the shot fails. */
				if (!code && A.shot_tab == TAB_3D && tab3d_error()[0]) {
					fprintf(stderr, APP_EXE ": %s\n", tab3d_error());
					code = 1;
				}
				run = false;
			}
			p_bind_fb(GL_FRAMEBUFFER, 0);
			SDL_Delay(4);
		} else {
			SDL_GL_SwapWindow(g_window);
			if (SDL_GetWindowFlags(g_window) & SDL_WINDOW_MINIMIZED)
				SDL_Delay(50);
			frame_pace();
		}
	}
	player_close();
	mixer_shutdown();
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	igDestroyContext(NULL);
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(g_window);
	SDL_Quit();
	/* The thumbnail thread may be inside an archive read: leave without waiting for it. */
	_Exit(code);
}

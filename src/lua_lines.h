/* RQ MOD's Lua lines the browser offers to copy, for Rance Quest Magnum. RQ MOD's build checks each
 * rq.* call here against its rq.lua (tools/check_lua_lines.py, meson option rq_lua), so a renamed
 * call fails that build instead of leaving a stale line, and each key of a table given to a call
 * against its parameter's fields. A comment starts with its call and the call's parameters; a part of
 * a line the browser puts together starts with the class its keys belong to; "name: rq.Class" (or
 * "name[*]: rq.Class" for the tables among a table's values) has a table inside a line checked too. */
#ifndef RQB_LUA_LINES_H
#define RQB_LUA_LINES_H

/* rq.image.replace(cg, path) */
#define LUA_CG_REPLACE      "rq.image.replace(%d, \"pictures/%d.png\")"
/* rq.image.flash_bitmap(file, id, path) */
#define LUA_FLASH_BITMAP    "rq.image.flash_bitmap(\"%s\", %d, \"pictures/bitmap_%d.png\")"
/* rq.image.flash_bitmaps(file) */
#define LUA_FLASH_BITMAPS   "rq.image.flash_bitmaps(\"%s\")"
/* rq.sound.play_flash(key, opts) */
#define LUA_FLASH_SOUND     "rq.sound.play_flash(\"%s\", { index = %d })"
/* rq.image.add_flash(key, path): a file of the mod's in the place of one of the game's, or its own */
#define LUA_FLASH_ADD       "rq.image.add_flash(\"%s\", \"flash/%s\")"
/* rq.image.play_flash(key, opts) */
#define LUA_FLASH_PLAY      "rq.image.play_flash(\"%s\", { x = %d, y = %d })"
/* rq.music.replace(no, path) */
#define LUA_MUSIC_REPLACE   "rq.music.replace(%d, \"music/%d.ogg\")"
/* rq.music.play(no) */
#define LUA_MUSIC_PLAY      "rq.music.play(%d)"
/* rq.sound.play(src) */
#define LUA_SOUND_PLAY      "rq.sound.play(%d)"
/* rq.ids.<kind>.<KEY>: a table, not a call */
#define LUA_IDS             "rq.ids.%s.%s"
/* rq.monster.model(def): a model of the game's, for a mod's monster */
#define LUA_MONSTER_MODEL   "rq.monster.model({ id = \"mymod:%s\", base = %d })"
/* rq.battle.start(opts): a fight on one of the game's backgrounds */
#define LUA_BATTLE_BG       "rq.battle.start({ enemies = { 0, rq.ids.monster.COCKROACH, 0 }, background = \"%s\" })"
/* rq.dungeon.place(kind, x, z, opts): a mod's own object, with a prop's look */
#define LUA_PLACE_LOOK      "rq.dungeon.place(\"custom\", x, z, { id = \"mymod:my_object\", look = \"%s\" })"
/* rq.image.texture(texture, picture): a mod's PNG on one of the game's 3D textures, wherever a model
 * draws it */
#define LUA_TEXTURE_PNG     "rq.image.texture(\"%s\", \"textures/%s\")"
/* rq.image.texture(texture, picture): a texture's frames, a PNG each (the items: LUA_TEXTURE_ITEM) */
#define LUA_TEXTURE_LIST    "rq.image.texture(\"%s\", { %s })"
/* a PNG of the mod's, in a list of frames or as a model's own texture */
#define LUA_TEXTURE_ITEM    "\"textures/%s\""
/* rq.monster.model(def): a mod's monster's model with textures of its own (the entries:
 * LUA_MODEL_TEXTURE; textures[*]: rq.TextureColors) */
#define LUA_MONSTER_TEXTURES "rq.monster.model({ id = \"mymod:%s\", base = %d, textures = { %s } })"
/* an entry of rq.monster.model's textures: a texture's name and its picture (LUA_TEXTURE_ITEM, a
 * list of them, or colours: LUA_COLORS) */
#define LUA_MODEL_TEXTURE   "[\"%s\"] = %s"
/* rq.image.texture(texture, picture): colours by numbers on one of the game's 3D textures, wherever
 * a model draws it (the numbers: LUA_COLOR_HUE, LUA_COLOR_SATURATION, LUA_COLOR_LIGHTNESS) */
#define LUA_TEXTURE_COLORS  "rq.image.texture(\"%s\", { %s })"
/* rq.TextureColors: colours by numbers as a value of rq.monster.model's textures (the numbers as
 * for LUA_TEXTURE_COLORS) */
#define LUA_COLORS          "{ %s }"
/* rq.TextureColors: the degrees added to each point's hue */
#define LUA_COLOR_HUE       "hue = %s"
/* rq.TextureColors: the factor on each point's saturation */
#define LUA_COLOR_SATURATION "saturation = %s"
/* rq.TextureColors: the factor on each point's lightness */
#define LUA_COLOR_LIGHTNESS "lightness = %s"
/* rq.monster.model(def): a model of a mod's own from its glTF file in the mod's folder, for a mod's
 * monster (the keys after file: LUA_MODEL_SCALE, LUA_MODEL_MOTIONS) */
#define LUA_MONSTER_FILE    "rq.monster.model({ id = \"mymod:%s\", base = %d, file = \"models/%s\"%s })"
/* rq.ModelDef: the size a model of the mod's own is drawn at */
#define LUA_MODEL_SCALE     ", scale = %s"
/* rq.ModelDef: the file's animation each moment of a fight plays, where it is not the one taken by
 * its name (motions: rq.ModelMotions; the entries: LUA_MODEL_MOTION) */
#define LUA_MODEL_MOTIONS   ", motions = { %s }"
/* rq.ModelMotions: a moment of a fight and the file's animation it plays */
#define LUA_MODEL_MOTION    "%s = \"%s\""
/* rq.dungeon.look(def): a look of a mod's own from its glTF file in the mod's folder, for its objects
 * on a quest's map (the keys after file: LUA_LOOK_MOTIONS) */
#define LUA_DUNGEON_LOOK    "rq.dungeon.look({ id = \"mymod:%s\", file = \"models/%s\"%s })"
/* rq.LookDef: the file's animation the look plays as it stands, where none is named "idle" (motions:
 * rq.LookMotions; the entry: LUA_LOOK_MOTION) */
#define LUA_LOOK_MOTIONS    ", motions = { %s }"
/* rq.LookMotions: the moment and the file's animation it plays */
#define LUA_LOOK_MOTION     "%s = \"%s\""
/* rq.dungeon.figure(def): the party's figure on a quest's map from a mod's glTF file in its folder
 * (the keys after file: LUA_FIGURE_MOTIONS) */
#define LUA_DUNGEON_FIGURE  "rq.dungeon.figure({ id = \"mymod:%s\", file = \"models/%s\"%s })"
/* rq.FigureDef: the file's animations the figure plays as it stands and as it walks, where none has
 * the game's name (motions: rq.FigureMotions; the entries: LUA_FIGURE_MOTION) */
#define LUA_FIGURE_MOTIONS  ", motions = { %s }"
/* rq.FigureMotions: the moment and the file's animation it plays */
#define LUA_FIGURE_MOTION   "%s = \"%s\""
/* rq.dungeon.room(def): a room of a mod's own from its glTF file in the mod's folder, for its quests'
 * maps (the keys after file: LUA_ROOM_START) */
#define LUA_DUNGEON_ROOM    "rq.dungeon.room({ id = \"mymod:%s\", file = \"rooms/%s\"%s })"
/* rq.dungeon.room(def): a room of a mod's own built from a layout of cells (a JSON file in the mod's
 * folder) in one of RQ MOD's skins, for its quests' maps */
#define LUA_DUNGEON_LAYOUT  "rq.dungeon.room({ id = \"mymod:%s\", layout = \"rooms/%s\" })"
/* rq.battle.background(def): a fight background of a mod's own from its glTF file in the mod's folder
 * (the keys after file: LUA_BG_LIGHT, LUA_BG_AMBIENT, LUA_BG_FOG, LUA_BG_COLOR) */
#define LUA_BATTLE_BACKGROUND "rq.battle.background({ id = \"mymod:%s\", file = \"backgrounds/%s\"%s })"
/* rq.BackgroundDef: the sun that lights a fight on it (light: rq.BackgroundLight) */
#define LUA_BG_LIGHT        ", light = { dir = { %s, %s, %s }, color = { %s, %s, %s } }"
/* rq.BackgroundDef: the light on a side turned away from the sun */
#define LUA_BG_AMBIENT      ", ambient = { %s, %s, %s }"
/* rq.BackgroundDef: fog over the fight's 3D (fog: rq.BackgroundFog) */
#define LUA_BG_FOG          ", fog = { near = %s, far = %s, color = { %s, %s, %s } }"
/* rq.BackgroundDef: a colour laid over the fight's 3D view, multiplied unless a mode follows
 * (LUA_BG_MODE) */
#define LUA_BG_COLOR        ", color = { %d, %d, %d%s }"
/* rq.BackgroundColor: how the colour is laid, "add" or "normal" with its alpha (LUA_BG_ALPHA) */
#define LUA_BG_MODE         ", mode = \"%s\"%s"
/* rq.BackgroundColor: how much a colour laid at "normal" covers */
#define LUA_BG_ALPHA        ", alpha = %d"
/* rq.battle.effect(def): a 3D effect of a mod's own from its effect file (JSON) in the mod's folder */
#define LUA_BATTLE_EFFECT   "rq.battle.effect({ id = \"mymod:%s\", file = \"effects/%s\" })"
/* rq.battle.play_effect(id, opts): the effect played in a fight on the enemy at a place (opts:
 * rq.EffectPlay; the key after on: LUA_FX_BONE) */
#define LUA_PLAY_EFFECT_ON  "rq.battle.play_effect(\"mymod:%s\", { on = %d%s })"
/* rq.EffectPlay: the bone the effect's places named "" are on */
#define LUA_FX_BONE         ", bone = \"%s\""
/* rq.battle.play_effect(id, opts): the effect played in a fight at a point, in metres (opts:
 * rq.EffectPlay) */
#define LUA_PLAY_EFFECT_AT  "rq.battle.play_effect(\"mymod:%s\", { at = { %s, %s, %s } })"
/* rq.battle.start(opts): a fight of the game's on a mod's background, by its id */
#define LUA_BATTLE_ON_BG    "rq.battle.start({ enemies = { 0, rq.ids.monster.COCKROACH, 0 }, background = \"mymod:%s\" })"
/* rq.RoomDef: the cell the party starts on, where the file has no empty named start (start:
 * rq.RoomStart) */
#define LUA_ROOM_START      ", start = { x = %d, z = %d, facing = \"%c\" }"
/* rq.QuestMap: a quest's map's areas, its first one an area of a line below (rq.QuestArea's keys:
 * LUA_AREA_ROOM, LUA_AREA_STOCK, LUA_AREA_FIXED) */
#define LUA_MAP_AREA        "areas = { [1] = { %s } }"
/* rq.QuestArea: an area on a room of the mod's own (rq.dungeon.room's id), with the exits its room
 * has (LUA_AREA_EXITS) */
#define LUA_AREA_ROOM       "room = \"mymod:%s\"%s"
/* rq.QuestArea: the area's exits, letters among N, S, E and W */
#define LUA_AREA_EXITS      ", exits = \"%s\""
/* rq.QuestArea: an area on one of the game's stock rooms: its tileset (a name of rq.ids.map_kind) and
 * its number */
#define LUA_AREA_STOCK      "tileset = rq.ids.map_kind.%s, room = %d"
/* rq.QuestArea: an area on one of the game's fixed maps, with the exits it has (LUA_AREA_EXITS) */
#define LUA_AREA_FIXED      "fixed = %d%s"

#endif

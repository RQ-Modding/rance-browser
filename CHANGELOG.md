# Changelog

Each version, newest first. A version in RQ MOD's package is named in RQ MOD's own CHANGELOG.

## 1.5.0 (not released)

A model or a room of a mod's own opened and checked as RQ MOD reads it, the game's models read back
so, and the export's files kept whole through Blender; the game's tables in the Data tab and Rance
Quest's scenes in the Events tab, read from its code, each scene written as a scene file of RQ MOD's
to start from.

- **A model of a mod's own** (a `.glb`, or a `.gltf` with its files beside it) opens in the 3D tab:
  **Open a model file (.glb, .gltf)...** at the top of the list, a file dropped on the window, or its
  path on the command line. A copy of RQ MOD's reader reads it and the copy of its renderer draws it,
  as RQ MOD will draw it, with every animation of the file. On the right: each error RQ MOD finds in
  red (it refuses the file) and each note in grey (it loads, with something left out), what the model
  holds, the animation each moment of a fight plays (by default the one named as the game names the
  motion, `taiki`, `kougeki`, `daikougeki`, `damage`, or ending in `_` and that name; each can be
  picked, and a missing big attack plays the attack), the game monster it is based on, which stands
  beside it on a fight background as a fight of three sets them, its size, and RQ MOD's lines for a
  monster of a mod's own, for the look of a mod's objects on a quest's map (`rq.dungeon.look`,
  RQ MOD 2.73.0: the animation it plays as it stands named when RQ MOD would not take one by
  itself) and for the party's figure on a quest's map (`rq.dungeon.figure`: the idle and the walk,
  `taiki` and `aruki` as the game names them, named when the file has none so named). The file is
  read again when it changes on disk, on the same animation.
- **`--check-model FILE`** prints the same check, `--out` writes it as JSON, and the exit code is 3
  when RQ MOD would refuse the file; its lines "as a monster", "as a look" and "as the figure"
  (`monster`, `look` and `figure` in the JSON) say what each moment plays by default, or what is
  missing for a monster or the figure (a look needs no animation). With the game found it also
  draws the model through every frame of each animation, then in a fight. **`--animations-for MODEL`**
  (a game model's folder, `Kind/folder` or a monster's model number) reads the file as an animations
  file for that game model, as RQ MOD 2.73.0 reads one for `rq.monster.model`'s `animations`: the
  bones it moves of the game model's (`animations_for` in the JSON), what each moment plays, and the
  game model drawn with the file's moves.
  **`--shot 3d --model FILE`** draws a model file: `--motion`
  takes one of its animations or a moment (`idle`, `attack`, `big_attack`, `damage`, `none`), `--base`
  the game monster beside it (`none`: alone) and `--model-scale` its size.
- **A room of a mod's own** (RQ MOD 2.74.0's `rq.dungeon.room`) opens in the 3D tab the same way: a
  file in a folder named `rooms`, or with a walk mesh (a mesh named `walk` or `collision`), is read
  as a room's file, and **Read it as a room** on the right reads a file the other way. The view draws
  the room with its floor cells (the 50 by 50 of 4 m whose middle is over the walk mesh: green where
  the start reaches them across the walk mesh's edges, orange where it does not), its markers on
  their cells (the start's arrow, the exits' letters with a dot on the cell the party arrives on, the
  spots' numbers, the wide spots' rings), the walk mesh's lines, and Rance's figure on the start,
  facing as the start faces, for the size. **From above** looks straight down with north at the top;
  **Map camera** shows the room as the game's camera on a quest's map does, on the party at the
  start (35 m away, 52 degrees down, 60 degrees across). The mouse names the cell under it, its
  height, what stands on it, and where it lies in Blender. On the right: RQ MOD's errors and notes
  for the room (its walk mesh's and its markers', as `rq.dungeon.room` checks them), its walk mesh's
  triangles and points (with the points welded and the triangles of no area left out), its floor
  cells and those the start reaches, each marker's cell, then the `rq.dungeon.room` line and an area
  of a quest's map on the room. A file with no start gets a start in its line, on the floor cell
  nearest the middle of the floor, and the view's reach is from there.
- **The game's rooms give a Lua line**: each map number the game loads a room by that a mod's quest
  map takes, as an area's `tileset` and `room` (the stock rooms: `mapA_news01` is the Cave's 201) or
  its `fixed` map with the exits it has.
- **`--check-model FILE --room`** reads the file as a room's file: its lines "as a room" (`room` in the
  JSON) give its walk mesh, its floor cells and those the start reaches, each marker's cell (an exit
  with the cell the party arrives on), the start the line gives when the file has none, and the Lua
  line; the exit code is 3 when RQ MOD would refuse the room. With the game found, it draws the room
  from above with its cells and markers, with each floor cell named back by the mouse's own look-up
  (`cells_picked` and `cells_shown` in `drawn`), then by the map's camera with Rance on the start.
  Without `--room`, a file with a walk mesh gets a line saying so. **`--shot 3d --model FILE --room`**
  draws a room's file from above, north at the top, with its cells, markers and Rance;
  **`--map-camera`** by the game's camera on a quest's map.
- The check decodes each picture of a model file, as RQ MOD decodes it when the model loads: one that
  does not decode is a note (RQ MOD draws its material's colour in its place), where opening a file
  reads only the pictures' headers. The reader's messages are clearer for a file of another kind
  ("not glTF", where it said its JSON does not read) and for a count or an index past its data
  (where it said the file is cut off).
- **`--roundtrip DIR`** (with `--select`, `--kind` or `--all`): each model written by the export and
  read back by a copy of RQ MOD's reader of a mod's model (`src/core/3d/rq_glb.c`, on cgltf), then
  compared with the game's own model as the engine loads it: its meshes, points, normals, UVs,
  colours, weights, bones, materials and pictures, every animation's poses, and both drawn at rest
  and posed. `DIR\roundtrip.json` reports each model; one that differs keeps its file and its
  drawings (the game's, the file's, the pixels that differ in red). **`--from FROM`** reads each
  model's file from FROM as another program wrote it again (Blender) and compares by what such a
  program keeps: meshes and bones by their names (two bones of one name by the bone each is under),
  triangles by their places, the posed skin instead of the binds, colours kept in bytes, and the
  normals and weights Blender makes again (on a triangle of no area; a weight under 1e-4 left out
  and shared among the others). With `--from`, each file is also read as an animations file for the
  game model, as RQ MOD 2.73.0 reads one for `rq.monster.model`'s `animations` (the game's own mesh
  and bones with the file's animations, a bone found by the game's name), and each of the game's
  motions compared with the file's animation of its name, every bone on every frame (`moves` in
  `roundtrip.json`).
  For a room, both read its walk mesh as RQ MOD 2.74.0 does (its points closer than a millimetre
  welded, its triangles of no area left out) and compare it with the game's own welded so: each
  triangle's neighbours and the edges where the floor ends, by their places, and the links the weld
  makes and loses against the game's (`walk`); and each room is read as a mod's room, taken or
  refused with RQ MOD's errors and notes, with its floor cells (`room`).
- **The export keeps what Blender changes**, so a file Blender opens and exports again reads back
  as the game's model: each mesh's place in the game's draw order (`rq_order`, as Blender sorts
  meshes by name), the normal map also by its picture's name (`rq_normal_map`: Blender's importer
  leaves an unlit material's normal map out and keeps its picture), and each animation's key times
  on the float at or past the frame (Blender took a last key at 125.99999 for one before frame 126
  and dropped the frame).
- **A material cut by an alpha map of its own** is written as the game draws it: glTF's MASK on the
  map's red at the shader's 0.1 when what the map keeps is solid (an alpha of 0.75 or more in every
  picture of the material, its texture frames too), else BLEND with the map's cut baked into the
  picture's alpha and `rq_cut` at 0.1, which RQ MOD's reader draws with the opaque meshes, cut
  there, as the game draws the leaves of its trees. Before, the cut was baked into the alpha and
  written as MASK at 0.5 or BLEND, which a mod's model would have drawn among the blended meshes.
- The release zip carries cgltf's MIT notice (`licenses/cgltf/LICENSE`); CREDITS.md names cgltf 1.15
  and the copy of RQ MOD's reader.
- **The 3D library builds a room from a layout of cells** (RQ MOD 2.75.0's `rq.dungeon.room` with a
  `layout`) with a copy of RQ MOD's builder on the player's game files, and checks it as RQ MOD
  checks one at its call (`rb3d_layout_check`), for RQ Map Editor, which takes the library.
- **A layout of cells opens in the 3D tab** (a `.json` with `skin` and `cells`; **Open a model, room
  or effect file...**, a file dropped on the window, or its path on the command line;
  **Read it as a layout** for a file of another name): built by the builder's copy from the player's
  pictures and props and checked as `rq.dungeon.room` checks a layout, then read as a room, with
  RQ MOD's errors and notes, the room drawn with its cells, markers and Rance, what the builder made
  (**The layout**: the skin and its pictures, the floor cells and tiles, walls, top and triangles,
  props, heights, rough walls, water, drops and stream, and its check's time) and the
  `rq.dungeon.room` line with `layout`. **`--check-model FILE.json`** (or **`--layout`** for any file)
  prints the same, "as a layout" (`layout` in the JSON), and draws the room; **`--shot 3d --model
  FILE.json`** draws it.
- **A layout's room exported for Blender:** **Export the room for Blender (.glb)...** on the right and
  **`--check-model FILE.json --export-room OUT.glb`** write the room the builder makes with the game's
  pictures read from the player's copy (as PNG in the file) and its markers as empties named as a
  room's file names them (`start.N`, `exit.E`, `spot01`, `wide1`), so a creator can model a room of
  their own on it in Blender and give it to `rq.dungeon.room`'s `file`. The file says it holds the
  game's own pictures and is for its maker's own use, never for a mod's release (its asset's
  `copyright` and `extras`, its scene's `extras`), and the program says so when it writes one.
  `--export-room` reads the file back as a room's file and compares it with the layout's room (its
  floor cells and those reached, heights, walk mesh, meshes, start, exits and spots) and both drawn
  from above; on the 21 `news01` layouts of the 13 skins every one came back the same, pixel for
  pixel, and each taken by Blender 5.2.4 and 4.2.23 and exported again (4.2 leaves out the light
  map, as its importer does for a second picture it does not use). The 3D library gives it as
  `rb3d_layout_export` and `rb3d_layout_export_bytes`, and the reader's copy gives a picture's
  pixels decoded as RQ MOD draws them (`rq_glb_image`, copied from RQ MOD).
- **The game's stock rooms beside their layouts:** a stock room of RQ MOD's skins (each tileset's ten:
  `mapE_news01` and the Castle's nine others, Malgrid's, the Building's, the Cave's...) has **In
  RQ MOD's skins** on the right. **Beside it, built by RQ MOD** reads the room as a layout of cells
  (`rb3d_room_layout`: its floor cells from its walk mesh, each triangle on the cell under its middle;
  in its own skin or another of its family each cell's floor tile by the square of the skin's picture
  its floor takes, the Castle's carpet as patches, its torches, windows, doors, pillars, plants and
  posters on the walls their boxes back onto, the Building's doors, shutters and graffiti from its
  wall squares; a natural skin's floor its default, its rocks and trees scattered by RQ MOD; in a skin
  of another family the cells alone; a start on the floor cell nearest the middle) and draws the
  room RQ MOD builds from it beside the game's, by one camera (`rb3d_view_share_box`, now in the
  library's header). The list takes any of the 13 skins, **With its props** leaves them out, and
  **Save the layout (.json)...** saves it to start a room from. **`--shot 3d --select ROOM --skin
  NAME|own`** draws the two, `--view-only` saving the two frames side by side, and **`--layout-of`**
  writes a room's layout (`OUT.json --select NAME`) or each of the 130 (`DIR --all`), `--no-props`
  without its props. On the 130 stock rooms the layouts are the Test Lab's, cell for cell, tile for
  tile and prop for prop. Costs: a room read in 1.0 to 5.2 ms and built and checked in 2.3 to 9.7 ms
  (each skin's `news01`), then loaded in the second view, when it is
  picked; while it is shown, a second view of the first's size drawn each frame; nothing when it is
  off.
- **The room view is the 3D library's** (`rb3d_view_room_load`, `rb3d_view_room_show`), so RQ Map
  Editor draws a room as the 3D tab does: the room loaded as RQ MOD loads a mod's room, its cells
  and markers over it, and Rance on the start. For a program that builds a room again after each
  change, the builder's calls can keep the game's pictures (`rb3d_layout_game_kept`: each decoded at
  the first load that asks for it, a copy at each load after; `rb3d_layout_check_with` builds with
  them), and `rb3d_room_cells` reads a game room's floor cells from its walk mesh, as RQ MOD finds a
  room's floor. The 3D tab draws as before.
- **The builder's copy takes a natural skin's walls by hand**, as RQ MOD 2.75.0 does: a layout's
  `rough` (how much the walls vary, 0 straight on the cells' sides to 2), `seed` (another draw of the
  layout) and `corners` (a corner of the floor's outline placed by hand, checked as the draw is), and
  `rq_layout_corners` gives each corner of the outline as the builder drew it, for RQ Map Editor's
  handles. A layout without them builds as before, byte for byte.
- **The builder's copy reads a skin of a mod's own**, as RQ MOD 2.75.0 does: a layout's `skin` as a
  skin file's path from the mod's folder (`"skins/crypt.json"`), which takes one of the 13 skins as
  its base and gives a picture of squares, floor tiles, walls, light and props of its own models in
  their place, read through the host's new `mod_file` call (`struct rq_layout_game`). The
  converter's copy also gives whether a picture of a file has alpha (`rq_glb_picture_alpha`). A
  layout on one of the 13 builds as before, byte for byte.
- **A layout on a skin file of its mod's**: the 3D tab finds the layout's mod by the `mod.json` in a
  folder above it (or in the current folder, for a path given from it) and reads the skin file and
  its picture and models from that folder, as RQ MOD's sandbox reads them (`rb3d_layout_mod_folder`,
  `rb3d_mod_folder_of`); **The layout** names the skin file, its base and whose picture it is. A layout outside any mod's folder that names a skin file is
  refused, saying no folder above it holds a `mod.json`.
- **A skin file opens alone** (a `.json` with `base` and no `cells`, from a mod's folder): drawn in a
  room of samples the builder makes in it (each floor tile in a block of 2 by 2 cells in a hall, each
  prop once against the walls, standing and on the top; its stairs and a wall's prop wider than a
  cell left out, and said so), with **The skin file** on the right: its base and the rules it keeps,
  its picture with its size and grid, its floor tiles and how each is laid, its props (the base's
  kept and its own models' meshes), and its picture with a grid over it, each square the room is
  drawn with outlined and named under the mouse (`floors.moss`, `walls.middle`, `top`), and the
  `"skin"` line a layout names it by. **`--check-model skins/crypt.json`** prints it "as a skin file"
  (`skin` in the JSON: its base, picture, grid, floor tiles, props and squares) and ends with 3 when
  RQ MOD refuses it, with its words; **`--shot 3d --model skins/crypt.json`** draws it. The builder's
  copy reads a skin file alone and gives its tiles, props and squares (`rq_layout_read_skin`,
  `rq_layout_own`, `rq_layout_own_picture`, `rq_layout_own_floor`, `rq_layout_own_prop`,
  `rq_layout_squares`, copied from RQ MOD, which never calls them). Costs: a skin file read and its
  room of samples built and checked in 2.8 to 4.1 ms; its picture made a texture once a change.
- **A fight background of a mod's own** (RQ MOD 2.76.0's `rq.battle.background`) opens in the 3D tab:
  a file in a folder named `backgrounds`, or any with **Read it as a fight background**. It is read
  as RQ MOD reads one and checked by the fight's camera and places as RQ MOD checks one (the
  converter's copy has RQ MOD's `rq_glb_background_check`: refused when every point lies behind the
  camera; notes for each of the monsters' five places with no floor within 0.5 m of 0 m under it, for
  triangles past the view's end at 50 m, and for bones and animations, which a background does not
  play), drawn by the fight's camera in the fight's view of 1024 by 378 with a monster on each of
  the five places (the Cockroach, or one picked; at its own size, turned as its place turns it,
  playing its idle, casting its shadow) and a ring on each place, green with a floor under it, red
  without. On the right, its places, then its light, ambient, fog and colour as its Lua line gives
  them, drawn as RQ MOD draws them in a fight (the light and ambient lighting the lit materials
  half-Lambert, the fog linear from the camera, the colour laid over the view by the fight camera:
  multiplied, added or at its alpha), and the `rq.battle.background` line with them and a fight on
  it. The file is read again when it changes.
- **The game's fight backgrounds by the fight camera** have their row's colour laid over the view, as
  the game lays it (the castle's, the waterway's, the dungeon's, the castle passage's and the night
  forest's multiplied 180, 200, 230; underwater's added 0, 20, 35), with **Its colour** to see the
  background without it, and the five monsters too (**Monsters**: the Cockroach, or one picked; a
  monster on one of them keeps its fight of one). The 3D library's `rb3d_view_crowd`,
  `rb3d_view_fight_look`, `rb3d_fight_look_of` and `rb3d_view_set_places`; `rb3d_model`'s
  `bg_color` and `bg_filter` from `BattleBackground.acx`.
- **`--check-model FILE --background`** reads the file as a fight background: each place's floor, the
  notes, the `rq.battle.background` line (`background` in the JSON, `read_as` `"background"`), and
  with the game it is drawn by the fight's camera, then with the Cockroach on its places; exit 3 when
  RQ MOD refuses it. **`--shot 3d --model FILE --background`** draws it so, with **`--monster N`**
  (`none`: no monster; also on one of the game's backgrounds), its look as the line gives it
  (**`--light X,Y,Z[,R,G,B]`**, **`--ambient R,G,B`**, **`--fog NEAR,FAR,R,G,B`**, **`--color
  R,G,B[,MODE[,ALPHA]]`**) and **`--no-places`**. The Cave's, the Forest's and the castle's exports
  given back as a background are drawn as the game's own, pixel for pixel (the castle's with its row's
  colour given as `--color`). Costs: nothing for a monster or a room; on a background, the five
  monsters drawn (none with **Monsters** off), a ring a place and one quad over the view for a colour.
- **A monster's attack effects** (Rance Quest): the 3D tab names the Flash files a game monster's
  model plays as it attacks, as the game's effect table gives them (**Its attack effects**: the
  attack's, the big attack's, a skill's for the three models the game's code gives one), each at the
  monster or over the screen, and a mod's model file its base's (**Its base's attack effects**, with
  RQ MOD 2.76.0's `rq.monster.model`'s `effects` for its own); each is a button that opens the file in
  the Flash tab. The table comes from RQ MOD's `data/ids/effects.tsv` (`games/rq-ids` when built
  alone), and `--check` finds each of its 105 names in the game's Flash files (`effect_models`,
  `effects` and `effects_not_in_game` in the JSON's `names`). Costs: a table of 3 KB read when a game
  opens.
- **An effect file of a mod's own** (RQ MOD 2.77.0's `rq.battle.effect`: a `.json` of objects, its
  pictures and models beside it) opens in the 3D tab: **Open a model, room or effect file...**, a file
  dropped on the window, or its path on the command line (a `.json` whose top level has `objects`
  and no `cells` or `base`, or one in a folder named `effects`). A copy of RQ MOD's reader
  (`src/core/3d/rq_effect.c`) reads and checks it, its files read from its mod's folder (the folder
  above it with a `mod.json`) with RQ MOD's words, and the copy of the engine's particle code plays
  it on the monster shown in a fight, as RQ MOD plays it: on the Cockroach on the Cave's background by
  the fight's camera when the model shown is no monster. On the right: each error and note, what it
  holds (its objects, billboards, models, shakes, particles, pictures and frames), a slider over its
  frames with **Play** and **Pause**, **From its start** and **Again** (played again a moment after
  its end), the bone its places named `""` are on (the model's bones, those the file names marked; a
  bone it names that the model lacks said) or **At a point**, and the `rq.battle.effect` and
  `rq.battle.play_effect` lines. A shake moves the 3D view as it moves the fight's. The file is read
  again when it changes.
- **`--check-model FILE.json`** reads an effect file so (`read_as` `"effect"`, `effect` in the JSON:
  its counts, frames and bones), and with the game plays it on the Cockroach in a fight, every frame
  drawn (`drawn`: the frames, the bone, the build's time); exit 3 when RQ MOD refuses it.
  **`--shot 3d --effect FILE.json`** draws it on the model picked (the Cockroach by default, in a
  fight on `bgA_00_douk` by the fight's camera) at **`--frame N`** (its middle by default), with
  **`--bone NAME`** for its places named `""` or **`--at X,Y,Z`** at a point. The 3D library's
  `rb3d_view_effect`, `rb3d_view_effect_drop`, `rb3d_view_effect_range`, `rb3d_view_effect_frame`,
  `rb3d_view_effect_seek` and `rb3d_view_bones`. Costs: nothing without an effect; the Lab's effects
  read and checked in under a millisecond, built in 0.1 to 0.8 ms when the model loads.
- **The Data tab: the game's tables** as rows and columns. Each block of an `.ex` file (Rance 01's
  and 03's, and the one in Rance 03's sound archive: tables, lists, trees by their paths, a file's
  single values together), each `.acx` file of the game's `Data` folder (Rance Quest's and Rance
  VI's) and Rance Quest's `MonsterInfo.txt` (its 3D monsters, a row each, their motions as columns),
  read with libsys4 as the game reads them, by the rance_core library's `data.c`
  (`data_read`, `data_find`, `data_cell`, `data_link`, `data_save_tsv`). On the left the tables by
  their file, the ones with a title first, with a search over their names; in the middle the table
  with a search over its cells and a column sorted by a click on its title (numbers as numbers, then
  the other way, then the file's order), its rows clipped; on the right the row picked, each cell
  whole with its pictures larger. A cell that names one of the game's files shows it and opens it in
  its tab: a CG by its name in the archive (with the archive's own prefix, Rance 03's `trim_` and
  Rance 01's `_`, or the one the profile gives) or by its number, a track, a voice, a 3D model's
  folder (`data_has_model`) with its picture too (`tab3d_folder_pic`, as the Names tab's
  `tab3d_model_pic` draws a monster: a monster or a map's prop alone on its first frame, a room from
  above at an angle, a fight background by the fight's camera). **Save the table (.tsv)...** saves it, or the rows a search keeps in
  the order shown, as UTF-8 TSV with the columns' names first; **Save all the tables...** each into a
  folder per file. Every table appears for every game; a game with none says so.
- **The profiles name the tables** (`games/README.md`): `table` (an English title), `columns` and
  `column` (titles for the columns, as an `.acx` names none: the game's own fields, in English, for
  Rance Quest's and Rance VI's; and links: `cg`, `cgname`, `cgname=PREFIX`, `cgname+COLUMN` for the
  CG mode's base name and its numbers, `music`, `voice`, `3d=KIND`) and `name` (the files a column
  names get another column's text: Rance 01's and 03's monsters, characters, items, skills, chips,
  places, backgrounds, standing pictures and name tags in the CGs tab, as "Helmanian Infantry:
  monster", their music in the Music tab, and who says each of Rance 03's 1,266 system voices and
  what in the Voices tab). The audio tabs show and search by that name (`audio_entry`'s `label`).
- **`--table NAME --out FILE.tsv`** saves a table for a script, **`--table list`** prints the tables
  with their counts, **`--shot data [--select N|NAME] [--search TEXT]`** draws the tab, and
  `--check`'s JSON has `data`: the files, tables, rows, the cells that name a file and those that find
  it, each table's, and the cells of another type than their column's (Rance 03 has 247, which
  libsys4 warns about; they are counted and its warnings kept off). A profile line about a table or
  a column the game lacks fails the check.
- Costs of the Data tab: nothing until it opens, unless the profile names files from the tables
  (Rance 01 and 03, read when the game opens: 5.6 ms and 59 to 83 ms); otherwise read when the tab
  first opens (Rance Quest 13.4 ms, Rance VI 9.3, Sengoku Rance 2.2, Rance 02 0.6). A search over
  the largest table (Rance 03's 17,913 voices' loops) 2.1 ms at each change of its text, a sort 10
  to 21 ms at a click, a frame of the table 0.03 to 0.12 ms (its rows clipped; 0.9 to 2.5 ms on the
  first frame of a table, its columns measured). A 3D folder's picture is drawn once, when its row
  first shows, and kept (16 KB a picture in the list, 100 KB the row's): at 64 by 64, a monster in 3
  to 19 ms, a map's prop in 0.4 to 2.3, a room in 11 to 36, a fight background in 4 to 88, the row's
  at 160 by 160 in 39 to 66 ms; about 12 ms of them a frame, so a first scroll over rooms or
  backgrounds runs a few frames at 26 to 88 ms for about half a second.
- **The game's code as tables.** The rance_core library's `code.c` reads the game's `.ain` with
  libsys4 when the Data tab first opens and walks its code once, keeping each call of the game's
  functions with the arguments it is given: the stack of values the code pushes followed instruction
  by instruction by libsys4's table (a call taking its function's parameters, a reference two
  slots), a constant pushed, converted (`ITOLI`, `ITOF`, `ITOB`, `FTOI`) or negated kept as the
  number, a local the code has just given a number (`iis = 100;`) as that number until it changes or
  a jump lands there (a declaration's first 0 aside), a local a block tests (`if (no == 348)`,
  `SH_IF_LOC_NE_IMM`, `if (!x)`, a `switch` case up to the next case or the switch's end) as the
  block's number inside it, a value the code works out as `(code)`, never a wrong number; and each
  number or text a function returns inside a block. **All functions**, under the tables, lists each
  function called, most calls first, and each that answers so (`NAME (returns)`), with the tables'
  search; one picked becomes a table (`code_table`): a row a call, the numbers of up to three blocks
  it is in by their variables' names (left out where a parameter always gives the number), a column
  a parameter named as the `.ain` declares it (a reference by its variable), `called from`. Every
  game has it: Rance Quest 239,841 calls of 11,795 functions, Rance VI 174,082, Sengoku Rance
  206,248, Rance 01 69,065, Rance 02 19,588, Rance 03 141,376, no instruction unknown; Sengoku
  Rance and Rance 02, with no table files, open on it.
- **Rance Quest's data from its code**: its profile's 24 tables of `RanceQuest.ain`, each column
  titled in English: Monsters (`Ｃ敵登録１`, with each 3D model's picture), Monster lines, Items
  (`Ｉ生成／データ１` joined with `Ｉ生成／データ０`'s picture, price, level and classes), Skills
  physical, magic, support, special, abilities and passive, Characters (with their names, from
  `キャラ固有番号文字列`'s answers, and their faces' CGs), Character names, Faces, Character lines,
  Quests (joined with `Ｑ名前`'s names), Quest texts, Enemy groups and their names, Trivia, Music
  played and Music names (each track opening in the Music tab), the backgrounds, event CGs and
  standing pictures its scenes show, and the room layouts (`mapd`). Checked against RQ MOD's names by
  number and name: 347 monsters, 304 items, 486 skills, 85 characters and 199 quests the same; the
  rest the game registers otherwise (the Billboards by a range of numbers, the Zethan soldiers by
  one block for four, the Data-less Ghost for any other number, character 2 with no name). 6,017 of
  6,022 cells that name a file find it.
- The profiles' **`join`** line (`games/README.md`): another table's columns beside a table of the
  code's, from the call in the same function and block, or by a key column with filters (`fg=0`),
  placed after the key or the column `after=` names; the **`hide`** line (a table of the code's
  without its columns that say nothing, a variable every call passes); the **`model`** link (a 3D model by its number, opening it in the 3D tab with its picture in the
  cell and the row); a link's cell of a table of the code's that holds a variable or `(code)` names
  no file.
- **`--table functions`** prints each function with its calls or answers; `--table list` and
  `--check`'s `data.code` the walk's counts (an `.ain` that does not read, or an instruction the
  walk does not know, fails the check); `--table NAME` and `--shot data --select NAME` take a
  function's name.
- Costs of the code: nothing until the Data tab opens (Rance 01's and 03's tables read when the game
  opens do not read it). Rance Quest's `.ain` read and walked in 56 to 77 ms, its 24 tables made in
  about 13 more (its Data tab's first opening 84 to 107 ms in all, 13 before); the other games 8 to
  80 ms.
  The calls and their arguments kept: 14.1 MB for Rance Quest (1.3 to 12.9 for the others), the
  `.ain`'s code freed after the walk; the program's peak 51 MB against 18 at `--table list`. A table
  made when picked: the largest, `A`'s 72,989 calls, about 35 ms. All functions' list clipped; its
  search over 12,531 names 2.5 to 3.4 ms at a change of its text.
- **The Events tab: the game's scenes**, read from its code, for Rance Quest. Each function that
  opens the message window (a call of the command the profile's `scene` lines mark `begin`, Rance
  Quest's `ADVON`) is a scene: 1,323 of them, listed by their names' first part (`カオル` >
  `出会い`) with their pages. A search finds the scenes whose name has the text or in which someone
  whose name plate has it speaks ("Kaoru"), and every line of every page that has it, with its scene
  and page; a line picked opens its scene at that page, marked. A scene shows its steps in the order
  the game runs them: each page with its number, the speaker's face (its CG) and name plate (the
  name the call gives, or the face's from `顔登録`), or "Narration", and its lines as the game breaks
  them; the pictures it puts up with their thumbnails, opening in the CGs tab; music and sounds with
  ▶ on the mixer (■ stops the music); a choice's rows and the variable its answer goes into; the
  game's other calls with their arguments; and the code around them as the code writes it: a test
  with its branches indented, `&&` and `||`, a `for` or `while` loop, `continue` and `break`, a
  switch and its cases, a value worked out (`c ? a : b`, a text's `%`), an assignment, `x++`. A
  statement it cannot read would be a `code` line, never a guess: none in Rance Quest's. Above the
  steps: the source file, the pages and lines, and the functions that start the scene, one that is a
  scene opening it; **Copy the scene as text**. The steps of a long scene are measured once at the
  view's width, then only those in view are drawn. Nothing is written.
- The reader (`rance_core`'s `scenes.c`): `code.c` keeps each scene's code when it reads the `.ain`
  (3.1 MB for Rance Quest's); a scene is walked with a stack of values instruction by instruction by
  libsys4's table and a stack of blocks, read back into `if`, `else`, loops, switches and cases from
  the jumps the compiler writes. Checked against a decompile of the game's code: the tests, elses,
  loops, switches, cases, breaks and continues of 1,313 of the 1,322 scenes it has the same; the 9
  others the same code written another way (two cases on one line, the last case's `break` left out,
  a backward `goto` read as a loop's `continue`). An older build of Rance Quest's code, which writes
  some uses of texts with shorthands of their own (`SH_S_ASSIGN_STR0`, `SH_LOCAL_S_REF`,
  `SH_LOCALSREF_EQ_STR0` and the like), reads whole too.
- The profiles' **`scene`** line (`games/README.md`): a scene command of the game's code, the step
  it is (`begin`, `say`, `think`, `narrate`, `wait`, `show`, `br`, `text`, `plate`, `choice_row`, or
  any other), its arguments' roles (`face`, `name`, `cg`, `background`, `track`, `sound` and others)
  and options (`page`, `hide_face`, `paper`); Rance Quest's profile names 49 of its commands.
- **`--scene NAME`** prints a scene as text (its callers, then a line a step), `--scene list` a line a
  scene (its name, file, pages and lines), `--scene all` every scene read with its steps counted by
  kind, the calls the profile does not name, most first, and the statements not read (`--out`);
  `--shot events` takes `--select N|NAME` and `--search TEXT`. `--check`'s `events`: Rance Quest's
  1,323 scenes, 63,509 pages, 77,907 lines and 152,952 steps, 4,470 pictures and 1,850 of 1,851
  tracks and sounds found, 327 faces that speak (321 with a plate), none not read, and the first 20
  files the scenes name that the game lacks (`not_found`); an instruction the reader does not follow
  fails the check.
- Costs of the Events tab: nothing until it opens. The game's code read as for the Data tab (56 to
  77 ms, once for both), then the list of scenes in 4.8 to 7.3 ms, with each line's speaker; 3.4 MB
  kept. A scene read when picked in 0.05 to 5.3 ms (every scene in 55 ms). A search over the 77,907
  lines 6 to 15 ms at each change of its text. A frame of the largest scene (`クエスト処理／基本`,
  6,921 steps) 4.1 ms the first time, measuring each step, then 0.05 to 0.1 ms.
- **A game scene as a scene file of RQ MOD's**: **Export as a scene file...** in the Events tab, beside
  Copy, writes the scene picked as RQ MOD plays a mod's scene files, to start one of one's own from,
  in RQ Scene Editor's layout (named `game-scene-NNNN.json` by its place, as the editor's file names
  take letters, digits, `-` and `_`). A run of pages of one face is one `say` (`think`, `narrate`)
  with its pages in a list, each with the game's line breaks; `セリフ２` a `say` with `hide_face`; the
  window's frames `page`; the pictures with their effect and time, the music and sounds with their
  numbers (a track a variable holds, as the area's music, a note); a choice with its rows (a row the
  code adds under a test with that `if`), its place, the variable its answer goes into and the steps
  the game takes on each answer (the tests on it after the choice, or a switch on it); a test on the
  party (`ＰＴＡ有無／固有`), an item (`Ｉ有無`), a cleared quest (`クリア確認`), a chance
  (`RAND(n) < m`) or a scene seen (`EV`) as that condition, `&&`, `||` and `!` as `all`, `any` and
  `not`, any other test as a value Play can give (`game_value_1`, its code in a note above it); a text
  the code works out as `{game_text_1}`; a switch as a test a case, a case that runs into the next
  with the next's steps, the default after them; a loop's steps once, under its test, a `break` or
  `continue` a `goto` past it; `EV(name, 1)` and `(name, 0)` as `flag` and `unflag`; a call of the
  game's with plain arguments as a `cmd` step (its `bool` parameters as `true` and `false`), a call of
  a command the file has with the file's defaults as that step; and what a scene file cannot do as a
  note with the game's code. Left out: the seen test at the start (a file has `once`), the window's
  opening and closing, the game's log. The file's first note says that its text and pictures are
  the game's, for one's own use, to learn from or rewrite: a mod ships its own work. Then a note
  when it has `cmd` steps (some change the save) and one naming the values Play can give with their
  code. The export is `rance_core`'s (`scene_export.c`, the layout's writer `scene_file.c`), so RQ
  Scene Editor's **New from a game scene...** writes the same file.
- **`--export-scene NAME [--out FILE.json]`** writes one scene so, **`--export-scenes DIR`** each, with
  `DIR\scenes.tsv` (each file's scene, pages, steps, `cmd` steps, notes, values and the steps left
  out). Rance Quest's 1,323 scenes: 63,783 pages (one twice, a case the game runs into the next),
  86,408 steps, 5,545 `cmd`, 10,381 notes, 822 values, 5,512 steps left out; each read by RQ Scene
  Editor's `--check --strict` with the game's names, none that RQ MOD would not play, none not in the
  editor's layout, the warnings of 81 each a `{game_text_N}` the file's note names.
- Costs of the export: nothing until it is asked for. A scene written in 0.01 to 17.3 ms (the largest,
  `クエスト処理／基本`), every scene in 399 ms.
- **The answers of the game's code for RQ Scene Editor** (`rance_core`'s `answers.c`): what a function
  gives back for each value of its first parameter, the constants it assigns to its reference
  parameters and the one it returns in each `if (no == N)` block or each case of a switch on it,
  read on a stack of values when the code is read, so both ways the compiler writes an assignment to
  a reference parameter read the same. The profiles' `answers FUNCTION ROLE` line names them: Rance
  Quest's world map places (`世界地図データ取得`, `places`: 40, each with its name and point) and its
  faces' beeps (`メッセージ効果音番号`, `beeps`: the default and 145 faces with their own sound and
  waits). With the name plates from `顔登録`'s calls, these are what RQ Scene Editor read from the code
  itself: the same in both builds of Rance Quest's code, where the editor's own reader had read the
  newer build's places as x 2 and found no beeps. `--scene answers` prints them; `--check`'s `events`
  counts them (`world_places`, `beeps_known`, `faces_with_own_beeps`). Costs: 0.04 to 0.05 ms when the
  code is read, nothing kept but the rows.
- The library's mixer plays a sound file's bytes over what plays (`mixer_file`: WAV, OGG, FLAC, Opus
  or MP3), for RQ Scene Editor's Play of a mod's sound files, which RQ MOD 2.78.0's `rq.sound.add`
  gives a sound number in the game. Nothing changes in Rance Browser's own tabs.
- The library's layout of a scene file knows RQ MOD's steps `credits` (2.79.0), `fight` and `item`
  (2.82.0), writing each step's kind first, and a line's `voice` and an item's `place` and `fanfare`
  in their places among a step's keys; a `credits` step had been written with its `into` first. The
  game scenes' exports are the same bytes, as they have none of these.
- The library's layout of a scene file knows RQ MOD 2.83.0's step `camera`, with its kind first and
  a release's `ms` after `wait`.
- The 3D renderer's copies are RQ MOD 2.87.0's, which can draw the 3D wider for a wide game window;
  the browser's views are never drawn wider (`gfx_wide_3d_plan` answers no), so they draw as before.
- **The game's text for a translation** (`rance_core`'s `lang.c`, for RQ Scene Editor's Translate
  mode): Rance Quest's lines and the texts its code shows, keyed as RQ MOD 2.90.0's language packs
  key them. The game's `.ain` is read again as the game holds it (not turned into UTF-8 first) and
  walked by a copy of RQ MOD's own walk of the code's texts (`rq_texts_walk.c`, in `COPIES`), so a
  key is the one RQ MOD gives: FNV-1a 64 of the English in the game's Shift JIS, a line under the
  function that holds it, a text where the code shows it. Each scene (a function holding lines) with
  its lines, page, face and what is left to do, each shown text with its places and the places that
  use it as a name; `lang_game_bytes` gives a text in the game's bytes through a copy of RQ MOD's
  added letters (`rq_letters.c`, in `COPIES`), naming the first character the game cannot hold.
  `scenes_set_text` reads a scene's steps with other texts in its lines' places (a translation's), so
  a page and an export show them. Costs: nothing until asked; the game's text read in 76 to 85 ms,
  about 32 MB kept. Rance Browser's own tabs do not use it.
- **Fewer frames, and a word when another GPU shows them.** Windows draws an OpenGL program on its
  main display's GPU, wherever its window goes, so on a monitor another GPU drives every frame is
  copied from one GPU to the other: on a laptop whose main display is on an external GPU, 2.2 ms a
  frame to the laptop's own panel against 0.3 ms on the main display. The window drew as many frames
  as it could, about 290 a second where VSync is not held, and sent each one across, so on that
  panel it showed and answered with long delays. Now a window draws 60 frames a second at most (its
  monitor's refresh rate when lower), and a still one two a second: the Flash and 3D tabs, a sound
  playing, pictures still being made and tables being saved keep it drawing. The status line says
  **Frames copied between GPUs** when the window's monitor is another GPU's, its tip naming both
  GPUs with the advice RQ MOD's log gives: on a monitor of the GPU that draws nothing is copied, or
  that monitor can be made Windows' main display. `rance_core`'s `frame.c` does it for RQ Scene
  Editor and RQ Map Editor too (`frame_event`, `frame_pace`, `frame_look`, `frame_copied`).
  `--display N` opens the window, or a `--shot`, on monitor N.

## 1.4.1 (not released)

- The release zip carries cJSON's MIT notice (`licenses/cJSON/LICENSE`, from the top of
  `src/core/cJSON.c`), as it carries every other library's; before, only CREDITS.md named cJSON.
- Built with MSYS2's UCRT64 since 1.3.0, which did not say so: the exe uses Windows' Universal C
  Runtime (`ucrtbase.dll`), which Windows 10 and 11 have (Windows 7 and 8.1 with Microsoft's update
  for it).

## 1.4.0 (2026-11-23)

Four more games with profiles: Sengoku Rance, Rance 01, Rance 02 and Rance 03, each with English
labels for its CG groups. The newer games' archives are read by their folders, Rance 03's music is
found in its sound archive with each track's loop, and voices have a tab of their own.

- **The newer games' folders** (Rance 01 and 03): their archives name each file by a path whose
  folders are split by a full-width slash (`イベント／...`), which the browser now reads as folders, as
  it reads `\` and `/`. Each CG goes in its first folder (Rance 03's 12, Rance 01's 13), and a CG
  named in words is listed by its name after that folder instead of the folder's name alone. The
  sounds of such an archive are listed by their names in words, in their folders, and **Save as
  OGG...** names the file as the archive does.
- **Rance 03's music:** the game keeps its music and its sounds in one archive (`Sound.afa`) with a
  table of the tracks and their loops in it (`timemap_sound2.ex`). The Music tab lists the table's
  50 tracks, each with its loop, in a folder by its kind (ADV, ダンジョン, 戦闘...); the Sounds tab
  the other 268. A game with such an archive and no table gets the folder `音楽` ("music") as its
  music.
- **Voices** (a new tab, after Sounds): the game's voice archive (`<game>Voice.afa`, Rance 03's
  17,913), each voice by its file's number, in a folder per thousand, with the player and **Save as
  OGG...**. A folder box above the list, as on the Music and Sounds tabs, which now have one too
  when their files have folders.
- **The profiles:** `games/Rance7.tsv` (Sengoku Rance), `rance02.tsv`, `Rance01.tsv` and
  `Rance03.tsv`, each with the game's title and labels for its CG groups, made by looking at the
  pictures: number ranges for Sengoku Rance and Rance 02, the archive's folders for Rance 01 and 03.
- **On the command line:** `--shot voices`; `--check` reads the first, middle and last voice of each
  folder, and its report gains `voices`.
- **The copy of RQ MOD's 3D renderer** follows RQ MOD 2.65.3, which draws the 3D with the game's
  anti-aliasing when the game's 3D setting asks for it, and 2.66.1, which filters the models'
  textures as the game's Texture Filtering asks (point sampling, bilinear, or anisotropic 4X, 8X or
  16X), and 2.66.2, which sizes the shadow map and softens the shadow's edge as the game's shadow
  settings ask, and smooths the edges of shapes cut out of their pictures under anti-aliasing, and
  2.67.0, which can draw the game window's 3D at the window's own size. The browser's views keep
  anti-aliasing off, the textures bilinear and medium shadows on a map of 512, and are drawn at their
  own size, so nothing they draw changes.

## 1.3.0 (2026-11-22)

Rance Quest's 3D textures as RQ MOD changes them: a model's textures listed as RQ MOD lists them, a
PNG or colours by numbers tried on one and drawn as the game would draw them, and each texture's UV
map.

- **Its textures** (the 3D tab) lists what the model's materials use, in the model's order, as RQ
  MOD's `rq.image.textures` does: each texture's name, the maps it is used as (colour, alpha, light,
  normal, specular), its size, whether it has alpha, its frames (a texture the game animates, as
  `face.png`, `face[1].png`...), "its own alpha map" where a material cuts the picture by its own red,
  and "not in the folder" for a name the archive lacks. A picture opens in the 3D textures tab; the
  folder's other pictures, which no material names, are shown under the list.
- **Save as PNG...** saves the game's picture, **Save the UV map...** the triangles the model draws
  with that file: white lines over a faint fill, see-through elsewhere, at the picture's size, to lay
  over it in a paint program (drawn without a window, the same bytes each time; a light map's by the
  light UVs).
- **Try a PNG...** puts a PNG on the texture and loads the model again, keeping the camera, the motion
  and the fight: drawn as RQ MOD's engine draws a mod's picture, read by a copy of its PNG reader and
  given the game's alpha kind (a solid PNG on a see-through texture keeps the game's holes). A
  texture with frames takes a PNG per frame, picked together and taken in their names' order (frame2
  before frame10), the order shown under it. A file RQ MOD would refuse is refused under its row with
  RQ MOD's own words (not a PNG, too large, cut off, a frame's name, a count other than the game's).
  **The game's** takes the try away; another model starts with none. A file gone or broken at a later
  load, or when the model is exported, draws the game's picture, each file said once in the status
  line (several at once on one line), as the engine logs each. Two tried PNGs of one name from two
  folders, which the lines would name as one file, are pointed out under the lines.
- **Colours...** on a colour texture opens three sliders, hue (-360 to 360 degrees), saturation and
  lightness (factors, 0 to 4), and loads the model again when one is let go: the game's own picture,
  each frame, turned in HSL by RQ MOD's own rule, as `rq.image.texture`'s `{ hue = ... }` does (grey,
  white and black stay grey). **Every colour texture: Colours...**, above the rows, puts the same
  numbers on each colour texture of the model, as `rq.monster.model`'s `textures["*"]`; a texture
  tried by its name keeps its own try. Colours on another kind of texture, and `*` on a model with
  no colour texture or given a PNG, are refused, as RQ MOD refuses them.
- **The Lua lines** follow the tries: `rq.image.texture` for every model that draws each texture (its
  frames as a list, colours as `{ hue = 200, saturation = 1.5 }`, the numbers not at their defaults),
  and for a monster's folder `rq.monster.model` with `textures`, a model of the mod's own (colours on
  every colour texture as `["*"] = { ... }`, which `rq.image.texture` does not take: there, a line per
  texture); each PNG named in the mod's `textures` folder. The 3D textures tab shows the
  `rq.image.texture` line of a picture a model draws (a frame's as the list on its base), and says so
  of a picture no model draws by its name (a build without the 3D view says neither).
- **The export** writes a tried PNG or tried colours as the engine draws them, each frame its own
  picture, and the game's alpha maps as before.
- **On the command line:** `--texture NAME=FILE.png[,FILE2.png,...]` and `--colors
  NAME=HUE[,SATURATION[,LIGHTNESS]]` (`*` as NAME: every colour texture), 64 of them in all, with
  `--shot 3d` and with `--export` of one model, checked before any window opens (a refusal exits 1
  with RQ MOD's text); `--view-only`, for `--shot 3d` to save the 3D view's frame alone; `--uv-map
  NAME OUT.png` and `--save-texture NAME OUT.png` with `--select MODEL`, without a window; `--decode
  FILE.png OUT.rgba` (RQ MOD's reader) and `--decode-libsys4`, the raw pixels for a check, and
  `--recolor FILE.png OUT.rgba HUE,SATURATION,LIGHTNESS`, the same turned by RQ MOD's colours. Exit
  codes stay 0, 1 and 2.
- **`--check`** also draws the UV map of every texture of every model and counts its triangles against
  the renderer's meshes, and tries a PNG of its own on the Cockroach, deletes it and loads the model
  again (the game's picture, the warning once). The report's `3d` gains `draw.uv_maps` and `tries`.
- **The copies** of RQ MOD's code gain its PNG reader (`src/core/rq_pixels.c`) and its rules for a
  mod's picture on a 3D texture (`src/core/3d/rq_textures.c`), with the renderer's `model.c` and
  `3d_internal.h` as RQ MOD changed them; `src/core/COPIES` names them. libpng is linked in for the
  reader as well as through libsys4.

## 1.2.0 (not released)

Rance Quest's 3D models: a tab that draws them as the game draws them, and each one as a glTF file
for Blender.

- **The 3D models tab.** The models of `Data\ReignData.red`: the monsters and figures, the rooms, the
  fight backgrounds and the props, by kind, each by its folder and the game's name (a monster's with
  the English names of the monsters that wear it), with a search over them. Each one is drawn by a
  copy of RQ MOD's 3D renderer, so as the game draws it: its textures and light maps, its outline,
  its texture animations. Left drag turns the camera, right drag moves it, the wheel comes closer;
  the camera frames the model through its whole motion. **Outline** and **Light map** turn the
  game's off; **Bones** and **Walk mesh** draw the skeleton and the floor a room's characters walk
  on; the view lies over black, white or squares.
- **Motions** at the game's 30 frames a second: a monster's motions as a fight plays them, by the
  game's monster table ("攻撃 · gokiburi_kougeki · 1 to 21, once"), a prop's as a map shows it, each
  motion file of the folder whole, or the rest pose. Play and Pause (Space), a frame back or on (Comma
  and Period), a slider over the frames and the speed, as in the Flash tab.
- **In a fight.** A monster stands on one of the game's 40 fight backgrounds, where a fight puts it,
  at its size, with its shadow on the ground (**Shadow**) and, with **Fight camera**, seen through
  the fight's camera.
- **The right side:** the model's facts (its version, meshes, triangles, bones, motions), its
  textures, each opening the 3D textures tab at it, and RQ MOD's Lua lines (`rq.monster.model` for a
  monster's model, `rq.battle.start`'s `background`, `rq.dungeon.place`'s `look`). **Save this frame
  as PNG...** saves the view at its size, see-through where nothing is drawn.
- **Export the model as glTF (.glb)...** writes the model as one glTF binary file: its meshes, its
  textures (as PNG, inside the file), its materials (the game's alpha tests and blending as glTF's,
  each one's choice said in words where glTF cannot do both), its skeleton and each point's weights
  (the four largest, as the game uses), each motion as an animation named by its file, a room's walk
  mesh as an object of its own, and what glTF has no place for as properties named `rq_*`: the game's
  names, its motions' frames as the game plays them, a material's flags, light map and frames. The
  points' colours are written as a glTF reader reads them, and each mesh's UVs are moved by whole
  squares onto their picture (the game keeps most a square away, and its textures repeat, so the
  model draws the same). A file is written under another name and takes its own once whole.
- **`--export`** writes one model (`--select`), a kind's (`--kind chara,map,bg,etc`) or every one
  (`--all`), to a folder with `export.json`: what each file holds and points of each model as the
  renderer places them, to check the files against in another program.
- **The Names tab** shows each monster's 3D model as its picture, with **Open in the 3D tab**.
- **`--shot 3d`** draws the 3D tab: `--select` takes a model's folder, `Kind/folder` or a monster's
  model number, with `--motion`, `--frame`, `--fight`, `--fight-camera`, `--walk` and `--bones`.
- **`--check`** reads every 3D model and the files beside it (motions, texture animations,
  materials), draws each model through each of its motions, plays the game's motions as a fight
  does, stands each monster on a fight background with its shadow, and exports a room and a monster,
  checking that the view draws the same after. The report adds `3d`: the counts, and the gaps the
  game's own files hold (five motion files the engine refuses, as their bones are not the model's).
- **The 3D renderer** is the library `rance_3d` (`src/core/3d`), apart from `rance_core`, so a program
  that takes `rance_core` takes no 3D code: a copy of RQ MOD's engine's (`src/core/COPIES` names each
  file), on cglm 0.9.7 (MIT), which meson fetches from its wrap. The meson option `3d` (`auto`) builds
  it; the releases build with `-D3d=enabled`, and cglm's license is in the zip. A fatal error inside
  the renderer drops that model, not the program. The tab needs OpenGL 3.1; with less it says so, and
  the other tabs work.

## 1.1.0 (not released)

The Flash tab plays a file as Rance Quest's engine plays it, and says whether the game would play it
at all.

- **The player.** A Flash file plays in the Flash tab as RQ MOD's engine plays it: its frames at the
  game's 30 a second (Rance Quest plays every Flash file at 30, whatever the file says; another game's
  at the file's own rate), its actions (stop, play, gotoFrame), its sounds at their frames over each
  other, its blend modes and colour changes, each frame drawn with OpenGL as the engine draws it.
  Play and Pause (Space), the first and the last frame, a frame back or on (Comma and Period), a
  slider over the frames, Loop, Sounds, the speed (1, 1/2, 1/4, 1/10), what lies under it (squares,
  black or white) and the zoom. **Its pictures** shows the bitmaps' grid as before.
- **What the game makes of it.** Every file is checked by RQ MOD's rules, the engine's reader's and
  its player's: the game plays it, plays it with warnings, would not play it, or cannot read it. Each
  problem and warning comes with its frame, its tag and what to do. Then what the file is: its
  container and version, size, frames and length at the game's rate, its pictures (and how many have
  soft edges), shapes, sprites and sounds, how often the sounds start, its blend modes, colour changes
  and jumps. A file the game would not play is not played here either.
- **A file from disk.** **Open a .swf or .aff file...** above the list, a file dropped on the window,
  or its path on the command line: a mod's own animation is checked and played before it goes into a
  mod, with RQ MOD's Lua lines for it (`rq.image.add_flash`, `rq.image.play_flash`). A game file gets
  the line that replaces it with a file of the same size (the game places it by its size) and the one
  that plays it.
- **Save this frame as PNG...** saves the frame shown, its see-through kept.
- **Soft edges as drawn.** A Flash picture's colours are stored multiplied by its alpha where it has
  soft edges; they are divided back as RQ MOD's engine now does, so glows and soft edges show and save
  brighter, as drawn. 1.0.1 showed them darker than the game's art.
- **`--check`** checks every Flash file by the engine's rules and plays each one to its last frame and
  back to its first. The report adds `plays`, `with_warnings`, `played`, `back_to_first`,
  `frames_played`, `sounds_started`, `jumps` and `most_objects`; a file the rules refuse, or one that
  does not reach its end, fails the check.
- **`--shot flash`** takes `--frame N` (the frame, from 1), `--file PATH` (a file from disk) and
  `--select NAME` (a file by its name; a name the game does not have fails the shot instead of drawing
  the first file).
- **The library** (`rance_core`) adds the mixer, several sounds at once and music with its fades
  (from RQ Scene Editor), and the Flash player (`fplay_*` in `core.h`), which draws into a texture any
  Dear ImGui window shows. With them come RQ MOD's Flash checker (`swf_check.c`, a copy of the
  engine's) and the engine's fixes to the Flash reader: a tag it does not know, a file cut short, an
  empty sprite or a length past the file's end no longer close the program.

## 1.0.1 (2026-11-20)

The readers as a library, for another program to share; nothing changes in the window.

- **`rance_core`.** What reads a game (the profiles, the game folder, the CGs, the Flash files, the
  music and sounds, the other pictures, RQ MOD's names, the thumbnails and the player) moved to
  `src/core` and builds as a static library, described by `src/core/core.h`. The program links it.
  Another program takes it as `subproject('rance-browser').get_variable('rance_core_dep')`, with
  cimgui in it; RQ MOD's coming scene editor is the first.
- The readers no longer reach into the window: the program gives them the display's scale and where
  their messages go (`CORE`), and the thumbnails count their own frames.
- **The licenses of libvorbis and LAME in the zip** (`licenses/libvorbis`, `licenses/lame`): both are
  linked in through libsndfile, and MSYS2 installs no license file for them, so the repository
  carries them. 1.0.0's zip lacked both.
- **An icon of its own**, on the exe in Explorer, on the window and in the taskbar
  (`res/rance-browser.png`, made into `res/rance-browser.ico`).

## 1.0.0 (2026-11-16)

Rance Browser: RQ MOD's file browser in a repository of its own, and for more games than Rance Quest
Magnum.

- **The name.** RQ Browser (`rq-browser.exe`) is now Rance Browser (`rance-browser.exe`), with a
  version of its own. Its settings file is `rance-browser.json`; an `rq-browser.json` beside it is
  read when it is the only one.
- **Any System 4 game.** The game is found from its ini (`System40.ini` or `AliceStart.ini`): the
  code file's name gives the archives' names, as the engine finds them. CGs in `.afa` or in the `.ald`
  volumes A to Z, music and sounds in `.ald` or `.afa`, the Flash files, the 3D textures. A game
  without a profile opens marked "not tested".
- **Profiles** (`games/*.tsv`, built in): a game's title, whether it was checked, labels for its CG
  folders or number ranges, its font, and pictures that take their see-through from a mask.
- **Rance VI - Collapse of Zeth** (MangaGamer's release), tested: 8,944 CGs in 20 labelled groups
  (WebP, JPEG and PMS), the battle effects with their masks, 47 tracks with their loops (the `.bgi`'s
  older five-number lines), 770 sounds, 136 pictures of its `.alk` files and 4,462 textures of its 38
  dungeons (`dungeondata.dlf`).
- **New tabs,** shown when the game has the files: **Other pictures** (`.alk`) and **Dungeon
  textures** (`.dlf`). A tab the game has no files for is hidden.
- **Open another game...** at the bottom starts the program again on another folder.
- **The window's font:** the game's own when its profile names one, else Segoe UI, with Windows'
  Japanese font for Japanese names.
- **`--shot ... --grid`** draws the picture grid; `--select N` in the CGs tab takes the next number the
  game has.
- **RQ MOD's parts stay Rance Quest's:** the Names tab and the Lua lines show for Rance Quest Magnum
  only. Inside RQ MOD's build the names and `rq.lua` are the loader's own (meson options `rq_ids_dir`
  and `rq_lua`); built alone, the copy in `games/rq-ids`.
- **Fixed:** in the grid, a picture picked from the command line or the Names tab is brought into
  view (the list on the left took the request first). The details show a picture's size and format in
  the grid too.

## Before 1.0.0: RQ Browser, in RQ MOD

- **RQ MOD 2.52.1:** the Names tab read a kind's rows with the last kind's list now and then, which
  could close the program when the kind changed.
- **RQ MOD 2.43.0:** RQ Browser, a window over Rance Quest Magnum's files: CGs, Flash files, music,
  sounds, 3D textures and RQ MOD's names, with the Lua line for each.

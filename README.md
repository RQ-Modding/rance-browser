# Rance Browser

<img width="1920" height="1020" alt="image" src="https://github.com/user-attachments/assets/57e9454a-48ce-4995-a33e-8c70f4307eca" />


A window over the files of AliceSoft's System 4 games, for players, wiki writers and mod creators.
Point it at a game you own and it lists the game's CGs, Flash animations, 3D models, music, sounds
and other pictures. You can look at each one, play it, and save it as PNG or OGG, or a 3D model as a
glTF file for Blender. It reads the game's archives without changing them and needs neither the game
running nor anything installed.

It began as RQ Browser, the file browser of [RQ MOD](https://github.com/RQ-Modding/RQ-Mod) (a mod
loader for Rance Quest Magnum), and RQ MOD's package carries it too.

Rance Browser is a fan project. It is not made or endorsed by AliceSoft or MangaGamer, and it
contains nothing of their games: it reads the copy on your own computer.

## Games

| Game | State |
| --- | --- |
| Rance Quest Magnum | Tested. Also shows RQ MOD's names for characters, items and music, and the Lua line a mod uses for each file. |
| Rance VI - Collapse of Zeth (MangaGamer's English release) | Tested. |
| Sengoku Rance | Tested. |
| Rance 01: Quest for Hikari | Tested. Its tables, with English names for its music, monsters, chips and places. |
| Rance 02: The Rebellious Maidens | Tested. |
| Rance 03: Leazas Kanraku | Tested. Its music with each track's loop, its voices, and its tables, with English names for its music, system voices (who says what), monsters, characters, items and skills. |
| Other System 4 games (Rance IX, Rance X, and AliceSoft's other System 4 games) | Open, marked **not tested**: the browser finds their files by the rules every System 4 game follows, but nobody has checked them yet. Some kinds of file may be missing or read wrong. |

Games on older engines (System 3 and before: Rance 1 to 5D, Kichikuou Rance) do not open.

`games/README.md` says how a game becomes tested.

## What it shows

Each tab appears when the game has that kind of file.

| Tab | What | Where the game keeps it |
| --- | --- | --- |
| **CGs** | Every picture of the CG archive by its number: characters, scenes, backgrounds, the interface, effects. A grid or one at a time, with zoom. | `<game>CG.afa`, or `<game>GA.ald` to `<game>GZ.ald` |
| **Flash** | The game's Flash animations (Rance Quest's battle effects, marks and cut-ins), played as the game plays them, with what the game makes of each file and the pictures and sounds inside it. A `.swf` or `.aff` from disk too. | `<game>AFF.afa` |
| **3D models** | Rance Quest's 3D models (its monsters and figures, rooms, fight backgrounds and props), drawn as the game draws them, with their motions; a monster on one of the game's fight backgrounds with its shadow. Each one exports as a glTF file (`.glb`). A model of a mod's own (`.glb`, `.gltf`) opens there too, drawn and checked as RQ MOD reads it, and an effect file of a mod's own plays on a monster in a fight. | `Data\ReignData.red` |
| **Music** | The tracks, with a player that loops each one where the game does. | `<game>BA.ald` or `.afa`, with the `.bgi`; or `Sound.afa` with its table of tracks (Rance 03) |
| **Sounds** | The sound effects. | `<game>WA.ald`, `WA.afa` or `Sound.afa` |
| **Voices** | The voices, by number (Rance 03's). | `<game>Voice.afa` |
| **3D textures** | The textures of the 3D models (Rance Quest), with RQ MOD's line that changes one. | `Data\ReignData.red` |
| **Other pictures** | Pictures kept in `.alk` files (Rance VI's event pictures, the AliceSoft logo). | `*.alk` |
| **Dungeon textures** | Each dungeon's walls, floors, ceilings, stairs, doors, sky and light maps (Rance VI). | a `.dlf` file |
| **Names** | Rance Quest only: RQ MOD's names, with a picture where one is known (a monster's is its 3D model, which opens in the 3D tab). | built in |
| **Data** | The game's tables as rows and columns: monsters, items, skills, cards, dungeons, music, the CG mode (Rance 01 and 03), fight backgrounds, rooms and map objects (Rance Quest), characters and actions (Rance VI); Rance Quest's monsters, items, skills, characters and quests from its code; every game's functions with their calls. A cell that names a picture, a track, a voice or a 3D model shows it and opens it in its tab. Each table saves as TSV. | `<game>.ex`, `Data\*.acx`, `Data\MonsterInfo.txt` in `ReignData.red`, `<game>.ain` |
| **Events** | Rance Quest's scenes, read from its code: each page with the speaker's face and name and its lines, the pictures, music and sounds it puts up, a choice's rows, the tests around them; a search over the names, the speakers and the text. | `<game>.ain` |

Every picture saves as PNG, alone or all the ones a search shows at once. Music and sounds save as the
OGG the game stores. A picture whose see-through is kept in a separate mask (Rance VI's battle
effects) shows and saves with that mask, so its see-through parts stay see-through.

## Using it

1. Download `RanceBrowser-<version>-windows.zip` from the
   [Releases](https://github.com/RQ-Modding/rance-browser/releases) page and unzip it anywhere.
2. Run `rance-browser.exe` and pick the game's folder (the one with `System40.ini` or
   `AliceStart.ini`). It remembers the folder; **Open another game...** at the bottom switches.

It also finds the game without asking when it sits in the game's folder, or in a folder inside it
(RQ MOD puts it in `xsystem4\`).

- **Keys:** Up and Down (or Left and Right) step through a list, Page Up and Page Down by ten, Home
  and End to its ends; Space plays or pauses a track, a sound or a Flash file; Comma and Period step
  a Flash file a frame back or on.
- **Search:** a number, a part of a file name, or a group's name.
- **Groups:** the box above each list. For a game with a profile, the CGs' groups have English labels
  (Rance VI's "Standing pictures", "Scene CGs", "Backgrounds"...); otherwise they are the archive's own
  folders or ranges of a thousand numbers. Music, sounds and voices have the archive's folders when
  it has some (Rance 03's), and voices a folder per thousand.

Nothing is written into the game's folder. The program keeps a small `rance-browser.json` beside
itself, with the last game folder and the last folder you saved into.

### Flash files

The Flash tab plays a file as [RQ MOD](https://github.com/RQ-Modding/RQ-Mod)'s engine plays it: the
frames, the actions (stop, play, gotoFrame), the sounds at their frames, the blend modes and the colour
changes. Rance Quest plays every Flash file at 30 frames a second, whatever the file says, and so does
the tab; another game's files play at their own rate.

On the right, **What the game makes of it** checks the file by RQ MOD's rules: whether the game plays
it, plays it with warnings, or would not play it (the engine closes on some files), each problem with
its frame, its tag and what to do. A file the game would not play is not played here either.

**Open a .swf or .aff file...** above the list, or a file dropped on the window, opens a file from
disk: a mod's own animation, made with RQ MOD's `rqmod-aff`, can be checked and watched before it goes
into a mod. **Save this frame as PNG...** saves the frame shown.

### 3D models

The 3D tab draws Rance Quest's models with a copy of RQ MOD's 3D renderer, so a model looks as it does
in the game: its textures and light maps, its outline, and its motions at the game's 30 frames a
second. A monster plays the motions a fight plays it with, by the game's own table; every motion file
of its folder also plays whole. Left drag turns the camera, right drag moves it, the wheel comes
closer. **Bones** and **Walk mesh** draw the skeleton and the floor a room's characters walk on. A
monster can stand on one of the game's fight backgrounds, with its shadow and, with **Fight camera**,
seen as a fight sees it. **Save this frame as PNG...** saves the view, see-through where nothing is
drawn.

**Its textures**, on the right, lists the textures the model's materials use, as RQ MOD lists them:
each one's maps (colour, alpha, light...), size, alpha and frames. **Save as PNG...** saves the game's
picture and **Save the UV map...** the triangles the model draws with it, white on see-through at the
picture's size, to paint over. **Try a PNG...** draws a PNG of yours on the model as RQ MOD would
(a texture with frames takes one per frame, picked together, in their names' order), keeping the
camera and the motion; a file RQ MOD would refuse is refused there, in RQ MOD's words, and **The
game's** takes the try away. **Colours...** turns the game's own picture by three numbers, hue,
saturation and lightness, as RQ MOD's colours by numbers do, and loads the model again when a slider
is let go; **Every colour texture: Colours...** puts them on each colour texture of the model. For Rance Quest the Lua lines follow: `rq.image.texture` for every model
that draws the texture, and `rq.monster.model` with `textures` for a monster of a mod's own. The 3D
textures tab shows the `rq.image.texture` line of each picture a model draws. RQ MOD's guide
[A monster in new colours](https://rq-modding.github.io/rq-modding-docs/guide/model-textures) paints
one, step by step.

**Export the model as glTF (.glb)...** saves the model for Blender and other 3D programs: its meshes,
its textures (as PNG, inside the file), its materials, its skeleton and each point's weights, each
motion as an animation, a room's walk mesh as an object of its own, and what glTF has no place for as
properties named `rq_*`. RQ MOD's guide
[Game models in Blender](https://rq-modding.github.io/rq-modding-docs/guide/game-models) opens one.

**Open a model, room or effect file...**, at the top of the list, or a file dropped on
the window, shows a model of a mod's own as RQ MOD draws it: read by a copy of RQ MOD's reader and drawn by its
renderer, with every animation of the file. On the right, what RQ MOD says of the file: each error in
red (RQ MOD refuses the file, and says why and where) and each note in grey (it loads, with something
left out, such as a shape key or a metallic picture the game has no use for), then what the model
holds. **As a monster** gives the animation each moment of a fight plays: by default the one named as
the game names the motion (`taiki` idle, `kougeki` attack, `daikougeki` big attack, `damage`), or
ending in `_` and that name (`slime_taiki`); a fight with no big attack plays the attack. Below them,
the game monster the model is based on, which stands beside it on a fight background as a fight of
three sets them, so the two sizes compare, and the model's size, then RQ MOD's line that makes it a
monster of a mod's own. The file is read again when it changes on disk, so a model exported again
from Blender shows at once, on the same animation.

A room of a mod's own (RQ MOD's `rq.dungeon.room`) opens the same way: a file in a folder named
`rooms`, or with a walk mesh (a mesh named `walk` or `collision`), is read as a room's file, and
**Read it as a room** reads a file the other way. The room is drawn with its floor cells, the 50 by
50 cells of 4 m whose middle is over the walk mesh (**Cells**: green where the start reaches them,
orange where it does not), its markers on their cells (**Markers**: the start's arrow, the exits'
letters with a dot where the party arrives, the spots' numbers, the wide spots' rings) and Rance's
figure on the start for the size (**Rance**). **From above** looks straight down, north at the top;
**Map camera** looks as the game's camera on a quest's map does, on the party at the start. The
mouse names the cell under it. On the right: what RQ MOD says of the room, its walk mesh, its floor
cells and each marker's cell, then the `rq.dungeon.room` line and an area of a quest's map on the
room. A game room gives the line of an area on it, when a mod's quest map takes it: a stock room's
`tileset` and `room`, or a fixed map's `fixed`. RQ MOD's guide
[A room of your own](https://rq-modding.github.io/rq-modding-docs/guide/mod-rooms) makes one.

A room's layout of cells (RQ MOD's `rq.dungeon.room` with a `layout`: a `.json` with `skin` and
`cells`, as RQ Map Editor writes one) opens the same way, or **Read it as a layout** on the right: a
copy of RQ MOD's builder builds it from your copy's pictures and props as RQ MOD builds it at its
call, checks it as RQ MOD does, and draws the room with its cells, markers and Rance. On the right,
RQ MOD's errors and notes, what the builder made (its skin, floor tiles, walls and top, props,
heights, rough walls, water, cliffs) and the `rq.dungeon.room` line. **Export the room for Blender
(.glb)...** writes the room it builds as a `.glb` with its walk mesh and its markers as empties
(`start.N`, `exit.E`, `spot01`...), to model a room of your own on it in Blender: the file holds the
game's own pictures from your copy, so it is for your own use, never for a mod's release (the file
says so in its properties).

A layout on a skin file of its mod's (`"skin": "skins/crypt.json"`, RQ MOD's skin of a mod's own)
is read from the layout's mod: the folder above it with a `mod.json`. A skin file itself (a `.json`
with `base` and no `cells`) opens the same way, drawn in a room of samples the builder makes in it:
each floor tile in a block of 2 by 2 cells, each prop once. On the right, **The skin file**: its base
and the rules it keeps, its picture and grid, its floor tiles, its props (the base's it keeps and its
own models' meshes), and its picture with each square the room is drawn with outlined, the mouse
naming what each square draws (`floors.moss`, `walls.middle`, `top`), then the `"skin"` line a layout
names it by.

A fight background of a mod's own (RQ MOD's `rq.battle.background`) opens the same way: a file in a
folder named `backgrounds`, or any with **Read it as a fight background**. It is drawn as a fight
sees it, by the fight's camera in the fight's view of 1024 by 378, with a monster on each of the
five places (**Monsters**: the Cockroach, or one picked from the list beside it) and a ring on each
place (**Places**): green where a floor lies under it, red where a monster would stand on air. On
the right, what RQ MOD says of the file (refused when the camera sees none of it; notes for a place
with no floor, for triangles past the view's end at 50 m, for bones and animations, which a
background does not play), its places, then its light, ambient, fog and colour, drawn as RQ MOD
draws them in a fight, and the `rq.battle.background` line with them. The game's own backgrounds
seen by the fight camera have their row's colour laid over the view, as the game lays it (**Its
colour**), and the five monsters too.

An effect file of a mod's own (RQ MOD's `rq.battle.effect`: a `.json` of objects, in a folder named
`effects` or with `objects` at its top) opens the same way and plays on the monster shown in a fight,
as RQ MOD plays it (on the Cockroach on the Cave's background when the model shown is no monster). On
the right, what RQ MOD says of the file and what it holds, a slider over its frames with **Play**,
**From its start** and **Again**, the bone its places named `""` are on or **At a point**, and the
`rq.battle.effect` and `rq.battle.play_effect` lines.

A game room that is one of the stock rooms RQ MOD's skins are measured on (`mapE_news01` and the
Castle's nine others, each tileset's ten) has **In RQ MOD's skins** on the right: **Beside it, built
by RQ MOD** reads its cells as a layout (its floor cells from its walk mesh, each cell's floor tile,
its torches, windows, doors, pillars, plants and posters on their walls) and draws the room RQ MOD
builds from it beside the game's, by one camera. The list picks the skin (in another skin of the
room's family it keeps its tiles and props, in any other its cells alone; a natural skin's rocks and
trees are scattered by RQ MOD), and **Save the layout (.json)...** saves the layout to start a room
of your own from in RQ Map Editor.

The tab needs OpenGL 3.1; on a PC with less it says so, and the other tabs work. It shows when the
game has Rance Quest's 3D files.

### The game's tables

The **Data** tab lists the game's tables by the file that holds them: each block of an `.ex` file
(Rance 01's and 03's, and the one in Rance 03's sound archive), each `.acx` file in the game's
`Data` folder (Rance Quest's fight backgrounds, rooms, map objects and billboards; Rance VI's
characters, enemies and their actions) and Rance Quest's `MonsterInfo.txt` (its 3D monsters and
their motions). The ones a creator looks for first have English titles; an `.acx` names no column,
so the profile gives its columns the names of the game's own fields, in English.

A game's code is read too (`<game>.ain`, once, when the tab first opens): each call of its functions
with the arguments it is given. Rance Quest writes its data so, a function called once per monster,
item, skill, character or quest, and its profile makes those calls tables under `RanceQuest.ain`:
Monsters (with their 3D models), Monster lines, Items (with their pictures and prices), six of Skills,
Characters (with their names and faces), Character names, Faces, Character lines, Quests (with their
names), Quest texts, Enemy groups, Trivia, Music played and Music names, the backgrounds, event CGs and
standing pictures its scenes show, and the room layouts, each column a parameter of the function in
English. Every game's **All functions**, under the tables, lists each function its code calls, most
calls first, and each one that answers numbers or texts (`NAME (returns)`: Rance Quest's characters'
names, its music's names); one picked is a table of its calls: a row a call, a column a parameter as
the code names it, a cell the argument (a number, a text, a variable, or `(code)` for one worked
out), the number of the block it is in (`if (no == 348)`) and the function it is called from. Sengoku
Rance and Rance 02, which have no table files, open on it.

- A search over the tables' names; another over the shown table's cells, showing the rows that
  have the text in any cell. A click on a column's title sorts by it (numbers as numbers), a second
  the other way, a third back to the file's order.
- A cell that names one of the game's files shows it: a CG's picture beside its name (by its name,
  or its number where the profile says so), a track, a voice or a 3D model's folder (its picture
  beside it too: a monster or a map's prop as the 3D tab first shows it, a room from above, a fight
  background by the fight's camera), in blue, opening it in its tab. Pick a row to see every cell of
  it at the right, with its pictures larger.
- A 3D model's number (a monster's `porigon`) shows the model's picture and opens it in the 3D tab.
- **Save the table (.tsv)...** saves the table, or the rows a search keeps in the order shown, as TSV
  in UTF-8 with the columns' names on its first line, for a spreadsheet or a wiki. **Save all the
  tables...** saves each one into a folder per file.
- The tables also name the game's files in the other tabs: the CGs tab shows a monster's picture as
  "Helmanian Infantry: monster" and finds it by that; the Music tab shows Rance 03's "R!R!R!"; the
  Voices tab shows who says each of Rance 03's system voices and what (`games/README.md`).

The tables are read when the tab first opens (Rance Quest's 9 files in about 13 ms, its code walked
in 56 to 77 ms and its 24 tables of the code made in 13 more), or when the game opens for a game whose
profile names files from them (Rance 03's 132 in 60 to 80 ms; its code is read when the tab opens).

### The game's scenes

The **Events** tab lists Rance Quest's scenes, read from its code (`RanceQuest.ain`, once, when the tab
first opens): each function that opens the message window is a scene, 1,323 of them, listed by their
names' first part (`カオル` > `出会い`) with their pages. The search above the list finds the scenes
whose name has the text or in which someone whose name plate has it speaks ("Kaoru"), and every line
of every page that has it, with its scene and page; a line picked opens its scene at that page.

A scene shows its steps in the order the game runs them:

- each page with its number, the speaker's face (its CG) and name plate, or "Narration", and its
  lines as the game breaks them;
- the pictures it puts up (a background, a wallpaper, a standing picture, an event CG) with their
  thumbnails, a click opening one in the CGs tab;
- music and sounds with ▶, which plays them as the game would (■ stops the music);
- a choice with its rows, and the variable its answer goes into;
- the game's other calls with their arguments, and the code around them as the code writes it: a test
  with its branches indented, a loop, a switch and its cases, an assignment. What the reader cannot
  read shows as a `code` line, never a guess.

Above the steps: the scene's source file, its pages and lines, and the functions that start it (a
click opens one that is itself a scene). **Copy the scene as text** copies it as `--scene` prints it.
Which calls are a scene's steps, and what their arguments mean, comes from the game's profile
(`games/README.md`, its `scene` lines), so another game's commands can follow. Nothing is written.

**Export as a scene file...** writes the scene as a scene file of RQ MOD's (the docs' "Scenes as
files"), to start one of your own from: put it in your mod's `scenes` folder and open it in RQ Scene
Editor, whose **New from a game scene...** makes the same file. A run of pages of one face is one
`say` with its pages in a list (`think` and `narrate` the same), each with the game's line breaks; the
pictures with their effect and time, the music and sounds with their numbers; a choice with its rows
and the steps the game takes on each answer; a test on the party, an item, a cleared quest or a
chance as that condition, any other test as a value Play can give (`game_value_1`), a text the code
works out as `{game_text_1}`; a call of the game's with plain arguments as a `cmd` step (some change
the save: the file's notes say so); and what a scene file cannot do as notes with the game's code.
Its first note says that its text and pictures are the game's: for your own use, to learn from or
rewrite. A mod ships its own work (RQ MOD's release check refuses a mod with such a file).

### On the command line

```
rance-browser [--game DIR] [--scale F] [FILE.aff|FILE.swf|FILE.glb|FILE.gltf]
rance-browser --check [--game DIR] [--out FILE]
rance-browser --table NAME --out FILE.tsv [--game DIR]
rance-browser --table list [--game DIR]
rance-browser --table functions [--game DIR]
rance-browser --scene NAME|list|all|answers [--out FILE] [--game DIR]
rance-browser --export-scene NAME [--out FILE.json] [--game DIR]
rance-browser --export-scenes DIR [--game DIR]
rance-browser --check-model FILE [--game DIR] [--animations-for MODEL | --room | --layout | --background]
              [--export-room OUT.glb] [--out FILE.json]
rance-browser --shot TAB FILE.png [--game DIR] [--select N|NAME] [--grid] [--frame N] [--file PATH]
              [--motion NAME] [--fight BG] [--fight-camera] [--walk] [--bones] [--size WxH] [--scale F]
              [--texture NAME=FILE.png[,...]]... [--colors NAME=H[,S[,L]]]... [--view-only]
              [--model FILE [--base N|none] [--model-scale F] [--room | --layout] [--map-camera]]
              [--skin NAME|own]
              [--model FILE --background] [--monster N|none] [--light X,Y,Z[,R,G,B]] [--ambient R,G,B]
              [--fog NEAR,FAR,R,G,B] [--color R,G,B[,MODE[,ALPHA]]] [--no-places]
              [--effect FILE.json [--bone NAME | --at X,Y,Z]] [--search TEXT]
rance-browser --layout-of OUT.json --select NAME [--skin NAME] [--no-props] [--game DIR]
rance-browser --layout-of DIR --all [--skin NAME] [--no-props] [--game DIR]
rance-browser --export OUT.glb --select NAME [--game DIR] [--texture NAME=FILE.png[,...]]...
              [--colors NAME=H[,S[,L]]]...
rance-browser --export DIR (--select NAME | --kind KIND | --all) [--game DIR]
rance-browser --roundtrip DIR (--select NAME | --kind KIND | --all) [--from FROM] [--game DIR]
rance-browser --uv-map NAME OUT.png --select MODEL [--game DIR]
rance-browser --save-texture NAME OUT.png --select MODEL [--game DIR]
rance-browser --decode FILE.png OUT.rgba     (or --decode-libsys4)
rance-browser --recolor FILE.png OUT.rgba HUE[,SATURATION[,LIGHTNESS]]
```

- A `.aff` or `.swf` path opens that file in the Flash tab, a `.glb` or `.gltf` path that model in the
  3D tab, a `.json` path that layout of cells.
- `--check` opens every archive, decodes the first, middle and last picture of each group, reads
  every track's loop and every sound, the first, middle and last voice of each folder, checks every
  Flash file and plays it to its end, reads every 3D model and motion and draws each model through
  its motions and each texture's UV map, reads every table of the Data tab and counts the cells
  that find the file they name, reads every scene of the Events tab and counts its pages, steps, the
  pictures, tracks and sounds that find their file and the statements not read, and prints the
  counts as JSON (exit 1 when something failed).
- `--check-model FILE` reads a model of a mod's own (`.glb`, or `.gltf` with its files beside it) as
  RQ MOD reads it and prints each error and note, what the model holds and the animation each moment
  of a fight plays; with the game found, it also draws the model through every frame of each
  animation, then in a fight with its shadow. The exit code is 3 when RQ MOD would refuse the file.
  `--out` writes the same as JSON. With `--animations-for MODEL` (a game model's folder, `Kind/folder`
  or a monster's model number: `gokiburi`, `100122`; it takes the game) the file is read as an
  animations file for that model, as RQ MOD reads one for `rq.monster.model`'s `animations`: the game
  model's bones it moves, each animation, what each moment of a fight plays, and the game model
  drawn through every frame of each animation with the file's moves. With `--room` the file is read
  as a room's file, as RQ MOD reads one for `rq.dungeon.room`: its walk mesh, its floor cells and
  those the start reaches, each marker's cell, and the Lua line (with a start when the file has
  none); with the game found, the room is drawn from above with its cells and markers, then by the
  map's camera with Rance on the start. The exit code is 3 when RQ MOD would refuse the room.
  With `--layout` (a `.json` is read so by itself) the file is a layout of cells, built and checked
  as RQ MOD does for `rq.dungeon.room`'s `layout` (it takes the game), then read as a room: the lines
  "as a layout" (`layout` in the JSON) say what the builder made. `--export-room OUT.glb` writes its
  room for Blender with the game's pictures and its markers as empties, then reads the file back as
  a room's file and compares it with the layout's room, its cells, walk mesh and markers, and both
  drawn from above (exit 3 when they differ). A layout on a skin file is read from its mod's folder
  (the folder above it with a `mod.json`); a skin file itself is read "as a skin file" (`skin` in
  the JSON: its base, picture and grid, floor tiles, props and the squares the room is drawn with)
  and drawn in its room of samples, the exit code 3 when RQ MOD refuses it. With `--background` the
  file is read as a fight background, as RQ MOD reads one for `rq.battle.background`: each of the
  monsters' five places with a floor under it or not, the notes and the Lua line (`background` in the
  JSON); with the game found, it is drawn by the fight's camera, then with the Cockroach on each
  place. The exit code is 3 when RQ MOD would refuse it (when every point lies behind the camera).
  An effect file (a `.json` whose top level has `objects`, or one in a folder named `effects`) is
  read as RQ MOD reads one for `rq.battle.effect`: its errors and notes, what it holds, the bones it
  names and the Lua lines (`effect` in the JSON); with the game found, it is played on the Cockroach
  in a fight, every frame drawn. The exit code is 3 when RQ MOD would refuse it.
- `--shot` draws one tab without a window and saves it: `cgs`, `flash`, `music`, `sounds`, `voices`,
  `3d`, `textures`, `pictures`, `dungeons`, `names`, `data` or `events`. In the Events tab, `--select`
  takes a scene by its place in the code's order (from 0) or its function's name (`カオル／出会い`),
  and `--search TEXT` searches as the tab does,
  showing the first line's scene at its page when no scene is named. In the Data tab, `--select` takes a
  table's place in the list (from 0), its name or its title (`Monsters`), and `--search TEXT` keeps
  the rows that have TEXT in a cell; its first row is picked. In the Flash tab, `--select` also takes a file's name,
  `--frame` the frame to draw (from 1) and `--file` a file from disk. In the 3D tab, `--select` takes
  a model's folder (`gokiburi`, or `Chara/gokiburi` when two kinds have one of that name) or a
  monster's model number from the game's data (`100122`, with the motions of its entry in the game's
  monster table), `--motion` a motion file of its folder (or `none`), `--frame` the motion's
  frame, `--fight` a fight background's folder (`bgA_00_douk`) and `--fight-camera` the fight's camera;
  `--walk` and `--bones` draw the walk mesh and the skeleton. `--texture NAME=FILE.png` tries a PNG
  on the model's texture NAME (a texture with frames: a PNG per frame, in order, after the `=`), as
  often as there are textures to try (64 `--texture` and `--colors` in all); `--colors NAME=HUE[,SATURATION[,LIGHTNESS]]` puts colours by
  numbers on it (hue -360 to 360 degrees, saturation and lightness 0 to 4, each 1 when left out; NAME
  `*` for every colour texture of the model); `--view-only` saves the 3D view's frame alone,
  see-through where nothing is drawn, instead of the window. `--model FILE` draws a model file of a
  mod's own instead of `--select`: `--motion` then takes one of its animations or a moment (`idle`,
  `attack`, `big_attack`, `damage`, or `none`), `--base` the model number of the game monster it is
  based on, beside it in a fight (by default `100122`, the Cockroach; `none` for the model alone),
  and `--model-scale` its size, as RQ MOD's line gives it. A room's file (one in a folder named
  `rooms` or with a walk mesh, or any with `--room`) is drawn with its cells, markers and Rance on
  its start: `--room` from above, north at the top, `--map-camera` by the game's camera on a quest's
  map; a layout (a `.json`, or any with `--layout`) is built and drawn so. `--skin NAME` with a stock
  room of RQ MOD's skins draws its cells built in the skin NAME beside it (`own`: its own skin), and
  `--view-only` then saves the two frames side by side. A fight background's file (one in a folder
  named `backgrounds`, or any with `--background`) is drawn by the fight's camera with a monster on
  each place and the places' rings: `--monster N` puts that monster's model on them (`none`: none;
  also with one of the game's backgrounds, `--select bgA_00_douk`), `--no-places` leaves the rings
  out, and `--light X,Y,Z[,R,G,B]`, `--ambient R,G,B`, `--fog NEAR,FAR,R,G,B` and `--color
  R,G,B[,MODE[,ALPHA]]` give its look as its Lua line does (`MODE` `multiply`, `add` or `normal`,
  `ALPHA` with `normal`). `--effect FILE.json` plays an effect file of a mod's own on the model
  picked (the Cockroach by default, in a fight on `bgA_00_douk` by the fight's camera) and draws it at
  `--frame N` (its middle by default), its places named `""` on the bone `--bone NAME`, or at the point
  `--at X,Y,Z` (metres: x to the right, y up, z away from the camera).
- `--table NAME --out FILE.tsv` saves one of the game's tables (by its name or title, as the Data
  tab lists it, or a function of the code's, by its name) as TSV in UTF-8, its columns' names first;
  `--table list` prints a line a table: its file, name, title, rows, columns, the cells that name a
  file the browser has, and all such cells, then the code's counts; `--table functions` prints each
  function of the code's with its calls (or its answers), most first.
- `--scene NAME` prints a scene of the Events tab as text (its callers, then a line a step), `--scene
  list` a line a scene, `--scene all` every scene with its steps counted by kind (`--out`),
  `--scene answers` what RQ Scene Editor reads from the code: each face's name plate, the world map's
  places and each face's beeps (the profile's `answers` lines, `games/README.md`).
  `--export-scene NAME` writes it as a scene file of RQ MOD's, as **Export as a scene file...** does
  (to stdout without `--out`); `--export-scenes DIR` writes each as `DIR\game-scene-NNNN.json` by its
  place in the code's order, with `DIR\scenes.tsv` naming them with their pages, steps, `cmd` steps,
  notes and values, for RQ Scene Editor's `--check --strict --dir DIR`.
- `--layout-of OUT.json --select NAME` writes a stock room of RQ MOD's skins (`mapE_news01`) as a
  layout of cells, as the 3D tab's **Save the layout** does: its floor cells, each cell's floor tile,
  its props and a start on the floor cell nearest the middle, in its own skin or the one `--skin`
  names (`--no-props` without its props). `--layout-of DIR --all` writes each of the 130 stock rooms
  as `DIR\<folder>.json`, a line each on stdout.
- `--export` saves a model as a `.glb` file, or a folder of them: `--kind` takes `chara`, `map`, `bg`
  or `etc` (or a list, `chara,map`) and `--all` takes every model, each written as
  `DIR\<Kind>\<folder>.glb`, with `DIR\export.json`: what each file holds and points of each model as
  the game's renderer places them, to check the files against in another program. With one model,
  `--texture` and `--colors` try PNGs and colours on it as for `--shot 3d`.
- `--roundtrip DIR` writes each model with the export and reads it back with the copy of RQ MOD's
  reader, then compares it with the game's own as the engine draws it: `DIR\roundtrip.json`, and the
  file and the drawings of each model that differs. `--from FROM` reads each model's file from
  `FROM\<Kind>\<folder>.glb` as another program wrote it again (Blender), compared by what such a
  program keeps, and reads it as an animations file for the game model too, as RQ MOD reads one for
  `rq.monster.model`'s `animations` (the game's mesh and bones with the file's animations): each of
  the game's motions is compared with the file's animation of its name, every bone on every frame.
  A room's walk mesh is compared too, each triangle's neighbours and the edges where the floor ends
  by their places, with the game's own welded as RQ MOD welds it, and each room is read as a mod's
  room, with RQ MOD's errors and notes (`walk` and `room` in `roundtrip.json`).
- `--uv-map NAME OUT.png` saves the UV map of the texture NAME of the model `--select` names (a folder
  or `Kind/folder`), and `--save-texture NAME OUT.png` the game's picture (its first frame), without a
  window; each prints the picture's size.
- `--decode FILE.png OUT.rgba` reads a PNG with RQ MOD's reader and writes its pixels raw (8-bit RGBA,
  rows from the top), printing `WxH alpha=0|1`; `--decode-libsys4` reads it with libsys4's; `--recolor
  FILE.png OUT.rgba HUE,SATURATION,LIGHTNESS` reads it with RQ MOD's reader and turns its colours by
  RQ MOD's rule. For checks.
- `--scale` sets the size of the text and the layout (1 to 4; by default the screen's scale).
- The exit code is 0 when it worked, 1 when it did not (a PNG RQ MOD would refuse, with RQ MOD's text
  on stderr, as for colours out of range), 2 for a command line that does not make sense and 3 for a
  model or room file `--check-model` finds RQ MOD would refuse.

## How a game is found

A System 4 game's ini (`System40.ini` or `AliceStart.ini`) names its code file, `CodeName =
"Rance6.ain"`. The game's archives start with that name: `Rance6GA.ald` (the CGs, volume A),
`Rance6BA.ald` (the music), `Rance6WA.ald` (the sounds), and so on. The browser finds them the same
way the engine does ([xsystem4](https://github.com/nunuhara/xsystem4)'s asset manager), and reads them
with [libsys4](https://github.com/nunuhara/libsys4), the library xsystem4 reads them with. A picture or
a loop point therefore reads as the game reads it.

## Building

Windows, with [MSYS2](https://www.msys2.org/) in its UCRT64 shell:

```
pacman -S --needed base-devel git mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-meson \
    mingw-w64-ucrt-x86_64-pkg-config mingw-w64-ucrt-x86_64-python mingw-w64-ucrt-x86_64-SDL2 \
    mingw-w64-ucrt-x86_64-libsndfile mingw-w64-ucrt-x86_64-libjpeg-turbo mingw-w64-ucrt-x86_64-libwebp \
    mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-libdeflate
git clone --recurse-submodules https://github.com/RQ-Modding/rance-browser.git
cd rance-browser
meson setup build --buildtype=release
ninja -C build
```

The program is `build/rance-browser.exe`, linked statically: it needs only Windows' own DLLs.

The 3D tab draws with a copy of RQ MOD's 3D renderer (`src/core/3d`) on
[cglm](https://github.com/recp/cglm), which `meson setup` fetches from its wrap
(`subprojects/cglm.wrap`). With `-D3d=disabled`, or when the default `auto` finds no cglm, the
browser builds without the 3D tab; the releases build with `-D3d=enabled`.

libjpeg-turbo 3.2.1 cannot be linked statically beside zlib (both define `z_errmsg`). Until that is
fixed, install 3.2.0:
`pacman -U https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-libjpeg-turbo-3.2.0-1-any.pkg.tar.zst`.

**Inside RQ MOD.** RQ MOD has this repository as a submodule and builds it as a meson subproject
with two options: `rq_ids_dir` (its own names, `data/ids`) and `rq_lua` (its `rq.lua`, to check that
each Lua line the browser offers names a real call). Built alone, the browser uses the copy of the
names in `games/rq-ids` and checks no Lua lines.

**Its readers as a library.** What reads a game (its profile, the game folder, the CGs, the Flash
files, the music and sounds, the other pictures, RQ MOD's names, the thumbnails), the player, the mixer
and the Flash player (with RQ MOD's Flash checker) are the static library `rance_core`, in `src/core`,
described by `src/core/core.h`. Another program takes it
as a meson subproject, with cimgui in it (the 3D renderer is apart, the library `rance_3d`, so it
takes no 3D code):

```
rance_core_dep = subproject('rance-browser').get_variable('rance_core_dep')
```

The program gives the readers the display's scale and where their messages go (`CORE` in `core.h`),
and calls `pics_frame()` once a frame.

## The repository

| Folder | What |
| --- | --- |
| `src` | The window, in C. `browser.h` describes its parts. |
| `src/core` | The readers, the library `rance_core`. `core.h` describes them. |
| `src/core/3d` | The 3D view, the library `rance_3d`: a copy of RQ MOD's 3D renderer, and `rb3d.c` in the place of the rest of the engine. `src/core/COPIES` names each file copied from RQ MOD. |
| `games` | The game profiles (`games/README.md`) and the copy of RQ MOD's names (`games/rq-ids`). |
| `third_party/cimgui` | Dear ImGui and cimgui, which draw the window (MIT). |
| `subprojects/libsys4` | libsys4, a git submodule (GPL-2.0-or-later). |
| `subprojects/cglm.wrap` | cglm (MIT), which meson fetches for the 3D view. |
| `tools` | Small Python scripts the build runs. |

## License

GPL-2.0-or-later, as libsys4 and the parts of xsystem4 it uses (`COPYING`). The other code and what
each part is under: `CREDITS.md`. The games' files belong to their makers and are not part of this
repository or its releases.

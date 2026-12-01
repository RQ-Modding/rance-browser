# Game profiles

Rance Browser opens any System 4 game by the rules every one of them follows (section "How a game is
found" in the main README). A profile adds what a game's files do not say: its title, whether the
browser was checked on it, and labels for its CGs. The program carries the profiles inside it; a new
or changed profile needs a new build.

A profile also names the game's tables for the Data tab: an English title for each, its columns
(an `.acx` names none), the columns whose cells name a file the browser would not find by itself, and
the names the tables give the game's CGs, tracks and voices.

One file per game, named after the game's `.ain` without `.ain`, as the game's ini names it
(`CodeName = "Rance6.ain"` gives `Rance6.tsv`; the case does not matter, Rance 02's is
`rance02.ain`). Add the file to `game_tsvs` in `meson.build`.

| Game | Profile | Checked |
| --- | --- | --- |
| Rance Quest Magnum | `RanceQuest.tsv` | yes: every tab, with RQ MOD's names and Lua lines; its `.acx` tables and `MonsterInfo.txt` with their columns named |
| Rance VI - Collapse of Zeth (MangaGamer's release) | `Rance6.tsv` | yes: CGs, music, sounds, other pictures, dungeon textures; its four `.acx` tables with their columns named |
| Sengoku Rance | `Rance7.tsv` | yes: CGs (ranges), music, sounds, other pictures |
| Rance 01: Quest for Hikari | `Rance01.tsv` | yes: CGs (folders), music, sounds; its tables (`Rance01.ex`), naming its music, monsters, chips, places, dungeons, maps, name tags and attributes |
| Rance 02: The Rebellious Maidens | `rance02.tsv` | yes: CGs (ranges), music, sounds, other pictures |
| Rance 03: Leazas Kanraku | `Rance03.tsv` | yes: CGs (folders), music with its loops from the sound archive's table, sounds, voices; its tables (`Rance03.ex`), naming its music, system voices, monsters, characters, items, skills, status effects, fight backgrounds, dungeons, backgrounds, standing pictures and name tags |

## The format

A text file in UTF-8. Each line is a key, a tab, and its values separated by tabs. A line that starts
with `#` and an empty line are skipped.

| Key | Values | What it does |
| --- | --- | --- |
| `title` | the name | The window's title and the status line. Without it, the ini's `GameName`. |
| `tested` | `yes` or `no` | `yes` takes away the "not tested" mark. Say `yes` only after the checks below. |
| `font` | a path in the game's folder | A font for the window, used when it is there (Rance Quest's `Data/NotoSansRQM-Regular.ttf`). Without it, Windows' Segoe UI, with a Japanese font of Windows for the glyphs it lacks. |
| `folder` | the archive's folder, a label | For a game whose CG archive (`.afa`) has folders: an English label beside the folder's own name. The first folder of a file's path, split at `\`, `/` or the newer games' full-width `／`; `(top)` for the files outside any folder. |
| `range` | first number, last number, a label | For a game whose CG archive (`.ald`) has no folders: the CGs from the first to the last number in one group with that label. A CG in no range goes in its thousand ("7000-7999"). |
| `mask` | first number, last number, offset | The CGs in that range take their see-through from the CG `offset` higher, when that one exists and has the same size (Rance VI's JPEG effects, each with a PMS alpha map of its size 10000 higher). Read from the numbers and sizes, not from the game's script. |
| `rq` | `yes` | RQ MOD's game: the Names tab and the Lua lines. For Rance Quest Magnum only. |
| `look` | a number, a name | A look of RQ MOD's for a map's prop (`rq.dungeon.place`'s `look`): the prop's number in the game's `Data/MapObject.acx` and the look's name. The 3D tab names each prop's model by it and gives its Lua line. For Rance Quest Magnum only. |
| `table` | a table, a title | The Data tab's English title for one of the game's tables, listed first in its file. A table is named as the game names it: an `.ex` block's name, an `.acx` file's name without `.acx`, a text table's first key (`MonsterInfo.txt`'s `モンスター`). |
| `columns` | a table, then a column each | The table's columns in order: a title, `-` to keep the file's own name, either followed by `:` and a link (below). Fewer than the table's columns name the first ones. |
| `column` | a table, a column, a title | One column, by the file's own name (or its number from 1): a title, `-` or `title:link`, as in `columns`. |
| `name` | a table, a key column, a name column, a kind, a word | The game's files the key column's cells name get the name column's text: kind `cg` (the CGs tab shows "name: word" as the picture's use, and searches by it), `music` (the Music tab shows the name before the file's own) or `voice` (the Voices tab shows "name: text", the word then being the column of the text). A file named by two lines keeps the first. |

A link says what a column's cells name, for the cells the browser does not find by themselves:

| Link | The cells name |
| --- | --- |
| `cg` | a CG by its number (`0` and `-1`: none) |
| `cgname` | a CG by its name in the archive, without its extension: the name itself, or with the archive's own prefix (Rance 03's `trim_`, Rance 01's `_`). A text column of an `.ex` whose cells mostly name CGs so links by itself. |
| `cgname=PREFIX` | a CG whose name is `PREFIX` and the cell (Rance 01's places: `背景／` and `酒場`) |
| `cgname+COLUMN` | a CG whose name is the cell of `COLUMN` in the same row and this cell after it (Rance 03's CG mode: a base name and its numbers) |
| `music` | a track by its number, or by its file's name without its extension |
| `voice` | a voice by its number |
| `3d=KIND` | a 3D model's folder of that kind (`Chara`, `Map`, `BG`, `Etc`), or of the first of several that has it (`3d=Chara,Etc`) |

A cell that names a file the game has shows it (a CG's picture beside it) and opens it in its tab;
`--check` counts them (`data` in its JSON) and fails on a line about a table or a column the game
lacks.

## Checking a game

1. Run `rance-browser --check --game "<the game's folder>"`. It prints the counts as JSON and ends
   with `"ok": true` when every sample read. Note each count.
2. Open the window on the game and go through each tab. Look at the first, a middle and the last
   picture of each group, play a few tracks with "Loop as the game does", and a few sounds.
3. For CG labels, tick **Grid** and walk the numbers: a label names what most of the range holds.
4. Set `tested` to `yes`, and add the game to the table above with what was checked.
5. For its tables, open the Data tab, give the ones a creator looks for a `table` line, and check
   `--check`'s `data` part: each linking column's cells should mostly find their file
   (`rance-browser --table list` prints a line a table with those counts).

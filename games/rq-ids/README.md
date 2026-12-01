# RQ MOD's names, a copy

`ids.json` (the names of `rq.ids`: characters, items, skills, monsters, quests, music),
`pictures.tsv` (the CG each name shows), `models.tsv` (each monster's 3D model, as a number:
100000 plus its entry in the game's model table) and `effects.tsv` (the game's attack effects of its
monsters' models: model, motion, the Flash file's name in `Data/Flash/Monster`, at the monster or over
the screen) come from RQ MOD's `data/ids`, where its id extract job writes them. The Names tab of
Rance Quest Magnum, the CGs' "Used as" line and the 3D tab's attack effects read them.

RQ MOD's own build passes its `data/ids` (meson option `rq_ids_dir`), so RQ MOD's package always has
its current names. This copy is for the browser built alone. RQ MOD's `scripts\check-browser.ps1`
reports when they differ; copy the files over these then.

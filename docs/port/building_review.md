# Building review

Draws a level's original buildings beside the new designs and makes the page the owner approves them on. The tool is
`tools/port/building_review/`. Its output holds game art, so it goes to `build/building_review/<level>/`, which git
ignores: never commit or publish it.

It needs a Python with numpy and Pillow, a C compiler, and the decomp's extracted `assets` folder (`--assets`). Run it in
WSL: `~/venvs/rs64_hd/bin/python -B tools/port/building_review/review.py <level> <step> [names]`.

1. **Describe the level** in `levels/<level>.json`: its code, each building's name and title, what is kept, what is new,
   and the light and cameras of the level views.
2. **`originals`** draws every side of each original, with its textures. Read these before designing anything.
3. **Design the buildings** by hand in `tools/port/new_buildings/<designs>.py`, as a `BUILDINGS` table and `mats`.
   A building whose new design was made for another level goes in the level file's `borrowed`, as `"i_bun_hi": "kile"`:
   the level views then show it at the size it has here.
   Optional: `tools/port/new_buildings/bake.py <designs> <building>` paints wear and soft shade into the model with
   Blender (Windows, path in the file; about a minute). The designs file needs a `DRAFTS` table with the plain model
   (`jabba.py` does this). Bake again after every change: an old bake is not used, and a line says so.
4. **`sheets`** draws today above new from every side (`check_<building>.png`) and notes where the outline, the brightness
   or the light and dark parts differ. The notes are things to look at, not failures. Look at every sheet by eye too.
5. **`views`** draws both versions standing in the level.
6. **`page`** makes `<level>_review.html`, with Approve, Change it and Keep today's for each building. For the next round,
   raise `round`, give each changed building an `asked` text, and mark the others `"approved": true`: they still count in
   the level's triangles but are not asked about again. A building's `most` is a triangle limit that
   the tests hold. `views --new-only` keeps the pictures of today, and `page <view> ...` shows only those views.
7. **After approval,** add the designs to `tools/port/new_buildings/export.py`, which puts them in the game.

- `--rays 6` is enough while working; a full set of sheets then takes about 3 minutes. `--jobs` sets how many cores it uses.
- The brightness notes compare the drawings, not the game. The in-game brightness is still measured after the export.
- Textures that share a name all show the first one, as in the game (issue T1, kept on purpose).
- Before the final views, compare one with a game picture from the same camera: the turn of the buildings, the side the sun
  is on and the brightness should agree.
- `lift` in a level's light brightens the buildings of both versions alike, because they carry the N64's own shading and
  the drawing adds the sun's.

# Terrain tuner

A web page with a level menu and sliders for the ground of each level, drawn live over real game frames. The tool is
`tools/port/terrain_tuner/`. The page holds game art, so it goes to `build/terrain_tuner/`, which git ignores: never
commit or publish it.

It needs an up-to-date `build/native`, the ROM at the root, and a Python with numpy and Pillow (`PYTHON`, by default
`~/venvs/rs64_hd/bin/python`). Run it in WSL from any folder.

1. **Capture levels:** `bash tools/port/terrain_tuner/capture.sh <level>...` takes about 25 seconds a level, three at a
   time (`JOBS`), then rebuilds `build/terrain_tuner/terrain_all_levels.html` with every level captured so far. Taloraan
   (10) has no ground, so it is not in the page.
2. **Tune the levels** in the page, in a normal browser such as Chrome or Edge: the Claude app's file preview cannot load
   the level files beside it. It remembers each one. "Copy all levels" gives one text with every level; `CHANGED`
   says which ones were touched.
3. **Keep a level's settings** as `tools/port/terrain_tuner/settings/<nn>_<name>.json`, without `CHANGED`. The page starts
   that level there once `gather.py` has run again.
4. **See them in the real game:** `bash tools/port/terrain_tuner/check.sh <level> <settings file>` draws the N64 ground,
   the game's ground and the new ground to `~/rs64_work/land_tool/check_<level>`. `FRAMES` picks the frames, `INPUT` the
   flight. `RS64_LAND_LOOK=<settings file>` does the same for any run of the desktop `rs64`, on every level.
5. **Put them in the game:** add a table to `port/src/land_look.c` and name it in `rs64_land_look`. `test_land_look`
   fails when a settings file and the game differ.

- The page and the game share one shader, `rs64_gles_land_paint` in `port/src/gles/land.c`. Each capture saves its text, so
  capture a level again after changing it.
- A capture saves, for every pixel, the ground's own colour, its place, and how much of it shows through ships, fog and
  shadows (`port/src/debug/land_tool.c`). The page only works out the ground's look again. At the game's settings it
  differs from the real frame by about 1 step in 255 or less on average.
- The page starts each level at the look the game had when it was captured. "Game today" shows that look.
- `params.json` lists the sliders. A new one also needs a `P_<NAME>` in the shader, a field in `Rs64LandLook` and a line in
  `port/src/debug/land_look_file.c`.
- `ROUND` (rounder hills) and `CLIFFS` (no stretched picture on steep walls) change what is captured, so moving them shows
  only after capturing the level again. The other sliders are live.
- Frames are captured with DRAW DISTANCE at MAX, at 1280x720 (`SIZE`).
- Not in the page: the glow around bright lights, the radar and the lives.

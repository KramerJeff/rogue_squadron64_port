# Model viewer

A web page for judging everything that was redrawn, in the real game, and marking what should change: craft, walkers, the
turrets, the shield generator and its dome, and every building. The tool is `tools/port/model_viewer/`. Each model stands
still in one of its own levels, drawn by the game itself with the game's own lights. It starts with only NEW SHIPS and NEW
BUILDINGS on; every other remaster effect can be switched on from the page.

It needs the ROM at the root. In Windows, double-click `model_viewer.cmd` at the checkout's root: it builds the game if
needed, starts the viewer and opens the page. If the viewer is already running it only opens the page. Closing the black
window stops it. In WSL, run the script and open `http://localhost:8137` yourself:

```
bash tools/port/model_viewer/view.sh
```

`view.sh` builds `rs64` first. `--port <n>` picks another port and `--open` opens the page. Ctrl+C stops the page and its
games.

- **Choose:** type part of a name, a town or a kind in the Model box (`/` jumps to it) and pick from the list. The arrows
  beside it, or `[` and `]`, step through. The checkboxes set which kinds the list and the arrows offer.
- **Level:** every level the model can be seen in. Craft go to all of them but the AT-ST level, where the player is the
  walker; the rest only where the game places them with their new model. A level you pick stays for the next models that
  have it.
- **Settings:** the profiles Models only, N64 (which also shows the original model) and Remaster, and every setting of
  the game's profiles that changes a still model. They change at once, except HD textures, which restart the game and
  are only offered with a pack: `RS64_HD_PACK`, or `build/rogue_hd_astc.zip` here or in the main checkout. The page
  remembers the settings and the ticked kinds. Draw distance stays at Max for a model from the level's scenery: the game
  measures it from the player's craft, so the model would vanish. Resolution and widescreen are left out because the
  page has its own picture size.
- **Look:** drag to turn, scroll to zoom, hold Shift and drag to move. High, Low and Original swap the model in the same
  spot and light. Buildings and the dome have one new version, so they show New and Original.
- The dome keeps moving while you look at it, and cannot be marked: it is a shader, not a model.
- **Mark:** paint over a section, write what should change, and save. A mark stays on the surface as the view turns, and
  on both High and Low. The original cannot be marked.
- Marks are saved in `build/model_viewer/marks.json`, with a picture of each in `build/model_viewer/pictures/`. The
  pictures hold game art: never commit or publish them. A mark lists the parts it touches, named as in
  `port/src/new_ships.c` or `port/data/new_buildings.bin`, the file that builds the model, and where the marked places
  are on each part, and the level and settings it was made in, which Show brings back. `sections` uses the axes the
  models are built in, from the part's own origin: for ships x to the right, y to the front, z up; for buildings x, y
  up, z.
- `models.json` says where each model stands: its kind, its level, the other `levels` that have it, the object's name
  there (`player` for a craft, with `craft`; `@` and a name for a building or a turret), and the first view. Without
  `details` a model has high, low and original. CTest `model_viewer_tool` fails when a model in `new_buildings.bin` or a
  ship's maker is missing from it, so add a line for every new model. CTest `model_viewer_every_model_*` opens each one in
  each of its levels (of the craft only the X-wing) and fails if it is missing or out of view.

## How it works

`server.py` keeps up to three games running and talks to each over a socket. `RS64_MODEL_VIEW=<open file number>:<object,
@building or player>` switches the game side on (`port/src/debug/model_view.c`, command-line builds only). At mission frame 3 it
freezes the mission and puts the camera around the object. A request is one line: turn, tilt, distance, three numbers for
the middle, 0 high, 1 low or 2 original, then `<key>=<value>` for each setting, named as in `settings.ini`. The
choices and their profile values are in `game.py`; CTest `model_viewer_tool` compares them with `settings.c` and
`profiles.c`. The answer is a line of JSON, the picture, and a half-size map of which part
is at each pixel and how far away it is (`model_map.c`). The page uses the map to find the place under the brush.

A name with `@` is looked up in the level's own list of standing objects (`rs64_far_props_place`), which also holds the ones
too far away to be active. Of several with that name it takes the one with the most room around it. For the name of a wreck it destroys a
building that leaves that wreck, and skips the ones a level squashes flat. `away_in` gives the first distance per level, because levels use wrecks at
very different sizes.

The game draws a few frames after each request before one shows the new view, so `STALE_FRAMES` are thrown away. CTest
`model_viewer_in_game` fails if that is too few.

COLOUR GRADING is always on for the game itself, because it then marks where the scene ends and the cockpit display begins;
the tool draws with grading only when the page asks for it.

# Model viewer

A web page for judging the new models in the real game and marking what should change. The tool is
`tools/port/model_viewer/`. Each model stands still in one of its own levels, drawn by the game itself with the game's own
lights. NEW SHIPS is on, and every other remaster effect (colour grading, glow, HDR, sun shadows, sky, terrain, water,
buildings) is off, as are HD textures.

It needs the ROM at the root. Start it in WSL, or from the checkout's root in Windows as below,
then open `http://localhost:8137`:

```
wsl -d Ubuntu-24.04 bash tools/port/model_viewer/view.sh
```

`view.sh` builds `rs64` first. `--port <n>` picks another port. Ctrl+C stops the page and its games.

- **Look:** drag to turn, scroll to zoom, hold Shift and drag to move. High, Low and Original swap the model in the same
  spot and light.
- **Mark:** paint over a section, write what should change, and save. A mark stays on the surface as the view turns, and
  on both High and Low. The original cannot be marked.
- Marks are saved in `build/model_viewer/marks.json`, with a picture of each in `build/model_viewer/pictures/`. The
  pictures hold game art: never commit or publish them. A mark lists the parts it touches, named as in
  `port/src/new_ships.c`, the file that builds the model, and where the marked places are on each part. `sections` uses
  the axes the models are built in: x to the right, y to the front, z up, from the part's own origin.
- `models.json` says where each model stands: its level, the object's name there (`player` for a craft, with `craft`),
  and the first view.

## How it works

`server.py` keeps up to three games running and talks to each over a socket. `RS64_MODEL_VIEW=<open file number>:<object
or player>` switches the game side on (`port/src/debug/model_view.c`, command-line builds only). At mission frame 3 it
freezes the mission and puts the camera around the object. A request is one line: turn, tilt, distance, three numbers for
the middle, and 0 high, 1 low or 2 original. The answer is a line of JSON, the picture, and a half-size map of which part
is at each pixel and how far away it is (`model_map.c`). The page uses the map to find the place under the brush.

The game draws a few frames after each request before one shows the new view, so `STALE_FRAMES` are thrown away. CTest
`model_viewer_in_game` fails if that is too few.

COLOUR GRADING is on in the viewer's settings only because the game then marks where the scene ends and the cockpit display
begins; the tool draws with grading off.

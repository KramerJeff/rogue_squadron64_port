# Sky tuner

A web page per level with sliders for a new sky, drawn live over real game frames. Barkhesh's sky was made with it. The
tool is `tools/port/sky_tuner/`. Its pages hold game art, so they go to `build/sky_mockup/`, which git ignores: never
commit or publish them.

It needs an up-to-date `build/native`, the ROM at the root, and a Python with numpy and Pillow (`PYTHON`, by default
`~/venvs/rs64_hd/bin/python`). Run it in WSL from any folder.

1. **Make a level's page:** `bash tools/port/sky_tuner/capture.sh <level>` writes `build/sky_mockup/sky_<nn>_<name>.html` in
   about 20 seconds. Levels 5 and 17 (stars) and 10 (cloud above and below) are refused.
2. **Tune it** in the page, then copy the settings text at the bottom.
3. **Keep the settings** as `tools/port/sky_tuner/settings/<nn>_<name>.json`.
4. **See them in the real game:** `bash tools/port/sky_tuner/check.sh <level> <settings file>` draws old and new pictures
   to `~/rs64_work/sky_tool/check_<level>`. `FROM`, `EVERY` and `COUNT` pick the frames (30 a second), `INPUT` the flight.
   `RS64_SKY_LOOK=<settings file>` does the same for any run of the desktop `rs64`, on every level.
5. **Put them in the game:** add a table to `port/src/gles/sky.c`, name it in `rs64_sky_for`, and add its file to
   `test_sky_look`, which fails when the two differ.

- The page and the game share one shader. `shader_text.py` reads it out of `port/src/gles/sky_shader.c`, and
  `repack.sh` rebuilds every captured page after a change. The page works the clouds out for every pixel; the game
  paints them into a map first ([`architecture.md`](architecture.md), "The new sky"), so the game is slightly softer.
- `params.json` lists the sliders. A new one also needs a `P_<NAME>` in the shader, a field in `Rs64SkyLook` and a line in
  `port/src/debug/sky_tool.c`.
- The starting colours are guessed from the original sky. A sun is off unless ticked: do not add one unasked.
- A level lit from near or below the horizon gets a made-up light direction, and its page says so.
- "Show original moon/suns" is saved as `SHOW_OWN`, but the game ignores it and always shows them.
- Not in the tool or the game: lens flare, and cloud shadows on the ground.

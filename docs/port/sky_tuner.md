# Sky tuner

A web page with a level menu and sliders for each level's new sky, drawn live over real game frames. Barkhesh's sky was made with it. The
tool is `tools/port/sky_tuner/`. The page holds game art, so it goes to `build/sky_mockup/`, which git ignores: never
commit or publish it.

It needs an up-to-date `build/native`, the ROM at the root, and a Python with numpy and Pillow (`PYTHON`, by default
`~/venvs/rs64_hd/bin/python`). Run it in WSL from any folder.

1. **Capture a level:** `bash tools/port/sky_tuner/capture.sh <level>` takes 20 to 60 seconds, then rebuilds
   `build/sky_mockup/sky_all_levels.html` with every level captured so far. Levels 5 and 17 (stars) and 10 (cloud above
   and below) are refused.
2. **Tune the levels** in the page. It remembers each one, and "Copy clouds" starts a level from another level's clouds
   with its own colours. "Copy all levels" gives one text with every level; `CHANGED` says which ones were touched.
3. **Keep a level's settings** as `tools/port/sky_tuner/settings/<nn>_<name>.json`, without `CHANGED`. The page starts
   that level there from then on.
4. **See them in the real game:** `bash tools/port/sky_tuner/check.sh <level> <settings file>` draws old and new pictures
   to `~/rs64_work/sky_tool/check_<level>`. `FROM`, `EVERY` and `COUNT` pick the frames (30 a second), `INPUT` the flight.
   `RS64_SKY_LOOK=<settings file>` does the same for any run of the desktop `rs64`, on every level.
5. **Put them in the game:** add a table to `port/src/gles/sky.c`, name it in `rs64_sky_for`, and add its file to
   `test_sky_look`, which fails when the two differ.

- The page and the game share one shader. `shader_text.py` reads it out of `port/src/gles/sky_shader.c`, and
  `repack.sh` rebuilds the page after a change. The page works the clouds out for every pixel; the game
  paints them into a map first ([`architecture.md`](architecture.md), "The new sky"), so the game is slightly softer.
- `params.json` lists the sliders. A new one also needs a `P_<NAME>` in the shader, a field in `Rs64SkyLook` and a line in
  `port/src/debug/sky_tool.c`.
- The starting colours are guessed from the original sky. A sun is off unless ticked: do not add one unasked.
- A level lit from near or below the horizon gets a made-up light direction, and its page says so.
- "Streaks" turns clouds and high thin clouds into bands around the horizon, for dusty skies such as Kessel. At 1 they do not
  drift; "Drift speed" sets how fast they change shape. "High thin clouds" under Sky is their colour.
- "Horizon glow" lays a band of "Glow colour" just above the haze, for skies that go white before they turn blue.
- `HORIZON` in a settings file is how high the haze ends. It has no slider: lower it by hand when the original sky starts
  lower than the captured value.
- "Storm eye" opens four curved gaps and a ring of thin slits in the clouds around the point overhead, as in Nonnah's
  original sky. "Darker overhead" turns clouds a deep blue-grey towards that point.
- "Breaks" thins the clouds in places until clear sky shows, with or without streaks.
- "Separate colours" draws the lit, second and third cloud colours as three sets of clouds of their own, one over
  another. "Second colour" then sets how many clouds have the second colour.
- "Band texture" goes from smooth streaks (0) to rows of real clouds (1); it does nothing without "Streaks". "Second colour"
  gives that share of the clouds the "Second cloud" colour, with or without streaks.
- A level marked "(saved)" has a settings file. That does not mean it is in the game: step 5 does that.
- "Show original moon/suns" is saved as `SHOW_OWN`, but the game ignores it and always shows them.
- Not in the tool or the game: lens flare, and cloud shadows on the ground.

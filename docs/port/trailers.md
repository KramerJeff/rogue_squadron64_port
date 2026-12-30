# Making trailers

`tools/port/trailer/` records the game, cuts the shots together with captions and music, and checks the result. A
trailer is one text file, so the same trailer can be made again after every patch. What to put in it, and how to film it
well, is in [`trailer_design.md`](trailer_design.md): read it before you plan a new one.

It needs the Windows build (`build/windows`, set up as in [`building.md`](building.md)), the ROM at the root, `ffmpeg`
on Windows, and in WSL a Python with numpy and Pillow (`PYTHON`, by default `~/venvs/rs64_hd/bin/python`). From the top
folder in PowerShell:

```powershell
tools\port\trailer\trailer.cmd make main
```

In WSL the same command is `sh tools/port/trailer/trailer.sh make main`.

It builds the game, records only the shots that changed, and writes to `build/trailers/main/`:

| File | What it is |
|---|---|
| `main.mp4` | The full-quality video, 1920x1080 at 60 frames a second |
| `main_720p.mp4` | A smaller copy for phones and chat |
| `stills.jpg` | One or two pictures of every shot, to look over |

It then prints `checks: passed`, or a `PROBLEM:` line for each shot that is black or frozen, and for a wrong length or
loudness. The checks cannot tell whether a shot is a good one: watch the video before you share it. `build/` is ignored
by git. Never commit a video, a recording or a picture of the game.

## Commands

| Command | What it does |
|---|---|
| `make <name>` | Record, edit and check a trailer. `--check` only reads the shot list and names any mistake |
| `new <name>` | Copy the `patch` trailer to a new one. `--start main` copies another |
| `fly <name> --level Hoth --ship Snowspeeder` | Fly a level yourself and keep the flight. `--again` replaces it |

`make` and `fly` also take `--hd-pack <zip>`, `--game <rs64.exe>`, `--no-build`, and `--at-once <n>` for slower
computers (4 recordings run together by default).

## The shot list

The lists are in `tools/port/trailer/trailers/`: `launch` is the fast trailer with the moving cameras, `main` shows every
ship old and new, and `patch` is a short "what's new" to copy.
Every line is `name: value`. `shot:` starts a shot; move a shot by moving its lines, and remove it by deleting them.
A line that starts with `#` is a note.

At the top, before the first shot:

| Line | Meaning |
|---|---|
| `music: main theme` | The game's own theme, `none`, or the path of a WAV file from the top folder |
| `music start: 17.2` | Seconds into the music, counted from its first sound |
| `music volume`, `sound volume` | 1 and 0.6 if left out |

What to film:

| Line | Meaning |
|---|---|
| `level: Hoth` | A level by name. A wrong name lists them all |
| `demo: 5` | One of the game's own demos, 0 to 5, instead of a level |
| `cutscene: yes` | The level's opening cutscene |
| `ship: A-wing` | The craft to fly (X-wing if left out) |
| `flight: hoth` | Replay a flight from `flights/`; without one the ship flies straight on |
| `skip: 1.4` | Seconds of the level to leave out first |
| `seconds: 4` | How long the shot is |
| `camera: circle` | `game` (the game's own, with its display) or one of the moves below |
| `switch: 1, 2.5` | Press LOOK TOGGLE at these seconds of the shot. `labels: 1998 LOOK \| REMASTERED` names the look that is on |
| `new: glow strong` | Settings to change for this shot |
| `bottom screen: yes` | Show both screens in a picture of the Thor |
| `sound: no` | Leave out the shot's own sound |

| Camera move | What it does |
|---|---|
| `circle`, `follow` | Goes round the ship, or trails it from the side |
| `chase` | Flies loosely behind: the ship drifts off centre and the picture leans into turns |
| `beside` | Keeps level with the ship |
| `ride` | Fixed to the ship, looking ahead past the wing |
| `fly past` | Stands still and turns to watch the ship leave |
| `close pass` | Stands still and does not turn. The ship crosses the picture |

A move can be changed: `camera: chase, turn 170 to 190, distance 2 to 3, roll -10 to 10`. Every change except `lift`,
`bank`, `loose` and `ahead` can go from one value to another.

| Change | Meaning |
|---|---|
| `turn` | Degrees round the ship: 0 is in front of it, 180 behind |
| `tilt` | Degrees: below zero looks down on the ship, above zero looks up at it |
| `distance` | In ship sizes |
| `lift` | Moves the camera and its aim. Below zero is up |
| `roll` | Leans the picture, in degrees |
| `across`, `above` | Puts the ship off centre. 0 is the middle |
| `bank` | How much the picture leans with the ship, 0 to 1 |
| `loose` | How slowly the camera follows a turn. 0 is at once |
| `ahead` | Ship sizes in front of the ship: where `close pass` stands, or how far on the others look. A bigger number makes the ship arrive later |
| `from` | `from the TIE Fighter` starts on that craft and turns to the ship |

`circle around the TIE Bomber` films another craft: a TIE Bomber, TIE Fighter, TIE Interceptor, AT-AT, AT-ST, shuttle,
X-wing, Y-wing, A-wing or snowspeeder. It takes the nearest one, and `TIE Fighter 2` the next. It must be in the level
at that moment. The game's demos are real flying, so a camera on a `demo` often looks better than a ship that flies
straight on.

Old against new:

| Line | Meaning |
|---|---|
| `compare: wipe` | A line sweeps from the old picture to the new one. `reveal` does it once, slowly; `side by side` shows both |
| `old: ships old, sky old` | What the old side has: settings, `n64` for the N64 look, or `version <commit>` |
| `labels: BEFORE \| AFTER` | The names of the two sides |
| `name: X-WING` | A name plate, for `side by side` |

The settings are `ships`, `buildings`, `sky`, `water`, `terrain`, `shadows`, `glow`, `shine`, `colours`, `fog`,
`hd textures`, `widescreen`, `draw distance`, `frame rate` and `ship detail`, each with `old`, `new` or a value from
`settings.ini`. `version <commit>` builds the game as it was at that commit or tag, for a fix that has no setting. It
works from the first version that has this tool.

Words on the picture:

| Line | Meaning |
|---|---|
| `caption: NEW SKIES \| Over every planet` | A heading and a smaller line. `same` keeps the last shot's caption up |
| `title: ROGUE SQUADRON 64 \| WHAT'S NEW` | A large title |
| `before: 1998` | A word at the foot of a shot, or over the old side of a `reveal` |
| `place: HOTH` | A small place name in the corner |
| `flash: white` | Start the shot with a flash. `fire` is orange, for a cut out of an explosion |
| `card: HEADING \| SUB \| LINE` | An end card over a blurred shot, with `note:` lines at the foot |

## Your own flying

`fly` opens the level in one window, with the N64's display on it. Fly it, then close the window: the flight is kept in
`flights/<name>.txt` as an [input script](testing.md#input-scripts). Add `flight: <name>` to a shot, with the same level and ship, and `skip` to
start at the part you want. The replay is recorded in full quality from any camera.

A patch that changes how the game plays can make an old flight go somewhere else. Look at the stills, and fly it again
if it does.

## How it works

`shots.py` reads the list, `takes.py` decides what to record, `record.py` runs the game, `captions.py`, `edit.py` and
`sound.py` make the video, and `check.py` reads what `ffmpeg` says about it. CTest `trailer_tool` tests them without
the game.

The game side is debug code that only the desktop program has (`port/src/debug/film*.c`, `pad_save.c`):

| Option | Meaning |
|---|---|
| `--film <file>` | Send every picture to a video program, as the file says, and exit when done |
| `--save-input <file>` | Write what the pad does in a mission as an input script. Turns `--fixed-step` on |

A film file has `video` and `bottom` (commands that take raw RGBA pictures; `{size}` becomes the picture size), `log`,
`frames`, `start mission <frame>` or `start milestone <name> <seconds>`, `fast` and `slow` (the clock before and during
the recording), `camera` and `framing` (the camera move), `switch <picture>` (press LOOK TOGGLE), `names` (print the
craft near the player and how far away they are), `each` (one picture for each game frame) and `quiet` (no music or
speech). CTests `film` and `save_input` run both in the real game.

The clock of the game stands still while a picture goes to the video program, so a busy computer costs time and not
frames. The shots, both sides of a comparison and the sound are recorded in separate runs. Missions run with
`--fixed-step` and start at the same mission frame, so the runs line up. A picture recording that still skips is made
again, slower. Recordings are kept in `build/trailers/takes/` under a name made from the game, the settings and the
shot; delete the folder to get the space back.

The Windows program cannot read ASTC pictures on most PC graphics cards, so it needs an HD pack with plain RGBA
pictures at `build/trailers/hd_pack.zip`.

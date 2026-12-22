# Plan: wider art for the title, menu and results backdrops

Date: 2026-12-22. Owner decision the same day: the blurred sides are dropped; the title, main menu and results keep
black sides until the HD pack has wider pictures.

## Goal

With WIDESCREEN on, the title, main menu and results fill the Thor's top screen with real picture, with no bars and
no filler. Nothing changes at WIDESCREEN OFF or without a pack.

## What the game already does

`docs/port/hd_pack.md` has the details. A pack picture wider than the N64 one is drawn wider; the original must sit
exactly in the middle. One picture serves every setting.

## The art that is needed

| Pictures | Screens | N64 size | Size for the Thor | New art on each side |
|---|---|---|---|---|
| `title`, `back1` to `back7` (8) | title, main menu, results | 512x448 | 800x448 | 144 N64 columns, 28% of the original's width |
| `credits` (1) | credits | 640x300 | 656x300 | 8 columns |
| `music`, `team` (2) | Concert Hall | 512x300 | 524x300 | 6 columns |
| `planet_0` to `planet_3` (4) | opening crawls | 640x128 | 656x128 | 8 columns |

The first row is the real work: eight pictures, each needing a wide strip of new picture on both sides. The other
seven need a sliver, which copying the edge column outward covers; they are on screens that keep "fit" at 16:9.

At the pack's 4x scale a title-sized picture is 3200x1792: the 2048-wide upscaled original in the middle and 576 new
pixels on each side.

## Steps

1. **See what there is.** Export the eight originals and their current HD versions to one contact sheet at the Thor's
   shape, with the empty side areas marked. No game change.
2. **Choose how the new sides are made** (owner decision, see below). The choice can differ per picture.
3. **Do the title first.** Make one wide title, pack it with `tools/build_hd_pack.py`, and send a screenshot at
   2400x1080 and at 16:9. Stop here for the owner's verdict before doing the other seven.
4. **Do `back1` to `back7`** the same way, one screenshot each of the menu or results screen that uses it.
5. **Do the seven slivers** with a small script that copies each edge column outward.
6. **Checks.** The packer already refuses a picture with the wrong shape. Add each new picture to the per-screen
   tests' pack run so title, menu and results record `full` with the pack, and compare OFF with the pack against OFF
   without it: the middle must be identical.
7. **Thor.** Install the pack only on the owner's word, then look at the title, every menu page, results and the
   menu wipe, and time the first draw of a large backdrop (possible hitch, not measured yet).

## How the new sides can be made

| Way | Result | Cost | Needs |
|---|---|---|---|
| **Generated extension (outpainting)** of each upscaled picture | Closest to real picture; quality varies, faces and logos at the edge need a retouch | About an hour a picture with retries | An image tool the owner chooses and runs or approves: a local model needs a download and a graphics card; an online one sends the pictures to a service |
| **Designed frame**: continue the picture's edge into a hand-made dark vignette or a hangar-style panel, the same style on all eight | Clean and consistent, clearly a frame, not picture | A script and one round of look choices; a day for all eight | Nothing new |
| **Wider source photos**: the title and some menu pictures are photographs; a wider original may exist | The real thing where it exists | Unknown; a search per picture, and not every picture will have one | Downloads the owner approves one by one |

Recommended: generated extension for the title and any picture where it works, and the designed frame as the
fallback for pictures where it does not. Claude cannot generate images itself, so the first way needs the owner's
tool.

## What a search found (2026-12-22)

The eight pictures are on-set still photos, not film frames: `title` and `back1` to `back3` from the Yavin hangar of
A New Hope, `back4` to `back7` from the Echo Base hangar of The Empire Strikes Back. `back6` and `back7` are mirrored
in the game. A still is 3:2 at most, so no single source covers both sides. Matches were made by eye; the amounts
are in widths of the game's picture, good to about 5 points. Each side needs 28%.

| Picture | Best source found | Real picture it adds | Suggested way |
|---|---|---|---|
| `title` | same photo, 1082x541 | right 12%, left none | real strip on the right, generate the rest |
| `back1` | none found | none | generate both sides |
| `back2` | same photo, 960x720 | no real gain | generate both sides |
| `back3` | same set-up, another moment, 1280x841 | right about 50%, left 7% | real right, generated left |
| `back4` | same photo, 640x379 | right 28%, left 2% | real right, generated left |
| `back5` | same photo, 639x407 | right 17%, left none | try the film's frame of the same set-up first |
| `back6` | neighbouring shot, 1280x1013 | a few percent | try the film's frame of the same set-up first |
| `back7` | same photo, 1560x891 | left 70%, right 2% | all real, if it may sit off centre |

The film has the set-up of `back5` and `back6` wide enough on both sides, at another moment and graded very blue.
Several sources are smaller than the pack's 4x scale. For generating on this machine (RTX 2070 SUPER, 8 GB) an SDXL
inpainting model fits; FLUX Fill is tight. An online tool whose rules forbid uploading other people's pictures is
not to be used. No fair test of generated grain and faces on dark stills was found, so the first step is a trial of
two pictures: `back7` (all real) and `back1` (all generated).

Not confirmed: the photographers, differences between editions, and whether larger copies exist.

## What two trials showed (2026-12-22)

Both ran on the PC and were judged in the game at 1200x540 with WIDESCREEN FILL. Nothing was put on the Thor.

- `back7` from the real photo: the same photo, mirrored and squeezed about 7% in width. It has 337 game columns
  of extra picture on the left and none on the right. Off centre fills both sides, with the game's picture moved
  right 144 columns; at WIDESCREEN OFF that shows a shifted crop, which needs a game change to avoid. Centred fills
  the left only. The join does not show at normal brightness.
- `back1` generated: an SDXL inpainting model (6.94 GB) run from a script, about 35 s a try on 5 GB of video
  memory. One try in 18 was good, so each picture needs ten or more tries and a person choosing. The middle stays
  the pack upscaler's own output.
- Reading: generate the dark Yavin pictures (`title`, `back1` to `back3`); use real photos for the bright Hoth
  pictures (`back4` to `back7`) where they exist, since generating is untested on them.

Open for the owner: whether the generated `back1` is good enough, and whether `back7` goes off centre or stays
centred with a generated right side.

## Rules that apply

- Packs and art made from the ROM stay on this machine and are never committed.
- Never stretch a picture, logo or text. The original stays pixel-exact in the middle.
- A download is asked for first, with its name, source and size.
- Tests must not need the owner's pack.

## Open questions for the owner

1. Which way for the new sides, and with which tool if generated.
2. Whether results and menu pages should all get art, or the title first and the rest later.

# Documentation

Four parts. Each fact has one home; the parts link to each other and do not repeat each other.

| Where | What it holds |
|---|---|
| [`port/`](port/README.md) | The port only: how to build, run and test it, how it works, the Thor app, rulings, and every change made to game code |
| [`game/`](game/README.md) | The original N64 game only: code architecture, file formats, game systems, and notes per source file |
| [`ISSUES.md`](ISSUES.md) | Every known bug, fault, unconfirmed guess and check still to run, in the port and in the original game code |
| [`PLANS.md`](PLANS.md) | Every planned feature and enhancement idea, one titled section each |

## Where things go

- Something is wrong today, or a ruling rests on a guess: add it to `ISSUES.md`. Remove the entry in the commit that
  fixes or confirms it.
- Someone wants more than there is today: add it to `PLANS.md`. Remove or shrink the section as the work lands, and
  describe the finished thing in `port/`.
- How the port works, or why it was built that way: `port/`. Rulings go in `port/decisions.md`, changes to game code
  in `port/boot_fixes.md`.
- How the original game works: `game/`. Nothing about the port goes there.

Finished plans and the decomp's own process notes (work log, roadmap, matching briefs, audit working reports) are
not kept here. They are in git history, and the decomp's are in the
[decomp repository](https://github.com/KramerJeff/rogue_squadron64).

## Old paths

Comments in `src/` and the files in `symbol_files/` cite game docs by the paths the decomp uses. They are left as
they are so merges from the decomp stay clean:

| Cited as | Now at |
|---|---|
| `docs/<topic>/...` | `docs/game/<topic>/...` |
| `docs/matching/reports/<name>.md` | `docs/game/source_files/<name>.md` |
| `docs/code_audit/ISSUES.md` | `docs/ISSUES.md`, "Original game code" |

What to do with docs that a decomp merge brings in at the old paths is in
[`port/decomp_merge.md`](port/decomp_merge.md).

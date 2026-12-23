# Merging from the decomp

This repository started as a clone of the matching decompilation
([`rogue_squadron64`](https://github.com/KramerJeff/rogue_squadron64)) with its history. Later decomp changes (new
names, new C for old assembly, fixes) come in with `git merge`. This file is the routine.

`decomp_merge.txt` in this folder is not documentation: it is the record of the last merge, written by a script and
read by a test. Do not edit it by hand.

## Before you start

- Do the merge on a branch, never on `master`.
- Run git on the Windows side (Git Bash), not in WSL.
- The remote is called `decomp` in these commands. Some checkouts call it `rs64`; use the name `git remote -v` shows.
  To add it:

  ```sh
  git remote add decomp https://github.com/KramerJeff/rogue_squadron64.git
  ```

## The routine

```sh
git fetch decomp
git merge --no-ff --no-commit decomp/master
git diff --cached --stat HEAD                       # what the merge really changes
sh tools/port/record_decomp_merge.sh MERGE_HEAD     # before the commit, in Git Bash
git add docs/port/decomp_merge.txt
git diff --cached --diff-filter=D --name-only HEAD -- port docs/port tools/port   # must print nothing
git commit                                          # after the tests below
```

1. **Look at the staged diff**, not the log. `git log --stat HEAD..decomp/master` shows no files for merge commits.
2. **Resolve conflicts.** They can arise in any file both sides changed: game files under `src/` and `include/`, and
   the port's own folders. In a game file, keep the port's change on top of the decomp's new code.
3. **Sort out the documentation** (next section).
4. **Record the merge** with `record_decomp_merge.sh`, and add `decomp_merge.txt`.
5. **Check that no port file is deleted** (the last `git diff`). See "The port always wins" below.
6. **Build and test**: the native build, the unit tests, the boot tests, and the Android build
   (see [`testing.md`](testing.md)). List them in the report. Then commit.

## The port always wins

The decomp's `master` still holds a copy of the port. `port/`, `tools/port/`, `docs/port/`, the root `CLAUDE.md` and
the root `README.md` in this repository always win over the decomp's copies.

If the deletion check prints anything, or the staged diff rolls any of those files back, **stop and ask the owner**.
The danger: if the decomp deletes them, git removes every such file this repository never changed, with no conflict.
The record script runs the same check and fails when it finds a deletion.

The other direction is expected and safe. This repository deleted four files from `docs/port/` when the
documentation was reorganised (`known_issues.md`, `open_guesses.md`, `enhancements.md`, `simplify_plan.md`), and the
decomp still has them. If the decomp changed one, the merge raises a modify/delete conflict: resolve it by deleting
the file again, and move anything new in it to `../ISSUES.md` or `../PLANS.md`.

## Documentation in a merge

The documentation here is laid out differently from the decomp's, so a merge needs hand work.

| In the decomp | Here |
|---|---|
| `docs/<topic>/` (for example `docs/hob_files/`, `docs/menus/`) | `docs/game/<topic>/`, same names |
| `docs/matching/reports/<file>.md` | `docs/game/source_files/<file>.md` |
| The game's architecture, in the root `README.md` | `docs/game/architecture.md` |
| `docs/HISTORY.md`, `docs/ROADMAP.md`, `docs/matching/*.md` (briefs), `docs/mips_to_c/`, `docs/code_audit/`, `docs/superpowers/` | Deleted here. They describe the decomp's process |
| Bugs and guesses in `docs/code_audit/ISSUES.md`, `docs/port/known_issues.md`, `docs/port/open_guesses.md` | `docs/ISSUES.md` |
| Plans in `docs/port/enhancements.md`, `docs/port/simplify_plan.md`, `docs/superpowers/` | `docs/PLANS.md` |

What to do with each kind of change the decomp brings:

- **A change to a game doc that exists here.** Git usually follows the rename and applies the change at the new
  path. Check the staged diff shows it under `docs/game/`.
- **A new game doc or a new per-file report.** It arrives at the decomp's path, or git reports a conflict about its
  location. Move it by hand: `git mv docs/<topic> docs/game/<topic>`, or
  `git mv docs/matching/reports/<file>.md docs/game/source_files/<file>.md`. Add a new topic to
  `docs/game/README.md`.
- **Decomp-process docs coming back** (the deleted row above). Keep them deleted: `git rm` whatever the merge adds
  or re-creates, and resolve a modify/delete conflict by deleting. If one holds a new fact about the game's code that
  matters here (a new original-game bug, say), put that fact in `docs/ISSUES.md` or the right file under
  `docs/game/`.
- **The root `README.md`.** Keep this repository's. If the decomp changed its description of the game's
  architecture, carry the change into `docs/game/architecture.md` by hand.
- After the merge, no `docs/<topic>/` folder other than `docs/game/` and `docs/port/` should exist, and `docs/`
  should hold only `README.md`, `ISSUES.md` and `PLANS.md` beside them.

The decomp's other files (`Makefile`, `roguesquadron.yaml`, `symbol_files/`, the matching tools in `tools/`) are
kept untouched here so they merge cleanly. Do not edit them. Their rules (matching, `check_func.py`,
`OBJECT MATCH`) do not apply in this repository.

## `decomp_merge.txt` and the `decomp_renames` test

The decomp renames files and symbols often. A merge can leave game code here that still uses an old name, and the
build may not notice. Git cannot be asked at test time, because git refuses this checkout inside WSL. So the merge
is recorded in a file, and a test reads the file.

**`tools/port/record_decomp_merge.sh <merged commit>`** writes `docs/port/decomp_merge.txt`:

- the first line: `merged <commit> symbols <sha256 of symbol_files/>`;
- a `file <old path> <new path>` line for each file under `src/` or `include/` that the decomp's history renamed
  (`-` when it was renamed away);
- a `symbol <old name> <new name>` line for each name in `symbol_files/` that the decomp's history changed.

Run it after `git merge --no-commit` and before the commit, with `MERGE_HEAD` as the argument.

**CTest `decomp_renames`** (`tools/port/decomp_renames.py`, no git and no remote) fails when:

- a file the decomp renamed is still at its old path, or is missing at its new one;
- code in `src/` or `include/` still uses an old `symbol_files/` name (comments and strings are skipped);
- `symbol_files/` differs from what was recorded, which means the record step was skipped.

What it cannot see: a skipped record step after a merge that only renames files; renames of struct fields, types,
locals and other names that are not in `symbol_files/`. It also fails if the port ever edits `symbol_files/`, or
reuses an old decomp name in `src/` or `include/`.

CTest `decomp_renames_tool` tests the checker itself.

## Giving back to the decomp

Field names the port worked out that the decomp still reads by raw offset are listed in
[`for_decomp.md`](for_decomp.md), batch by batch, for the decomp to take.

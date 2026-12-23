# src/mission_overlay/level_objective_handling/lv_0.c report

## Port from build-check

Compiler: Makefile default. Final: OBJECT MATCH, no functions left in asm.

- lv0_checkComplexObjectives (468): MATCH. Their version stores every getObjectiveBoolean result in a numbered
  temporary; this is not needed. Plain `getObjectiveBoolean(a) == 1 && getObjectiveBoolean(b) == 1 && ...` chains
  match (gcc's CSE produces the register-to-register compares), as does the literal "ROGUE_10" repeated three times.

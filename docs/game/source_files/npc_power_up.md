# mission_overlay/npc_power_up

One function plus the `fake_func_800EC10C` padding. Compiler: default (gcc 2.8.1 -O2).

## Depth pass

### npcPowerUpUpdate (479 insns): MATCHED

The NPC handler for bonus power-ups (`r_pow` mesh). Message 1 sets it up, 2 removes it (restores the dat item
with `insertDatItemIntoGrid` if it was not taken), 3 rises/bobs it and checks the player craft's distance against
`radius` (on pickup: `missionStats.bonus_collected++`, a 3D sound, an unlock bit in
`gGameSettings.unlockAndSettingsFlags[0]` chosen by `tmpl->kind`, and the objective count), then shrinks it away. 4
poses the `rot_a` node and submits the mesh.

Local structs (in the `.c`):
- `struct PowerUpTmpl`: the dat item (pos 0x10, rot 0x1C, scale[3] 0x28, kind 0x6C, rise/bob parameters 0x70-0x7C,
  objective[4] 0x80).
- `struct PowerUp`: the per-NPC state at `self->unk04` (mesh, tmpl, `Mat4x3 frame` at 0x08, `rot_a` material
  and node, radius, scale, rise/bob/spin state, `s8 outOfRange` at 0x6C, `u8 taken` at 0x6D).

Written from the types up, with the `build-check` fork only as a map. The fork's version used byte offsets and
two `volatile` reads to order the scale loads; neither is needed. Case 4 is the same pose code as
`radarDishPoseTop` in `npc_radar_dish`, plus one `translateMat34(m, 0, sinf(2 * spin * PI) * 0.5f, 0)` bob.

The first compile scored 2: in the largest-scale check of case 1 the target loads `scale[1]` before `scale[0]`.
A `big`/`mid` local (any operand order) did not move it. Writing the compare with no local, scale[1] first
(`if (npc->tmpl->scale[1] > npc->tmpl->scale[0])`), and an explicit `else big = npc->tmpl->scale[0];` matched.
No permuter.

Nothing needed outside the file.

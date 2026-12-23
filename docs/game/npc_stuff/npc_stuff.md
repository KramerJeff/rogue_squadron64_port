# NPC Stuff

This file is a little bare as I haven't looked into this stuff too much yet.

`func_800653B4` is an interesting function, it appers to be where a a lot (but not all) of [DAT file entries](../dat_files/dat_file.md) get some amount of setup done.
The part that has my interest is all the function pointers being referenced.
Note: there are referecnes to `D_` variables in the function but those are really function pointers.
`func_800653B4` is in the main code segment but the function pointers are for functions in the mission_overlay.
Presumably this is caused by some kind of configuration issue on my end concerning splat.

The functions referenced in that function appear to be some sort update functions for various NPC/prop items in levels.

## The slot system (`src/main/npc_slots.c`)

```cpp
typedef s32 (*npc_update)(struct NpcContext *self, u16 msgId, void *msgData);

// The NPC context. The update function (the NPC's handler) takes the context as its first argument.
struct NpcContext {
    /* 0x00 */ npc_update update_func;
    /* 0x04 */ void *ctx;     // per-NPC data: a pooled entry (allocNpcDataBlock) or the handler's own rs_malloc
    /* 0x08 */ void *frame;   // the NPC's frame (position and axes), read by getNpcFrame and the frame iterators
    /* 0x0C */ u32   mesh;    // MeshInstance the collision queries test (findSegmentObjectSphereHit)
    /* 0x10 */ u32   object;  // the mission object (createAndInitObject)
    /* 0x14 */ u16   flags;   // 1 small data entry, 4 data is rs_malloc'ed, 8 destroy deferred
    /* 0x16 */ u16   slot;    // the NPC's own slot index
    /* 0x18 */ u8    dataBlockIndex; // entry number inside its data block
    /* 0x19 */ u8    priority; // chains are kept sorted by it
    /* 0x1A */ u8    dispatchDepth; // destroy is deferred while a handler call is running
    /* 0x1B */ u8    linkCount; // number of slots in linkSlots
    /* 0x1C */ u16   linkSlots[16]; // every slot node this NPC is linked into
}; // size = 0x3C

struct NpcSlotLink {          // one slot node
    /* 0x00 */ struct NpcContext *npc; // NULL for a chain head
    /* 0x04 */ u16 next_idx;
    /* 0x06 */ u16 prev_idx;
}; // size = 0x8
```

- `gNpcSlotList`: 0x800 slot nodes. `gNpcSlotListTail` is the head of the free nodes.
- `gNpcContextArray` / `gNpcContextArrayPtrs`: 0xC0 contexts and a stack of free ones, topped by `gNpcNextOpenSlot`.
  When it runs out, `spawnNpcOfType` destroys the last idle NPC found walking back from slot 1.
- `gNpcSmallDataBlocks` / `gNpcLargeDataBlocks`: lists of 0x204C-byte blocks holding 64 entries of 0x80 bytes or 32 of
  0x100 bytes, the per-NPC data (`ctx`). Blocks are kept sorted by free count.
- A *chain* is a slot node followed by the slots of the NPCs linked behind it. `linkNpcIntoChain(head, npc)` links
  an NPC into a chain by priority; `slotDispatcherIter(head, msgId, msgData)` calls the handler of every NPC in it.
  `gNpcCategoryHeads` are the category chains (14 is the collision chain every hittable NPC joins).
- A *reference*: `createNpcReference(_, npc)` makes a fresh head with only that NPC behind it, and
  `getNextNpcIndexInChain(ref)` returns the NPC's slot while it lives, 0xFFFF after it is destroyed.
- Messages: 1 init (spawn template), 2 destroy, 3 tick (`f32 *dt`), 4 draw, 5 hit, 0x1000 return or update the
  state. The decomp repository's `docs/code_audit/phase4/p8_messages.md` lists every message kind.

## Pooled objects and scripted actor movement (`mission_overlay/object_context_pool.c`, `scripted_actor_effects.c`)

- `createAndInitObject` allocates a mission object for an NPC from the object pool (`allocObjectPoolNode`): 0x6C0-byte
  blocks of four 0x1AC-byte slots on two lists, `gObjectPoolOpenBlocks` and `gObjectPoolFullBlocks`. The NPC context's
  `object` points at the object; the object holds the NPC's slot at +0x198 (`npcSlot`) and its payload from +0x1AC.
  `destroyObjectOwnedNpcSlot` destroys the NPC once the object's `finished` flag (+0x1A4) is set.
- The object's movement type is the byte at +0x112 (`moveType`), run each frame by `dispatchEffectByActorType`:
  1. Spline path over DAT nodes (`initActorAsType1`): `pathSpeed` with sine ramps (message 9 sub-kind 5,
     `updateType1AnimRamp`), timed effect commands from the node's event table (`runActorEffectCommand`; command
     0x1A sends sub-kind 0, 0x1B a speed ramp, 0x20 sub-kind 4, 0x22 sub-kind 1, 0x23 a tilt, 0x4E sub-kind 7 through
     `gActorType4NameMsg`), wait conditions on objective booleans and counts (`setType1ActorParams`), a random bob
     and roll (`computeRandomizedOrientationFrame`) and terrain following (flags 4 and 0x10 at +0x110). The next node
     is chosen by the node's token list (`resolveScriptedNameTokenList`); at the end of the path `finished` is set.
  2. and 3. Wander inside a sphere (2) or box (3) DAT item, turning back at the edge (`initActorAsType2/3`,
     `setType2ActorVelocity`, `setType3ActorParams` set the random wander interval, angle and turn rate).
  4. Chase the player inside a box or sphere area (`initActorAsType4`), steering around obstacles: rays against the
     terrain and NPCs fill a 7x3 grid of distances (`probeActorObstacleGrid`,
     `fillObstacleGridFromHit/B`) and `pickObstacleAvoidanceDirection` picks one of eight directions from it (the
     function names predate this reading). Hitting the ground sends message 9 sub-kind 6.

// NPC message 7 handler shared by many NPC update handlers: when the message's flag is set, it turns the message
// into a kind-5 (hit / damage) message {src 0xFFFF, damage kind 7, amount} sent to the slot the message names.
// No code sends message 7 today (docs/code_audit/ISSUES.md); the turret reaches it by falling through from case 9.
// Entry point: dispatchSlotAction5IfActive.
#include "common.h"
#include "PR/ultratypes.h"
#include "main/npc_slots.h"

/* The 12-byte kind-5 hit message; padC is stack padding. */
struct UnkSlotAction5Event {
    u16 srcSlot;
    u8 pad2[2];
    s16 damageKind;
    u16 amount;
    void *hit;
    u8 padC[4];
};

/* The kind-7 message this reads. */
struct UnkSlotAction5Source {
    u8 pad0[2];
    u16 targetSlot;
    s32 active;
    u16 *amountPtr;
};

s32 dispatchSlotAction5IfActive(void *self UNUSED, struct UnkSlotAction5Source *msg) {
    struct UnkSlotAction5Event event;
    u16 *amountPtr;

    if (msg->active != 1) {
        return 0;
    }
    amountPtr = msg->amountPtr;
    event.srcSlot = 0xFFFF;
    event.damageKind = 7;
    event.amount = amountPtr[0];
    event.hit = 0;
    slotDispatcherIter(msg->targetSlot, 5, (UNIDENTIFIED_TYPE *)&event);
    return 1;
}

INCLUDE_ASM("asm/nonmatchings/mission_overlay/slot_action_dispatch", fake_func_800EFDDC);

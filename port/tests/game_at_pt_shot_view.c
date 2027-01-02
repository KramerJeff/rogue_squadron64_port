#include "mission_overlay/npc_at_pt.c"

void rs64t_at_pt_shot(void) {
    static struct AtPtSlot owner;
    static AtPt ctx;
    static __typeof__(*ctx.tmpl) tmpl;

    ctx.tmpl = &tmpl;
    owner.ctx = &ctx;
    fireAtPtCannon(&owner, 1);
}

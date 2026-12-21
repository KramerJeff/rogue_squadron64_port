#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "PR/ultratypes.h"
#include "hob.h"
#include "main/npc_slots.h"
#include "main/heavy_mech_effects.h"

#include "rs64_test.h"

RS64_ZERO_STUB(rs64t_tow_submit);
RS64_ZERO_STUB(rs64t_train_frame);
RS64_ZERO_STUB(slotDispatcherIter);

extern struct NpcContext rs64t_owner;
extern void *rs64t_found_node;
extern char *rs64t_found_name;
extern void *rs64t_spawn_arg;
extern u8 rs64t_spawn_priority;

unsigned long rs64t_heavy_node_parent(void);
unsigned long rs64t_heavy_node_mtx(void);
unsigned long rs64t_heavy_chain_parent(void);
unsigned long rs64t_heavy_chain_mtx(void);
s32 heavyMechSubEffectNpcHandler(struct NpcContext *npc, u16 msg, void *arg);
void setRandomPartLaunch(f32 *tmpl);

TEST(heavy_mech_nodes_are_mesh_nodes) {
    check(rs64t_heavy_node_parent() == offsetof(struct meshdef0_inner, parent), "heavy mech node parent");
    check(rs64t_heavy_node_mtx() == offsetof(struct meshdef0_inner, mtx), "heavy mech node matrix");
    check(rs64t_heavy_chain_parent() == offsetof(struct meshdef0_inner, parent), "chain node parent");
    check(rs64t_heavy_chain_mtx() == offsetof(struct meshdef0_inner, mtx), "chain node matrix");
}

static struct meshdef0_inner gPartParent;
static struct meshdef0_inner gPart;

TEST(heavy_mech_part_detaches_by_name) {
    static union {
        u8 b[0x100];
        f32 f[0x40];
    } d;
    struct NpcContext npc;
    struct HeavyMechPartTmpl tmpl;
    int i, ok;

    memset(&d, 0, sizeof(d));
    memset(&npc, 0, sizeof(npc));
    memset(&gPartParent, 0, sizeof(gPartParent));
    memset(&gPart, 0, sizeof(gPart));
    memset(&tmpl, 0, sizeof(tmpl));
    for (i = 0; i < 3; i++) {
        gPartParent.mtx[i][i] = 1.0f;
    }
    for (i = 0; i < 12; i++) {
        ((f32 *)gPart.mtx)[i] = (f32)(i + 1);
    }
    gPart.parent = (struct meshdef0 *)&gPartParent;
    gPartParent.firstChild = (struct meshdef0 *)&gPart;
    rs64t_found_node = &gPart;
    npc.ctx = (void *)&d;
    npc.slot = 3;
    tmpl.ownerSlot = 5;
    tmpl.name = "joint_4";
    tmpl.velocity[0] = 1.5f;
    tmpl.velocity[1] = 2.5f;
    tmpl.velocity[2] = 3.5f;
    tmpl.accelY = 8.0f;
    tmpl.timer = 4.0f;
    tmpl.bounce = 0.5f;
    tmpl.pivot[0] = 0.25f;
    tmpl.pivot[1] = 0.75f;
    tmpl.pivot[2] = 1.25f;
    tmpl.spinRate = 90.0f;
    heavyMechSubEffectNpcHandler(&npc, 1, &tmpl);
    check(rs64t_found_name == tmpl.name, "heavy mech part looks up the template's node name");
    check(*(u16 *)d.b == 0x105, "heavy mech part refers to the template's owner");
    check(npc.frame == (void *)(d.b + 8), "heavy mech part frame is its state's frame");
    check(gPart.parent == NULL && gPartParent.firstChild == NULL, "heavy mech part is unlinked from its parent");
    ok = 1;
    for (i = 0; i < 9; i++) {
        ok = ok && d.f[0x44 / 4 + i] == (f32)(i + 1);
    }
    check(ok, "heavy mech part rest matrix is the node matrix");
    check(d.f[0x2C / 4] == 1.5f && d.f[0x30 / 4] == 2.5f && d.f[0x34 / 4] == 3.5f, "heavy mech part velocity");
    check(d.f[0x38 / 4] == 8.0f && d.f[0x40 / 4] == 4.0f && d.f[0x3C / 4] == 0.5f, "heavy mech part gravity, timer and bounce");
    check(d.f[0x74 / 4] == 0.25f && d.f[0x78 / 4] == 0.75f && d.f[0x7C / 4] == 1.25f, "heavy mech part pivot");
    check(d.f[0x8C / 4] == 90.0f, "heavy mech part spin rate");
}

TEST(heavy_mech_launch_fills_the_template) {
    struct HeavyMechPartTmpl tmpl;

    memset(&tmpl, 0, sizeof(tmpl));
    tmpl.ownerSlot = 0x1234;
    tmpl.name = "base";
    setRandomPartLaunch((f32 *)&tmpl);
    check(tmpl.ownerSlot == 0x1234 && strcmp(tmpl.name, "base") == 0, "launch keeps the owner and name");
    check(tmpl.accelY == 8.0f && tmpl.timer == -2.0f && tmpl.bounce == 0.5f, "launch gravity, timer and bounce");
    check(tmpl.pivot[0] == 0.0f && tmpl.pivot[1] == -0.05f && tmpl.pivot[2] == 0.0f, "launch pivot");
    check(tmpl.spinRate == 360.0f, "launch spin rate");
}

TEST(heavy_mech_spawn_takes_the_owner_slot) {
    struct HeavyMechPartTmpl tmpl;

    memset(&tmpl, 0, sizeof(tmpl));
    memset(&rs64t_owner, 0, sizeof(rs64t_owner));
    rs64t_owner.slot = 0x42;
    rs64t_owner.priority = 6;
    spawnHeavyMechSubEffect((struct UnkHeavyMechTemplate *)&tmpl, (struct UnkHeavyMechSource *)&rs64t_owner, "atst_hed");
    check(tmpl.ownerSlot == 0x42, "spawn writes the owner's slot");
    check(tmpl.name != NULL && strcmp(tmpl.name, "atst_hed") == 0, "spawn writes the node name");
    check(rs64t_spawn_arg == &tmpl && rs64t_spawn_priority == 7, "spawn priority is the owner's plus one");
}

int rs64t_colored_effect_takes_a_position(void);

int rs64t_train_link_index(void);
int rs64t_train_car_template(void);
int rs64t_train_guided_gun_fits(void);

int rs64t_tow_segment_matrix(void);

TEST(level_views_keep_whole_pointers) {
    check(rs64t_colored_effect_takes_a_position(), "colored hit effect keeps the whole position pointer");
    check(rs64t_train_link_index(), "train car links take the index from the low half of the swapped word");
    check(rs64t_train_car_template(), "train car templates come from the type 0 list");
    check(rs64t_train_guided_gun_fits(), "train car guided gun state holds an actor gun");
    check(rs64t_tow_segment_matrix(), "tow cable segments draw through their mesh node matrix");
}

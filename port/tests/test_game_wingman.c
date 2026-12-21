#include "mission_overlay/npc_wingman.c"

static struct object_entry wingEntry;
static struct MeshInstance wingMesh;
static u8 wingNode[0x80];

struct MeshInstance *instantiateHobObjectByName(char *name) {
    (void)name;
    return &wingMesh;
}

s32 createAndInitObject(struct ActorObject **out, s32 kind, struct NpcContext *npc,
                        void (*init)(struct NpcContext *, void *, struct UnkObjectSpawnData *), struct UnkObjectSpawnData *data) {
    (void)kind;
    (void)npc;
    (void)init;
    (void)data;
    *out = NULL;
    return 0;
}

void initActorGun(struct ActorObject *obj, f32 a, f32 b, f32 c, f32 d, void *cb, s32 gun, f32 speed, f32 range, f32 jitter) {
}

u16 linkNpcIntoChain(u16 head, struct NpcContext *npc) {
    (void)head;
    (void)npc;
    return 0;
}

u16 spawnNpcOfType(npc_update fn, void *arg, u32 flags, u8 priority) {
    (void)fn;
    (void)arg;
    (void)flags;
    (void)priority;
    return 0xFFFF;
}

static u8 testShadow[0x100];

struct CraftShadow *allocateCraftShadow(f32 a, f32 b, u16 c) {
    return (struct CraftShadow *)testShadow;
}

s32 setNpcHealth(struct ActorObject *obj, s32 *health, void *def) {
    return 1;
}

void initActorTargeting(struct ActorObject *obj, f32 a, f32 b, f32 c, f32 d) {
}

void setObjectDetailLevel(struct ActorObject *obj, s32 level) {
}

void *findMeshInstanceNodeByName(struct UnkHmtOwner *mesh, char *name, s32 *out) {
    (void)mesh;
    (void)name;
    (void)out;
    return wingNode;
}

u16 gNpcCategoryHeads[0x20];
s32 gMissionDifficulty;

void rs_memset(void *p, u8 c, u32 n) {
    __builtin_memset(p, c, n);
}

int rs64t_wingman_spawn(u32 *item, f32 *got, void **ctx, void **frame, u32 *mesh) {
    static struct NpcContext npc;
    static u8 block[0x200];
    WmObj *wm = (WmObj *)block;
    wingEntry.afloat = 4.0f;
    wingEntry.afloat_list[2] = 3.0f;
    __builtin_memset(wingMesh.meshdef0[0].mtx, 0, sizeof(wingMesh.meshdef0[0].mtx));
    wingMesh.object_entry = &wingEntry;
    npc.ctx = (void *)block;
    npc.slot = 7;
    npcWingmanUpdate(&npc, 1, item);
    got[0] = wm->scale;
    got[1] = wm->radius;
    got[2] = wingMesh.meshdef0[0].mtx[3][0];
    got[3] = wingMesh.meshdef0[0].mtx[3][1];
    got[4] = wingMesh.meshdef0[0].mtx[3][2];
    *ctx = (void *)npc.ctx;
    *frame = (void *)npc.frame;
    *mesh = npc.mesh;
    return wm->type;
}

int rs64t_wingman_reset(u32 *item, f32 *wingRate) {
    static struct NpcContext npc;
    static u8 block[0x200];
    WmObj *wm = (WmObj *)block;
    __builtin_memset(block, 0xAA, sizeof(block));
    wm->rec = (u8 *)item;
    wm->obj = NULL;
    npc.ctx = (void *)block;
    npcWingmanResetState(&npc, NULL, NULL);
    *wingRate = wm->wingRate;
    return wm->mode;
}

void *rs64t_wingman_mesh(void) {
    return &wingMesh;
}



int rs64t_tie_spawn(u32 *item, void **ctx, void **frame, u32 *mesh, void **lod) {
    static struct NpcContext npc;
    static u8 block[0x200];
    wingMesh.object_entry = &wingEntry;
    wingMesh.lodDistances = NULL;
    npc.ctx = (void *)block;
    npc.flags = 0;
    npcTieVariantUpdate(&npc, 1, item);
    *ctx = (void *)npc.ctx;
    *frame = (void *)npc.frame;
    *mesh = npc.mesh;
    *lod = (void *)wingMesh.lodDistances;
    return wingMesh.object_entry == &wingEntry;
}

f32 rs64t_tie_radius(u32 *item) {
    static struct NpcContext npc;
    static u8 block[0x200];
    wingMesh.object_entry = &wingEntry;
    npc.ctx = (void *)block;
    npc.flags = 0;
    npcTieVariantUpdate(&npc, 1, item);
    return ((TvObj *)block)->radius;
}

int rs64t_tie_reset(u32 *item) {
    static struct NpcContext npc;
    static u8 block[0x200];
    TvObj *tie = (TvObj *)block;
    __builtin_memset(block, 0xAA, sizeof(block));
    tie->def = (u8 *)item;
    tie->obj = NULL;
    npc.ctx = (void *)block;
    npcTieVariantResetState(&npc, NULL, NULL);
    return tie->state == 0 && tie->dropActive == 0;
}

#include <stdio.h>

#include "rs64_test.h"




int rs64t_probe_spawn(u32 *item, f32 *got, void **frame);
int rs64t_probe_reset(u32 *item);

int rs64t_troop_init(f32 *runSpeed);

int rs64t_phased_spawn(u32 *item, f32 *got, void **ctx, void **frame, u32 *mesh, u32 *object);
int rs64t_phased_init(u32 *item, f32 *pathSpeed);

f32 rs64t_tie_radius(u32 *item);

TEST(tie_radius_comes_from_the_object_bounds) {
    static u32 item[0x40];
    __builtin_memset(item, 0, sizeof(item));
    ((u16 *)item)[0] = 0x0C;
    item[0x8C / 4] = 0xC0;
    ((char *)item)[0xC0] = '-';
    *(f32 *)((u8 *)item + 0x28) = 3.0f;
    wingEntry.afloat_list[2] = 2.0f;
    check(rs64t_tie_radius(item) == 6.0f, "TIE radius is the object bound radius times the item scale");
}

TEST(wingman_spawn_reads_its_item_and_mesh_by_name) {
    static u32 item[0x40];
    f32 got[5];
    f32 v;
    void *ctx;
    void *frame;
    u32 mesh;
    int type;
    v = 1.0f; __builtin_memcpy(&item[0x10 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x14 / 4], &v, 4);
    v = 3.0f; __builtin_memcpy(&item[0x18 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x28 / 4], &v, 4); __builtin_memcpy(&item[0x2C / 4], &v, 4); __builtin_memcpy(&item[0x30 / 4], &v, 4);
    item[0x8C / 4] = 1;
    item[0x94 / 4] = 0xC0;
    ((char *)item)[0xC0] = '-';
    type = rs64t_wingman_spawn(item, got, &ctx, &frame, &mesh);
    check(type == 1, "wingman craft type is the word at 0x8C");
    check(got[0] == 0.5f, "wingman scale divides by the object size");
    check(got[1] == 6.0f, "wingman radius is the object radius times the scale");
    check(got[2] == 1.0f && got[3] == 2.0f && got[4] == 3.0f, "wingman mesh matrix is placed at the item");
    check(ctx != NULL && frame == ctx, "wingman frame is its context, context untouched");
    check(mesh == (u32)(uintptr_t)rs64t_wingman_mesh(), "wingman npc holds its mesh");
}

TEST(wingman_reset_opens_the_s_foils_from_its_item) {
    static u32 item[0x40];
    f32 rate;
    int mode;
    item[0xB4 / 4] = 1;
    mode = rs64t_wingman_reset(item, &rate);
    check(mode == 0, "wingman reset flies when it has health");
    check(rate == 0.0f, "wingman reset stops the S-foils");
}

TEST(tie_spawn_keeps_its_mesh_by_name) {
    static u32 item[0x40];
    void *ctx;
    void *frame;
    void *lod;
    u32 mesh;
    int entryKept;
    ((u16 *)item)[0] = 0x0C;
    item[0x8C / 4] = 0xC0;
    ((char *)item)[0xC0] = '-';
    entryKept = rs64t_tie_spawn(item, &ctx, &frame, &mesh, &lod);
    check(entryKept, "TIE spawn leaves the mesh's object entry alone");
    check(lod == (void *)gTieVariantLodDistances, "TIE spawn sets the mesh's LOD distances");
    check(ctx != NULL && frame == ctx, "TIE frame is its context, context untouched");
    check(mesh == (u32)(uintptr_t)rs64t_wingman_mesh(), "TIE npc holds its mesh");
}

TEST(tie_reset_clears_its_state) {
    static u32 item[0x40];
    check(rs64t_tie_reset(item), "TIE reset clears its state and drop run");
}

TEST(probe_spawn_reads_its_mesh_by_name) {
    static u32 item[0x40];
    f32 got[4];
    f32 v;
    void *frame;
    int own;
    wingEntry.afloat_list[2] = 3.0f;
    __builtin_memset(wingMesh.meshdef0[0].mtx, 0, sizeof(wingMesh.meshdef0[0].mtx));
    v = 1.0f; __builtin_memcpy(&item[0x10 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x14 / 4], &v, 4);
    v = 3.0f; __builtin_memcpy(&item[0x18 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x28 / 4], &v, 4);
    item[0x8C / 4] = 0xC0;
    ((char *)item)[0xC0] = '-';
    own = rs64t_probe_spawn(item, got, &frame);
    check(own, "probe keeps the block it allocated");
    check(got[0] == 6.0f, "probe radius is the object radius times the scale");
    check(got[1] == 1.0f && got[2] == 2.0f && got[3] == 3.0f, "probe mesh matrix is placed at the item");
}

TEST(probe_reset_reads_its_context) {
    static u32 item[0x40];
    check(rs64t_probe_reset(item), "probe reset clears its state and timer");
}

TEST(troop_init_reads_its_context) {
    f32 speed = 0.0f;
    int ok = rs64t_troop_init(&speed);
    check(ok, "ground troop init clears its state and sets its turn rate");
    check(speed == 3.0f, "ground troop run speed comes from its template");
}

TEST(phased_craft_spawn_reads_its_mesh_by_name) {
    static u32 item[0x40];
    f32 got[4];
    f32 v;
    void *ctx;
    void *frame;
    u32 mesh;
    u32 object;
    int variant;
    wingEntry.afloat_list[2] = 3.0f;
    __builtin_memset(wingMesh.meshdef0[0].mtx, 0, sizeof(wingMesh.meshdef0[0].mtx));
    v = 1.0f; __builtin_memcpy(&item[0x10 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x14 / 4], &v, 4);
    v = 3.0f; __builtin_memcpy(&item[0x18 / 4], &v, 4);
    v = 2.0f; __builtin_memcpy(&item[0x28 / 4], &v, 4); __builtin_memcpy(&item[0x2C / 4], &v, 4); __builtin_memcpy(&item[0x30 / 4], &v, 4);
    ((u16 *)item)[0x8E / 2] = 2;
    item[0x90 / 4] = 0xC0;
    ((char *)item)[0xC0] = '-';
    variant = rs64t_phased_spawn(item, got, &ctx, &frame, &mesh, &object);
    check(variant == 2, "phased craft variant from its item");
    check(got[0] == 6.0f, "phased craft radius is the object radius times the scale");
    check(got[1] == 1.0f && got[2] == 2.0f && got[3] == 3.0f, "phased craft mesh matrix is placed at the item");
    check(ctx != NULL && frame == ctx, "phased craft frame is its context, context untouched");
    check(mesh == (u32)(uintptr_t)rs64t_wingman_mesh() && object == 0x1234, "phased craft npc holds its mesh, object untouched");
}

TEST(phased_craft_init_reads_its_context) {
    static u32 item[0x40];
    f32 speed = 0.0f;
    f32 v = 4.0f;
    __builtin_memcpy(&item[0x94 / 4], &v, 4);
    check(rs64t_phased_init(item, &speed), "phased craft init clears its state");
    check(speed == 4.0f, "phased craft path speed from its item");
}

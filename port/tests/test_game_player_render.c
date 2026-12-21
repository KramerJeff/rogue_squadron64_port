#include "PR/ultratypes.h"
#include "main/scene_slots.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "player.h"
#include "main/scene_slot_types.h"
#include "game_settings.h"

#include <stdio.h>
#include <string.h>

int rs64t_ywing_render(struct NpcContext *self, void *msg);
int rs64t_awing_render(struct NpcContext *self, void *msg);
int rs64t_vwing_render(struct NpcContext *self, void *msg);
int rs64t_naboo_starfighter_render(struct NpcContext *self, void *msg);
int rs64t_snow_speeder_player_views(void);
int rs64t_awing_spawn(struct NpcContext *self, void *arg);
int rs64t_falcon_spawn(struct NpcContext *self, void *arg);
int rs64t_tie_interceptor_spawn(struct NpcContext *self, void *arg);
int rs64t_vwing_spawn(struct NpcContext *self, void *arg);
unsigned long rs64t_awing_state_size(void);
unsigned long rs64t_falcon_state_size(void);
unsigned long rs64t_tie_interceptor_state_size(void);
unsigned long rs64t_tie_interceptor_fire_size(void);
unsigned long rs64t_vwing_state_size(void);
int rs64t_awing_spawned(void *ctx, void *node);
int rs64t_vwing_spawned(void *ctx, void *node);
void rs64t_awing_pose(void *obj, struct meshdef0 *node);
void rs64t_vwing_pose(void *obj, struct meshdef0 *node);
void rs64t_ywing_pose(void *obj, struct meshdef0 *node);
void rs64t_snow_speeder_pose(void *obj, struct meshdef0 *node);
int rs64t_xwing_spawn(struct NpcContext *self, void *arg);

#include "rs64_test.h"

RS64_ZERO_STUB(allocateCraftAnimationStateForSlot);
RS64_ZERO_STUB(allocateCraftShadow);
RS64_ZERO_STUB(countTrailingZeros16);
RS64_ZERO_STUB(gButtonHoldTime);
RS64_ZERO_STUB(gControllerBindings);
RS64_ZERO_STUB(initPlayerCraftMovementMode);
RS64_ZERO_STUB(linkNpcIntoChain);
RS64_ZERO_STUB(loadPlayerStartPosition);
RS64_ZERO_STUB(refreshPlayerSecondaryWeaponHud);
RS64_ZERO_STUB(releaseMeshInstanceId);
RS64_ZERO_STUB(rotateMat34X);
RS64_ZERO_STUB(rotateMat34Y);
RS64_ZERO_STUB(rs64t_awing_accumulate);
RS64_ZERO_STUB(rs64t_awing_attach);
RS64_ZERO_STUB(rs64t_awing_cue);
RS64_ZERO_STUB(rs64t_awing_rotate);
RS64_ZERO_STUB(updatePlayerHudFrame);

static void *drawnCtx;
static void *shadowCtx;
static void *shadowPath;

struct player_struct gPlayers[4];
struct SceneViewSlot gSceneViewSlots[4];
u32 gMissionFlags;
struct GameSettings gGameSettings;

s32 submitMeshInstanceIfVisible(struct UnkRenderCtx *ctx, struct MeshInstance *mesh, Vec3f pos, f32 r) {
    drawnCtx = ctx;
    return 0;
}

void updateCraftShadow(void *path, void *ctx, void *basis, void *shadow) {
    shadowPath = path;
    shadowCtx = ctx;
}

static u32 firstAllocSize;
static int allocCount;
static struct MeshInstance spawnMesh;

void *rs_malloc(u32 size, u16 flags) {
    if (allocCount++ == 0) {
        firstAllocSize = size;
    }
    static u8 pool[0x8000] __attribute__((aligned(16)));
    static u32 used;
    void *p;

    if (used + size + 0x400 > sizeof(pool)) {
        used = 0;
    }
    p = &pool[used];
    memset(p, 0, size + 0x400);
    used += (size + 0x40F) & ~0xFu;
    return p;
}

struct MeshInstance *instantiateHobObjectByName(char *name) {
    return &spawnMesh;
}

u16 spawnNpcOfType(npc_update fn, void *args, u32 a, u8 b) {
    return 0xFFFF;
}

u16 gNpcCategoryHeads[0x20];

static struct meshdef0 spawnNode;
static void *identityMtx;

void *findMeshInstanceNodeByName(struct UnkHmtOwner *owner, char *name, s32 *out) {
    if (out != NULL) {
        *out = (s32)(uintptr_t)&spawnNode;
    }
    return &spawnNode;
}

void setMat34Identity(Mat4x3 m) {
    identityMtx = m;
}

static void *eulerMtx;

void buildRotationMatrixFromEulerAngles(void *m, f32 x, f32 y, f32 z) {
    eulerMtx = m;
}

static void spawn_allocates_the_whole_state(int (*spawn)(struct NpcContext *, void *), unsigned long size, const char *what) {
    struct NpcContext self;
    f32 arg[8];

    memset(&self, 0, sizeof(self));
    memset(arg, 0, sizeof(arg));
    memset(gPlayers, 0, sizeof(gPlayers));
    allocCount = 0;
    firstAllocSize = 0;
    spawn(&self, arg);
    check(allocCount > 0 && firstAllocSize >= size, what);
}

static void spawn_fills_the_state_by_name(int (*spawn)(struct NpcContext *, void *), int (*spawned)(void *, void *), const char *what) {
    struct NpcContext self;
    f32 arg[8];

    memset(&self, 0, sizeof(self));
    memset(arg, 0, sizeof(arg));
    memset(gPlayers, 0, sizeof(gPlayers));
    spawn(&self, arg);
    check(self.ctx != NULL && spawned(self.ctx, &spawnNode), what);
}

static void pose_writes_the_node_matrix(void (*pose)(void *, struct meshdef0 *), const char *what) {
    static struct meshdef0_inner obj;
    static struct meshdef0 def;

    identityMtx = NULL;
    pose(&obj, &def);
    check(identityMtx == (void *)obj.mtx, what);
}

static void render_message_reaches_the_draw(int (*render)(struct NpcContext *, void *), const char *what) {
    static u8 state[0x1000];
    static struct CameraObject camera;
    struct NpcContext self;
    struct NpcRenderMsg msg;
    s32 i;

    memset(&self, 0, sizeof(self));
    memset(&msg, 0, sizeof(msg));
    memset(gPlayers, 0, sizeof(gPlayers));
    self.ctx = state;
    for (i = 0; i < 4; i++) {
        gSceneViewSlots[i].camera = &camera;
    }
    msg.ctx = (struct UnkRenderCtx *)(uintptr_t)0x123456789A00ULL;
    msg.path = (struct CraftNode **)(uintptr_t)0x2468ACE01200ULL;
    drawnCtx = shadowCtx = shadowPath = NULL;
    render(&self, &msg);
    check(drawnCtx == (void *)msg.ctx && shadowCtx == (void *)msg.ctx && shadowPath == (void *)msg.path, what);
}

int rs64t_awing_gun_yaw(void);
int rs64t_snow_speeder_releases_its_cable(void);

TEST(player_craft_draw_through_their_own_state) {
    check(rs64t_awing_gun_yaw(), "a-wing cockpit blasters read the gun yaw by name");
    check(rs64t_snow_speeder_releases_its_cable(), "snowspeeder releases its cable through its own state");
    render_message_reaches_the_draw(rs64t_ywing_render, "y-wing draws through the whole render message");
    render_message_reaches_the_draw(rs64t_awing_render, "a-wing draws through the whole render message");
    render_message_reaches_the_draw(rs64t_vwing_render, "v-wing draws through the whole render message");
    render_message_reaches_the_draw(rs64t_naboo_starfighter_render, "naboo starfighter draws through the whole render message");
    memset(gPlayers, 0, sizeof(gPlayers));
    gPlayers[1].inner.stateFlags.flags = 0x1234;
    check(rs64t_snow_speeder_player_views(), "snow speeder reads the player's flags and matrix by name");
    spawn_allocates_the_whole_state(rs64t_awing_spawn, rs64t_awing_state_size(), "a-wing allocates its whole state");
    spawn_allocates_the_whole_state(rs64t_falcon_spawn, rs64t_falcon_state_size(), "falcon allocates its whole state");
    spawn_allocates_the_whole_state(rs64t_tie_interceptor_spawn, rs64t_tie_interceptor_state_size(), "tie interceptor allocation holds its flight view");
    spawn_allocates_the_whole_state(rs64t_tie_interceptor_spawn, rs64t_tie_interceptor_fire_size(), "tie interceptor allocation holds its weapons view");
    spawn_allocates_the_whole_state(rs64t_vwing_spawn, rs64t_vwing_state_size(), "v-wing allocates its whole state");
    spawn_fills_the_state_by_name(rs64t_awing_spawn, rs64t_awing_spawned, "a-wing keeps its nodes and lock target by name");
    spawn_fills_the_state_by_name(rs64t_vwing_spawn, rs64t_vwing_spawned, "v-wing keeps its nodes and lock target by name");
    pose_writes_the_node_matrix(rs64t_awing_pose, "a-wing poses the node's matrix");
    pose_writes_the_node_matrix(rs64t_vwing_pose, "v-wing poses the node's matrix");
    pose_writes_the_node_matrix(rs64t_ywing_pose, "y-wing poses the node's matrix");
    pose_writes_the_node_matrix(rs64t_snow_speeder_pose, "snow speeder poses the flap node's matrix");
    {
        struct NpcContext self;
        f32 arg[8];

        memset(&self, 0, sizeof(self));
        memset(arg, 0, sizeof(arg));
        memset(gPlayers, 0, sizeof(gPlayers));
        eulerMtx = NULL;
        rs64t_xwing_spawn(&self, arg);
        check(eulerMtx == (void *)spawnNode.inner.mtx, "x-wing folds its wings through the node's matrix");
    }
}

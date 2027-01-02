#include "main/debris_npcs.c"

#include "main/random_numbers.h"
#include "rs64_test.h"

extern u32 rngSeed;

RS64_ZERO_STUB(load_hmt_and_hob);
RS64_ZERO_STUB(releaseMeshInstance);
RS64_ZERO_STUB(resetMeshFrameStamp);

struct GameSettings gGameSettings;
enum Level gCurrentLevel;
static u8 spriteSheet[0x100] __attribute__((aligned(16)));
u8 *gParticleSprites = spriteSheet;

static struct object_entry entry;
static struct meshdef0 root;
static struct MeshInstance model;
static f32 lodTables[32] __attribute__((aligned(64)));
static u8 freeSlots[4] = { 1, 2, 3, 4 };
static Mat4x3 cachedMatrices[8];
static f32 modelX;

u8 isHobObjectLoaded(char *name) {
    return __builtin_strcmp(name, "probe_droid") == 0;
}

struct MeshInstance *instantiateHobObjectByName(char *name) {
    return &model;
}

s32 findAttachPointByName(struct UnkNameTreeOwner *inst, u8 *name, s32 *outIndex) {
    *outIndex = 0;
    return 1;
}

s32 computeNamedAttachPointTransform(struct MeshInstance *inst, u8 *name, s32 idx, s32 *entryIndex, f32 *out, Mat4x3 nodeMtx,
                                     s32 useNodeMtx) {
    __builtin_memset(out, 0, sizeof(Mat4x3));
    out[0] = modelX;
    return 1;
}

void *rs_malloc(u32 size, u16 tag) {
    static u8 heap[0x8000] __attribute__((aligned(16)));

    checkf(size <= sizeof(heap), "the test heap is full");
    return heap;
}

static s16 drawGlowAt(struct GlowNode *glow, f32 x) {
    static u8 sceneNode[sizeof(struct UnkDatListOwner)] __attribute__((aligned(16)));
    struct UnkDatCamera camera;

    __builtin_memset(&camera, 0, sizeof(camera));
    __builtin_memset(sceneNode, 0, sizeof(sceneNode));
    camera.sceneNode = (struct UnkDatListOwner *)sceneNode;
    modelX = x;
    queueMeshGlowsForDraw(glow, (struct UnkDatAttachOwner *)&model, &camera);
    return glow->relX;
}

static void resetGlow(struct GlowNode *glow) {
    __builtin_memset(glow, 0, sizeof(*glow));
    __builtin_memset(&model, 0, sizeof(model));
    gGlowMatrixFreeCount = 4;
    gGlowMatrixFreeList = (void *)freeSlots;
    gGlowMatrixCache = (void *)cachedMatrices;
}

TEST(a_loaded_model_gets_its_glow_lights) {
    struct GlowNode glow;

    resetGlow(&glow);
    __builtin_memset(&root, 0, sizeof(root));
    entry.meshdef0 = &root;
    model.object_entry = &entry;
    loadSfxAsset();
    check(root.inner.firstChild == NULL, "the glow flags leave the child pointer alone");
    createMeshGlows(&glow, &model);
    checkf(glow.glowType == 0x11, "the probe droid's glow type is 0x%x, want 0x11", glow.glowType);
}

TEST(a_glow_can_start_anywhere_without_a_random_number) {
    struct GlowNode glow;

    resetGlow(&glow);
    __builtin_memset(&root, 0, sizeof(root));
    entry.meshdef0 = &root;
    model.object_entry = &entry;
    loadSfxAsset();
    rngSeed = 1;
    createMeshGlowsFrom(&glow, &model, 0x123);
    check(glow.glowType == 0x11 && glow.blinkProgress == 0x123, "it starts where it is told");
    check(rngSeed == 1, "no random number is drawn");
    createMeshGlows(&glow, &model);
    setRngSeed(1);
    checkf(glow.blinkProgress == (rand() & 0x7FF), "the game's own glow starts at %d", glow.blinkProgress);
}

TEST(a_glow_follows_a_moving_model) {
    struct GlowNode glow;
    s16 before;
    s16 after;

    resetGlow(&glow);
    model.lodDistances = &lodTables[8];
    before = drawGlowAt(&glow, 5.0f);
    after = drawGlowAt(&glow, 50.0f);
    checkf(before != after, "the glow stayed at %d after the model moved", before);
}

TEST(the_glow_of_a_still_model_is_worked_out_once) {
    struct GlowNode glow;

    resetGlow(&glow);
    model.flags = 0x20;
    drawGlowAt(&glow, 5.0f);
    check(glow.matrixSlot != 0, "a still model keeps its glow matrix");
}

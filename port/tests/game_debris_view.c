#include "main/craft_npc_spawning.c"

#include <stddef.h>

#include "../src/debug/state_print.h"

_Static_assert(offsetof(struct DebrisParams, u6C) == 0x6C, "debris health at 0x6C");
_Static_assert(offsetof(struct DebrisParams, detailLevel) == 0x88, "debris detail level at 0x88");
_Static_assert(offsetof(struct DebrisParams, variant) == 0x90, "debris variant at 0x90");
_Static_assert(offsetof(struct DebrisParams, noSecondSlot) == 0xA4, "debris second slot flag at 0xA4");
_Static_assert(sizeof(((struct DebrisParams *)0)->name) == 4, "debris mesh name is a 32-bit arena address");
_Static_assert(offsetof(struct Rs64DebrisView, item) == offsetof(struct DebrisState, params), "the debug view reads the building's level item");

void rs64t_shadow_face(int texture, int whole, int k, u16 vertex[4], u32 st[4], u8 *alpha) {
    struct CraftShadow *shadow;
    u8 *f;
    u32 layout;
    int i;

    for (i = 0; i < 14; i++) {
        gCraftShadowTextureIds[i] = 0x10 + i;
    }
    shadow = allocateCraftShadow(1.0f, 1.0f, whole ? texture : 2);
    shadow->alphaScale = 0.5f;
    shadow->occlusionTestDelay = 100;
    updateCraftShadow(NULL, NULL, NULL, shadow);
    f = (u8 *)&shadow->quads[k];
    layout = *(u32 *)(f + 4);
    __builtin_memcpy(vertex, f + ((layout >> 16) & 0xFC), 8);
    __builtin_memcpy(st, f + (layout & 0x3F) * 4, 16);
    *alpha = f[((layout >> 10) & 0xFC) + 3];
}

extern struct NpcContext *rs64t_spawn_into;

struct hmp_context gLevelTerrain;
u32 gFrameCounter;

static f32 shadowPos[3];

f32 sampleTerrainHeightAtWorldXz(f32 x, f32 z, void *unused, f32 *out) {
    return 0.0f;
}

void buildTranslationMat34(Mat4x3 m, f32 x, f32 y, f32 z) {
    shadowPos[0] = x;
    shadowPos[1] = y;
    shadowPos[2] = z;
}

u16 rs64t_spawned_shadow(int fading, f32 pos[3], f32 size[2]) {
    static struct NpcContext self;
    static u32 state[8] __attribute__((aligned(8)));
    static f32 light[8];
    f32 basis[9] = { 3, 0, 5, 0, 0, 1, 0, 1, 0 };
    struct CraftShadow *shadow;
    int i;

    for (i = 0; i < 14; i++) {
        gCraftShadowTextureIds[i] = 0x10 + i;
    }
    self.ctx = state;
    gLevelTerrain.lights[0] = (void *)light;
    gShadowOcclusionTestFrame = gFrameCounter;
    gShadowOcclusionTestCount = 3;
    rs64t_spawn_into = &self;
    if (fading) {
        spawnFadingShadowNpc(3.0f, 5.0f, 0.25f, 0.5f, 12);
        shadow = ((struct StubMarkerState *)state)->ctx;
    } else {
        spawnStaticShadowNpc(basis, 0.25f, 0.5f, 12);
        shadow = ((struct SplineWalkerState *)state)->ctx;
    }
    rs64t_spawn_into = NULL;
    __builtin_memcpy(pos, shadowPos, sizeof(shadowPos));
    size[0] = shadow->halfWidth;
    size[1] = shadow->halfLength;
    return shadow->quads[0].tex >> 16;
}

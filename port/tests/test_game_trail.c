#include "main/debris_npcs.c"

#include <stddef.h>
#include <stdio.h>

#include "rs64_test.h"

#define SEGMENTS 3
#define FOLLOWED 5

RS64_ZERO_STUB(getNpcFrame);
RS64_ZERO_STUB(getPlayerNpcSlot);
RS64_ZERO_STUB(isHobObjectLoaded);
RS64_ZERO_STUB(load_hmt_and_hob);
RS64_ZERO_STUB(resetMeshFrameStamp);
RS64_ZERO_STUB(setMat34Identity);

static u16 sprites[0x20];
u8 *gParticleSprites = (u8 *)sprites;
struct GameSettings gGameSettings;
enum Level gCurrentLevel = 1;

u8 isSphereInViewFrustum(void *view, void *list, void *pos, f32 radius, f32 *out) {
    (void)view;
    (void)list;
    (void)pos;
    (void)radius;
    (void)out;
    return 1;
}

static void corners(const struct UnkSfxQuad *q, u32 start, u32 end, const char *name, int k) {
    const u32 want[4] = { start, 0x10000000 | start, 0x10000000 | end, end };
    u32 st[4];
    int i;

    __builtin_memcpy(st, (const u8 *)q + (q->stuffedData & 0x3F) * 4, sizeof(st));
    for (i = 0; i < 4; i++) {
        checkf(st[i] == want[i], "%s trail, quad %d corner %d: texture word %08x, want %08x", name, k, i, (unsigned)st[i],
               (unsigned)want[i]);
    }
}

TEST(a_new_trail_runs_along_its_picture) {
    int k;

    loadSfxAsset();
    for (k = 0; k < 7; k++) {
        corners(&gTrailRenderNodeTemplate.quads[k], ((7 - k) << 12) / 7, ((6 - k) << 12) / 7, "new", k);
    }
}

TEST(a_flown_trail_runs_along_its_picture) {
    static struct MultiEventState trail;
    static struct NpcContext self;
    struct MeDrawList list = { NULL };
    struct MeDrawMsg msg = { &list };
    int step = 0x1000 / SEGMENTS;
    int k;

    loadSfxAsset();
    trail.root = gTrailRenderNodeTemplate;
    trail.key = 0xFFFF;
    trail.npc = FOLLOWED;
    trail.active = 1;
    trail.life = 6;
    trail.count = SEGMENTS + 1;
    self.ctx = &trail;
    trailNpcHandler(&self, 4, &msg);
    check(list.head == &trail.root && trail.root.quadCount == SEGMENTS, "a trail of four points draws three quads");
    for (k = 0; k < SEGMENTS; k++) {
        const u16 *vertex = (const u16 *)((const u8 *)&trail.root.quads[k] + ((trail.root.quads[k].stuffedData >> 16) & 0xFC));

        corners(&trail.root.quads[k], 0x1000 - k * step, 0x1000 - (k + 1) * step, "flown", k);
        check(vertex[0] == k * 2 && vertex[1] == k * 2 + 1 && vertex[2] == k * 2 + 3 && vertex[3] == k * 2 + 2,
              "a trail quad joins two points");
    }
}

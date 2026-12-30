#include <stdint.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "main/craft_npc_spawning.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"
#include "mission_overlay/object_context_pool.h"
#include "player.h"
#include "../mission_hooks.h"
#include "film_scene.h"

#define NPC_POOL 0xC0
#define FRAME_FLOATS 12
#define HUD_LAYER 3

extern struct NpcContext *gNpcContextArray;
extern struct NpcContext **gNpcContextArrayPtrs;
extern s32 gNpcNextOpenSlot;

static struct Rs64FilmCamera move;
static int first_frame;
static int step;
static int placed;
static int seen;
static float target[FRAME_FLOATS];
static float eye[3];
static struct PlayerMtx real_camera;
static struct PlayerMtx real_view;

static float distance_squared(const float *a, const float *b) {
    float x = a[0] - b[0];
    float y = a[1] - b[1];
    float z = a[2] - b[2];

    return x * x + y * y + z * z;
}

static const float *nearest(const char *name) {
    const float *me = gPlayers[0].inner.craftMatrix.m[3];
    unsigned char is_free[NPC_POOL] = {0};
    const float *found = NULL;
    float best = 0.0f;
    int i;

    for (i = 0; i <= gNpcNextOpenSlot; i++) {
        is_free[gNpcContextArrayPtrs[i] - gNpcContextArray] = 1;
    }
    for (i = 0; i < NPC_POOL; i++) {
        const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)gNpcContextArray[i].mesh;
        const float *frame;
        float away;

        if (is_free[i] || mesh == NULL || mesh->object_entry == NULL ||
            strcmp(mesh->object_entry->object_name, name) != 0) {
            continue;
        }
        frame = (const float *)mesh->meshdef0[0].mtx;
        away = distance_squared(frame + 9, me);
        if (found == NULL || away < best) {
            found = frame;
            best = away;
        }
    }
    return found;
}

static void begin(void) {
    struct SceneViewSlot *slot = &gSceneViewSlots[0];
    const float *now;

    if (slot->camera == NULL) {
        return;
    }
    now = strcmp(move.target, "player") == 0 ? &gPlayers[0].inner.craftMatrix.m[0][0] : nearest(move.target);
    if (now != NULL) {
        memcpy(target, now, sizeof(target));
        seen = 1;
    }
    if (!seen || rs64_film_frame() < first_frame) {
        return;
    }
    real_camera = slot->camera->mtx;
    memcpy(&real_view, &slot->cam.mtx, sizeof(real_view));
    placed = rs64_film_camera_place(&move, step++, target, eye, slot->camera->mtx.m);
    if (placed) {
        mat3x3InverseInto((void *)&slot->cam.mtx, (void *)&slot->camera->mtx);
    }
}

static void scene(int stage) {
    if (stage == RS64_SCENE_BUILD) {
        placed = 0;
        begin();
    } else if (placed && stage == RS64_SCENE_DRAW) {
        gSceneViewSlots[0].layers[HUD_LAYER] = NULL;
    } else if (placed) {
        gSceneViewSlots[0].camera->mtx = real_camera;
        memcpy(&gSceneViewSlots[0].cam.mtx, &real_view, sizeof(real_view));
    }
}

void rs64_film_scene_install(const struct Rs64FilmCamera *camera, int from) {
    move = *camera;
    first_frame = from;
    rs64_hide(RS64_HIDE_SIGHT);
    rs64_scene_hook = scene;
}

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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
#define NAME_LENGTH 32
#define EARLY_FRAMES 2

extern struct NpcContext *gNpcContextArray;
extern struct NpcContext **gNpcContextArrayPtrs;
extern s32 gNpcNextOpenSlot;

static struct Rs64FilmCamera move;
static int first_frame;
static int step;
static int placed;
static struct Rs64FilmView view;
static int name_craft;

struct Craft {
    char name[NAME_LENGTH];
    int which;
    int slot;
    int seen;
    float frame[FRAME_FLOATS];
};

static struct Craft target;
static struct Craft first;
static struct PlayerMtx real_camera;
static struct PlayerMtx real_view;

static float distance_squared(const float *a, const float *b) {
    float x = a[0] - b[0];
    float y = a[1] - b[1];
    float z = a[2] - b[2];

    return x * x + y * y + z * z;
}

static const struct MeshInstance *craft_at(int slot) {
    const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)gNpcContextArray[slot].mesh;
    int i;

    for (i = 0; i <= gNpcNextOpenSlot; i++) {
        if (gNpcContextArrayPtrs[i] == &gNpcContextArray[slot]) {
            return NULL;
        }
    }
    return mesh == NULL || mesh->object_entry == NULL ? NULL : mesh;
}

static const float *frame_of(const struct MeshInstance *mesh) {
    return (const float *)mesh->meshdef0[0].mtx;
}

static int nearest(const char *name, int which) {
    const float *me = gPlayers[0].inner.craftMatrix.m[3];
    float least = -1.0f;
    int found = -1;

    while (which-- > 0) {
        float best = 0.0f;
        int i;

        found = -1;
        for (i = 0; i < NPC_POOL; i++) {
            const struct MeshInstance *mesh = craft_at(i);
            float away;

            if (mesh == NULL || strcmp(mesh->object_entry->object_name, name) != 0) {
                continue;
            }
            away = distance_squared(frame_of(mesh) + 9, me);
            if (away > least && (found < 0 || away < best)) {
                found = i;
                best = away;
            }
        }
        if (found < 0) {
            return -1;
        }
        least = best;
    }
    return found;
}

static void set_craft(struct Craft *craft, const char *text) {
    const char *mark = strchr(text, ':');

    snprintf(craft->name, sizeof(craft->name), "%.*s", mark == NULL ? NAME_LENGTH - 1 : (int)(mark - text), text);
    craft->which = mark == NULL ? 1 : atoi(mark + 1);
    craft->slot = -1;
}

static void follow(struct Craft *craft) {
    const struct MeshInstance *mesh;

    if (strcmp(craft->name, "player") == 0) {
        memcpy(craft->frame, &gPlayers[0].inner.craftMatrix.m[0][0], sizeof(craft->frame));
        craft->seen = 1;
        return;
    }
    if (craft->slot < 0) {
        craft->slot = nearest(craft->name, craft->which);
    }
    mesh = craft->slot < 0 ? NULL : craft_at(craft->slot);
    if (mesh != NULL && strcmp(mesh->object_entry->object_name, craft->name) == 0) {
        memcpy(craft->frame, frame_of(mesh), sizeof(craft->frame));
        craft->seen = 1;
    }
}

static void print_names(void) {
    const float *me = gPlayers[0].inner.craftMatrix.m[3];
    int i;

    for (i = 0; i < NPC_POOL; i++) {
        const struct MeshInstance *mesh = craft_at(i);

        if (mesh != NULL) {
            const float *at = frame_of(mesh) + 9;

            printf("craft %s %.1f %.1f %.1f\n", mesh->object_entry->object_name, at[0] - me[0], at[1] - me[1],
                   at[2] - me[2]);
        }
    }
    fflush(stdout);
}

static void begin(void) {
    struct SceneViewSlot *slot = &gSceneViewSlots[0];

    if (slot->camera == NULL || rs64_film_frame() < first_frame - EARLY_FRAMES) {
        return;
    }
    if (name_craft) {
        print_names();
        name_craft = 0;
    }
    if (move.target[0] == '\0') {
        return;
    }
    follow(&target);
    if (move.first[0] != '\0') {
        follow(&first);
    }
    if (!target.seen) {
        return;
    }
    real_camera = slot->camera->mtx;
    memcpy(&real_view, &slot->cam.mtx, sizeof(real_view));
    placed = rs64_film_camera_place(&move, step++, target.frame, first.seen ? first.frame : NULL, &view,
                                    slot->camera->mtx.m);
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

void rs64_film_scene_install(const struct Rs64FilmCamera *camera, int from, int names) {
    move = *camera;
    first_frame = from;
    name_craft = names;
    set_craft(&target, move.target);
    set_craft(&first, move.first);
    if (move.target[0] != '\0') {
        rs64_hide(RS64_HIDE_SIGHT);
    }
    rs64_scene_hook = scene;
}

#include "model_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <PR/os_thread.h>

#include "rs64_game_prelude.h"
#include "main/math_vec_trig.h"
#include "main/mesh_objects.h"
#include "main/npc_slots.h"
#include "main/scene_slot_types.h"
#include "main/scene_slots.h"
#include "mission_overlay/mission_flow.h"
#include "player.h"

#include "../far_props.h"
#include "../gfx/dome.h"
#include "../gles/gles.h"
#include "../gles/model.h"
#include "../mission_hooks.h"
#include "../model_book.h"
#include "../new_buildings.h"
#include "../new_people.h"
#include "../new_ships.h"
#include "../settings.h"
#include "model_map.h"

#define NPC_POOL 0xC0
#define START_FRAME 3
#define FROZEN 1
#define STALE_FRAMES 4
#define STALE_AFTER_SWAP 6
#define STALE_AT_FIRST 16
#define GROUND_LOADS 0x20
#define PARTS 255
#define MAP_SHARE 2
#define FAILED 5

typedef struct {
    float place[3][4];
    u32 model;
} Part;

extern struct NpcContext *gNpcContextArray;
extern struct NpcContext **gNpcContextArrayPtrs;
extern s32 gNpcNextOpenSlot;
extern u8 gMissionPaused;
extern u8 gTerrainTexLoadBusy[GROUND_LOADS];
extern s32 gTerrainTexLoadCount;

static char object_name[32];
static int line_in = -1;
static Rs64PeopleView people;
static float object[4][3];
static Rs64ModelLook look = {30.0f, 10.0f, 1.0f, {0.0f, 0.0f, 0.0f}, 0};
static int ready;
static int stale;
static int settled;
static int asked;
static long long slow_ns;
static int graded;
static int far_off;
static int drawing;
static Part parts[PARTS];
static int part_count;

static void fail(const char *why) {
    fprintf(stderr, "model view: %s\n", why);
    _exit(FAILED);
}

static float now(void) {
    static struct timespec first;
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    if (first.tv_sec == 0) {
        first = t;
    }
    return (float)(t.tv_sec - first.tv_sec) + (float)(t.tv_nsec - first.tv_nsec) * 1e-9f;
}

static const float *object_place(void) {
    static float building[4][3];
    static u8 is_free[NPC_POOL];
    const float *me = &gPlayers[0].inner.craftMatrix.m[0][0];
    const float *found = NULL;
    float best = 0.0f;
    int i;

    if (strcmp(object_name, "player") == 0) {
        return me;
    }
    if (object_name[0] == '@') {
        far_off = 1;
        return rs64_far_props_place(object_name + 1, building) ? building[0] : NULL;
    }
    memset(is_free, 0, sizeof(is_free));
    for (i = 0; i <= gNpcNextOpenSlot; i++) {
        long at = gNpcContextArrayPtrs[i] - gNpcContextArray;

        if (at >= 0 && at < NPC_POOL) {
            is_free[at] = 1;
        }
    }
    for (i = 0; i < NPC_POOL; i++) {
        const struct MeshInstance *mesh = (const struct MeshInstance *)(uintptr_t)gNpcContextArray[i].mesh;
        const float *m;
        float away = 0.0f;
        int k;

        if (is_free[i] || mesh == NULL || mesh->object_entry == NULL ||
            strcmp(mesh->object_entry->object_name, object_name) != 0) {
            continue;
        }
        m = (const float *)mesh->meshdef0[0].mtx;
        for (k = 9; k < 12; k++) {
            away += (m[k] - me[k]) * (m[k] - me[k]);
        }
        if (found == NULL || away < best) {
            best = away;
            found = m;
        }
    }
    if (found == NULL && rs64_far_props_place(object_name, building)) {
        far_off = 1;
        return building[0];
    }
    return found;
}

static void step(int frame) {
    struct SceneViewSlot *slot = &gSceneViewSlots[0];
    const float *at;

    rs64_domes_view(__atomic_load_n(&look.detail, __ATOMIC_RELAXED) != 2, now());
    people.hidden = __atomic_load_n(&look.detail, __ATOMIC_RELAXED) == 2;
    people.later = strncmp(object_name, "gt_", 3) == 0 ? now() : 0.0f;
    rs64_people_view(&people);
    if (frame < START_FRAME || slot->camera == NULL) {
        return;
    }
    if (!ready) {
        at = object_place();
        if (at == NULL) {
            fail("the level has no such object");
        }
        memcpy(object, at, sizeof(object));
        gMissionFlags |= FROZEN;
        gMissionPaused = 1;
    }
    if (!rs64_model_look_place(&look, (const float (*)[3])object, slot->camera->mtx.m)) {
        fail("the object points straight up or down");
    }
    mat3x3InverseInto((void *)&slot->cam.mtx, (void *)&slot->camera->mtx);
    __atomic_store_n(&ready, 1, __ATOMIC_RELEASE);
}

static void send(const void *data, size_t size) {
    const char *at = data;

    while (size > 0) {
        ssize_t sent = write(line_in, at, size);

        if (sent <= 0) {
            _exit(0);
        }
        at += sent;
        size -= (size_t)sent;
    }
}

static void *room(size_t size) {
    void *p = malloc(size);

    if (p == NULL) {
        fail("out of memory");
    }
    return p;
}

static void placed(const Rs64GfxFrame *f, const Rs64GfxDraw *d, const Rs64GfxModelView *m, float out[3][4]) {
    Rs64ModelConstants k;
    Rs64ViOutput y;
    float fb_w = f->width != 0 ? (float)f->width : 320.0f;
    float zoom;
    float view;
    int w;
    int h;
    int i;

    rs64_gles_size(&w, &h);
    zoom = rs64_vi_place_zoom(&f->vi, w, h, f->area);
    view = rs64_gles_virtual_width(fb_w, w, h, 1, zoom);
    rs64_vi_place_output(&f->vi, h, zoom, &y);
    rs64_gles_model_constants(m, &k);
    for (i = 0; i < 4; i++) {
        const float *c = &k.place[i * 4];

        out[0][i] = (c[0] * d->viewport_scale[0] + (d->viewport_trans[0] + (view - fb_w) / 2 + d->x_shift) * c[3]) * w / view /
                    MAP_SHARE;
        out[1][i] = ((c[1] * d->viewport_scale[1] + d->viewport_trans[1] * c[3]) * y.scale + y.offset * c[3]) / MAP_SHARE;
        out[2][i] = c[3];
    }
}

static int part_of(const float place[3][4], u32 model) {
    int i;

    for (i = 0; i < part_count; i++) {
        if (parts[i].model == model && memcmp(parts[i].place, place, sizeof(parts[i].place)) == 0) {
            return i + 1;
        }
    }
    if (part_count == PARTS) {
        return 0;
    }
    memcpy(parts[part_count].place, place, sizeof(parts[0].place));
    parts[part_count].model = model;
    return ++part_count;
}

static void map_models(const Rs64GfxFrame *f, Rs64ModelMap *map) {
    u32 i;

    part_count = 0;
    rs64_model_map_clear(map);
    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxDraw *d = &f->draws[i];
        const Rs64GfxModelView *m;
        const Rs64ModelShape *s;
        float place[3][4];
        int part;

        if (d->model == 0) {
            continue;
        }
        m = &f->models[d->model - 1];
        placed(f, d, m, place);
        part = part_of(place, m->model);
        s = part != 0 ? rs64_model_lock(m->model) : NULL;
        if (s != NULL) {
            rs64_model_map_draw(map, place, s->vertices, s->indices + m->first_index, m->index_count, (u8)part);
            rs64_model_unlock();
        }
    }
}

static void send_facts(const Rs64ModelMap *map, int w, int h) {
    char text[512];
    int size = snprintf(text, sizeof(text), "{\"far\":%d,\"width\":%d,\"height\":%d,\"map_width\":%d,\"map_height\":%d,\"parts\":[", far_off, w, h,
                        map->width, map->height);
    int i;

    send(text, (size_t)size);
    for (i = 0; i < part_count; i++) {
        const float *p = parts[i].place[0];
        const char *ship = rs64_ships_name(parts[i].model);
        const char *person = rs64_people_name(parts[i].model);
        const char *name = ship != NULL ? ship : person != NULL ? person : rs64_buildings_name(parts[i].model);
        int length = name != NULL ? (int)strnlen(name, RS64_BOOK_NAME) - (ship != NULL && look.detail == 1) : 0;

        size = snprintf(text, sizeof(text),
                        "%s{\"name\":\"%.*s\",\"place\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g]}",
                        i != 0 ? "," : "", length, name != NULL ? name : "", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9],
                        p[10], p[11]);
        send(text, (size_t)size);
    }
    send("]}\n", 3);
}

static void answer(const Rs64GfxFrame *f) {
    static Rs64ModelMap map;
    static u8 *pixels;
    Rs64GfxFrame scene = *f;
    size_t size;
    int w;
    int h;

    rs64_gles_size(&w, &h);
    size = (size_t)w * h * 4;
    if (pixels == NULL) {
        pixels = room(size);
        map.width = w / MAP_SHARE;
        map.height = h / MAP_SHARE;
        map.depth = room((size_t)map.width * map.height * sizeof(*map.depth));
        map.part = room((size_t)map.width * map.height);
    }
    scene.draw_count = f->scene_end != 0 ? f->scene_end : f->draw_count;
    rs64_gles_set_grading(graded);
    drawing = 1;
    rs64_gles_draw_frame(&scene);
    drawing = 0;
    rs64_gles_read_rgba(pixels);
    map_models(&scene, &map);
    send_facts(&map, w, h);
    send(pixels, size);
    send(map.depth, (size_t)map.width * map.height * sizeof(*map.depth));
    send(map.part, (size_t)map.width * map.height);
}

static void use_setting(const char *key, const char *value) {
    int s;
    int v;

    for (s = 0; s < RS64_SET_COUNT; s++) {
        if (strcmp(rs64_settings_key((Rs64Setting)s), key) != 0) {
            continue;
        }
        for (v = 0; v < rs64_settings_values((Rs64Setting)s); v++) {
            if (strcmp(rs64_settings_value_name((Rs64Setting)s, v), value) == 0) {
                if (s == RS64_SET_LOOK_GRADING) {
                    graded = v;
                } else if (s != RS64_SET_DRAW_DISTANCE || !far_off) {
                    rs64_settings_override((Rs64Setting)s, v);
                }
                return;
            }
        }
    }
    fail("a setting it does not know");
}

static void use_settings(char *text) {
    char *at = NULL;
    char *word;

    for (word = strtok_r(text, " \n", &at); word != NULL; word = strtok_r(NULL, " \n", &at)) {
        char *value = strchr(word, '=');

        if (value != NULL) {
            *value = 0;
            use_setting(word, value + 1);
        }
    }
}

static void next_request(void) {
    char text[1024];
    unsigned kept;
    size_t at = 0;
    int before = look.detail;

    while (at + 1 < sizeof(text) && read(line_in, &text[at], 1) == 1) {
        if (text[at++] == '\n') {
            text[at] = 0;
            if (!rs64_model_look_read(text, &look)) {
                fail("a request it cannot read");
            }
            rs64_settings_override(RS64_SET_LOOK_SHIPS, look.detail != 2);
            rs64_settings_override(RS64_SET_LOOK_BUILDINGS, look.detail != 2);
            rs64_settings_override(RS64_SET_SHIP_DETAIL, look.detail == 1);
            kept = rs64_settings_generation();
            use_settings(text);
            asked = 1;
            stale = !settled || rs64_settings_generation() != kept ? STALE_AT_FIRST : look.detail == before ? STALE_FRAMES : STALE_AFTER_SWAP;
            settled = 1;
            return;
        }
    }
    _exit(0);
}

static int ground_loads(void) {
    static s32 loads;
    s32 count = __atomic_load_n(&gTerrainTexLoadCount, __ATOMIC_RELAXED);
    int loading = count != loads;
    int i;

    loads = count;
    for (i = 0; i < GROUND_LOADS; i++) {
        loading |= __atomic_load_n(&gTerrainTexLoadBusy[i], __ATOMIC_ACQUIRE);
    }
    return loading;
}

static void drawn(const Rs64GfxFrame *f, int pass) {
    if (drawing || pass != RS64_PASS_TOP) {
        return;
    }
    if (__atomic_load_n(&ready, __ATOMIC_ACQUIRE)) {
        if (ground_loads() && stale < STALE_FRAMES) {
            stale = STALE_FRAMES;
        }
        if (asked && stale-- <= 0) {
            answer(f);
            asked = 0;
        }
        if (!asked) {
            next_request();
        }
    }
    ((Rs64GfxFrame *)f)->draw_count = 0;
}

static long long clock_ns(void) {
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void load_slowly(void) {
    long long until = clock_ns() + slow_ns;

    while (clock_ns() < until) {
        osYieldThread();
    }
}

void rs64_model_view_install(void) {
    const char *text = getenv("RS64_MODEL_VIEW");
    const char *slow = getenv("RS64_SLOW_GROUND");
    char *mark;

    if (text == NULL) {
        return;
    }
    if (sscanf(text, "%d:%31s", &line_in, object_name) != 2) {
        fail("RS64_MODEL_VIEW is <open file number>:<object name or player>");
    }
    mark = strpbrk(object_name, "#!");
    if (mark != NULL) {
        people.shoots = *mark == '!';
        people.look = atoi(mark + 1);
        *mark = 0;
    }
    rs64_mission_step_hook = step;
    rs64_gles_frame_hook = drawn;
    if (slow != NULL) {
        slow_ns = atoi(slow) * 1000000LL;
        rs64_gfx_level_tile_hook = load_slowly;
    }
}

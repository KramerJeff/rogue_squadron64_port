#include "main/sky.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

#include "game_camera_sky.h"

u16 getScreenWidth(void) {
    return 320;
}

u16 getScreenHeight(void) {
    return 240;
}

#define CAM(f) offsetof(struct SceneViewCamera, f)

_Static_assert(offsetof(struct SkyCam, width) == CAM(width), "sky camera width");
_Static_assert(offsetof(struct SkyCam, height) == CAM(height), "sky camera height");
_Static_assert(offsetof(struct SkyCam, centerY) == CAM(centerY), "sky camera centre y");
_Static_assert(offsetof(struct SkyCam, fov) == CAM(fov), "sky camera fov");
_Static_assert(offsetof(struct SkyCam, farZ) == CAM(farPlane), "sky camera far plane");
_Static_assert(offsetof(struct SkyCam, mtx) == CAM(mtx), "sky camera matrix");
_Static_assert(offsetof(struct SkyDrawCtx, clip) == 5 * sizeof(void *), "sky clip list is the render message's sixth pointer");

int rs64t_sky_links_meshes(void) {
    static struct SkyState walker;
    static struct MeshInstance mesh;
    static struct MeshInstance body;
    static struct SceneViewCamera cam;
    static struct CameraObject camObj;
    static struct SkyObjectList list;
    static struct SkyRect rects[16];
    static struct SkyRectList clip;
    static struct SkyNpc npc;
    void *msg[6];
    int ok = 1;

    cam.width = 320;
    cam.height = 240;
    cam.centerY = 120;
    cam.fov = 60.0f;
    cam.farPlane = 100.0f;
    cam.mtx.m[0][0] = cam.mtx.m[1][1] = cam.mtx.m[2][2] = 1.0f;
    camObj.mtx.m[0][0] = camObj.mtx.m[1][1] = camObj.mtx.m[2][2] = 1.0f;
    gSceneViewSlots[0].camera = &camObj;
    walker.mesh = &mesh;
    walker.bodyCount = 1;
    walker.bodyMesh[0] = &body;
    walker.bodyScale[0] = 1.0f;
    walker.pitchDivisor = 1.0f;
    walker.bodyOffset[0][2] = 5.0f;
    clip.rects = rects;
    msg[0] = &cam;
    msg[1] = &list;
    msg[2] = msg[3] = msg[4] = NULL;
    msg[5] = &clip;
    npc.walker = &walker;
    skyNpcHandler((struct NpcContext *)&npc, 4, msg);
    ok &= (void *)list.head == (void *)&mesh.meshdef0[0];
    ok &= list.head != NULL && (void *)list.head->next == (void *)&body.meshdef0[0];
    ok &= body.meshdef0[0].mtx[0][0] != 0.0f || body.meshdef0[0].mtx[1][0] != 0.0f || body.meshdef0[0].mtx[2][0] != 0.0f;
    return ok;
}

struct SkyPlace {
    f32 maxX;
    f32 maxY;
    f32 horizonY;
    f32 pitchDivisor;
    f32 eyeY;
};

static const struct SkyPlace sky_places[] = {
    {0.996094f, -0.152344f, -2.0f, 2.0f, -4.1f},
    {0.996094f, -0.152344f, 0.0f, 3.0f, 3.25f},
    {1.0f, -0.148438f, 4.0f, 2.0f, -7.0f},
    {0.996094f, -0.152344f, 4.0f, 3.0f, 7.8f},
};

static const f32 sky_pitches[] = {-80.0f, -61.0f, -59.0f, -44.0f, -43.0f, -42.5f, -42.0f, -36.0f, -28.0f, -20.0f, -10.0f, 0.0f,
                                  10.0f,  20.0f,  30.0f,  44.0f,  59.0f,  61.0f,  80.0f};

#define SKY_W 512
#define SKY_H 448
#define SKY_FOV 65.0f
#define SKY_RECT_ROOM ((int)(sizeof(((struct SceneViewSlot *)0)->buf) / sizeof(struct SkyRect)))
#define SKY_STEP 8

static struct SkyState sky_state;
static struct SkyRect sky_rects[16];
static struct SkyRectList sky_clip;
static struct CameraObject sky_eye;
static struct SceneViewCamera sky_cam;

static void run_sky(const struct SkyPlace *p, f32 yaw, f32 pitch, f32 roll) {
    static struct MeshInstance mesh;
    struct SkyObjectList list = {NULL};
    struct SkyNpc npc;
    void *msg[6];
    f32 cr = cosf(roll), sr = sinf(roll), cp = cosf(pitch), sp = sinf(pitch), cy = cosf(yaw), sy = sinf(yaw);
    f32 right[3] = {cy, 0.0f, -sy};
    f32 down[3] = {-sy * sp, cp, -cy * sp};
    f32 ahead[3] = {sy * cp, sp, cy * cp};
    int i;

    __builtin_memset(&mesh, 0, sizeof(mesh));
    __builtin_memset(&sky_state, 0, sizeof(sky_state));
    __builtin_memset(&sky_cam, 0, sizeof(sky_cam));
    for (i = 0; i < 3; i++) {
        sky_eye.mtx.m[i][0] = right[i] * cr + down[i] * sr;
        sky_eye.mtx.m[i][1] = down[i] * cr - right[i] * sr;
        sky_eye.mtx.m[i][2] = ahead[i];
    }
    sky_eye.mtx.m[3][0] = 95.0f;
    sky_eye.mtx.m[3][1] = p->eyeY;
    sky_eye.mtx.m[3][2] = 9.0f;
    mat3x3InverseInto(sky_cam.mtx.m, sky_eye.mtx.m);
    sky_cam.width = SKY_W;
    sky_cam.height = SKY_H;
    sky_cam.centerX = SKY_W / 2;
    sky_cam.centerY = SKY_H / 2;
    sky_cam.fov = SKY_FOV;
    sky_cam.farPlane = 33.0f;
    gSceneViewSlots[0].camera = &sky_eye;
    sky_state.mesh = &mesh;
    sky_state.meshMaxX = p->maxX;
    sky_state.meshMaxY = p->maxY;
    sky_state.horizonY = p->horizonY;
    sky_state.pitchDivisor = p->pitchDivisor;
    sky_clip.count = 0;
    sky_clip.rects = sky_rects;
    msg[0] = &sky_cam;
    msg[1] = &list;
    msg[2] = msg[3] = msg[4] = NULL;
    msg[5] = &sky_clip;
    npc.walker = &sky_state;
    skyNpcHandler((struct NpcContext *)&npc, 4, msg);
}

static int sky_filled(int x, int y, int wide) {
    int i;

    for (i = 0; i < sky_clip.count; i++) {
        const struct SkyRect *r = &sky_rects[i];
        int from = wide && r->x0 <= 1 ? -SKY_W * 8 : r->x0;
        int to = wide && r->x1 >= SKY_W - 1 ? SKY_W * 8 : r->x1;

        if (x >= from && x <= to && y >= r->y0 && y <= r->y1) {
            return 1;
        }
    }
    return 0;
}

static int sky_sector_drawn(f32 east, f32 north) {
    const struct SkySectorState *state = (const struct SkySectorState *)&sky_state;
    const struct SkySector *want = &state->segments[(s32)(atan2Approx(east, north) / 0.7853982f) & 7];
    const struct SkySector *s;
    int guard = 0;

    for (s = state->mesh->list; s != NULL && guard < 32; s = s->next, guard++) {
        if (s == want) {
            return 1;
        }
    }
    return 0;
}

struct SkyMisses rs64t_sky_misses(f32 view_aspect, f32 wide_scale) {
    struct SkyMisses n = {0, 0, 0, 0};
    f32 tall = sinf(SKY_FOV * 0.008726646f) / cosf(SKY_FOV * 0.008726646f);
    int wide = wide_scale > 1.0f;
    int reach = (int)(SKY_W / 2 * wide_scale);
    int last = wide ? 0 : 1;
    int place;
    int i;
    int roll;
    int x;
    int y;

    for (place = 0; place < (int)(sizeof(sky_places) / sizeof(sky_places[0])); place++) {
        const struct SkyPlace *p = &sky_places[place];
        f32 dome = p->eyeY / p->pitchDivisor + p->horizonY;
        f32 rim = (dome + p->maxY * 18.0f - p->eyeY) / (p->maxX * 18.0f);

        for (i = 0; i < (int)(sizeof(sky_pitches) / sizeof(sky_pitches[0])); i++) {
            for (roll = -180; roll < 180; roll += 5) {
                run_sky(p, (roll * 7 + i * 31) * 0.017453293f, sky_pitches[i] * 0.017453293f, roll * 0.017453293f);
                n.views++;
                n.over_room += sky_clip.count > SKY_RECT_ROOM;
                for (y = 0; y < SKY_H - last; y += SKY_STEP - 1) {
                    for (x = SKY_W / 2 - reach; x < SKY_W / 2 + reach - last; x += SKY_STEP - 1) {
                        f32 ray[3] = {(x - SKY_W / 2) / (SKY_W / 2.0f) * tall * view_aspect, (y - SKY_H / 2) / (SKY_H / 2.0f) * tall, 1.0f};
                        f32 d[3];
                        int k;

                        for (k = 0; k < 3; k++) {
                            d[k] = sky_eye.mtx.m[k][0] * ray[0] + sky_eye.mtx.m[k][1] * ray[1] + sky_eye.mtx.m[k][2] * ray[2];
                        }
                        if (d[1] > rim * sqrtfAsm(d[0] * d[0] + d[2] * d[2])) {
                            n.fill += !sky_filled(x, y, wide);
                        } else {
                            n.sector += !sky_sector_drawn(d[0], d[2]);
                        }
                    }
                }
            }
        }
    }
    return n;
}

int rs64t_sky_fill_leaves_the_n64_edge(void) {
    run_sky(&sky_places[0], 0.0f, 0.0f, 0.0f);
    return !sky_filled(SKY_W - 1, 8, 0) && sky_filled(SKY_W - 1, SKY_H - 1, 0) && sky_filled(SKY_W - 2, 8, 0);
}

static unsigned int cloud_seed;
static int cloud_rands;

u16 rand(void) {
    cloud_rands++;
    cloud_seed = cloud_seed * 1103515245u + 12345u;
    return (cloud_seed >> 16) & 0x7FFF;
}

f32 rs64t_cloud_far = 100.0f;

int rs64t_cloud_run(struct SceneViewCamera *cam, int height, float fov, int frames, unsigned int *trace, int *most) {
    static struct CloudLayers layers;
    static struct SkyState walker;
    struct meshdef0_inner *list;
    f32 view[9] = {0};
    int drawn = 0;
    int f;
    int i;

    __builtin_memset(&layers, 0, sizeof(layers));
    __builtin_memset(&walker, 0, sizeof(walker));
    walker.particles = (u8 *)&layers;
    for (i = 0; i < 4; i++) {
        layers.layers[i].height = 1.0f;
        layers.layers[i].parallax = 1.0f;
        __builtin_memset(&layers.layers[i].grid, 0xFF, sizeof(layers.layers[i].grid));
    }
    __builtin_memset(cam, 0, sizeof(*cam));
    cam->width = 320;
    cam->height = height;
    cam->fov = fov;
    cam->nearPlane = 0.1f;
    cam->farPlane = rs64t_cloud_far;
    cloud_seed = 1;
    cloud_rands = 0;
    *most = 0;
    for (f = 0; f < frames; f++) {
        f32 turn = f * 0.21f;
        f32 pos[3] = {f * 8.3f, 0.0f, f * 6.889f};
        int n = 0;

        cam->mtx.m[0][0] = cosf(turn);
        cam->mtx.m[0][2] = sinf(turn);
        cam->mtx.m[1][1] = 1.0f;
        cam->mtx.m[2][0] = -sinf(turn);
        cam->mtx.m[2][2] = cosf(turn);
        cam->mtx.m[3][0] = -(pos[0] * cosf(turn) - pos[2] * sinf(turn));
        cam->mtx.m[3][2] = -(pos[0] * sinf(turn) + pos[2] * cosf(turn));
        view[4] = 1.0f;
        list = NULL;
        updateCloudLayers(&list, cam, &walker, view, pos);
        while (list != NULL && n < 100) {
            n++;
            list = (struct meshdef0_inner *)list->next_meshdef0_pointer;
        }
        drawn += n;
        *most = n > *most ? n : *most;
        trace[f] = cloud_seed ^ (unsigned int)cloud_rands;
        for (i = 0; i < 4; i++) {
            int j;

            for (j = 0; j < 16; j++) {
                trace[f] = trace[f] * 31u + layers.layers[i].grid.cells[j];
            }
        }
    }
    return drawn;
}

void *rs_malloc(u32 size, u16 flags) {
    static u8 clouds[sizeof(struct CloudLayers)] __attribute__((aligned(16)));

    (void)flags;
    return size <= sizeof(clouds) ? clouds : NULL;
}

u16 *loadAssetAndIterateSubchunks(char *name, char *part, u16 *out, s32 first, s32 flags) {
    static u16 materials[7];

    (void)name;
    (void)part;
    (void)out;
    (void)first;
    (void)flags;
    return materials;
}

void rs64t_cloud_face(int k, u32 st[4], s16 corner[4][2]) {
    static struct SkyState walker;
    struct CloudFace *f;
    int i;

    loadTopCloudsAsset(&walker);
    f = &((struct CloudLayers *)walker.particles)->faces[k];
    __builtin_memcpy(st, (u8 *)f + (f->stuffed_data & 0x3F) * 4, 16);
    for (i = 0; i < 4; i++) {
        corner[i][0] = gCloudQuadVertices[f->indices[i]].x;
        corner[i][1] = gCloudQuadVertices[f->indices[i]].z;
    }
}

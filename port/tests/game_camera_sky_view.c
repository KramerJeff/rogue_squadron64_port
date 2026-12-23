#include "main/sky.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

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

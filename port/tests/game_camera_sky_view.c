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

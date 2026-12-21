#define mat3x4Multiply rs64t_tow_mat3x4Multiply
#define submitMeshInstanceIfVisible rs64t_tow_submit
#include "mission_overlay/tow_cable.c"

struct SceneViewSlot gSceneViewSlots[4];

static void *towDst;

void rs64t_tow_mat3x4Multiply(Mat4x3 a, Mat4x3 b, Mat4x3 out) {
    (void)a;
    (void)b;
    towDst = out;
}

int rs64t_tow_segment_matrix(void) {
    static struct TowCableSegment segs[0x3C];
    static struct CameraObject cam;
    struct UnkRenderCtx *render = NULL;

    __builtin_memset(segs, 0, sizeof(segs));
    __builtin_memset(&gTowCableState, 0, sizeof(gTowCableState));
    gTowCableSegments = segs;
    gTowCableState.state = 1;
    gTowCableState.count = 1;
    gTowCableState.head = 0;
    segs[0].active = 1;
    gSceneViewSlots[0].camera = &cam;
    towDst = NULL;
    renderTowCable((s32 *)&render);
    return towDst == (void *)segs[0].mesh.meshdef0[0].mtx;
}

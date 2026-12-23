#include "main/terrain_grid_raster.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"

#include "../src/draw_distance.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#include "rs64_test.h"

extern u8 gCinematicActive;
u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
s32 gCutsceneFrame;

RS64_ZERO_STUB(recycleGridCellToFreeList);
RS64_ZERO_STUB(requestViFlagsClear);
RS64_ZERO_STUB(requestViFlagsSet);
RS64_ZERO_STUB(setFogEnabled);
RS64_ZERO_STUB(setFogParams);
RS64_ZERO_STUB(slotDispatcherIter);
RS64_ZERO_STUB(touchGridCell);
RS64_ZERO_STUB(updateGridCellColors);

struct SceneViewSlot gSceneViewSlots[1];
enum Level gCurrentLevel;
u32 gMissionFlags;
#define LOW_CAMERA_REACH 29.1f

static int draw_step;

int rs64_settings_get(Rs64Setting s) {
    return s == RS64_SET_DRAW_DISTANCE ? draw_step : 0;
}

int rs64t_sky_links_meshes(void);
int rs64t_cloud_run(struct SceneViewCamera *cam, int height, float fov, int frames, unsigned int *trace, int *most);
extern float rs64t_cloud_far;
int rs64t_named_child_node(void);
int rs64t_env_map_frees_rest_positions(void);
int rs64t_env_map_reads_a_high_model(void);
int rs64t_cutscene_wing_fold(void);
int rs64t_cutscene_cockpit_pose(void);
int rs64t_mesh_entry_scale(void);

void *rs64t_terrain_cell(int i);

static struct hmp_tile terrainTiles[1];
static u16 terrainIndices[64];
static struct GridNode terrainNodes[64];
static struct CameraObject terrainCamera;
static void *terrainNearList;

static void terrain_setup(void) {
    int i;

    __builtin_memset(&terrainCamera, 0, sizeof(terrainCamera));
    for (i = 0; i < 3; i++) {
        terrainCamera.mtx.m[i][i] = 1.0f;
    }
    terrainCamera.mtx.m[3][0] = 8.0f;
    terrainCamera.mtx.m[3][1] = -2.0f;
    terrainCamera.mtx.m[3][2] = 2.0f;
    gSceneViewSlots[0].camera = &terrainCamera;
    terrainTiles[0].min_height = -128;
    terrainTiles[0].max_height = 127;
    gLevelTerrain.tiles = terrainTiles;
    gLevelTerrain.tile_indices = terrainIndices;
    gLevelTerrain.width = 8;
    gLevelTerrain.height = 8;
    gLevelTerrain.heightScale = 16.0f;
    gTerrainGridNodePool = terrainNodes;
    gMaxVisibleTerrainCells = 64;
    gTerrainViewDistanceScale = 1.0f;
    gTerrainViewDistance = 6.0f;
    gTerrainNearListDistSq = 0.0f;
    gCurrentLevel = 0;
}

static int is_terrain_face(void *p) {
    int i;
    for (i = 0; i < 64; i++) {
        if (p == &((struct GridMesh *)rs64t_terrain_cell(i))->face) {
            return 1;
        }
    }
    return 0;
}

int rs64t_env_map_uv_words(void);
int rs64t_cutscene_env_map_uv_words(void);
int rs64t_cutscene_views_by_name(void);

TEST(env_map_uvs_are_words_with_u_high) {
    check(rs64t_env_map_uv_words(), "craft env map writes each uv as a word with u in the high half");
    check(rs64t_cutscene_env_map_uv_words(), "cutscene env map reads the face group and writes uv words");
    check(rs64t_cutscene_views_by_name(), "cutscene culling radius, view matrix, wing entry index and fade alpha by name");
}

TEST(sky_links_its_meshes_by_their_scene_nodes) {
    check(rs64t_sky_links_meshes(), "sky links the dome and its bodies by their scene nodes");
}

u32 gScreenWidth;
s32 gDisplayFullHeight;
f32 gViewAspectScale;

#define CLOUD_FRAMES 1000

TEST(wide_clouds_keep_the_random_sequence) {
    static unsigned int off[CLOUD_FRAMES];
    static unsigned int now[CLOUD_FRAMES];
    struct SceneViewCamera *cam = &gSceneViewSlots[0].cam;
    int most;
    int drawn;
    int wide;

    gScreenWidth = 320;
    gDisplayFullHeight = 240;
    gViewAspectScale = 1.0f;
    rs64_widescreen_set_current(4.0f / 3.0f);
    drawn = rs64t_cloud_run(cam, 224, 65.0f, CLOUD_FRAMES, off, &most);
    checkf(drawn > 0 && most <= 50, "off: at most %d clouds are drawn", most);
    rs64_widescreen_set_current(20.0f / 9.0f);
    wide = rs64t_cloud_run(cam, 224, 65.0f, CLOUD_FRAMES, now, &most);
    check(__builtin_memcmp(off, now, sizeof(off)) == 0, "fill: flight's clouds leave the random sequence alone");
    checkf(wide > drawn, "fill: the sides get clouds, %d against %d", wide, drawn);
    checkf(most > 50, "fill: the N64's limit of 50 clouds comes into play, %d drawn", most);
    rs64_widescreen_set_current(4.0f / 3.0f);
    drawn = rs64t_cloud_run(cam, 170, RS64_CUTSCENE_FOV, CLOUD_FRAMES, off, &most);
    rs64_widescreen_set_current(20.0f / 9.0f);
    wide = rs64t_cloud_run(cam, 224, RS64_CUTSCENE_FULL_FOV, CLOUD_FRAMES, now, &most);
    check(__builtin_memcmp(off, now, sizeof(off)) == 0, "fill: a cutscene's clouds leave the random sequence alone");
    checkf(wide > drawn, "fill: a cutscene's sides get clouds, %d against %d", wide, drawn);
    rs64_widescreen_set_current(4.0f / 3.0f);
}

#define WIDE_ANGLE 110.0f

TEST(a_longer_far_plane_keeps_the_random_sequence) {
    static unsigned int n64[CLOUD_FRAMES];
    static unsigned int now[CLOUD_FRAMES];
    struct SceneViewCamera *cam = &gSceneViewSlots[0].cam;
    int most;
    int drawn;
    int longer;

    gScreenWidth = 320;
    gDisplayFullHeight = 240;
    gViewAspectScale = 1.0f;
    gCurrentLevel = 0;
    gCinematicActive = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    rs64t_cloud_far = 38.0f;
    drawn = rs64t_cloud_run(cam, 224, WIDE_ANGLE, CLOUD_FRAMES, n64, &most);
    for (draw_step = RS64_DIST_FAR; draw_step <= RS64_DIST_MAX; draw_step++) {
        rs64_draw_ratio(LOW_CAMERA_REACH);
        rs64t_cloud_far = rs64_long_far(38.0f);
        longer = rs64t_cloud_run(cam, 224, WIDE_ANGLE, CLOUD_FRAMES, now, &most);
        checkf(__builtin_memcmp(n64, now, sizeof(n64)) == 0, "far plane %.0f: clouds leave the random sequence alone", rs64t_cloud_far);
        checkf(longer > drawn, "far plane %.0f: more clouds are drawn, %d against %d", rs64t_cloud_far, longer, drawn);
    }
    checkf(most >= 50, "max: the clouds in the longer view reach the limit of 50 that stops rand, %d", most);
    draw_step = RS64_DIST_N64;
    rs64t_cloud_far = 100.0f;
}

TEST(named_child_node_is_found_in_the_object_table) {
    check(rs64t_named_child_node(), "named child node comes from the object entry's named mesh table");
}

TEST(env_map_model_is_a_mesh_by_name) {
    check(rs64t_env_map_frees_rest_positions(), "env map frees each engine's rest positions");
    check(rs64t_env_map_reads_a_high_model() == 1, "env map setup keeps the whole model pointer");
    check(rs64t_cutscene_wing_fold(), "cutscene wing fold poses the node matrices and leaves the node links alone");
    check(rs64t_cutscene_cockpit_pose(), "cutscene cockpit and missile pose the first node's matrix");
    check(rs64t_mesh_entry_scale(), "npc context scale reads the object entry's float by name");
}

TEST(terrain_view_distance_sets_the_far_plane) {
    struct SceneViewCamera cam;
    struct CameraObject obj;

    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&obj, 0, sizeof(obj));
    cam.centerX = 160;
    cam.centerY = 120;
    gSceneViewSlots[0].camera = &obj;
    gCurrentLevel = 0;
    gTerrainViewDistUpper = 10.0f;
    gTerrainViewDistLower = 10.0f;
    gTerrainViewDistUpperY = -1.0f;
    gTerrainViewDistLowerY = 0.0f;
    updateTerrainViewDistance((u8 *)&cam);
    check(cam.farPlane == 2.0f * (10.0f - 2.5f + 1.0f), "far plane from the view distance");
    check(cam.centerX == 160 && cam.centerY == 120, "centre left alone");
}

TEST(terrain_far_list_starts_at_the_farthest_face) {
    Vec3f origin;
    s32 head;

    terrain_setup();
    head = buildVisibleTerrainGridAroundCamera(origin, (s32)(uintptr_t)&terrainNearList, 60.0f);
    check(head != 0 && is_terrain_face((void *)(uintptr_t)(u32)head), "terrain far list is a cell's face");
}

TEST(terrain_draw_links_the_far_list_by_name) {
    struct SceneViewCamera cam;
    static struct TerrainRenderNode node;
    struct TerrainRenderNode *head = NULL;
    struct TerrainRenderArg arg;
    struct NpcContext *ctx[2];

    terrain_setup();
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&node, 0, sizeof(node));
    cam.fov = 60.0f;
    cam.farPlane = 20.0f;
    node.meshFlags = 0x12345678;
    node.childNpc = 0xFFFF;
    ctx[0] = NULL;
    ctx[1] = (struct NpcContext *)&node;
    arg.camera = (u8 *)&cam;
    arg.sceneListHead = &head;
    terrainRenderNpcHandler((struct NpcContext *)ctx, 4, &arg);
    check(head == &node, "terrain node linked into the scene");
    check(is_terrain_face(node.faceList), "terrain far face list stored in faceList");
    check(node.meshFlags == 0x12345678, "terrain far list leaves the mesh flags alone");
}

static float terrain_reach(float aspect, float distance_scale, int cutscene) {
    Vec3f origin = {0.0f, 0.0f, 0.0f};

    terrain_setup();
    gTerrainViewDistanceScale = distance_scale;
    gCinematicActive = (u8)cutscene;
    rs64_widescreen_set_current(aspect);
    buildVisibleTerrainGridAroundCamera(origin, (s32)(uintptr_t)&terrainNearList, 65.0f);
    gCinematicActive = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    return fabsf(gTerrainViewFrustum[1][0] - gTerrainViewFrustum[0][0]);
}

static int near_ratio(float got, float base, float want) {
    return fabsf(got / base - want) < 0.001f;
}

TEST(terrain_reaches_the_sides_of_the_display) {
    float fill = 20.0f / 9.0f;
    float flight = terrain_reach(4.0f / 3.0f, 1.0f, 0);
    float cutscene = terrain_reach(4.0f / 3.0f, 1.4117647f, 1);

    check(near_ratio(terrain_reach(fill, 1.0f, 0), flight, fill * 0.75f), "fill: flight's terrain reaches the sides");
    check(rs64_cutscene_cells(600) == 600, "off: the N64's cells");
    gCinematicActive = 1;
    rs64_widescreen_set_current(fill);
    check(rs64_cutscene_cells(600) >= 708, "fill: a cutscene has cells for its sides");
    check(near_ratio(terrain_reach(fill, 1.4117647f, 1), cutscene, fill / 1.8823529f), "fill: a cutscene's terrain reaches the sides, no further");
    check(near_ratio(terrain_reach(16.0f / 9.0f, 1.4117647f, 1), cutscene, 1.0f), "16:9: a cutscene has the N64's terrain");
    gCinematicActive = 1;
    rs64_widescreen_set_current(4.0f / 3.0f);
    rs64_cutscene_cells(600);
    check(near_ratio(terrain_reach(fill, 1.4117647f, 1), cutscene, 1.0f), "switched on during a cutscene: no more terrain than it has cells for");
}

static float terrain_camera_x = 8.0f;
static float terrain_fov = 75.0f;

static float terrain_depth(float aspect, float distance, float scale, float yaw, float pitch) {
    Vec3f origin = {0.0f, 0.0f, 0.0f};
    float depth = 0.0f;
    int i;

    terrain_setup();
    terrainCamera.mtx.m[0][0] = cosf(yaw);
    terrainCamera.mtx.m[0][1] = -sinf(yaw) * sinf(pitch);
    terrainCamera.mtx.m[0][2] = -sinf(yaw) * cosf(pitch);
    terrainCamera.mtx.m[1][1] = cosf(pitch);
    terrainCamera.mtx.m[1][2] = -sinf(pitch);
    terrainCamera.mtx.m[2][0] = sinf(yaw);
    terrainCamera.mtx.m[2][1] = cosf(yaw) * sinf(pitch);
    terrainCamera.mtx.m[2][2] = cosf(yaw) * cosf(pitch);
    terrainCamera.mtx.m[3][0] = terrain_camera_x;
    gTerrainViewDistance = distance;
    gTerrainViewDistanceScale = scale;
    gCinematicActive = scale != 1.0f;
    rs64_widescreen_set_current(aspect);
    rs64_cutscene_cells(600);
    buildVisibleTerrainGridAroundCamera(origin, (s32)(uintptr_t)&terrainNearList, terrain_fov);
    gCinematicActive = 0;
    rs64_widescreen_set_current(4.0f / 3.0f);
    for (i = 0; i < 3; i++) {
        depth += terrainCamera.mtx.m[i][2] * ((gTerrainViewFrustum[1][i] + gTerrainViewFrustum[3][i]) / 2.0f - gTerrainViewFrustum[0][i]);
    }
    return depth;
}

static void same_depth(float distance, float scale, float yaw, float pitch) {
    float n64 = terrain_depth(4.0f / 3.0f, distance, scale, yaw, pitch);
    float depth = terrain_depth(20.0f / 9.0f, distance, scale, yaw, pitch);

    checkf(near_ratio(depth, n64, 1.0f), "fill: ground for distance %.0f at yaw %.1f, pitch %.1f is %.2f of the N64's depth",
           distance, yaw, pitch, depth / n64);
    checkf(scale == 1.0f || depth >= 0.75f * distance + 1.0f, "fill: ground for distance %.0f at yaw %.1f, pitch %.1f stops at %.1f, before the far plane",
           distance, yaw, pitch, depth);
}

TEST(a_wide_terrain_view_reaches_as_deep_as_the_n64s) {
    float yaw;
    float pitch;

    for (pitch = -1.2f; pitch < 1.3f; pitch += 0.4f) {
        for (yaw = 0.0f; yaw < 1.6f; yaw += 0.2f) {
            same_depth(24.0f, 1.0f, yaw, pitch);
            same_depth(30.0f, 1.4117647f, yaw, pitch);
        }
    }
}

static void cells_fit(const char *axis, int first, int count, int camera, float yaw, float pitch) {
    checkf(count <= TERRAIN_VIEW_CELLS, "fill: %d cells along %s fit the tables", count, axis);
    checkf((first - camera) * 512 >= -32768 && (first + count - 1 - camera) * 512 <= 32767,
           "fill: cells %d to %d along %s from the camera at yaw %.1f, pitch %.1f have places a halfword can hold",
           first - camera, first + count - 1 - camera, axis, yaw, pitch);
}

static float farthest_corner(void) {
    float most = 0.0f;
    float offset;
    int axis;
    int i;

    for (i = 1; i < 5; i++) {
        for (axis = 0; axis < 3; axis += 2) {
            offset = fabsf(gTerrainViewFrustum[i][axis] - gTerrainViewFrustum[0][axis]);
            most = offset > most ? offset : most;
        }
    }
    return most;
}

TEST(a_terrain_view_never_outgrows_its_index_types) {
    static const float places[] = {8.0f, -9.0f};
    float yaw;
    float pitch;
    int i;

    for (i = 0; i < 2; i++) {
        terrain_camera_x = places[i];
        for (pitch = -0.8f; pitch < 0.9f; pitch += 0.4f) {
            for (yaw = 0.0f; yaw < 6.3f; yaw += 0.2f) {
                terrain_depth(20.0f / 9.0f, 80.0f, 1.4117647f, yaw, pitch);
                cells_fit("x", gTerrainViewMinCellX, gTerrainViewCellCountX, (int)gTerrainViewFrustum[0][0], yaw, pitch);
                cells_fit("z", gTerrainViewMinCellZ, gTerrainViewCellCountZ, (int)gTerrainViewFrustum[0][2], yaw, pitch);
                checkf(farthest_corner() > 61.9f, "fill: the view still reaches %.1f cells", farthest_corner());
            }
        }
    }
    terrain_camera_x = 8.0f;
}

float sqrtf(float);

static float ground_reach(void) {
    float most = 0.0f;
    int i;

    for (i = 1; i < 5; i++) {
        float x = gTerrainViewFrustum[i][0] - gTerrainViewFrustum[0][0];
        float y = gTerrainViewFrustum[i][1] - gTerrainViewFrustum[0][1];
        float z = gTerrainViewFrustum[i][2] - gTerrainViewFrustum[0][2];
        float length = sqrtf(x * x + y * y + z * z);

        most = length > most ? length : most;
    }
    return most;
}

TEST(max_fits_the_game_s_own_ground_at_every_angle) {
    static const float aspects[] = {4.0f / 3.0f, 16.0f / 9.0f, 20.0f / 9.0f};
    static const float wants[] = {2.0f, 1.9f, 1.7f};
    int i;

    terrain_fov = 65.0f;
    draw_step = RS64_DIST_MAX;
    for (i = 0; i < 3; i++) {
        float most = 0.0f;
        float ratio = 0.0f;
        float pitch;
        float yaw;

        for (pitch = -1.5f; pitch < 1.6f; pitch += 0.1f) {
            for (yaw = 0.0f; yaw < 6.3f; yaw += 0.1f) {
                terrain_depth(aspects[i], 24.0f, 1.0f, yaw, pitch);
                ratio = rs64_draw_ratio(ground_reach());
                most = farthest_corner() * ratio > most ? farthest_corner() * ratio : most;
                checkf(fabsf(ratio - wants[i]) < 0.05f, "shape %d: the ratio is %f, want %f", i, ratio, wants[i]);
            }
        }
        checkf(most < 62.01f && (i == 0 || most > 61.5f), "shape %d: ground reaches %f cells at most", i, most);
    }
    draw_step = RS64_DIST_N64;
    terrain_fov = 75.0f;
}

TEST(level_10_gets_a_fresh_ratio_without_ground) {
    struct SceneViewCamera cam;
    static struct TerrainRenderNode node;
    struct TerrainRenderNode *head = NULL;
    struct TerrainRenderArg arg;
    struct NpcContext *ctx[2];

    terrain_setup();
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&node, 0, sizeof(node));
    cam.fov = 65.0f;
    node.childNpc = 0xFFFF;
    ctx[0] = NULL;
    ctx[1] = (struct NpcContext *)&node;
    arg.camera = (u8 *)&cam;
    arg.sceneListHead = &head;
    draw_step = RS64_DIST_MAX;
    rs64_draw_ratio(40.0f);
    gCurrentLevel = 10;
    terrainRenderNpcHandler((struct NpcContext *)ctx, 4, &arg);
    checkf(rs64_long_far(38.0f) == 74.0f, "max on level 10 is 2 times, far plane %f", rs64_long_far(38.0f));
    draw_step = RS64_DIST_N64;
    terrainRenderNpcHandler((struct NpcContext *)ctx, 4, &arg);
    checkf(rs64_long_far(38.0f) == 38.0f, "a change of setting is taken up, far plane %f", rs64_long_far(38.0f));
    gCurrentLevel = 0;
}

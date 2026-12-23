#include "main/terrain_grid_raster.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"

#include "../src/draw_distance.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

#include "game_camera_sky.h"
#include "rs64_test.h"

extern u8 gCinematicActive;
u8 gMenuOverlayActive;
u16 gMenuOverlayScreen;
s32 gCutsceneFrame;

RS64_ZERO_STUB(recycleGridCellToFreeList);
RS64_ZERO_STUB(requestViFlagsClear);
RS64_ZERO_STUB(requestViFlagsSet);
RS64_ZERO_STUB(resetMeshFrameStamp);
RS64_ZERO_STUB(setFogEnabled);
RS64_ZERO_STUB(slotDispatcherIter);
RS64_ZERO_STUB(touchGridCell);
RS64_ZERO_STUB(updateGridCellColors);

struct SceneViewSlot gSceneViewSlots[1];
enum Level gCurrentLevel;
u32 gMissionFlags;
#define LOW_CAMERA_REACH 29.1f

static float fog_start;
static float fog_scale;

s32 setFogParams(s32 r, s32 g, s32 b, f32 start, f32 scale) {
    fog_start = start;
    fog_scale = scale;
    return 0;
}

static int draw_step;

int rs64_settings_get(Rs64Setting s) {
    return s == RS64_SET_DRAW_DISTANCE ? draw_step : 0;
}

static void load_a_long_level(void) {
    draw_step = RS64_DIST_MAX;
    rs64_mission_cells(2048);
    draw_step = RS64_DIST_N64;
}

int rs64t_sky_links_meshes(void);
int rs64t_cloud_run(struct SceneViewCamera *cam, int height, float fov, int frames, unsigned int *trace, int *most);
extern float rs64t_cloud_far;
int rs64t_named_child_node(void);
int rs64t_attach_point_table(void);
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

void rs64t_cloud_face(int k, u32 st[4], s16 corner[4][2]);

TEST(cloud_tiles_run_across_and_away) {
    u32 st[4];
    s16 corner[4][2];
    int k;
    int i;

    for (k = 0; k < 14; k++) {
        rs64t_cloud_face(k, st, corner);
        for (i = 0; i < 4; i++) {
            u32 want = (corner[i][0] > 0 ? 0x10000000 : 0) | (corner[i][1] > 0 ? 0x1000 : 0);
            checkf(st[i] == want, "cloud %d corner %d: texture word %08x, want %08x", k, i, (unsigned)st[i], (unsigned)want);
        }
    }
}

#define LOW_RES_VIEW (320.0f / 224.0f)
#define HIGH_RES_VIEW (464.0f / 448.0f * 4.0f / 3.0f)

static void check_sky(const char *shape, float view_aspect, float aspect) {
    struct SkyMisses n;

    rs64_widescreen_set_current(aspect);
    n = rs64t_sky_misses(view_aspect, rs64_widescreen_wide_scale());
    checkf(n.fill == 0, "%s: %d points under the sky are not filled (%d views)", shape, n.fill, n.views);
    checkf(n.sector == 0, "%s: %d points of sky have no sky (%d views)", shape, n.sector, n.views);
    checkf(n.over_room == 0, "%s: %d views use more rectangles than there is room for", shape, n.over_room);
    rs64_widescreen_set_current(0.0f);
}

TEST(sky_and_fill_cover_the_picture_at_every_roll_and_pitch) {
    check_sky("4:3 low", LOW_RES_VIEW, 4.0f / 3.0f);
    check_sky("4:3 high", HIGH_RES_VIEW, 4.0f / 3.0f);
    check_sky("16:9", LOW_RES_VIEW, 16.0f / 9.0f);
    check_sky("1200x540", LOW_RES_VIEW, 1200.0f / 540.0f);
}

TEST(sky_fill_leaves_the_n64_edge_column_beside_the_sky) {
    check(rs64t_sky_fill_leaves_the_n64_edge(), "at 4:3 the last column is filled under the horizon only");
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
    load_a_long_level();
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
    rs64_draw_ratio(LOW_CAMERA_REACH);
    rs64t_cloud_far = 100.0f;
}

TEST(named_child_node_is_found_in_the_object_table) {
    check(rs64t_named_child_node(), "named child node comes from the object entry's named mesh table");
    check(rs64t_attach_point_table(), "attach points come from the object entry's third named table");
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

static const float shapes[] = {4.0f / 3.0f, 16.0f / 9.0f, 20.0f / 9.0f};

TEST(the_ground_is_longer_by_the_setting_at_every_angle) {
    static const float wants[][3] = {{1.5f, 1.5f, 1.5f}, {2.0f, 1.9f, 1.7f}};
    int step;
    int i;

    load_a_long_level();
    terrain_fov = 65.0f;
    for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
        for (i = 0; i < 3; i++) {
            float want = wants[step - RS64_DIST_FAR][i];
            float most = 0.0f;
            float pitch;
            float yaw;

            for (pitch = -1.5f; pitch < 1.6f; pitch += 0.1f) {
                for (yaw = 0.0f; yaw < 6.3f; yaw += 0.1f) {
                    float n64;
                    float longer;

                    draw_step = RS64_DIST_N64;
                    n64 = terrain_depth(shapes[i], 24.0f, 1.0f, yaw, pitch);
                    draw_step = step;
                    longer = terrain_depth(shapes[i], 24.0f, 1.0f, yaw, pitch);
                    most = farthest_corner() > most ? farthest_corner() : most;
                    checkf(fabsf(longer / n64 - want) < 0.05f, "step %d, shape %d, yaw %.1f, pitch %.1f: ground is %f times as deep, want %f",
                           step, i, yaw, pitch, longer / n64, want);
                }
            }
            checkf(most < 62.01f, "step %d, shape %d: ground reaches %f cells at most", step, i, most);
        }
    }
    draw_step = RS64_DIST_N64;
    terrain_fov = 75.0f;
}

struct FlightView {
    Vec3f frustum[5];
    float far_plane;
    float fog_start;
    float fog_end;
};

static struct FlightView flight_frame(float aspect, float distance, float height) {
    static struct TerrainRenderNode node;
    struct SceneViewCamera cam;
    struct TerrainRenderNode *head = NULL;
    struct TerrainRenderArg arg;
    struct NpcContext *ctx[2];
    struct FlightView view;
    enum Level level = gCurrentLevel;

    terrain_setup();
    gCurrentLevel = level;
    gTerrainViewDistUpper = 16.0f;
    gTerrainViewDistLower = 24.0f;
    gTerrainViewDistUpperY = 2.0f;
    gTerrainViewDistLowerY = -8.0f;
    gFogStartFraction = level == LEVEL_NONNAH ? 0.3f : 0.9f;
    gTerrainViewDistance = distance;
    terrainCamera.mtx.m[3][1] = height;
    __builtin_memset(&cam, 0, sizeof(cam));
    __builtin_memset(&node, 0, sizeof(node));
    cam.fov = 65.0f;
    node.childNpc = 0xFFFF;
    ctx[0] = NULL;
    ctx[1] = (struct NpcContext *)&node;
    arg.camera = (u8 *)&cam;
    arg.sceneListHead = &head;
    rs64_widescreen_set_current(aspect);
    terrainRenderNpcHandler((struct NpcContext *)ctx, 4, &arg);
    rs64_widescreen_set_current(4.0f / 3.0f);
    __builtin_memcpy(view.frustum, gTerrainViewFrustum, sizeof(view.frustum));
    view.far_plane = cam.farPlane;
    view.fog_start = fog_start;
    view.fog_end = fog_start + 32.0f / fog_scale;
    return view;
}

static float view_depth(const struct FlightView *view) {
    return (view->frustum[1][2] + view->frustum[3][2]) / 2.0f - view->frustum[0][2];
}

#define LOW -9.0f
#define HIGH 3.0f

TEST(the_far_plane_and_the_fog_s_end_follow_the_ground) {
    int step;
    int i;

    load_a_long_level();
    gCurrentLevel = 0;
    for (i = 0; i < 3; i++) {
        struct FlightView n64;

        draw_step = RS64_DIST_N64;
        n64 = flight_frame(shapes[i], 24.0f, LOW);
        checkf(n64.far_plane == 38.0f, "n64: far plane %f", n64.far_plane);
        checkf(n64.fog_start == 38.0f * 0.9f, "n64: fog starts at %f", n64.fog_start);
        for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
            struct FlightView now;
            float ratio;

            draw_step = step;
            now = flight_frame(shapes[i], 24.0f, LOW);
            ratio = view_depth(&now) / view_depth(&n64);
            checkf(ratio > 1.4f, "step %d, shape %d: ground is %f times as deep", step, i, ratio);
            checkf(fabsf(now.far_plane - (2.0f + 36.0f * ratio)) < 0.01f, "step %d, shape %d: far plane %f with ground %f times as deep",
                   step, i, now.far_plane, ratio);
            checkf(2.0f * view_depth(&now) > now.far_plane, "step %d, shape %d: ground ends at %f, before the far plane at %f",
                   step, i, 2.0f * view_depth(&now), now.far_plane);
            checkf(fabsf(now.fog_end - now.far_plane) < 0.01f, "step %d, shape %d: fog ends at %f, far plane %f", step, i, now.fog_end, now.far_plane);
            checkf(fabsf(now.fog_start - (n64.fog_start + 0.9f * now.far_plane) / 2.0f) < 0.01f, "step %d, shape %d: fog starts at %f, not halfway from %f to %f",
                   step, i, now.fog_start, n64.fog_start, 0.9f * now.far_plane);
            checkf(now.fog_start * now.fog_start / 4.0f > gTerrainNearListDistSq, "step %d, shape %d: fog starts at %f, inside the near list",
                   step, i, now.fog_start);
        }
    }
    draw_step = RS64_DIST_N64;
}

TEST(a_descent_leaves_the_ground_one_frame_behind_as_on_the_n64) {
    int step;

    load_a_long_level();
    gCurrentLevel = 0;
    for (step = RS64_DIST_N64; step <= RS64_DIST_MAX; step++) {
        float ratio = 1.0f + 0.5f * (float)step;
        struct FlightView n64;
        struct FlightView first;
        struct FlightView second;

        draw_step = RS64_DIST_N64;
        n64 = flight_frame(4.0f / 3.0f, 16.0f, HIGH);
        draw_step = step;
        first = flight_frame(4.0f / 3.0f, 16.0f, LOW);
        second = flight_frame(4.0f / 3.0f, gTerrainViewDistance, LOW);
        checkf(near_ratio(view_depth(&first), view_depth(&n64), ratio), "step %d: the first frame's ground keeps the high camera's distance", step);
        checkf(fabsf(first.far_plane - (2.0f + 36.0f * ratio)) < 0.01f, "step %d: the first frame's far plane is the low camera's, %f", step, first.far_plane);
        checkf(near_ratio(view_depth(&second), view_depth(&first), 1.5f), "step %d: the ground catches up in the next frame", step);
        checkf(second.far_plane == first.far_plane, "step %d: the far plane stays, %f", step, second.far_plane);
        checkf(fabsf(first.fog_start - 0.9f * (38.0f + first.far_plane) / 2.0f) < 0.01f && fabsf(first.fog_end - first.far_plane) < 0.01f, "step %d: fog from %f to %f in the first frame",
               step, first.fog_start, first.fog_end);
        checkf(n64.fog_start == 26.0f * 0.9f, "high up fog starts at %f", n64.fog_start);
    }
    draw_step = RS64_DIST_N64;
}

static void same_view(const char *name) {
    struct FlightView n64;
    struct FlightView now;
    int step;

    draw_step = RS64_DIST_N64;
    n64 = flight_frame(4.0f / 3.0f, 24.0f, LOW);
    for (step = RS64_DIST_FAR; step <= RS64_DIST_MAX; step++) {
        draw_step = step;
        now = flight_frame(4.0f / 3.0f, 24.0f, LOW);
        checkf(__builtin_memcmp(&n64, &now, sizeof(now)) == 0, "step %d: %s keeps the N64's ground, far plane and fog", step, name);
    }
    draw_step = RS64_DIST_N64;
}

TEST(cutscenes_and_level_2_keep_the_n64_view) {
    struct FlightView n64;
    struct FlightView now;

    load_a_long_level();
    gCurrentLevel = 0;
    gCinematicActive = 1;
    same_view("a cutscene");
    gCinematicActive = 0;
    gMissionFlags = 4;
    same_view("a cutscene inside a mission");
    gMissionFlags = 0;
    gCurrentLevel = LEVEL_NONNAH;
    same_view("level 2");
    gCurrentLevel = 0;
    n64 = flight_frame(4.0f / 3.0f, 24.0f, LOW);
    draw_step = RS64_DIST_MAX;
    now = flight_frame(4.0f / 3.0f, 24.0f, LOW);
    checkf(now.far_plane > n64.far_plane, "flight after a cutscene is longer again, far plane %f", now.far_plane);
    draw_step = RS64_DIST_N64;
}

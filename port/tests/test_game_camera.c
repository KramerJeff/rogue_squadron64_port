#include "main/terrain_grid_raster.c"

#include <stddef.h>
#include <stdio.h>

#include "main/scene_slot_types.h"

#include "rs64_test.h"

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

int rs64t_sky_links_meshes(void);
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

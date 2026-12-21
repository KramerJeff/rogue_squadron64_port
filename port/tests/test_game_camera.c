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

void rs64t_camera_sky_view(size_t *o);
void rs64t_camera_cutscene_view(size_t *o);
void rs64t_camera_subtitle_view(size_t *o);
void rs64t_camera_mesh_view(size_t *o);
void rs64t_camera_mission_view(size_t *o);
int rs64t_sky_links_meshes(void);
int rs64t_named_child_node(void);
void rs64t_env_map_view(size_t *o);
int rs64t_env_map_frees_rest_positions(void);
int rs64t_env_map_reads_a_high_model(void);
int rs64t_cutscene_wing_fold(void);
int rs64t_cutscene_cockpit_list(void);
int rs64t_cutscene_cockpit_pose(void);
int rs64t_mesh_entry_scale(void);

#define CAM(f) offsetof(struct SceneViewCamera, f)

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

TEST(sky_reads_the_camera_by_name) {
    size_t o[7];
    rs64t_camera_sky_view(o);
    check(o[0] == CAM(width), "sky camera width");
    check(o[1] == CAM(height), "sky camera height");
    check(o[2] == CAM(centerY), "sky camera centre y");
    check(o[3] == CAM(fov), "sky camera fov");
    check(o[4] == CAM(farPlane), "sky camera far plane");
    check(o[5] == CAM(mtx), "sky camera matrix");
    check(o[6] == 5 * sizeof(void *), "sky clip list is the render message's sixth pointer");
}

TEST(cutscene_view_is_a_scene_camera) {
    size_t o[14];
    rs64t_camera_cutscene_view(o);
    check(o[0] == CAM(width), "cutscene view width");
    check(o[1] == CAM(height), "cutscene view height");
    check(o[2] == CAM(centerX), "cutscene view centre x");
    check(o[3] == CAM(centerY), "cutscene view centre y");
    check(o[4] == CAM(fov), "cutscene view fov");
    check(o[5] == CAM(nearPlane), "cutscene view near plane");
    check(o[6] == CAM(farPlane), "cutscene view far plane");
    check(o[7] == CAM(mtx), "cutscene view matrix");
    check(o[8] >= sizeof(struct SceneViewCamera), "cutscene loop context holds a whole camera");
    check(o[9] == CAM(width), "cutscene fade viewport width");
    check(o[10] == CAM(height), "cutscene fade viewport height");
    check(o[11] == CAM(nearPlane), "cutscene render near plane");
    check(o[12] == CAM(farPlane), "cutscene render far plane");
    check(o[13] == 5 * sizeof(void *), "cutscene clear rects are the render message's sixth pointer");
}

TEST(subtitles_link_into_the_late_list) {
    size_t o[3];
    rs64t_camera_subtitle_view(o);
    check(o[0] == CAM(lateList), "subtitle owner list is the camera late list");
    check(o[1] == CAM(width), "subtitle owner width");
    check(o[2] == CAM(height), "subtitle owner height");
}

TEST(mesh_lod_reads_the_far_plane) {
    size_t o[1];
    rs64t_camera_mesh_view(o);
    check(o[0] == CAM(farPlane), "mesh visibility far distance is the camera far plane");
}

TEST(cutscene_bars_set_the_camera_by_name) {
    size_t o[2];
    rs64t_camera_mission_view(o);
    check(o[0] == CAM(height), "mission cutscene view height");
    check(o[1] == CAM(fov), "mission cutscene view fov");
}

TEST(sky_links_its_meshes_by_their_scene_nodes) {
    check(rs64t_sky_links_meshes(), "sky links the dome and its bodies by their scene nodes");
}

TEST(named_child_node_is_found_in_the_object_table) {
    check(rs64t_named_child_node(), "named child node comes from the object entry's named mesh table");
}

TEST(env_map_model_is_a_mesh_by_name) {
    size_t o[6];
    rs64t_env_map_view(o);
    check(o[0] == offsetof(struct meshdef1, flags), "env map model flags");
    check(o[1] == offsetof(struct meshdef1, facegroup_pointer), "env map model face group");
    check(o[2] == offsetof(struct meshdef1, vertex_pointers[0]), "env map model positions");
    check(o[3] == offsetof(struct meshdef1, vertex_pointers[1]), "env map model normals");
    check(o[4] == offsetof(struct facegroup, face_offset), "env map face list");
    check(o[5] == offsetof(struct facegroup, face_count), "env map face count");
    check(rs64t_env_map_frees_rest_positions(), "env map frees each engine's rest positions");
    check(rs64t_env_map_reads_a_high_model() == 1, "env map setup keeps the whole model pointer");
    check(rs64t_cutscene_wing_fold(), "cutscene wing fold poses the node matrices and leaves the node links alone");
    check(rs64t_cutscene_cockpit_list(), "cutscene cockpit draw list starts at the instance's first node");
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

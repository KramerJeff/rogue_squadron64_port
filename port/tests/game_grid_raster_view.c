#include "main/terrain_grid_raster.c"

#include <stddef.h>

void rs64t_grid_raster_view(size_t *o) {
    o[0] = offsetof(struct GridMesh, face) + offsetof(struct GridFace, posX);
    o[1] = offsetof(struct GridMesh, face) + offsetof(struct GridFace, lod);
    o[2] = offsetof(struct GridMesh, face) + offsetof(struct GridFace, blend);
    o[3] = offsetof(struct GridMesh, flags);
    o[4] = offsetof(struct GridMesh, litColors);
}

struct GameSettings gGameSettings;

void rs64t_build_one_cell(void *cell, int cheat) {
    struct GridNode node;
    struct GridFace *nearList;

    __builtin_memset(&node, 0, sizeof(node));
    __builtin_memset(gTerrainViewCellNodes, 0, sizeof(gTerrainViewCellNodes));
    node.dist = 1.0f;
    node.mesh = cell;
    gTerrainViewCellCountX = 1;
    gTerrainViewCellCountZ = 1;
    gGameSettings.unlockAndSettingsFlags[0] = cheat ? 0x08000000 : 0;
    buildGridCellMeshForFace(&node, &nearList);
    gGameSettings.unlockAndSettingsFlags[0] = 0;
}

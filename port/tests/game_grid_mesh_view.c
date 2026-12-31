#include "main/grid_cell_mesh.c"

#include <stddef.h>

void rs64t_grid_mesh_view(size_t *o) {
    o[0] = offsetof(GridCell, lod);
    o[1] = offsetof(GridCell, heights);
    o[2] = offsetof(GridCell, colors);
    o[3] = offsetof(GridCell, litColors);
    o[4] = sizeof(GridCell);
    o[5] = offsetof(GridCell, flags);
}

void rs64t_point_light_colour(u32 word, f32 *out) {
    static DebrisData light;
    struct NpcContext npc;
    DebrisMsg msg;

    __builtin_memset(&light, 0, sizeof(light));
    __builtin_memset(&npc, 0, sizeof(npc));
    __builtin_memset(&msg, 0, sizeof(msg));
    npc.ctx = (UNIDENTIFIED_TYPE *)&light;
    msg.flags = 2;
    msg.frames = word;
    terrainPointLightNpcHandler(&npc, 0x1000, &msg);
    out[0] = light.color[0];
    out[1] = light.color[1];
    out[2] = light.color[2];
}

void rs64t_point_light_run(int msg, f32 x, f32 seconds) {
    static DebrisData light;
    static u32 nodes[64];
    struct NpcContext npc;
    DebrisMsg spawn;

    __builtin_memset(&npc, 0, sizeof(npc));
    npc.ctx = (UNIDENTIFIED_TYPE *)&light;
    if (msg == 0x1000) {
        __builtin_memset(&light, 0, sizeof(light));
        __builtin_memset(&spawn, 0, sizeof(spawn));
        light.linkNodes[0] = 0xFFFF;
        spawn.flags = 3;
        spawn.frames = 0xFF000000u;
        spawn.pos[0] = x;
        spawn.radius = 6.0f;
        terrainPointLightNpcHandler(&npc, 0x1000, &spawn);
        light.flags &= ~1;
        return;
    }
    if (msg == 2) {
        gDoublyLinkedNodePool12 = (struct hmp_related_linked_list *)nodes;
        gDoublyLinkedNodePool12FreeHead = 0;
    }
    terrainPointLightNpcHandler(&npc, (u16)msg, &seconds);
}

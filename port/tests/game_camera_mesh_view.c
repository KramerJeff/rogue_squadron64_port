#include "main/mesh_objects.c"

#include <stddef.h>

#include "main/scene_slot_types.h"

_Static_assert(offsetof(struct UnkRenderCtx, farDistance) == offsetof(struct SceneViewCamera, farPlane), "mesh visibility far distance is the camera far plane");

int rs64t_named_child_node(void) {
    static struct object_entry entry;
    static struct MeshInstance inst;
    static struct {
        void *mesh;
        u8 name[8];
    } table[3];
    static u8 meshA[8];
    static u8 meshB[8];
    table[0].mesh = meshA;
    __builtin_memcpy(table[0].name, "glw_a", 6);
    table[1].mesh = meshB;
    __builtin_memcpy(table[1].name, "glw_b", 6);
    entry.offs.hdr.namedEntryTables[1] = table;
    inst.object_entry = &entry;
    return (void *)findModelChildNodeByName(&inst, (u8 *)"glw_b") == (void *)&table[1];
}

int rs64t_mesh_entry_scale(void) {
    static struct object_entry entry;
    struct object_entry *p = &entry;

    entry.afloat = 2.5f;
    return getNpcContextFloatAt34((struct UnkFloatAt34 **)&p) == 2.5f;
}

int rs64t_attach_point_table(void) {
    static struct object_entry entry;
    static struct MeshInstance inst;
    static u8 table[8 + 36 + 8 + 72 + 8];
    struct UnkNameTreeCursor cursor;
    s32 idx = -1;
    int ok;

    __builtin_memcpy(table, "tpt0", 5);
    table[7] = 1;
    __builtin_memcpy(table + 44, "spt1", 5);
    table[51] = 2;
    entry.offs.hdr.namedEntryTables[2] = table;
    inst.object_entry = &entry;
    ok = readFirstAttachPoint((struct UnkNameTreeOwner *)&inst, &cursor) == 1 && __builtin_strcmp(cursor.name, "tpt0") == 0 && cursor.count == 1;
    ok = ok && readNextAttachPoint(&cursor) == 1 && __builtin_strcmp(cursor.name, "spt1") == 0 && cursor.count == 2;
    ok = ok && readNextAttachPoint(&cursor) == 0;
    ok = ok && findAttachPointByName((struct UnkNameTreeOwner *)&inst, (u8 *)"spt1", &idx) == 2 && idx == 1;
    ok = ok && getAttachPointEntry((struct UnkNameTreeOwner *)&inst, (u8 *)"spt1", 1) == table + 52 + 36;
    return ok;
}

char *rs_strcpy(char *dst, char *src) {
    return __builtin_strcpy(dst, src);
}

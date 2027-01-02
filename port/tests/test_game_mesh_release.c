#include "main/mesh_objects.c"

#include "rs64_test.h"

u16 gMeshInstanceIdFreeTop;
u8 gMeshInstanceIdFreeList[0x80];

static void *freed;

void rs_free(void *p) {
    freed = p;
}

static void *release(u16 flags, u8 detail, u8 id) {
    static struct object_entry entry;
    static struct MeshInstance mesh;

    entry.bshort = 2;
    mesh.object_entry = &entry;
    mesh.flags = flags;
    mesh.currentLod = detail;
    mesh.id = id;
    freed = NULL;
    gMeshInstanceIdFreeTop = 0;
    releaseMeshInstance(&mesh);
    return freed;
}

TEST(a_model_on_the_heap_is_freed_at_every_detail_level) {
    int detail;

    for (detail = 0; detail < 4; detail++) {
        checkf(release(0, detail, 0) != NULL, "a heap model at detail %d is freed", detail);
        checkf(release(0x20, detail, 7) != NULL, "a heap model at detail %d with an id is freed", detail);
    }
}

TEST(a_model_inside_another_block_is_not_freed) {
    int detail;

    for (detail = 0; detail < 4; detail++) {
        checkf(release(1, detail, 0) == NULL, "a tow cable segment at detail %d is left alone", detail);
        checkf(release(1, detail, 0x10) == NULL, "a tow cable segment at detail %d with an id is left alone", detail);
        checkf(release(0x1001, detail, 0) != NULL, "a block with both flags at detail %d is freed", detail);
    }
}

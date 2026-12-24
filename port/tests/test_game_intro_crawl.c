#include "menu_overlay/intro_crawl.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

#include "main/scene_slot_types.h"

#include "rs64_test.h"

RS64_ZERO_STUB(resetMeshFrameStamp);
RS64_ZERO_STUB(setMat34Identity);

static u8 *highArena;
static size_t highUsed;
static int frees;
static int released;

void *rs_malloc(u32 size, u16 flags) {
    void *p;
    if (highArena == NULL) {
        highArena = mmap((void *)0x7d0000000000ULL, 0x100000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    }
    p = highArena + highUsed;
    highUsed += (size + 15) & ~15u;
    return p;
}

void rs_free(void *p) {
    frees++;
}

void rs_memset(void *p, u8 v, u32 n) {
    memset(p, v, n);
}

void zmemcpy(void *d, void *s, u32 n) {
    memcpy(d, s, n);
}

char *getGameOrFrontText(s32 textId) {
    return "AB\n";
}

s16 getGlyphWidth(u16 font, u8 c) {
    return 32;
}

u16 getGlyphTextureIdA(u16 fontId, s32 charCode) {
    return 0xFFFF;
}

u16 getGlyphTextureIdS(u16 font, u8 c) {
    return c;
}

s32 enqueueMeshForDeferredRelease(struct meshdef1 *m) {
    released++;
    return 0;
}

TEST(camera_setup_reads_as_a_scene_camera) {
    check(offsetof(struct UnkModelViewerView, lights) == offsetof(struct SceneViewCamera, lights), "view lights");
    check(offsetof(struct UnkModelViewerView, lateList) == offsetof(struct SceneViewCamera, lateList), "view late list");
    check(offsetof(struct UnkModelViewerView, earlyList) == offsetof(struct SceneViewCamera, earlyList), "view early list");
    check(offsetof(struct UnkModelViewerView, width) == offsetof(struct SceneViewCamera, width), "view width");
    check(offsetof(struct UnkModelViewerView, farPlane) == offsetof(struct SceneViewCamera, farPlane), "view far plane");
    check(offsetof(struct UnkModelViewerView, invMtx) == offsetof(struct SceneViewCamera, mtx), "view matrix");
}

TEST(text_mesh_links_glyph_faces_by_name) {
    struct meshdef0_inner page;
    struct UnkTextMesh *mesh;
    struct UnkGlyphFace *g;
    u32 *uv;

    buildIntroCrawlTextMesh(0, &page);
    mesh = (struct UnkTextMesh *)page.meshdef1_pointer;
    check(mesh != NULL, "page holds the first line");
    if (mesh == NULL) {
        return;
    }
    g = gIntroCrawlGlyphFaces;
    check(mesh->m.vertex_counts[0] == 8, "first line has two glyph quads");
    check(mesh->m.facegroup_pointer == &g[0].grp, "line lists the first glyph face");
    check(g[0].grp.next_facegroup == &g[1].grp, "second glyph follows the first");
    check(g[1].grp.prev_facegroup == &g[0].grp, "second glyph links back");
    check(g[1].grp.face_offset == (struct face *)&g[1].face, "glyph face group points at its face");
    check(((struct face *)&g[1].face)->material.as_pair.material_index == 'B', "glyph texture is the material");
    uv = (u32 *)g[0].face.uv;
    check(uv[0] == 0 && uv[1] == 0x0FC00000 && uv[2] == 0x0FC00FC0 && uv[3] == 0x00000FC0,
          "glyph texture coordinates are words with u in the high half");
    check(mesh->verts == (void *)mesh->m.vertex_pointers[0], "line vertices");
    check(mesh->verts[0][1] == -0.5f && mesh->verts[2][1] == 0.5f, "glyph quad rows");
    check(mesh->verts[4][0] - mesh->verts[0][0] == 0.5f, "second glyph advanced by its width");
    check(mesh->m.next_meshdef1_pointer != NULL, "the empty last line follows");
    released = 0;
    releaseMeshLinkedList((struct UnkMeshListOwner *)&page);
    check(released == 2, "release walks both lines");
    frees = 0;
    freeIntroCrawlTextMesh((struct UnkModelViewer *)&page);
    check(frees == 4, "free walks the lines, their vertices and the glyph faces");
}

TEST(crawl_listener_holds_the_native_sound_struct) {
    check(sizeof(struct SndListener) >= 2 * sizeof(void *) + 0x80, "crawl listener: room for the native SndListener");
    check(_Alignof(struct SndListener) >= _Alignof(void *), "crawl listener: pointer aligned");
}

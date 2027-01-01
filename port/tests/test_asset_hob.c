#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hob.h"
#include "../src/assets/hob_load.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
}

static const void *forgotten;
static unsigned int forgotten_size;

static const struct object_entry *registered;
static u32 registered_count;

void rs64_ships_loaded(const struct object_entry *objects, u32 count) {
    (void)objects;
    (void)count;
}

void rs64_people_loaded(const struct object_entry *objects, u32 count) {
    (void)objects;
    (void)count;
}

void rs64_buildings_loaded(const struct object_entry *objects, u32 count) {
    registered = objects;
    registered_count = count;
}

void rs64_mesh_forget(const void *from, unsigned int size) {
    forgotten = from;
    forgotten_size = size;
}

#include "rs64_test.h"
#include "fixtures.h"

enum {
    OBJ = 0x08, PRE0 = 0x7C, PRE1 = 0x90, NODE_A = 0xA4, NODE_B = 0x128, MESH = 0x1B0, FG = 0x20C, FACE1 = 0x21C,
    FACE2 = 0x23C, FACES_END = 0x260, VERTS = 0x260, EXCL = 0x280, ATTACH = 0x28C, COLL = 0x2C0, TABLE0 = 0x2F8,
    FILE_SIZE = 0x300
};

static u8 *build(void) {
    u8 *f = calloc(1, FILE_SIZE);
    int i;
    put16(f, 1);
    put32(f + 4, FILE_SIZE - 4);
    memcpy(f + OBJ, "obj", 4);
    put32(f + OBJ + 0x10, NODE_A);
    put32(f + OBJ + 0x14, PRE0);
    put32(f + OBJ + 0x18, PRE1);
    put32(f + OBJ + 0x28, TABLE0);
    put32(f + OBJ + 0x2C, EXCL);
    put32(f + OBJ + 0x30, ATTACH);
    putf(f + OBJ + 0x34, 1.0f);
    put32(f + OBJ + 0x58, COLL);
    put16(f + PRE0, 2);
    put16(f + PRE0 + 2, 1);
    put32(f + PRE0 + 4, 0x11);
    put32(f + PRE0 + 8, NODE_A);
    put32(f + PRE0 + 12, 0x22);
    put32(f + PRE0 + 16, NODE_B);
    put16(f + PRE1, 2);
    put16(f + PRE1 + 2, 1);
    put32(f + PRE1 + 4, MESH);
    put32(f + NODE_A + 0x0C, NODE_B);
    put32(f + NODE_A + 0x10, MESH);
    putf(f + NODE_A + 0x14, 3.0f);
    put32(f + NODE_A + 0x4C, 1);
    putf(f + NODE_A + 0x50, 7.0f);
    put32(f + NODE_B + 0x08, NODE_A);
    put32(f + MESH - 4, FACES_END);
    put32(f + MESH + 0x0C, 0x40);
    put32(f + MESH + 0x14, 4);
    putf(f + MESH + 0x1C, 0.5f);
    put32(f + MESH + 0x20, FG);
    put32(f + MESH + 0x24, VERTS);
    putf(f + MESH + 0x2C, 9.0f);
    put32(f + MESH + 0x30, 7);
    put32(f + MESH + 0x10, 0x55);
    put32(f + MESH + 0x34, 0x1234);
    put32(f + FG + 0x08, FACE1);
    put32(f + FG + 0x0C, 2);
    put32(f + FACE1, 0x4);
    put32(f + FACE1 + 4, (8u << 24) | (3u << 18) | 5u);
    put16(f + FACE1 + 8, 1);
    put16(f + FACE1 + 12, 0);
    put16(f + FACE1 + 14, 1);
    put16(f + FACE1 + 16, 2);
    put32(f + FACE1 + 20, 0x00100020);
    put32(f + FACE1 + 24, 0x00300040);
    put32(f + FACE1 + 28, 0x00500060);
    put32(f + FACE2, 0x18);
    put32(f + FACE2 + 4, (9u << 24) | (3u << 18) | (5u << 12));
    put16(f + FACE2 + 12, 0);
    put16(f + FACE2 + 14, 1);
    put16(f + FACE2 + 16, 2);
    put16(f + FACE2 + 18, 3);
    for (i = 0; i < 16; i++) {
        f[FACE2 + 20 + i] = 0x10 + i;
    }
    for (i = 0; i < 4; i++) {
        put16(f + VERTS + i * 8, 10 * (i + 1));
        put16(f + VERTS + i * 8 + 2, -5);
        put16(f + VERTS + i * 8 + 4, 100);
    }
    memcpy(f + ATTACH, "hp", 2);
    f[ATTACH + 7] = 1;
    putf(f + ATTACH + 8, 2.5f);
    f[COLL + 1] = 0;
    putf(f + COLL + 4, -1.0f);
    f[COLL + 0x1C + 1] = 0xFF;
    return f;
}

TEST(test_hob) {
    u8 *f = build();
    struct Rs64HobFile *h = rs64_hob_load(f, FILE_SIZE, 0);
    struct object_entry *o;
    struct meshdef0 *a;
    struct meshdef0 *b;
    struct meshdef1 *m;
    struct facegroup *fg;
    struct face *f1;
    struct face *f2;
    u8 *p;
    u32 block;
    check(h != NULL && registered == h->objects && registered_count == h->object_count, "hob_offers_its_buildings");
    check(h != NULL, "hob_loaded");
    check(forgotten == h && forgotten_size > FILE_SIZE, "hob_forgets_the_models_of_the_last_one");
    if (h == NULL) {
        return;
    }
    o = &h->objects[0];
    check(h->object_count == 1 && strcmp(o->object_name, "obj") == 0 && o->afloat == 1.0f, "hob_object");
    a = o->meshdef0;
    check(a != NULL && a->inner.two_floats[0] == 3.0f && a->flags == 1 && a->somevector0[0] == 7.0f, "hob_node_a");
    b = a != NULL ? a->inner.firstChild : NULL;
    check(b != NULL && b->inner.parent == a, "hob_node_b_parent");
    check(o->meshdef0_prelude_offset != NULL && o->meshdef0_prelude_offset->meshdef0_count == 2 &&
              o->meshdef0_prelude_offset->ents[0].meshdef0_offset == a &&
              o->meshdef0_prelude_offset->ents[1].meshdef0_offset == b &&
              o->meshdef0_prelude_offset->ents[1].flags == 0x22,
          "hob_prelude0");
    m = a != NULL ? a->inner.meshdef1_pointer : NULL;
    check(o->offs.hdr.meshdef1_prelude_offsets[0] != NULL &&
              o->offs.hdr.meshdef1_prelude_offsets[0]->meshdef1_offsets_mostly[0] == m &&
              o->offs.hdr.meshdef1_prelude_offsets[0]->meshdef1_offsets_mostly[1] == 0 &&
              o->offs.hdr.meshdef1_prelude_offsets[1] == NULL,
          "hob_prelude1");
    check(m != NULL && m->flags == 0x40 && m->vertex_counts[0] == 4 && m->some_float == 0.5f && m->unk2C == 0x41100000 &&
              m->unk30 == 7 && m->unk34[0] == NULL && m->unk10 == 0x55,
          "hob_mesh");
    if (m == NULL) {
        return;
    }
    check(m->vertex_pointers[0] != NULL && m->vertex_pointers[0][2].x == 30 && m->vertex_pointers[0][2].y == -5 &&
              m->vertex_pointers[0][3].z == 100,
          "hob_vertices");
    fg = m->facegroup_pointer;
    check(fg != NULL && fg->face_count == 2 && fg->next_facegroup == NULL, "hob_facegroup");
    if (fg == NULL) {
        return;
    }
    f1 = fg->face_offset;
    check(f1 != NULL && f1->flags == 4 && f1->stuffed_data == ((8u << 24) | (3u << 18) | 5u), "hob_face1_header");
    check(f1 != NULL && f1->material.as_word == 0x00010000 && f1->material.as_pair.material_index == 1 &&
              f1->material.as_pair.unk0A == 0,
          "hob_face1_material");
    p = (u8 *)f1;
    check(p != NULL && ((u16 *)(p + 12))[1] == 1 && ((u16 *)(p + 12))[2] == 2, "hob_face1_indices");
    check(p != NULL && ((u32 *)(p + 20))[0] == 0x00100020 && ((u32 *)(p + 20))[2] == 0x00500060, "hob_face1_uv");
    f2 = (struct face *)(p + 32);
    check(f2->flags == 0x18 && ((u16 *)((u8 *)f2 + 12))[3] == 3, "hob_face2_indices");
    check(((u8 *)f2)[20] == 0x10 && ((u8 *)f2)[35] == 0x1F, "hob_face2_colours");
    block = ((u32 *)m)[-1];
    check(block >= sizeof(struct meshdef1) + sizeof(struct facegroup) + 68, "hob_block_size");
    check((u8 *)fg > (u8 *)m && (u8 *)f2 + 36 <= (u8 *)m + block, "hob_block_contiguous");
    check(o->offs.hdr.namedEntryTables[1] != 0 && *(void **)o->offs.hdr.namedEntryTables[1] == NULL, "hob_excl");
    p = (u8 *)o->offs.hdr.namedEntryTables[2];
    check(p != NULL && p[0] == 'h' && p[7] == 1 && *(f32 *)(p + 8) == 2.5f, "hob_attach_points");
    p = (u8 *)o->header_end_offset;
    check(p != NULL && *(f32 *)(p + 4) == -1.0f && p[0x1C + 1] == 0xFF, "hob_collision");
    check(o->offs.hdr.namedEntryTables[0] != 0, "hob_table0");
    free(h);
    free(f);
}

TEST(test_bad_offset) {
    u8 *f = build();
    put32(f + NODE_A + 0x10, 0x4000);
    check(rs64_hob_load(f, FILE_SIZE, 0) == NULL, "hob_offset_past_end");
    free(f);
}

TEST(test_unlit_colours_share_normal_offset) {
    u8 *f = build();
    struct Rs64HobFile *h;
    struct meshdef1 *m;
    u8 *p;
    put32(f + FACE2 + 4, (9u << 24) | (3u << 18) | (5u << 12) | (5u << 6));
    h = rs64_hob_load(f, FILE_SIZE, 0);
    check(h != NULL, "hob_shared_loaded");
    if (h == NULL) {
        free(f);
        return;
    }
    m = h->objects[0].meshdef0->inner.meshdef1_pointer;
    p = (u8 *)m->facegroup_pointer->face_offset + 32;
    check(p[20] == 0x10 && p[21] == 0x11 && p[22] == 0x12 && p[23] == 0x13 && p[35] == 0x1F,
          "hob_unlit_colours_keep_byte_order");
    free(h);
    free(f);
}

TEST(test_lit_normals_share_colour_offset) {
    u8 *f = build();
    struct Rs64HobFile *h;
    struct meshdef1 *m;
    u8 *p;
    put32(f + FACE2, 0x58);
    put32(f + FACE2 + 4, (9u << 24) | (3u << 18) | (5u << 12) | (5u << 6));
    h = rs64_hob_load(f, FILE_SIZE, 0);
    check(h != NULL, "hob_lit_shared_loaded");
    if (h == NULL) {
        free(f);
        return;
    }
    m = h->objects[0].meshdef0->inner.meshdef1_pointer;
    p = (u8 *)m->facegroup_pointer->face_offset + 32;
    check(*(u16 *)(p + 20) == 0x1011, "hob_lit_normals_are_halfwords");
    free(h);
    free(f);
}

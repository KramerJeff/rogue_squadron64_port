#include "main/grid_cell_cache.c"

#include <stddef.h>
#include <stdio.h>

#include "rs64_test.h"

void rs64t_grid_mesh_view(size_t *o);
void rs64t_grid_layer_view(size_t *o);
void rs64t_grid_raster_view(size_t *o);
void rs64t_grid_dl_view(size_t *o);
u32 rs64t_unlit_first_word(const u8 *lods);
u32 rs64t_frame_clear_depth_image(u32 depth);
void rs64t_point_light_colour(u32 word, f32 *out);

#define CELL(f) offsetof(struct GridCellNode, f)
#define FACE(f) (CELL(f) - CELL(faceLinks))

TEST(grid_cell_views_line_up) {
    size_t mesh[6], layer[6], raster[4], dl[8];
    rs64t_grid_mesh_view(mesh);
    rs64t_grid_layer_view(layer);
    rs64t_grid_raster_view(raster);
    rs64t_grid_dl_view(dl);
    check(mesh[0] == CELL(unk30), "GridCell lod");
    check(mesh[1] == CELL(heights), "GridCell heights");
    check(mesh[2] == CELL(colors), "GridCell colours");
    check(mesh[3] == CELL(litColors), "GridCell lit colours");
    check(mesh[4] == sizeof(struct GridCellNode), "GridCell size");
    check(mesh[5] == CELL(u.s.flags), "GridCell flags");
    check(layer[0] == CELL(unk30), "water cell lod");
    check(layer[1] == CELL(heights), "water cell heights");
    check(layer[2] == CELL(litColors), "water cell colours");
    check(layer[3] == CELL(u.s.flags), "water cell flags");
    check(layer[4] == CELL(litColors), "LblCell colours");
    check(layer[5] == CELL(u.s.flags), "LblCell flags");
    check(raster[0] == CELL(facePos), "GridFace position");
    check(raster[1] == CELL(unk30), "GridFace lod");
    check(raster[2] == CELL(unk36), "GridFace blend");
    check(raster[3] == CELL(u.s.flags), "GridMesh flags");
    check(dl[0] == FACE(facePos), "UnlitMat position");
    check(dl[1] == FACE(unk30), "UnlitMat lod");
    check(dl[2] == FACE(unk36), "UnlitMat blend");
    check(dl[3] == FACE(unk40), "UnlitMat size");
    check(dl[4] == FACE(heights), "UnlitMat heights");
    check(dl[5] == FACE(colors), "UnlitMat colours");
    check(dl[6] == FACE(materialId), "UnlitMat material");
    check(dl[7] == FACE(unk4E), "UnlitMat flags");
}

TEST(flat_form_needs_the_four_corner_levels) {
    static const u8 flat[5] = {2, 2, 2, 2, 2};
    static const u8 lastDiffers[5] = {2, 2, 2, 3, 2};
    check((rs64t_unlit_first_word(flat) & 0xFF00) == 0x200, "all corners at level 2 use the flat form");
    check((rs64t_unlit_first_word(lastDiffers) & 0xFF) == 2, "a fourth corner at level 3 uses the full form");
}

TEST(point_light_colour_is_the_word_s_top_three_bytes) {
    f32 c[3];
    rs64t_point_light_colour(0x11223344u, c);
    check(c[0] == 0x11 && c[1] == 0x22 && c[2] == 0x33, "point light colour from the word's first three bytes");
}

TEST(depth_image_is_the_depth_buffer_s_own_address) {
    check(rs64t_frame_clear_depth_image(0x11F90000u) == 0x11F90000u,
          "the depth image is the native depth buffer address, with no KSEG0 offset taken off");
}

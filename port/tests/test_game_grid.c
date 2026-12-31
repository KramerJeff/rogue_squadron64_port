#include "main/grid_cell_cache.c"

#include <stddef.h>
#include <stdio.h>

#include "rs64_test.h"

#include "levels.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

static int draw_step;
u8 gCinematicActive;
u32 gMissionFlags;
enum Level gCurrentLevel;

void rs64t_grid_mesh_view(size_t *o);
void rs64t_grid_layer_view(size_t *o);
void rs64t_grid_raster_view(size_t *o);
void rs64t_grid_dl_view(size_t *o);
u32 rs64t_unlit_first_word(const u8 *lods, s8 *heights);
const u32 *rs64t_unlit_words(void);
void rs64_water_set(int mode, int shine);
int rs64_water_tile_heights(const s8 *heights, s16 out[25]);
u32 rs64t_frame_clear_depth_image(u32 depth);
void rs64t_point_light_colour(u32 word, f32 *out);
void rs64t_point_light_run(int msg, f32 x, f32 seconds);
void rs64_lamps_set(int on);
const void *rs64t_swipe_node(void);
int rs64t_draw_swipe(u32 *words, int max);
const void *rs64t_water_heights(int tile, int shore);
u32 rs64t_shore_room(int cells);
int rs64t_shore_land(int x, int z);
void rs64t_build_one_cell(void *cell, int cheat);
void applyWaterTileHeights(void *cell, void *face, s32 level, s32 flags);

#define CELL(f) offsetof(struct GridCellNode, f)
#define FACE(f) (CELL(f) - CELL(faceLinks))

TEST(grid_cell_views_line_up) {
    size_t mesh[6], layer[15], raster[5], dl[8];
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
    check(layer[6] == CELL(col), "LblCell x");
    check(layer[7] == CELL(heights), "LblCell heights");
    check(layer[8] == CELL(colors), "LblCell colours pointer");
    check(layer[9] == CELL(u.normalBlocks[0]), "SelCell first normal block");
    check(layer[10] == CELL(u.normalBlocks[4]), "SelCell last normal block");
    check(layer[11] == CELL(u.s.flags), "SelCell flags");
    check(layer[12] == CELL(col), "SelCell x");
    check(layer[13] == CELL(row), "SelCell z");
    check(layer[14] == CELL(heights), "SelCell heights");
    check(raster[0] == CELL(facePos), "GridFace position");
    check(raster[1] == CELL(unk30), "GridFace lod");
    check(raster[2] == CELL(unk36), "GridFace blend");
    check(raster[3] == CELL(u.s.flags), "GridMesh flags");
    check(raster[4] == CELL(litColors), "GridMesh lit colours");
    check(dl[0] == FACE(facePos), "UnlitMat position");
    check(dl[1] == FACE(unk30), "UnlitMat lod");
    check(dl[2] == FACE(unk36), "UnlitMat blend");
    check(dl[3] == FACE(unk40), "UnlitMat size");
    check(dl[4] == FACE(heights), "UnlitMat heights");
    check(dl[5] == FACE(colors), "UnlitMat colours");
    check(dl[6] == FACE(materialId), "UnlitMat material");
    check(dl[7] == FACE(unk4E), "UnlitMat flags");
}

static struct GridCellNode test_cell(u16 flags) {
    struct GridCellNode cell;

    __builtin_memset(&cell, 0x5A, sizeof(cell));
    cell.u.s.flags = flags;
    cell.unk40 = 5;
    cell.unk42 = 0x80;
    return cell;
}

static void check_only_heights_changed(struct GridCellNode *cell, const struct GridCellNode *before, const char *kind) {
    checkf(cell->unk40 == 5, "%s: the cell keeps its side, got %d", kind, cell->unk40);
    checkf(cell->unk42 == 0x80, "%s: the cell keeps its spacing, got %d", kind, cell->unk42);
    cell->heights = before->heights;
    __builtin_memcpy(cell->u.normalBlocks, before->u.normalBlocks, 5 * sizeof(u16));
    checkf(__builtin_memcmp(cell, before, sizeof(*cell)) == 0, "%s: only the heights and normals change", kind);
}

TEST(a_sea_cell_takes_the_water_heights) {
    const void *water = rs64t_water_heights(3, 0);
    struct GridCellNode before = test_cell(0x40);
    struct GridCellNode cell;

    before.col = 1;
    before.row = 1;
    cell = before;
    applyWaterTileHeights(&cell, NULL, 0, 0);
    check(cell.heights == water, "the cell points at its water tile");
    check_only_heights_changed(&cell, &before, "sea");
}

TEST(a_shore_cell_takes_land_below_the_water_level_and_waves_above) {
    const void *blend = rs64t_water_heights(0, 1);
    struct GridCellNode before = test_cell(0x80);
    struct GridCellNode cell;
    const s8 *h = blend;

    before.col = 0;
    before.row = 0;
    cell = before;
    applyWaterTileHeights(&cell, NULL, 0, 0);
    check(cell.heights == blend, "the cell points at the blended heights");
    check(h[0] == 0 && h[9] == 9, "land under the level stays");
    check(h[10] == 110 && h[24] == 124, "the rest is water");
    check_only_heights_changed(&cell, &before, "shore");
}

int rs64_settings_get(Rs64Setting id) {
    (void)id;
    return draw_step;
}

TEST(shore_cells_have_room_for_every_drawn_cell) {
    checkf(rs64t_shore_room(40) == 40 * 25, "a map with one shore tile and 40 drawn cells gets %u bytes", rs64t_shore_room(40));
}

TEST(a_shore_cell_past_the_map_takes_the_edge_tile) {
    draw_step = RS64_DIST_MAX;
    rs64_mission_cells(2048);
    rs64_draw_ratio(20.0f);
    check(rs64t_shore_land(4, 1) == 10, "a cell on the map reads its own tile");
    checkf(rs64t_shore_land(8, 1) == 11, "east: tile %d", rs64t_shore_land(8, 1));
    checkf(rs64t_shore_land(-3, 1) == 6, "west: tile %d", rs64t_shore_land(-3, 1));
    checkf(rs64t_shore_land(2, -1) == 2, "north: tile %d", rs64t_shore_land(2, -1));
    checkf(rs64t_shore_land(2, 4) == 14, "south: tile %d", rs64t_shore_land(2, 4));
    draw_step = RS64_DIST_N64;
    rs64_draw_ratio(20.0f);
    check(rs64t_shore_land(8, 1) == 14 && rs64t_shore_land(2, -1) == -4, "at n64 the N64's tile stays");
}

static void check_debug_colours(u16 flags, const u8 *want) {
    static struct hmp_related_linked_list link;
    struct GridCellNode before = test_cell(flags);
    struct GridCellNode cell;
    int i;

    link.next = 0xFFFF;
    gDoublyLinkedNodePool12 = &link;
    before.linkNode = 0;
    cell = before;
    rs64t_build_one_cell(&cell, 1);
    check(cell.heights == before.heights, "the debug view keeps the heights");
    check(cell.materialId == before.materialId, "and the material");
    for (i = 0; i < 4; i++) {
        static const int corners[4] = {0, 4, 20, 24};
        const u8 *lit = (const u8 *)&cell.litColors[corners[i]];

        checkf(__builtin_memcmp(lit, want + 3 * i, 3) == 0, "flags %d corner %d: got %02x %02x %02x", flags, i, lit[0], lit[1], lit[2]);
    }
}

TEST(debug_view_colours_the_corners_of_flat_cells) {
    static const u8 flat[12] = {255, 255, 255, 0, 0, 0, 255, 255, 0, 255, 0, 255};
    static const u8 half[12] = {0x5A, 0, 0, 0, 0x5A, 0, 0, 0x5A, 0, 0x5A, 0, 0};

    check_debug_colours(4, flat);
    check_debug_colours(8, half);
}

static void check_flat_heights(const s8 *heights, const s16 *want, const char *kind) {
    static const u8 flat[5] = {2, 2, 2, 2, 2};
    const u32 *w = rs64t_unlit_words();

    rs64t_unlit_first_word(flat, (s8 *)heights);
    checkf((s16)(w[1] >> 16) == want[0] && (s16)w[1] == want[4] && (s16)(w[2] >> 16) == want[20] && (s16)w[2] == want[24],
           "%s: %08x %08x, want %d %d %d %d", kind, w[1], w[2], want[0], want[4], want[20], want[24]);
}

TEST(far_tiles_carry_the_near_tiles_heights) {
    static s8 land[25];
    struct GridCellNode cell = test_cell(0x80);
    s16 want[25];
    s16 smooth[25];
    int i;

    for (i = 0; i < 25; i++) {
        land[i] = i - 12;
        want[i] = land[i] * 16;
    }
    rs64_water_set(RS64_WATER_N64, 0);
    check_flat_heights(land, want, "land");
    for (i = 0; i < 25; i++) {
        want[i] = (100 + i) * 16;
    }
    check_flat_heights(rs64t_water_heights(3, 0), want, "the sea at n64");
    rs64_water_set(RS64_WATER_SMOOTH, 0);
    check(rs64_water_tile_heights(rs64t_water_heights(3, 0), smooth) == 1, "the sea is smooth");
    check(smooth[24] != want[24], "and no longer whole");
    check_flat_heights(rs64t_water_heights(3, 0), smooth, "the smooth sea");
    cell.col = 0;
    cell.row = 0;
    rs64t_water_heights(0, 1);
    applyWaterTileHeights(&cell, NULL, 0, 0);
    check(rs64_water_tile_heights(cell.heights, smooth) == 1, "the shore is smooth");
    check(smooth[9] == 9 * 16 && smooth[10] < 17 * 16, "land under the level stays and the waves are the port's");
    check_flat_heights(cell.heights, smooth, "the smooth shore");
    rs64_water_set(RS64_WATER_N64, 0);
    rs64t_water_heights(0, 0);
}

TEST(flat_form_needs_the_four_corner_levels) {
    static s8 land[25];
    static const u8 flat[5] = {2, 2, 2, 2, 2};
    static const u8 lastDiffers[5] = {2, 2, 2, 3, 2};
    check((rs64t_unlit_first_word(flat, land) & 0xFF00) == 0x200, "all corners at level 2 use the flat form");
    check((rs64t_unlit_first_word(lastDiffers, land) & 0xFF) == 2, "a fourth corner at level 3 uses the full form");
}

TEST(point_light_colour_is_the_word_s_top_three_bytes) {
    f32 c[3];
    rs64t_point_light_colour(0x11223344u, c);
    check(c[0] == 0x11 && c[1] == 0x22 && c[2] == 0x33, "point light colour from the word's first three bytes");
}

TEST(a_moving_light_of_the_ground_is_a_lamp_until_it_goes_out) {
    static float camera[4][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}};
    u32 words[RS64_LAMPS * RS64_LAMP_WORDS];
    float place[4];

    rs64_lamps_set(1);
    rs64t_point_light_run(0x1000, 3.0f, 0);
    rs64t_point_light_run(3, 0, 0.1f);
    check(rs64_lamp_words(1, camera, words) == 1, "one lamp");
    memcpy(place, words, sizeof(place));
    check(place[0] == 3.0f && place[3] == 6.0f, "where the light is and as wide");
    rs64t_point_light_run(2, 0, 0);
    check(rs64_lamp_words(1, camera, words) == 0, "it goes out with the light");
    rs64_lamps_set(0);
}

TEST(depth_image_is_the_depth_buffer_s_own_address) {
    check(rs64t_frame_clear_depth_image(0x11F90000u) == 0x11F90000u,
          "the depth image is the native depth buffer address, with no KSEG0 offset taken off");
}

#define SWIPE_WORDS 64

static int swipe_words(u32 *words, float aspect, int stretched) {
    int n;

    rs64_widescreen_set_current(aspect);
    rs64_widescreen_stretch_set(rs64t_swipe_node(), stretched);
    n = rs64t_draw_swipe(words, SWIPE_WORDS);
    rs64_widescreen_stretch_set(rs64t_swipe_node(), 0);
    rs64_widescreen_set_current(4.0f / 3.0f);
    return n;
}

static int find_word(const u32 *words, int n, u32 w0, int from) {
    int i;

    for (i = from; i < n; i += 2) {
        if (words[i] == w0) {
            return i;
        }
    }
    return -1;
}

static int find_rect(const u32 *words, int n) {
    int i;

    for (i = 0; i < n; i += 2) {
        if (words[i] >> 24 == 0xE4) {
            return i;
        }
    }
    return -1;
}

TEST(stretched_grid_is_marked_when_wide) {
    u32 words[SWIPE_WORDS];
    int n = swipe_words(words, 16.0f / 9.0f, 1);
    int on = find_word(words, n, RS64_WIDE_MARK_STRETCH, 0);
    int rect = find_rect(words, n);
    int off = on < 0 ? -1 : find_word(words, n, RS64_WIDE_MARK_STRETCH, on + 2);

    check(on >= 0 && words[on + 1] == 1, "the stretch word is on before the grid");
    check(off >= 0 && words[off + 1] == 0, "and off after it");
    check(on < rect && rect < off, "the rectangle is between them");
    check(rect >= 0 && ((words[rect + 1] >> 12) & 0xFFF) == 160 * 4, "the rectangle keeps its N64 x");
}

TEST(stretched_grid_is_unchanged_when_off) {
    u32 plain[SWIPE_WORDS];
    u32 stretched[SWIPE_WORDS];
    int n = swipe_words(plain, 4.0f / 3.0f, 0);

    check(n > 0 && find_rect(plain, n) >= 0, "the grid draws a rectangle");
    check(swipe_words(stretched, 4.0f / 3.0f, 1) == n, "off: as many commands");
    check(__builtin_memcmp(plain, stretched, n * sizeof(u32)) == 0, "off: the same commands");
    check(swipe_words(stretched, 16.0f / 9.0f, 0) == n && __builtin_memcmp(plain, stretched, n * sizeof(u32)) == 0,
          "wide: a grid that is not registered has the same commands");
}

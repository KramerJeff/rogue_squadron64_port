#include "mission_overlay/hud_and_pause_menu.c"

#include <pthread.h>
#include <stdio.h>
void free(void *ptr);
int access(const char *path, int mode);

#include "main/display_list_builder.h"
#include "main/texture_loader.h"

#include "../src/bottom/art.h"
#include "../src/gfx/gfx.h"
#include "../src/bottom/layout.h"
#include "../src/os/os_internal.h"

#define OBJECTIVE_COLUMN_W 312
#define OBJECTIVE_TEXT_W (OBJECTIVE_COLUMN_W - 28 - 16)

struct gMaterialSlots *gMaterialSlots;
struct TextureDataSlot *gTextureDataSlots;
u16 **gTextureTluts;
u16 gTextureSlotCount;
u16 gTextureTlutSlotCount;
struct FrameRenderState gFrameRenderState;

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#define RS64_FIXTURES_NO_LIBC
#include "fixtures.h"

static u32 px(u8 r, u8 g, u8 b, u8 a) {
    u8 bytes[4];
    u32 v;
    bytes[0] = r;
    bytes[1] = g;
    bytes[2] = b;
    bytes[3] = a;
    __builtin_memcpy(&v, bytes, 4);
    return v;
}

static struct gMaterialSlots materials[8];
static struct TextureDataSlot slots[4];
static u8 tlut_bytes[16 * 2];
static u16 *tluts[1];

static void setup_tables(void) {
    __builtin_memset(materials, 0, sizeof(materials));
    __builtin_memset(slots, 0, sizeof(slots));
    gMaterialSlots = materials;
    gTextureDataSlots = slots;
    gTextureSlotCount = 4;
    tluts[0] = (u16 *)tlut_bytes;
    gTextureTluts = tluts;
    gTextureTlutSlotCount = 1;
    gFrameRenderState.nMats = 8;
    rs64_bottom_art_reset();
}

static void set_texture(u16 material, u16 slot, u16 format, u16 w, u16 h, u8 *data, u16 tlut) {
    materials[material].material_type = 1;
    materials[material].textureSlot = slot;
    slots[slot].format = format;
    slots[slot].levels = 1;
    slots[slot].width = w;
    slots[slot].height = h;
    slots[slot].texture_data = data;
    slots[slot].tlutSlot = tlut;
    __builtin_strcpy(slots[slot].texture_name, "test");
}

static u32 *image(u16 id, u16 *w, u16 *h) {
    rs64_bottom_art_prepare_on_game_thread(&id, 1);
    return rs64_bottom_game_image_copy(id, w, h);
}

TEST(decodes_ci4_with_palette) {
    static u8 data[8 * 2];
    u32 *rgba;
    u32 *again;
    u16 w;
    u16 h;
    u16 ids[2] = {4, 0xFFFF};

    setup_tables();
    put16(tlut_bytes + 0 * 2, 0x0000);
    put16(tlut_bytes + 1 * 2, 0xF801);
    put16(tlut_bytes + 2 * 2, 0x07C1);
    put16(tlut_bytes + 3 * 2, 0x003F);
    put16(tlut_bytes + 4 * 2, 0xFFFF);
    put16(tlut_bytes + 5 * 2, 0x0001);
    put16(tlut_bytes + 6 * 2, 0xF800);
    put16(tlut_bytes + 7 * 2, 0x7BDF);
    __builtin_memset(data, 0, sizeof(data));
    data[0] = 0x12;
    data[1] = 0x30;
    data[8 + (0x0 ^ 4)] = 0x45;
    data[8 + (0x1 ^ 4)] = 0x67;
    set_texture(3, 1, 1, 4, 2, data, 0);

    check(rs64_bottom_game_image_copy(3, &w, &h) == NULL, "nothing before the game thread prepares");
    rgba = image(3, &w, &h);
    check(rgba != NULL && w == 4 && h == 2, "ci4 decodes at 4x2");
    if (rgba == NULL || w != 4 || h != 2) {
        free(rgba);
        return;
    }
    check(rgba[0] == px(255, 0, 0, 255), "ci4 texel 0 red");
    check(rgba[1] == px(0, 255, 0, 255), "ci4 texel 1 green");
    check(rgba[2] == px(0, 0, 255, 255), "ci4 texel 2 blue");
    check(rgba[3] == px(0, 0, 0, 0), "ci4 texel 3 clear");
    check(rgba[4] == px(255, 255, 255, 255), "ci4 odd row texel 0 white");
    check(rgba[5] == px(0, 0, 0, 255), "ci4 odd row texel 1 black");
    check(rgba[6] == px(255, 0, 0, 0), "ci4 odd row texel 2 clear red");
    check(rgba[7] == px(123, 123, 123, 255), "ci4 odd row texel 3 grey");
    again = rs64_bottom_game_image_copy(3, &w, &h);
    check(again != NULL && again != rgba && __builtin_memcmp(again, rgba, 8 * 4) == 0, "each lookup is its own copy");
    free(again);
    free(rgba);
    rs64_bottom_art_prepare_on_game_thread(ids, 2);
    check(rs64_bottom_game_image_copy(4, &w, &h) == NULL, "unloaded material has no image");
    check(rs64_bottom_game_image_copy(0xFFFF, &w, &h) == NULL, "no-texture id has no image");
}

static const char *name_now;
static u8 *name_at;
static Rs64GfxPicturePart part_now;

int rs64_gfx_texture_addr_key(u32 addr, char *key, size_t size, Rs64GfxPicturePart *part) {
    if (name_now == NULL || addr != (u32)(uintptr_t)name_at) {
        return 0;
    }
    snprintf(key, size, "%s", name_now);
    *part = part_now;
    return 1;
}

TEST(pictures_keep_their_pack_names) {
    static u8 data[8 * 2];
    Rs64BottomPackPart pack;
    u16 id = 2;
    u32 version;

    setup_tables();
    set_texture(2, 0, 5, 4, 2, data, 0xFFFF);
    rs64_bottom_art_prepare_on_game_thread(&id, 1);
    check(!rs64_bottom_game_image_pack(2, &pack), "a picture with no name has no pack picture");
    version = rs64_bottom_art_version();
    name_now = "data/ov/ov_xwing/00_ov_xwing";
    name_at = data;
    rs64_bottom_art_prepare_on_game_thread(&id, 1);
    check(rs64_bottom_art_version() != version, "a new name is a new picture");
    check(rs64_bottom_game_image_pack(2, &pack) && __builtin_strcmp(pack.key, name_now) == 0 && pack.y == 0 &&
              pack.sheet_height == 0, "a whole picture");
    part_now = (Rs64GfxPicturePart){0, 14, 4, 20, 1};
    rs64_bottom_art_prepare_on_game_thread(&id, 1);
    check(rs64_bottom_game_image_pack(2, &pack) && pack.y == 14 && pack.sheet_height == 20, "a part of a strip");
    check(!rs64_bottom_game_image_pack(3, &pack), "a picture that is not there has none");
    name_now = NULL;
}

TEST(decodes_ia8_and_rgba16) {
    static u8 ia8[8 * 2];
    static u8 rgba16[8 * 2];
    u32 *rgba;
    u16 w;
    u16 h;

    setup_tables();
    __builtin_memset(ia8, 0, sizeof(ia8));
    ia8[0] = 0xF0;
    ia8[1] = 0x0F;
    ia8[2] = 0x88;
    ia8[8 + (0x0 ^ 4)] = 0xFF;
    ia8[8 + (0x1 ^ 4)] = 0x00;
    ia8[8 + (0x2 ^ 4)] = 0x5A;
    set_texture(1, 0, 0x8005, 3, 2, ia8, 0xFFFF);
    rgba = image(1, &w, &h);
    if (rgba != NULL && w == 3 && h == 2) {
        check(rgba[0] == px(255, 255, 255, 0), "ia8 white clear");
        check(rgba[1] == px(0, 0, 0, 255), "ia8 black opaque");
        check(rgba[2] == px(136, 136, 136, 136), "ia8 half");
        check(rgba[3] == px(255, 255, 255, 255), "ia8 odd row white");
        check(rgba[4] == px(0, 0, 0, 0), "ia8 odd row clear");
        check(rgba[5] == px(85, 85, 85, 170), "ia8 odd row mix");
    } else {
        check(0, "ia8 decodes at 3x2");
    }
    free(rgba);

    __builtin_memset(rgba16, 0, sizeof(rgba16));
    put16(rgba16 + 0, 0xF801);
    put16(rgba16 + 2, 0x07C1);
    put16(rgba16 + 8 + (0x0 ^ 4), 0x003F);
    put16(rgba16 + 8 + (0x2 ^ 4), 0xFFFE);
    set_texture(2, 1, 3, 2, 2, rgba16, 0xFFFF);
    rgba = image(2, &w, &h);
    if (rgba != NULL && w == 2 && h == 2) {
        check(rgba[0] == px(255, 0, 0, 255), "rgba16 red");
        check(rgba[1] == px(0, 255, 0, 255), "rgba16 green");
        check(rgba[2] == px(0, 0, 255, 255), "rgba16 odd row blue");
        check(rgba[3] == px(255, 255, 255, 0), "rgba16 odd row clear white");
    } else {
        check(0, "rgba16 decodes at 2x2");
    }
    free(rgba);
}

static u8 flip_data[8 * 16];

static void fill_flip(u8 index) {
    __builtin_memset(flip_data, (u8)((index << 4) | index), sizeof(flip_data));
}

static void setup_flip(void) {
    setup_tables();
    put16(tlut_bytes + 1 * 2, 0xF801);
    put16(tlut_bytes + 2 * 2, 0x07C1);
    fill_flip(1);
    set_texture(5, 2, 1, 16, 16, flip_data, 0);
}

static int uniform(const u32 *rgba, u32 n, u32 colour) {
    u32 i;
    for (i = 0; i < n; i++) {
        if (rgba[i] != colour) {
            return 0;
        }
    }
    return 1;
}

TEST(redecodes_after_content_change) {
    u32 *rgba;
    u16 w;
    u16 h;

    setup_flip();
    rgba = image(5, &w, &h);
    check(rgba != NULL && w == 16 && h == 16 && uniform(rgba, 256, px(255, 0, 0, 255)), "first content red");
    free(rgba);
    fill_flip(2);
    rgba = image(5, &w, &h);
    check(rgba != NULL && uniform(rgba, 256, px(0, 255, 0, 255)), "new texels decoded again");
    free(rgba);
    put16(tlut_bytes + 2 * 2, 0x003F);
    rgba = image(5, &w, &h);
    check(rgba != NULL && uniform(rgba, 256, px(0, 0, 255, 255)), "new palette decoded again");
    free(rgba);
    materials[5].material_type = 0;
    rgba = image(5, &w, &h);
    check(rgba == NULL, "a released material drops its image");
    free(rgba);
}

TEST(version_moves_only_when_art_changes) {
    u32 *rgba;
    u32 v;
    u16 w;
    u16 h;
    u16 none = 0xFFFF;

    setup_flip();
    v = rs64_bottom_art_version();
    rgba = image(5, &w, &h);
    free(rgba);
    check(rs64_bottom_art_version() != v, "a first decode moves the version");
    v = rs64_bottom_art_version();
    rgba = image(5, &w, &h);
    free(rgba);
    rs64_bottom_art_prepare_on_game_thread(&none, 1);
    check(rs64_bottom_art_version() == v, "the same texels leave the version alone");
    fill_flip(2);
    rgba = image(5, &w, &h);
    free(rgba);
    check(rs64_bottom_art_version() != v, "new texels move the version");
    v = rs64_bottom_art_version();
    materials[5].material_type = 0;
    rgba = image(5, &w, &h);
    free(rgba);
    check(rs64_bottom_art_version() != v, "a dropped image moves the version");
    v = rs64_bottom_art_version();
    rgba = image(5, &w, &h);
    free(rgba);
    check(rs64_bottom_art_version() == v, "dropping it again leaves the version alone");
    rs64_bottom_art_reset();
    check(rs64_bottom_art_version() != v, "a reset moves the version");
}

static int flip_done;
static int flip_bad;
static int flip_reads;

static void *flip_reader(void *arg) {
    (void)arg;
    while (!__atomic_load_n(&flip_done, __ATOMIC_ACQUIRE)) {
        u16 w;
        u16 h;
        u32 *rgba = rs64_bottom_game_image_copy(5, &w, &h);
        if (rgba != NULL) {
            if (w != 16 || h != 16 ||
                (!uniform(rgba, 256, px(255, 0, 0, 255)) && !uniform(rgba, 256, px(0, 255, 0, 255)))) {
                flip_bad++;
            }
            flip_reads++;
            free(rgba);
        }
    }
    return NULL;
}

TEST(lookups_race_safely_with_prepare) {
    pthread_t reader;
    u16 id = 5;
    int round;

    setup_flip();
    rs64_bottom_art_prepare_on_game_thread(&id, 1);
    __atomic_store_n(&flip_done, 0, __ATOMIC_RELEASE);
    flip_bad = 0;
    flip_reads = 0;
    pthread_create(&reader, NULL, flip_reader, NULL);
    for (round = 0; round < 20000; round++) {
        fill_flip((u8)(1 + (round & 1)));
        rs64_bottom_art_prepare_on_game_thread(&id, 1);
        if ((round & 255) == 0) {
            rs64_bottom_art_reset();
        }
    }
    __atomic_store_n(&flip_done, 1, __ATOMIC_RELEASE);
    pthread_join(reader, NULL);
    check(flip_bad == 0, "every lookup during re-decodes is one whole image");
    check(flip_reads > 0, "the reader saw images");
}

static int lines_fit(int font, const char *s, int scale, int max_width, int max_lines, const char *what) {
    int starts[16];
    char line[128];
    char letters_in[128];
    char letters_out[128];
    int n;
    int i;
    int k;
    int ok = 1;
    const char *p;

    n = rs64_bottom_wrap(font, s, scale, max_width, starts, 16);
    if (n < 1 || n > max_lines || n > 16) {
        fprintf(stderr, "FAIL %s: '%s' wraps to %d lines (at most %d)\n", what, s, n, max_lines);
        failures++;
        return n;
    }
    k = 0;
    for (p = s; *p; p++) {
        if (*p != ' ') {
            letters_in[k++] = *p;
        }
    }
    letters_in[k] = '\0';
    k = 0;
    for (i = 0; i < n; i++) {
        int end = i + 1 < n ? starts[i + 1] : (int)__builtin_strlen(s);
        int len = end - starts[i];
        int j;
        int w;
        __builtin_memcpy(line, s + starts[i], (size_t)len);
        line[len] = '\0';
        w = rs64_bottom_text_width(font, line, scale);
        if (w > max_width || w <= 0) {
            fprintf(stderr, "FAIL %s: line '%s' is %d px wide (at most %d)\n", what, line, w, max_width);
            failures++;
            ok = 0;
        }
        for (j = 0; j < len; j++) {
            if (line[j] != ' ') {
                letters_out[k++] = line[j];
            }
        }
    }
    letters_out[k] = '\0';
    checkf(__builtin_strcmp(letters_in, letters_out) == 0,
           "%s: lines lose letters: '%s' vs '%s'", what, letters_in, letters_out);
    return ok ? n : -1;
}

TEST(wrap_keeps_lines_inside_the_column) {
    static const char text[] = "ESCORT THE REBEL CONVOY ACROSS THE DUNE SEA TO THE SAFE ZONE";
    static const char word[] = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
    int n;

    check(__builtin_strlen(text) == 60 && __builtin_strlen(word) == 60, "test strings are 60 characters");
    check(rs64_bottom_text_width(RS64_OBJECTIVE_FONT, text, RS64_OBJECTIVE_SCALE) > OBJECTIVE_COLUMN_W,
          "the test string is wider than the column");
    check(rs64_bottom_text_width(RS64_OBJECTIVE_FONT, "A", 1) == 5, "subtitle A is 5 wide");
    check(rs64_bottom_text_width(RS64_OBJECTIVE_FONT, "AB", 1) == 11, "subtitle AB keeps the 1 px spacing");
    check(rs64_bottom_text_width(RS64_OBJECTIVE_FONT, "A A", 3) == 3 * 16, "subtitle space advance and scale");
    check(rs64_bottom_text_width(RS64_HEADING_FONT, "A", 1) == 17, "italic35 A is 17 wide");
    check(rs64_bottom_line_height(RS64_OBJECTIVE_FONT, 2) == 20, "subtitle line height at scale 2");
    n = lines_fit(RS64_OBJECTIVE_FONT, text, RS64_OBJECTIVE_SCALE, OBJECTIVE_COLUMN_W, 8, "60 characters");
    check(n >= 2, "the 60 characters take more than one line");
    n = lines_fit(RS64_OBJECTIVE_FONT, word, RS64_OBJECTIVE_SCALE, OBJECTIVE_COLUMN_W, 8, "one 60 character word");
    check(n >= 2, "a word wider than the column breaks");
}

static void glyph_present(int font, unsigned char c, int w, int h, const char *what) {
    Rs64BottomImage img;
    int advance = 0;
    int opaque = 0;
    int i;

    if (rs64_bottom_glyph(font, c, &img, &advance) != 1 || img.rgba == NULL) {
        fprintf(stderr, "FAIL %s: no glyph\n", what);
        failures++;
        return;
    }
    checkf(img.width == w && img.height == h, "%s: glyph is %ux%u, expected %dx%d", what, img.width, img.height, w, h);
    for (i = 0; i < img.width * img.height; i++) {
        opaque += (img.rgba[i] >> 24) == 0xFF && (img.rgba[i] & 0xFF) > 0x80;
    }
    check(opaque > 4, what);
    check(advance > 0, what);
}

static int width_of(const char *s) {
    return rs64_bottom_text_width(RS64_NUMBER_FONT, s, RS64_NUMBER_SCALE);
}

TEST(medal_page_texts_fit_their_columns) {
    static const char *const names[6] = {"TIME", "ACCURACY", "KILLS", "SAVED", "BONUS", "PLACE"};
    static const char *const targets[6] = {"15:00", "100%", "255", "1ST", "2ND", "3RD"};
    static const char *const live[4] = {"99:59", "100%", "65535", "NOW"};
    int i;

    for (i = 0; i < 6; i++) {
        checkf(width_of(names[i]) <= RS64_LAYOUT_MEDAL_NOW_RIGHT - 170 - RS64_LAYOUT_MEDAL_LEFT, "%s is %d wide", names[i],
               width_of(names[i]));
        checkf(width_of(targets[i]) <= RS64_LAYOUT_MEDAL_NUMBER_RIGHT - 12, "%s is %d wide", targets[i], width_of(targets[i]));
    }
    for (i = 0; i < 4; i++) {
        checkf(width_of(live[i]) <= 160, "%s is %d wide", live[i], width_of(live[i]));
    }
    check(width_of("15:00") > 100, "the number font has widths");
    check(width_of("YOUR PLACE DECIDES") <= RS64_LAYOUT_MEDAL_RIGHT - RS64_LAYOUT_MEDAL_LEFT, "the race's note fits");
}

static int longest_objective_fits_three_lines(const char *rom) {
    char err[256] = "";
    u8 *txt = NULL;
    u32 size = 0;
    u8 *block;
    u32 count;
    u32 lo0;
    u32 lo1;
    u32 i;
    u32 key = 0xF5;
    int level;
    int slot;
    int tested = 0;
    int worst = 0;
    Rs64BottomImage img;
    int advance;

    if (access(rom, 4) != 0) {
        printf("SKIP: no ROM at %s\n", rom);
        return 77;
    }
    check(rs64_bottom_glyph(RS64_FONT_ITALIC35, 'A', &img, &advance) == 0, "no glyphs before the ROM is loaded");
    if (rs64_rom_load(rom, err, sizeof(err)) != 0) {
        fprintf(stderr, "FAIL rom: %s\n", err);
        return 1;
    }
    check(rs64_bottom_glyph(RS64_FONT_ITALIC35, 'A', &img, &advance) == 0, "no glyphs before the game thread loads the fonts");
    rs64_bottom_art_load_fonts_on_game_thread();
    glyph_present(RS64_FONT_ITALIC35, 'A', 20, 33, "italic35 A from the ROM");
    if (rs64_bottom_glyph(RS64_FONT_ITALIC35, 'A', &img, &advance) == 1 && img.width == 20) {
        check(img.rgba[20 + 10] == px(136, 136, 136, 255), "italic35 A row 1 starts at x 10");
        check(img.rgba[20 + 9] == px(0, 0, 0, 0), "italic35 A row 1 is clear before x 10");
        check(img.rgba[28 * 20 + 0] == px(238, 238, 238, 255), "italic35 A row 28 starts at x 0");
        check(advance == 15, "italic35 A advance");
    }
    glyph_present(RS64_FONT_HATTEN, '%', 6, 15, "hatten13 % from the ROM");
    glyph_present(RS64_FONT_HATTEN, ':', 2, 15, "hatten13 : from the ROM");
    glyph_present(RS64_FONT_SUBTITLE, 'A', 6, 10, "subtitle A from the ROM");
    glyph_present(RS64_FONT_SUBTITLE, 'o', 6, 10, "subtitle o maps to O");
    check(rs64_bottom_glyph(RS64_FONT_SUBTITLE, ' ', &img, &advance) == 0 && advance == 5, "space has no glyph");

    if (!rs64_bottom_rom_asset("game_TXT", &txt, &size) || size < 0x1C) {
        fprintf(stderr, "FAIL rom: game_TXT not found\n");
        return 1;
    }
    count = be16(txt + 2);
    lo0 = be32(txt + 4);
    lo1 = be32(txt + 8);
    block = txt + lo0;
    for (i = count * 2; i < lo1 - lo0; i++) {
        u32 c = block[i] ^ key;
        key ^= c;
        block[i] = (u8)c;
    }
    for (level = 0; level < 0x14; level++) {
        for (slot = 0; slot < 4; slot++) {
            u8 id = missionObjectiveTextIds[level][slot];
            const char *text;
            int n;
            if (id == 0) {
                continue;
            }
            text = (const char *)block + be16(block + id * 2);
            n = lines_fit(RS64_OBJECTIVE_FONT, text, RS64_OBJECTIVE_SCALE, OBJECTIVE_TEXT_W, 3, "objective");
            if (n > worst) {
                worst = n;
            }
            tested++;
        }
    }
    check(tested == 49, "every objective text was tested");
    printf("%d objective texts, at most %d lines at %d px\n", tested, worst, OBJECTIVE_TEXT_W);
    free(txt);
    return failures != 0;
}

int main(int argc, char **argv) {
    if (argc >= 3 && __builtin_strcmp(argv[1], "rom") == 0) {
        int result = longest_objective_fits_three_lines(argv[2]);

        if (result != 77) {
            rs64_test_report("longest_objective_fits_three_lines", rs64_checks, failures);
        }
        return result;
    }
    return rs64_test_run();
}

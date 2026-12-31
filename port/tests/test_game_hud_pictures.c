#include "main/asset_subchunk_loading.c"

#include <stdio.h>

void *calloc(size_t count, size_t size);
void free(void *p);

#include "rs64_test.h"

#define MAX_NAMED 12

static struct {
    char asset[32];
    char texture[17];
    unsigned index, frame;
    unsigned short width, frame_height, sheet_height;
} pending, named[MAX_NAMED];
static int named_count;
static u32 file_words[256];
static u32 file_size;

s32 gDataManifestSlot;
OSId gMainLoopWorkerId;

RS64_ZERO_STUB(findAssetAcrossSegments);
RS64_ZERO_STUB(setupAssetDma);
RS64_ZERO_STUB(teardownAssetDma);

void rs64_gfx_set_pending_hud_key(const char *asset, unsigned int index, const char *texture) {
    __builtin_memset(&pending, 0, sizeof(pending));
    snprintf(pending.asset, sizeof(pending.asset), "%s", asset);
    snprintf(pending.texture, sizeof(pending.texture), "%s", texture);
    pending.index = index;
}

void rs64_gfx_set_pending_hud_frame(const char *asset, const char *texture, unsigned int frame, unsigned short width,
                                    unsigned short frame_height, unsigned short sheet_height) {
    rs64_gfx_set_pending_hud_key(asset, 0, texture);
    pending.frame = frame;
    pending.width = width;
    pending.frame_height = frame_height;
    pending.sheet_height = sheet_height;
}

void rs64_gfx_set_pending_asset_key(const char *key) {
    if (key == NULL) {
        __builtin_memset(&pending, 0, sizeof(pending));
    }
}

u16 registerHmtTextureInTable(struct material_entry *mat, struct texture_entry *tex, u8 init) {
    if (named_count < MAX_NAMED) {
        named[named_count] = pending;
    }
    return (u16)(100 + named_count++);
}

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size < sizeof(file_words) ? sizeof(file_words) : size);
}

void rs_free(void *p) {
    if (p != (void *)file_words) {
        free(p);
    }
}

s32 get_asset_size_extra(s32 slot, char *name) {
    return (s32)file_size;
}

s32 get_asset_size_simple(s32 slot, char *name) {
    return (s32)file_size;
}

void *load_asset(char *name) {
    return file_words;
}

void *rs64_image_single_replace(void *file) {
    if (file != (void *)file_words) {
        free(file);
    }
    return file_words;
}

void *rs64_image_file_replace(void *file, unsigned int size, unsigned int *native_size) {
    if (file != (void *)file_words) {
        free(file);
    }
    *native_size = file_size;
    return file_words;
}

char *rs_strcpy(char *to, char *from) {
    return __builtin_strcpy(to, from);
}

char *rs_strncpy(char *to, char *from, s32 n) {
    return __builtin_strncpy(to, from, n);
}

static struct full_image_header *picture(void *at, char *name, u16 width, u16 height) {
    struct full_image_header *h = at;

    __builtin_memset(h, 0, sizeof(*h));
    h->image_size = sizeof(*h);
    h->ent.texture_name_offset = name;
    h->ent.width = width;
    h->ent.height = height;
    h->ent.flags_type = 5;
    return h;
}

static void start(void) {
    __builtin_memset(&pending, 0, sizeof(pending));
    __builtin_memset(named, 0, sizeof(named));
    __builtin_memset(file_words, 0, sizeof(file_words));
    named_count = 0;
}

TEST(one_picture_is_named_before_it_loads) {
    char name[17] = "ov_xwing_512";

    start();
    picture(file_words, name, 52, 64);
    check(loadAndRelocateAsset("ov/1v_xwing", NULL, 0) == 100, "the texture id comes back");
    check(named_count == 1 && __builtin_strcmp(named[0].asset, "ov/1v_xwing") == 0, "named after its file");
    check(__builtin_strcmp(named[0].texture, "ov_xwing_512") == 0 && named[0].index == 0, "and its own texture name");
    check(pending.asset[0] == '\0', "the name does not stay for the next texture");
}

TEST(a_file_of_pictures_names_each_one) {
    char names[3][17] = {"radar_1_512", "radar_2_512", "radar_3_512"};
    u16 out[4];
    u8 *at = (u8 *)file_words;
    u32 step = (sizeof(struct full_image_header) + 7) & ~3u;
    int i;

    start();
    for (i = 0; i < 3; i++) {
        picture(at + i * step, names[i], 112, 32);
    }
    file_size = 3 * step + 8;
    loadAssetAndIterateSubchunks("ov/1adar", NULL, out, 0, 0);
    check(named_count == 3, "three pictures load");
    for (i = 0; i < 3; i++) {
        checkf(__builtin_strcmp(named[i].asset, "ov/1adar") == 0 && named[i].index == (unsigned)i &&
                   __builtin_strcmp(named[i].texture, names[i]) == 0,
               "picture %d is named %s %u %s", i, named[i].asset, named[i].index, named[i].texture);
    }
    check(pending.asset[0] == '\0', "no name is left over");
}

TEST(a_strip_names_the_part_each_frame_shows) {
    char name[17] = "ov_font_512";
    u16 out[10];
    int i;

    start();
    picture(file_words, name, 10, 200);
    file_size = sizeof(struct full_image_header);
    loadSpriteSheetTextureFrames("ov/1v_font", "o_fn", 20, out, 1000, 0);
    check(named_count == 10, "ten digits load");
    for (i = 0; i < 10; i++) {
        checkf(__builtin_strcmp(named[i].texture, "ov_font_512") == 0 && named[i].frame == (unsigned)i,
               "digit %d keeps the strip's name: %s frame %u", i, named[i].texture, named[i].frame);
        check(named[i].width == 10 && named[i].frame_height == 20 && named[i].sheet_height == 200, "and the strip's size");
    }
    check(pending.asset[0] == '\0', "no name is left over");
}

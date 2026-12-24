#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"
#include "../src/gfx/hd_pack.h"
#include "../src/water.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"
#include "fixtures.h"

static volatile long lock_calls;

int pthread_mutex_lock(pthread_mutex_t *m) {
    static int (*real)(pthread_mutex_t *);
    if (real == NULL) {
        real = (int (*)(pthread_mutex_t *))dlsym(RTLD_NEXT, "pthread_mutex_lock");
    }
    lock_calls++;
    return real(m);
}

int pthread_mutex_trylock(pthread_mutex_t *m) {
    static int (*real)(pthread_mutex_t *);
    if (real == NULL) {
        real = (int (*)(pthread_mutex_t *))dlsym(RTLD_NEXT, "pthread_mutex_trylock");
    }
    lock_calls++;
    return real(m);
}

int pthread_rwlock_rdlock(pthread_rwlock_t *l) {
    static int (*real)(pthread_rwlock_t *);
    if (real == NULL) {
        real = (int (*)(pthread_rwlock_t *))dlsym(RTLD_NEXT, "pthread_rwlock_rdlock");
    }
    lock_calls++;
    return real(l);
}

static void wr16(u8 *p, u16 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
}

static void wr32(u8 *p, u32 v) {
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}

static void wr64(u8 *p, u64 v) {
    wr32(p, (u32)v);
    wr32(p + 4, (u32)(v >> 32));
}

typedef struct {
    char name[128];
    u8 *data;
    u32 size;
    u32 lfh_off;
} MemZipEntry;

static int write_zip_stored(const char *path, MemZipEntry *entries, int count) {
    FILE *fp = fopen(path, "wb");
    u8 *cd = malloc((size_t)count * 256);
    u32 cd_pos = 0;
    u32 off = 0;
    int i;
    u8 eocd[22];

    if (fp == NULL || cd == NULL) {
        free(cd);
        if (fp != NULL) {
            fclose(fp);
        }
        return 0;
    }
    for (i = 0; i < count; i++) {
        u8 lfh[30];
        u16 nlen = (u16)strlen(entries[i].name);
        entries[i].lfh_off = off;
        memset(lfh, 0, sizeof(lfh));
        wr32(lfh, 0x04034B50u);
        wr16(lfh + 4, 20);
        wr32(lfh + 18, entries[i].size);
        wr32(lfh + 22, entries[i].size);
        wr16(lfh + 26, nlen);
        fwrite(lfh, 1, 30, fp);
        fwrite(entries[i].name, 1, nlen, fp);
        fwrite(entries[i].data, 1, entries[i].size, fp);
        off += 30u + nlen + entries[i].size;

        memset(cd + cd_pos, 0, 46);
        wr32(cd + cd_pos, 0x02014B50u);
        wr16(cd + cd_pos + 4, 20);
        wr16(cd + cd_pos + 6, 20);
        wr32(cd + cd_pos + 20, entries[i].size);
        wr32(cd + cd_pos + 24, entries[i].size);
        wr16(cd + cd_pos + 28, nlen);
        wr32(cd + cd_pos + 42, entries[i].lfh_off);
        memcpy(cd + cd_pos + 46, entries[i].name, nlen);
        cd_pos += 46u + nlen;
    }
    fwrite(cd, 1, cd_pos, fp);
    memset(eocd, 0, sizeof(eocd));
    wr32(eocd, 0x06054B50u);
    wr16(eocd + 8, (u16)count);
    wr16(eocd + 10, (u16)count);
    wr32(eocd + 12, cd_pos);
    wr32(eocd + 16, off);
    fwrite(eocd, 1, 22, fp);
    free(cd);
    fclose(fp);
    return 1;
}

static u8 *make_test_ktx2_fmt(u32 vk_format, u32 w, u32 h, u32 *out_size) {
    static const u8 magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};
    u32 body_off = 80 + 24 + 4;
    u32 body_len = vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK
                       ? ((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u
                       : w * h * 4u;
    u8 *ktx = calloc(1, body_off + body_len);

    memcpy(ktx, magic, 12);
    wr32(ktx + 12, vk_format);
    wr32(ktx + 16, 1);
    wr32(ktx + 20, w);
    wr32(ktx + 24, h);
    wr32(ktx + 36, 1);
    wr32(ktx + 40, 1);
    wr32(ktx + 48, 80 + 24);
    wr32(ktx + 52, 4);
    wr64(ktx + 80, body_off);
    wr64(ktx + 88, body_len);
    wr64(ktx + 96, body_len);
    wr32(ktx + 80 + 24, 4);
    memset(ktx + body_off, 0xCD, body_len);
    *out_size = body_off + body_len;
    return ktx;
}

static u8 *make_test_ktx2(u32 w, u32 h, u32 *out_size) {
    return make_test_ktx2_fmt(RS64_VK_FORMAT_R8G8B8A8_UNORM, w, h, out_size);
}

typedef struct {
    const char *key;
    int member;
    u32 vk_format;
    u16 gpu_w, gpu_h, n64_w, n64_h;
} IndexRow;

static u64 member_data_off(const MemZipEntry *entries, int member) {
    u64 off = 0;
    int i;
    for (i = 0; i < member; i++) {
        off += 30u + strlen(entries[i].name) + entries[i].size;
    }
    return off + 30u + strlen(entries[member].name);
}

static u8 *make_index(const MemZipEntry *entries, const IndexRow *rows, int count, u32 *out_size) {
    u32 strings = 0;
    u32 size;
    u32 at = 0;
    u8 *b;
    int i;

    for (i = 0; i < count; i++) {
        strings += (u32)strlen(rows[i].key) + 1u;
    }
    size = 16u + (u32)count * 32u + strings;
    b = calloc(1, size);
    memcpy(b, "RS64HDI1", 8);
    wr32(b + 8, (u32)count);
    wr32(b + 12, strings);
    for (i = 0; i < count; i++) {
        u8 *e = b + 16 + i * 32;
        u32 klen = (u32)strlen(rows[i].key);
        wr64(e, member_data_off(entries, rows[i].member));
        wr32(e + 8, entries[rows[i].member].size);
        wr32(e + 12, at);
        wr32(e + 16, klen);
        wr32(e + 20, rows[i].vk_format);
        wr16(e + 24, rows[i].gpu_w);
        wr16(e + 26, rows[i].gpu_h);
        wr16(e + 28, rows[i].n64_w);
        wr16(e + 30, rows[i].n64_h);
        memcpy(b + 16 + count * 32 + at, rows[i].key, klen + 1u);
        at += klen + 1u;
    }
    *out_size = size;
    return b;
}

static void set_index(MemZipEntry *entries, int index_member, const IndexRow *rows, int count) {
    strcpy(entries[index_member].name, "index.bin");
    entries[index_member].data = make_index(entries, rows, count, &entries[index_member].size);
}

TEST(test_ktx2_validation) {
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);
    Rs64Ktx2Info info;
    Rs64Ktx2Level lvl;

    check(rs64_ktx2_parse(ktx, ktx_size, &info), "ktx2_val: valid rgba8 parses");
    check(rs64_ktx2_level(ktx, ktx_size, &info, 0, &lvl) && lvl.length == 16u * 8u * 4u, "ktx2_val: valid level 0");

    wr64(ktx + 88, 32);
    wr64(ktx + 96, 32);
    check(!rs64_ktx2_level(ktx, ktx_size, &info, 0, &lvl), "ktx2_val: rejects short mip byteLength");

    wr32(ktx + 20, 65536u);
    check(!rs64_ktx2_parse(ktx, ktx_size, &info), "ktx2_val: rejects width > 16384");
    free(ktx);
}

TEST(test_arena_tagging_and_tmem_rules) {
    u8 *base = rs64_rdram_base() + 0x440000;
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x480000);
    Gfx *p;
    static Rs64GfxFrame frame;

    rs64_gfx_clear_texture_tags();
    memset(base, 0x77, 0x10000);

    rs64_gfx_tag_texture_addr_sized((u32)(uintptr_t)(base + 0x0000), "tex_a", 42, 42);
    rs64_gfx_tag_texture_addr_sized((u32)(uintptr_t)(base + 0x4000), "tex_b", 32, 32);
    rs64_gfx_tag_texture_addr_sized((u32)(uintptr_t)(base + 0x8000), "tex_c", 16, 16);

    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x0000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    {
        u16 tw = 0, th = 0;
        const char *tag = rs64_gfx_tmem_tag_info(0, &tw, &th);
        check(tag != NULL && strcmp(tag, "tex_a") == 0 && tw == 42 && th == 42,
              "arena_tags: 16KiB-spaced addresses do not collide");
    }

    rs64_gfx_on_texture_arena_free((u32)(uintptr_t)(base + 0x0000), 0x4000u, (u32)(uintptr_t)(base + 0xC000));
    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x0000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    {
        const char *tag = rs64_gfx_tmem_tag(0);
        check(tag != NULL && strcmp(tag, "tex_b") == 0, "arena_tags: compaction shifts surviving tag down");
    }

    rs64_gfx_set_pending_asset_key(NULL);
    rs64_gfx_commit_pending_asset_tag((u32)(uintptr_t)(base + 0x0000), 16, 16);
    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x0000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    check(rs64_gfx_tmem_tag(0) == NULL, "arena_tags: empty pending commit untags reused address");

    rs64_gfx_tag_texture_addr((u32)(uintptr_t)(base + 0x1000), "sub_tex");
    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x1000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0x80, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x2000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 1023, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    check(rs64_gfx_tmem_tag(0x80) == NULL, "tmem_tags: large untagged load invalidates overwritten sub-offset tag");

    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 16, (u32)(uintptr_t)(base + 0x1000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadTile(p++, G_TX_LOADTILE, 4 << 2, 0, 7 << 2, 1 << 2);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    check(rs64_gfx_tmem_tag(0) == NULL, "tmem_tags: load_tile sub-rect does not inherit full-sheet tag");

    rs64_gfx_set_pending_hmt_key("pl_crafts/xwing_HMT", 3, "a b/c");
    rs64_gfx_commit_pending_asset_tag((u32)(uintptr_t)(base + 0x3000), 8, 8);
    p = list + 1;
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, (u32)(uintptr_t)(base + 0x3000));
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    {
        const char *tag = rs64_gfx_tmem_tag(0);
        check(tag != NULL && strcmp(tag, "data/pl_crafts/xwing_HMT/03_a_b_c") == 0,
              "hmt_key: sanitizes unsafe characters");
    }

    rs64_gfx_clear_texture_tags();
}

static const char *tag_after_load(u32 addr, Rs64GfxFrame *frame) {
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x480000);
    Gfx *p = list + 1;

    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, addr);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 7, 0);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, frame);
    return rs64_gfx_tmem_tag(0);
}

TEST(level_tiles_take_their_own_name_in_a_reused_slot) {
    static Rs64GfxFrame frame;
    u32 slot = (u32)(uintptr_t)(rs64_rdram_base() + 0x440000);
    const char *tag;
    u16 w = 0;
    u16 h = 0;

    rs64_gfx_clear_texture_tags();
    rs64_gfx_name_level_tile(slot, 7);
    tag = tag_after_load(slot, &frame);
    check(tag != NULL && strcmp(tag, "data/level/tex/0007") == 0, "level tile: named after its index");
    rs64_gfx_tmem_tag_info(0, &w, &h);
    check(w == 64 && h == 64, "level tile: 64 by 64 texels");
    rs64_gfx_name_level_tile(slot, 1234);
    tag = tag_after_load(slot, &frame);
    check(tag != NULL && strcmp(tag, "data/level/tex/1234") == 0, "level tile: a reused slot has only the new name");
    rs64_gfx_clear_texture_tags();
}

TEST(level_changes_leave_room_for_new_names) {
    static Rs64GfxFrame frame;
    u32 base = (u32)(uintptr_t)(rs64_rdram_base() + 0x440000);
    const char *tag;
    u32 level;
    u32 i;

    for (level = 0; level < 20; level++) {
        rs64_gfx_clear_texture_tags();
        for (i = 0; i < 400; i++) {
            rs64_gfx_name_level_tile(base + level * 16 + i * 0x820, i);
        }
    }
    tag = tag_after_load(base + 19 * 16 + 399 * 0x820, &frame);
    check(tag != NULL && strcmp(tag, "data/level/tex/0399") == 0, "level change: the last level's tiles have names");
    check(tag_after_load(base, &frame) == NULL, "level change: an old ground name is gone");
    rs64_gfx_clear_texture_tags();
}

static volatile int renaming;

static void *rename_tiles(void *arg) {
    u32 base = (u32)(uintptr_t)arg;
    u32 i = 0;

    while (renaming) {
        rs64_gfx_name_level_tile(base + 0x1000 + (i % 64) * 0x100, i % 2000);
        if (i % 16 == 0) {
            rs64_gfx_on_texture_arena_free(base + 0x9000, 0x100, base + 0x9100);
        }
        i++;
    }
    return NULL;
}

TEST(tiles_named_on_another_thread_do_not_disturb_the_renderer) {
    static Rs64GfxFrame frame;
    u32 base = (u32)(uintptr_t)(rs64_rdram_base() + 0x440000);
    pthread_t thread;
    int wrong = 0;
    int i;

    rs64_gfx_clear_texture_tags();
    rs64_gfx_name_level_tile(base, 7);
    renaming = 1;
    pthread_create(&thread, NULL, rename_tiles, (void *)(uintptr_t)base);
    for (i = 0; i < 2000; i++) {
        const char *tag = tag_after_load(base, &frame);
        wrong += tag == NULL || strcmp(tag, "data/level/tex/0007") != 0;
    }
    renaming = 0;
    pthread_join(thread, NULL);
    checkf(wrong == 0, "a drawn tile keeps its name while others are loaded (%d misses)", wrong);
    rs64_gfx_clear_texture_tags();
}

TEST(packs_mount_resolve_and_override) {
    char tmp[512];
    char zip_path[600];
    static const IndexRow row = {"data/pl_crafts/xwing_HMT/00_xnose", 0, RS64_VK_FORMAT_R8G8B8A8_UNORM, 16, 8, 4, 2};
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);
    MemZipEntry entries[2];
    u8 *loaded = NULL;
    u32 loaded_size = 0;
    u16 nw = 0, nh = 0;
    u8 *img = rs64_rdram_base() + 0x420000;
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x430000);
    Gfx *p = list + 1;
    static Rs64GfxFrame frame;
    int tidx;

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/hd_pack.zip", tmp);

    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
    entries[0].data = ktx;
    entries[0].size = ktx_size;
    set_index(entries, 1, &row, 1);

    check(write_zip_stored(zip_path, entries, 2), "write test zip");
    check(rs64_hd_pack_open(zip_path), "open hd pack");
    check(rs64_hd_pack_entry_count() == 1, "entry count == 1");
    check(rs64_hd_pack_load("data/pl_crafts/xwing_HMT/00_xnose", &loaded, &loaded_size, &nw, &nh), "load entry");
    check(loaded_size == ktx_size && nw == 4 && nh == 2 && memcmp(loaded, ktx, ktx_size) == 0, "ktx2 bytes & n64 dims");
    free(loaded);

    memset(img, 0xFF, 32);
    rs64_gfx_tag_texture_addr_sized((u32)(uintptr_t)img, "data/pl_crafts/xwing_HMT/00_xnose", 4, 2);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, (u32)(uintptr_t)img);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 15, 0);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_RENDERTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 1 << G_TEXTURE_IMAGE_FRAC);
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(&frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
    tidx = rs64_gfx_texture_for_tile(&frame, G_TX_RENDERTILE);
    check(tidx >= 0 && (u32)tidx < frame.texture_count, "resolved tagged texture");
    if (tidx >= 0 && (u32)tidx < frame.texture_count) {
        const Rs64GfxTexture *t = &frame.textures[tidx];
        check(t->hd_key[0] != '\0' && t->ktx2 == NULL && t->rgba == NULL,
              "lazy hd_key attached without per-frame ktx2 read or cpu rgba decode");
        check(t->width == 16 && t->height == 8, "gpu size 16x8");
        check(t->n64_width == 4 && t->n64_height == 2, "unpadded n64 size 4x2 overrides padded stride 8x2");
    }

    rs64_gfx_frame_reset(&frame);
    rs64_hd_pack_close();
    remove(zip_path);

    {
        char astc_zip[600];
        static const IndexRow arow = {"data/pl_crafts/xwing_HMT/00_xnose", 0, RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK,
                                      16, 8, 4, 2};
        u32 ak_size = 0;
        u8 *ak = make_test_ktx2_fmt(RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK, 16, 8, &ak_size);
        MemZipEntry ae[2];
        snprintf(astc_zip, sizeof(astc_zip), "%s/astc_fallback.zip", tmp);
        memset(ae, 0, sizeof(ae));
        strcpy(ae[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
        ae[0].data = ak;
        ae[0].size = ak_size;
        set_index(ae, 1, &arow, 1);
        check(write_zip_stored(astc_zip, ae, 2), "write astc fallback zip");
        check(rs64_hd_pack_open(astc_zip), "open astc fallback zip");
        rs64_hd_pack_set_astc_supported(0);
        rs64_gfx_frame_reset(&frame);
        rs64_gfx_interpret((u32)(uintptr_t)list, &frame);
        tidx = rs64_gfx_texture_for_tile(&frame, G_TX_RENDERTILE);
        check(tidx >= 0 && (u32)tidx < frame.texture_count, "astc fallback resolved texture");
        if (tidx >= 0 && (u32)tidx < frame.texture_count) {
            const Rs64GfxTexture *t = &frame.textures[tidx];
            check(t->rgba != NULL && t->hd_key[0] == '\0' && t->ktx2 == NULL,
                  "non-ASTC driver falls back to CPU rgba decode");
        }
        rs64_hd_pack_set_astc_supported(1);
        rs64_gfx_frame_reset(&frame);
        rs64_hd_pack_close();
        free(ak);
        free(ae[1].data);
        remove(astc_zip);
    }

    {
        char dir[600];
        char z1[700];
        char z2[700];
        static const IndexRow row2 = {"data/pl_crafts/xwing_HMT/00_xnose", 0, RS64_VK_FORMAT_R8G8B8A8_UNORM, 32, 16, 8, 4};
        u32 k2_size = 0;
        u8 *k2 = make_test_ktx2(32, 16, &k2_size);
        MemZipEntry e2[2];
        snprintf(dir, sizeof(dir), "%s/texture_packs", tmp);
        snprintf(z1, sizeof(z1), "%s/01_base.zip", dir);
        snprintf(z2, sizeof(z2), "%s/02_over.zip", dir);
        mkdir(dir, 0755);
        check(!rs64_hd_pack_mount(dir), "mount rejects directory path");
        memset(e2, 0, sizeof(e2));
        strcpy(e2[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
        e2[0].data = k2;
        e2[0].size = k2_size;
        set_index(e2, 1, &row2, 1);
        check(write_zip_stored(z1, entries, 2), "write dir base zip");
        free(ktx);
        check(write_zip_stored(z2, e2, 2), "write dir override zip");
        check(rs64_hd_pack_mount_dir(dir) == 2, "mount_dir mounted 2 packs");
        check(rs64_hd_pack_entry_count() == 2, "combined entry count == 2");
        loaded = NULL;
        loaded_size = 0;
        nw = 0;
        nh = 0;
        check(rs64_hd_pack_load("data/pl_crafts/xwing_HMT/00_xnose", &loaded, &loaded_size, &nw, &nh), "load overridden entry");
        check(loaded_size == k2_size && nw == 8 && nh == 4, "override zip wins");
        free(loaded);
        rs64_hd_pack_close();
        free(k2);
        free(e2[1].data);
        free(entries[1].data);
        remove(z1);
        remove(z2);
        rmdir(dir);
    }
    rmdir(tmp);
}

static void load_tagged_tile(u8 *img, Gfx *list, const char *key, Rs64GfxFrame *frame) {
    Gfx *p = list + 1;
    memset(img, 0xFF, 32);
    rs64_gfx_tag_texture_addr_sized((u32)(uintptr_t)img, key, 4, 2);
    gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, (u32)(uintptr_t)img);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 15, 0);
    gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_RENDERTILE, 0, 0, 0, 0, 0, 0, 0);
    gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 1 << G_TEXTURE_IMAGE_FRAC);
    gSPEndDisplayList(p++);
    rs64_gfx_frame_reset(frame);
    rs64_gfx_interpret((u32)(uintptr_t)list, frame);
}

TEST(lookup_takes_no_lock_without_a_pack) {
    u8 *img = rs64_rdram_base() + 0x460000;
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x470000);
    static Rs64GfxFrame frame;
    long before;
    int open;
    int tidx;

    rs64_hd_pack_close();
    load_tagged_tile(img, list, "data/pl_crafts/xwing_HMT/00_xnose", &frame);
    before = lock_calls;
    open = rs64_hd_pack_is_open();
    tidx = rs64_gfx_texture_for_tile(&frame, G_TX_RENDERTILE);
    check(!open && tidx >= 0, "no pack: tagged tile resolves to the N64 texture");
    checkf(lock_calls == before, "no pack: lookup takes no lock (%ld taken)", lock_calls - before);
    rs64_gfx_frame_reset(&frame);
    rs64_gfx_clear_texture_tags();
}

TEST(lookup_takes_no_lock_and_reads_no_file_with_a_pack) {
    static const char *key = "data/pl_crafts/xwing_HMT/00_xnose";
    static const IndexRow row = {"data/pl_crafts/xwing_HMT/00_xnose", 0, RS64_VK_FORMAT_R8G8B8A8_UNORM, 16, 8, 4, 2};
    char tmp[512];
    char zip_path[600];
    u8 *img = rs64_rdram_base() + 0x460000;
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x470000);
    static Rs64GfxFrame frame;
    MemZipEntry entries[2];
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);
    u8 *loaded = NULL;
    u32 loaded_size = 0;
    long locks;
    u32 reads;
    u32 id;
    int tidx;
    u16 tw = 0, th = 0;

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/hd_pack.zip", tmp);
    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
    entries[0].data = ktx;
    entries[0].size = ktx_size;
    set_index(entries, 1, &row, 1);
    check(write_zip_stored(zip_path, entries, 2) && rs64_hd_pack_open(zip_path), "pack loaded");
    load_tagged_tile(img, list, key, &frame);

    locks = lock_calls;
    reads = rs64_hd_pack_file_reads();
    id = rs64_gfx_tmem_tag_id(0, &tw, &th);
    tidx = rs64_gfx_texture_for_tile(&frame, G_TX_RENDERTILE);
    check(id != 0 && id == rs64_hd_pack_find(key) && tw == 4 && th == 2, "tmem tag carries the pack entry id");
    check(tidx >= 0 && frame.textures[tidx].hd_key[0] != '\0', "pack loaded: tagged tile resolves to the pack texture");
    checkf(lock_calls == locks, "pack loaded: lookup takes no lock (%ld taken)", lock_calls - locks);
    checkf(rs64_hd_pack_file_reads() == reads, "pack loaded: lookup reads no file (%u reads)",
           rs64_hd_pack_file_reads() - reads);

    reads = rs64_hd_pack_file_reads();
    check(rs64_hd_pack_load(frame.textures[tidx].hd_key, &loaded, &loaded_size, NULL, NULL) &&
              loaded_size == ktx_size && memcmp(loaded, ktx, ktx_size) == 0,
          "load returns the texture bytes");
    check(rs64_hd_pack_file_reads() > reads, "load reads the pack file");
    free(loaded);

    rs64_gfx_frame_reset(&frame);
    rs64_gfx_clear_texture_tags();
    rs64_hd_pack_close();
    free(ktx);
    free(entries[1].data);
    remove(zip_path);
    rmdir(tmp);
}

TEST(pack_without_index_is_refused_with_a_message) {
    const char *json =
        "{\"version\":1,\"vk_format\":37,\"entries\":{\"a\":{\"ktx2\":\"a.ktx2\",\"n64_width\":4,\"n64_height\":2}}}";
    char tmp[512];
    char zip_path[600];
    char log_path[600];
    char text[1024];
    MemZipEntry entries[2];
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);
    FILE *log;
    size_t n;
    int saved;
    int fd;
    int ok;

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/old_pack.zip", tmp);
    snprintf(log_path, sizeof(log_path), "%s/stderr.txt", tmp);
    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].name, "a.ktx2");
    entries[0].data = ktx;
    entries[0].size = ktx_size;
    strcpy(entries[1].name, "manifest.json");
    entries[1].data = (u8 *)json;
    entries[1].size = (u32)strlen(json);
    check(write_zip_stored(zip_path, entries, 2), "write manifest-only zip");

    fflush(stderr);
    saved = dup(2);
    fd = open(log_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    dup2(fd, 2);
    close(fd);
    ok = rs64_hd_pack_open(zip_path);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);

    log = fopen(log_path, "rb");
    n = log != NULL ? fread(text, 1, sizeof(text) - 1, log) : 0;
    text[n] = '\0';
    if (log != NULL) {
        fclose(log);
    }
    check(!ok && !rs64_hd_pack_is_open(), "manifest-only pack is not mounted");
    checkf(strstr(text, "index.bin") != NULL && strstr(text, "build_hd_pack.py --add-index") != NULL &&
               strstr(text, zip_path) != NULL,
           "manifest-only pack prints how to convert it (got: %s)", text);
    free(ktx);
    remove(zip_path);
    remove(log_path);
    rmdir(tmp);
}

TEST(central_directory_size_past_4gib_is_refused) {
    char tmp[512];
    char zip_path[600];
    u8 eocd[22];
    u64 len = 0x100001000ull;
    int fd;
    int ok;

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/huge.zip", tmp);
    memset(eocd, 0, sizeof(eocd));
    wr32(eocd, 0x06054B50u);
    wr16(eocd + 8, 1);
    wr16(eocd + 10, 1);
    wr32(eocd + 12, 0xFFFFFFFFu);
    wr32(eocd + 16, 0);
    fd = open(zip_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    ok = fd >= 0 && ftruncate(fd, (off_t)len) == 0 && pwrite(fd, eocd, sizeof(eocd), (off_t)(len - sizeof(eocd))) == 22;
    if (fd >= 0) {
        close(fd);
    }
    if (ok) {
        check(!rs64_hd_pack_open(zip_path) && !rs64_hd_pack_is_open(),
              "zip: central directory of 0xFFFFFFFF bytes in a 4 GiB file is refused");
    } else {
        printf("central_directory_size_past_4gib_is_refused: no sparse 4 GiB file here, skipped\n");
    }
    remove(zip_path);

    wr32(eocd + 12, 4096u);
    fd = open(zip_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    check(fd >= 0 && write(fd, eocd, sizeof(eocd)) == 22, "write zip whose directory runs past its end");
    if (fd >= 0) {
        close(fd);
    }
    check(!rs64_hd_pack_open(zip_path), "zip: central directory past the end of the file is refused");
    remove(zip_path);
    rmdir(tmp);
}

TEST(pack_with_two_indexes_is_refused) {
    static const IndexRow row = {"a", 0, RS64_VK_FORMAT_R8G8B8A8_UNORM, 16, 8, 4, 2};
    char tmp[512];
    char zip_path[600];
    MemZipEntry entries[3];
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/two.zip", tmp);
    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].name, "a.ktx2");
    entries[0].data = ktx;
    entries[0].size = ktx_size;
    set_index(entries, 1, &row, 1);
    set_index(entries, 2, &row, 1);
    check(write_zip_stored(zip_path, entries, 3), "write zip with two index.bin members");
    check(!rs64_hd_pack_open(zip_path) && !rs64_hd_pack_is_open(), "zip: a second index.bin is refused");
    rs64_hd_pack_close();
    free(ktx);
    free(entries[1].data);
    free(entries[2].data);
    remove(zip_path);
    rmdir(tmp);
}

#define PACK_TILES 10

static int pack_tiles_drawn(Rs64GfxFrame *frame, char keys[][32]) {
    u8 *img = rs64_rdram_base() + 0x460000;
    Gfx *list = (Gfx *)(rs64_rdram_base() + 0x470000);
    int hd[PACK_TILES * 2];
    int drawn = 0;
    int i;

    rs64_gfx_frame_reset(frame);
    for (i = 0; i < PACK_TILES * 2; i++) {
        u32 addr = (u32)(uintptr_t)(img + (i % PACK_TILES) * 0x100);
        Gfx *p = list + 1;
        int t;

        rs64_gfx_tag_texture_addr_sized(addr, keys[i % PACK_TILES], 4, 2);
        gDPSetTextureImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, addr);
        gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0, 0);
        gDPLoadBlock(p++, G_TX_LOADTILE, 0, 0, 15, 0);
        gDPSetTile(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 2, 0, G_TX_RENDERTILE, 0, 0, 0, 0, 0, 0, 0);
        gDPSetTileSize(p++, G_TX_RENDERTILE, 0, 0, 7 << G_TEXTURE_IMAGE_FRAC, 1 << G_TEXTURE_IMAGE_FRAC);
        gSPEndDisplayList(p++);
        rs64_gfx_interpret((u32)(uintptr_t)list, frame);
        t = rs64_gfx_texture_for_tile(frame, G_TX_RENDERTILE);
        check(t >= 0, "a tile always has a texture");
        hd[i] = t >= 0 && frame->textures[t].hd_key[0] != '\0';
    }
    for (i = 0; i < PACK_TILES; i++) {
        drawn += hd[i];
        check(hd[i] == hd[i + PACK_TILES], "a tile keeps one look within a frame");
    }
    return drawn;
}

TEST(drawn_pack_textures_are_remembered) {
    u32 emptied = 0;
    u64 key;

    for (key = 2; key < 40000; key++) {
        rs64_hd_pack_mark_drawn(key);
        rs64_hd_pack_forget_drawn(key);
        emptied += rs64_hd_pack_trim_drawn();
    }
    check(emptied > 0 && emptied < 6, "the table is emptied only when it is half full");
    rs64_hd_pack_mark_drawn(7);
    rs64_hd_pack_mark_drawn(7 + 16384);
    rs64_hd_pack_forget_drawn(7);
    check(!rs64_hd_pack_is_drawn(7) && rs64_hd_pack_is_drawn(7 + 16384), "forgetting one leaves its neighbour");
    for (key = 0; key < 20000; key++) {
        rs64_hd_pack_mark_drawn(7);
        rs64_hd_pack_forget_drawn(7);
    }
    check(!rs64_hd_pack_trim_drawn(), "a texture that comes and goes takes one place");
}

static void sea_fades_between_pack_pictures(Rs64GfxFrame *frame) {
    static u8 heights[4 * 30];
    static const u16 map[6] = {1, 0, 2, 0, 3, 0};
    Rs64GfxState s;

    rs64_water_reset();
    rs64_water_set(RS64_WATER_SMOOTH, RS64_SHINE_MEDIUM);
    rs64_water_waves(0, heights, 10, 4.0f, 0.0f, 0.0f, 0.1f);
    rs64_water_picture_list(0, map, 3, 2.75f);
    load_tagged_tile(rs64_rdram_base() + 0x460000, (Gfx *)(rs64_rdram_base() + 0x470000), "data/level/tex/0002", frame);
    memset(&s, 0, sizeof(s));
    s.water = rs64_water_mark(3);
    s.draw.texture[0] = rs64_gfx_texture_for_tile(frame, G_TX_RENDERTILE);
    s.draw.texture_count = 1;
    check(rs64_gfx_bind_water(frame, &s) && s.draw.texture_count == 2, "a sea with a pack has two pictures");
    checkf(strcmp(frame->textures[s.draw.texture[0]].hd_key, "data/level/tex/0003") == 0 &&
               strcmp(frame->textures[s.draw.texture[1]].hd_key, "data/level/tex/0001") == 0 && s.draw.water_mix == 0.75f,
           "the pack's pictures are %s and %s, mix %f", frame->textures[s.draw.texture[0]].hd_key,
           frame->textures[s.draw.texture[1]].hd_key, s.draw.water_mix);
    rs64_water_reset();
}

TEST(new_pack_textures_come_in_a_few_per_frame) {
    static Rs64GfxFrame frame;
    char tmp[512];
    char zip_path[600];
    static char keys[PACK_TILES * 2][32];
    IndexRow rows[PACK_TILES * 2];
    MemZipEntry entries[PACK_TILES * 2 + 1];
    u32 ktx_size = 0;
    u8 *ktx = make_test_ktx2(16, 8, &ktx_size);
    int i;

    make_temp_dir(tmp, sizeof(tmp), "rs64_hd_pack");
    snprintf(zip_path, sizeof(zip_path), "%s/hd_pack.zip", tmp);
    memset(entries, 0, sizeof(entries));
    for (i = 0; i < PACK_TILES * 2; i++) {
        IndexRow row = {keys[i], i, RS64_VK_FORMAT_R8G8B8A8_UNORM, 16, 8, 4, 2};
        snprintf(keys[i], sizeof(keys[i]), "data/level/tex/%04d", i);
        snprintf(entries[i].name, sizeof(entries[i].name), "%s.ktx2", keys[i]);
        entries[i].data = ktx;
        entries[i].size = ktx_size;
        memcpy(&rows[i], &row, sizeof(row));
    }
    set_index(entries, PACK_TILES * 2, rows, PACK_TILES * 2);
    check(write_zip_stored(zip_path, entries, PACK_TILES * 2 + 1) && rs64_hd_pack_open(zip_path), "pack loaded");
    rs64_gfx_clear_texture_tags();
    check(pack_tiles_drawn(&frame, keys) == PACK_TILES, "the first frame of a level brings in all its pack textures");
    rs64_gfx_clear_texture_tags();
    check(pack_tiles_drawn(&frame, keys) == PACK_TILES, "a level that starts with known textures draws them all");
    check(pack_tiles_drawn(&frame, keys + PACK_TILES) == 4, "a later frame brings in four new ones");
    check(pack_tiles_drawn(&frame, keys + PACK_TILES) == 8, "the next frame brings in four more");
    check(pack_tiles_drawn(&frame, keys + PACK_TILES) == PACK_TILES, "the one after has them all");
    check(pack_tiles_drawn(&frame, keys) == PACK_TILES, "the first ones stay");
    for (i = 0; i < (int)frame.texture_count; i++) {
        if (frame.textures[i].hd_key[0] != '\0') {
            rs64_hd_pack_forget_drawn(frame.textures[i].key);
        }
    }
    check(pack_tiles_drawn(&frame, keys) == 4, "textures the renderer dropped come back four at a time");
    check(pack_tiles_drawn(&frame, keys) == 8, "four more dropped ones come back");
    check(pack_tiles_drawn(&frame, keys) == PACK_TILES, "all dropped ones come back");
    sea_fades_between_pack_pictures(&frame);

    rs64_gfx_frame_reset(&frame);
    rs64_gfx_clear_texture_tags();
    rs64_hd_pack_close();
    free(ktx);
    free(entries[PACK_TILES * 2].data);
    remove(zip_path);
    rmdir(tmp);
}

int main(void) {
    rs64_gfx_texture_tags_enable(1);
    return rs64_test_run();
}

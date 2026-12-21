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

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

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

static void make_dir(char *dir, size_t size) {
    const char *base = getenv("TMPDIR");
    if (base == NULL) {
        base = "/tmp";
    }
    snprintf(dir, size, "%s/rs64_hd_pack_XXXXXX", base);
    if (mkdtemp(dir) == NULL) {
        fprintf(stderr, "cannot make a temp dir\n");
        exit(1);
    }
}

TEST(packs_mount_resolve_and_override) {
    char tmp[512];
    char zip_path[600];
    const char *json =
        "{\"version\":1,\"vk_format\":37,\"entries\":{\"data\\/pl_crafts\\/xwing_HMT\\/00_xnose\":"
        "{\"ktx2\":\"data\\/pl_crafts\\/xwing_HMT\\/00_xnose.ktx2\",\"n64_width\":4,\"n64_height\":2,"
        "\"gpu_width\":16,\"gpu_height\":8}}}";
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

    make_dir(tmp, sizeof(tmp));
    snprintf(zip_path, sizeof(zip_path), "%s/hd_pack.zip", tmp);

    memset(entries, 0, sizeof(entries));
    strcpy(entries[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
    entries[0].data = ktx;
    entries[0].size = ktx_size;
    strcpy(entries[1].name, "pack.json");
    entries[1].data = (u8 *)json;
    entries[1].size = (u32)strlen(json);

    check(write_zip_stored(zip_path, entries, 2), "write test zip");
    check(rs64_hd_pack_open(zip_path), "open hd pack (with escaped JSON slashes)");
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
        const char *astc_json =
            "{\"version\":1,\"vk_format\":157,\"entries\":{\"data/pl_crafts/xwing_HMT/00_xnose\":"
            "{\"ktx2\":\"data/pl_crafts/xwing_HMT/00_xnose.ktx2\",\"n64_width\":4,\"n64_height\":2,"
            "\"gpu_width\":16,\"gpu_height\":8}}}";
        u32 ak_size = 0;
        u8 *ak = make_test_ktx2_fmt(RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK, 16, 8, &ak_size);
        MemZipEntry ae[2];
        snprintf(astc_zip, sizeof(astc_zip), "%s/astc_fallback.zip", tmp);
        memset(ae, 0, sizeof(ae));
        strcpy(ae[0].name, "data/pl_crafts/xwing_HMT/00_xnose.ktx2");
        ae[0].data = ak;
        ae[0].size = ak_size;
        strcpy(ae[1].name, "manifest.json");
        ae[1].data = (u8 *)astc_json;
        ae[1].size = (u32)strlen(astc_json);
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
        remove(astc_zip);
    }

    {
        char dir[600];
        char z1[700];
        char z2[700];
        const char *m2 =
            "{\"version\":1,\"entries\":{\"data/pl_crafts/xwing_HMT/00_xnose\":"
            "{\"ktx2\":\"data/pl_crafts/xwing_HMT/00_xnose.ktx2\",\"n64_width\":8,\"n64_height\":4}}}";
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
        strcpy(e2[1].name, "manifest.json");
        e2[1].data = (u8 *)m2;
        e2[1].size = (u32)strlen(m2);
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
        remove(z1);
        remove(z2);
        rmdir(dir);
    }
    rmdir(tmp);
}

int main(void) {
    rs64_gfx_texture_tags_enable(1);
    return rs64_test_run();
}

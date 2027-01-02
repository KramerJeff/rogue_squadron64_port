#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "dome.h"
#include "glow.h"
#include "grade.h"
#include "model.h"
#include "sky.h"
#include "hills.h"
#include "land.h"
#include "trench.h"
#include "sun.h"
#include "water.h"
#include "../gfx/hd_pack.h"
#include "../gfx/mips.h"
#include "../hash.h"
#include "../settings.h"
#include "../sun.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

#define TEXTURE_LIVE 1024
#define N64_KEEP_FRAMES 128
#define PACK_KEEP_FRAMES 3600
#define RING 3
#define WRAPS 3
#define MIN_FILTERS 3
#define SAMPLERS (WRAPS * WRAPS * MIN_FILTERS * 2 * 2 * 2)
#define UPLOAD_MIPS 1
#define UPLOAD_WHOLE 2
#define DEFAULT_WIDTH 320
#define ALIGNED(size, align) (((u32)(size) + (u32)(align) - 1) / (u32)(align) * (u32)(align))
#define WATER_STRIDE(align) ALIGNED(sizeof(Rs64WaterConstants), align)
#define MODEL_STRIDE(align) ALIGNED(sizeof(Rs64ModelConstants), align)
#define DOME_STRIDE(align) ALIGNED(sizeof(Rs64DomeConstants), align)
#define DEFAULT_HEIGHT 240

typedef struct {
    u64 key;
    u16 width, height;
    GLuint name;
    u8 upload_flags;
    u8 pack;
    u8 mips;
    u32 last_used;
} CachedTexture;

typedef struct {
    GLuint name[RS64_MIPS_KINDS];
    u8 flags;
    u8 wanted;
} FrameTexture;

typedef struct {
    CachedTexture *textures;
    u32 texture_cap;
    u32 texture_count;
    u32 frame_number;
    GLuint vao[RING];
    GLuint vbo[RING];
    u32 ring;
    GLuint white;
    FrameTexture *frame_textures;
    u32 frame_texture_cap;
    int sharp_textures;
    int smooth_cuts;
    int sun;
    int sky;
    int land;
    int lamps;
    int hills;
    int film;
    struct DrawState *states;
    u32 state_cap;
    u8 *staging;
    u32 staging_cap;
} DrawCache;

typedef struct {
    float prim[4], env[4], fog[4], blend[4];
    float vp_scale[4], vp_trans[4];
    float tc[2][4];
    float fb[2], ymap[2];
    float xoff, lod;
    s32 screen, far_sky;
} DrawConstants;

typedef struct DrawState {
    GLuint program;
    u32 constants;
    u32 water;
    u32 model;
    u32 dome;
    GLenum cull;
    u32 units;
    GLuint texture[2];
    GLuint sampler[2];
    u32 blend;
    GLenum blend_src, blend_dst;
    u32 depth;
    GLenum depth_func;
    u32 depth_mask;
    u32 offset;
    float offset_factor;
    GLint scissor[4];
    u32 smooth;
} DrawState;

typedef struct {
    GLuint program;
    u32 constants;
    u32 water;
    u32 model;
    u32 dome;
    GLuint vao;
    int cull;
    GLenum cull_face;
    GLenum active;
    GLuint texture[2];
    GLuint sampler[2];
    int blend;
    GLenum blend_src, blend_dst;
    int depth;
    GLenum depth_func;
    int depth_mask;
    int offset;
    float offset_factor;
    int scissor_on;
    GLint scissor[4];
    int colour_alpha;
    int clear_black;
    int clear_depth_one;
    int smooth;
} Shadow;

struct Rs64GlesTarget {
    int width, height;
    GLuint fbo, colour, depth;
    unsigned int generation;
    DrawCache cache;
};

static DrawCache top;
static DrawCache over;
static int has_astc;
static float max_aniso = 1.0f;
static int widescreen_on;
static int sharp_textures_on;
static int grading_on = 1;
static int glow_strength;
static int land_on;
static int hills_on;
static GLint ubo_align = 256;
static GLuint samplers[SAMPLERS];
static unsigned int sampler_generation;
static Shadow sh;

void rs64_gles_set_widescreen(int on) {
    __atomic_store_n(&widescreen_on, on, __ATOMIC_RELAXED);
}

void rs64_gles_set_sharp_textures(int on) {
    __atomic_store_n(&sharp_textures_on, on, __ATOMIC_RELAXED);
}

void rs64_gles_set_grading(int on) {
    __atomic_store_n(&grading_on, on, __ATOMIC_RELAXED);
}

void rs64_gles_set_glow(int strength) {
    __atomic_store_n(&glow_strength, strength, __ATOMIC_RELAXED);
}

void rs64_gles_set_hills(int on) {
    __atomic_store_n(&hills_on, on, __ATOMIC_RELAXED);
}

void rs64_gles_set_land(int on) {
    __atomic_store_n(&land_on, on, __ATOMIC_RELAXED);
}

static void cache_forget(DrawCache *c) {
    free(c->textures);
    c->textures = NULL;
    c->texture_cap = 0;
    c->texture_count = 0;
    memset(c->vao, 0, sizeof(c->vao));
    memset(c->vbo, 0, sizeof(c->vbo));
    c->white = 0;
}

void rs64_gles_draw_forget(void) {
    cache_forget(&top);
    cache_forget(&over);
}

static u32 field(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

static void colour(float *out, u32 rgba) {
    out[0] = (rgba >> 24) / 255.0f;
    out[1] = ((rgba >> 16) & 0xFF) / 255.0f;
    out[2] = ((rgba >> 8) & 0xFF) / 255.0f;
    out[3] = (rgba & 0xFF) / 255.0f;
}

static void soften(float *out, const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    int index = d->texture_count > 0 ? d->texture[0] : -1;
    int i;

    if (index < 0 || (u32)index >= f->texture_count || f->textures[index].strength == 0) {
        return;
    }
    for (i = 0; i < 4; i++) {
        out[i] *= f->textures[index].strength / 255.0f;
    }
}

static void setup(DrawCache *c) {
    static const u8 white_texel[4] = {255, 255, 255, 255};
    const char *exts;
    u32 i;

    if (c->vao[0] != 0) {
        return;
    }
    exts = (const char *)RS64_GL(glGetString)(GL_EXTENSIONS);
    if (exts != NULL) {
        has_astc = strstr(exts, "GL_KHR_texture_compression_astc_ldr") != NULL;
        rs64_hd_pack_set_astc_supported(has_astc);
        if (strstr(exts, "GL_EXT_texture_filter_anisotropic") != NULL) {
            RS64_GL(glGetFloatv)(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &max_aniso);
            if (max_aniso > 8.0f) {
                max_aniso = 8.0f;
            }
        }
    }
    RS64_GL(glGetIntegerv)(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &ubo_align);
    if (ubo_align < 1) {
        ubo_align = 256;
    }
    RS64_GL(glGenVertexArrays)(RING, c->vao);
    RS64_GL(glGenBuffers)(RING, c->vbo);
    for (i = 0; i < RING; i++) {
        RS64_GL(glBindVertexArray)(c->vao[i]);
        RS64_GL(glBindBuffer)(GL_ARRAY_BUFFER, c->vbo[i]);
        RS64_GL(glEnableVertexAttribArray)(0);
        RS64_GL(glEnableVertexAttribArray)(1);
        RS64_GL(glEnableVertexAttribArray)(2);
        RS64_GL(glVertexAttribPointer)(0, 4, GL_FLOAT, GL_FALSE, sizeof(Rs64GfxVertex), (void *)offsetof(Rs64GfxVertex, x));
        RS64_GL(glVertexAttribPointer)(1, 2, GL_FLOAT, GL_FALSE, sizeof(Rs64GfxVertex), (void *)offsetof(Rs64GfxVertex, s));
        RS64_GL(glVertexAttribPointer)(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Rs64GfxVertex),
                                       (void *)offsetof(Rs64GfxVertex, r));
    }
    RS64_GL(glGenTextures)(1, &c->white);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, c->white);
    RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white_texel);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}

static u32 clean_levels(const Rs64Ktx2Info *k, u32 crop_x, u32 unit) {
    u32 n = 0;

    while (n < k->level_count && crop_x % (unit << n) == 0) {
        n++;
    }
    return n;
}

static u8 *middle_of_level(const u8 *data, const Rs64Ktx2Level *level, u32 x, u32 width, u32 unit, u32 bytes, u32 *size) {
    u32 stride = (level->width + unit - 1) / unit * bytes;
    u32 rows = (level->height + unit - 1) / unit;
    u32 row = (width + unit - 1) / unit * bytes;
    u8 *out = malloc((size_t)row * rows);
    u32 y;

    for (y = 0; out != NULL && y < rows; y++) {
        memcpy(out + (size_t)y * row, data + level->offset + (size_t)y * stride + x / unit * bytes, row);
    }
    *size = row * rows;
    return out;
}

static int upload_middle(const Rs64GfxTexture *t, const u8 *data, const Rs64Ktx2Info *k, const Rs64Ktx2Level *levels) {
    int astc = k->vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    u32 unit = astc ? 4 : 1;
    u32 count = clean_levels(k, t->crop_x, unit);
    u32 lvl;

    if (count == 0 || k->width != t->width + 2u * t->crop_x) {
        return -1;
    }
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(count - 1));
    for (lvl = 0; lvl < count; lvl++) {
        u32 width = t->width >> lvl > 0 ? t->width >> lvl : 1;
        u32 size;
        u8 *middle = middle_of_level(data, &levels[lvl], t->crop_x >> lvl, width, unit, astc ? 16 : 4, &size);

        if (middle == NULL) {
            return -1;
        }
        if (astc) {
            RS64_GL(glCompressedTexImage2D)(GL_TEXTURE_2D, (GLint)lvl, RS64_GL_COMPRESSED_RGBA_ASTC_4x4_KHR, (GLsizei)width,
                                   (GLsizei)levels[lvl].height, 0, (GLsizei)size, middle);
        } else {
            RS64_GL(glTexImage2D)(GL_TEXTURE_2D, (GLint)lvl, GL_RGBA8, (GLsizei)width, (GLsizei)levels[lvl].height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, middle);
        }
        free(middle);
    }
    return count > 1 ? UPLOAD_MIPS : 0;
}

static int upload_ktx2(const Rs64GfxTexture *t) {
    u8 *owned_ktx = NULL;
    u32 owned_size = 0;
    const u8 *ktx_data = t->ktx2;
    u32 ktx_size = t->ktx2_size;
    Rs64Ktx2Info kinfo;
    Rs64Ktx2Level levels[16];
    u32 lvl;
    int levels_ok = 0;

    if (ktx_data == NULL && rs64_hd_pack_load(t->hd_key, &owned_ktx, &owned_size, NULL, NULL)) {
        ktx_data = owned_ktx;
        ktx_size = owned_size;
    }
    if (ktx_data != NULL && rs64_ktx2_parse(ktx_data, ktx_size, &kinfo) && kinfo.level_count <= 16u &&
        (kinfo.vk_format == RS64_VK_FORMAT_R8G8B8A8_UNORM ||
         (kinfo.vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK && has_astc))) {
        levels_ok = 1;
        for (lvl = 0; lvl < kinfo.level_count; lvl++) {
            if (!rs64_ktx2_level(ktx_data, ktx_size, &kinfo, lvl, &levels[lvl])) {
                levels_ok = 0;
                break;
            }
        }
    }
    if (!levels_ok) {
        free(owned_ktx);
        return -1;
    }
    if (t->crop_x != 0) {
        int flags = upload_middle(t, ktx_data, &kinfo, levels);
        if (flags >= 0) {
            free(owned_ktx);
            return flags;
        }
    }
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(kinfo.level_count - 1));
    for (lvl = 0; lvl < kinfo.level_count; lvl++) {
        const Rs64Ktx2Level *ml = &levels[lvl];
        if (kinfo.vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK) {
            RS64_GL(glCompressedTexImage2D)(GL_TEXTURE_2D, (GLint)lvl, RS64_GL_COMPRESSED_RGBA_ASTC_4x4_KHR, (GLsizei)ml->width,
                                   (GLsizei)ml->height, 0, (GLsizei)ml->length, ktx_data + ml->offset);
        } else {
            RS64_GL(glTexImage2D)(GL_TEXTURE_2D, (GLint)lvl, GL_RGBA8, (GLsizei)ml->width, (GLsizei)ml->height, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, ktx_data + ml->offset);
        }
    }
    free(owned_ktx);
    return (kinfo.level_count > 1 ? UPLOAD_MIPS : 0) | (t->crop_x != 0 ? UPLOAD_WHOLE : 0);
}

static u32 slot_of(u64 key, u16 width, u16 height, int mips, u32 cap) {
    return ((u32)rs64_hash_combine(key, ((u32)width << 16) | height) + (u32)mips) & (cap - 1);
}

static CachedTexture *find_texture(const DrawCache *cache, const Rs64GfxTexture *t, int mips) {
    u32 at;

    if (cache->texture_cap == 0) {
        return NULL;
    }
    for (at = slot_of(t->key, t->width, t->height, mips, cache->texture_cap); cache->textures[at].name != 0;
         at = (at + 1) & (cache->texture_cap - 1)) {
        CachedTexture *c = &cache->textures[at];
        if (c->key == t->key && c->width == t->width && c->height == t->height && c->mips == mips) {
            return c;
        }
    }
    return NULL;
}

static void rebuild_textures(DrawCache *cache, u32 cap, u32 oldest, u32 oldest_pack) {
    CachedTexture *table = calloc(cap, sizeof(*table));
    u32 i;

    if (table == NULL) {
        return;
    }
    cache->texture_count = 0;
    for (i = 0; i < cache->texture_cap; i++) {
        CachedTexture *c = &cache->textures[i];
        u32 at;
        if (c->name == 0) {
            continue;
        }
        if ((s32)(c->last_used - (c->pack ? oldest_pack : oldest)) < 0) {
            RS64_GL(glDeleteTextures)(1, &c->name);
            if (c->pack) {
                rs64_hd_pack_forget_drawn(c->key);
            }
            continue;
        }
        for (at = slot_of(c->key, c->width, c->height, c->mips, cap); table[at].name != 0; at = (at + 1) & (cap - 1)) {
        }
        table[at] = *c;
        cache->texture_count++;
    }
    free(cache->textures);
    cache->textures = table;
    cache->texture_cap = cap;
}

static CachedTexture *new_texture(DrawCache *cache, const Rs64GfxTexture *t, int mips) {
    u32 age = N64_KEEP_FRAMES * 2;
    u32 at;

    if (cache->texture_count >= TEXTURE_LIVE) {
        rebuild_textures(cache, cache->texture_cap, cache->frame_number - N64_KEEP_FRAMES,
                         cache->frame_number - PACK_KEEP_FRAMES);
    }
    while (cache->texture_count >= TEXTURE_LIVE && age > 1) {
        age /= 2;
        rebuild_textures(cache, cache->texture_cap, cache->frame_number - age, cache->frame_number - age);
    }
    if (cache->texture_cap == 0 || (cache->texture_count + 1) * 2 > cache->texture_cap) {
        rebuild_textures(cache, cache->texture_cap ? cache->texture_cap * 2 : TEXTURE_LIVE * 2,
                         cache->frame_number - 0x7FFFFFFFu, cache->frame_number - 0x7FFFFFFFu);
    }
    if (cache->texture_cap == 0) {
        return NULL;
    }
    for (at = slot_of(t->key, t->width, t->height, mips, cache->texture_cap); cache->textures[at].name != 0;
         at = (at + 1) & (cache->texture_cap - 1)) {
    }
    RS64_GL(glGenTextures)(1, &cache->textures[at].name);
    if (cache->textures[at].name == 0) {
        return NULL;
    }
    cache->texture_count++;
    return &cache->textures[at];
}

static void upload_mips(const Rs64GfxTexture *t, int mips) {
    int keep = (mips & RS64_MIPS_GROUND) != 0;
    u32 levels = rs64_gfx_mip_levels(t->width, t->height, mips);
    u32 *texels = levels > 1 ? malloc((size_t)rs64_gfx_mip_texels(t->width, t->height, levels) * sizeof(*texels)) : NULL;
    const u32 *at = texels;
    u32 lvl;

    if (texels == NULL) {
        levels = 1;
    }
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)(levels - 1));
    if (levels == 1) {
        return;
    }
    rs64_gfx_build_mips(t->rgba, t->width, t->height, levels, keep && t->clamp_s, keep && t->clamp_t,
                        mips & RS64_MIPS_BLENDED, texels);
    for (lvl = 1; lvl < levels; lvl++) {
        u32 width = t->width >> lvl > 0 ? t->width >> lvl : 1;
        u32 height = t->height >> lvl > 0 ? t->height >> lvl : 1;
        RS64_GL(glTexImage2D)(GL_TEXTURE_2D, (GLint)lvl, GL_RGBA8, (GLsizei)width, (GLsizei)height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, at);
        at += width * height;
    }
    free(texels);
}

static GLuint upload(DrawCache *cache, const Rs64GfxTexture *t, int mips, u8 *out_flags) {
    CachedTexture *slot = find_texture(cache, t, mips);

    if (slot != NULL) {
        slot->last_used = cache->frame_number;
        *out_flags = slot->upload_flags;
        return slot->name;
    }
    slot = new_texture(cache, t, mips);
    if (slot == NULL) {
        *out_flags = 0;
        return cache->white;
    }
    rs64_perf_count(RS64_PERF_TEX_UPLOADS, 1);
    slot->key = t->key;
    slot->width = t->width;
    slot->height = t->height;
    slot->mips = (u8)mips;
    slot->last_used = cache->frame_number;
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, slot->name);
    RS64_GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 4);
    slot->upload_flags = 0;
    slot->pack = t->ktx2 != NULL || t->hd_key[0] != '\0';
    if (t->ktx2 != NULL || t->hd_key[0] != '\0') {
        int flags = upload_ktx2(t);
        if (flags >= 0) {
            if (t->alpha_is_red) {
                RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_RED);
            }
            slot->upload_flags = (u8)flags;
            *out_flags = slot->upload_flags;
            return slot->name;
        }
        RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }
    if (t->rgba != NULL) {
        RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, t->width, t->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, t->rgba);
        if (mips != RS64_MIPS_NONE) {
            upload_mips(t, mips);
        }
    } else {
        static const u8 fallback_white[4] = {255, 255, 255, 255};
        RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, fallback_white);
    }
    *out_flags = 0;
    return slot->name;
}

static int mips_for(const DrawCache *c, const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit) {
    return c->sharp_textures ? rs64_gfx_mips_for(f, d, unit) : RS64_MIPS_NONE;
}

static void want_textures(DrawCache *c, const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    int unit;

    for (unit = 0; unit < 2 && unit < d->texture_count; unit++) {
        if (d->texture[unit] >= 0 && (u32)d->texture[unit] < f->texture_count) {
            c->frame_textures[d->texture[unit]].wanted |= 1u << mips_for(c, f, d, unit);
        }
    }
}

static void find_wanted(DrawCache *c, const Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->texture_count; i++) {
        c->frame_textures[i].wanted = c->sharp_textures ? 0 : 1u << RS64_MIPS_NONE;
    }
    for (i = 0; c->sharp_textures && i < f->draw_count; i++) {
        want_textures(c, f, &f->draws[i]);
    }
    for (i = 0; c->sharp_textures && i < f->cast_count; i++) {
        want_textures(c, f, &f->casts[i]);
    }
    for (i = 0; i < f->texture_count; i++) {
        if (c->frame_textures[i].wanted == 0) {
            c->frame_textures[i].wanted = 1u << RS64_MIPS_NONE;
        }
    }
}

static void upload_frame_textures(DrawCache *c, const Rs64GfxFrame *f) {
    u32 i;
    int mips;

    if (f->texture_count > c->frame_texture_cap) {
        FrameTexture *grown = realloc(c->frame_textures, f->texture_count * sizeof(*grown));
        if (grown == NULL) {
            return;
        }
        c->frame_textures = grown;
        c->frame_texture_cap = f->texture_count;
    }
    find_wanted(c, f);
    for (i = 0; i < f->texture_count; i++) {
        for (mips = 0; mips < RS64_MIPS_KINDS; mips++) {
            CachedTexture *cached = c->frame_textures[i].wanted & (1u << mips) ? find_texture(c, &f->textures[i], mips) : NULL;
            if (cached != NULL) {
                cached->last_used = c->frame_number;
            }
        }
    }
    for (i = 0; i < f->texture_count; i++) {
        const Rs64GfxTexture *t = &f->textures[i];
        FrameTexture *shown = &c->frame_textures[i];
        int drawable = (t->rgba != NULL || t->ktx2 != NULL || t->hd_key[0] != '\0') && t->width != 0 && t->height != 0;
        shown->flags = 0;
        for (mips = 0; mips < RS64_MIPS_KINDS; mips++) {
            shown->name[mips] = drawable && (shown->wanted & (1u << mips)) ? upload(c, t, mips, &shown->flags) : c->white;
        }
    }
}

static int wrap_index(int clamp, int mirror) {
    return clamp ? 0 : mirror ? 1 : 2;
}

static const GLint wrap_modes[WRAPS] = {GL_CLAMP_TO_EDGE, GL_MIRRORED_REPEAT, GL_REPEAT};
static const GLint min_filters[MIN_FILTERS] = {GL_NEAREST, GL_LINEAR, GL_LINEAR_MIPMAP_LINEAR};

static GLuint sampler(int wrap_s, int wrap_t, int min, int linear, int aniso, int ground) {
    u32 at = (u32)(((((wrap_s * WRAPS + wrap_t) * MIN_FILTERS + min) * 2 + linear) * 2 + aniso) * 2 + ground);

    if (sampler_generation != rs64_gles_generation()) {
        memset(samplers, 0, sizeof(samplers));
        sampler_generation = rs64_gles_generation();
    }
    if (samplers[at] == 0) {
        GLuint s = 0;
        RS64_GL(glGenSamplers)(1, &s);
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_WRAP_S, wrap_modes[wrap_s]);
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_WRAP_T, wrap_modes[wrap_t]);
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_MIN_FILTER, min_filters[min]);
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
        if (aniso) {
            RS64_GL(glSamplerParameterf)(s, GL_TEXTURE_MAX_ANISOTROPY_EXT, max_aniso);
        }
        if (ground) {
            RS64_GL(glSamplerParameterf)(s, GL_TEXTURE_MAX_LOD, RS64_GROUND_LAST_MIP);
        }
        samplers[at] = s;
    }
    return samplers[at];
}

static float shift_scale(u8 shift) {
    if (shift == 0) {
        return 1.0f;
    }
    return shift <= 10 ? 1.0f / (float)(1 << shift) : (float)(1 << (16 - shift));
}

static int point_filtered(const Rs64GfxDraw *d) {
    return field(d->othermode_h, G_MDSFT_TEXTFILT, 2) == (G_TF_POINT >> G_MDSFT_TEXTFILT);
}

static int picture_triangles(const Rs64GfxDraw *d, int unit) {
    return d->picture_fit_s[unit] > 0.0f && !d->screen_space && !d->st_in_texels;
}

static void texture_state(const DrawCache *c, const Rs64GfxFrame *f, const Rs64GfxDraw *d, int sharp, DrawState *s,
                          DrawConstants *k) {
    int i;

    s->units = d->texture_count < 0 ? 0 : d->texture_count > 2 ? 2 : (u32)d->texture_count;
    if (d->model != 0 && f->models[d->model - 1].picture != 0) {
        s->texture[0] = rs64_gles_model_picture(f->models[d->model - 1].picture);
        s->sampler[0] = sampler(2, 2, 2, 1, max_aniso > 1.0f, 0);
        k->tc[0][0] = k->tc[0][1] = 1.0f;
        return;
    }
    for (i = 0; i < 2; i++) {
        int index = i < d->texture_count ? d->texture[i] : -1;
        const Rs64GfxTexture *t = index >= 0 && (u32)index < f->texture_count && (u32)index < c->frame_texture_cap
                                      ? &f->textures[index]
                                      : NULL;
        int nearest = t != NULL && t->nearest;
        GLint filter = point_filtered(d) || nearest ? GL_NEAREST : GL_LINEAR;
        GLint sampling = nearest ? GL_NEAREST : sharp ? GL_LINEAR : filter;
        const Rs64GfxTile *tile = &d->tile[i];
        float to_texel_s = d->st_in_texels ? 1.0f : d->texture_scale_s / 65536.0f / 32.0f;
        float to_texel_t = d->st_in_texels ? 1.0f : d->texture_scale_t / 65536.0f / 32.0f;
        float w = t != NULL ? (t->n64_width != 0 ? t->n64_width : t->width) : 1.0f;
        float h = t != NULL ? (t->n64_height != 0 ? t->n64_height : t->height) : 1.0f;
        u8 flags = t != NULL ? c->frame_textures[index].flags : 0;
        int kind = t != NULL ? mips_for(c, f, d, i) : RS64_MIPS_NONE;
        int mips = (flags & UPLOAD_MIPS) != 0 || kind != RS64_MIPS_NONE;
        float side = flags & UPLOAD_WHOLE ? t->crop_x * w / t->width : 0.0f;
        float ms = to_texel_s * shift_scale(tile->shifts);
        float mt = to_texel_t * shift_scale(tile->shiftt);
        float centre = filter == GL_LINEAR && !d->screen_space ? 0.5f : 0.0f;

        if (picture_triangles(d, i)) {
            ms *= d->picture_fit_s[i];
            mt *= d->picture_fit_t[i];
            centre = 0.0f;
        }

        if ((u32)i < s->units) {
            int linear = sampling == GL_LINEAR;
            s->texture[i] = t != NULL ? c->frame_textures[index].name[kind] : c->white;
            s->sampler[i] = t != NULL ? sampler(wrap_index(t->clamp_s, t->mirror_s), wrap_index(t->clamp_t, t->mirror_t),
                                                linear && mips ? 2 : linear, linear, mips && max_aniso > 1.0f,
                                                (kind & RS64_MIPS_GROUND) != 0)
                                      : sampler(2, 2, 0, 0, 0, 0);
        }
        w += 2 * side;
        k->tc[i][0] = ms / w;
        k->tc[i][1] = mt / h;
        k->tc[i][2] = (centre + side + d->picture_s[i] - tile->uls / 4.0f) / w;
        k->tc[i][3] = (centre + d->picture_t[i] - tile->ult / 4.0f) / h;
    }
}

static void blend_state(const Rs64GfxDraw *d, u32 cycle, DrawState *s) {
    u32 l = d->othermode_l;
    u32 a = field(l, 24, 2);
    u32 m = field(l, 20, 2);
    u32 b = field(l, 16, 2);

    if (cycle == G_CYC_FILL || cycle == G_CYC_COPY || !(l & FORCE_BL) || m != G_BL_CLR_MEM) {
        return;
    }
    if (b == G_BL_1MA) {
        s->blend = 1;
        s->blend_src = GL_SRC_ALPHA;
        s->blend_dst = GL_ONE_MINUS_SRC_ALPHA;
    } else if (b == G_BL_1) {
        s->blend = 1;
        s->blend_src = a == G_BL_A_IN ? GL_SRC_ALPHA : GL_ONE;
        s->blend_dst = GL_ONE;
    }
}

static int smooth_cut(const DrawCache *c, const Rs64GfxDraw *d, u32 cycle, const DrawState *s) {
    u32 l = d->othermode_l;

    return c->smooth_cuts && !d->screen_space && cycle != G_CYC_FILL && cycle != G_CYC_COPY &&
           (l & 3) == G_AC_THRESHOLD && (l & Z_CMP) && !s->blend;
}

static void depth_state(const Rs64GfxDraw *d, u32 cycle, int out_h, DrawState *s) {
    u32 l = d->othermode_l;
    int compare = (l & Z_CMP) != 0;
    int update = (l & Z_UPD) != 0;

    if (d->screen_space || cycle == G_CYC_FILL || cycle == G_CYC_COPY || (!compare && !update)) {
        return;
    }
    s->depth = 1;
    s->depth_func = compare ? GL_LEQUAL : GL_ALWAYS;
    s->depth_mask = update;
    if ((l & ZMODE_DEC) == ZMODE_DEC) {
        s->offset = 1;
        s->offset_factor = rs64_gles_decal_factor(out_h);
    }
}

typedef struct {
    float sx;
    float ox;
    float out_w;
    int wide;
    int stretches;
    float zoom;
    float out_h;
    double px_scale, px_offset;
    Rs64ViOutput y;
} Placement;

static void set_enabled(GLenum cap, int *shadow, int on) {
    if (*shadow == on) {
        return;
    }
    if (on) {
        RS64_GL(glEnable)(cap);
    } else {
        RS64_GL(glDisable)(cap);
    }
    *shadow = on;
}

static void set_scissor(const GLint r[4]) {
    set_enabled(GL_SCISSOR_TEST, &sh.scissor_on, 1);
    if (memcmp(sh.scissor, r, sizeof(sh.scissor)) != 0) {
        RS64_GL(glScissor)(r[0], r[1], r[2], r[3]);
        memcpy(sh.scissor, r, sizeof(sh.scissor));
    }
}

static void set_colour_alpha(int on) {
    if (sh.colour_alpha != on) {
        RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, on ? GL_TRUE : GL_FALSE);
        sh.colour_alpha = on;
    }
}

static void set_depth_mask(int on) {
    if (sh.depth_mask != on) {
        RS64_GL(glDepthMask)(on ? GL_TRUE : GL_FALSE);
        sh.depth_mask = on;
    }
}

static void clear_black(const GLint r[4]) {
    set_scissor(r);
    set_colour_alpha(1);
    if (sh.clear_black != 1) {
        RS64_GL(glClearColor)(0, 0, 0, 1);
        sh.clear_black = 1;
    }
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT);
}

const float *rs64_gles_bar_colour;
void (*rs64_gles_frame_hook)(const Rs64GfxFrame *f, int pass);

static void clear_bar(const GLint r[4]) {
    const float *c = rs64_gles_bar_colour;

    if (c == NULL) {
        clear_black(r);
        return;
    }
    set_scissor(r);
    set_colour_alpha(1);
    RS64_GL(glClearColor)(c[0], c[1], c[2], 1);
    sh.clear_black = 0;
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT);
}

static void clip_rows(const Placement *pl, float x0, float x1, float top, float bottom, GLint out[4]) {
    GLint t;
    GLint b;
    int x;
    int w;

    top = top > pl->y.top ? top : pl->y.top;
    bottom = bottom < pl->y.bottom ? bottom : pl->y.bottom;
    t = (GLint)lroundf(top);
    b = (GLint)lroundf(bottom);
    if (b < t) {
        b = t;
    }
    rs64_gles_span(x0, x1, pl->px_scale, pl->px_offset, &x, &w);
    out[0] = x;
    out[1] = (GLint)pl->out_h - b;
    out[2] = w;
    out[3] = b - t;
}

static void scissor(const Rs64GfxDraw *d, const Placement *pl, float fb_w, GLint out[4]) {
    float x0 = d->scissor[0] / 4.0f;
    float x1 = d->scissor[2] / 4.0f;
    int full = d->scissor[2] <= d->scissor[0] || d->scissor[3] <= d->scissor[1];
    int wide = pl->wide || pl->stretches;
    int whole = full || (x0 <= 1.0f && x1 >= fb_w - 1.0f);

    if (wide && whole && (d->wide || d->stretch)) {
        x0 = -pl->ox;
        x1 = fb_w + pl->ox;
    } else if (wide && whole) {
        float half = d->screen_space ? 0.0f : (float)(0.5 / pl->px_scale);
        float side = !picture_triangles(d, 0) ? 0.0f : d->picture_side < pl->ox ? d->picture_side : pl->ox;

        x0 = half - side;
        x1 = fb_w + half + side;
    } else if (full) {
        x0 = 0;
        x1 = fb_w;
    }
    if (full) {
        clip_rows(pl, x0, x1, pl->y.top, pl->y.bottom, out);
        return;
    }
    clip_rows(pl, x0, x1, pl->y.offset + d->scissor[1] / 4.0f * pl->y.scale,
              pl->y.offset + d->scissor[3] / 4.0f * pl->y.scale, out);
}

static void black_sides(const Placement *pl, float fb_w) {
    int x;
    int w;
    GLint out_w = (GLint)pl->out_w;
    GLint h = (GLint)pl->out_h;

    if (!pl->wide) {
        return;
    }
    rs64_gles_span(0, fb_w, pl->px_scale, pl->px_offset, &x, &w);
    if (x > 0) {
        GLint r[4] = {0, 0, x, h};
        clear_bar(r);
    }
    if (x + w < out_w) {
        GLint r[4] = {x + w, 0, out_w - (x + w), h};
        clear_bar(r);
    }
}

static void black_bands(const Placement *pl, int out_w) {
    GLint t = (GLint)lroundf(pl->y.top);
    GLint b = (GLint)lroundf(pl->y.bottom);
    GLint h = (GLint)pl->out_h;

    if (t > 0) {
        GLint r[4] = {0, h - t, out_w, t};
        clear_bar(r);
    }
    if (b < h) {
        GLint r[4] = {0, 0, out_w, h - b};
        clear_bar(r);
    }
}

static int is_depth_fill(const Rs64GfxDraw *d) {
    return d->screen_space && d->texture_count == 0 && d->zimg != 0 && d->cimg == d->zimg;
}

static void depth_fill(const Rs64GfxFrame *f, const Rs64GfxDraw *d, const Placement *pl) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    GLint r[4];
    u32 i;

    for (i = d->first_vertex; i < d->first_vertex + d->vertex_count; i++) {
        const Rs64GfxVertex *v = &f->vertices[i];
        x0 = v->x < x0 ? v->x : x0;
        y0 = v->y < y0 ? v->y : y0;
        x1 = v->x > x1 ? v->x : x1;
        y1 = v->y > y1 ? v->y : y1;
    }
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    clip_rows(pl, x0, x1, pl->y.offset + y0 * pl->y.scale, pl->y.offset + y1 * pl->y.scale, r);
    set_scissor(r);
    set_depth_mask(1);
    if (sh.clear_depth_one != 1) {
        RS64_GL(glClearDepthf)(1.0f);
        sh.clear_depth_one = 1;
    }
    RS64_GL(glClear)(GL_DEPTH_BUFFER_BIT);
}

static int grow(void **p, u32 *cap, u32 need, size_t each) {
    void *grown;

    if (need <= *cap) {
        return 1;
    }
    grown = realloc(*p, need * each);
    if (grown == NULL) {
        return 0;
    }
    *p = grown;
    *cap = need;
    return 1;
}

static u32 add_constants(DrawCache *c, u32 base, u32 *used, u32 stride, const DrawConstants *k) {
    if (*used > base && memcmp(c->staging + *used - stride, k, sizeof(*k)) == 0) {
        return *used - stride;
    }
    memcpy(c->staging + *used, k, sizeof(*k));
    *used += stride;
    return *used - stride;
}

static Placement across_display(const Placement *pl, float fb_w) {
    Placement a = *pl;

    a.sx = pl->out_w / fb_w;
    a.ox = 0.0f;
    a.px_scale = (double)pl->out_w / fb_w;
    a.px_offset = 0.0;
    return a;
}

static GLenum cull_state(const Rs64GfxDraw *d) {
    if (d->model == 0 || !(d->geometry_mode & G_CULL_BACK)) {
        return 0;
    }
    return d->viewport_scale[0] * d->viewport_scale[1] < 0.0f ? GL_FRONT : GL_BACK;
}

static int light_kind(const DrawCache *c, const Rs64GfxDraw *d) {
    int kind;
    int land;
    int lamps;

    if (c->film && d->film) {
        return RS64_FILMED + (c->sun ? RS64_SUNLIT_OBJECT : RS64_SUNLIT_NONE);
    }
    kind = c->sky ? rs64_gles_sky_kind(d) : RS64_SUNLIT_NONE;
    if (kind != RS64_SUNLIT_NONE) {
        return kind;
    }
    kind = c->sun || c->land || c->lamps ? rs64_gles_sunlit(d) : RS64_SUNLIT_NONE;
    lamps = c->lamps && kind == RS64_SUNLIT_OBJECT ? RS64_LAMPLIT : 0;
    land = c->land && kind == RS64_SUNLIT_GROUND ? d->wet ? RS64_LAND_WET : RS64_LAND_DRY : RS64_LAND_NONE;
    return (c->sun ? kind : RS64_SUNLIT_NONE) + land * RS64_SUNLIT_KINDS + lamps;
}

static u32 build_states(DrawCache *c, const Rs64GfxFrame *f, const Placement *picture, float fb_w, float view_w,
                        float fb_h, int out_h, u32 water, u32 domes, u32 models, u32 base, u32 stride) {
    u32 used = base;
    Placement across = across_display(picture, fb_w);
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxDraw *d = &f->draws[i];
        u32 cycle = d->othermode_h & (3u << G_MDSFT_CYCLETYPE);
        DrawState *s = &c->states[i];
        int stretch = d->stretch && picture->stretches;
        const Placement *pl = stretch ? &across : picture;
        DrawConstants k;
        int sharp;

        if ((d->vertex_count == 0 && d->model == 0) || is_depth_fill(d)) {
            continue;
        }
        memset(s, 0, sizeof(*s));
        memset(&k, 0, sizeof(k));
        sharp = d->screen_space && point_filtered(d) && pl->sx > 1.0f;
        blend_state(d, cycle, s);
        s->smooth = (u32)smooth_cut(c, d, cycle, s);
        s->program = rs64_gles_program(d, sharp, (int)s->smooth, light_kind(c, d))->program;
        colour(k.prim, d->prim_color);
        soften(k.prim, f, d);
        colour(k.env, d->env_color);
        colour(k.fog, d->fog_color);
        colour(k.blend, d->blend_color);
        k.lod = d->water != RS64_WATER_N64 ? d->water_mix : d->prim_lod_frac / 255.0f;
        k.screen = d->screen_space ? 1 : 0;
        k.far_sky = rs64_gfx_at_far_plane(d);
        memcpy(k.vp_scale, d->viewport_scale, sizeof(k.vp_scale));
        memcpy(k.vp_trans, d->viewport_trans, sizeof(k.vp_trans));
        k.fb[0] = stretch ? fb_w : view_w;
        k.fb[1] = fb_h;
        k.xoff = pl->ox + d->x_shift;
        k.ymap[0] = pl->y.scale / out_h;
        k.ymap[1] = pl->y.offset / out_h;
        texture_state(c, f, d, sharp, s, &k);
        depth_state(d, cycle, (int)lroundf(out_h * pl->zoom), s);
        scissor(d, pl, fb_w, s->scissor);
        s->constants = add_constants(c, base, &used, stride, &k);
        s->water = d->water == RS64_WATER_REAL ? water + d->water_view * WATER_STRIDE(ubo_align) : 0;
        if (d->dome != 0) {
            s->dome = domes + (d->dome - 1u) * DOME_STRIDE(ubo_align);
            s->blend_src = GL_ONE;
        }
        s->model = d->model != 0 ? models + (d->model - 1) * MODEL_STRIDE(ubo_align) : 0;
        s->cull = cull_state(d);
    }
    return used;
}

static void forget_state(const DrawCache *c) {
    memset(&sh, 0xFF, sizeof(sh));
    sh.vao = c->vao[c->ring];
    sh.cull = 0;
}

static void use_vao(GLuint vao) {
    if (sh.vao != vao) {
        RS64_GL(glBindVertexArray)(vao);
        sh.vao = vao;
    }
}

static void leave_models(const DrawCache *c) {
    use_vao(c->vao[c->ring]);
    set_enabled(GL_CULL_FACE, &sh.cull, 0);
}

static void apply_state(const DrawCache *c, const DrawState *s) {
    u32 i;

    if (sh.program != s->program) {
        RS64_GL(glUseProgram)(s->program);
        rs64_perf_count(RS64_PERF_PROGRAM_CHANGES, 1);
        sh.program = s->program;
    }
    if (sh.constants != s->constants) {
        RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_DRAW_BLOCK, c->vbo[c->ring], (GLintptr)s->constants,
                                   (GLsizeiptr)sizeof(DrawConstants));
        sh.constants = s->constants;
    }
    if (s->water != 0 && sh.water != s->water) {
        RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_WATER_BLOCK, c->vbo[c->ring], (GLintptr)s->water,
                                   (GLsizeiptr)sizeof(Rs64WaterConstants));
        sh.water = s->water;
    }
    if (s->dome != 0 && sh.dome != s->dome) {
        RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_DOME_BLOCK, c->vbo[c->ring], (GLintptr)s->dome,
                                   (GLsizeiptr)sizeof(Rs64DomeConstants));
        sh.dome = s->dome;
    }
    set_enabled(GL_CULL_FACE, &sh.cull, s->cull != 0);
    if (s->cull != 0 && sh.cull_face != s->cull) {
        RS64_GL(glCullFace)(s->cull);
        sh.cull_face = s->cull;
    }
    for (i = 0; i < s->units; i++) {
        if (sh.texture[i] != s->texture[i]) {
            if (sh.active != GL_TEXTURE0 + i) {
                RS64_GL(glActiveTexture)(GL_TEXTURE0 + i);
                sh.active = GL_TEXTURE0 + i;
            }
            RS64_GL(glBindTexture)(GL_TEXTURE_2D, s->texture[i]);
            sh.texture[i] = s->texture[i];
        }
        if (sh.sampler[i] != s->sampler[i]) {
            RS64_GL(glBindSampler)(i, s->sampler[i]);
            sh.sampler[i] = s->sampler[i];
        }
    }
    set_enabled(GL_BLEND, &sh.blend, (int)s->blend);
    set_enabled(GL_SAMPLE_ALPHA_TO_COVERAGE, &sh.smooth, (int)s->smooth);
    if (s->blend && (sh.blend_src != s->blend_src || sh.blend_dst != s->blend_dst)) {
        RS64_GL(glBlendFunc)(s->blend_src, s->blend_dst);
        sh.blend_src = s->blend_src;
        sh.blend_dst = s->blend_dst;
    }
    set_enabled(GL_DEPTH_TEST, &sh.depth, (int)s->depth);
    if (s->depth) {
        if (sh.depth_func != s->depth_func) {
            RS64_GL(glDepthFunc)(s->depth_func);
            sh.depth_func = s->depth_func;
        }
        set_depth_mask((int)s->depth_mask);
        set_enabled(GL_POLYGON_OFFSET_FILL, &sh.offset, (int)s->offset);
        if (s->offset && sh.offset_factor != s->offset_factor) {
            RS64_GL(glPolygonOffset)(s->offset_factor, -1.0f);
            sh.offset_factor = s->offset_factor;
        }
    }
    set_scissor(s->scissor);
    set_colour_alpha(0);
}

static void submit(const DrawCache *c, const DrawState *s, u32 first, u32 count) {
    if (s == NULL) {
        return;
    }
    use_vao(c->vao[c->ring]);
    apply_state(c, s);
    RS64_GL(glDrawArrays)(GL_TRIANGLES, (GLint)first, (GLsizei)count);
    rs64_perf_count(RS64_PERF_DRAWS, 1);
    rs64_perf_count(RS64_PERF_VERTICES, count);
}

static void submit_model(const DrawCache *c, const DrawState *s, const Rs64GfxModelView *m) {
    GLuint vao = rs64_gles_model_vao(m->model);

    if (vao == 0) {
        return;
    }
    use_vao(vao);
    apply_state(c, s);
    if (sh.model != s->model) {
        RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_MODEL_BLOCK, c->vbo[c->ring], (GLintptr)s->model,
                                   (GLsizeiptr)sizeof(Rs64ModelConstants));
        sh.model = s->model;
    }
    RS64_GL(glDrawElements)(GL_TRIANGLES, (GLsizei)m->index_count, GL_UNSIGNED_SHORT,
                            (void *)(m->first_index * sizeof(u16)));
    rs64_perf_count(RS64_PERF_DRAWS, 1);
    rs64_perf_count(RS64_PERF_VERTICES, m->index_count);
}

static void draw_shell(const DrawCache *c, const DrawState *ground, int alone) {
    DrawState s = *ground;

    s.program = sh.program;
    s.units = 0;
    s.cull = 0;
    s.blend = 0;
    s.smooth = 0;
    s.depth = 1;
    s.depth_func = GL_LEQUAL;
    s.depth_mask = 1;
    s.offset = 0;
    apply_state(c, &s);
    rs64_gles_trench_draw(alone);
    sh.clear_depth_one = 1;
    sh.program = (GLuint)-1;
    sh.vao = (GLuint)-1;
}

static void finish_frame(const DrawCache *c) {
    u32 i;

    leave_models(c);
    set_enabled(GL_SCISSOR_TEST, &sh.scissor_on, 0);
    set_enabled(GL_SAMPLE_ALPHA_TO_COVERAGE, &sh.smooth, 0);
    set_colour_alpha(0);
    for (i = 0; i < 2; i++) {
        if (sh.sampler[i] != 0 && sh.sampler[i] != (GLuint)-1) {
            RS64_GL(glBindSampler)(i, 0);
        }
    }
    if (sh.active != GL_TEXTURE0 && sh.active != (GLenum)-1) {
        RS64_GL(glActiveTexture)(GL_TEXTURE0);
    }
}

static void grade_scene(const DrawCache *c, const Rs64Grade *g, GLuint fbo, int out_w, int out_h) {
    rs64_gles_grade(g, fbo, out_w, out_h);
    RS64_GL(glBindVertexArray)(c->vao[c->ring]);
    forget_state(c);
}

static int shines(const DrawCache *c, const Rs64GfxFrame *f, u32 i) {
    return (f->draws[i].vertex_count != 0 || f->draws[i].model != 0) && !is_depth_fill(&f->draws[i]) && c->states[i].blend &&
           rs64_gfx_shines(&f->draws[i]);
}

static int anything_shines(const DrawCache *c, const Rs64GfxFrame *f) {
    u32 i;

    for (i = 0; i < f->scene_end; i++) {
        if (shines(c, f, i)) {
            return 1;
        }
    }
    return 0;
}

static void shrink_scissor(GLint r[4], int out_w, int out_h, int w, int h) {
    GLint x = r[0] * w / out_w;
    GLint y = r[1] * h / out_h;

    r[2] = ((r[0] + r[2]) * w + out_w - 1) / out_w - x;
    r[3] = ((r[1] + r[3]) * h + out_h - 1) / out_h - y;
    r[0] = x;
    r[1] = y;
}

static int same_place(const DrawCache *c, const DrawState *a, const DrawState *b) {
    const DrawConstants *x = (const DrawConstants *)(c->staging + a->constants);
    const DrawConstants *y = (const DrawConstants *)(c->staging + b->constants);

    return memcmp(x->vp_scale, y->vp_scale, sizeof(x->vp_scale)) == 0 &&
           memcmp(x->vp_trans, y->vp_trans, sizeof(x->vp_trans)) == 0 && memcmp(x->fb, y->fb, sizeof(x->fb)) == 0 &&
           memcmp(x->ymap, y->ymap, sizeof(x->ymap)) == 0 && x->xoff == y->xoff && x->screen == y->screen &&
           x->far_sky == y->far_sky;
}

static void only_shape(const DrawCache *c, DrawState *s, const DrawState *held, GLuint solid) {
    s->program = solid;
    s->units = 0;
    memset(s->texture, 0, sizeof(s->texture));
    memset(s->sampler, 0, sizeof(s->sampler));
    s->water = 0;
    if (held != NULL && same_place(c, held, s)) {
        s->constants = held->constants;
    }
}

static void draw_lights(const DrawCache *c, const Rs64GfxFrame *f, int out_w, int out_h, int w, int h) {
    DrawState held;
    GLuint solid = rs64_gles_solid_program()->program;
    u32 first = 0;
    u32 count = 0;
    u32 i;

    for (i = 0; i < f->scene_end; i++) {
        const Rs64GfxDraw *d = &f->draws[i];
        DrawState s;

        if (d->vertex_count == 0 && d->model == 0) {
            continue;
        }
        if (is_depth_fill(d)) {
            submit(c, count != 0 ? &held : NULL, first, count);
            count = 0;
            set_enabled(GL_SCISSOR_TEST, &sh.scissor_on, 0);
            set_depth_mask(1);
            RS64_GL(glClear)(GL_DEPTH_BUFFER_BIT);
            continue;
        }
        s = c->states[i];
        if (!shines(c, f, i)) {
            if (!s.depth || !s.depth_mask) {
                continue;
            }
            s.blend = 1;
            s.blend_src = GL_ZERO;
            s.blend_dst = GL_ZERO;
            if (d->model == 0 && !rs64_gles_has_holes(d, (int)s.smooth)) {
                only_shape(c, &s, count != 0 ? &held : NULL, solid);
            }
        }
        shrink_scissor(s.scissor, out_w, out_h, w, h);
        if (d->model != 0) {
            submit(c, count != 0 ? &held : NULL, first, count);
            count = 0;
            submit_model(c, &s, &f->models[d->model - 1]);
            continue;
        }
        if (count != 0 && d->first_vertex == first + count && memcmp(&held, &s, sizeof(s)) == 0) {
            count += d->vertex_count;
            continue;
        }
        submit(c, count != 0 ? &held : NULL, first, count);
        held = s;
        first = d->first_vertex;
        count = d->vertex_count;
    }
    submit(c, count != 0 ? &held : NULL, first, count);
    leave_models(c);
}

static void glow_scene(const DrawCache *c, const Rs64GfxFrame *f, int strength, GLuint fbo, int out_w, int out_h) {
    int w;
    int h;

    if (!anything_shines(c, f)) {
        return;
    }
    if (rs64_gles_glow_begin(out_w, out_h, &w, &h)) {
        forget_state(c);
        draw_lights(c, f, out_w, out_h, w, h);
        rs64_gles_glow_end(strength, fbo, out_w, out_h);
    }
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glViewport)(0, 0, out_w, out_h);
    RS64_GL(glBindVertexArray)(c->vao[c->ring]);
    forget_state(c);
}

static void finish_scene(const DrawCache *c, const Rs64GfxFrame *f, const Rs64Grade *g, int glow, GLuint fbo, int out_w,
                         int out_h) {
    leave_models(c);
    if (glow != RS64_GLOW_OFF) {
        glow_scene(c, f, glow, fbo, out_w, out_h);
    }
    if (g != NULL) {
        grade_scene(c, g, fbo, out_w, out_h);
    }
}

static void draw_model_caster(const DrawCache *c, const Rs64GfxModelView *m, u32 constants) {
    GLuint vao = rs64_gles_model_vao(m->model);

    if (vao == 0) {
        return;
    }
    RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_MODEL_BLOCK, c->vbo[c->ring], (GLintptr)constants,
                               (GLsizeiptr)sizeof(Rs64ModelConstants));
    RS64_GL(glBindVertexArray)(vao);
    RS64_GL(glDrawElements)(GL_TRIANGLES, (GLsizei)m->index_count, GL_UNSIGNED_SHORT,
                            (void *)(m->first_index * sizeof(u16)));
    RS64_GL(glBindVertexArray)(c->vao[c->ring]);
}

static void draw_casters(const DrawCache *c, const Rs64GfxFrame *f, u32 models) {
    u32 i;

    for (i = 0; i < f->cast_count; i++) {
        const Rs64GfxDraw *d = &f->casts[i];
        DrawState s;
        DrawConstants k;
        int ready;

        if (d->texture_count > 0) {
            texture_state(c, f, d, 0, &s, &k);
            ready = rs64_gles_sun_cut(d->model != 0, k.tc[0], s.texture[0], s.sampler[0]);
        } else {
            ready = rs64_gles_sun_cut(d->model != 0, NULL, 0, 0);
        }
        if (!ready) {
            continue;
        }
        if (d->model != 0) {
            draw_model_caster(c, &f->models[d->model - 1], models + (d->model - 1) * MODEL_STRIDE(ubo_align));
        } else {
            RS64_GL(glDrawArrays)(GL_TRIANGLES, (GLint)(f->vertex_count + d->first_vertex), (GLsizei)d->vertex_count);
        }
        rs64_perf_count(RS64_PERF_DRAWS, 1);
    }
}

static void draw_sun_maps(const DrawCache *c, const Rs64GfxFrame *f, u32 constants, u32 models) {
    int map;

    RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_SUN_BLOCK, c->vbo[c->ring], (GLintptr)constants,
                               (GLsizeiptr)sizeof(Rs64SunConstants));
    for (map = 0; map < RS64_GLES_SUN_MAPS; map++) {
        rs64_gles_sun_map(map);
        draw_casters(c, f, models);
    }
    rs64_gles_sun_end();
}

static void drop_depth(void) {
    static const GLenum depth = GL_DEPTH_ATTACHMENT;

    RS64_GL(glInvalidateFramebuffer)(GL_FRAMEBUFFER, 1, &depth);
    rs64_perf_count(RS64_PERF_TILE_DISCARDS, 1);
}

static void draw_into(DrawCache *c, const Rs64GfxFrame *f, GLuint fbo, int out_w, int out_h, int mode) {
    float fb_w = f->width != 0 ? (float)f->width : DEFAULT_WIDTH;
    float fb_h = f->height != 0 ? (float)f->height : DEFAULT_HEIGHT;
    u32 stride;
    const DrawState *pending = NULL;
    u32 pending_first = 0;
    u32 pending_count = 0;
    u32 vertex_bytes = f->vertex_count * (u32)sizeof(Rs64GfxVertex);
    u32 cast_bytes;
    u32 water;
    u32 domes;
    u32 sun;
    u32 models;
    u32 base;
    u32 used;
    Placement pl;
    float view_w;
    float zoom;
    int shell;
    int wrote = 0;
    int wide;
    int marked = mode == RS64_PASS_TOP && f->scene_end != 0;
    const Rs64Grade *grade =
        marked && __atomic_load_n(&grading_on, __ATOMIC_RELAXED) ? rs64_grade_for(f->scene_look) : NULL;
    int glow = marked ? __atomic_load_n(&glow_strength, __ATOMIC_RELAXED) : RS64_GLOW_OFF;
    int finish = grade != NULL || glow != RS64_GLOW_OFF;
    u32 i;

    if (rs64_gles_frame_hook != NULL) {
        rs64_gles_frame_hook(f, mode);
    }
    setup(c);
    c->sky = mode == RS64_PASS_TOP && rs64_gles_sky_begin(f, out_h);
    c->land = mode == RS64_PASS_TOP && __atomic_load_n(&land_on, __ATOMIC_RELAXED) && f->sun.on && rs64_gles_land_begin();
    c->hills = mode == RS64_PASS_TOP && __atomic_load_n(&hills_on, __ATOMIC_RELAXED) && f->sun.on == RS64_SUN_FULL &&
               rs64_gles_hills_begin(f->sun.towards);
    c->sun = mode == RS64_PASS_TOP && f->sun.on == RS64_SUN_FULL && (f->cast_count != 0 || c->hills) && rs64_gles_sun_begin();
    c->lamps = mode == RS64_PASS_TOP && f->sun.on && f->lamp_count != 0;
    c->film = mode == RS64_PASS_TOP && rs64_gles_trench_begin(f, max_aniso) && rs64_gles_trench_program(c->sun);
    shell = c->film;
    grade = grade != NULL && c->film ? rs64_grade_film() : grade;
    cast_bytes = c->sun ? f->cast_vertex_count * (u32)sizeof(Rs64GfxVertex) : 0;
    stride = ALIGNED(sizeof(DrawConstants), ubo_align);
    water = ALIGNED(vertex_bytes + cast_bytes, ubo_align);
    domes = water + f->water_view_count * WATER_STRIDE(ubo_align);
    sun = domes + f->dome_count * DOME_STRIDE(ubo_align);
    models = sun + (c->sun || c->sky || c->land || c->lamps || c->film ? ALIGNED(sizeof(Rs64SunConstants), ubo_align) : 0);
    base = models + f->model_count * MODEL_STRIDE(ubo_align);
    c->frame_number++;
    wide = mode == RS64_PASS_TOP ? __atomic_load_n(&widescreen_on, __ATOMIC_RELAXED) : 0;
    zoom = wide ? rs64_vi_place_zoom(&f->vi, out_w, out_h, f->area) : 1.0f;
    view_w = rs64_gles_virtual_width(fb_w, out_w, out_h, wide, zoom);
    pl.zoom = zoom;
    pl.wide = view_w > fb_w;
    pl.stretches = rs64_gles_virtual_width(fb_w, out_w, out_h, wide, 1.0f) > fb_w;
    pl.ox = (view_w - fb_w) / 2.0f;
    pl.sx = out_w / view_w;
    rs64_gles_columns(fb_w, out_w, out_h, wide, zoom, &pl.px_scale, &pl.px_offset);
    pl.out_w = (float)out_w;
    pl.out_h = (float)out_h;
    if (f->vi.valid) {
        rs64_vi_place_output(&f->vi, out_h, zoom, &pl.y);
    } else {
        pl.y.offset = 0;
        pl.y.scale = out_h / fb_h;
        pl.y.top = 0;
        pl.y.bottom = (float)out_h;
    }
    c->smooth_cuts = mode == RS64_PASS_TOP && rs64_gles_msaa_on();
    c->sharp_textures = mode == RS64_PASS_TOP && __atomic_load_n(&sharp_textures_on, __ATOMIC_RELAXED);
    rs64_perf_begin(RS64_PERF_TEXTURE);
    upload_frame_textures(c, f);
    rs64_perf_end(RS64_PERF_TEXTURE);
    rs64_gles_models_ready(f);
    if (!grow((void **)&c->states, &c->state_cap, f->draw_count, sizeof(*c->states)) ||
        !grow((void **)&c->staging, &c->staging_cap, base + f->draw_count * stride, 1)) {
        return;
    }
    used = build_states(c, f, &pl, fb_w, view_w, fb_h, out_h, water, domes, models, base, stride);
    for (i = 0; i < f->water_view_count; i++) {
        rs64_gles_water_constants(&f->water_views[i], (Rs64WaterConstants *)(c->staging + water + i * WATER_STRIDE(ubo_align)));
    }
    for (i = 0; i < f->dome_count; i++) {
        rs64_gles_dome_constants(&f->domes[i], (Rs64DomeConstants *)(c->staging + domes + i * DOME_STRIDE(ubo_align)));
    }
    for (i = 0; i < f->model_count; i++) {
        rs64_gles_model_constants(&f->models[i], (Rs64ModelConstants *)(c->staging + models + i * MODEL_STRIDE(ubo_align)));
    }
    if (vertex_bytes != 0) {
        memcpy(c->staging, f->vertices, vertex_bytes);
    }
    if (c->sun) {
        memcpy(c->staging + vertex_bytes, f->cast_vertices, cast_bytes);
    }
    if (c->sun || c->sky || c->land || c->lamps || c->film) {
        rs64_gles_sun_constants(&f->sun, (Rs64SunConstants *)(c->staging + sun));
        rs64_gles_land_constants((Rs64SunConstants *)(c->staging + sun));
        rs64_gles_lamp_constants(f, (Rs64SunConstants *)(c->staging + sun));
        if (c->hills) {
            rs64_gles_hills_constants((Rs64SunConstants *)(c->staging + sun));
        }
        if (c->film) {
            rs64_gles_trench_constants((Rs64SunConstants *)(c->staging + sun));
        }
    }
    c->ring = (c->ring + 1) % RING;
    RS64_GL(glBindVertexArray)(c->vao[c->ring]);
    RS64_GL(glBindBuffer)(GL_ARRAY_BUFFER, c->vbo[c->ring]);
    RS64_GL(glBufferData)(GL_ARRAY_BUFFER, (GLsizeiptr)used, c->staging, GL_STREAM_DRAW);
    if (c->sky || c->land || c->lamps || c->film) {
        RS64_GL(glBindBufferRange)(GL_UNIFORM_BUFFER, RS64_GLES_SUN_BLOCK, c->vbo[c->ring], (GLintptr)sun,
                                   (GLsizeiptr)sizeof(Rs64SunConstants));
    }
    if (c->sun) {
        draw_sun_maps(c, f, sun, models);
    }

    forget_state(c);
    if (mode != RS64_PASS_OVER) {
        RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    }
    RS64_GL(glViewport)(0, 0, out_w, out_h);
    if (mode == RS64_PASS_TARGET) {
        set_enabled(GL_SCISSOR_TEST, &sh.scissor_on, 0);
        set_colour_alpha(1);
        RS64_GL(glClearColor)(0, 0, 0, 1);
        sh.clear_black = 1;
        RS64_GL(glClearDepthf)(1.0f);
        sh.clear_depth_one = 1;
        set_depth_mask(1);
        RS64_GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    if (finish) {
        const GLint whole[4] = {0, 0, out_w, out_h};
        clear_black(whole);
    }
    black_bands(&pl, out_w);
    black_sides(&pl, fb_w);

    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxDraw *d = &f->draws[i];
        const DrawState *s = &c->states[i];

        if (finish && i == f->scene_end) {
            submit(c, pending, pending_first, pending_count);
            pending = NULL;
            finish_scene(c, f, grade, glow, fbo, out_w, out_h);
        }
        if (d->model != 0) {
            submit(c, pending, pending_first, pending_count);
            pending = NULL;
            wrote |= s->depth_mask && !rs64_gfx_at_far_plane(d);
            submit_model(c, s, &f->models[d->model - 1]);
            continue;
        }
        if (d->vertex_count == 0) {
            continue;
        }
        if (c->film && d->terrain) {
            submit(c, pending, pending_first, pending_count);
            pending = NULL;
            if (shell) {
                draw_shell(c, s, !wrote);
                shell = 0;
            }
            continue;
        }
        if (is_depth_fill(d)) {
            submit(c, pending, pending_first, pending_count);
            pending = NULL;
            depth_fill(f, d, &pl);
            wrote = 0;
            continue;
        }
        wrote |= s->depth_mask && !rs64_gfx_at_far_plane(d);
        if (pending != NULL && d->first_vertex == pending_first + pending_count &&
            memcmp(pending, s, sizeof(*s)) == 0) {
            pending_count += d->vertex_count;
            continue;
        }
        submit(c, pending, pending_first, pending_count);
        pending = s;
        pending_first = d->first_vertex;
        pending_count = d->vertex_count;
    }
    submit(c, pending, pending_first, pending_count);
    if (finish && f->scene_end == f->draw_count) {
        finish_scene(c, f, grade, glow, fbo, out_w, out_h);
    }
    finish_frame(c);
    if (c->sun) {
        rs64_gles_sun_unbind();
    }
    if (c->sky) {
        rs64_gles_sky_unbind();
    }
    if (c->land) {
        rs64_gles_land_unbind();
    }
    if (c->hills) {
        rs64_gles_hills_unbind();
    }
    if (c->film) {
        rs64_gles_trench_unbind();
    }
    if (mode == RS64_PASS_TARGET) {
        drop_depth();
    }
    if (mode == RS64_PASS_TOP) {
        rs64_gles_msaa_resolve();
        rs64_gles_supersample_resolve();
    }
}

void rs64_gles_draw_frame(const Rs64GfxFrame *f) {
    int out_w;
    int out_h;

    rs64_perf_begin(RS64_PERF_GL_SUBMIT);
    rs64_gles_gpu_timer_begin();
    rs64_gles_draw_size(&out_w, &out_h);
    draw_into(&top, f, rs64_gles_draw_framebuffer(), out_w, out_h, RS64_PASS_TOP);
    rs64_gles_gpu_timer_end();
    rs64_perf_end(RS64_PERF_GL_SUBMIT);
}

void rs64_gles_draw_frame_over(const Rs64GfxFrame *f, int out_w, int out_h) {
    draw_into(&over, f, 0, out_w, out_h, RS64_PASS_OVER);
}

typedef struct {
    GLint read, draw;
} Bindings;

static Bindings save_bindings(void) {
    Bindings b = {0, 0};
    RS64_GL(glGetIntegerv)(GL_READ_FRAMEBUFFER_BINDING, &b.read);
    RS64_GL(glGetIntegerv)(GL_DRAW_FRAMEBUFFER_BINDING, &b.draw);
    return b;
}

static void restore_bindings(Bindings b) {
    RS64_GL(glBindFramebuffer)(GL_READ_FRAMEBUFFER, (GLuint)b.read);
    RS64_GL(glBindFramebuffer)(GL_DRAW_FRAMEBUFFER, (GLuint)b.draw);
}

static int make_target_objects(Rs64GlesTarget *t) {
    Bindings bound = save_bindings();
    GLenum status;

    free(t->cache.textures);
    t->cache.textures = NULL;
    t->cache.texture_cap = 0;
    t->cache.texture_count = 0;
    memset(t->cache.vao, 0, sizeof(t->cache.vao));
    memset(t->cache.vbo, 0, sizeof(t->cache.vbo));
    t->cache.white = 0;
    RS64_GL(glGenFramebuffers)(1, &t->fbo);
    RS64_GL(glGenRenderbuffers)(1, &t->colour);
    RS64_GL(glGenRenderbuffers)(1, &t->depth);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, t->colour);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_RGBA8, t->width, t->height);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, t->depth);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, t->width, t->height);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, t->fbo);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->colour);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t->depth);
    status = RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER);
    restore_bindings(bound);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        RS64_GL(glDeleteFramebuffers)(1, &t->fbo);
        RS64_GL(glDeleteRenderbuffers)(1, &t->colour);
        RS64_GL(glDeleteRenderbuffers)(1, &t->depth);
        t->fbo = 0;
        t->colour = 0;
        t->depth = 0;
        return 0;
    }
    t->generation = rs64_gles_generation();
    return 1;
}

static void delete_target_objects(Rs64GlesTarget *t) {
    u32 i;

    if (t->generation != rs64_gles_generation()) {
        return;
    }
    for (i = 0; i < t->cache.texture_cap; i++) {
        if (t->cache.textures[i].name != 0) {
            RS64_GL(glDeleteTextures)(1, &t->cache.textures[i].name);
        }
    }
    if (t->cache.white != 0) {
        RS64_GL(glDeleteTextures)(1, &t->cache.white);
    }
    if (t->cache.vbo[0] != 0) {
        RS64_GL(glDeleteBuffers)(RING, t->cache.vbo);
    }
    if (t->cache.vao[0] != 0) {
        RS64_GL(glDeleteVertexArrays)(RING, t->cache.vao);
    }
    RS64_GL(glDeleteFramebuffers)(1, &t->fbo);
    RS64_GL(glDeleteRenderbuffers)(1, &t->colour);
    RS64_GL(glDeleteRenderbuffers)(1, &t->depth);
}

Rs64GlesTarget *rs64_gles_target_create(int width, int height) {
    Rs64GlesTarget *t;

    if (width <= 0 || height <= 0) {
        return NULL;
    }
    t = calloc(1, sizeof(*t));
    if (t == NULL) {
        return NULL;
    }
    t->width = width;
    t->height = height;
    if (!make_target_objects(t)) {
        rs64_gles_target_destroy(t);
        return NULL;
    }
    return t;
}

void rs64_gles_target_destroy(Rs64GlesTarget *t) {
    if (t == NULL) {
        return;
    }
    delete_target_objects(t);
    free(t->cache.textures);
    free(t->cache.frame_textures);
    free(t->cache.states);
    free(t->cache.staging);
    free(t);
}

void rs64_gles_draw_frame_to(Rs64GlesTarget *t, const Rs64GfxFrame *f) {
    Bindings fbo;
    GLint vao = 0, buffer = 0, program = 0;
    GLint viewport[4];

    if (t == NULL) {
        return;
    }
    if (t->generation != rs64_gles_generation() && !make_target_objects(t)) {
        return;
    }
    fbo = save_bindings();
    RS64_GL(glGetIntegerv)(GL_VERTEX_ARRAY_BINDING, &vao);
    RS64_GL(glGetIntegerv)(GL_ARRAY_BUFFER_BINDING, &buffer);
    RS64_GL(glGetIntegerv)(GL_CURRENT_PROGRAM, &program);
    RS64_GL(glGetIntegerv)(GL_VIEWPORT, viewport);
    draw_into(&t->cache, f, t->fbo, t->width, t->height, RS64_PASS_TARGET);
    restore_bindings(fbo);
    RS64_GL(glBindVertexArray)((GLuint)vao);
    RS64_GL(glBindBuffer)(GL_ARRAY_BUFFER, (GLuint)buffer);
    RS64_GL(glUseProgram)((GLuint)program);
    RS64_GL(glViewport)(viewport[0], viewport[1], viewport[2], viewport[3]);
}

void rs64_gles_target_read_rgba(Rs64GlesTarget *t, u8 *out) {
    size_t row = (size_t)t->width * 4;
    u8 *flipped = malloc(row * t->height);
    Bindings fbo;
    int y;

    if (flipped == NULL) {
        return;
    }
    fbo = save_bindings();
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, t->fbo);
    RS64_GL(glPixelStorei)(GL_PACK_ALIGNMENT, 1);
    RS64_GL(glReadPixels)(0, 0, t->width, t->height, GL_RGBA, GL_UNSIGNED_BYTE, flipped);
    restore_bindings(fbo);
    for (y = 0; y < t->height; y++) {
        memcpy(out + (size_t)y * row, flipped + (size_t)(t->height - 1 - y) * row, row);
    }
    free(flipped);
}

unsigned int rs64_gles_target_framebuffer(const Rs64GlesTarget *t) {
    return t != NULL ? t->fbo : 0;
}

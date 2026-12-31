#include <pthread.h>
#include <stddef.h>

#include "font.h"
#include "main/display_list_builder.h"
#include "main/texture_loader.h"
#include "zlib/zlib.h"

#include "../byte_order.h"
#include "../gfx/gfx.h"
#include "../os/os_internal.h"
#include "art.h"
#include "../hash.h"

void *malloc(size_t size);
void *calloc(size_t count, size_t size);
void free(void *p);

extern struct TextureDataSlot *gTextureDataSlots;
extern u16 **gTextureTluts;
extern u16 gTextureSlotCount;
extern u16 gTextureTlutSlotCount;

s32 inflateInit_(z_stream *z, const char *version, s32 stream_size);
s32 inflate(z_stream *z, s32 flush);
s32 inflateEnd(z_stream *z);

#define DATA_BLOB 0x144340u
#define MANIFEST_ENTRY 0x20u
#define MAX_IMAGES 64
#define MAX_GLYPHS 0x40

enum { ZLIB_OK = 0, ZLIB_STREAM_END = 1 };

typedef struct {
    u16 id;
    u16 width, height;
    u64 key;
    u32 *rgba;
    Rs64BottomPackPart pack;
} CachedImage;

typedef struct {
    u16 width, height;
    u32 *rgba;
} Glyph;

typedef struct {
    int state;
    Glyph glyph[MAX_GLYPHS];
} FontArt;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static CachedImage images[MAX_IMAGES];
static u32 image_next;
static u32 art_version;
static FontArt fonts[RS64_FONT_COUNT];
static const int game_font_ids[RS64_FONT_COUNT] = {0, 4, 8};

static int describe(const struct TextureDataSlot *t, Rs64GfxImage *img) {
    u32 w = t->width;
    u16 f = t->format;

    img->width = t->width;
    img->height = t->height;
    img->tlut = NULL;
    img->tlut_type = G_TT_NONE;
    img->swap_odd_rows = 1;
    switch (f & 0x3F) {
        case 1:
            img->fmt = G_IM_FMT_CI;
            img->siz = G_IM_SIZ_4b;
            img->line = ((w + 15) & ~15u) / 2;
            break;
        case 2:
            img->fmt = G_IM_FMT_CI;
            img->siz = G_IM_SIZ_8b;
            img->line = (w + 7) & ~7u;
            break;
        case 3:
            img->fmt = G_IM_FMT_RGBA;
            img->siz = G_IM_SIZ_16b;
            img->line = ((w + 3) & ~3u) * 2;
            break;
        case 4:
            img->fmt = G_IM_FMT_RGBA;
            img->siz = G_IM_SIZ_32b;
            img->line = ((w + 3) & ~3u) * 4;
            break;
        case 5:
            img->fmt = (f & 0xC000) ? G_IM_FMT_IA : G_IM_FMT_I;
            img->siz = (f & 0xC000) ? G_IM_SIZ_8b : G_IM_SIZ_4b;
            img->line = (f & 0xC000) ? (w + 7) & ~7u : ((w + 15) & ~15u) / 2;
            break;
        case 6:
            img->fmt = (f & 0xC000) ? G_IM_FMT_IA : G_IM_FMT_I;
            img->siz = (f & 0xC000) ? G_IM_SIZ_16b : G_IM_SIZ_8b;
            img->line = (f & 0xC000) ? ((w + 3) & ~3u) * 2 : (w + 7) & ~7u;
            break;
        default:
            return 0;
    }
    return 1;
}

static CachedImage *cached(u16 texture_id) {
    u32 i;
    for (i = 0; i < MAX_IMAGES; i++) {
        if (images[i].rgba != NULL && images[i].id == texture_id) {
            return &images[i];
        }
    }
    return NULL;
}

static void forget(u16 texture_id) {
    CachedImage *slot;

    pthread_mutex_lock(&lock);
    slot = cached(texture_id);
    if (slot != NULL) {
        free(slot->rgba);
        slot->rgba = NULL;
        art_version++;
    }
    pthread_mutex_unlock(&lock);
}

static Rs64BottomPackPart pack_part(const void *texels) {
    Rs64BottomPackPart pack;
    Rs64GfxPicturePart part = {0};

    __builtin_memset(&pack, 0, sizeof(pack));
    if (rs64_gfx_texture_addr_key((u32)(uintptr_t)texels, pack.key, sizeof(pack.key), &part)) {
        pack.y = part.y;
        pack.sheet_height = part.height;
    }
    return pack;
}

static void prepare_one(u16 texture_id) {
    Rs64BottomPackPart pack;
    const struct TextureDataSlot *t;
    Rs64GfxImage img;
    CachedImage *slot;
    size_t tlut_bytes = 0;
    u64 key;
    u32 *rgba;
    int fresh;

    if (texture_id == 0xFFFF) {
        return;
    }
    if (gMaterialSlots == NULL || gTextureDataSlots == NULL || texture_id >= gFrameRenderState.nMats ||
        !(gMaterialSlots[texture_id].material_type & 1) || gMaterialSlots[texture_id].textureSlot >= gTextureSlotCount) {
        forget(texture_id);
        return;
    }
    t = &gTextureDataSlots[gMaterialSlots[texture_id].textureSlot];
    if (t->format == 0 || t->texture_data == NULL || t->width == 0 || t->height == 0 || !describe(t, &img)) {
        forget(texture_id);
        return;
    }
    img.texels = t->texture_data;
    if (img.fmt == G_IM_FMT_CI) {
        if (gTextureTluts == NULL || t->tlutSlot >= gTextureTlutSlotCount || gTextureTluts[t->tlutSlot] == NULL) {
            forget(texture_id);
            return;
        }
        img.tlut = (const u8 *)gTextureTluts[t->tlutSlot];
        img.tlut_type = G_TT_RGBA16;
        tlut_bytes = img.siz == G_IM_SIZ_4b ? 16 * 2 : 256 * 2;
    }
    key = rs64_hash_bytes(0xCBF29CE484222325ull, &t->format, sizeof(t->format));
    key = rs64_hash_bytes(key, &t->width, sizeof(t->width));
    key = rs64_hash_bytes(key, &t->height, sizeof(t->height));
    key = rs64_hash_bytes(key, img.texels, (size_t)img.line * img.height);
    if (tlut_bytes != 0) {
        key = rs64_hash_bytes(key, img.tlut, tlut_bytes);
    }
    pack = pack_part(t->texture_data);
    key = rs64_hash_bytes(key, &pack, sizeof(pack));

    pthread_mutex_lock(&lock);
    slot = cached(texture_id);
    fresh = slot != NULL && slot->key == key && slot->width == img.width && slot->height == img.height;
    pthread_mutex_unlock(&lock);
    if (fresh) {
        return;
    }
    rgba = malloc((size_t)img.width * img.height * sizeof(u32));
    if (rgba == NULL) {
        return;
    }
    rs64_gfx_decode_image(&img, rgba);
    pthread_mutex_lock(&lock);
    slot = cached(texture_id);
    if (slot == NULL) {
        slot = &images[image_next++ % MAX_IMAGES];
    }
    free(slot->rgba);
    slot->id = texture_id;
    slot->width = img.width;
    slot->height = img.height;
    slot->key = key;
    slot->rgba = rgba;
    slot->pack = pack;
    art_version++;
    pthread_mutex_unlock(&lock);
}

void rs64_bottom_art_prepare_on_game_thread(const u16 *texture_ids, int count) {
    int i;

    rs64_bottom_art_load_fonts_on_game_thread();
    for (i = 0; i < count; i++) {
        prepare_one(texture_ids[i]);
    }
}

u32 *rs64_bottom_game_image_copy(u16 texture_id, u16 *width, u16 *height) {
    CachedImage *slot;
    u32 *copy = NULL;

    *width = 0;
    *height = 0;
    pthread_mutex_lock(&lock);
    slot = cached(texture_id);
    if (slot != NULL) {
        size_t bytes = (size_t)slot->width * slot->height * sizeof(u32);
        copy = malloc(bytes);
        if (copy != NULL) {
            __builtin_memcpy(copy, slot->rgba, bytes);
            *width = slot->width;
            *height = slot->height;
        }
    }
    pthread_mutex_unlock(&lock);
    return copy;
}

int rs64_bottom_game_image_pack(u16 texture_id, Rs64BottomPackPart *out) {
    CachedImage *slot;
    int named;

    pthread_mutex_lock(&lock);
    slot = cached(texture_id);
    named = slot != NULL && slot->pack.key[0] != '\0';
    if (named) {
        *out = slot->pack;
    }
    pthread_mutex_unlock(&lock);
    return named;
}

void rs64_bottom_art_reset(void) {
    u32 i;

    pthread_mutex_lock(&lock);
    for (i = 0; i < MAX_IMAGES; i++) {
        free(images[i].rgba);
        images[i].rgba = NULL;
    }
    image_next = 0;
    art_version++;
    pthread_mutex_unlock(&lock);
}

u32 rs64_bottom_art_version(void) {
    u32 v;

    pthread_mutex_lock(&lock);
    v = art_version;
    pthread_mutex_unlock(&lock);
    return v;
}

static int name_is(const u8 *entry, const char *name, size_t len) {
    size_t i;
    for (i = 0; i < len; i++) {
        if (entry[0x10 + i] != (u8)name[i]) {
            return 0;
        }
    }
    return len == 16 || entry[0x10 + len] == 0;
}

static const u8 *find_asset(const char *path, u32 *size, u32 *packed) {
    size_t rom_len;
    const u8 *rom = rs64_rom_data(&rom_len);
    const char *leaf = path;
    const char *p;
    size_t block;
    size_t manifest;
    u32 count;
    u32 first = 0;
    u32 last;
    u32 i;

    if (rom == NULL || rom_len < DATA_BLOB + 0x40 || __builtin_memcmp(rom + DATA_BLOB, "data", 5) != 0) {
        return NULL;
    }
    block = DATA_BLOB + 0x40 + be32(rom + DATA_BLOB + 0x1C);
    if (block + 8 > rom_len) {
        return NULL;
    }
    manifest = block + be32(rom + block);
    count = be16(rom + block + 6) / MANIFEST_ENTRY;
    if (manifest + (size_t)count * MANIFEST_ENTRY > rom_len) {
        return NULL;
    }
    last = count;
    for (p = path; *p; p++) {
        if (*p == '/') {
            leaf = p + 1;
        }
    }
    if (leaf != path) {
        for (i = 0; i < count; i++) {
            const u8 *e = rom + manifest + i * MANIFEST_ENTRY;
            if ((e[0xC] & 0x80) && name_is(e, path, (size_t)(leaf - path - 1))) {
                first = i + 1;
                last = i + be16(e + 0xE) / MANIFEST_ENTRY;
                break;
            }
        }
        if (first == 0 || last > count) {
            return NULL;
        }
    }
    for (i = first; i < last; i++) {
        const u8 *e = rom + manifest + i * MANIFEST_ENTRY;
        size_t at = block + be32(e);
        u32 stored;
        if ((e[0xC] & 0x80) || !name_is(e, leaf, __builtin_strlen(leaf))) {
            continue;
        }
        *size = be32(e + 4);
        *packed = be32(e + 8);
        stored = *packed == 0xFFFFFFFFu ? *size : *packed;
        if (at + stored > rom_len) {
            return NULL;
        }
        return rom + at;
    }
    return NULL;
}

static void *zalloc_host(void *opaque, u32 items, u32 size) {
    (void)opaque;
    return calloc(items, size);
}

static void zfree_host(void *opaque, void *p) {
    (void)opaque;
    free(p);
}

int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size) {
    u32 raw_size = 0;
    u32 packed = 0;
    const u8 *src = find_asset(path, &raw_size, &packed);
    u8 *buf;

    *data = NULL;
    *size = 0;
    if (src == NULL || raw_size == 0) {
        return 0;
    }
    buf = malloc(raw_size);
    if (buf == NULL) {
        return 0;
    }
    if (packed == 0xFFFFFFFFu) {
        __builtin_memcpy(buf, src, raw_size);
    } else {
        z_stream z;
        s32 r;
        __builtin_memset(&z, 0, sizeof(z));
        z.next_in = (u8 *)src;
        z.avail_in = packed;
        z.next_out = buf;
        z.avail_out = raw_size;
        z.zalloc = zalloc_host;
        z.zfree = zfree_host;
        if (inflateInit_(&z, "f5", sizeof(z)) != ZLIB_OK) {
            free(buf);
            return 0;
        }
        while ((r = inflate(&z, 0)) == ZLIB_OK) {
        }
        inflateEnd(&z);
        if (r != ZLIB_STREAM_END || z.total_out != raw_size) {
            free(buf);
            return 0;
        }
    }
    *data = buf;
    *size = raw_size;
    return 1;
}

static struct Font *font_of(int font) {
    if (font < RS64_FONT_ITALIC35 || font >= RS64_FONT_COUNT) {
        return NULL;
    }
    return gFonts[game_font_ids[font]];
}

static int glyph_index(const struct Font *f, unsigned char c) {
    u32 i;
    for (i = 0; i < f->symbolCount; i++) {
        if ((unsigned char)f->symbolList[i] == c) {
            return (int)i;
        }
    }
    if (c >= 'a' && c <= 'z') {
        return glyph_index(f, (unsigned char)(c - 'a' + 'A'));
    }
    return -1;
}

static int glyph_image_width(int font, const struct Font *f, int g) {
    int w = f->glyphWidths[g];
    if (game_font_ids[font] == 0 || game_font_ids[font] == 5) {
        w += 3;
        if (w > f->glyphWidth) {
            w = f->glyphWidth;
        }
    }
    return (w + 1) & ~1;
}

static int font_state(int font) {
    int state;

    pthread_mutex_lock(&lock);
    state = fonts[font].state;
    pthread_mutex_unlock(&lock);
    return state;
}

static void publish_font(int font, int state, const Glyph *glyphs) {
    pthread_mutex_lock(&lock);
    if (glyphs != NULL) {
        __builtin_memcpy(fonts[font].glyph, glyphs, sizeof(fonts[font].glyph));
    }
    fonts[font].state = state;
    art_version++;
    pthread_mutex_unlock(&lock);
}

static void load_font(int font) {
    const struct Font *f;
    Glyph glyphs[MAX_GLYPHS];
    char path[32] = "fonts/";
    u8 *file;
    u32 size;
    u32 stride;
    u32 glyph_bytes;
    u8 key;
    u8 *ia8;
    int g;
    size_t rom_len;

    if (rs64_rom_data(&rom_len) == NULL || font_state(font) != 0) {
        return;
    }
    f = font_of(font);
    __builtin_strncat(path, f->fontName, sizeof(path) - 7);
    if (!rs64_bottom_rom_asset(path, &file, &size)) {
        publish_font(font, -1, NULL);
        return;
    }
    stride = ((u32)f->glyphWidth + 1) >> 1;
    glyph_bytes = stride * (u32)f->glyphHeight;
    ia8 = malloc((size_t)(((u32)f->glyphWidth + 1) & ~1u) * f->textureHeight);
    if (f->symbolCount > MAX_GLYPHS || size < 12 + glyph_bytes * f->symbolCount || ia8 == NULL) {
        free(ia8);
        free(file);
        publish_font(font, -1, NULL);
        return;
    }
    __builtin_memset(glyphs, 0, sizeof(glyphs));
    key = file[8] & 0xF0;
    for (g = 0; g < f->symbolCount; g++) {
        const u8 *src = file + 12 + glyph_bytes * (u32)g;
        int w = glyph_image_width(font, f, g);
        int h = f->textureHeight;
        int x;
        int y;
        Rs64GfxImage img;
        if (w <= 0) {
            continue;
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                u8 b = src[y * stride + x / 2];
                u8 v = (u8)(((x & 1) ? b & 15 : b >> 4) << 4);
                ia8[y * w + x] = v | (v != key ? 0xF : 0);
            }
        }
        img.fmt = G_IM_FMT_IA;
        img.siz = G_IM_SIZ_8b;
        img.width = (u16)w;
        img.height = (u16)h;
        img.line = (u32)w;
        img.texels = ia8;
        img.tlut = NULL;
        img.tlut_type = G_TT_NONE;
        img.swap_odd_rows = 0;
        glyphs[g].rgba = malloc((size_t)w * h * sizeof(u32));
        if (glyphs[g].rgba == NULL) {
            continue;
        }
        rs64_gfx_decode_image(&img, glyphs[g].rgba);
        glyphs[g].width = (u16)w;
        glyphs[g].height = (u16)h;
    }
    free(ia8);
    free(file);
    publish_font(font, 1, glyphs);
}

void rs64_bottom_art_load_fonts_on_game_thread(void) {
    load_font(RS64_FONT_ITALIC35);
    load_font(RS64_FONT_SUBTITLE);
    load_font(RS64_FONT_HATTEN);
}

static int space_advance(const struct Font *f) {
    return (s8)f->spaceExtra + f->glyphWidth + f->glyphSpacing;
}

int rs64_bottom_glyph(int font, unsigned char c, Rs64BottomImage *out, int *advance) {
    const struct Font *f = font_of(font);
    int g;

    out->width = 0;
    out->height = 0;
    out->rgba = NULL;
    *advance = 0;
    if (f == NULL || c < 0x20) {
        return 0;
    }
    if (c == ' ') {
        *advance = space_advance(f);
        return 0;
    }
    g = glyph_index(f, c);
    if (g < 0) {
        *advance = f->glyphWidth + f->glyphSpacing;
        return 0;
    }
    *advance = f->glyphWidths[g] + f->glyphSpacing;
    pthread_mutex_lock(&lock);
    if (fonts[font].state == 1) {
        out->width = fonts[font].glyph[g].width;
        out->height = fonts[font].glyph[g].height;
        out->rgba = fonts[font].glyph[g].rgba;
    }
    pthread_mutex_unlock(&lock);
    return out->rgba != NULL;
}

static int line_extent(const struct Font *f, const char *s) {
    int x = 0;
    int ext = 0;
    for (; *s && *s != '\n'; s++) {
        unsigned char c = (unsigned char)*s;
        int g;
        if (c == ' ') {
            x += space_advance(f);
            continue;
        }
        if (c < 0x20) {
            continue;
        }
        g = glyph_index(f, c);
        if (g < 0) {
            x += f->glyphWidth + f->glyphSpacing;
            continue;
        }
        if (x + f->glyphWidths[g] > ext) {
            ext = x + f->glyphWidths[g];
        }
        x += f->glyphWidths[g] + f->glyphSpacing;
    }
    return ext;
}

int rs64_bottom_text_width(int font, const char *s, int scale) {
    const struct Font *f = font_of(font);
    int widest = 0;

    if (f == NULL || s == NULL) {
        return 0;
    }
    while (1) {
        int w = line_extent(f, s);
        if (w > widest) {
            widest = w;
        }
        while (*s && *s != '\n') {
            s++;
        }
        if (*s == '\0') {
            break;
        }
        s++;
    }
    return widest * scale;
}

int rs64_bottom_line_height(int font, int scale) {
    const struct Font *f = font_of(font);
    return f == NULL ? 0 : (f->glyphHeight + f->lineSpacing) * scale;
}

int rs64_bottom_wrap(int font, const char *s, int scale, int max_width, int *line_starts, int max_lines) {
    const struct Font *f = font_of(font);
    const char *p = s;
    int n = 0;

    if (f == NULL || s == NULL || scale < 1) {
        return 0;
    }
    while (*p) {
        const char *q = p;
        const char *brk = NULL;
        int x = 0;
        int ext = 0;
        int wrapped = 0;
        if (n < max_lines) {
            line_starts[n] = (int)(p - s);
        }
        n++;
        for (; *q && *q != '\n'; q++) {
            unsigned char c = (unsigned char)*q;
            int g;
            if (c == ' ') {
                if (ext > 0) {
                    brk = q;
                }
                x += space_advance(f);
                continue;
            }
            if (c < 0x20) {
                continue;
            }
            g = glyph_index(f, c);
            if (g < 0) {
                x += f->glyphWidth + f->glyphSpacing;
                continue;
            }
            if (ext > 0 && (x + f->glyphWidths[g]) * scale > max_width) {
                wrapped = 1;
                break;
            }
            if (x + f->glyphWidths[g] > ext) {
                ext = x + f->glyphWidths[g];
            }
            x += f->glyphWidths[g] + f->glyphSpacing;
        }
        if (!wrapped) {
            p = *q == '\n' ? q + 1 : q;
            continue;
        }
        p = brk != NULL ? brk : q;
        while (*p == ' ') {
            p++;
        }
    }
    return n;
}

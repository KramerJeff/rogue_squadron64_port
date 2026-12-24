#include "mips.h"

#define MAX_SPAN 4

typedef struct {
    u32 first, count;
    u32 weight[MAX_SPAN];
} Span;

static u32 field(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

static u32 texel(u32 source) {
    return source == G_CCMUX_TEXEL0 ? 1 : source == G_CCMUX_TEXEL1 ? 2 : 0;
}

static u32 scale_texel(u32 source) {
    return source == G_CCMUX_TEXEL0_ALPHA ? 1 : source == G_CCMUX_TEXEL1_ALPHA ? 2 : texel(source);
}

static u32 alpha_reads(u32 hi, u32 lo, int two) {
    u32 reads = texel(field(hi, 12, 3)) | texel(field(hi, 9, 3)) | texel(field(lo, 12, 3)) | texel(field(lo, 9, 3));

    if (two) {
        reads |= texel(field(lo, 21, 3)) | texel(field(lo, 18, 3)) | texel(field(lo, 3, 3)) | texel(field(lo, 0, 3));
    }
    return reads;
}

static u32 colour_reads(u32 hi, u32 lo, int two) {
    u32 reads = texel(field(hi, 20, 4)) | texel(field(lo, 28, 4)) | scale_texel(field(hi, 15, 5)) | texel(field(lo, 15, 3));

    if (two) {
        reads |= texel(field(hi, 5, 4)) | texel(field(lo, 24, 4)) | scale_texel(field(hi, 0, 5)) | texel(field(lo, 6, 3));
    }
    return reads;
}

static int blended(u32 othermode_l) {
    u32 factor = field(othermode_l, 16, 2);

    return (othermode_l & FORCE_BL) && field(othermode_l, 20, 2) == G_BL_CLR_MEM &&
           (factor == G_BL_1MA || (factor == G_BL_1 && field(othermode_l, 24, 2) == G_BL_A_IN));
}

int rs64_gfx_mips_for(const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit) {
    int at = unit < d->texture_count ? d->texture[unit] : -1;
    u32 cycle = d->othermode_h & (3u << G_MDSFT_CYCLETYPE);
    u32 compare = d->othermode_l & 3;
    u32 reads = d->texture_count == 1 || d->water ? 3 : 1u << unit;
    u32 alpha = alpha_reads(d->combine_hi, d->combine_lo, cycle == G_CYC_2CYCLE);
    int weigh;
    const Rs64GfxTexture *t;

    if (at < 0 || (u32)at >= f->texture_count || f->boot_logos || d->screen_space || d->picture_fit_s[unit] > 0.0f) {
        return RS64_MIPS_NONE;
    }
    t = &f->textures[at];
    if (t->nearest || t->ktx2 != NULL || t->hd_key[0] != '\0' || compare == G_AC_THRESHOLD || compare == G_AC_DITHER ||
        (d->othermode_h & (3u << G_MDSFT_TEXTFILT)) == G_TF_POINT || cycle == G_CYC_FILL || cycle == G_CYC_COPY ||
        !((alpha | colour_reads(d->combine_hi, d->combine_lo, cycle == G_CYC_2CYCLE)) & reads) ||
        (!d->terrain && !(d->othermode_l & Z_CMP))) {
        return RS64_MIPS_NONE;
    }
    weigh = blended(d->othermode_l) && (alpha & reads);
    return (d->terrain ? RS64_MIPS_GROUND : RS64_MIPS_WORLD) | (weigh ? RS64_MIPS_BLENDED : 0);
}

static u32 half(u32 side) {
    return side > 1 ? side / 2 : 1;
}

u32 rs64_gfx_mip_levels(u32 width, u32 height, int mips) {
    u32 most = mips & RS64_MIPS_GROUND ? RS64_GROUND_LAST_MIP + 1 : 32;
    u32 levels = 1;

    while (levels < most && (width > 1 || height > 1)) {
        width = half(width);
        height = half(height);
        levels++;
    }
    return levels;
}

u32 rs64_gfx_mip_texels(u32 width, u32 height, u32 levels) {
    u32 texels = 0;
    u32 lvl;

    for (lvl = 1; lvl < levels; lvl++) {
        width = half(width);
        height = half(height);
        texels += width * height;
    }
    return texels;
}

static Span span_of(u32 from, u32 to, u32 at, int keep) {
    u32 lo = at * from;
    u32 hi = lo + from;
    Span s = {0};
    u32 i;

    if (keep && to > 1 && (at == 0 || at == to - 1)) {
        s.first = at == 0 ? 0 : from - 1;
        s.count = 1;
        s.weight[0] = 1;
        return s;
    }
    s.first = lo / to;
    for (i = s.first; i * to < hi; i++) {
        u32 a = i * to > lo ? i * to : lo;
        u32 b = (i + 1) * to < hi ? (i + 1) * to : hi;
        s.weight[s.count++] = b - a;
    }
    return s;
}

static void average(const u8 *in, u32 stride, const Span *across, const Span *down, int by_alpha, u8 *out) {
    u64 plain[3] = {0};
    u64 shown[3] = {0};
    u64 alpha = 0;
    u64 total = 0;
    u32 x;
    u32 y;
    int c;

    for (y = 0; y < down->count; y++) {
        for (x = 0; x < across->count; x++) {
            const u8 *p = in + ((down->first + y) * stride + across->first + x) * 4;
            u64 w = (u64)down->weight[y] * across->weight[x];
            for (c = 0; c < 3; c++) {
                plain[c] += w * p[c];
                shown[c] += w * p[3] * p[c];
            }
            alpha += w * p[3];
            total += w;
        }
    }
    for (c = 0; c < 3; c++) {
        out[c] = (u8)(by_alpha && alpha != 0 ? (shown[c] + alpha / 2) / alpha : (plain[c] + total / 2) / total);
    }
    out[3] = (u8)((alpha + total / 2) / total);
}

void rs64_gfx_build_mips(const u32 *rgba, u32 width, u32 height, u32 levels, int keep_s, int keep_t, int by_alpha, u32 *out) {
    const u32 *in = rgba;
    u32 lvl;

    for (lvl = 1; lvl < levels; lvl++) {
        u32 w = half(width);
        u32 h = half(height);
        u32 x;
        u32 y;

        for (y = 0; y < h; y++) {
            Span down = span_of(height, h, y, keep_t);
            for (x = 0; x < w; x++) {
                Span across = span_of(width, w, x, keep_s);
                average((const u8 *)in, width, &across, &down, by_alpha, (u8 *)&out[y * w + x]);
            }
        }
        in = out;
        out += w * h;
        width = w;
        height = h;
    }
}

#include <math.h>
#include <string.h>

#include "../gles/gles.h"
#include "../hash.h"
#include "draw_survey.h"

#define ALPHA_HI 0x00007E00u
#define ALPHA_LO 0x00FC7E3Fu
#define COLOUR_ZERO_HI ((15u << 20) | (31u << 15) | (15u << 5) | 31u)
#define COLOUR_PRIM_LO ((15u << 28) | (15u << 24) | ((u32)G_CCMUX_PRIMITIVE << 15) | ((u32)G_CCMUX_PRIMITIVE << 6))
#define FLAT_W (1.0f / 1024.0f)

static const char *const class_names[RS64_DRAW_CLASSES] = {
    "world", "world-flat", "cutout",  "point", "pack",  "sky",    "ground", "no-depth",
    "flat",  "picture",    "rect",    "plain", "overlay", "bottom",
};

static const char *const shape_names[RS64_SHAPES] = {"triangles", "terrain", "sprite", "rect"};

static const char *const pass_names[] = {"top", "bottom", "overlay"};

static const u32 class_colours[RS64_DRAW_CLASSES] = {
    0x00C000, 0xFF0000, 0xFF8000, 0xFFFF00, 0x008080, 0x0000FF, 0x804000, 0xFF00FF, 0x00FFFF, 0x404040, 0xFFFFFF, 0x808080, 0, 0,
};

const char *rs64_draw_class_name(int cls) {
    return cls >= 0 && cls < RS64_DRAW_CLASSES ? class_names[cls] : "none";
}

int rs64_draw_sharp(int cls) {
    return cls == RS64_DRAW_WORLD || cls == RS64_DRAW_WORLD_FLAT;
}

static u32 cycle(const Rs64GfxDraw *d) {
    return d->othermode_h & (3u << G_MDSFT_CYCLETYPE);
}

static int depth_tested(const Rs64GfxDraw *d) {
    return !d->screen_space && cycle(d) != G_CYC_FILL && cycle(d) != G_CYC_COPY && (d->othermode_l & Z_CMP) != 0;
}

static int flat_projection(const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    u32 i;

    for (i = 0; i < d->vertex_count; i++) {
        if (fabsf(f->vertices[d->first_vertex + i].w - 1.0f) > FLAT_W) {
            return 0;
        }
    }
    return 1;
}

static const Rs64GfxTexture *texture_of(const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit) {
    int at = unit < d->texture_count ? d->texture[unit] : -1;

    return at >= 0 && (u32)at < f->texture_count ? &f->textures[at] : NULL;
}

int rs64_draw_shape(const Rs64GfxFrame *f, const Rs64GfxDraw *d) {
    const Rs64GfxVertex *v = &f->vertices[d->first_vertex];

    if (d->screen_space) {
        return RS64_SHAPE_RECT;
    }
    if (!d->st_in_texels || d->vertex_count < 3) {
        return RS64_SHAPE_TRIANGLES;
    }
    return v[0].w == v[1].w && v[1].w == v[2].w && v[0].z == v[1].z && v[1].z == v[2].z ? RS64_SHAPE_SPRITE
                                                                                         : RS64_SHAPE_TERRAIN;
}

int rs64_draw_class(const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit, int pass, int world_seen) {
    const Rs64GfxTexture *t = texture_of(f, d, unit);
    u32 compare = d->othermode_l & 3;
    int ground = !depth_tested(d) && rs64_draw_shape(f, d) == RS64_SHAPE_TERRAIN;

    if (pass == RS64_PASS_OVER) {
        return RS64_DRAW_OVERLAY;
    }
    if (pass == RS64_PASS_TARGET) {
        return RS64_DRAW_BOTTOM;
    }
    if (t == NULL) {
        return RS64_DRAW_PLAIN;
    }
    if (d->screen_space) {
        return RS64_DRAW_RECT;
    }
    if (d->picture_fit_s[unit] > 0.0f && !d->st_in_texels) {
        return RS64_DRAW_PICTURE;
    }
    if (!depth_tested(d) && !ground) {
        return flat_projection(f, d) ? RS64_DRAW_FLAT : world_seen ? RS64_DRAW_NO_DEPTH : RS64_DRAW_SKY;
    }
    if (compare == G_AC_THRESHOLD || compare == G_AC_DITHER) {
        return RS64_DRAW_CUTOUT;
    }
    if (t->nearest || (d->othermode_h & (3u << G_MDSFT_TEXTFILT)) == G_TF_POINT) {
        return RS64_DRAW_POINT;
    }
    if (t->ktx2 != NULL || t->hd_key[0] != '\0') {
        return RS64_DRAW_PACK;
    }
    if (ground) {
        return RS64_DRAW_GROUND;
    }
    return flat_projection(f, d) ? RS64_DRAW_WORLD_FLAT : RS64_DRAW_WORLD;
}

static int counted(const Rs64GfxDraw *d) {
    return d->vertex_count != 0 && !(d->screen_space && d->texture_count == 0 && d->zimg != 0 && d->cimg == d->zimg);
}

static Rs64SurveyTexture *row_for(Rs64DrawSurvey *s, const Rs64GfxTexture *t, int cls, int shape, int unit) {
    u64 h = rs64_hash_combine(t->key, ((u32)cls << 8) | ((u32)shape << 4) | (u32)unit);
    u32 at = (u32)h & (RS64_SURVEY_TEXTURES - 1);

    for (; s->textures[at].draws != 0; at = (at + 1) & (RS64_SURVEY_TEXTURES - 1)) {
        Rs64SurveyTexture *row = &s->textures[at];
        if (row->key == t->key && row->cls == cls && row->shape == shape && row->unit == unit) {
            return row;
        }
    }
    if (s->texture_count >= RS64_SURVEY_TEXTURES / 2) {
        s->lost++;
        return NULL;
    }
    s->texture_count++;
    s->textures[at].key = t->key;
    s->textures[at].cls = (u8)cls;
    s->textures[at].shape = (u8)shape;
    s->textures[at].unit = (u8)unit;
    s->textures[at].width = t->width;
    s->textures[at].height = t->height;
    s->textures[at].clamp_s = t->clamp_s;
    s->textures[at].clamp_t = t->clamp_t;
    s->textures[at].mirror_s = t->mirror_s;
    s->textures[at].mirror_t = t->mirror_t;
    return &s->textures[at];
}

static void count_texture(Rs64DrawSurvey *s, const Rs64GfxFrame *f, const Rs64GfxDraw *d, int cls, int unit) {
    const Rs64GfxTexture *t = texture_of(f, d, unit);
    Rs64SurveyTexture *row = t != NULL ? row_for(s, t, cls, rs64_draw_shape(f, d), unit) : NULL;

    if (row == NULL) {
        return;
    }
    if (row->last_frame != s->frame) {
        row->last_frame = s->frame;
        row->frames++;
        s->now[cls].textures++;
        s->total[cls].textures += row->frames == 1;
    }
    row->draws++;
    row->triangles += d->vertex_count / 3;
}

void rs64_survey_frame(Rs64DrawSurvey *s, const Rs64GfxFrame *f, int pass) {
    int world_seen = 0;
    u32 i;

    s->frame++;
    s->pass = (u32)pass;
    s->last[pass] = s->frame;
    memset(s->now, 0, sizeof(s->now));
    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxDraw *d = &f->draws[i];
        int cls;
        int unit;

        if (!counted(d)) {
            continue;
        }
        cls = rs64_draw_class(f, d, 0, pass, world_seen);
        s->now[cls].draws++;
        s->now[cls].triangles += d->vertex_count / 3;
        s->total[cls].draws++;
        s->total[cls].triangles += d->vertex_count / 3;
        for (unit = 0; unit < 2 && unit < d->texture_count; unit++) {
            count_texture(s, f, d, rs64_draw_class(f, d, unit, pass, world_seen), unit);
        }
        world_seen |= depth_tested(d);
    }
}

void rs64_survey_line(const Rs64DrawSurvey *s, char *out, size_t size) {
    size_t at = (size_t)snprintf(out, size, "survey: frame %u %s, draws/triangles/textures:", (unsigned)s->frame,
                                 pass_names[s->pass]);
    int any = 0;
    int i;

    for (i = 0; i < RS64_DRAW_CLASSES && at < size; i++) {
        const Rs64SurveyCount *c = &s->now[i];
        if (c->draws != 0) {
            any = 1;
            at += (size_t)snprintf(out + at, size - at, " %s %u/%u/%u", class_names[i], (unsigned)c->draws,
                                   (unsigned)c->triangles, (unsigned)c->textures);
        }
    }
    if (at < size) {
        snprintf(out + at, size - at, any ? "\n" : " none\n");
    }
}

static u32 last_frame(const Rs64DrawSurvey *s, int cls) {
    return s->last[cls == RS64_DRAW_OVERLAY ? RS64_PASS_OVER : cls == RS64_DRAW_BOTTOM ? RS64_PASS_TARGET : RS64_PASS_TOP];
}

static const char *wrap_name(int clamp, int mirror) {
    return clamp ? "clamp" : mirror ? "mirror" : "repeat";
}

void rs64_survey_report(const Rs64DrawSurvey *s, FILE *out) {
    u32 i;
    int cls;

    for (cls = 0; cls < RS64_DRAW_CLASSES; cls++) {
        const Rs64SurveyCount *c = &s->total[cls];
        if (c->draws == 0) {
            continue;
        }
        fprintf(out, "survey total: %s draws %u triangles %u textures %u sharp %s\n", class_names[cls],
                (unsigned)c->draws, (unsigned)c->triangles, (unsigned)c->textures, rs64_draw_sharp(cls) ? "yes" : "no");
    }
    for (i = 0; i < RS64_SURVEY_TEXTURES; i++) {
        const Rs64SurveyTexture *t = &s->textures[i];
        if (t->draws == 0) {
            continue;
        }
        fprintf(out, "survey texture: %s %s unit %d %dx%d %s/%s key %016llx draws %u triangles %u frames %u last %s\n",
                class_names[t->cls], shape_names[t->shape], t->unit, t->width, t->height,
                wrap_name(t->clamp_s, t->mirror_s), wrap_name(t->clamp_t, t->mirror_t), (unsigned long long)t->key,
                (unsigned)t->draws, (unsigned)t->triangles, (unsigned)t->frames, t->last_frame == last_frame(s, t->cls) ? "yes" : "no");
    }
    if (s->lost != 0) {
        fprintf(out, "survey: the texture table was full %u times\n", (unsigned)s->lost);
    }
}

void rs64_survey_paint(Rs64GfxFrame *f, int pass) {
    int world_seen = 0;
    u32 i;

    if (pass != RS64_PASS_TOP) {
        return;
    }
    for (i = 0; i < f->draw_count; i++) {
        Rs64GfxDraw *d = &f->draws[i];
        int cls;

        if (!counted(d)) {
            continue;
        }
        cls = rs64_draw_class(f, d, 0, pass, world_seen);
        world_seen |= depth_tested(d);
        d->combine_hi = (d->combine_hi & ALPHA_HI) | COLOUR_ZERO_HI;
        d->combine_lo = (d->combine_lo & ALPHA_LO) | COLOUR_PRIM_LO;
        d->prim_color = (class_colours[cls] << 8) | (d->prim_color & 0xFF);
    }
}

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../gles/gles.h"
#include "../gles/grade.h"
#include "../gles/sun.h"
#include "../png.h"
#include "../sun.h"
#include "debug.h"
#include "sky_tool.h"

#define GIVE_UP 1100

typedef struct {
    const char *name;
    size_t at;
    int count;
} Setting;

#define ONE(name, field) {"\"" name "\":", offsetof(Rs64SkyLook, field), 1}
#define COLOUR(name, field) {"\"" name "\":[", offsetof(Rs64SkyLook, field), 3}

static const Setting settings[] = {
    ONE("CLOUD_AMOUNT", cloud_amount), ONE("CLOUD_SIZE", cloud_size), ONE("CLOUD_HEIGHT", cloud_height),
    ONE("CLOUD_SOFTNESS", cloud_softness), ONE("CLOUD_DETAIL", cloud_detail), ONE("CLOUD_BRIGHTNESS", cloud_brightness),
    ONE("CLOUD_SHADING", cloud_shading), ONE("WISPS", wisps), ONE("PATTERN", pattern), ONE("WIND_SPEED", wind_speed),
    ONE("WIND_ANGLE", wind_angle), ONE("HAZE_HEIGHT", haze_height), COLOUR("HAZE", haze), ONE("HORIZON", horizon),
    COLOUR("SKY_LOW", sky_low), ONE("SUN", sun), COLOUR("SKY_TOP", sky_top), ONE("SUN_BRIGHTNESS", sun_brightness),
    COLOUR("CLOUD_LIGHT", cloud_light), ONE("SUN_SIZE", sun_size), COLOUR("CLOUD_SHADE", cloud_shade),
    ONE("SUN_GLOW", sun_glow), COLOUR("SUN_COLOUR", sun_colour),
    ONE("STREAKS", streaks), COLOUR("WISP_COLOUR", wisp_colour),
    ONE("BAND_TEXTURE", band_texture), COLOUR("SECOND_COLOUR", second_colour), ONE("SECOND_AMOUNT", second_amount),
    ONE("BREAKS", breaks), COLOUR("THIRD_COLOUR", third_colour), ONE("SEPARATE", separate),
    COLOUR("GLOW_COLOUR", glow_colour), ONE("HORIZON_GLOW", horizon_glow),
    ONE("EYE", eye), ONE("OVERHEAD", overhead),
};

static Rs64SkyLook chosen;
static const Rs64SkyLook *given;
static const char *folder;
static int seen;
static int shots;
static int drawing;

int rs64_sky_look_read(const char *text, Rs64SkyLook *look) {
    unsigned i;
    int j;

    memset(look, 0, sizeof(*look));
    for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++) {
        const char *at = strstr(text, settings[i].name);
        float *out = (float *)((char *)look + settings[i].at);
        char *end;

        if (at == NULL) {
            return 0;
        }
        at += strlen(settings[i].name);
        for (j = 0; j < settings[i].count; j++) {
            out[j] = strtof(at, &end);
            if (end == at || !isfinite(out[j])) {
                return 0;
            }
            at = end + 1;
        }
    }
    return 1;
}

int rs64_sky_look_load(const char *path, Rs64SkyLook *look) {
    char text[4096];
    FILE *in = fopen(path, "rb");

    if (in == NULL) {
        return 0;
    }
    text[fread(text, 1, sizeof(text) - 1, in)] = 0;
    fclose(in);
    return rs64_sky_look_read(text, look);
}

static int number(const char *name, int otherwise) {
    const char *v = getenv(name);

    return v != NULL ? atoi(v) : otherwise;
}

static Rs64SkyLook flat(float brightness) {
    Rs64SkyLook l;
    int i;

    memset(&l, 0, sizeof(l));
    l.cloud_size = l.cloud_height = l.cloud_softness = l.haze_height = l.sun_size = l.sun_glow = 1.0f;
    for (i = 0; i < 3; i++) {
        l.haze[i] = l.sky_low[i] = l.sky_top[i] = brightness;
    }
    return l;
}

static void shoot(const Rs64GfxFrame *f, const char *name, int shot, int sky, const Rs64SkyLook *look) {
    Rs64GfxFrame copy = *f;
    char path[512];
    int w;
    int h;
    u8 *pixels;

    copy.sky = sky != 0;
    rs64_sky_override = look;
    rs64_gles_draw_frame(&copy);
    rs64_gles_size(&w, &h);
    pixels = malloc((size_t)w * h * 4);
    if (pixels == NULL) {
        exit(1);
    }
    rs64_gles_read_rgba(pixels);
    snprintf(path, sizeof(path), "%s/%s_%04d.png", folder, name, shot);
    if (rs64_png_write(path, pixels, w, h) != 0) {
        fprintf(stderr, "sky tool: cannot write %s\n", path);
        exit(1);
    }
    free(pixels);
}

static void print_corners(FILE *out, const Rs64GfxFrame *f) {
    float fb_w = f->width != 0 ? (float)f->width : 320.0f;
    int w;
    int h;
    int found = 0;
    u32 i;
    u32 v;
    float zoom;
    float view;
    Rs64ViOutput y;

    rs64_gles_size(&w, &h);
    zoom = rs64_vi_place_zoom(&f->vi, w, h, f->area);
    view = rs64_gles_virtual_width(fb_w, w, h, 1, zoom);
    rs64_vi_place_output(&f->vi, h, zoom, &y);
    fprintf(out, ",\"corners\":[");
    for (i = 0; i < f->draw_count; i++) {
        const Rs64GfxDraw *d = &f->draws[i];

        if (rs64_gles_sky_kind(d) != RS64_SUNLIT_SKY) {
            continue;
        }
        for (v = d->first_vertex; v < d->first_vertex + d->vertex_count && found < 300; v++) {
            const Rs64GfxVertex *p = &f->vertices[v];
            const float *m = f->sun.world;
            float x = p->x * d->viewport_scale[0] + d->viewport_trans[0] * p->w + ((view - fb_w) / 2 + d->x_shift) * p->w;
            float down = (p->y * d->viewport_scale[1] + d->viewport_trans[1] * p->w) * y.scale + y.offset * p->w;
            float to[3];
            int k;

            for (k = 0; k < 3; k++) {
                to[k] = m[k] * p->x + m[4 + k] * p->y + m[8 + k] * p->z + m[12 + k] * p->w - f->sun.eye[k];
            }
            fprintf(out, "%s[%g,%g,%g,%g,%g,%g]", found++ ? "," : "", (double)(x / view * 2 - p->w), (double)(p->w - down / h * 2),
                    (double)p->w, (double)to[0], (double)-to[1], (double)to[2]);
        }
    }
    fprintf(out, "]");
}

static void print_facts(const Rs64GfxFrame *f, int shot) {
    const Rs64Grade *g = rs64_grade_for(f->scene_look);
    const float *to = f->sun.towards;
    const float *eye = f->sun.eye;
    u32 haze = 0;
    char path[512];
    FILE *out;
    u32 i;

    for (i = 0; i < f->draw_count; i++) {
        if (f->draws[i].terrain && !f->draws[i].screen_space) {
            haze = f->draws[i].fog_color;
            break;
        }
    }
    snprintf(path, sizeof(path), "%s/facts_%04d.json", folder, shot);
    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "sky tool: cannot write %s\n", path);
        exit(1);
    }
    fprintf(out, "{\"seen\":%d,\"time\":%f,\"sun\":[%f,%f,%f],\"low\":%d,\"eye\":[%f,%f,%f],\"haze\":[%f,%f,%f]", seen,
            (double)f->sky_time, (double)to[0], (double)-to[1], (double)to[2], f->sun.on == RS64_SUN_CAMERA_ONLY, (double)eye[0],
            (double)eye[1], (double)eye[2], (haze >> 24) / 255.0, (haze >> 16 & 255) / 255.0, (haze >> 8 & 255) / 255.0);
    if (g != NULL) {
        fprintf(out, ",\"grade\":{\"curve\":[%f,%f,%f,%f],\"shadow\":[%f,%f,%f],\"light\":[%f,%f,%f],\"night\":%f}",
                (double)g->contrast, (double)g->saturation, (double)g->gamma, (double)g->sky, (double)g->shadow[0],
                (double)g->shadow[1], (double)g->shadow[2], (double)g->light[0], (double)g->light[1], (double)g->light[2],
                (double)g->night);
    }
    print_corners(out, f);
    fprintf(out, "}\n");
    fclose(out);
}

static void shoot_parts(const Rs64GfxFrame *f, int shot) {
    Rs64SkyLook black = flat(0.0f);
    Rs64SkyLook white = flat(1.01f);
    Rs64GfxFrame scene = *f;
    Rs64GfxFrame bare;
    u32 i;

    rs64_gles_set_grading(0);
    rs64_gles_set_glow(0);
    scene.draw_count = f->scene_end;
    bare = scene;
    bare.draws = malloc((size_t)scene.draw_count * sizeof(*bare.draws));
    if (bare.draws == NULL) {
        exit(1);
    }
    bare.draw_count = 0;
    for (i = 0; i < scene.draw_count; i++) {
        if (rs64_gles_sky_kind(&scene.draws[i]) != RS64_SUNLIT_BODY) {
            bare.draws[bare.draw_count++] = scene.draws[i];
        }
    }
    bare.scene_end = bare.draw_count;
    shoot(&scene, "raw", shot, 0, NULL);
    shoot(&scene, "bodyblack", shot, 1, &black);
    shoot(&bare, "black", shot, 1, &black);
    shoot(&bare, "white", shot, 1, &white);
    shoot(&scene, "bodywhite", shot, 1, &white);
    free(bare.draws);
    print_facts(&scene, shot);
}

static int faces_light(const Rs64GfxFrame *f) {
    const float *l = f->sun.towards;
    const float *a = f->sun.ahead;
    float n = sqrtf(l[0] * l[0] + l[2] * l[2]) * sqrtf(a[0] * a[0] + a[2] * a[2]);

    return n > 0.0f && (l[0] * a[0] + l[2] * a[2]) / n > 0.96f && a[1] < 0.02f;
}

static void drawn(const Rs64GfxFrame *f, int pass) {
    int from = number("RS64_SKY_FROM", 60);
    int every = number("RS64_SKY_EVERY", 1);

    if (folder == NULL || drawing || pass != RS64_PASS_TOP || !f->sun.on || f->scene_end == 0) {
        return;
    }
    seen++;
    if (seen >= from && (seen - from) % every == 0 && (getenv("RS64_SKY_BODY") == NULL || faces_light(f))) {
        int shot = number("RS64_SKY_NAME", 0) + shots;

        drawing = 1;
        if (getenv("RS64_SKY_PARTS") != NULL) {
            shoot_parts(f, shot);
        } else {
            shoot(f, "old", shot, 0, NULL);
            shoot(f, "new", shot, 1, given);
        }
        drawing = 0;
        rs64_sky_override = given;
        if (++shots >= number("RS64_SKY_COUNT", 1)) {
            _exit(0);
        }
    } else if (seen > GIVE_UP) {
        _exit(0);
    }
    ((Rs64GfxFrame *)f)->draw_count = 0;
    ((Rs64GfxFrame *)f)->sky = 0;
}

void rs64_sky_tool_install(void) {
    const char *path = getenv("RS64_SKY_LOOK");

    folder = getenv("RS64_SKY_SHOTS");
    if (path != NULL) {
        if (!rs64_sky_look_load(path, &chosen)) {
            fprintf(stderr, "RS64_SKY_LOOK: %s is not a full set of sky settings\n", path);
            exit(1);
        }
        given = rs64_sky_override = &chosen;
    }
    if (folder != NULL) {
        rs64_gles_frame_hook = drawn;
    }
}

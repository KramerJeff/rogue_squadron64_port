#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <GLES3/gl3.h>

#include "../gles/gles.h"
#include "../gles/grade.h"
#include "../gles/land.h"
#include "../gles/sun.h"
#include "../land.h"
#include "../land_grain.h"
#include "../png.h"
#include "../settings.h"
#include "../sun.h"
#include "land_look_file.h"
#include "land_tool.h"

#define GIVE_UP 1500
#define SHOTS 8
#define PLACE_RANGE "1024.0"
#define SLOPE_RANGE "16.0"

#define PACK(value) \
    "highp uint n = uint(clamp(" value ", 0.0, 1.0) * 16777215.0 + 0.5);" \
    " o = vec4(vec3(n & 255u, n >> 8 & 255u, n >> 16) / 255.0, 1.0); return;"

typedef struct {
    const char *name;
    const char *probe;
} Part;

static const Part parts[] = {
    {"colour", "o = vec4(land_unsmeared(c.rgb), 1.0); return;"},
    {"depth", PACK("gl_FragCoord.w * 16.0")},
    {"x", PACK("(v_world.x - u_sun_eye.x) / " PLACE_RANGE " + 0.5")},
    {"y", PACK("(v_world.y - u_sun_eye.y) / " PLACE_RANGE " + 0.5")},
    {"z", PACK("(v_world.z - u_sun_eye.z) / " PLACE_RANGE " + 0.5")},
    {"foot", PACK("(log2(land_foot()) + 20.0) / 32.0")},
    {"slope_x", PACK("land_picture_slope().x / " SLOPE_RANGE " + 0.5")},
    {"slope_y", PACK("land_picture_slope().y / " SLOPE_RANGE " + 0.5")},
};

static Rs64LandLook chosen;
static const Rs64LandLook *given;
static const char *folder;
static int wanted[SHOTS];
static int wanted_count;
static int seen;
static int shots;
static int drawing;

static void fail(const char *what) {
    fprintf(stderr, "land tool: %s\n", what);
    exit(1);
}

static FILE *create(const char *name) {
    char path[512];
    FILE *out;

    snprintf(path, sizeof(path), "%s/%s", folder, name);
    out = fopen(path, "wb");
    if (out == NULL) {
        fail("cannot write to the folder");
    }
    return out;
}

static void save(const char *name) {
    char path[512];
    u8 *pixels;
    int w;
    int h;

    rs64_gles_size(&w, &h);
    pixels = malloc((size_t)w * h * 4);
    if (pixels == NULL) {
        fail("out of memory");
    }
    rs64_gles_read_rgba(pixels);
    snprintf(path, sizeof(path), "%s/%s_%d.png", folder, name, shots);
    if (rs64_png_write(path, pixels, w, h) != 0) {
        fail("cannot write a picture");
    }
    free(pixels);
}

static void probe(const char *text) {
    rs64_gles_land_probe = text;
    rs64_gles_shader_forget();
}

static void empty_picture(void) {
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_draw_framebuffer());
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glColorMask)(1, 1, 1, 1);
    RS64_GL(glClearColor)(0, 0, 0, 1);
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT);
}

static int clears_depth(const Rs64GfxDraw *d) {
    return d->screen_space && d->texture_count == 0 && d->zimg != 0 && d->cimg == d->zimg;
}

static void shoot_parts(const Rs64GfxFrame *f) {
    Rs64GfxFrame scene = *f;
    Rs64GfxFrame ground;
    u32 i;

    scene.draw_count = f->scene_end;
    ground = scene;
    ground.draws = malloc((size_t)scene.draw_count * sizeof(*ground.draws));
    if (ground.draws == NULL) {
        fail("out of memory");
    }
    ground.draw_count = 0;
    for (i = 0; i < scene.draw_count; i++) {
        const Rs64GfxDraw *d = &scene.draws[i];
        if (rs64_gles_sunlit(d) == RS64_SUNLIT_GROUND || clears_depth(d)) {
            ground.draws[ground.draw_count++] = *d;
        }
    }
    ground.scene_end = ground.draw_count;
    rs64_gles_set_glow(0);
    rs64_gles_msaa_set(RS64_AA_4X);
    rs64_gles_set_grading(1);
    probe(NULL);
    rs64_gles_draw_frame(&scene);
    save("game");
    rs64_gles_set_grading(0);
    probe("c.rgb *= sea;");
    rs64_gles_draw_frame(&scene);
    save("black");
    probe("c.rgb = mix(vec3(1.0), c.rgb, sea);");
    rs64_gles_draw_frame(&scene);
    save("white");
    rs64_gles_msaa_set(RS64_AA_OFF);
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        empty_picture();
        probe(parts[i].probe);
        rs64_gles_draw_frame(&ground);
        save(parts[i].name);
    }
    probe(NULL);
    free(ground.draws);
}

static void write_facts(const Rs64GfxFrame *f, const Rs64LandMap *m) {
    const Rs64Grade *g = rs64_grade_for(f->scene_look);
    const float *to = f->sun.towards;
    const float *eye = f->sun.eye;
    const float *a = f->sun.ahead;
    char name[32];
    FILE *out;

    snprintf(name, sizeof(name), "facts_%d.json", shots);
    out = create(name);
    fprintf(out, "{\"level\":%d,\"seen\":%d,\"sun\":[%f,%f,%f],\"eye\":[%f,%f,%f],\"ahead\":[%f,%f,%f],", m->level, seen,
            (double)to[0], (double)-to[1], (double)to[2], (double)eye[0], (double)eye[1], (double)eye[2], (double)a[0],
            (double)a[1], (double)a[2]);
    fprintf(out, "\"map\":[%d,%d,%f,%f],", m->width, m->height, (double)m->x, (double)m->z);
    if (g != NULL) {
        fprintf(out, "\"grade\":{\"curve\":[%f,%f,%f,%f],\"shadow\":[%f,%f,%f],\"light\":[%f,%f,%f],\"night\":%f},",
                (double)g->contrast, (double)g->saturation, (double)g->gamma, (double)g->sky, (double)g->shadow[0],
                (double)g->shadow[1], (double)g->shadow[2], (double)g->light[0], (double)g->light[1], (double)g->light[2],
                (double)g->night);
    }
    fprintf(out, "\"look\":{");
    rs64_land_look_write(out, rs64_land_look(m->level));
    fprintf(out, "}}\n");
    fclose(out);
}

static void write_shared(const Rs64LandMap *m) {
    s8 *grain = malloc((size_t)RS64_LAND_GRAIN_SIZE * RS64_LAND_GRAIN_SIZE * 4);
    FILE *out = create("map.bin");
    int level;

    fwrite(m->texels, sizeof(float) * 4, (size_t)m->width * m->height, out);
    fclose(out);
    out = create("paint.glsl");
    fputs(rs64_gles_land_paint, out);
    fclose(out);
    if (grain == NULL) {
        fail("out of memory");
    }
    out = create("grain.bin");
    for (level = 0; level < RS64_LAND_GRAIN_LEVELS; level++) {
        int size = RS64_LAND_GRAIN_SIZE >> level;
        rs64_land_grain(level, grain);
        fwrite(grain, 4, (size_t)size * size, out);
    }
    fclose(out);
    free(grain);
}

static void shoot_looks(const Rs64GfxFrame *f) {
    rs64_gles_set_land(0);
    rs64_gles_draw_frame(f);
    save("n64");
    rs64_gles_set_land(1);
    rs64_land_look_override = NULL;
    rs64_gles_draw_frame(f);
    save("now");
    if (given != NULL) {
        rs64_land_look_override = given;
        rs64_gles_draw_frame(f);
        save("new");
    }
}

static void drawn(const Rs64GfxFrame *f, int pass) {
    Rs64LandMap map;

    if (drawing || pass != RS64_PASS_TOP || !f->sun.on || f->scene_end == 0) {
        return;
    }
    seen++;
    if (seen > GIVE_UP) {
        fail("the frames never came");
    }
    if (seen >= wanted[shots]) {
        drawing = 1;
        if (getenv("RS64_LAND_PARTS") == NULL) {
            shoot_looks(f);
        } else {
            if (!rs64_land_map(&map)) {
                fail("the level has no ground");
            }
            if (shots == 0) {
                write_shared(&map);
            }
            write_facts(f, &map);
            free(map.texels);
            shoot_parts(f);
        }
        drawing = 0;
        if (++shots == wanted_count) {
            _exit(0);
        }
    }
    ((Rs64GfxFrame *)f)->draw_count = 0;
}

void rs64_land_tool_install(void) {
    const char *path = getenv("RS64_LAND_LOOK");
    const char *frames = getenv("RS64_LAND_FRAMES");
    char *end;

    if (path != NULL) {
        if (!rs64_land_look_load(path, &chosen)) {
            fprintf(stderr, "RS64_LAND_LOOK: %s is not a full set of terrain settings\n", path);
            exit(1);
        }
        given = rs64_land_look_override = &chosen;
    }
    folder = getenv("RS64_LAND_SHOTS");
    if (folder == NULL) {
        return;
    }
    for (frames = frames != NULL ? frames : "60"; wanted_count < SHOTS; frames = end + 1) {
        wanted[wanted_count] = (int)strtol(frames, &end, 10);
        if (end == frames || (wanted_count > 0 && wanted[wanted_count] <= wanted[wanted_count - 1])) {
            fail("RS64_LAND_FRAMES is not a rising list of frames");
        }
        wanted_count++;
        if (*end != ',') {
            break;
        }
    }
    rs64_gles_frame_hook = drawn;
}

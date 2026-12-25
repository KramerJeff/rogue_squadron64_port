#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "sky.h"
#include "sun.h"

#define MAPS 3
#define SMALL MAPS
#define ACROSS 8
#define DOWN 16
#define PART_STEP 29
#define LARGEST 1024
#define SMALLEST 512
#define EYE_DRIFT 0.012f
#define WIND_DRIFT 0.016f
#define WISP_DRIFT 0.005f
#define CLOUD_MIDDLE 1.2f
#define FARTHEST_DRIFT 0.35f
#define VECTORS 18

static const Rs64SkyLook mos_eisley = {
    .cloud_amount = 0.0f, .cloud_size = 2.6f, .cloud_height = 0.3f, .cloud_softness = 4.0f,
    .cloud_detail = 2.6f, .cloud_brightness = 0.82f, .cloud_shading = 0.25f, .wisps = 0.8f,
    .pattern = 3.0f, .wind_speed = 1.0f, .wind_angle = 21.0f, .haze_height = 0.2f,
    .haze = {0.8078f, 0.7765f, 0.6471f}, .horizon = 0.0f,
    .sky_low = {0.61f, 0.87f, 0.92f}, .sun = 0.0f,
    .sky_top = {0.4f, 0.73f, 0.85f}, .sun_brightness = 1.0f,
    .cloud_light = {0.9f, 0.97f, 0.96f}, .sun_size = 1.0f,
    .cloud_shade = {0.74f, 0.88f, 0.91f}, .sun_glow = 1.0f,
    .sun_colour = {1.0f, 0.94f, 0.8f}, .streaks = 0.0f,
    .wisp_colour = {0.88f, 0.96f, 0.96f}, .band_texture = 0.0f,
    .second_colour = {1.0f, 0.98f, 0.945f}, .second_amount = 0.0f,
    .breaks = 0.45f, .third_colour = {1.0f, 0.98f, 0.945f},
    .separate = 0.0f, .glow_colour = {0.97f, 0.97f, 0.9f},
    .horizon_glow = 0.9f, .eye = 0.0f, .overhead = 0.0f,
};

static const Rs64SkyLook barkhesh = {
    .cloud_amount = 0.58f, .cloud_size = 0.9f, .cloud_height = 0.3f, .cloud_softness = 4.0f,
    .cloud_detail = 3.0f, .cloud_brightness = 0.78f, .cloud_shading = 0.5f, .wisps = 0.7f,
    .pattern = 3.0f, .wind_speed = 1.25f, .wind_angle = 21.0f, .haze_height = 0.3f,
    .haze = {0.5176f, 0.7412f, 0.8392f}, .horizon = 0.0f,
    .sky_low = {0.36f, 0.6f, 0.76f}, .sun = 1.0f,
    .sky_top = {0.15f, 0.34f, 0.54f}, .sun_brightness = 0.48f,
    .cloud_light = {0.74f, 0.83f, 0.87f}, .sun_size = 0.93f,
    .cloud_shade = {0.52f, 0.66f, 0.76f}, .sun_glow = 1.0f,
    .sun_colour = {1.0f, 0.94f, 0.8f}, .streaks = 0.0f,
    .wisp_colour = {0.76f, 0.86f, 0.9f}, .band_texture = 0.0f,
    .second_colour = {1.0f, 0.98f, 0.945f}, .second_amount = 0.0f,
    .breaks = 0.45f, .third_colour = {1.0f, 0.98f, 0.945f},
    .separate = 0.0f, .glow_colour = {0.66f, 0.8f, 0.86f},
    .horizon_glow = 0.45f, .eye = 0.0f, .overhead = 0.0f,
};

static const Rs64SkyLook nonnah = {
    .cloud_amount = 1.1f, .cloud_size = 1.4f, .cloud_height = 0.6f, .cloud_softness = 2.6f,
    .cloud_detail = 2.4f, .cloud_brightness = 0.8f, .cloud_shading = 0.6f, .wisps = 0.4f,
    .pattern = 7.0f, .wind_speed = 1.0f, .wind_angle = 21.0f, .haze_height = 1.1f,
    .haze = {0.4824f, 0.5176f, 0.3882f}, .horizon = 0.112f,
    .sky_low = {0.65f, 0.65f, 0.39f}, .sun = 0.0f,
    .sky_top = {0.61f, 0.62f, 0.38f}, .sun_brightness = 1.0f,
    .cloud_light = {0.24f, 0.25f, 0.18f}, .sun_size = 1.0f,
    .cloud_shade = {0.53f, 0.6f, 0.48f}, .sun_glow = 1.0f,
    .sun_colour = {1.0f, 0.94f, 0.8f}, .streaks = 0.0f,
    .wisp_colour = {0.44f, 0.48f, 0.36f}, .band_texture = 0.0f,
    .second_colour = {1.0f, 0.98f, 0.945f}, .second_amount = 0.0f,
    .breaks = 0.0f, .third_colour = {1.0f, 0.98f, 0.945f},
    .separate = 0.0f, .glow_colour = {1.0f, 0.98f, 0.945f},
    .horizon_glow = 0.0f, .eye = 1.0f, .overhead = 0.95f,
};

#define KESSEL_SKY                                                                            \
    .cloud_amount = 0.44f, .cloud_size = 0.6f, .cloud_height = 0.35f, .cloud_softness = 4.0f, \
    .cloud_detail = 2.4f, .cloud_brightness = 0.63f, .cloud_shading = 0.5f, .wisps = 0.3f,    \
    .pattern = 3.0f, .wind_speed = 1.0f, .wind_angle = 21.0f, .haze_height = 0.2f,            \
    .haze = {0.549f, 0.1922f, 0.0314f},                                                       \
    .sky_low = {0.72f, 0.3f, 0.05f}, .sun = 0.0f,                                             \
    .sky_top = {0.6f, 0.25f, 0.07f}, .sun_brightness = 1.0f,                                  \
    .cloud_light = {0.81f, 0.36f, 0.08f}, .sun_size = 1.0f,                                   \
    .cloud_shade = {0.64f, 0.24f, 0.05f}, .sun_glow = 1.0f,                                   \
    .sun_colour = {1.0f, 0.94f, 0.8f}, .streaks = 1.0f,                                       \
    .wisp_colour = {0.6f, 0.38f, 0.16f}, .band_texture = 0.55f,                               \
    .second_colour = {0.5f, 0.42f, 0.21f}, .second_amount = 0.5f,                             \
    .breaks = 0.6f, .third_colour = {0.55f, 0.19f, 0.04f},                                    \
    .separate = 1.0f, .glow_colour = {1.0f, 0.98f, 0.945f},                                   \
    .horizon_glow = 0.0f, .eye = 0.0f, .overhead = 0.0f

static const Rs64SkyLook kessel_rescue = {KESSEL_SKY, .horizon = 0.045f};
static const Rs64SkyLook kessel_prison = {KESSEL_SKY, .horizon = 0.126f};

static const char *const vertex_source =
    "#version 300 es\n"
    "void main() {\n"
    "    gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
    "}\n";

static const char bake_source[] =
    "layout(location = 0) out vec4 cloud;\n"
    "layout(location = 1) out vec4 wisps;\n"
    "void main() {\n"
    "    vec2 here = gl_FragCoord.xy + u_sky[12].xy;\n"
    "    vec2 g = (here / u_sky[10].w * 2.0 - 1.0) * 0.91;\n"
    "    float far = dot(g, g);\n"
    "    cloud = wisps = vec4(0.0);\n"
    "    if (far > 0.8281) return;\n"
    "    vec2 q = g * 2.0 / (1.0 - far);\n"
    "    float jitter = 0.25 + 0.5 * fract(52.9829189 * fract(dot(here, vec2(0.06711056, 0.00583715))));\n"
    "    cloud = sky_clouds(q, u_sky[10].xy, u_sky[12].z, u_sky[9].xyz, jitter);\n"
    "    wisps = vec4(sky_wisps(q, u_sky[11].xy, u_sky[12].z));\n"
    "}\n";

typedef struct {
    float time;
    float cloud[2], wisps[2];
} Drift;

static struct {
    GLuint program, vao, buffer;
    GLuint fbo[MAPS + 1], texture[2][MAPS + 1];
    Drift drift[MAPS];
    const Rs64SkyLook *look;
    float towards[3];
    float time;
    int size;
    int before, now, next;
    int step;
    int failed;
} pass;

const Rs64SkyLook *rs64_sky_override;

const Rs64SkyLook *rs64_sky_for(u8 scene_look) {
    switch (scene_look) {
        case 1:
            return &mos_eisley;
        case 2:
            return &barkhesh;
        case 3:
            return &nonnah;
        case 9:
            return &kessel_rescue;
        case 10:
            return &kessel_prison;
        default:
            return NULL;
    }
}

int rs64_gles_sky_kind(const Rs64GfxDraw *d) {
    u32 l = d->othermode_l;
    int see_through = (l & FORCE_BL) && ((l >> 20) & 3) == G_BL_CLR_MEM && ((l >> 16) & 3) != 2;

    if (!d->sunlit || !d->far_sky || d->screen_space || d->light || (l & Z_CMP) || d->prim_z < RS64_FAR_PRIM_Z) {
        return RS64_SUNLIT_NONE;
    }
    return see_through ? RS64_SUNLIT_BODY : rs64_gfx_at_far_plane(d) ? RS64_SUNLIT_SKY : RS64_SUNLIT_NONE;
}

void rs64_gles_sky_forget(void) {
    memset(&pass, 0, sizeof(pass));
}

static int make_program(void) {
    static const char *const parts[] = {"#version 300 es\nprecision highp float;\n", rs64_gles_sky_block,
                                        rs64_gles_sky_clouds, bake_source};
    char source[16384];
    size_t at = 0;
    unsigned i;

    if (pass.program != 0) {
        return 1;
    }
    for (i = 0; i < sizeof(parts) / sizeof(parts[0]); i++) {
        at += (size_t)snprintf(source + at, sizeof(source) - at, "%s", parts[i]);
    }
    pass.program = rs64_gles_link(&vertex_source, 1, source);
    if (pass.program == 0) {
        return 0;
    }
    RS64_GL(glUniformBlockBinding)(pass.program, RS64_GL(glGetUniformBlockIndex)(pass.program, "Sky"), RS64_GLES_SKY_BLOCK);
    RS64_GL(glGenVertexArrays)(1, &pass.vao);
    RS64_GL(glGenBuffers)(1, &pass.buffer);
    return 1;
}

int rs64_gles_sky_warm(void) {
    int cold = pass.program == 0;

    return !pass.failed && make_program() && cold;
}

static int make_picture(int i, int width, int height) {
    static const GLenum formats[2] = {GL_RGBA8, GL_R8};
    static const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
    int kind;

    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[i]);
    for (kind = 0; kind < 2; kind++) {
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture[kind][i]);
        RS64_GL(glTexStorage2D)(GL_TEXTURE_2D, 1, formats[kind], width, height);
        RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        RS64_GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, both[kind], GL_TEXTURE_2D, pass.texture[kind][i], 0);
    }
    RS64_GL(glDrawBuffers)(2, both);
    return RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static int make_maps(int size) {
    int i;

    if (pass.size == size) {
        return 1;
    }
    if (pass.size != 0) {
        RS64_GL(glDeleteTextures)(2 * (MAPS + 1), pass.texture[0]);
        RS64_GL(glDeleteFramebuffers)(MAPS + 1, pass.fbo);
    }
    pass.look = NULL;
    pass.size = size;
    RS64_GL(glGenTextures)(2 * (MAPS + 1), pass.texture[0]);
    RS64_GL(glGenFramebuffers)(MAPS + 1, pass.fbo);
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SKY_UNIT);
    for (i = 0; i < MAPS; i++) {
        if (!make_picture(i, size, size)) {
            return 0;
        }
    }
    return make_picture(SMALL, size / ACROSS, size / DOWN);
}

static Drift drift_at(const Rs64SkyLook *l, float time, const float *eye) {
    float angle = l->wind_angle * 0.0174533f;
    float wind[2] = {cosf(angle) * l->wind_speed * time, sinf(angle) * l->wind_speed * time};
    float slide = 1.0f - l->streaks;
    Drift d;
    int i;

    d.time = time;
    for (i = 0; i < 2; i++) {
        d.cloud[i] = (eye[i * 2] * EYE_DRIFT + wind[i] * WIND_DRIFT) * slide;
        d.wisps[i] = wind[i] * WISP_DRIFT * 0.8f * slide;
    }
    return d;
}

static void look_constants(float k[VECTORS][4]) {
    memset(k, 0, VECTORS * sizeof(k[0]));
    memcpy(k, pass.look, offsetof(Rs64SkyLook, wisp_colour));
    memcpy(k[13], pass.look->wisp_colour, sizeof(*pass.look) - offsetof(Rs64SkyLook, wisp_colour));
    k[9][0] = pass.towards[0];
    k[9][1] = -pass.towards[1];
    k[9][2] = pass.towards[2];
    k[10][3] = (float)pass.size;
}

static void send(float k[VECTORS][4]) {
    RS64_GL(glBindBuffer)(GL_UNIFORM_BUFFER, pass.buffer);
    RS64_GL(glBufferData)(GL_UNIFORM_BUFFER, VECTORS * sizeof(k[0]), k, GL_STREAM_DRAW);
    RS64_GL(glBindBufferBase)(GL_UNIFORM_BUFFER, RS64_GLES_SKY_BLOCK, pass.buffer);
}

static void paint(int map, int target, int x, int y, int width, int height) {
    static const GLenum both[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT0 + 1};
    float k[VECTORS][4];

    look_constants(k);
    memcpy(k[10], pass.drift[map].cloud, sizeof(pass.drift[map].cloud));
    memcpy(k[11], pass.drift[map].wisps, sizeof(pass.drift[map].wisps));
    k[12][0] = (float)x;
    k[12][1] = (float)y;
    k[12][2] = pass.drift[map].time;
    send(k);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[target]);
    RS64_GL(glInvalidateFramebuffer)(GL_FRAMEBUFFER, 2, both);
    RS64_GL(glViewport)(0, 0, width, height);
    RS64_GL(glDisable)(GL_BLEND);
    RS64_GL(glDisable)(GL_DEPTH_TEST);
    RS64_GL(glDisable)(GL_CULL_FACE);
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glDisable)(GL_SAMPLE_ALPHA_TO_COVERAGE);
    RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    RS64_GL(glUseProgram)(pass.program);
    RS64_GL(glBindVertexArray)(pass.vao);
    RS64_GL(glDrawArrays)(GL_TRIANGLES, 0, 3);
}

static int across(void) {
    return pass.look->separate > 0.0f ? 2 * ACROSS : ACROSS;
}

static void paint_part(int map, int part) {
    int tile = part * PART_STEP % (across() * DOWN);
    int width = pass.size / across();
    int height = pass.size / DOWN;
    int x = tile % across() * width;
    int y = tile / across() * height;
    int kind;

    paint(map, SMALL, x, y, width, height);
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SKY_UNIT);
    for (kind = 0; kind < 2; kind++) {
        RS64_GL(glReadBuffer)(GL_COLOR_ATTACHMENT0 + (GLenum)kind);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture[kind][map]);
        RS64_GL(glCopyTexSubImage2D)(GL_TEXTURE_2D, 0, x, y, 0, 0, width, height);
    }
}

static int must_start(const Rs64SkyLook *look, const Rs64GfxFrame *f, const Drift *here) {
    const float *baked = pass.drift[pass.now].cloud;

    return pass.look != look || memcmp(pass.towards, f->sun.towards, sizeof(pass.towards)) != 0 || f->sky_time < pass.time ||
           hypotf(here->cloud[0] - baked[0], here->cloud[1] - baked[1]) > FARTHEST_DRIFT;
}

static void start(const Rs64SkyLook *look, const Rs64GfxFrame *f, const Drift *here) {
    pass.look = look;
    memcpy(pass.towards, f->sun.towards, sizeof(pass.towards));
    pass.before = pass.now = 0;
    pass.next = 1;
    pass.step = 0;
    pass.drift[0] = *here;
    paint(0, 0, 0, 0, pass.size, pass.size);
}

static void go_on(const Drift *here) {
    if (pass.step == 0) {
        pass.drift[pass.next] = *here;
    }
    paint_part(pass.next, pass.step);
    if (++pass.step == across() * DOWN) {
        pass.before = pass.now;
        pass.now = pass.next;
        pass.next = MAPS - pass.before - pass.now;
        pass.step = 0;
    }
}

static void shift(float out[4], const Drift *here, const Drift *baked) {
    int i;

    for (i = 0; i < 2; i++) {
        out[i] = (here->cloud[i] - baked->cloud[i]) / CLOUD_MIDDLE;
        out[2 + i] = (here->wisps[i] - baked->wisps[i]) / 0.8f;
    }
}

static void bind_maps(void) {
    int i;

    for (i = 0; i < RS64_GLES_SKY_UNITS; i++) {
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SKY_UNIT + i);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture[i / 2][i % 2 ? pass.now : pass.before]);
        RS64_GL(glBindSampler)(RS64_GLES_SKY_UNIT + i, 0);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

static int map_size(int height) {
    int size = height < LARGEST ? height : LARGEST;

    return (size > SMALLEST ? size : SMALLEST) / DOWN * DOWN;
}

int rs64_gles_sky_begin(const Rs64GfxFrame *f, int height) {
    const Rs64SkyLook *look = rs64_sky_override != NULL ? rs64_sky_override : rs64_sky_for(f->scene_look);
    float k[VECTORS][4];
    Drift here;

    if (look == NULL || !f->sky || !f->sun.on || f->scene_end == 0 || pass.failed) {
        return 0;
    }
    if (!make_program() || !make_maps(map_size(height))) {
        fprintf(stderr, "gles: no new sky: the pass cannot be made\n");
        pass.failed = 1;
        return 0;
    }
    here = drift_at(look, f->sky_time, f->sun.eye);
    if (must_start(look, f, &here)) {
        start(look, f, &here);
    } else if (f->sky_time != pass.time) {
        go_on(&here);
    }
    pass.time = f->sky_time;
    look_constants(k);
    k[10][2] = pass.step / (float)(across() * DOWN);
    shift(k[11], &here, &pass.drift[pass.before]);
    shift(k[12], &here, &pass.drift[pass.now]);
    send(k);
    bind_maps();
    return 1;
}

void rs64_gles_sky_unbind(void) {
    int i;

    for (i = 0; i < RS64_GLES_SKY_UNITS; i++) {
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SKY_UNIT + i);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, 0);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

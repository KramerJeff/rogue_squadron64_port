#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "sun.h"
#include "trench.h"
#include "../land.h"
#include "../perf.h"
#include "../trench.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif

#define SINK_FROM 4096.0f
#define SINK_TO 8192.0f
#define FAR_BAND 0.9999f
#define NAME(x) #x
#define TEXT(x) NAME(x)
#define SUN_WIDE 4096
#define SUN_TALL 4096

static const float look[3][4] = {
    {0.72f, 0.60f, 0.042f, 0.36f},
    {0.13f, 0.6f, 0.95f, 0.0f},
    {0.985f, 0.985f, 1.025f, 0.0f},
};

static const char film_fragment[] =
    "uniform mediump sampler2D u_film;\n"
    "uniform mediump sampler2D u_film_lamps;\n"
    "uniform highp sampler2DShadow u_film_sun;\n"
    "float film_sun(vec3 n) {\n"
    "    vec3 p = (u_film_light * vec4(v_world + n * 0.06, 1.0)).xyz * 0.5 + 0.5;\n"
    "    if (max(abs(p.x - 0.5), abs(p.y - 0.5)) > 0.5) return 1.0;\n"
    "    vec2 texel = 0.5 / vec2(textureSize(u_film_sun, 0));\n"
    "    float lit = texture(u_film_sun, p + vec3(texel.x, texel.y * 0.4, 0.0)) + texture(u_film_sun, p + vec3(-texel.x * 0.4, texel.y, 0.0));\n"
    "    lit += texture(u_film_sun, p + vec3(-texel.x, -texel.y * 0.4, 0.0)) + texture(u_film_sun, p + vec3(texel.x * 0.4, -texel.y, 0.0));\n"
    "    return lit * 0.25;\n"
    "}\n"
    "vec3 film_paint(vec3 n, vec3 tone, float open, float shift, vec3 lamps) {\n"
    "    vec3 side = abs(n);\n"
    "    vec3 across = dFdx(v_world), down = dFdy(v_world);\n"
    "    vec2 at, gx, gy;\n"
    "    vec3 lane;\n"
    "    if (side.y >= max(side.x, side.z)) {\n"
    "        at = v_world.xz; gx = across.xz; gy = down.xz; lane = vec3(1.0, 0.0, 0.0);\n"
    "    } else if (side.x > side.z) {\n"
    "        at = v_world.zy; gx = across.zy; gy = down.zy; lane = vec3(0.0, 1.0, 0.0);\n"
    "    } else {\n"
    "        at = v_world.xy; gx = across.xy; gy = down.xy; lane = vec3(0.0, 0.0, 1.0);\n"
    "    }\n"
    "    vec4 t = textureGrad(u_film, at * 0.25 + vec2(0.37, 0.71) * shift, gx * 0.25, gy * 0.25);\n"
    "    float up = dot(n, u_towards.xyz);\n"
    "    float facing = smoothstep(0.02, 0.2, up);\n"
    "    float sun = facing;\n"
    "    if (facing > 0.0) sun *= film_sun(n);\n"
    "#ifdef FILM_NEAR_SUN\n"
    "    if (sun > 0.0) sun *= sun_seen(1.0);\n"
    "#endif\n"
    "    float deep = clamp((v_world.y - u_film_look[1].w) / 9.3, 0.0, 1.0);\n"
    "    float bounce = max(dot(n.xz, -normalize(u_towards.xz)), 0.0) * mix(1.0, u_film_look[1].y, deep);\n"
    "    float soft = (u_film_look[0].z + FILM_LIFT + bounce * u_film_look[0].w + max(-n.y, 0.0) * u_film_look[1].x) * open;\n"
    "    float spot = min(textureGrad(u_film_lamps, at * 0.25 + vec2(0.37, 0.71) * shift, gx * 0.25, gy * 0.25).r * 1.5, 1.0);\n"
    "    float own = min(t.a * 1.34, 1.15);\n"
    "    float lit = (dot(t.rgb, lane) * 1.3 + t.a * 0.2) * mix(u_film_look[0].x, u_film_look[0].y, lane.x);\n"
    "    vec3 c = tone * (lit * sun * mix(0.7, 1.0, open) + own * soft) * u_film_look[2].rgb;\n"
    "    c += tone * own * lamps;\n"
    "    return mix(c, vec3(1.0, 0.97, 0.88) * u_film_look[1].z, spot);\n"
    "}\n";

static const char shell_vertex[] =
    "layout(location = 0) in vec3 a_place;\n"
    "layout(location = 1) in vec4 a_normal;\n"
    "layout(location = 2) in vec4 a_tone;\n"
    "layout(location = 3) in vec3 a_sink;\n"
    "uniform highp mat4 u_film_clip;\n"
    "uniform highp vec3 u_film_far;\n"
    "out vec3 v_world;\n"
    "flat out vec4 v_normal;\n"
    "out vec4 v_tone;\n"
    "void main() {\n"
    "    float sunk = smoothstep(" TEXT(SINK_FROM) ", " TEXT(SINK_TO) ", (u_film_clip * vec4(a_place, 1.0)).w);\n"
    "    v_world = a_place + a_sink * " TEXT(RS64_TRENCH_SINK) " * sunk;\n"
    "    vec4 a_pos = u_film_clip * vec4(v_world, 1.0);\n"
    "    v_normal = a_normal;\n"
    "    v_tone = a_tone;\n"
    "    float w = a_pos.w;\n"
    "    vec2 sw = vec2(a_pos.x * u_vp_scale.x + u_vp_trans.x * w, a_pos.y * u_vp_scale.y + u_vp_trans.y * w);\n"
    "    gl_Position = vec4((sw.x + u_xoff * w) / u_fb.x * 2.0 - w, w - (sw.y * u_ymap.x + u_ymap.y * w) * 2.0, a_pos.z * u_film_far.x + w * u_film_far.y + u_film_far.z, w);\n"
    "}\n";

static const char sun_vertex[] =
    "layout(location = 0) in vec3 a_place;\n"
    "void main() { gl_Position = u_film_light * vec4(a_place, 1.0); }\n";

typedef struct {
    GLuint program;
    GLint clip, far;
} Shell;

static struct {
    GLuint picture, lamps, picture_sampler;
    GLuint sun, sun_sampler;
    GLuint vao, buffer[2];
    u32 generation;
    Rs64TrenchPart *parts;
    u32 part_count;
    float light[16];
    float surface;
    Shell shell[2];
    float clip[16];
    int current;
} held;
static int failed;

void rs64_gles_trench_source(char *out, size_t size, int sun, int model) {
    snprintf(out, size,
             "#version 300 es\n"
             "precision highp float;\n"
             "%s%s%s%s%s%s"
             "out vec4 o;\n"
             "%s",
             rs64_gles_sun_block, model ? "#define FILM_LIFT 0.055\n" : "#define FILM_LIFT 0.0\n",
             sun ? "#define FILM_NEAR_SUN\n" : "", sun ? rs64_gles_sun_fragment : "in vec3 v_world;\n",
             rs64_gles_lamp_fragment, film_fragment,
             model ? "in vec4 v_col;\n"
                     "void main() {\n"
                     "    vec3 n = normalize(cross(dFdx(v_world), dFdy(v_world)));\n"
                     "    n = dot(n, u_sun_eye.xyz - v_world) < 0.0 ? -n : n;\n"
                     "    o = vec4(film_paint(n, v_col.rgb, 1.0, 0.0, lamp_light(n)), 1.0);\n"
                     "}\n"
                   : "flat in vec4 v_normal;\n"
                     "in vec4 v_tone;\n"
                     "void main() {\n"
                     "    vec3 n = normalize(v_normal.xyz);\n"
                     "    o = vec4(film_paint(n, v_tone.rgb, v_tone.a, v_normal.w, lamp_light(n)), 1.0);\n"
                     "}\n");
}

void rs64_gles_trench_units(unsigned int program) {
    GLint at = RS64_GL(glGetUniformLocation)(program, "u_film");

    if (at >= 0) {
        RS64_GL(glUniform1i)(at, RS64_GLES_TRENCH_UNIT);
    }
    at = RS64_GL(glGetUniformLocation)(program, "u_film_lamps");
    if (at >= 0) {
        RS64_GL(glUniform1i)(at, RS64_GLES_TRENCH_LAMPS_UNIT);
    }
    at = RS64_GL(glGetUniformLocation)(program, "u_film_sun");
    if (at >= 0) {
        RS64_GL(glUniform1i)(at, RS64_GLES_TRENCH_SUN_UNIT);
    }
}

static GLuint block_program(const char *vertex_code, const char *fragment) {
    const char *vertex[] = {"#version 300 es\n", rs64_gles_draw_block, rs64_gles_sun_block, vertex_code};
    GLuint p = rs64_gles_link(vertex, 4, fragment);
    GLuint block;

    if (p == 0) {
        return 0;
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Draw");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_DRAW_BLOCK);
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Sun");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_SUN_BLOCK);
    }
    return p;
}

int rs64_gles_trench_program(int sun) {
    Shell *s = &held.shell[sun != 0];
    char source[16384];

    held.current = sun != 0;
    if (s->program != 0) {
        return 1;
    }
    rs64_gles_trench_source(source, sizeof(source), sun, 0);
    s->program = block_program(shell_vertex, source);
    if (s->program == 0) {
        failed = 1;
        return 0;
    }
    s->clip = RS64_GL(glGetUniformLocation)(s->program, "u_film_clip");
    s->far = RS64_GL(glGetUniformLocation)(s->program, "u_film_far");
    RS64_GL(glUseProgram)(s->program);
    rs64_gles_trench_units(s->program);
    if (sun) {
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(s->program, "u_sun_map"), RS64_GLES_SUN_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(s->program, "u_sun_depth"), RS64_GLES_SUN_DEPTH_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(s->program, "u_hills"), RS64_GLES_TRENCH_UNIT);
    }
    return 1;
}

static GLuint wall_texture(GLenum kept, GLenum format, const u8 *texels) {
    GLuint made = 0;

    RS64_GL(glGenTextures)(1, &made);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, made);
    RS64_GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 4);
    RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, (GLint)kept, RS64_TRENCH_PICTURE, RS64_TRENCH_PICTURE, 0, format, GL_UNSIGNED_BYTE, texels);
    RS64_GL(glGenerateMipmap)(GL_TEXTURE_2D);
    return made;
}

static int make_picture(float aniso) {
    size_t texels = (size_t)RS64_TRENCH_PICTURE * RS64_TRENCH_PICTURE;
    u8 *rgba = malloc(texels * 4);
    u8 *lamps = malloc(texels);
    int ready = rgba != NULL && lamps != NULL && rs64_trench_picture(rgba, lamps);

    if (ready) {
        held.picture = wall_texture(GL_RGBA8, GL_RGBA, rgba);
        held.lamps = wall_texture(GL_R8, GL_RED, lamps);
    }
    free(rgba);
    free(lamps);
    if (!ready) {
        return 0;
    }
    RS64_GL(glGenSamplers)(1, &held.picture_sampler);
    RS64_GL(glSamplerParameteri)(held.picture_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    RS64_GL(glSamplerParameteri)(held.picture_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (aniso > 1.0f) {
        RS64_GL(glSamplerParameterf)(held.picture_sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
    }
    return 1;
}

static void sun_matrix(const float low[3], const float high[3], const float towards[3], float out[16]) {
    float flat = hypotf(towards[0], towards[2]);
    float way[3][3] = {{towards[2] / flat, 0.0f, -towards[0] / flat}, {0}, {-towards[0], -towards[1], -towards[2]}};
    int i;
    int k;

    way[1][0] = towards[1] * way[0][2] - towards[2] * way[0][1];
    way[1][1] = towards[2] * way[0][0] - towards[0] * way[0][2];
    way[1][2] = towards[0] * way[0][1] - towards[1] * way[0][0];
    memset(out, 0, 16 * sizeof(*out));
    for (i = 0; i < 3; i++) {
        float least = INFINITY;
        float most = -INFINITY;
        for (k = 0; k < 8; k++) {
            float d = (k & 1 ? high : low)[0] * way[i][0] + (k & 2 ? high : low)[1] * way[i][1] + (k & 4 ? high : low)[2] * way[i][2];
            least = fminf(least, d);
            most = fmaxf(most, d);
        }
        for (k = 0; k < 3; k++) {
            out[k * 4 + i] = way[i][k] * 2.0f / (most - least);
        }
        out[12 + i] = -(most + least) / (most - least);
    }
    out[15] = 1.0f;
}

static int draw_sun(u32 indices) {
    static const char nothing[] = "#version 300 es\nvoid main() {}\n";
    GLenum none = GL_NONE;
    GLuint fbo = 0;
    GLuint buffer = 0;
    GLuint program = block_program(sun_vertex, nothing);
    Rs64SunConstants k;
    int ready;

    if (program == 0) {
        return 0;
    }
    if (held.sun == 0) {
        RS64_GL(glGenTextures)(1, &held.sun);
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_TRENCH_SUN_UNIT);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, held.sun);
        RS64_GL(glTexStorage2D)(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT16, SUN_WIDE, SUN_TALL);
        RS64_GL(glGenSamplers)(1, &held.sun_sampler);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        RS64_GL(glSamplerParameteri)(held.sun_sampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    }
    memset(&k, 0, sizeof(k));
    memcpy(k.film_light, held.light, sizeof(k.film_light));
    RS64_GL(glGenBuffers)(1, &buffer);
    RS64_GL(glBindBuffer)(GL_UNIFORM_BUFFER, buffer);
    RS64_GL(glBufferData)(GL_UNIFORM_BUFFER, sizeof(k), &k, GL_STREAM_DRAW);
    RS64_GL(glBindBufferBase)(GL_UNIFORM_BUFFER, RS64_GLES_SUN_BLOCK, buffer);
    RS64_GL(glGenFramebuffers)(1, &fbo);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, held.sun, 0);
    RS64_GL(glDrawBuffers)(1, &none);
    RS64_GL(glReadBuffer)(GL_NONE);
    ready = RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (ready) {
        RS64_GL(glViewport)(0, 0, SUN_WIDE, SUN_TALL);
        RS64_GL(glDisable)(GL_SCISSOR_TEST);
        RS64_GL(glDisable)(GL_BLEND);
        RS64_GL(glDisable)(GL_CULL_FACE);
        RS64_GL(glEnable)(GL_DEPTH_TEST);
        RS64_GL(glDepthFunc)(GL_LEQUAL);
        RS64_GL(glDepthMask)(GL_TRUE);
        RS64_GL(glClearDepthf)(1.0f);
        RS64_GL(glClear)(GL_DEPTH_BUFFER_BIT);
        RS64_GL(glEnable)(GL_POLYGON_OFFSET_FILL);
        RS64_GL(glPolygonOffset)(1.5f, 2.0f);
        RS64_GL(glUseProgram)(program);
        RS64_GL(glDrawElements)(GL_TRIANGLES, (GLsizei)indices, GL_UNSIGNED_INT, NULL);
        RS64_GL(glDisable)(GL_POLYGON_OFFSET_FILL);
        RS64_GL(glDisable)(GL_DEPTH_TEST);
    }
    RS64_GL(glDeleteFramebuffers)(1, &fbo);
    RS64_GL(glDeleteBuffers)(1, &buffer);
    RS64_GL(glDeleteProgram)(program);
    return ready;
}

static void attribute(GLuint at, GLint size, GLenum type, GLboolean normalized, size_t offset) {
    RS64_GL(glEnableVertexAttribArray)(at);
    RS64_GL(glVertexAttribPointer)(at, size, type, normalized, sizeof(Rs64TrenchCorner), (void *)offset);
}

static int make_shell(const float towards[3]) {
    Rs64TrenchShell s;
    float low[3] = {INFINITY, INFINITY, INFINITY};
    float high[3] = {-INFINITY, -INFINITY, -INFINITY};
    GLint before = 0;
    int ready;
    u32 i;
    int k;

    if (!rs64_trench_shell(&s)) {
        return 0;
    }
    for (i = 0; i < s.part_count; i++) {
        for (k = 0; k < 3; k++) {
            low[k] = fminf(low[k], s.parts[i].low[k]);
            high[k] = fmaxf(high[k], s.parts[i].high[k]);
        }
    }
    RS64_GL(glGetIntegerv)(GL_VERTEX_ARRAY_BINDING, &before);
    if (held.vao == 0) {
        RS64_GL(glGenVertexArrays)(1, &held.vao);
        RS64_GL(glGenBuffers)(2, held.buffer);
    }
    RS64_GL(glBindVertexArray)(held.vao);
    RS64_GL(glBindBuffer)(GL_ARRAY_BUFFER, held.buffer[0]);
    RS64_GL(glBufferData)(GL_ARRAY_BUFFER, (GLsizeiptr)(s.corner_count * sizeof(*s.corners)), s.corners, GL_STATIC_DRAW);
    RS64_GL(glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, held.buffer[1]);
    RS64_GL(glBufferData)(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(s.index_count * sizeof(*s.indices)), s.indices, GL_STATIC_DRAW);
    attribute(0, 3, GL_FLOAT, GL_FALSE, offsetof(Rs64TrenchCorner, place));
    attribute(1, 4, GL_BYTE, GL_TRUE, offsetof(Rs64TrenchCorner, normal));
    attribute(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Rs64TrenchCorner, tone));
    attribute(3, 3, GL_BYTE, GL_FALSE, offsetof(Rs64TrenchCorner, sink));
    sun_matrix(low, high, towards, held.light);
    held.surface = high[1] - 10.0f;
    ready = draw_sun(s.index_count);
    RS64_GL(glBindVertexArray)((GLuint)before);
    free(held.parts);
    held.parts = s.parts;
    held.part_count = s.part_count;
    held.generation = s.generation;
    s.parts = NULL;
    rs64_trench_free(&s);
    return ready;
}

static int invert(const float m[16], float out[16]) {
    float a[4][8];
    int i;
    int j;
    int k;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            a[i][j] = m[i * 4 + j];
            a[i][4 + j] = i == j;
        }
    }
    for (i = 0; i < 4; i++) {
        int best = i;
        for (j = i + 1; j < 4; j++) {
            best = fabsf(a[j][i]) > fabsf(a[best][i]) ? j : best;
        }
        if (a[best][i] == 0.0f) {
            return 0;
        }
        for (k = 0; k < 8; k++) {
            float t = a[i][k];
            a[i][k] = a[best][k];
            a[best][k] = t;
        }
        for (j = 0; j < 4; j++) {
            float part = j == i ? 0.0f : a[j][i] / a[i][i];
            for (k = 0; k < 8; k++) {
                a[j][k] -= part * a[i][k];
            }
        }
        for (k = 7; k >= 0; k--) {
            a[i][k] /= a[i][i];
        }
    }
    for (i = 0; i < 16; i++) {
        out[i] = a[i / 4][4 + i % 4];
    }
    return 1;
}

static void bind(int unit, GLuint texture, GLuint sampler) {
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + unit);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, texture);
    RS64_GL(glBindSampler)(unit, sampler);
}

int rs64_gles_trench_picture(float aniso) {
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_TRENCH_UNIT);
    if (held.picture == 0 && !make_picture(aniso)) {
        return 0;
    }
    bind(RS64_GLES_TRENCH_UNIT, held.picture, held.picture_sampler);
    bind(RS64_GLES_TRENCH_LAMPS_UNIT, held.lamps, held.picture_sampler);
    return 1;
}

int rs64_gles_trench_begin(const Rs64GfxFrame *f, float aniso) {
    float towards[3];
    int ready;

    if (failed || !f->sun.on || !rs64_trench_sun(towards) || !invert(f->sun.world, held.clip)) {
        return 0;
    }
    ready = rs64_gles_trench_picture(aniso) && (held.generation == rs64_land_generation() || make_shell(towards));
    if (ready) {
        bind(RS64_GLES_TRENCH_SUN_UNIT, held.sun, held.sun_sampler);
    } else {
        failed = 1;
        fprintf(stderr, "gles: no film trench on this device\n");
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    return ready;
}

void rs64_gles_trench_constants(Rs64SunConstants *k) {
    memcpy(k->film_light, held.light, sizeof(k->film_light));
    memcpy(k->film_look, look, sizeof(k->film_look));
    k->film_look[1][3] = held.surface;
}

static int in_view(const Rs64TrenchPart *p, float *nearest, int *beyond) {
    int outside[5] = {0};
    int i;
    int k;

    *nearest = INFINITY;
    *beyond = 0;
    for (i = 0; i < 8; i++) {
        float at[3] = {(i & 1 ? p->high : p->low)[0], (i & 2 ? p->high : p->low)[1], (i & 4 ? p->high : p->low)[2]};
        float clip[4];
        for (k = 0; k < 4; k++) {
            clip[k] = at[0] * held.clip[k] + at[1] * held.clip[4 + k] + at[2] * held.clip[8 + k] + held.clip[12 + k];
        }
        *nearest = fminf(*nearest, clip[3]);
        *beyond += clip[2] > clip[3] * FAR_BAND;
        outside[0] += clip[0] > clip[3] * 1.4f;
        outside[1] += clip[0] < clip[3] * -1.4f;
        outside[2] += clip[1] > clip[3] * 1.4f;
        outside[3] += clip[1] < clip[3] * -1.4f;
        outside[4] += clip[3] <= 0.0f;
    }
    for (k = 0; k < 5; k++) {
        if (outside[k] == 8) {
            return 0;
        }
    }
    return 1;
}

static void draw_run(u32 first, u32 count) {
    if (count != 0) {
        RS64_GL(glDrawElements)(GL_TRIANGLES, (GLsizei)count, GL_UNSIGNED_INT, (void *)((size_t)first * sizeof(u32)));
        rs64_perf_count(RS64_PERF_DRAWS, 1);
        rs64_perf_count(RS64_PERF_VERTICES, count);
    }
}

static void draw_parts(int far) {
    u32 first = 0;
    u32 count = 0;
    u32 i;

    for (i = 0; i < held.part_count; i++) {
        const Rs64TrenchPart *p = &held.parts[i];
        float nearest;
        int beyond;

        if (!in_view(p, &nearest, &beyond) || beyond == (far ? 0 : 8)) {
            continue;
        }
        if (first + count != p->first_index) {
            draw_run(first, count);
            first = p->first_index;
            count = 0;
        }
        count += nearest < SINK_TO ? p->index_count : p->large_count;
    }
    draw_run(first, count);
}

void rs64_gles_trench_draw(int alone) {
    const Shell *s = &held.shell[held.current];
    const float *m = held.clip;
    float limit = (m[2] * m[3] + m[6] * m[7] + m[10] * m[11]) / (m[3] * m[3] + m[7] * m[7] + m[11] * m[11]);

    RS64_GL(glUseProgram)(s->program);
    RS64_GL(glUniformMatrix4fv)(s->clip, 1, GL_FALSE, held.clip);
    RS64_GL(glBindVertexArray)(held.vao);
    if (limit > 1.0f) {
        float end = (limit * m[15] - m[14]) / (limit - 1.0f);
        RS64_GL(glUniform3f)(s->far, 0.0f, 1.0f, alone ? -end : (FAR_BAND - 1.0f) * end);
        draw_parts(1);
        if (alone) {
            RS64_GL(glClearDepthf)(1.0f);
            RS64_GL(glClear)(GL_DEPTH_BUFFER_BIT);
        }
    }
    RS64_GL(glUniform3f)(s->far, 1.0f, 0.0f, 0.0f);
    draw_parts(0);
}

void rs64_gles_trench_unbind(void) {
    bind(RS64_GLES_TRENCH_UNIT, 0, 0);
    bind(RS64_GLES_TRENCH_LAMPS_UNIT, 0, 0);
    bind(RS64_GLES_TRENCH_SUN_UNIT, 0, 0);
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

void rs64_gles_trench_forget(void) {
    free(held.parts);
    memset(&held, 0, sizeof(held));
    failed = 0;
}

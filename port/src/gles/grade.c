#include <stdio.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "grade.h"

static const Rs64Grade mos_eisley = {0.385f, 1.09f, 1.045f, 0.95f, {1.02f, 0.97f, 0.93f}, {1.07f, 1.0f, 0.88f}, 0.0f};
static const Rs64Grade barkhesh = {0.15f, 1.25f, 0.88f, 0.9f, {1.0f, 1.0f, 1.0f}, {1.05f, 1.01f, 0.94f}, 0.0f};
static const Rs64Grade nonnah = {0.50f, 1.15f, 0.95f, 0.0f, {1.02f, 0.96f, 1.08f}, {1.05f, 0.97f, 1.16f}, 0.0f};
static const Rs64Grade corellia = {0.05f, 1.0f, 0.74f, 0.0f, {0.84f, 0.98f, 1.28f}, {0.96f, 1.0f, 1.06f}, 0.0f};
static const Rs64Grade gerrard = {0.30f, 1.20f, 0.82f, 0.0f, {0.84f, 0.90f, 1.28f}, {1.10f, 0.97f, 0.92f}, 0.0f};
static const Rs64Grade jade_moon = {0.15f, 1.35f, 0.74f, 0.0f, {0.98f, 0.96f, 1.02f}, {1.14f, 1.03f, 0.82f}, 0.12f};
static const Rs64Grade yards = {0.18f, 1.20f, 0.64f, 0.0f, {0.95f, 0.99f, 1.08f}, {1.06f, 1.0f, 0.92f}, 0.0f};
static const Rs64Grade kile = {0.20f, 1.20f, 0.68f, 0.9f, {1.04f, 0.98f, 0.94f}, {1.04f, 1.0f, 0.95f}, 0.0f};
static const Rs64Grade kessel = {0.35f, 1.0f, 0.80f, 0.0f, {0.92f, 0.97f, 1.22f}, {1.06f, 1.03f, 0.92f}, 0.0f};
static const Rs64Grade kessel_prison = {0.30f, 1.0f, 0.70f, 0.0f, {0.92f, 0.97f, 1.22f}, {1.06f, 1.03f, 0.92f}, 0.0f};
static const Rs64Grade taloraan = {0.35f, 1.1f, 0.85f, 0.0f, {1.02f, 0.94f, 0.96f}, {1.08f, 1.0f, 0.90f}, 0.0f};
static const Rs64Grade fest = {0.38f, 0.75f, 0.80f, 0.0f, {0.99f, 0.985f, 1.0f}, {1.04f, 1.02f, 0.97f}, 0.0f};
static const Rs64Grade chandrila = {0.30f, 1.20f, 0.80f, 0.9f, {0.97f, 1.02f, 0.97f}, {1.03f, 1.02f, 0.95f}, 0.0f};
static const Rs64Grade sullust = {0.30f, 1.15f, 0.72f, 0.0f, {1.04f, 0.97f, 0.95f}, {1.10f, 1.0f, 0.88f}, 0.0f};
static const Rs64Grade thyferra = {0.32f, 1.55f, 0.76f, 0.0f, {0.94f, 1.09f, 0.88f}, {1.0f, 1.0f, 0.99f}, 0.0f};
static const Rs64Grade calamari = {0.35f, 1.15f, 0.82f, 0.9f, {1.02f, 1.0f, 0.97f}, {1.05f, 1.01f, 0.94f}, 0.0f};
static const Rs64Grade trench = {0.35f, 1.0f, 0.72f, 0.0f, {0.93f, 0.98f, 1.12f}, {1.0f, 1.0f, 1.02f}, 0.0f};
static const Rs64Grade film = {0.22f, 1.0f, 1.0f, 0.0f, {0.96f, 0.99f, 1.10f}, {1.0f, 1.0f, 1.02f}, 0.0f};
static const Rs64Grade hoth = {0.28f, 0.72f, 0.98f, 0.0f, {0.90f, 0.99f, 1.06f}, {0.955f, 1.01f, 1.02f}, 0.0f};

static const char *const vertex_source =
    "#version 300 es\n"
    "void main() {\n"
    "    gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);\n"
    "}\n";

static const char fragment_source[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp sampler2D;\n"
    "uniform sampler2D u_scene;\n"
    "uniform vec4 u_curve;\n"
    "uniform vec3 u_shadow;\n"
    "uniform vec3 u_light;\n"
    "uniform float u_night;\n"
    "out vec4 colour;\n"
    "void main() {\n"
    "    vec3 c = texelFetch(u_scene, ivec2(gl_FragCoord.xy), 0).rgb;\n"
    "    vec3 v = pow(c, vec3(u_curve.z));\n"
    "    vec3 o = v + (v * v * (3.0 - 2.0 * v) - v) * u_curve.x;\n"
    "    float luma = dot(o, vec3(0.2126, 0.7152, 0.0722));\n"
    "    vec3 tint = mix(u_shadow, u_light, smoothstep(0.1, 0.8, luma));\n"
    "    tint = mix(tint, vec3(1.0), u_curve.w * smoothstep(-0.05, 0.2, c.b - c.r));\n"
    "    vec3 graded = clamp((luma + (o - luma) * u_curve.y) * tint, 0.0, 1.0);\n"
    "    float brightest = max(c.r, max(c.g, c.b));\n"
    "    float lit = u_night > 0.0 ? smoothstep(0.25 * u_night, u_night, brightest) : 1.0;\n"
    "    colour = vec4(mix(c, graded, lit), 1.0);\n"
    "}\n";

static struct {
    GLuint program, vao, fbo, texture;
    GLint curve, shadow, light, night;
    int width, height;
    int failed;
} pass;

const Rs64Grade *rs64_grade_for(u8 scene_look) {
    switch (scene_look) {
        case 1:
        case 17:
            return &mos_eisley;
        case 2:
            return &barkhesh;
        case 3:
            return &nonnah;
        case 4:
            return &corellia;
        case 5:
            return &gerrard;
        case 6:
            return &jade_moon;
        case 7:
            return &yards;
        case 8:
            return &kile;
        case 9:
            return &kessel;
        case 10:
            return &kessel_prison;
        case 11:
            return &taloraan;
        case 12:
            return &fest;
        case 13:
        case 21:
            return &chandrila;
        case 14:
            return &sullust;
        case 15:
            return &thyferra;
        case 16:
            return &calamari;
        case 18:
            return &trench;
        case 19:
            return &hoth;
        default:
            return NULL;
    }
}

const Rs64Grade *rs64_grade_film(void) {
    return &film;
}

void rs64_gles_grade_forget(void) {
    memset(&pass, 0, sizeof(pass));
}

static int make_program(void) {
    if (pass.program != 0) {
        return 1;
    }
    pass.program = rs64_gles_link(&vertex_source, 1, fragment_source);
    if (pass.program == 0) {
        return 0;
    }
    pass.curve = RS64_GL(glGetUniformLocation)(pass.program, "u_curve");
    pass.shadow = RS64_GL(glGetUniformLocation)(pass.program, "u_shadow");
    pass.light = RS64_GL(glGetUniformLocation)(pass.program, "u_light");
    pass.night = RS64_GL(glGetUniformLocation)(pass.program, "u_night");
    RS64_GL(glGenVertexArrays)(1, &pass.vao);
    return 1;
}

static int make_copy(int width, int height) {
    if (pass.width == width && pass.height == height) {
        return 1;
    }
    if (pass.fbo == 0) {
        RS64_GL(glGenFramebuffers)(1, &pass.fbo);
        RS64_GL(glGenTextures)(1, &pass.texture);
    }
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture);
    RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo);
    RS64_GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pass.texture, 0);
    if (RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return 0;
    }
    pass.width = width;
    pass.height = height;
    return 1;
}

int rs64_gles_grade(const Rs64Grade *g, unsigned int fbo, int width, int height) {
    if (pass.failed) {
        return 0;
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    if (!make_program() || !make_copy(width, height)) {
        fprintf(stderr, "gles: no colour grading: the pass cannot be made\n");
        pass.failed = 1;
        RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
        return 0;
    }
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glBindFramebuffer)(GL_READ_FRAMEBUFFER, fbo);
    RS64_GL(glBindFramebuffer)(GL_DRAW_FRAMEBUFFER, pass.fbo);
    RS64_GL(glBlitFramebuffer)(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glDisable)(GL_BLEND);
    RS64_GL(glDisable)(GL_DEPTH_TEST);
    RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    RS64_GL(glBindSampler)(0, 0);
    RS64_GL(glBindSampler)(1, 0);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture);
    RS64_GL(glUseProgram)(pass.program);
    RS64_GL(glUniform4f)(pass.curve, g->contrast, g->saturation, g->gamma, g->sky);
    RS64_GL(glUniform3fv)(pass.shadow, 1, g->shadow);
    RS64_GL(glUniform3fv)(pass.light, 1, g->light);
    RS64_GL(glUniform1f)(pass.night, g->night);
    RS64_GL(glBindVertexArray)(pass.vao);
    RS64_GL(glDrawArrays)(GL_TRIANGLES, 0, 3);
    return 1;
}

#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "../src/gles/gles.h"
#include "../src/gles/trench.h"
#include "../src/trench.h"

#define SIZE 1024

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static const char flat_wall[] =
    "uniform float u_span;\n"
    "uniform vec2 u_move;\n"
    "out vec3 v_world;\n"
    "out vec4 v_col;\n"
    "void main() {\n"
    "    vec2 at = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
    "    v_world = vec3(at * u_span + u_move, 0.0);\n"
    "    v_col = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "    gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

static u8 pixels[SIZE * SIZE * 4];
static GLuint program;

static int prepare(void) {
    static char source[16384];
    const char *vertex[] = {"#version 300 es\n", flat_wall};
    Rs64SunConstants k;
    GLuint made[3];

    rs64_gles_trench_source(source, sizeof(source), 0, 1);
    program = rs64_gles_link(vertex, 2, source);
    if (program == 0 || !rs64_gles_trench_picture(1.0f)) {
        return 0;
    }
    memset(&k, 0, sizeof(k));
    rs64_gles_trench_constants(&k);
    k.towards[0] = 0.6f;
    k.towards[1] = -0.5f;
    k.towards[2] = -0.6f;
    k.eye[2] = 1.0f;
    glGenBuffers(1, &made[0]);
    glBindBufferBase(GL_UNIFORM_BUFFER, RS64_GLES_SUN_BLOCK, made[0]);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(k), &k, GL_STATIC_DRAW);
    glGenRenderbuffers(1, &made[1]);
    glBindRenderbuffer(GL_RENDERBUFFER, made[1]);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, SIZE, SIZE);
    glGenFramebuffers(1, &made[2]);
    glBindFramebuffer(GL_FRAMEBUFFER, made[2]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, made[1]);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(program);
    glUniformBlockBinding(program, glGetUniformBlockIndex(program, "Sun"), RS64_GLES_SUN_BLOCK);
    rs64_gles_trench_units(program);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glGetError() == GL_NO_ERROR;
}

static float lamps_on_a_wall(int size, float move) {
    double sum = 0.0;
    int i;

    glViewport(0, 0, size, size);
    glUniform1f(glGetUniformLocation(program, "u_span"), RS64_TRENCH_PICTURE_SPAN);
    glUniform2f(glGetUniformLocation(program, "u_move"), move, move);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    for (i = 0; i < size * size; i++) {
        sum += pixels[i * 4];
    }
    return (float)(sum / size / size);
}

TEST(the_lamps_do_not_go_out_with_distance) {
    float near = lamps_on_a_wall(SIZE, 0.0f);
    float before = near;
    int size;

    checkf(near > 0.05f, "close up they are lit: %.4f", near);
    for (size = SIZE * 9 / 10; size >= 100; size = size * 9 / 10) {
        float now = lamps_on_a_wall(size, 0.0f);
        checkf(now > near * 0.7f && now < near * 2.5f, "%d pixels: %.4f, close up %.4f", size, now, near);
        checkf(now > before * 0.75f && now < before * 1.33f, "%d pixels: %.4f, one step closer %.4f", size, now, before);
        before = now;
    }
    check(glGetError() == GL_NO_ERROR, "no GL error");
}

TEST(the_lamps_stay_lit_as_the_wall_slides_by) {
    float still = lamps_on_a_wall(300, 0.0f);
    int i;

    for (i = 1; i < 8; i++) {
        float now = lamps_on_a_wall(300, (float)i * RS64_TRENCH_PICTURE_SPAN / 300.0f / 8.0f);
        checkf(now > still * 0.85f && now < still * 1.18f, "slid %d eighths of a pixel: %.4f, still %.4f", i, now, still);
    }
}

int main(void) {
    int r = rs64_gles_offscreen_init(64, 64);

    if (r != 0) {
        return r;
    }
    if (!prepare()) {
        fprintf(stderr, "no trench program\n");
        return 1;
    }
    return rs64_test_run();
}

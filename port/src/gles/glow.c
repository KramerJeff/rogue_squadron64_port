#include <stdio.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "glow.h"
#include "../settings.h"

#define LEVELS 6
#define TALLEST 270
#define SMALLEST 6

static const char *const vertex_source =
    "#version 300 es\n"
    "out highp vec2 uv;\n"
    "void main() {\n"
    "    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
    "    uv = p * 0.5 + 0.5;\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

static const char shrink_source[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp sampler2D;\n"
    "uniform sampler2D u_picture;\n"
    "uniform vec4 u_how;\n"
    "in highp vec2 uv;\n"
    "out vec4 colour;\n"
    "void main() {\n"
    "    vec2 p = 1.0 / vec2(textureSize(u_picture, 0));\n"
    "    vec3 c = (texture(u_picture, uv + vec2(-p.x, -p.y)).rgb + texture(u_picture, uv + vec2(p.x, -p.y)).rgb +\n"
    "              texture(u_picture, uv + vec2(-p.x, p.y)).rgb + texture(u_picture, uv + p).rgb) * 0.25;\n"
    "    if (u_how.x > 0.0) {\n"
    "        float most = max(c.r, max(c.g, c.b));\n"
    "        float least = min(c.r, min(c.g, c.b));\n"
    "        float vivid = smoothstep(0.1, 0.35, (most - least) / max(most, 0.001));\n"
    "        c *= smoothstep(0.2, 0.65, most) * max(vivid, smoothstep(0.8, 0.95, least));\n"
    "    }\n"
    "    colour = vec4(c, 1.0);\n"
    "}\n";

static const char spread_source[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp sampler2D;\n"
    "uniform sampler2D u_picture;\n"
    "uniform vec4 u_how;\n"
    "in highp vec2 uv;\n"
    "out vec4 colour;\n"
    "void main() {\n"
    "    vec2 p = 1.0 / vec2(textureSize(u_picture, 0));\n"
    "    vec3 c = vec3(0.0);\n"
    "    for (int y = -1; y <= 1; y++) {\n"
    "        for (int x = -1; x <= 1; x++) {\n"
    "            c += texture(u_picture, uv + vec2(x, y) * p).rgb * float((2 - abs(x)) * (2 - abs(y))) / 16.0;\n"
    "        }\n"
    "    }\n"
    "    c = max(mix(vec3(dot(c, vec3(0.3, 0.59, 0.11))), c, u_how.y), 0.0);\n"
    "    colour = vec4(c * u_how.x, 1.0);\n"
    "}\n";

typedef struct {
    GLuint program;
    GLint how;
} Step;

static struct {
    Step shrink, spread;
    GLuint vao, depth;
    GLuint fbo[LEVELS], texture[LEVELS];
    int width[LEVELS], height[LEVELS];
    int levels;
    int for_width, for_height;
    int failed;
} pass;

void rs64_gles_glow_forget(void) {
    memset(&pass, 0, sizeof(pass));
}

static int make_step(Step *s, const char *fragment) {
    s->program = rs64_gles_link(&vertex_source, 1, fragment);
    if (s->program == 0) {
        return 0;
    }
    s->how = RS64_GL(glGetUniformLocation)(s->program, "u_how");
    return 1;
}

static int make_programs(void) {
    if (pass.vao != 0) {
        return 1;
    }
    if (!make_step(&pass.shrink, shrink_source) || !make_step(&pass.spread, spread_source)) {
        return 0;
    }
    RS64_GL(glGenFramebuffers)(LEVELS, pass.fbo);
    RS64_GL(glGenTextures)(LEVELS, pass.texture);
    RS64_GL(glGenRenderbuffers)(1, &pass.depth);
    RS64_GL(glGenVertexArrays)(1, &pass.vao);
    return 1;
}

static int make_level(int i, int deep) {
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture[i]);
    if (deep) {
        RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, pass.width[i], pass.height[i], 0, GL_RGB,
                              GL_HALF_FLOAT, NULL);
    } else {
        RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA8, pass.width[i], pass.height[i], 0, GL_RGBA, GL_UNSIGNED_BYTE,
                              NULL);
    }
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[i]);
    RS64_GL(glFramebufferTexture2D)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pass.texture[i], 0);
    if (i == 0) {
        RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, pass.depth);
        RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, pass.width[0], pass.height[0]);
        RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, pass.depth);
    }
    return RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static int make_levels(int deep) {
    int i;

    for (i = 0; i < pass.levels; i++) {
        if (!make_level(i, deep)) {
            return 0;
        }
    }
    return 1;
}

static int make_size(int width, int height) {
    int tall = height / 2 < TALLEST ? height / 2 : TALLEST;
    int wide = (int)((long long)width * tall / height);

    if (pass.for_width == width && pass.for_height == height) {
        return 1;
    }
    pass.levels = 0;
    while (pass.levels < LEVELS && tall >= SMALLEST && wide >= SMALLEST) {
        pass.width[pass.levels] = wide;
        pass.height[pass.levels] = tall;
        pass.levels++;
        wide /= 2;
        tall /= 2;
    }
    if (pass.levels < 2 || (!make_levels(1) && !make_levels(0))) {
        return 0;
    }
    pass.for_width = width;
    pass.for_height = height;
    return 1;
}

int rs64_gles_glow_begin(int width, int height, int *glow_width, int *glow_height) {
    if (pass.failed) {
        return 0;
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    if (!make_programs() || !make_size(width, height)) {
        fprintf(stderr, "gles: no glow: the pass cannot be made\n");
        pass.failed = 1;
        return 0;
    }
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[0]);
    RS64_GL(glViewport)(0, 0, pass.width[0], pass.height[0]);
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    RS64_GL(glDepthMask)(GL_TRUE);
    RS64_GL(glClearColor)(0, 0, 0, 1);
    RS64_GL(glClearDepthf)(1.0f);
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    *glow_width = pass.width[0];
    *glow_height = pass.height[0];
    return 1;
}

static void run(const Step *s, int from, GLuint fbo, int width, int height, float x, float y) {
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glViewport)(0, 0, width, height);
    RS64_GL(glUseProgram)(s->program);
    RS64_GL(glUniform4f)(s->how, x, y, 0, 0);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, pass.texture[from]);
    RS64_GL(glDrawArrays)(GL_TRIANGLES, 0, 3);
}

void rs64_gles_glow_end(int strength, unsigned int fbo, int width, int height) {
    static const GLenum depth = GL_DEPTH_ATTACHMENT;
    int strong = strength == RS64_GLOW_STRONG;
    int i;

    RS64_GL(glInvalidateFramebuffer)(GL_FRAMEBUFFER, 1, &depth);
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glDisable)(GL_DEPTH_TEST);
    RS64_GL(glDisable)(GL_POLYGON_OFFSET_FILL);
    RS64_GL(glDisable)(GL_BLEND);
    RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    RS64_GL(glBindSampler)(0, 0);
    RS64_GL(glBindVertexArray)(pass.vao);
    for (i = 1; i < pass.levels; i++) {
        run(&pass.shrink, i - 1, pass.fbo[i], pass.width[i], pass.height[i], i == 1, 0);
    }
    RS64_GL(glEnable)(GL_BLEND);
    RS64_GL(glBlendFunc)(GL_ONE, GL_ONE);
    for (i = pass.levels - 1; i > 1; i--) {
        run(&pass.spread, i, pass.fbo[i - 1], pass.width[i - 1], pass.height[i - 1], strong ? 1.8f : 1.5f, 1);
    }
    RS64_GL(glBlendFunc)(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
    run(&pass.spread, 1, fbo, width, height, strong ? 0.8f : 0.55f, 1.7f);
}

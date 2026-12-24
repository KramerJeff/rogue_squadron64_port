#include <stdio.h>

#include <GLES3/gl3.h>

#include "gles.h"

#define FACTOR 2

static GLuint big_fbo;
static GLuint big_colour;
static GLuint big_depth;
static int big_width;
static int big_height;
static int wanted;

void rs64_gles_supersample_forget(void) {
    big_fbo = 0;
    big_colour = 0;
    big_depth = 0;
    big_width = 0;
    big_height = 0;
}

static void release(void) {
    if (big_fbo != 0) {
        RS64_GL(glDeleteFramebuffers)(1, &big_fbo);
        RS64_GL(glDeleteRenderbuffers)(1, &big_colour);
        RS64_GL(glDeleteRenderbuffers)(1, &big_depth);
    }
    rs64_gles_supersample_forget();
}

static int fits(int width, int height) {
    GLint buffer = 0;
    GLint texture = 0;
    int most;

    RS64_GL(glGetIntegerv)(GL_MAX_RENDERBUFFER_SIZE, &buffer);
    RS64_GL(glGetIntegerv)(GL_MAX_TEXTURE_SIZE, &texture);
    most = buffer < texture ? buffer : texture;
    return width <= most && height <= most;
}

static int build(int width, int height) {
    int complete;

    if (!fits(width, height)) {
        return 0;
    }
    RS64_GL(glGenFramebuffers)(1, &big_fbo);
    RS64_GL(glGenRenderbuffers)(1, &big_colour);
    RS64_GL(glGenRenderbuffers)(1, &big_depth);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, big_colour);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_RGBA8, width, height);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, big_depth);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, big_fbo);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, big_colour);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, big_depth);
    complete = RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        big_width = width;
        big_height = height;
        RS64_GL(glDisable)(GL_SCISSOR_TEST);
        RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        RS64_GL(glClearColor)(0, 0, 0, 1);
        RS64_GL(glClearDepthf)(1);
        RS64_GL(glDepthMask)(GL_TRUE);
        RS64_GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_framebuffer());
    return complete;
}

void rs64_gles_supersample_resize(void) {
    int width;
    int height;

    rs64_gles_size(&width, &height);
    width *= FACTOR;
    height *= FACTOR;
    if (wanted && width == big_width && height == big_height) {
        return;
    }
    release();
    if (wanted && !build(width, height)) {
        fprintf(stderr, "gles: no supersampling: no room for a %dx%d picture\n", width, height);
        release();
    }
}

int rs64_gles_supersample_set(int on) {
    int width;
    int height;

    if (wanted != (on != 0)) {
        wanted = on != 0;
        rs64_gles_supersample_resize();
        rs64_gles_draw_size(&width, &height);
        rs64_gles_msaa_resize(width, height);
    }
    return big_fbo != 0;
}

void rs64_gles_draw_size(int *width, int *height) {
    if (big_fbo == 0) {
        rs64_gles_size(width, height);
        return;
    }
    *width = big_width;
    *height = big_height;
}

unsigned int rs64_gles_scene_framebuffer(void) {
    return big_fbo != 0 ? big_fbo : rs64_gles_framebuffer();
}

void rs64_gles_supersample_resolve(void) {
    int width;
    int height;

    if (big_fbo == 0) {
        return;
    }
    rs64_gles_size(&width, &height);
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glBindFramebuffer)(GL_READ_FRAMEBUFFER, big_fbo);
    RS64_GL(glBindFramebuffer)(GL_DRAW_FRAMEBUFFER, rs64_gles_framebuffer());
    RS64_GL(glBlitFramebuffer)(0, 0, big_width, big_height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_framebuffer());
}

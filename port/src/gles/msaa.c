#include <GLES3/gl3.h>

#include "../settings.h"
#include "gles.h"

static GLuint msaa_fbo;
static GLuint msaa_colour;
static GLuint msaa_depth;
static int msaa_samples;
static int msaa_width;
static int msaa_height;

int rs64_msaa_samples(int setting, int gl_max_samples) {
    int wanted = setting == RS64_AA_4X ? 4 : setting == RS64_AA_2X ? 2 : 0;

    if (wanted > gl_max_samples) {
        wanted = gl_max_samples;
    }
    return wanted > 1 ? wanted : 0;
}

void rs64_gles_msaa_forget(void) {
    msaa_fbo = 0;
    msaa_colour = 0;
    msaa_depth = 0;
    msaa_width = 0;
    msaa_height = 0;
}

static void release(void) {
    if (msaa_fbo != 0) {
        RS64_GL(glDeleteFramebuffers)(1, &msaa_fbo);
        RS64_GL(glDeleteRenderbuffers)(1, &msaa_colour);
        RS64_GL(glDeleteRenderbuffers)(1, &msaa_depth);
    }
    rs64_gles_msaa_forget();
}

static int build(int width, int height) {
    if (msaa_fbo == 0) {
        RS64_GL(glGenFramebuffers)(1, &msaa_fbo);
        RS64_GL(glGenRenderbuffers)(1, &msaa_colour);
        RS64_GL(glGenRenderbuffers)(1, &msaa_depth);
    }
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, msaa_colour);
    RS64_GL(glRenderbufferStorageMultisample)(GL_RENDERBUFFER, msaa_samples, GL_RGBA8, width, height);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, msaa_depth);
    RS64_GL(glRenderbufferStorageMultisample)(GL_RENDERBUFFER, msaa_samples, GL_DEPTH_COMPONENT24, width, height);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, msaa_fbo);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msaa_colour);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msaa_depth);
    if (RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        release();
        msaa_samples = 0;
        RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_scene_framebuffer());
        return 0;
    }
    msaa_width = width;
    msaa_height = height;
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glColorMask)(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    RS64_GL(glViewport)(0, 0, width, height);
    RS64_GL(glClearColor)(0, 0, 0, 1);
    RS64_GL(glClearDepthf)(1);
    RS64_GL(glDepthMask)(GL_TRUE);
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_scene_framebuffer());
    return 1;
}

void rs64_gles_msaa_resize(int width, int height) {
    if (msaa_samples == 0 || (width == msaa_width && height == msaa_height)) {
        return;
    }
    build(width, height);
}

int rs64_gles_msaa_set(int setting) {
    GLint max_samples = 0;
    int samples;
    int width;
    int height;

    RS64_GL(glGetIntegerv)(GL_MAX_SAMPLES, &max_samples);
    samples = rs64_msaa_samples(setting, max_samples);
    if (samples == msaa_samples) {
        return msaa_samples;
    }
    msaa_samples = samples;
    if (samples == 0) {
        release();
        return 0;
    }
    rs64_gles_draw_size(&width, &height);
    build(width, height);
    return msaa_samples;
}

int rs64_gles_msaa_on(void) {
    return msaa_samples != 0;
}

unsigned int rs64_gles_draw_framebuffer(void) {
    return msaa_samples != 0 ? msaa_fbo : rs64_gles_scene_framebuffer();
}

void rs64_gles_msaa_resolve(void) {
    if (msaa_samples == 0) {
        return;
    }
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glBindFramebuffer)(GL_READ_FRAMEBUFFER, msaa_fbo);
    RS64_GL(glBindFramebuffer)(GL_DRAW_FRAMEBUFFER, rs64_gles_scene_framebuffer());
    RS64_GL(glBlitFramebuffer)(0, 0, msaa_width, msaa_height, 0, 0, msaa_width, msaa_height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, rs64_gles_scene_framebuffer());
}

#include <stdlib.h>
#include <string.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include "gles.h"
#include "glow.h"
#include "sky.h"
#include "hills.h"
#include "trench.h"
#include "land.h"
#include "sun.h"
#include "grade.h"
#include "../gfx/hd_pack.h"

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

#define NO_EGL 77

static EGLDisplay display = EGL_NO_DISPLAY;
static EGLContext context = EGL_NO_CONTEXT;
static EGLSurface surface = EGL_NO_SURFACE;
static GLuint fbo;
static GLuint colour_rb;
static GLuint depth_rb;
static int out_width;
static int out_height;
static unsigned int generation;

static int try_display(EGLDisplay d, int pbuffer, int width, int height) {
    EGLint major;
    EGLint minor;
    EGLConfig config;
    EGLint count = 0;
    const EGLint config_attrs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE, pbuffer ? EGL_PBUFFER_BIT : EGL_DONT_CARE,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE,
    };
    const EGLint context_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    const EGLint pbuffer_attrs[] = {EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE};

    if (d == EGL_NO_DISPLAY || !eglInitialize(d, &major, &minor)) {
        return 0;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    if (!eglChooseConfig(d, config_attrs, &config, 1, &count) || count < 1) {
        eglTerminate(d);
        return 0;
    }
    context = eglCreateContext(d, config, EGL_NO_CONTEXT, context_attrs);
    if (context == EGL_NO_CONTEXT) {
        eglTerminate(d);
        return 0;
    }
    surface = pbuffer ? eglCreatePbufferSurface(d, config, pbuffer_attrs) : EGL_NO_SURFACE;
    if ((pbuffer && surface == EGL_NO_SURFACE) || !eglMakeCurrent(d, surface, surface, context)) {
        if (surface != EGL_NO_SURFACE) {
            eglDestroySurface(d, surface);
        }
        eglDestroyContext(d, context);
        eglTerminate(d);
        context = EGL_NO_CONTEXT;
        surface = EGL_NO_SURFACE;
        return 0;
    }
    display = d;
    return 1;
}

static EGLDisplay surfaceless_display(void) {
    PFNEGLGETPLATFORMDISPLAYEXTPROC get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    const char *extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);

    if (get == NULL || extensions == NULL || strstr(extensions, "EGL_MESA_platform_surfaceless") == NULL) {
        return EGL_NO_DISPLAY;
    }
    return get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
}

int rs64_gles_offscreen_init(int width, int height) {
#ifdef _WIN32
    if (!rs64_windows_has_gl()) {
        return NO_EGL;
    }
#endif
    if (display == EGL_NO_DISPLAY && !try_display(surfaceless_display(), 0, width, height) &&
        !try_display(eglGetDisplay(EGL_DEFAULT_DISPLAY), 1, width, height)) {
        return NO_EGL;
    }
    return rs64_gles_target_init(width, height);
}

int rs64_gles_target_init(int width, int height) {
    const char *exts = (const char *)RS64_GL(glGetString)(GL_EXTENSIONS);
    rs64_hd_pack_set_astc_supported(exts != NULL && strstr(exts, "GL_KHR_texture_compression_astc_ldr") != NULL);
    out_width = width;
    out_height = height;
    if (fbo == 0) {
        RS64_GL(glGenFramebuffers)(1, &fbo);
        RS64_GL(glGenRenderbuffers)(1, &colour_rb);
        RS64_GL(glGenRenderbuffers)(1, &depth_rb);
    }
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, colour_rb);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_RGBA8, width, height);
    RS64_GL(glBindRenderbuffer)(GL_RENDERBUFFER, depth_rb);
    RS64_GL(glRenderbufferStorage)(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour_rb);
    RS64_GL(glFramebufferRenderbuffer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_rb);
    if (RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return -1;
    }
    RS64_GL(glViewport)(0, 0, width, height);
    RS64_GL(glClearColor)(0, 0, 0, 1);
    RS64_GL(glClearDepthf)(1);
    RS64_GL(glDepthMask)(GL_TRUE);
    RS64_GL(glClear)(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    rs64_gles_supersample_resize();
    rs64_gles_draw_size(&width, &height);
    rs64_gles_msaa_resize(width, height);
    return 0;
}

int rs64_gles_window_bind(void) {
    RS64_GL(glBindFramebuffer)(GL_DRAW_FRAMEBUFFER, 0);
    RS64_GL(glViewport)(0, 0, out_width, out_height);
    return 0;
}

unsigned int rs64_gles_framebuffer(void) {
    return fbo;
}

void rs64_gles_size(int *width, int *height) {
    *width = out_width;
    *height = out_height;
}

void rs64_gles_read_rgba(u8 *out) {
    size_t row = (size_t)out_width * 4;
    u8 *flipped = malloc(row * out_height);
    int y;

    if (flipped == NULL) {
        return;
    }
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, fbo);
    RS64_GL(glPixelStorei)(GL_PACK_ALIGNMENT, 1);
    RS64_GL(glReadPixels)(0, 0, out_width, out_height, GL_RGBA, GL_UNSIGNED_BYTE, flipped);
    for (y = 0; y < out_height; y++) {
        memcpy(out + (size_t)y * row, flipped + (size_t)(out_height - 1 - y) * row, row);
    }
    free(flipped);
}

void rs64_gles_context_lost(void) {
    fbo = 0;
    colour_rb = 0;
    depth_rb = 0;
    rs64_gles_supersample_forget();
    rs64_gles_msaa_forget();
    rs64_gles_draw_forget();
    rs64_gles_grade_forget();
    rs64_gles_glow_forget();
    rs64_gles_sun_forget();
    rs64_gles_sky_forget();
    rs64_gles_land_forget();
    rs64_gles_hills_forget();
    rs64_gles_trench_forget();
    rs64_gles_shader_forget();
    generation++;
}

unsigned int rs64_gles_generation(void) {
    return generation;
}

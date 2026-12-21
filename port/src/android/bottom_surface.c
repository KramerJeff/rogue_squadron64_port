#include <EGL/egl.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <stdio.h>

#include "bottom_surface.h"
#include "jni_bridge.h"
#include "present_bottom.h"

static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;
static int show_failed;
static ANativeWindow *given;

static void egl_failed(const char *call) {
    fprintf(stderr, "rs64: bottom screen: %s failed, EGL error 0x%04x\n", call, eglGetError());
}

static int bottom_open(void *window) {
    EGLDisplay d = eglGetCurrentDisplay();
    EGLContext c = eglGetCurrentContext();
    EGLSurface draw = eglGetCurrentSurface(EGL_DRAW);
    EGLSurface read = eglGetCurrentSurface(EGL_READ);
    EGLint id = 0;
    EGLint visual = 0;
    EGLint count = 0;
    EGLint w = 0;
    EGLint h = 0;
    EGLint attrs[3];
    EGLConfig config;
    EGLSurface s;
    EGLint error;

    if (d == EGL_NO_DISPLAY || c == EGL_NO_CONTEXT) {
        fprintf(stderr, "rs64: bottom screen: no current GL context to share\n");
        return -1;
    }
    if (!eglQueryContext(d, c, EGL_CONFIG_ID, &id)) {
        egl_failed("eglQueryContext");
        return -1;
    }
    attrs[0] = EGL_CONFIG_ID;
    attrs[1] = id;
    attrs[2] = EGL_NONE;
    if (!eglChooseConfig(d, attrs, &config, 1, &count) || count < 1) {
        egl_failed("eglChooseConfig");
        return -1;
    }
    if (eglGetConfigAttrib(d, config, EGL_NATIVE_VISUAL_ID, &visual)) {
        ANativeWindow_setBuffersGeometry((ANativeWindow *)window, 0, 0, visual);
    }
    s = eglCreateWindowSurface(d, config, (EGLNativeWindowType)window, NULL);
    error = eglGetError();
    if (s == EGL_NO_SURFACE || error != EGL_SUCCESS) {
        fprintf(stderr, "rs64: bottom screen: eglCreateWindowSurface failed, EGL error 0x%04x\n", error);
        if (s != EGL_NO_SURFACE) {
            eglDestroySurface(d, s);
        }
        return -1;
    }
    if (!eglMakeCurrent(d, s, s, c)) {
        egl_failed("eglMakeCurrent");
        eglMakeCurrent(d, draw, read, c);
        eglDestroySurface(d, s);
        return -1;
    }
    if (!eglSwapInterval(d, 0)) {
        egl_failed("eglSwapInterval");
    }
    eglQuerySurface(d, s, EGL_WIDTH, &w);
    eglQuerySurface(d, s, EGL_HEIGHT, &h);
    if (!eglMakeCurrent(d, draw, read, c)) {
        egl_failed("eglMakeCurrent (top)");
    }
    display = d;
    surface = s;
    show_failed = 0;
    fprintf(stderr, "rs64: bottom screen surface %dx%d\n", w, h);
    return 0;
}

static void bottom_show(unsigned int framebuffer, int width, int height) {
    EGLContext c = eglGetCurrentContext();
    EGLSurface draw = eglGetCurrentSurface(EGL_DRAW);
    EGLSurface read = eglGetCurrentSurface(EGL_READ);
    EGLint w = 0;
    EGLint h = 0;

    if (surface == EGL_NO_SURFACE || c == EGL_NO_CONTEXT) {
        return;
    }
    if (!eglMakeCurrent(display, surface, surface, c)) {
        if (!show_failed) {
            egl_failed("eglMakeCurrent");
        }
        show_failed = 1;
        return;
    }
    eglQuerySurface(display, surface, EGL_WIDTH, &w);
    eglQuerySurface(display, surface, EGL_HEIGHT, &h);
    rs64_present_bottom_blit(framebuffer, width, height, w, h);
    if (!eglSwapBuffers(display, surface)) {
        if (!show_failed) {
            egl_failed("eglSwapBuffers");
        }
        show_failed = 1;
    } else {
        show_failed = 0;
    }
    if (!eglMakeCurrent(display, draw, read, c)) {
        egl_failed("eglMakeCurrent (top)");
    }
}

static void bottom_close(void) {
    if (surface == EGL_NO_SURFACE) {
        return;
    }
    if (eglGetCurrentSurface(EGL_DRAW) == surface) {
        fprintf(stderr, "rs64: bottom screen: its surface is still current while being let go\n");
    }
    if (!eglDestroySurface(display, surface)) {
        egl_failed("eglDestroySurface");
    }
    surface = EGL_NO_SURFACE;
    fprintf(stderr, "rs64: bottom screen surface let go\n");
}

static const Rs64BottomSurfaceOps ops = {rs64_android_bottom_ready, bottom_open, bottom_show, bottom_close};

void rs64_android_bottom_start(void) {
    rs64_present_bottom_surface_ops(&ops);
    rs64_present_bottom_enable(1);
}

JNIEXPORT void JNICALL Java_rs64_app_GameActivity_nativeBottomSurface(JNIEnv *env, jclass cls, jobject s) {
    ANativeWindow *window = s != NULL ? ANativeWindow_fromSurface(env, s) : NULL;

    if (window != NULL && window == given) {
        ANativeWindow_release(window);
        return;
    }
    if (given != NULL) {
        rs64_present_bottom_surface_window(NULL);
        ANativeWindow_release(given);
        given = NULL;
        fprintf(stderr, "rs64: bottom screen surface gone\n");
    }
    if (window != NULL) {
        given = window;
        fprintf(stderr, "rs64: bottom screen surface given\n");
        rs64_present_bottom_surface_window(window);
    }
}

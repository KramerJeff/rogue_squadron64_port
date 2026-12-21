#include <string.h>

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

#include "gles.h"

#define QUERIES 4

static int support;
static unsigned int support_generation;
static GLuint queries[QUERIES];
static int pending[QUERIES];
static int active;
static unsigned int next;
static PFNGLGETQUERYOBJECTUI64VEXTPROC get_u64;

static int timer_ready(void) {
    if (support != 0 && support_generation != rs64_gles_generation()) {
        support = 0;
    }
    if (support == 0) {
        const char *ext = (const char *)glGetString(GL_EXTENSIONS);
        support_generation = rs64_gles_generation();
        get_u64 = (PFNGLGETQUERYOBJECTUI64VEXTPROC)eglGetProcAddress("glGetQueryObjectui64vEXT");
        support = ext != NULL && strstr(ext, "GL_EXT_disjoint_timer_query") != NULL && get_u64 != NULL ? 1 : -1;
        memset(pending, 0, sizeof(pending));
        active = 0;
        next = 0;
        if (support == 1) {
            glGenQueries(QUERIES, queries);
            glGetError();
        }
    }
    return support == 1;
}

static void collect(void) {
    GLint disjoint = 0;
    int i;

    for (i = 0; i < QUERIES; i++) {
        GLuint available = 0;
        GLuint64 ns = 0;
        if (!pending[i]) {
            continue;
        }
        glGetQueryObjectuiv(queries[i], GL_QUERY_RESULT_AVAILABLE, &available);
        if (!available) {
            continue;
        }
        get_u64(queries[i], GL_QUERY_RESULT, &ns);
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &disjoint);
        pending[i] = 0;
        if (!disjoint) {
            rs64_perf_gpu((long long)ns);
        }
    }
}

void rs64_gles_gpu_timer_begin(void) {
    if (!rs64_perf_on || !timer_ready()) {
        return;
    }
    collect();
    if (pending[next]) {
        return;
    }
    glBeginQuery(GL_TIME_ELAPSED_EXT, queries[next]);
    active = 1;
}

void rs64_gles_gpu_timer_end(void) {
    if (!active) {
        return;
    }
    glEndQuery(GL_TIME_ELAPSED_EXT);
    pending[next] = 1;
    next = (next + 1) % QUERIES;
    active = 0;
}

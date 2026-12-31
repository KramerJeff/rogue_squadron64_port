#include "model.h"

#include <stddef.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "../gfx/static_model.h"

const char rs64_gles_model_block[] =
    "layout(std140) uniform Model {\n"
    "    highp mat4 u_model_place;\n"
    "    highp vec4 u_model_fog;\n"
    "    highp vec4 u_model_material;\n"
    "    highp vec4 u_model_ambient;\n"
    "    highp vec4 u_model_light[16];\n"
    "};\n";

typedef struct {
    u32 model;
    GLuint vao;
    GLuint buffer[2];
    u32 unused;
} Held;

#define KEEP_PICTURES 3

static Held held[RS64_MODELS];
static u32 held_count;
static unsigned int generation;
static GLuint picture_names[RS64_MODEL_PICTURES + 1];

static void drop(Held *h) {
    RS64_GL(glDeleteVertexArrays)(1, &h->vao);
    RS64_GL(glDeleteBuffers)(2, h->buffer);
    memset(h, 0, sizeof(*h));
    held_count--;
}

static void attribute(GLuint at, GLint size, GLenum type, GLboolean normalized, size_t offset) {
    RS64_GL(glEnableVertexAttribArray)(at);
    RS64_GL(glVertexAttribPointer)(at, size, type, normalized, sizeof(Rs64ModelVertex), (void *)offset);
}

static void upload(Held *h, u32 model, const Rs64ModelShape *s) {
    h->model = model;
    held_count++;
    RS64_GL(glGenVertexArrays)(1, &h->vao);
    RS64_GL(glGenBuffers)(2, h->buffer);
    RS64_GL(glBindVertexArray)(h->vao);
    RS64_GL(glBindBuffer)(GL_ARRAY_BUFFER, h->buffer[0]);
    RS64_GL(glBufferData)(GL_ARRAY_BUFFER, (GLsizeiptr)(s->vertex_count * sizeof(*s->vertices)), s->vertices, GL_STATIC_DRAW);
    RS64_GL(glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, h->buffer[1]);
    RS64_GL(glBufferData)(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(s->index_count * sizeof(*s->indices)), s->indices, GL_STATIC_DRAW);
    attribute(0, 3, GL_FLOAT, GL_FALSE, offsetof(Rs64ModelVertex, x));
    attribute(1, 2, GL_FLOAT, GL_FALSE, offsetof(Rs64ModelVertex, s));
    attribute(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Rs64ModelVertex, r));
    attribute(3, 3, GL_FLOAT, GL_FALSE, offsetof(Rs64ModelVertex, nx));
    RS64_GL(glBindVertexArray)(0);
}

static void drop_removed(void) {
    u32 i;

    for (i = 0; i < RS64_MODELS; i++) {
        u32 model = held[i].model;

        if (model != 0 && ++held[i].unused > KEEP_PICTURES && rs64_model_removed(model)) {
            drop(&held[i]);
            rs64_model_finish(model);
        }
    }
}

static void upload_picture(u32 number) {
    const Rs64ModelPicture *p = rs64_model_picture(number);
    const u8 *at;
    u32 level;

    if (p == NULL || picture_names[number] != 0) {
        return;
    }
    at = p->data;
    RS64_GL(glGenTextures)(1, &picture_names[number]);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, picture_names[number]);
    RS64_GL(glTexParameteri)(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, (GLint)p->levels - 1);
    for (level = 0; level < p->levels; level++) {
        GLsizei width = p->width >> level;
        GLsizei height = p->height >> level;
        GLsizei size = (width + 3) / 4 * ((height + 3) / 4) * 8;

        RS64_GL(glCompressedTexImage2D)(GL_TEXTURE_2D, (GLint)level, GL_COMPRESSED_RGB8_ETC2, width, height, 0, size, at);
        at += size;
    }
}

unsigned int rs64_gles_model_picture(u32 number) {
    return number <= RS64_MODEL_PICTURES ? picture_names[number] : 0;
}

void rs64_gles_models_ready(const Rs64GfxFrame *f) {
    u32 i;

    if (generation != rs64_gles_generation()) {
        memset(held, 0, sizeof(held));
        memset(picture_names, 0, sizeof(picture_names));
        held_count = 0;
        generation = rs64_gles_generation();
    }
    for (i = 0; i < f->model_count; i++) {
        u32 model = f->models[i].model;
        Held *h = &held[model % RS64_MODELS];
        const Rs64ModelShape *s;

        upload_picture(f->models[i].picture);
        if (h->model == model) {
            h->unused = 0;
            continue;
        }
        s = rs64_model_lock(model);
        if (s == NULL) {
            continue;
        }
        if (h->model != 0) {
            drop(h);
        }
        upload(h, model, s);
        rs64_model_unlock();
    }
    if (held_count != 0) {
        drop_removed();
    }
}

unsigned int rs64_gles_model_vao(u32 model) {
    const Held *h = &held[model % RS64_MODELS];

    return h->model == model ? h->vao : 0;
}

void rs64_gles_model_constants(const Rs64GfxModelView *m, Rs64ModelConstants *k) {
    const Rs64ModelLighting *l = &m->lighting;
    int i;
    int j;

    memset(k, 0, sizeof(*k));
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            k->place[i * 4 + j] = m->modelview[i * 4] * m->projection[j] + m->modelview[i * 4 + 1] * m->projection[4 + j] +
                                  m->modelview[i * 4 + 2] * m->projection[8 + j] +
                                  m->modelview[i * 4 + 3] * m->projection[12 + j];
        }
    }
    k->fog[0] = (float)m->fog_multiplier;
    k->fog[1] = (float)m->fog_offset;
    k->fog[2] = m->fogged;
    k->fog[3] = (float)l->lit;
    k->material[0] = l->ambient_part;
    k->material[1] = l->diffuse_part;
    k->material[2] = l->specular_part;
    k->material[3] = l->shininess;
    memcpy(k->ambient, l->ambient, sizeof(l->ambient));
    k->ambient[3] = m->outward;
    for (i = 0; i + 1 < (int)l->lit; i++) {
        memcpy(k->light[i], &l->light[i], sizeof(k->light[i]));
    }
}

u32 rs64_gles_models_held(void) {
    return held_count;
}

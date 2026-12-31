#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "hills.h"
#include "../land.h"

static GLuint texture;
static GLuint sampler;
static u32 generation;
static float made_for[3];
static float place[4];
static float strength;

static int is_made(const float towards[3]) {
    return texture != 0 && generation == rs64_land_generation() && fabsf(made_for[0] - towards[0]) < 0.001f &&
           fabsf(made_for[1] - towards[1]) < 0.001f && fabsf(made_for[2] - towards[2]) < 0.001f;
}

static int make(const float towards[3]) {
    Rs64LandMap m;

    if (!rs64_land_shade(towards, &m)) {
        return 0;
    }
    if (texture == 0) {
        RS64_GL(glGenTextures)(1, &texture);
        RS64_GL(glGenSamplers)(1, &sampler);
        RS64_GL(glSamplerParameteri)(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        RS64_GL(glSamplerParameteri)(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        RS64_GL(glSamplerParameteri)(sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        RS64_GL(glSamplerParameteri)(sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, texture);
    RS64_GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 4);
    RS64_GL(glTexImage2D)(GL_TEXTURE_2D, 0, GL_RGBA16F, m.width, m.height, 0, GL_RGBA, GL_FLOAT, m.texels);
    free(m.texels);
    place[0] = m.x;
    place[1] = m.z;
    place[2] = 1.0f / (float)m.width;
    place[3] = 1.0f / (float)m.height;
    strength = m.strength;
    memcpy(made_for, towards, sizeof(made_for));
    generation = m.generation;
    return 1;
}

int rs64_gles_hills_begin(const float towards[3]) {
    int ready;

    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_HILLS_UNIT);
    ready = is_made(towards) || make(towards);
    if (ready) {
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, texture);
        RS64_GL(glBindSampler)(RS64_GLES_HILLS_UNIT, sampler);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    return ready;
}

void rs64_gles_hills_constants(Rs64SunConstants *k) {
    memcpy(k->land, place, sizeof(place));
    k->dim[3] = strength;
}

void rs64_gles_hills_unbind(void) {
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_HILLS_UNIT);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, 0);
    RS64_GL(glBindSampler)(RS64_GLES_HILLS_UNIT, 0);
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

void rs64_gles_hills_forget(void) {
    texture = sampler = 0;
    generation = 0;
}

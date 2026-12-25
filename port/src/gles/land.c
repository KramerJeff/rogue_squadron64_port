#include <stdlib.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "land.h"
#include "../land.h"
#include "../land_grain.h"

#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)

const char rs64_gles_land_noise[] =
    "uniform highp sampler2D u_land_map;\n"
    "uniform mediump sampler2D u_land_grain;\n"
    "const float land_cells = " TEXT(RS64_LAND_GRAIN_CELLS) ".0, land_size = " TEXT(RS64_LAND_GRAIN_SIZE) ".0;\n"
    "vec3 land_layers(vec2 at, float foot) {\n"
    "    float level = log2(foot * land_size / land_cells);\n"
    "    return textureLod(u_land_grain, at / land_cells, level).xyz * (1.0 - smoothstep(0.25, 0.6, foot));\n"
    "}\n"
    "vec3 land_grain(vec2 at, float foot) {\n"
    "    const float finer = 4.54, weaker = 0.5184;\n"
    "    vec3 n = land_layers(at, foot);\n"
    "    if (foot * finer < 0.6) n += land_layers(at * finer + 17.3, foot * finer) * weaker;\n"
    "    return n * vec3(vec2(" TEXT(RS64_LAND_GRAIN_SLOPE) " * 0.5), 0.5);\n"
    "}\n"
    "float land_bright(vec2 uv) { return dot(texture(u_tex0, uv).rgb, vec3(0.3, 0.5, 0.2)); }\n"
    "vec2 land_picture_slope() {\n"
    "#ifndef LAND_PICTURE\n"
    "    return vec2(0.0);\n"
    "#endif\n"
    "    const float e = 1.2 / 64.0;\n"
    "    vec2 g = vec2(land_bright(v_uv0 + vec2(e, 0.0)) - land_bright(v_uv0 - vec2(e, 0.0)),\n"
    "                  land_bright(v_uv0 + vec2(0.0, e)) - land_bright(v_uv0 - vec2(0.0, e))) / (2.0 * e);\n"
    "    vec2 px = dFdx(v_world.xz), py = dFdy(v_world.xz);\n"
    "    vec2 s = vec2(dot(g, dFdx(v_uv0)), dot(g, dFdy(v_uv0)));\n"
    "    float area = px.x * py.y - px.y * py.x;\n"
    "    if (abs(area) < 1e-12) return vec2(0.0);\n"
    "    vec2 b = vec2(s.x * py.y - s.y * px.y, s.y * px.x - s.x * py.x) / area;\n"
    "    return b * min(1.0, length(g) / max(length(b), 1e-6)) * 0.35;\n"
    "}\n";

const char rs64_gles_land_fragment[] =
    "vec3 land(vec3 c) {\n"
    "    const float relief = 0.88, steep = 1.02, hollow = 0.15;\n"
    "    const float bumps = 0.7, grain = 0.67, grain_size = 1.21, mottle = 0.86;\n"
    "    vec3 shape = texture(u_land_map, ((v_world.xz - u_land_place.xy) * 4.0 + 0.5) * u_land_place.zw).xyz;\n"
    "    vec3 sun = vec3(u_towards.x, -u_towards.y, u_towards.z);\n"
    "    float foot = max(length(dFdx(v_world)), length(dFdy(v_world)));\n"
    "    foot = min(foot, length(v_world - u_sun_eye.xyz) * 0.004 + foot * 0.25);\n"
    "    vec2 picture = land_picture_slope();\n"
    "    float r = clamp(dot(normalize(vec3(-shape.x * steep, 1.0, -shape.y * steep)), sun) - sun.y, -0.7, 0.7) * relief;\n"
    "    c = r > 0.0 ? c + c * (1.0 - c) * r * 1.6 * vec3(1.06, 1.0, 0.9) : c * exp(r * vec3(1.08, 1.0, 0.86));\n"
    "    float low = max(shape.z, 0.0) * 3.0;\n"
    "    c *= exp(-low / (1.0 + low) * hollow * vec3(1.05, 1.0, 0.9));\n"
    "    vec3 up = normalize(vec3(-shape.x, 1.0, -shape.y));\n"
    "    vec3 rough = vec3(0.0);\n"
    "    float tone = 0.0;\n"
    "    float fine = 16.0 / grain_size;\n"
    "    vec3 at = vec3(v_world.x, -v_world.y, v_world.z) * fine;\n"
    "    foot *= fine;\n"
    "    if (foot < 0.6) {\n"
    "        vec3 side = max(abs(up) - 0.53, 0.0);\n"
    "        side /= length(side);\n"
    "        if (side.y > 0.0) {\n"
    "            vec3 n = land_grain(at.xz, foot) * side.y;\n"
    "            rough.xz = n.xy;\n"
    "            tone = n.z;\n"
    "        }\n"
    "        if (side.x > 0.0) {\n"
    "            vec3 n = land_grain(at.zy, foot) * side.x;\n"
    "            rough.zy += n.xy;\n"
    "            tone += n.z;\n"
    "        }\n"
    "        if (side.z > 0.0) {\n"
    "            vec3 n = land_grain(at.xy, foot) * side.z;\n"
    "            rough.xy += n.xy;\n"
    "            tone += n.z;\n"
    "        }\n"
    "    }\n"
    "    rough -= up * dot(rough, up);\n"
    "    vec3 dent = vec3(-picture.x, 0.0, -picture.y);\n"
    "    dent -= up * dot(dent, up);\n"
    "    vec3 facing = normalize(up - (rough * 0.30 * grain - dent * bumps) * u_land_detail.x);\n"
    "    c *= exp(clamp(dot(facing, sun) - dot(up, sun), -0.6, 0.6) * 1.1);\n"
    "    return c * (1.0 + tone * mottle * u_land_detail.x * vec3(0.55, 0.5, 0.42));\n"
    "}\n";

static GLuint texture;
static GLuint sampler;
static GLuint grain_texture;
static GLuint grain_sampler;
static u32 generation;
static float place[4];
static float grain;

static int make_map(void) {
    Rs64LandMap m;

    if (!rs64_land_map(&m)) {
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
    place[0] = m.x;
    place[1] = m.z;
    place[2] = 1.0f / (float)m.width;
    place[3] = 1.0f / (float)m.height;
    grain = m.grain;
    generation = m.generation;
    free(m.texels);
    return 1;
}

static int make_grain(void) {
    s8 *texels = malloc((size_t)RS64_LAND_GRAIN_SIZE * RS64_LAND_GRAIN_SIZE * 4);
    int level;

    if (texels == NULL) {
        return 0;
    }
    RS64_GL(glGenTextures)(1, &grain_texture);
    RS64_GL(glGenSamplers)(1, &grain_sampler);
    RS64_GL(glSamplerParameteri)(grain_sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    RS64_GL(glSamplerParameteri)(grain_sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, grain_texture);
    RS64_GL(glPixelStorei)(GL_UNPACK_ALIGNMENT, 4);
    RS64_GL(glTexStorage2D)(GL_TEXTURE_2D, RS64_LAND_GRAIN_LEVELS, GL_RGBA8_SNORM, RS64_LAND_GRAIN_SIZE, RS64_LAND_GRAIN_SIZE);
    for (level = 0; level < RS64_LAND_GRAIN_LEVELS; level++) {
        int size = RS64_LAND_GRAIN_SIZE >> level;
        rs64_land_grain(level, texels);
        RS64_GL(glTexSubImage2D)(GL_TEXTURE_2D, level, 0, 0, size, size, GL_RGBA, GL_BYTE, texels);
    }
    free(texels);
    return 1;
}

int rs64_gles_land_begin(void) {
    int ready = 1;

    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_LAND_UNIT);
    if (texture == 0 || generation != rs64_land_generation()) {
        ready = make_map();
    }
    if (ready) {
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, texture);
        RS64_GL(glBindSampler)(RS64_GLES_LAND_UNIT, sampler);
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_LAND_GRAIN_UNIT);
        ready = grain_texture != 0 || make_grain();
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, grain_texture);
        RS64_GL(glBindSampler)(RS64_GLES_LAND_GRAIN_UNIT, grain_sampler);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    return ready;
}

void rs64_gles_land_constants(Rs64SunConstants *k) {
    memcpy(k->land, place, sizeof(place));
    k->land_detail[0] = grain;
}

void rs64_gles_land_unbind(void) {
    int unit;

    for (unit = RS64_GLES_LAND_UNIT; unit <= RS64_GLES_LAND_GRAIN_UNIT; unit++) {
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + unit);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D, 0);
        RS64_GL(glBindSampler)(unit, 0);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

void rs64_gles_land_forget(void) {
    texture = sampler = grain_texture = grain_sampler = 0;
    generation = 0;
}

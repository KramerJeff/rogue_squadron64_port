#include <math.h>
#include <stdio.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "gles.h"
#include "model.h"
#include "sun.h"
#include "../sun.h"

#define MAP_SIZE 2048
#define DEPTH_REACH 30.0f
#define LEAST_LIGHT 0.25f
#define OBJECT_SHARE 0.76f
#define RS64_LAMP_SPAN 32
#define TEXT_OF(x) #x
#define TEXT(x) TEXT_OF(x)

_Static_assert(RS64_LAMP_SPAN == RS64_LAMPS * 2, "two values for each lamp");

static const float map_reach[RS64_GLES_SUN_MAPS] = {2.5f, RS64_SUN_REACH};
static const float map_ahead[RS64_GLES_SUN_MAPS] = {1.9f, RS64_SUN_AHEAD};

const char rs64_gles_sun_block[] =
    "layout(std140) uniform Sun {\n"
    "    highp mat4 u_world;\n"
    "    highp mat4 u_light[2];\n"
    "    highp vec4 u_towards;\n"
    "    highp vec4 u_sun_eye;\n"
    "    highp vec4 u_land_place;\n"
    "    highp vec4 u_land_look[5];\n"
    "    highp vec4 u_shadow;\n"
    "    highp vec4 u_beam;\n"
    "    highp vec4 u_dim;\n"
    "    highp vec4 u_lamps[" TEXT(RS64_LAMP_SPAN) "];\n"
    "    highp mat4 u_film_light;\n"
    "    highp vec4 u_film_look[3];\n"
    "};\n";

const char rs64_gles_sun_fragment[] =
    "in vec3 v_world;\n"
    "uniform highp sampler2DArrayShadow u_sun_map;\n"
    "uniform highp sampler2DArray u_sun_depth;\n"
    "uniform highp sampler2D u_hills;\n"
    "float sun_up = 0.0;\n"
    "float hill_shade(float solid) {\n"
    "    if (u_dim.w <= 0.0) return 0.0;\n"
    "    vec2 at = ((v_world.xz - u_land_place.xy) * 4.0 + 0.5) * u_land_place.zw;\n"
    "    if (max(abs(at.x - 0.5), abs(at.y - 0.5)) > 0.5) return 0.0;\n"
    "    vec4 h = texture(u_hills, at);\n"
    "    float hidden = smoothstep(0.0, h.z, solid > 0.5 ? v_world.y - h.y : h.x);\n"
    "    if (hidden > 0.0) sun_up = max(sun_up, h.w + 0.1);\n"
    "    return hidden * u_dim.w;\n"
    "}\n"
    "vec2 sun_spot(int i, float count, float turn) {\n"
    "    float a = turn + float(i) * 2.3999632;\n"
    "    return vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5) / count);\n"
    "}\n"
    "vec3 sun_gone(vec3 light) {\n"
    "    vec3 sun = min(max(light - u_shadow.rgb, 0.0), u_beam.rgb * max(sun_up, 0.0) * 1.15);\n"
    "    return max(1.0 - sun / max(light, 0.004), u_shadow.a);\n"
    "}\n"
    "float sun_seen(float solid) {\n"
    "    vec3 n = normalize(cross(dFdx(v_world), dFdy(v_world)));\n"
    "    n = dot(n, u_sun_eye.xyz - v_world) < 0.0 ? -n : n;\n"
    "    float up = dot(n, u_towards.xyz);\n"
    "    sun_up = up;\n"
    "    float facing = solid > 0.5 ? smoothstep(0.02, 0.3, up) : smoothstep(-0.05, 0.2, up);\n"
    "    float open = 1.0 - (solid > 0.5 ? facing : 1.0) * hill_shade(solid);\n"
    "    if (open <= 0.0) return 0.0;\n"
    "    vec3 p = (u_light[0] * vec4(v_world, 1.0)).xyz * 0.5 + 0.5;\n"
    "    vec2 e = abs(p.xy - 0.5);\n"
    "    float map = 0.0;\n"
    "    float wide = 5.0;\n"
    "    float shown = facing;\n"
    "    if (max(e.x, e.y) > 0.47) {\n"
    "        p = (u_light[1] * vec4(v_world, 1.0)).xyz * 0.5 + 0.5;\n"
    "        e = abs(p.xy - 0.5);\n"
    "        map = 1.0;\n"
    "        wide = 32.0;\n"
    "        shown *= 1.0 - smoothstep(0.42, 0.49, max(e.x, e.y));\n"
    "    }\n"
    "    if (shown <= 0.0) return open;\n"
    "    float slope = min(sqrt(max(1.0 - up * up, 0.0)) / max(up, 0.1), 6.0);\n"
    "    float at = p.z - ((solid > 0.5 ? 0.004 : 0.006) + 2.0 * wide / 2048.0 * slope) / 60.0;\n"
    "    float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853;\n"
    "    float depth = 0.0;\n"
    "    float found = 0.0;\n"
    "    for (int i = 0; i < 8; i++) {\n"
    "        float d = textureLod(u_sun_depth, vec3(p.xy + sun_spot(i, 8.0, turn) * 0.1 / wide, map), 0.0).r;\n"
    "        float hit = step(d, at);\n"
    "        depth += d * hit;\n"
    "        found += hit;\n"
    "    }\n"
    "    if (found == 0.0) return open;\n"
    "    float soft = clamp((p.z - depth / found) * 60.0 * 0.022, wide / 2048.0, 0.1) / wide;\n"
    "    float lit = 0.0;\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        lit += texture(u_sun_map, vec4(p.xy + sun_spot(i, 16.0, turn) * soft, map, at));\n"
    "    }\n"
    "    return min(mix(1.0, lit / 16.0, shown), open);\n"
    "}\n";

const char rs64_gles_lamp_fragment[] =
    "#define LAMP_WRAP 0.35\n"
    "vec3 lamp_light(vec3 out_way) {\n"
    "    vec3 n = cross(dFdx(v_world), dFdy(v_world));\n"
    "    n = dot(n, u_sun_eye.xyz - v_world) < 0.0 ? -n : n;\n"
    "    n = normalize(dot(out_way, out_way) > 0.0001 ? out_way : n);\n"
    "    vec3 light = vec3(0.0);\n"
    "    for (int i = 0; i < " TEXT(RS64_LAMP_SPAN) "; i += 2) {\n"
    "        if (float(i) >= u_sun_eye.w) break;\n"
    "        vec3 to = u_lamps[i].xyz - v_world;\n"
    "        float far = length(to);\n"
    "        float near = 1.0 - far / u_lamps[i].w;\n"
    "        if (near > 0.0 && far > 0.0) light += u_lamps[i + 1].rgb * (near * max((dot(n, to) / far + LAMP_WRAP) / (1.0 + LAMP_WRAP), 0.0));\n"
    "    }\n"
    "    return light;\n"
    "}\n";

static const char caster_vertex[] =
    "layout(location = 0) in vec4 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "uniform int u_map;\n"
    "uniform vec4 u_tc;\n"
    "out highp vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = a_st * u_tc.xy + u_tc.zw;\n"
    "    gl_Position = u_light[u_map] * vec4((u_world * a_pos).xyz, 1.0);\n"
    "    gl_Position.z = max(gl_Position.z, -0.9999);\n"
    "}\n";

static const char model_caster_vertex[] =
    "layout(location = 0) in vec3 a_place;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "uniform int u_map;\n"
    "uniform vec4 u_tc;\n"
    "out highp vec2 v_uv;\n"
    "void main() {\n"
    "    v_uv = a_st * u_tc.xy + u_tc.zw;\n"
    "    gl_Position = u_light[u_map] * vec4((u_world * (u_model_place * vec4(a_place, 1.0))).xyz, 1.0);\n"
    "    gl_Position.z = max(gl_Position.z, -0.9999);\n"
    "}\n";

static const char solid_fragment[] =
    "#version 300 es\n"
    "void main() {}\n";

static const char cut_fragment[] =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in highp vec2 v_uv;\n"
    "uniform sampler2D u_picture;\n"
    "void main() { if (texture(u_picture, v_uv).a < 0.5) discard; }\n";

typedef struct {
    GLuint program;
    GLint map, tc;
} Caster;

static struct {
    Caster solid, cut;
    Caster model_solid, model_cut;
    int no_models;
    GLuint texture;
    GLuint fbo[RS64_GLES_SUN_MAPS];
    GLuint compare, depth;
    int map;
} pass;
static int broken;

int rs64_gles_sun_works(void) {
    return !__atomic_load_n(&broken, __ATOMIC_RELAXED);
}

void rs64_gles_sun_forget(void) {
    memset(&pass, 0, sizeof(pass));
}

int rs64_gles_sunlit(const Rs64GfxDraw *d) {
    u32 l = d->othermode_l;
    int see_through = (l & FORCE_BL) && ((l >> 20) & 3) == G_BL_CLR_MEM && ((l >> 16) & 3) != 2;

    if (!d->sunlit || d->bright || d->screen_space || d->light || !(l & Z_UPD) || see_through || rs64_gfx_at_far_plane(d)) {
        return RS64_SUNLIT_NONE;
    }
    return d->terrain ? RS64_SUNLIT_GROUND : RS64_SUNLIT_OBJECT;
}

static void light_matrix(float out[16], const Rs64GfxSun *sun, int map) {
    const float *l = sun->towards;
    float reach = map_reach[map];
    float texel = 2.0f * reach / MAP_SIZE;
    float flat = sqrtf(l[0] * l[0] + l[2] * l[2]);
    float across[3] = {1, 0, 0};
    float along[3];
    float middle[3] = {0, 0, 0};
    int i;

    if (flat > 0.0001f) {
        across[0] = l[2] / flat;
        across[2] = -l[0] / flat;
    }
    along[0] = l[1] * across[2] - l[2] * across[1];
    along[1] = l[2] * across[0] - l[0] * across[2];
    along[2] = l[0] * across[1] - l[1] * across[0];
    for (i = 0; i < 3; i++) {
        float at = sun->eye[i] + sun->ahead[i] * map_ahead[map];
        middle[0] += across[i] * at;
        middle[1] += along[i] * at;
        middle[2] += l[i] * at;
    }
    middle[0] = floorf(middle[0] / texel) * texel;
    middle[1] = floorf(middle[1] / texel) * texel;
    for (i = 0; i < 3; i++) {
        out[i * 4] = across[i] / reach;
        out[i * 4 + 1] = along[i] / reach;
        out[i * 4 + 2] = -l[i] / DEPTH_REACH;
        out[i * 4 + 3] = 0.0f;
    }
    out[12] = -middle[0] / reach;
    out[13] = -middle[1] / reach;
    out[14] = middle[2] / DEPTH_REACH;
    out[15] = 1.0f;
}

void rs64_gles_sun_constants(const Rs64GfxSun *sun, Rs64SunConstants *k) {
    int map;
    int i;

    memset(k, 0, sizeof(*k));
    memcpy(k->world, sun->world, sizeof(k->world));
    memcpy(k->towards, sun->towards, sizeof(sun->towards));
    memcpy(k->eye, sun->eye, sizeof(sun->eye));
    memcpy(k->shadow, sun->shadow, sizeof(sun->shadow));
    memcpy(k->beam, sun->beam, sizeof(sun->beam));
    k->shadow[3] = LEAST_LIGHT;
    for (i = 0; i < 3; i++) {
        float lit = sun->shadow[i] - sun->beam[i] * sun->towards[1];
        float left = lit > 0.0f ? sun->shadow[i] / lit : 1.0f;

        k->dim[i] = 1.0f - (1.0f - fmaxf(left, LEAST_LIGHT)) * OBJECT_SHARE;
    }
    for (map = 0; map < RS64_GLES_SUN_MAPS; map++) {
        light_matrix(k->light[map], sun, map);
    }
}

void rs64_gles_lamp_constants(const Rs64GfxFrame *f, Rs64SunConstants *k) {
    u32 i;

    k->eye[3] = (float)(f->lamp_count * 2);
    for (i = 0; i < f->lamp_count; i++) {
        memcpy(&k->lamps[i][0], f->lamps[i].place, sizeof(f->lamps[i].place));
        k->lamps[i][3] = f->lamps[i].range;
        memcpy(&k->lamps[i][4], f->lamps[i].colour, sizeof(f->lamps[i].colour));
    }
}

static int make_caster(Caster *c, const char *fragment, int model) {
    const char *vertex[] = {"#version 300 es\n", rs64_gles_sun_block, model ? rs64_gles_model_block : "",
                            model ? model_caster_vertex : caster_vertex};
    GLint picture;

    c->program = rs64_gles_link(vertex, 4, fragment);
    if (c->program == 0) {
        return 0;
    }
    RS64_GL(glUniformBlockBinding)(c->program, RS64_GL(glGetUniformBlockIndex)(c->program, "Sun"), RS64_GLES_SUN_BLOCK);
    if (model) {
        RS64_GL(glUniformBlockBinding)(c->program, RS64_GL(glGetUniformBlockIndex)(c->program, "Model"),
                                       RS64_GLES_MODEL_BLOCK);
    }
    c->map = RS64_GL(glGetUniformLocation)(c->program, "u_map");
    c->tc = RS64_GL(glGetUniformLocation)(c->program, "u_tc");
    picture = RS64_GL(glGetUniformLocation)(c->program, "u_picture");
    if (picture >= 0) {
        RS64_GL(glUseProgram)(c->program);
        RS64_GL(glUniform1i)(picture, 0);
    }
    return 1;
}

static GLuint make_sampler(GLint filter, int compare) {
    GLuint s = 0;

    RS64_GL(glGenSamplers)(1, &s);
    RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_MIN_FILTER, filter);
    RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_MAG_FILTER, filter);
    RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (compare) {
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        RS64_GL(glSamplerParameteri)(s, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    }
    return s;
}

static int make_maps(void) {
    GLenum none = GL_NONE;
    int i;

    RS64_GL(glGenTextures)(1, &pass.texture);
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SUN_UNIT);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D_ARRAY, pass.texture);
    RS64_GL(glTexStorage3D)(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT16, MAP_SIZE, MAP_SIZE, RS64_GLES_SUN_MAPS);
    pass.compare = make_sampler(GL_LINEAR, 1);
    pass.depth = make_sampler(GL_NEAREST, 0);
    RS64_GL(glGenFramebuffers)(RS64_GLES_SUN_MAPS, pass.fbo);
    for (i = 0; i < RS64_GLES_SUN_MAPS; i++) {
        RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[i]);
        RS64_GL(glFramebufferTextureLayer)(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, pass.texture, 0, i);
        RS64_GL(glDrawBuffers)(1, &none);
        RS64_GL(glReadBuffer)(GL_NONE);
        if (RS64_GL(glCheckFramebufferStatus)(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            return 0;
        }
    }
    return 1;
}

int rs64_gles_sun_begin(void) {
    if (!rs64_gles_sun_works()) {
        return 0;
    }
    if (pass.texture == 0 &&
        (!make_caster(&pass.solid, solid_fragment, 0) || !make_caster(&pass.cut, cut_fragment, 0) || !make_maps())) {
        fprintf(stderr, "gles: no sun shadows on this device\n");
        __atomic_store_n(&broken, 1, __ATOMIC_RELAXED);
        return 0;
    }
    RS64_GL(glViewport)(0, 0, MAP_SIZE, MAP_SIZE);
    RS64_GL(glDisable)(GL_SCISSOR_TEST);
    RS64_GL(glDisable)(GL_BLEND);
    RS64_GL(glDisable)(GL_SAMPLE_ALPHA_TO_COVERAGE);
    RS64_GL(glDisable)(GL_POLYGON_OFFSET_FILL);
    RS64_GL(glEnable)(GL_DEPTH_TEST);
    RS64_GL(glDepthFunc)(GL_LEQUAL);
    RS64_GL(glDepthMask)(GL_TRUE);
    RS64_GL(glClearDepthf)(1.0f);
    return 1;
}

static void use(const Caster *c) {
    RS64_GL(glUseProgram)(c->program);
    RS64_GL(glUniform1i)(c->map, pass.map);
}

void rs64_gles_sun_map(int map) {
    pass.map = map;
    RS64_GL(glBindFramebuffer)(GL_FRAMEBUFFER, pass.fbo[map]);
    RS64_GL(glClear)(GL_DEPTH_BUFFER_BIT);
}

static const Caster *caster(int model, int cut) {
    Caster *c = cut ? &pass.model_cut : &pass.model_solid;

    if (!model) {
        return cut ? &pass.cut : &pass.solid;
    }
    if (c->program == 0 && !pass.no_models) {
        pass.no_models = !make_caster(c, cut ? cut_fragment : solid_fragment, 1);
    }
    return c->program != 0 ? c : NULL;
}

int rs64_gles_sun_warm_models(void) {
    return (caster(1, 0) != NULL) + (caster(1, 1) != NULL);
}

int rs64_gles_sun_cut(int model, const float *tc, unsigned int texture, unsigned int sampler) {
    const Caster *c = caster(model, tc != NULL);

    if (c == NULL) {
        return 0;
    }
    use(c);
    if (tc == NULL) {
        return 1;
    }
    RS64_GL(glUniform4fv)(c->tc, 1, tc);
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D, texture);
    RS64_GL(glBindSampler)(0, sampler);
    return 1;
}

void rs64_gles_sun_end(void) {
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SUN_UNIT);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D_ARRAY, pass.texture);
    RS64_GL(glBindSampler)(RS64_GLES_SUN_UNIT, pass.compare);
    RS64_GL(glActiveTexture)(GL_TEXTURE0 + RS64_GLES_SUN_DEPTH_UNIT);
    RS64_GL(glBindTexture)(GL_TEXTURE_2D_ARRAY, pass.texture);
    RS64_GL(glBindSampler)(RS64_GLES_SUN_DEPTH_UNIT, pass.depth);
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
    RS64_GL(glDisable)(GL_DEPTH_TEST);
}

void rs64_gles_sun_unbind(void) {
    int unit;

    for (unit = RS64_GLES_SUN_UNIT; unit <= RS64_GLES_SUN_DEPTH_UNIT; unit++) {
        RS64_GL(glActiveTexture)(GL_TEXTURE0 + unit);
        RS64_GL(glBindTexture)(GL_TEXTURE_2D_ARRAY, 0);
        RS64_GL(glBindSampler)(unit, 0);
    }
    RS64_GL(glActiveTexture)(GL_TEXTURE0);
}

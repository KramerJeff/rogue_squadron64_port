#include <stdio.h>
#include <string.h>

#include <GLES3/gl3.h>

#include "dome.h"
#include "gles.h"
#include "model.h"
#include "sky.h"
#include "hills.h"
#include "land.h"
#include "sun.h"
#include "trench.h"
#include "water.h"
#include "../settings.h"
#include "../hash.h"

#define CACHE_SIZE 1024
#define FOG_NONE 0
#define FOG_BY_SHADE 1
#define FOG_BY_FOG 2

typedef struct {
    u32 combine_hi, combine_lo;
    u8 cycle, alpha_compare, textures, fog, sharp, smooth, water, sunlit, land, model, lamps, film, dome;
} Key;

typedef struct {
    int used;
    Key key;
    Rs64GlesProgram program;
} Entry;

static Entry cache[CACHE_SIZE];
static int break_next;
static Rs64GlesProgram overflow;

const char rs64_gles_draw_block[] =
    "layout(std140) uniform Draw {\n"
    "    highp vec4 u_prim;\n"
    "    highp vec4 u_env;\n"
    "    highp vec4 u_fog;\n"
    "    highp vec4 u_blend;\n"
    "    highp vec4 u_vp_scale;\n"
    "    highp vec4 u_vp_trans;\n"
    "    highp vec4 u_tc0;\n"
    "    highp vec4 u_tc1;\n"
    "    highp vec2 u_fb;\n"
    "    highp vec2 u_ymap;\n"
    "    highp float u_xoff;\n"
    "    highp float u_lod;\n"
    "    highp int u_screen;\n"
    "    highp int u_far_sky;\n"
    "};\n";

static const char vertex_head[] = "#version 300 es\n";

#define VERTEX_VALUES \
    "layout(location = 1) in vec2 a_st;\n" \
    "layout(location = 2) in vec4 a_col;\n" \
    "out vec4 v_col;\n" \
    "out vec2 v_uv0;\n" \
    "out vec2 v_uv1;\n"

#define VERTEX_WORK \
    "#if defined(WATER) || defined(DOME)\n" \
    "    v_place = (u_inverse * a_pos).xyz;\n" \
    "#endif\n" \
    "#ifdef LAMPS\n" \
    "    LAMPS\n" \
    "#endif\n" \
    "#ifdef SUN\n" \
    "    v_world = (u_world * a_pos).xyz;\n" \
    "#endif\n" \
    "    v_uv0 = a_st * u_tc0.xy + u_tc0.zw;\n" \
    "    v_uv1 = a_st * u_tc1.xy + u_tc1.zw;\n" \
    "    if (u_screen == 1) {\n" \
    "        gl_Position = vec4((a_pos.x + u_xoff) / u_fb.x * 2.0 - 1.0, 1.0 - (a_pos.y * u_ymap.x + u_ymap.y) * 2.0, 0.0, 1.0);\n" \
    "    } else {\n" \
    "        float w = a_pos.w;\n" \
    "        vec2 sw = vec2(a_pos.x * u_vp_scale.x + u_vp_trans.x * w, a_pos.y * u_vp_scale.y + u_vp_trans.y * w);\n" \
    "        gl_Position = vec4((sw.x + u_xoff * w) / u_fb.x * 2.0 - w, w - (sw.y * u_ymap.x + u_ymap.y * w) * 2.0, u_far_sky == 1 ? w * 0.999999 : a_pos.z, w);\n" \
    "    }\n" \
    "}\n"

static const char vertex_body[] =
    "layout(location = 0) in vec4 a_pos;\n"
    VERTEX_VALUES
    "void main() {\n"
    "    v_col = a_col;\n"
    VERTEX_WORK;

static const char model_body[] =
    "layout(location = 0) in vec3 a_place;\n"
    "layout(location = 3) in vec3 a_normal;\n"
    VERTEX_VALUES
    "vec3 model_light(vec3 base) {\n"
    "    vec3 diffuse = vec3(0.0);\n"
    "    vec3 shine = vec3(0.0);\n"
    "    int count = int(u_model_fog.w + 0.5) - 1;\n"
    "    for (int i = 0; i < 8; i++) {\n"
    "        if (i >= count) break;\n"
    "        vec4 where = u_model_light[i * 2];\n"
    "        vec4 lamp = u_model_light[i * 2 + 1];\n"
    "        vec3 to = where.xyz;\n"
    "        float near = 1.0;\n"
    "        if (where.w > 0.5) {\n"
    "            to = a_place / 256.0 - where.xyz;\n"
    "            float far = length(to);\n"
    "            to = far > 0.0 ? to / far : vec3(0.0);\n"
    "            if (lamp.w != 0.0) near = far <= lamp.w ? (lamp.w - far) / lamp.w : -1.0;\n"
    "        }\n"
    "        float d = dot(a_normal, to);\n"
    "        if (d > 0.0 && near >= 0.0) {\n"
    "            diffuse += lamp.rgb * (d * near);\n"
    "            shine += lamp.rgb * (d / (u_model_material.w - u_model_material.w * d + d) * near);\n"
    "        }\n"
    "    }\n"
    "    vec3 lit = base * min(diffuse * u_model_material.y + u_model_ambient.rgb * u_model_material.x, vec3(1.0));\n"
    "    if (u_model_material.z != 0.0) lit.r = shine.b * u_model_material.z * 256.0;\n"
    "    return mod(floor(lit + 0.5), 256.0);\n"
    "}\n"
    "void main() {\n"
    "    vec4 a_pos = u_model_place * vec4(a_place, 1.0);\n"
    "    v_col = a_col;\n"
    "    if (u_model_fog.w > 0.5) v_col.rgb = model_light(a_col.rgb * 255.0) / 255.0;\n"
    "    if (u_model_fog.z > 0.5) {\n"
    "        float fog = a_pos.w > 0.0 ? (a_pos.z / a_pos.w * u_model_fog.x + u_model_fog.y) / 256.0 : 0.0;\n"
    "        v_col.a = floor(clamp(fog, 0.0, 255.0)) / 255.0;\n"
    "    }\n"
    VERTEX_WORK;

static const char model_lamps[] =
    "out vec3 v_out;\n"
    "out vec3 v_paint;\n"
    "#define LAMPS v_paint = a_col.rgb; v_out = (u_world * (u_model_place * vec4(a_normal * (u_model_ambient.w * 256.0), 0.0))).xyz;\n";

static const char sharp_helper[] =
    "vec4 sharp_texture(sampler2D s, vec2 uv) {\n"
    "    vec2 size = vec2(textureSize(s, 0));\n"
    "    vec2 p = uv * size;\n"
    "    vec2 d = fwidth(p);\n"
    "    vec2 seam = floor(p + 0.5);\n"
    "    vec2 q = seam + clamp((p - seam) / max(d, vec2(1e-5)), -0.5, 0.5);\n"
    "    p = mix(q, floor(p) + 0.5, step(d, vec2(1e-5)));\n"
    "    return texture(s, p / size);\n"
    "}\n";

static const char *colour_a[16] = {"c.rgb", "t0.rgb", "t1.rgb", "u_prim.rgb", "shade.rgb", "u_env.rgb", "vec3(1.0)", "vec3(0.5)"};
static const char *colour_b[16] = {"c.rgb", "t0.rgb", "t1.rgb", "u_prim.rgb", "shade.rgb", "u_env.rgb"};
static const char *colour_c[32] = {
    "c.rgb", "t0.rgb", "t1.rgb", "u_prim.rgb", "shade.rgb", "u_env.rgb", NULL, "vec3(c.a)",
    "vec3(t0.a)", "vec3(t1.a)", "vec3(u_prim.a)", "vec3(shade.a)", "vec3(u_env.a)", "vec3(u_lod)", "vec3(u_lod)",
};
static const char *colour_d[8] = {"c.rgb", "t0.rgb", "t1.rgb", "u_prim.rgb", "shade.rgb", "u_env.rgb", "vec3(1.0)"};
static const char *alpha_abd[8] = {"c.a", "t0.a", "t1.a", "u_prim.a", "shade.a", "u_env.a", "1.0", "0.0"};
static const char *alpha_c[8] = {"u_lod", "t0.a", "t1.a", "u_prim.a", "shade.a", "u_env.a", "u_lod", "0.0"};

static const char *pick(const char **table, u32 index, const char *zero) {
    return table[index] != NULL ? table[index] : zero;
}

static u32 field(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

static int append_cycle(char *out, size_t size, const Key *k, int n) {
    u32 hi = k->combine_hi;
    u32 lo = k->combine_lo;
    u32 a = n == 0 ? field(hi, 20, 4) : field(hi, 5, 4);
    u32 c = n == 0 ? field(hi, 15, 5) : field(hi, 0, 5);
    u32 aa = n == 0 ? field(hi, 12, 3) : field(lo, 21, 3);
    u32 ac = n == 0 ? field(hi, 9, 3) : field(lo, 18, 3);
    u32 b = n == 0 ? field(lo, 28, 4) : field(lo, 24, 4);
    u32 d = n == 0 ? field(lo, 15, 3) : field(lo, 6, 3);
    u32 ab = n == 0 ? field(lo, 12, 3) : field(lo, 3, 3);
    u32 ad = n == 0 ? field(lo, 9, 3) : field(lo, 0, 3);

    return snprintf(out, size, "    c = clamp(vec4((%s - %s) * %s + %s, (%s - %s) * %s + %s), 0.0, 1.0);\n",
                    pick(colour_a, a, "vec3(0.0)"), pick(colour_b, b, "vec3(0.0)"), pick(colour_c, c, "vec3(0.0)"),
                    pick(colour_d, d, "vec3(0.0)"), alpha_abd[aa], alpha_abd[ab], alpha_c[ac], alpha_abd[ad]);
}

static const char *holes(u32 alpha_compare, int smooth) {
    if (smooth) {
        return "    float cover = clamp((c.a - max(u_blend.a, 1.0 / 255.0)) / max(fwidth(c.a), 1.0 / 255.0) + 0.5, 0.0, 1.0);\n"
               "    if (cover == 0.0) discard;\n";
    }
    if (alpha_compare == G_AC_THRESHOLD) {
        return "    if (c.a == 0.0 || c.a < u_blend.a) discard;\n";
    }
    return alpha_compare == G_AC_DITHER ? "    if (c.a < 0.5) discard;\n" : NULL;
}

static void fragment_source(char *out, size_t size, const Key *k) {
    size_t at = 0;
    int real = k->water == RS64_WATER_REAL;
    int sky = k->sunlit >= RS64_SUNLIT_SKY;

    at += snprintf(out + at, size - at,
                   "#version 300 es\n"
                   "precision highp float;\n"
                   "in vec4 v_col;\n"
                   "in vec2 v_uv0;\n"
                   "in vec2 v_uv1;\n"
                   "uniform sampler2D u_tex0;\n"
                   "uniform sampler2D u_tex1;\n"
                   "%s%s%s%s"
                   "out vec4 o;\n"
                   "%s%s%s%s%s%s%s%s%s%s"
                   "void main() {\n"
                   "    vec4 shade = v_col;\n"
                   "    vec4 t0 = %s;\n"
                   "    vec4 t1 = %s;\n"
                   "%s"
                   "    vec4 c = vec4(0.0);\n",
                   rs64_gles_draw_block, real ? rs64_gles_water_block : "", k->sunlit || k->land || k->lamps ? rs64_gles_sun_block : "",
                   sky ? rs64_gles_sky_block : "", k->sharp ? sharp_helper : "", real ? rs64_gles_water_fragment : "",
                   sky ? rs64_gles_sky_paint : k->sunlit ? rs64_gles_sun_fragment : k->land || k->lamps ? "in vec3 v_world;\n" : "",
                   sky ? rs64_gles_sky_fragment : "", k->land && k->textures > 0 ? "#define LAND_PICTURE\n" : "",
                   k->land ? rs64_gles_land_names : "", k->land ? rs64_gles_land_paint : "", k->land ? rs64_gles_land_fragment : "",
                   k->lamps && k->model ? "in vec3 v_out;\nin vec3 v_paint;\n" : "", k->lamps ? rs64_gles_lamp_fragment : "",
                   k->textures >= 1 ? (k->sharp ? "sharp_texture(u_tex0, v_uv0)" : "texture(u_tex0, v_uv0)") : "vec4(1.0)",
                   k->textures >= 2 ? (k->sharp ? "sharp_texture(u_tex1, v_uv1)" : "texture(u_tex1, v_uv1)") : "t0",
                   k->water != RS64_WATER_N64 ? "    t0 = t1 = mix(t0, t1, u_lod);\n" : "");
    if (k->lamps && k->sunlit == RS64_SUNLIT_OBJECT) {
        at += snprintf(out + at, size - at, "    vec3 dim = mix(u_dim.rgb, vec3(1.0), sun_seen(1.0));\n");
    }
    if (k->lamps) {
        at += snprintf(out + at, size - at, "    shade.rgb += %s%s;\n", k->model ? "v_paint * lamp_light(v_out)" : "lamp_light(vec3(0.0))",
                       k->sunlit == RS64_SUNLIT_OBJECT ? " / dim" : "");
    }
    if (k->cycle == G_CYC_FILL >> G_MDSFT_CYCLETYPE) {
        at += snprintf(out + at, size - at, "    c = shade;\n");
    } else if (k->cycle == G_CYC_COPY >> G_MDSFT_CYCLETYPE) {
        at += snprintf(out + at, size - at, "    c = t0;\n");
    } else {
        at += append_cycle(out + at, size - at, k, 0);
        if (k->cycle == G_CYC_2CYCLE >> G_MDSFT_CYCLETYPE) {
            at += append_cycle(out + at, size - at, k, 1);
        }
    }
    if (holes(k->alpha_compare, k->smooth) != NULL) {
        at += snprintf(out + at, size - at, "%s", holes(k->alpha_compare, k->smooth));
    }
    if (real) {
        at += snprintf(out + at, size - at, "    c.rgb = mix(c.rgb, water(c.rgb), smoothstep(0.0, 0.05, t0.b - t0.r));\n");
    }
    if (k->land && rs64_gles_land_probe != NULL) {
        at += snprintf(out + at, size - at, "    float sea = %s;\n    %s\n",
                       k->land == RS64_LAND_WET ? "smoothstep(0.0, 0.05, t0.b - t0.r)" : "0.0", rs64_gles_land_probe);
    } else if (k->land) {
        at += snprintf(out + at, size - at, "    c.rgb = %s;\n",
                       k->land == RS64_LAND_WET ? "mix(land(c.rgb), c.rgb, smoothstep(0.0, 0.05, t0.b - t0.r))" : "land(c.rgb)");
    }
    if (k->sunlit == RS64_SUNLIT_OBJECT) {
        at += snprintf(out + at, size - at, "    c.rgb *= %s;\n", k->lamps ? "dim" : "mix(u_dim.rgb, vec3(1.0), sun_seen(1.0))");
    } else if (k->sunlit == RS64_SUNLIT_GROUND) {
        at += snprintf(out + at, size - at, "    float sun = sun_seen(0.0);\n    c.rgb *= mix(sun_gone(shade.rgb), vec3(1.0), sun);\n");
    }
    if (k->sunlit == RS64_SUNLIT_SKY) {
        at += snprintf(out + at, size - at, "    c = vec4(sky_here(), 1.0);\n");
    } else if (k->sunlit == RS64_SUNLIT_BODY) {
        at += snprintf(out + at, size - at, "    sky_here();\n    c.a *= 1.0 - sk_cover;\n");
    }
    if (k->fog == FOG_BY_SHADE) {
        at += snprintf(out + at, size - at, "    c.rgb = mix(c.rgb, u_fog.rgb, shade.a);\n");
    } else if (k->fog == FOG_BY_FOG) {
        at += snprintf(out + at, size - at, "    c.rgb = mix(c.rgb, u_fog.rgb, u_fog.a);\n");
    }
    at += snprintf(out + at, size - at, "    o = %s;\n}\n", k->smooth ? "vec4(c.rgb, cover)" : "c");
    if (break_next) {
        snprintf(out + at, size - at, "this is not glsl\n");
        break_next = 0;
    }
}

static const char fallback_source[] =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec4 v_col;\n"
    "out vec4 o;\n"
    "void main() { o = v_col; }\n";

static GLuint compile(GLenum kind, const char *const *sources, int count) {
    GLuint s = RS64_GL(glCreateShader)(kind);
    GLint ok = 0;
    RS64_GL(glShaderSource)(s, count, sources, NULL);
    RS64_GL(glCompileShader)(s);
    RS64_GL(glGetShaderiv)(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        RS64_GL(glGetShaderInfoLog)(s, sizeof(log), NULL, log);
        fprintf(stderr, "gles: shader does not compile: %s\n", log);
        RS64_GL(glDeleteShader)(s);
        return 0;
    }
    return s;
}

unsigned int rs64_gles_link(const char *const *vertex, int count, const char *fragment) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertex, count);
    GLuint fs = fragment != NULL ? compile(GL_FRAGMENT_SHADER, &fragment, 1) : 0;
    GLuint p;
    GLint ok = 0;

    if (vs == 0 || fs == 0) {
        if (vs != 0) {
            RS64_GL(glDeleteShader)(vs);
        }
        return 0;
    }
    p = RS64_GL(glCreateProgram)();
    RS64_GL(glAttachShader)(p, vs);
    RS64_GL(glAttachShader)(p, fs);
    RS64_GL(glLinkProgram)(p);
    RS64_GL(glDeleteShader)(vs);
    RS64_GL(glDeleteShader)(fs);
    RS64_GL(glGetProgramiv)(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        RS64_GL(glDeleteProgram)(p);
        return 0;
    }
    return p;
}

static GLuint link(const char *fragment, int real, int sunlit, int model, int lamps, int dome) {
    const char *vertex[] = {vertex_head, rs64_gles_draw_block, real ? rs64_gles_water_block : dome ? rs64_gles_dome_block : "",
                            real ? rs64_gles_water_vertex : dome ? rs64_gles_dome_vertex : "",
                            sunlit ? "#define SUN\nout vec3 v_world;\n" : "", sunlit ? rs64_gles_sun_block : "",
                            lamps && model ? model_lamps : "",
                            model ? rs64_gles_model_block : "", model ? model_body : vertex_body};

    return rs64_gles_link(vertex, 9, fragment);
}

static void locate(Rs64GlesProgram *out, GLuint p) {
    static const GLint units[RS64_GLES_SKY_UNITS] = {RS64_GLES_SKY_UNIT, RS64_GLES_SKY_UNIT + 1, RS64_GLES_SKY_UNIT + 2,
                                                    RS64_GLES_SKY_UNIT + 3};
    GLuint block = RS64_GL(glGetUniformBlockIndex)(p, "Draw");
    GLuint sky;

    out->program = p;
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_DRAW_BLOCK);
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Water");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_WATER_BLOCK);
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Model");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_MODEL_BLOCK);
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Dome");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_DOME_BLOCK);
    }
    block = RS64_GL(glGetUniformBlockIndex)(p, "Sun");
    if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, block, RS64_GLES_SUN_BLOCK);
    }
    sky = RS64_GL(glGetUniformBlockIndex)(p, "Sky");
    if (sky != GL_INVALID_INDEX) {
        RS64_GL(glUniformBlockBinding)(p, sky, RS64_GLES_SKY_BLOCK);
    }
    out->tex[0] = RS64_GL(glGetUniformLocation)(p, "u_tex0");
    out->tex[1] = RS64_GL(glGetUniformLocation)(p, "u_tex1");
    RS64_GL(glUseProgram)(p);
    rs64_gles_trench_units(p);
    if (out->tex[0] >= 0) {
        RS64_GL(glUniform1i)(out->tex[0], 0);
    }
    if (out->tex[1] >= 0) {
        RS64_GL(glUniform1i)(out->tex[1], 1);
    }
    if (sky != GL_INVALID_INDEX) {
        RS64_GL(glUniform1iv)(RS64_GL(glGetUniformLocation)(p, "u_sky_map"), RS64_GLES_SKY_UNITS, units);
    } else if (block != GL_INVALID_INDEX) {
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(p, "u_sun_map"), RS64_GLES_SUN_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(p, "u_sun_depth"), RS64_GLES_SUN_DEPTH_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(p, "u_hills"), RS64_GLES_HILLS_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(p, "u_land_map"), RS64_GLES_LAND_UNIT);
        RS64_GL(glUniform1i)(RS64_GL(glGetUniformLocation)(p, "u_land_grain"), RS64_GLES_LAND_GRAIN_UNIT);
    }
}

static int fog_on(const Rs64GfxDraw *d) {
    if (field(d->othermode_l, 30, 2) != G_BL_CLR_FOG) {
        return FOG_NONE;
    }
    if (field(d->othermode_l, 26, 2) == G_BL_A_SHADE) {
        return FOG_BY_SHADE;
    }
    return field(d->othermode_l, 26, 2) == G_BL_A_FOG ? FOG_BY_FOG : FOG_NONE;
}

static u32 hash(const Key *k) {
    return (u32)rs64_hash_bytes(0, k, sizeof(*k));
}

const Rs64GlesProgram *rs64_gles_program(const Rs64GfxDraw *d, int sharp, int smooth, int light) {
    Key k;
    u32 at;
    u32 probe;
    char source[24576];
    GLuint p;

    memset(&k, 0, sizeof(k));
    if (d->dome) {
        light = 0;
        k.dome = 1;
    } else if (light % RS64_SUNLIT_KINDS != RS64_SUNLIT_SKY) {
        k.combine_hi = d->combine_hi;
        k.combine_lo = d->combine_lo;
        k.cycle = (u8)field(d->othermode_h, G_MDSFT_CYCLETYPE, 2);
        k.alpha_compare = (u8)(d->othermode_l & 3);
        k.textures = (u8)d->texture_count;
        k.fog = (u8)fog_on(d);
        k.sharp = (u8)(sharp != 0);
        k.smooth = (u8)(smooth != 0);
        k.water = d->water;
    }
    k.sunlit = (u8)(light % RS64_SUNLIT_KINDS);
    k.land = (u8)(light % RS64_LAMPLIT / RS64_SUNLIT_KINDS);
    k.lamps = (u8)(light % RS64_FILMED / RS64_LAMPLIT);
    k.film = (u8)(light / RS64_FILMED);
    if (k.film) {
        memset(&k, 0, sizeof(k));
        k.film = 1;
        k.sunlit = (u8)(light % RS64_SUNLIT_KINDS);
    }
    k.model = d->model != 0;
    at = hash(&k);
    for (probe = 0; probe < CACHE_SIZE; probe++) {
        Entry *e = &cache[(at + probe) % CACHE_SIZE];
        if (!e->used) {
            break;
        }
        if (memcmp(&e->key, &k, sizeof(k)) == 0) {
            return &e->program;
        }
    }
    if (k.film) {
        rs64_gles_trench_source(source, sizeof(source), k.sunlit, 1);
    } else if (!k.dome) {
        fragment_source(source, sizeof(source), &k);
    }
    rs64_perf_count(RS64_PERF_SHADER_LINKS, 1);
    p = link(k.dome ? rs64_gles_dome_fragment : source, k.water == RS64_WATER_REAL, light, k.model, k.lamps, k.dome);
    if (p == 0) {
        fprintf(stderr, "gles: combine %06x %08x falls back to vertex colour\n", k.combine_hi, k.combine_lo);
        p = link(fallback_source, 0, 0, k.model, 0, 0);
    }
    if (probe == CACHE_SIZE) {
        if (overflow.program != 0) {
            RS64_GL(glDeleteProgram)(overflow.program);
        }
        locate(&overflow, p);
        return &overflow;
    }
    {
        Entry *e = &cache[(at + probe) % CACHE_SIZE];
        e->used = 1;
        e->key = k;
        locate(&e->program, p);
        return &e->program;
    }
}

int rs64_gles_has_holes(const Rs64GfxDraw *d, int smooth) {
    return holes(d->othermode_l & 3, smooth) != NULL;
}

const Rs64GlesProgram *rs64_gles_solid_program(void) {
    static const Rs64GfxDraw solid = {
        .combine_hi = 0x00119623, .combine_lo = 0xff2fffff, .othermode_h = G_CYC_FILL};

    return rs64_gles_program(&solid, 0, 0, 0);
}

void rs64_gles_shader_forget(void) {
    memset(cache, 0, sizeof(cache));
    memset(&overflow, 0, sizeof(overflow));
}

void rs64_gles_test_break_next_shader(void) {
    break_next = 1;
}

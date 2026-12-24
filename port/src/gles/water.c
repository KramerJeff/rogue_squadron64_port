#include "water.h"

#include <string.h>

#include "../settings.h"

typedef struct {
    float deep[3], art;
    float horizon[3], zenith[3];
    float sun[3];
    float glint[3];
} WaterLook;

#define RIPPLE_SPEED 1.3f

static const WaterLook night = {{0.010f, 0.045f, 0.065f}, 0.45f, {0.20f, 0.25f, 0.31f}, {0.045f, 0.07f, 0.125f},
                                {-0.73f, 0.42f, -0.53f},  {0.75f, 0.86f, 1.0f}};
static const WaterLook haze = {{0.010f, 0.050f, 0.055f}, 0.55f, {0.42f, 0.43f, 0.35f}, {0.20f, 0.22f, 0.20f},
                               {-0.73f, 0.42f, -0.53f},  {0.55f, 0.55f, 0.45f}};
static const WaterLook sunset = {{0.020f, 0.085f, 0.105f}, 0.75f, {0.80f, 0.46f, 0.30f}, {0.34f, 0.22f, 0.27f},
                                 {-0.73f, 0.42f, -0.53f},  {1.0f, 0.68f, 0.42f}};
static const WaterLook day = {{0.005f, 0.10f, 0.17f}, 0.70f, {0.50f, 0.76f, 0.88f}, {0.12f, 0.44f, 0.72f},
                              {-0.73f, 0.42f, -0.53f},  {1.0f, 0.97f, 0.88f}};

const char rs64_gles_water_block[] =
    "layout(std140) uniform Water {\n"
    "    highp mat4 u_inverse;\n"
    "    highp vec4 u_eye;\n"
    "    highp vec4 u_place;\n"
    "    highp vec4 u_deep;\n"
    "    highp vec4 u_horizon;\n"
    "    highp vec4 u_zenith;\n"
    "    highp vec4 u_sun;\n"
    "    highp vec4 u_glint;\n"
    "};\n"
    "#define WATER\n";

const char rs64_gles_water_vertex[] = "out highp vec3 v_place;\n";

const char rs64_gles_water_fragment[] =
    "in highp vec3 v_place;\n"
    "float hash(vec2 p) {\n"
    "    p = fract(p * vec2(0.1031, 0.1030));\n"
    "    p += dot(p, p.yx + 33.33);\n"
    "    return fract((p.x + p.y) * p.x);\n"
    "}\n"
    "vec2 slope(vec2 p) {\n"
    "    vec2 i = floor(p);\n"
    "    vec2 f = fract(p);\n"
    "    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);\n"
    "    vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);\n"
    "    float a = hash(i);\n"
    "    float b = hash(i + vec2(1, 0));\n"
    "    float c = hash(i + vec2(0, 1));\n"
    "    float d = hash(i + vec2(1, 1));\n"
    "    return du * vec2((b - a) + (a - b - c + d) * u.y, (c - a) + (a - b - c + d) * u.x);\n"
    "}\n"
    "vec3 water(vec3 art) {\n"
    "    vec3 at = v_place + vec3(u_place.x, 0.0, u_place.z);\n"
    "    vec3 view = u_eye.xyz - v_place;\n"
    "    view.y = abs(view.y);\n"
    "    view = normalize(view);\n"
    "    float t = u_place.w;\n"
    "    float often = 2.9;\n"
    "    float steep = 0.062;\n"
    "    vec2 q = at.xz;\n"
    "    vec2 way = vec2(0.8, 0.6);\n"
    "    vec2 g = vec2(0.0);\n"
    "    float pixel = max(length(dFdx(v_place.xz)), length(dFdy(v_place.xz)));\n"
    "    for (int k = 0; k < 6; k++) {\n"
    "        float keep = 1.0 - smoothstep(0.15, 0.55, pixel * often);\n"
    "        g += keep * steep * (slope(q * often + way * t) + slope(q.yx * often * 1.13 - way * t * 0.8 + 17.0).yx);\n"
    "        q = mat2(0.8, 0.6, -0.6, 0.8) * q;\n"
    "        way = mat2(0.6, 0.8, -0.8, 0.6) * way;\n"
    "        often *= 1.9;\n"
    "        steep *= 0.9;\n"
    "        t *= 1.25;\n"
    "    }\n"
    "    vec3 n = normalize(vec3(-g.x, 1.0, -g.y));\n"
    "    float mirror = 0.02 + 0.98 * pow(1.0 - max(dot(n, view), 0.0), 5.0);\n"
    "    vec3 r = reflect(-view, n);\n"
    "    r.y = abs(r.y);\n"
    "    vec3 sky = mix(u_horizon.rgb, u_zenith.rgb, pow(clamp(r.y, 0.0, 1.0), 0.55));\n"
    "    float s = max(dot(r, u_sun.xyz), 0.0);\n"
    "    vec3 glint = u_glint.rgb * (0.9 * pow(s, 160.0) + 0.14 * pow(s, 12.0));\n"
    "    return mix(mix(u_deep.rgb, art, u_deep.a), sky, mirror) + glint;\n"
    "}\n";

static const WaterLook *look_for(int level) {
    switch (level) {
        case 2:
            return &haze;
        case 4:
            return &sunset;
        case 15:
            return &day;
        default:
            return &night;
    }
}

static float shine_of(int shine) {
    return shine == RS64_SHINE_LOW ? 0.45f : shine == RS64_SHINE_HIGH ? 1.8f : 1.0f;
}

void rs64_gles_water_constants(const Rs64GfxWaterView *v, Rs64WaterConstants *k) {
    const WaterLook *w = look_for(v->level);
    const float scale[3] = {1.0f / 512.0f, v->tall / 512.0f, 1.0f / 512.0f};
    int i;

    memset(k, 0, sizeof(*k));
    for (i = 0; i < 16; i++) {
        k->inverse[i] = i % 4 < 3 ? v->inverse[i] * scale[i % 4] : v->inverse[i];
    }
    for (i = 0; i < 3; i++) {
        k->eye[i] = v->eye[i] * scale[i];
        k->deep[i] = w->deep[i];
        k->horizon[i] = w->horizon[i];
        k->zenith[i] = w->zenith[i];
        k->sun[i] = w->sun[i];
        k->glint[i] = w->glint[i] * shine_of(v->shine);
    }
    k->deep[3] = w->art;
    k->place[0] = v->origin_x;
    k->place[2] = v->origin_z;
    k->place[3] = v->time * RIPPLE_SPEED;
}

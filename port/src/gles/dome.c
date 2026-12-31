#include "dome.h"

#include <math.h>
#include <string.h>

#define UNIT 256.0f
#define HIT_SECONDS 1.35f
#define INSIDE_FOOT 0.12f

static const float bands[RS64_GLES_DOME_BANDS][4] = {
    {0.0f, 0.9f, 1.0f, 0.0f}, {2.4f, -0.7f, -1.0f, 1.7f}, {4.2f, 0.55f, 0.6f, 3.1f}, {1.1f, -0.45f, -0.4f, 4.4f}};
static const float red[3] = {1.0f, 0.16f, 0.10f};
static const float green[3] = {0.25f, 1.0f, 0.2f};

const char rs64_gles_dome_block[] =
    "layout(std140) uniform Dome {\n"
    "    highp mat4 u_inverse;\n"
    "    highp vec4 u_eye;\n"
    "    highp vec4 u_how;\n"
    "    highp vec4 u_band[4];\n"
    "    highp vec4 u_hit[4];\n"
    "    highp vec4 u_tone[4];\n"
    "};\n"
    "#define DOME\n";

const char rs64_gles_dome_vertex[] = "out highp vec3 v_place;\n";

const char rs64_gles_dome_fragment[] =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(std140) uniform Dome {\n"
    "    highp mat4 u_inverse;\n"
    "    highp vec4 u_eye;\n"
    "    highp vec4 u_how;\n"
    "    highp vec4 u_band[4];\n"
    "    highp vec4 u_hit[4];\n"
    "    highp vec4 u_tone[4];\n"
    "};\n"
    "in vec4 v_col;\n"
    "in vec3 v_place;\n"
    "out vec4 o;\n"
    "const vec3 bright = vec3(0.36, 0.74, 1.0);\n"
    "const vec3 deep = vec3(0.40, 0.46, 0.93);\n"
    "float hash(vec3 p) {\n"
    "    p = fract(p * 0.3183 + 0.1);\n"
    "    p *= 17.0;\n"
    "    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));\n"
    "}\n"
    "float noise(vec3 x) {\n"
    "    vec3 i = floor(x);\n"
    "    vec3 f = fract(x);\n"
    "    f = f * f * (3.0 - 2.0 * f);\n"
    "    return mix(mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x), mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),\n"
    "               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x), mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);\n"
    "}\n"
    "float cloud(vec3 p) {\n"
    "    return noise(p) * 0.55 + noise(p * 2.1 + 3.0) * 0.28 + noise(p * 4.3 + 7.0) * 0.17;\n"
    "}\n"
    "void main() {\n"
    "    vec3 n = normalize(v_place);\n"
    "    float t = u_eye.w;\n"
    "    float up = u_how.x;\n"
    "    float facing = abs(dot(n, normalize(u_eye.xyz - n)));\n"
    "    float edge = 1.0;\n"
    "    float top = mix(-0.5, 1.12, up);\n"
    "    float ragged = 0.0;\n"
    "    if (up < 1.0) {\n"
    "        ragged = n.y + cloud(n * 7.0 + t * 0.6) * 0.10;\n"
    "        edge = 1.0 - smoothstep(top - 0.05, top, ragged);\n"
    "    }\n"
    "    if (v_col.r > 0.75) {\n"
    "        o = vec4(bright * (pow(clamp(facing * 2.6, 0.0, 1.0), 2.4) * 0.30 * edge * smoothstep(0.0, 0.08, n.y)), 0.0);\n"
    "        return;\n"
    "    }\n"
    "    float rim = pow(1.0 - facing, 3.2);\n"
    "    float foot = exp(-abs(n.y) * 26.0) * u_how.w;\n"
    "    float low = exp(-max(n.y, 0.0) * 5.0);\n"
    "    vec3 q = n * 2.6;\n"
    "    float slow = cloud(q + vec3(0.0, -t * 0.16, t * 0.05));\n"
    "    float flow = cloud(q * 1.7 + vec3(slow * 2.2, -t * 0.24, 0.0));\n"
    "    float film = smoothstep(0.35, 0.8, flow);\n"
    "    float thread = pow(1.0 - abs(flow * 2.0 - 1.0), 9.0);\n"
    "    float around = atan(n.z, n.x);\n"
    "    float sweep = 0.0;\n"
    "    for (int i = 0; i < 4; i++) {\n"
    "        float d = around - u_band[i].x - (slow - 0.5) * 0.9 - n.y * 0.5 * u_band[i].z;\n"
    "        d = abs(mod(d + 3.14159, 6.28318) - 3.14159);\n"
    "        sweep += u_band[i].y * exp(-d * d * 4.5);\n"
    "    }\n"
    "    float ring = n.y - u_how.y + (slow - 0.5) * 0.16;\n"
    "    ring = exp(-ring * ring * 34.0);\n"
    "    float body = 0.07 + 0.08 * film + low * 0.14 + sweep * (0.22 + 0.35 * film) + ring * (0.10 + 0.12 * film);\n"
    "    float shine = rim * 0.65 + foot * 0.75 + sweep * (thread * 0.55 + 0.10) + thread * 0.10 + ring * (thread * 0.45 + 0.08);\n"
    "    vec3 colour = mix(deep, bright, clamp(film * 0.7 + sweep * 0.5 + rim, 0.0, 1.0));\n"
    "    vec3 light = mix(bright, vec3(1.0), clamp(shine * 0.42, 0.0, 0.75)) * shine;\n"
    "    if (u_how.z > 0.5) {\n"
    "        float rough = (cloud(n * 9.0) - 0.5) * 0.10;\n"
    "        for (int i = 0; i < 4; i++) {\n"
    "            float age = u_hit[i].w;\n"
    "            if (age < 0.0) continue;\n"
    "            float d = acos(clamp(dot(n, u_hit[i].xyz), -1.0, 1.0));\n"
    "            float r = age * 1.15;\n"
    "            float outer = (d + rough - r) * (9.0 - age * 3.0);\n"
    "            float inner = (d + rough - r * 0.62) * 13.0;\n"
    "            float wave = exp(-outer * outer) + 0.55 * exp(-inner * inner);\n"
    "            float fade = pow(max(1.0 - age / 1.35, 0.0), 1.4);\n"
    "            float spot = exp(-d * d * 90.0) * max(1.0 - age * 2.6, 0.0);\n"
    "            vec3 hue = mix(u_tone[i].rgb, bright, smoothstep(0.1, 0.9, age));\n"
    "            light += hue * wave * fade * 1.25 + hue * exp(-d * d * 7.0) * fade * 0.35 + vec3(spot * 2.0);\n"
    "            body += wave * fade * 0.16;\n"
    "        }\n"
    "    }\n"
    "    if (up < 1.0) light += mix(bright, vec3(1.0), 0.5) * exp(-abs(ragged - top) * 34.0) * 1.5;\n"
    "    float strong = (v_col.r > 0.25 ? 0.5 : 1.0) * edge * smoothstep(-0.34, -0.15, n.y);\n"
    "    body = clamp(body * strong, 0.0, 0.85);\n"
    "    o = vec4(colour * body + light * strong * 0.8, body);\n"
    "}\n";

void rs64_gles_dome_constants(const Rs64GfxDomeView *v, Rs64DomeConstants *k) {
    static const float scale[3] = {1.0f / UNIT, -1.0f / UNIT, 1.0f / UNIT};
    const Rs64Dome *d = &v->dome;
    int i;

    memset(k, 0, sizeof(*k));
    for (i = 0; i < 16; i++) {
        k->inverse[i] = i % 4 < 3 ? v->inverse[i] * scale[i % 4] : v->inverse[i];
    }
    memcpy(k->eye, v->eye, sizeof(v->eye));
    k->eye[3] = d->clock;
    k->how[0] = d->up;
    k->how[1] = sinf(d->clock * 1.9f) * 1.15f;
    k->how[2] = (float)d->hits;
    k->how[3] = v->eye[0] * v->eye[0] + v->eye[1] * v->eye[1] + v->eye[2] * v->eye[2] > 1.0f ? 1.0f : INSIDE_FOOT;
    for (i = 0; i < RS64_GLES_DOME_BANDS; i++) {
        float swell = 0.5f + 0.5f * sinf(d->clock * 0.8f + bands[i][3]);

        k->band[i][0] = fmodf(bands[i][0] + bands[i][1] * d->clock, 6.2831853f);
        k->band[i][1] = swell * swell;
        k->band[i][2] = bands[i][2];
    }
    for (i = 0; i < RS64_DOME_HITS; i++) {
        k->hit[i][3] = -1.0f;
        if (i < d->hits) {
            memcpy(k->hit[i], d->hit[i].way, sizeof(d->hit[i].way));
            k->hit[i][3] = d->hit[i].age * HIT_SECONDS;
            memcpy(k->tone[i], d->hit[i].green ? green : red, sizeof(red));
        }
    }
}

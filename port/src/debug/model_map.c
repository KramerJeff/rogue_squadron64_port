#include "model_map.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define DEGREE 0.0174532925f
#define NEAR 0.0001f

int rs64_model_look_read(const char *line, Rs64ModelLook *look) {
    float *m = look->middle;

    if (sscanf(line, "%f %f %f %f %f %f %d", &look->turn, &look->tilt, &look->away, &m[0], &m[1], &m[2], &look->detail) != 7) {
        return 0;
    }
    return isfinite(look->turn) && fabsf(look->tilt) < 90.0f && isfinite(look->away) && look->away > 0.0f && isfinite(m[0]) &&
           isfinite(m[1]) && isfinite(m[2]) && look->detail >= 0 && look->detail < RS64_VIEW_DETAILS;
}

static float mirrored(const float m[4][3]) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                       m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]) < 0.0f
               ? -1.0f
               : 1.0f;
}

int rs64_model_look_place(const Rs64ModelLook *look, const float object[4][3], float camera[4][3]) {
    float side = mirrored(camera);
    float length = sqrtf(object[0][2] * object[0][2] + object[2][2] * object[2][2]);
    float turn = look->turn * DEGREE;
    float tilt = look->tilt * DEGREE;
    float front[3];
    float right[3];
    float out[3];
    float up[3];
    int i;

    if (length < 0.001f) {
        return 0;
    }
    front[0] = object[0][2] / length;
    front[1] = 0.0f;
    front[2] = object[2][2] / length;
    right[0] = front[2];
    right[1] = 0.0f;
    right[2] = -front[0];
    for (i = 0; i < 3; i++) {
        out[i] = cosf(tilt) * (cosf(turn) * front[i] + sinf(turn) * right[i]);
        camera[3][i] = object[3][i] + look->middle[0] * right[i] + look->middle[2] * front[i];
    }
    out[1] = -sinf(tilt);
    camera[3][1] -= look->middle[1];
    length = sqrtf(out[0] * out[0] + out[2] * out[2]);
    right[0] = -out[2] / length;
    right[2] = out[0] / length;
    up[0] = -out[1] * right[2];
    up[1] = -out[2] * right[0] + out[0] * right[2];
    up[2] = out[1] * right[0];
    for (i = 0; i < 3; i++) {
        camera[i][0] = right[i] * side;
        camera[i][1] = up[i];
        camera[i][2] = -out[i];
        camera[3][i] += out[i] * look->away;
    }
    return 1;
}

void rs64_model_map_clear(Rs64ModelMap *map) {
    size_t size = (size_t)map->width * map->height;

    memset(map->depth, 0, size * sizeof(*map->depth));
    memset(map->part, 0, size);
}

static int first_of(float a) {
    return (int)ceilf(a - 0.5f);
}

static void face(Rs64ModelMap *map, const float p[3][3], u8 part) {
    float x0 = fmaxf(fminf(fminf(p[0][0], p[1][0]), p[2][0]), 0.0f);
    float x1 = fminf(fmaxf(fmaxf(p[0][0], p[1][0]), p[2][0]), (float)map->width);
    float y0 = fmaxf(fminf(fminf(p[0][1], p[1][1]), p[2][1]), 0.0f);
    float y1 = fminf(fmaxf(fmaxf(p[0][1], p[1][1]), p[2][1]), (float)map->height);
    float area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[1][1] - p[0][1]) * (p[2][0] - p[0][0]);
    int x;
    int y;

    if (!(x0 < x1 && y0 < y1) || !(fabsf(area) > 0.0f)) {
        return;
    }
    for (y = first_of(y0); y < first_of(y1); y++) {
        for (x = first_of(x0); x < first_of(x1); x++) {
            float px = x + 0.5f;
            float py = y + 0.5f;
            float b = ((px - p[0][0]) * (p[2][1] - p[0][1]) - (py - p[0][1]) * (p[2][0] - p[0][0])) / area;
            float c = ((p[1][0] - p[0][0]) * (py - p[0][1]) - (p[1][1] - p[0][1]) * (px - p[0][0])) / area;
            float a = 1.0f - b - c;
            float near;
            int at = y * map->width + x;

            if (a < 0.0f || b < 0.0f || c < 0.0f) {
                continue;
            }
            near = a * p[0][2] + b * p[1][2] + c * p[2][2];
            if (map->part[at] == 0 || near * map->depth[at] > 1.0f) {
                map->part[at] = part;
                map->depth[at] = 1.0f / near;
            }
        }
    }
}

void rs64_model_map_draw(Rs64ModelMap *map, const float place[3][4], const Rs64ModelVertex *vertices, const u16 *indices,
                         u32 count, u8 part) {
    u32 i;

    for (i = 0; i + 2 < count; i += 3) {
        float p[3][3];
        int k;

        for (k = 0; k < 3; k++) {
            const Rs64ModelVertex *v = &vertices[indices[i + k]];
            float w = place[2][0] * v->x + place[2][1] * v->y + place[2][2] * v->z + place[2][3];

            if (!(w > NEAR)) {
                break;
            }
            p[k][0] = (place[0][0] * v->x + place[0][1] * v->y + place[0][2] * v->z + place[0][3]) / w;
            p[k][1] = (place[1][0] * v->x + place[1][1] * v->y + place[1][2] * v->z + place[1][3]) / w;
            p[k][2] = 1.0f / w;
        }
        if (k == 3) {
            face(map, p, part);
        }
    }
}

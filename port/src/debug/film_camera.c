#include <math.h>

#include "film_camera.h"

#define TO_RADIANS 0.0174532925f
#define SHORTEST 0.001f

static float length_of(const float *v) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static int make_unit(float *v) {
    float length = length_of(v);
    int i;

    if (length < SHORTEST) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        v[i] /= length;
    }
    return 1;
}

static float determinant(float (*m)[3]) {
    return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
           m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
}

static float between(const float *ends, float part) {
    return ends[0] + (ends[1] - ends[0]) * part;
}

static int look(const float *to, float side_sign, float (*m)[3]) {
    float side[3] = {to[2], 0.0f, -to[0]};
    float up[3];
    int i;

    if (!make_unit(side)) {
        return 0;
    }
    up[0] = to[1] * side[2] - to[2] * side[1];
    up[1] = to[2] * side[0] - to[0] * side[2];
    up[2] = to[0] * side[1] - to[1] * side[0];
    for (i = 0; i < 3; i++) {
        m[i][0] = side[i] * side_sign;
        m[i][1] = up[i];
        m[i][2] = to[i];
    }
    return 1;
}

int rs64_film_camera_place(const struct Rs64FilmCamera *c, int step, const float *target, float *eye, float (*m)[3]) {
    float part = step >= c->frames ? 1.0f : (float)step / (float)c->frames;
    float turn = between(c->turn, part) * TO_RADIANS;
    float tilt = between(c->tilt, part) * TO_RADIANS;
    float nose[3] = {target[2], 0.0f, target[8]};
    float to[3];
    int i;

    if (!make_unit(nose)) {
        return 0;
    }
    if (!c->fixed || step == 0) {
        eye[0] = target[9] + c->distance * cosf(tilt) * (cosf(turn) * nose[0] + sinf(turn) * nose[2]);
        eye[1] = target[10] + c->distance * sinf(tilt) + c->lift;
        eye[2] = target[11] + c->distance * cosf(tilt) * (cosf(turn) * nose[2] - sinf(turn) * nose[0]);
    }
    for (i = 0; i < 3; i++) {
        to[i] = target[9 + i] - eye[i];
    }
    if (!c->fixed) {
        to[1] += c->lift;
    }
    if (!make_unit(to) || !look(to, determinant(m) < 0.0f ? -1.0f : 1.0f, m)) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        m[3][i] = eye[i];
    }
    return 1;
}

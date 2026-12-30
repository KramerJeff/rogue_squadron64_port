#include <math.h>
#include <string.h>

#include "film_camera.h"

#define TO_RADIANS 0.0174532925f
#define SHORTEST 0.001f
#define TURN_FROM 0.3f
#define TURN_FOR 0.4f
#define DRIFT 0.6f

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

static float dot(const float *a, const float *b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void axis(const float *target, int which, float *out) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = target[i * 3 + which];
    }
}

static int look(const float *to, const float *top, float roll, float side_sign, float (*m)[3]) {
    float side[3] = {top[1] * to[2] - top[2] * to[1], top[2] * to[0] - top[0] * to[2], top[0] * to[1] - top[1] * to[0]};
    float up[3];
    int i;

    if (!make_unit(side)) {
        return 0;
    }
    up[0] = to[1] * side[2] - to[2] * side[1];
    up[1] = to[2] * side[0] - to[0] * side[2];
    up[2] = to[0] * side[1] - to[1] * side[0];
    for (i = 0; i < 3; i++) {
        m[i][0] = (side[i] * cosf(roll) + up[i] * sinf(roll)) * side_sign;
        m[i][1] = up[i] * cosf(roll) - side[i] * sinf(roll);
        m[i][2] = to[i];
    }
    return 1;
}

static int aim(float *to, float across, float above, const float *top, float side_sign) {
    float m[4][3];
    int i;

    if (!make_unit(to) || !look(to, top, 0.0f, side_sign, m)) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        to[i] -= across * m[i][0] + above * m[i][1];
    }
    return make_unit(to);
}

static float turned(float part) {
    float t = (part - TURN_FROM) / TURN_FOR;

    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

static void follow_nose(const struct Rs64FilmCamera *c, const float *now, struct Rs64FilmView *view) {
    int i;

    for (i = 0; i < 3; i++) {
        view->nose[i] = view->begun ? view->nose[i] + (now[i] - view->nose[i]) / (1.0f + c->lag) : now[i];
    }
}

static void place_eye(const struct Rs64FilmCamera *c, float part, const float *target, struct Rs64FilmView *view) {
    float turn = between(c->turn, part) * TO_RADIANS;
    float tilt = between(c->tilt, part) * TO_RADIANS;
    float distance = between(c->distance, part);
    float along = distance * cosf(tilt) * cosf(turn);
    float beside = distance * cosf(tilt) * sinf(turn);
    float over = distance * sinf(tilt) + c->lift;
    float past = c->kind == RS64_FILM_FIXED || c->kind == RS64_FILM_STILL ? c->ahead : 0.0f;
    const float *nose = view->nose;
    float side[3] = {nose[2], 0.0f, -nose[0]};
    float up[3] = {0.0f, 1.0f, 0.0f};
    float front[3];
    int i;

    memcpy(front, nose, sizeof(front));
    if (c->kind == RS64_FILM_RIDE) {
        axis(target, 0, side);
        axis(target, 1, up);
        axis(target, 2, front);
    }
    for (i = 0; i < 3; i++) {
        view->eye[i] = target[9 + i] + front[i] * (along + past) + side[i] * beside + up[i] * over;
    }
}

int rs64_film_camera_place(const struct Rs64FilmCamera *c, int step, const float *target, const float *first,
                           struct Rs64FilmView *view, float (*m)[3]) {
    float part = step >= c->frames ? 1.0f : (float)step / (float)c->frames;
    float side_sign = determinant(m) < 0.0f ? -1.0f : 1.0f;
    float now[3] = {target[2], 0.0f, target[8]};
    float top[3] = {0.0f, 1.0f, 0.0f};
    float front[3];
    float roll = between(c->roll, part) * TO_RADIANS;
    float past = c->kind == RS64_FILM_FIXED ? 0.0f : c->ahead;
    float lift = c->kind == RS64_FILM_ORBIT ? c->lift : 0.0f;
    int i;

    if (!make_unit(now)) {
        return 0;
    }
    follow_nose(c, now, view);
    if (!make_unit(view->nose)) {
        return 0;
    }
    axis(target, 2, front);
    if (c->kind == RS64_FILM_RIDE) {
        axis(target, 1, top);
    }
    if (!view->begun || c->kind == RS64_FILM_ORBIT || c->kind == RS64_FILM_RIDE) {
        place_eye(c, part, target, view);
    }
    if (!view->begun || c->kind != RS64_FILM_STILL) {
        float part_first = first != NULL ? 1.0f - turned(part) : 0.0f;
        const float *way = c->kind == RS64_FILM_RIDE ? front : view->nose;

        for (i = 0; i < 3; i++) {
            float at = target[9 + i] + way[i] * past;

            at += c->lag > 0.0f ? (view->nose[i] - now[i]) * between(c->distance, part) * DRIFT : 0.0f;
            at = first != NULL ? at + (first[9 + i] - at) * part_first : at;
            view->to[i] = at - view->eye[i];
        }
        view->to[1] += lift;
        if (!aim(view->to, between(c->across, part), between(c->above, part), top, side_sign)) {
            return 0;
        }
    }
    view->begun = 1;
    roll += c->bank * atan2f(target[3], target[4]) * dot(view->to, front) * side_sign;
    if (!look(view->to, top, roll, side_sign, m)) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        m[3][i] = view->eye[i];
    }
    return 1;
}

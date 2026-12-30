#ifndef RS64_FILM_CAMERA_H
#define RS64_FILM_CAMERA_H

#define RS64_FILM_NAME 32

enum { RS64_FILM_ORBIT, RS64_FILM_FIXED, RS64_FILM_STILL, RS64_FILM_RIDE };

struct Rs64FilmCamera {
    char target[RS64_FILM_NAME];
    char first[RS64_FILM_NAME];
    int kind;
    int frames;
    float distance[2];
    float turn[2];
    float tilt[2];
    float lift;
    float roll[2];
    float across[2];
    float above[2];
    float bank;
    float lag;
    float ahead;
};

struct Rs64FilmView {
    int begun;
    float eye[3];
    float to[3];
    float nose[3];
};

int rs64_film_camera_place(const struct Rs64FilmCamera *c, int step, const float *target, const float *first,
                           struct Rs64FilmView *view, float (*m)[3]);

#endif

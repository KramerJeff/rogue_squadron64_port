#ifndef RS64_FILM_CAMERA_H
#define RS64_FILM_CAMERA_H

#define RS64_FILM_NAME 32

struct Rs64FilmCamera {
    char target[RS64_FILM_NAME];
    int fixed;
    int frames;
    float distance;
    float turn[2];
    float tilt[2];
    float lift;
};

int rs64_film_camera_place(const struct Rs64FilmCamera *c, int step, const float *target, float *eye, float (*m)[3]);

#endif

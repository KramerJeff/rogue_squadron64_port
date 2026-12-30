#ifndef RS64_FILM_SPEC_H
#define RS64_FILM_SPEC_H

#include <stddef.h>

#include "film_camera.h"

#define RS64_FILM_COMMAND 2048
#define RS64_FILM_PATH 512
#define RS64_FILM_SWITCHES 8

enum { RS64_FILM_NO_START, RS64_FILM_MISSION, RS64_FILM_MILESTONE };

struct Rs64FilmSpec {
    char video[RS64_FILM_COMMAND];
    char bottom[RS64_FILM_COMMAND];
    char log[RS64_FILM_PATH];
    char milestone[RS64_FILM_NAME];
    int start;
    int from;
    double after;
    int frames;
    int fast;
    int slow;
    int each;
    int quiet;
    int moves;
    int names;
    int switches[RS64_FILM_SWITCHES];
    int switch_count;
    struct Rs64FilmCamera camera;
};

int rs64_film_parse(struct Rs64FilmSpec *spec, const char *text, char *err, size_t errlen);
int rs64_film_command(char *out, size_t size, const char *command, int width, int height);

#endif

#ifndef RS64_FILM_SCENE_H
#define RS64_FILM_SCENE_H

#include "film_camera.h"

int rs64_film_frame(void);
void rs64_film_scene_install(const struct Rs64FilmCamera *camera, int from, int names);

#endif

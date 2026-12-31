#ifndef RS64_GRADE_H
#define RS64_GRADE_H

#include <PR/ultratypes.h>

typedef struct {
    float contrast, saturation, gamma, sky;
    float shadow[3], light[3];
    float night;
} Rs64Grade;

const Rs64Grade *rs64_grade_for(u8 scene_look);
const Rs64Grade *rs64_grade_film(void);
int rs64_gles_grade(const Rs64Grade *g, unsigned int fbo, int width, int height);
void rs64_gles_grade_forget(void);

#endif

#ifndef RS64_DRAW_SURVEY_H
#define RS64_DRAW_SURVEY_H

#include <stdio.h>

#include "../gfx/gfx.h"

enum {
    RS64_DRAW_WORLD,
    RS64_DRAW_WORLD_FLAT,
    RS64_DRAW_CUTOUT,
    RS64_DRAW_POINT,
    RS64_DRAW_PACK,
    RS64_DRAW_SKY,
    RS64_DRAW_GROUND,
    RS64_DRAW_NO_DEPTH,
    RS64_DRAW_FLAT,
    RS64_DRAW_PICTURE,
    RS64_DRAW_RECT,
    RS64_DRAW_PLAIN,
    RS64_DRAW_OVERLAY,
    RS64_DRAW_BOTTOM,
    RS64_DRAW_CLASSES
};

enum { RS64_SHAPE_TRIANGLES, RS64_SHAPE_TERRAIN, RS64_SHAPE_SPRITE, RS64_SHAPE_RECT, RS64_SHAPES };

#define RS64_SURVEY_TEXTURES 16384

typedef struct {
    u32 draws, triangles, textures, additive, sharp;
} Rs64SurveyCount;

typedef struct {
    u64 key;
    u16 width, height;
    u8 cls, shape, unit;
    u8 clamp_s, clamp_t, mirror_s, mirror_t;
    u8 mips;
    u32 draws, triangles, frames, last_frame, additive;
    u32 first, last;
} Rs64SurveyTexture;

typedef struct {
    u32 frame;
    u32 pass;
    u32 last[3];
    u32 lost;
    u32 texture_count;
    Rs64SurveyCount now[RS64_DRAW_CLASSES];
    Rs64SurveyCount total[RS64_DRAW_CLASSES];
    Rs64SurveyTexture textures[RS64_SURVEY_TEXTURES];
} Rs64DrawSurvey;

const char *rs64_draw_class_name(int cls);
int rs64_draw_class(const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit, int pass, int world_seen);
int rs64_draw_shape(const Rs64GfxDraw *d);
void rs64_survey_frame(Rs64DrawSurvey *s, const Rs64GfxFrame *f, int pass);
void rs64_survey_line(const Rs64DrawSurvey *s, char *out, size_t size);
void rs64_survey_report(const Rs64DrawSurvey *s, FILE *out);
void rs64_survey_paint(Rs64GfxFrame *f, int pass);

#endif

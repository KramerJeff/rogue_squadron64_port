#include <string.h>

#include "gles.h"
#include "sky.h"
#include "land.h"
#include "sun.h"
#include "../gfx/static_model.h"
#include "../gfx/solid_picture.h"

#define FOG_SHADE (((u32)G_BL_CLR_FOG << 30) | ((u32)G_BL_A_SHADE << 26))
#define FOG_FOG (((u32)G_BL_CLR_FOG << 30) | ((u32)G_BL_A_FOG << 26))

#define GROUND (1 << RS64_SUNLIT_GROUND)
#define OBJECT (1 << RS64_SUNLIT_OBJECT)

static const struct {
    u32 combine_hi, combine_lo;
    u32 cycle;
    u32 othermode_l;
    int textures;
    int sunlit;
} known[] = {
    {0x00127e24, 0xffffffff, G_CYC_1CYCLE, 0, 1, GROUND | OBJECT},
    {0x00119623, 0xff2fffff, G_CYC_1CYCLE, 0, 1, 0},
    {0x00ffffff, 0xfffe793c, G_CYC_1CYCLE, 0, 0, GROUND | OBJECT},
    {0x00121824, 0xff33ffff, G_CYC_1CYCLE, 0, 1, 0},
    {0x00127e24, 0xfffff9fc, G_CYC_1CYCLE, 0, 1, 0},
    {0x00127e24, 0xfffff3f9, G_CYC_1CYCLE, G_AC_THRESHOLD, 1, OBJECT},
    {0x0011fe23, 0xffffffff, G_CYC_1CYCLE, 0, 1, 0},
    {0x00119623, 0xff2fffff, G_CYC_FILL, 0, 0, 0},
    {0x00127fff, 0xfffffe3f, G_CYC_2CYCLE, FOG_SHADE, 2, GROUND | OBJECT},
    {0x001217ff, 0xfffffe38, G_CYC_2CYCLE, FOG_SHADE, 2, 0},
    {0x001227ff, 0xfffffe38, G_CYC_2CYCLE, FOG_SHADE, 2, 0},
    {0x00127fff, 0xfffff238, G_CYC_2CYCLE, FOG_SHADE | G_AC_THRESHOLD, 2, OBJECT},
    {0x00ffffff, 0xfffe793c, G_CYC_2CYCLE, FOG_SHADE, 0, GROUND | OBJECT},
    {0x00ffffff, 0xfffe7638, G_CYC_2CYCLE, FOG_SHADE, 0, 0},
    {0x001197ff, 0xfffffe38, G_CYC_2CYCLE, FOG_FOG, 2, 0},
    {0x0011a7ff, 0xfffffe38, G_CYC_2CYCLE, FOG_FOG, 2, 0},
};

static int warm_model(Rs64GfxDraw *d, int sun) {
    int smooth = rs64_gles_msaa_on() && (d->othermode_l & 3) == G_AC_THRESHOLD;

    d->model = 1;
    rs64_gles_program(d, 0, smooth, RS64_SUNLIT_NONE);
    if (sun) {
        rs64_gles_program(d, 0, smooth, RS64_SUNLIT_OBJECT);
    }
    d->model = 0;
    return sun ? 2 : 1;
}

int rs64_gles_warm_shaders(int sun) {
    int count = (int)(sizeof(known) / sizeof(known[0]));
    int models = rs64_models_on();
    int warmed = 0;
    Rs64GfxDraw d;
    int kind;
    int i;

    memset(&d, 0, sizeof(d));
    for (i = 0; i < count; i++) {
        int kinds = 1 << RS64_SUNLIT_NONE | (sun ? known[i].sunlit : 0);

        d.combine_hi = known[i].combine_hi;
        d.combine_lo = known[i].combine_lo;
        d.othermode_h = known[i].cycle;
        d.othermode_l = known[i].othermode_l;
        d.texture_count = known[i].textures;
        for (kind = RS64_SUNLIT_NONE; kind <= RS64_SUNLIT_OBJECT; kind++) {
            if (kinds & 1 << kind) {
                rs64_gles_program(&d, 0, rs64_gles_msaa_on() && (d.othermode_l & 3) == G_AC_THRESHOLD, kind);
                warmed++;
            }
        }
        if (models && (known[i].sunlit & OBJECT)) {
            warmed += warm_model(&d, sun);
        }
    }
    if (sun && models) {
        warmed += rs64_gles_sun_warm_models();
    }
    return warmed;
}

int rs64_gles_warm_sky(void) {
    Rs64GfxDraw d;
    int warmed = rs64_gles_sky_warm();

    memset(&d, 0, sizeof(d));
    rs64_gles_program(&d, 0, 0, RS64_SUNLIT_SKY);
    return warmed + 1;
}

int rs64_gles_warm_land(int sun) {
    int count = (int)(sizeof(known) / sizeof(known[0]));
    int warmed = 0;
    Rs64GfxDraw d;
    int i;

    memset(&d, 0, sizeof(d));
    for (i = 0; i < count; i++) {
        if (!(known[i].sunlit & GROUND)) {
            continue;
        }
        d.combine_hi = known[i].combine_hi;
        d.combine_lo = known[i].combine_lo;
        d.othermode_h = known[i].cycle;
        d.othermode_l = known[i].othermode_l;
        d.texture_count = known[i].textures;
        rs64_gles_program(&d, 0, 0, RS64_LAND_DRY * RS64_SUNLIT_KINDS);
        warmed++;
        if (sun) {
            rs64_gles_program(&d, 0, 0, RS64_LAND_DRY * RS64_SUNLIT_KINDS + RS64_SUNLIT_GROUND);
            warmed++;
        }
    }
    return warmed;
}

int rs64_gles_warm_buildings(int sun) {
    static const u32 modes[2][2] = {{G_CYC_1CYCLE, 0}, {G_CYC_2CYCLE, FOG_SHADE}};
    int warmed = 0;
    int i;

    for (i = 0; i < 2; i++) {
        Rs64GfxDraw d;

        memset(&d, 0, sizeof(d));
        d.othermode_h = modes[i][0];
        d.othermode_l = modes[i][1];
        rs64_gfx_solid_picture(&d);
        warmed += warm_model(&d, sun);
    }
    return sun ? warmed + rs64_gles_sun_warm_models() : warmed;
}

void rs64_gles_warm_dome(void) {
    static const u32 cycles[2] = {G_CYC_1CYCLE, G_CYC_2CYCLE};
    int i;

    for (i = 0; i < 2; i++) {
        Rs64GfxDraw d;

        memset(&d, 0, sizeof(d));
        d.othermode_h = cycles[i];
        d.dome = 1;
        rs64_gles_program(&d, 0, 0, RS64_SUNLIT_NONE);
    }
}

int rs64_gles_warm_lamps(int sun) {
    static const u32 modes[2][2] = {{G_CYC_1CYCLE, 0}, {G_CYC_2CYCLE, FOG_SHADE}};
    int count = (int)(sizeof(known) / sizeof(known[0]));
    int kind = RS64_LAMPLIT + (sun ? RS64_SUNLIT_OBJECT : RS64_SUNLIT_NONE);
    int warmed = 0;
    Rs64GfxDraw d;
    int i;

    memset(&d, 0, sizeof(d));
    for (i = 0; i < count; i++) {
        if (known[i].sunlit & OBJECT) {
            d.combine_hi = known[i].combine_hi;
            d.combine_lo = known[i].combine_lo;
            d.othermode_h = known[i].cycle;
            d.othermode_l = known[i].othermode_l;
            d.texture_count = known[i].textures;
            rs64_gles_program(&d, 0, rs64_gles_msaa_on() && (d.othermode_l & 3) == G_AC_THRESHOLD, kind);
            warmed++;
        }
    }
    for (i = 0; i < 2; i++) {
        memset(&d, 0, sizeof(d));
        d.othermode_h = modes[i][0];
        d.othermode_l = modes[i][1];
        rs64_gfx_solid_picture(&d);
        d.model = 1;
        rs64_gles_program(&d, 0, 0, kind);
        warmed++;
    }
    return warmed;
}

#ifndef RS64_SOLID_PICTURE_H
#define RS64_SOLID_PICTURE_H

#include "gfx.h"

static inline void rs64_gfx_solid_picture(Rs64GfxDraw *d) {
    static const Gfx one_cycle = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_MODULATERGB);
    static const Gfx two_cycle = gsDPSetCombineMode(G_CC_MODULATERGB, G_CC_PASS2);
    const Gfx *combine = (d->othermode_h & (3u << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE ? &two_cycle : &one_cycle;

    d->combine_hi = combine->words.w0 & 0xFFFFFF;
    d->combine_lo = combine->words.w1;
    d->texture_count = 1;
    d->texture[0] = d->texture[1] = -1;
    d->light = 0;
    d->geometry_mode &= ~G_CULL_BACK;
    d->othermode_l &= ~(FORCE_BL | CVG_X_ALPHA | ALPHA_CVG_SEL | ZMODE_DEC | (3u << G_MDSFT_ALPHACOMPARE));
    d->othermode_l |= Z_CMP | Z_UPD;
}

#endif

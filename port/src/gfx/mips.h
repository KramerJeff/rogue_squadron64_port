#ifndef RS64_MIPS_H
#define RS64_MIPS_H

#include "gfx.h"

enum { RS64_MIPS_NONE, RS64_MIPS_WORLD, RS64_MIPS_GROUND, RS64_MIPS_BLENDED = 4, RS64_MIPS_KINDS = 7 };
enum { RS64_GROUND_LAST_MIP = 2 };

int rs64_gfx_mips_for(const Rs64GfxFrame *f, const Rs64GfxDraw *d, int unit);
u32 rs64_gfx_mip_levels(u32 width, u32 height, int mips);
u32 rs64_gfx_mip_texels(u32 width, u32 height, u32 levels);
void rs64_gfx_build_mips(const u32 *rgba, u32 width, u32 height, u32 levels, int keep_s, int keep_t, int by_alpha, u32 *out);

#endif

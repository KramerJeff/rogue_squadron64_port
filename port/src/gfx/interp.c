#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <PR/mbi.h>

#include "gfx.h"
#include "static_model.h"
#include "../sun.h"
#include "../water.h"
#include "../widescreen.h"

#define MAX_COMMANDS 1000000
#define MAX_DEPTH 32
#define OP_LINK 0x07
#define OP_CHUNK_END 0xB5
#define CHUNK_HEADER_SLOT 1
#define OP(x) ((u32)(u8)(x))
#define MW_FOG_MULTIPLIER 0x08
#define MW_FOG_OFFSET 0x0A

typedef struct {
    const Gfx *start;
    const Gfx *pc;
    const u8 *end;
} ListPos;

static Rs64GfxState state;
static u32 op_counts[256];
static u32 wide_words;
static u8 op_unknown[256];
static const ListPos *current;

u32 (*rs64_gfx_list_hook)(u32 list);

const Rs64GfxState *rs64_gfx_debug_state(void) {
    return &state;
}

static void report(Rs64GfxFrame *f, const char *what, u32 op, const ListPos *pos, u32 addr) {
    if (f->errors++ == 0) {
        fprintf(stderr, "gfx: %s: opcode 0x%02x at list offset 0x%x, address 0x%08x\n", what, (unsigned)op,
                pos != NULL && pos->pc != NULL ? (unsigned)((pos->pc - pos->start) * sizeof(Gfx)) : 0u,
                (unsigned)addr);
    }
}

void rs64_gfx_error(Rs64GfxFrame *f, const char *what, u32 op, u32 addr) {
    report(f, what, op, current, addr);
}

int rs64_gfx_inline_fits(Rs64GfxFrame *f, const Gfx *cmd, u32 slots, u32 op) {
    const u8 *end = current != NULL && current->pc == cmd ? current->end : rs64_gfx_region_end(cmd);

    if (end == NULL || (uintptr_t)(cmd + slots) > (uintptr_t)end) {
        rs64_gfx_error(f, "command data runs past the end of memory", op, (u32)(uintptr_t)cmd);
        return 0;
    }
    return 1;
}

static void enter(ListPos *pos, const Gfx *start) {
    pos->start = start;
    pos->pc = start + 1;
    pos->end = rs64_gfx_region_end(start);
}

static u32 bits(u32 w, int shift, int width) {
    return (w >> shift) & ((1u << width) - 1);
}

static void set_othermode(u32 *mode, u32 w0, u32 w1) {
    u32 shift = bits(w0, 8, 8);
    u32 len = bits(w0, 0, 8);
    u32 mask = (len >= 32 ? 0xFFFFFFFFu : ((1u << len) - 1)) << shift;
    *mode = (*mode & ~mask) | (w1 & mask);
}

static void moveword(u32 w0, u32 w1) {
    u32 index = bits(w0, 0, 8);
    u32 offset = bits(w0, 8, 16);
    if (index == G_MW_SEGMENT) {
        rs64_gfx_segment_set((int)(offset / 4), w1);
    } else if (index == MW_FOG_MULTIPLIER) {
        state.fog_multiplier = (s32)w1;
    } else if (index == MW_FOG_OFFSET) {
        state.fog_offset = (s32)w1;
    }
}

static void widescreen_mark(Rs64GfxDraw *d, u32 w0, u32 w1) {
    if (w0 == RS64_WIDE_MARK_AREA) {
        d->wide = (w1 & RS64_AREA_WIDE) != 0;
        d->area = (u8)w1;
    } else if (w0 == RS64_WIDE_MARK_SHIFT) {
        d->x_shift = (float)(s32)w1 / 4.0f;
    } else if (w0 == RS64_WIDE_MARK_STRETCH) {
        d->stretch = w1 != 0;
    } else if (w0 == RS64_FAR_SKY_MARK) {
        d->far_sky = w1 != 0;
    }
}

static void shade_colour(float out[3], u32 rgba) {
    int i;

    for (i = 0; i < 3; i++) {
        out[i] = (float)bits(rgba, 24 - 8 * i, 8) / 255.0f;
    }
}

static void run_state(Rs64GfxFrame *f, u32 op, u32 w0, u32 w1) {
    Rs64GfxDraw *d = &state.draw;

    state.draw_clean = 0;
    switch (op) {
        case OP(G_SPNOOP):
            wide_words += (w0 >> 8) == (RS64_WIDE_MARK_AREA >> 8);
            widescreen_mark(d, w0, w1);
            if (w0 == RS64_WATER_MARK) {
                state.water = w1;
            }
            if (w0 == RS64_SKY_MARK) {
                f->sky = 1;
                memcpy(&f->sky_time, &w1, sizeof(w1));
            }
            if (w0 == RS64_CAST_MARK) {
                state.casting = w1 != 0;
            }
            if ((w0 & ~(RS64_SUN_WORDS - 1u)) == RS64_SUN_MARK) {
                rs64_gfx_sun_word(f, &state, w0 & (RS64_SUN_WORDS - 1), w1);
            }
            if (w0 == RS64_SHADE_MARK || w0 == RS64_SHADE_MARK + 1) {
                shade_colour(w0 == RS64_SHADE_MARK ? f->sun.shadow : f->sun.beam, w1);
            }
            if ((w0 & ~0x7Fu) == RS64_MODEL_LIGHT_MARK) {
                rs64_gfx_model_light_word(&state, w0 & 0x7F, w1);
            }
            if (w0 == RS64_MODEL_MARK) {
                state.covered = w1 != 0 && state.whole.model == 0 && rs64_gfx_model(f, &state, w1);
                state.lighting.lit = 0;
            }
            if ((w0 & ~7u) == RS64_WHOLE_MARK) {
                rs64_gfx_whole_word(&state, w0, w1);
            }
            if ((w0 & ~0xFu) == RS64_SHIP_LIGHT_MARK) {
                rs64_gfx_ship_light_word(&state, w0 & 0xF, w1);
            }
            if (w0 == RS64_SCENE_END_MARK) {
                f->scene_end = f->draw_count;
                f->scene_look = (u8)w1;
            }
            f->area |= d->area;
            break;
        case OP(G_RDPLOADSYNC):
        case OP(G_RDPPIPESYNC):
        case OP(G_RDPTILESYNC):
        case OP(G_RDPFULLSYNC):
            break;
        case OP(G_MOVEWORD):
            moveword(w0, w1);
            break;
        case OP(G_SETGEOMETRYMODE):
            d->geometry_mode |= w1;
            break;
        case OP(G_CLEARGEOMETRYMODE):
            d->geometry_mode &= ~w1;
            break;
        case OP(G_SETOTHERMODE_H):
            set_othermode(&d->othermode_h, w0, w1);
            break;
        case OP(G_SETOTHERMODE_L):
            set_othermode(&d->othermode_l, w0, w1);
            break;
        case OP(G_TEXTURE):
            state.texture_level = bits(w0, 11, 3);
            state.texture_tile = bits(w0, 8, 3);
            state.texture_on = bits(w0, 0, 8) != 0;
            state.texture_scale_s = bits(w1, 16, 16);
            state.texture_scale_t = bits(w1, 0, 16);
            d->texture_scale_s = state.texture_scale_s;
            d->texture_scale_t = state.texture_scale_t;
            break;
        case OP(G_SETCOMBINE):
            d->combine_hi = bits(w0, 0, 24);
            d->combine_lo = w1;
            break;
        case OP(G_SETPRIMCOLOR):
            d->prim_lod_min = bits(w0, 8, 8);
            d->prim_lod_frac = bits(w0, 0, 8);
            d->prim_color = w1;
            break;
        case OP(G_SETENVCOLOR):
            d->env_color = w1;
            break;
        case OP(G_SETFOGCOLOR):
            d->fog_color = w1;
            break;
        case OP(G_SETBLENDCOLOR):
            d->blend_color = w1;
            break;
        case OP(G_SETFILLCOLOR):
            d->fill_color = w1;
            break;
        case OP(G_SETPRIMDEPTH):
            d->prim_z = bits(w1, 16, 16);
            d->prim_dz = bits(w1, 0, 16);
            break;
        case OP(G_SETSCISSOR):
            d->scissor[0] = bits(w0, 12, 12);
            d->scissor[1] = bits(w0, 0, 12);
            d->scissor_mode = bits(w1, 24, 2);
            d->scissor[2] = bits(w1, 12, 12);
            d->scissor[3] = bits(w1, 0, 12);
            f->height = d->scissor[3] / 4;
            break;
        case OP(G_SETCIMG):
            state.cimg_fmt = bits(w0, 21, 3);
            state.cimg_siz = bits(w0, 19, 2);
            state.cimg_width = bits(w0, 0, 12) + 1;
            state.cimg = w1;
            f->cimg = w1;
            d->cimg = w1;
            f->width = state.cimg_width;
            break;
        case OP(G_SETZIMG):
            state.zimg = w1;
            d->zimg = w1;
            break;
        default:
            f->unknown++;
            op_unknown[op & 0xFF] = 1;
            break;
    }
}

void rs64_gfx_interpret(u32 list, Rs64GfxFrame *f) {
    ListPos stack[MAX_DEPTH];
    ListPos pos;
    int depth = 0;
    u32 count = 0;
    int used;
    const Gfx *target;

    state.draw.wide = 0;
    state.draw.area = 0;
    state.draw.x_shift = 0.0f;
    state.draw.stretch = 0;
    state.draw.far_sky = 0;
    state.water = 0;
    state.casting = 0;
    state.covered = 0;
    state.lighting.lit = 0;
    memset(&state.whole, 0, sizeof(state.whole));
    state.draw.sunlit = 0;
    state.draw_clean = 0;
    f->original_art = (u8)rs64_widescreen_original_art();
    f->wide_art = (u8)rs64_widescreen_wide_art();
    if (rs64_gfx_list_hook != NULL) {
        list = rs64_gfx_list_hook(list);
    }
    target = rs64_gfx_resolve(list);
    if (target == NULL) {
        pos.start = NULL;
        pos.pc = NULL;
        report(f, "display list outside memory", 0, &pos, list);
        return;
    }
    enter(&pos, target);
    for (;;) {
        u32 w0;
        u32 w1;
        u32 op;

        if ((uintptr_t)(pos.pc + 1) > (uintptr_t)pos.end) {
            report(f, "display list runs past the end of memory", 0, &pos, (u32)(uintptr_t)pos.pc);
            break;
        }
        w0 = pos.pc->words.w0;
        w1 = pos.pc->words.w1;
        op = w0 >> 24;

        if (++count > MAX_COMMANDS) {
            report(f, "display list too long", op, &pos, w1);
            break;
        }
        f->commands++;
        op_counts[op]++;
        if (op == OP(G_ENDDL)) {
            state.covered = 0;
            if (depth == 0) {
                break;
            }
            pos = stack[--depth];
            continue;
        }
        if (op == OP_CHUNK_END) {
            target = w0 == 0xB5000000u && w1 == 0 && pos.start->words.w0 != 0 ? rs64_gfx_resolve(pos.start->words.w0)
                                                                              : NULL;
            if (target == NULL) {
                report(f, "chunk end without a next chunk", op, &pos, pos.start->words.w0);
                if (depth == 0) {
                    break;
                }
                pos = stack[--depth];
                continue;
            }
            enter(&pos, target + CHUNK_HEADER_SLOT);
            continue;
        }
        if (op == OP(G_DL) || op == OP_LINK) {
            target = rs64_gfx_resolve(w1);
            if (target == NULL) {
                report(f, "display list outside memory", op, &pos, w1);
                pos.pc++;
                continue;
            }
            if (op == OP(G_DL) && bits(w0, 16, 8) == G_DL_PUSH) {
                if (depth == MAX_DEPTH) {
                    report(f, "display list calls nested too deep", op, &pos, w1);
                    pos.pc++;
                    continue;
                }
                stack[depth] = pos;
                stack[depth].pc++;
                depth++;
            }
            enter(&pos, target);
            continue;
        }
        current = &pos;
        used = rs64_gfx_geometry(f, &state, pos.pc);
        if (used == 0) {
            used = rs64_gfx_rect_command(f, &state, pos.pc);
        }
        current = NULL;
        if (used > 0) {
            pos.pc += used;
            continue;
        }
        if (!rs64_gfx_texture_command(f, op, w0, w1)) {
            run_state(f, op, w0, w1);
        }
        pos.pc++;
    }
}

u32 rs64_gfx_op_count(u32 op) {
    return op_counts[op & 0xFF];
}

u32 rs64_gfx_wide_words(void) {
    return wide_words;
}

int rs64_gfx_op_handled(u32 op) {
    return op_counts[op & 0xFF] != 0 && !op_unknown[op & 0xFF];
}

#ifndef RS64_GFX_H
#define RS64_GFX_H

#include <stddef.h>
#include <stdint.h>
#include <PR/ultratypes.h>
#include <PR/sptask.h>
#include <PR/mbi.h>
#include <PR/os_vi.h>

#include "static_model.h"
#include "dome.h"
#include "../lamps.h"
#include "../level_light.h"

typedef struct {
    float x, y, z, w;
    float s, t;
    u8 r, g, b, a;
} Rs64GfxVertex;

typedef struct {
    u8 fmt, siz;
    u16 line, tmem;
    u8 palette;
    u8 cms, cmt;
    u8 masks, maskt;
    u8 shifts, shiftt;
    u16 uls, ult, lrs, lrt;
} Rs64GfxTile;

#define RS64_CROSSHAIR_STRENGTH 206

typedef struct {
    u16 width, height;
    u16 n64_width, n64_height;
    u8 clamp_s, clamp_t, mirror_s, mirror_t;
    u8 nearest;
    u8 alpha_is_red;
    u8 strength;
    u32 *rgba;
    u8 *ktx2;
    u32 ktx2_size;
    u16 crop_x;
    char hd_key[128];
    u64 key;
} Rs64GfxTexture;

typedef struct {
    u16 x, y;
    u16 width, height;
    u8 strip;
} Rs64GfxPicturePart;

typedef struct {
    float side;
    u16 tile_width;
    u8 first, last;
} Rs64GfxPictureView;

typedef struct Rs64GfxDraw {
    u32 othermode_h, othermode_l;
    u32 combine_hi, combine_lo;
    u32 geometry_mode;
    u32 prim_color, env_color, fog_color, blend_color, fill_color;
    u8 prim_lod_min, prim_lod_frac;
    u16 prim_z, prim_dz;
    u16 scissor[4];
    u8 scissor_mode;
    float viewport_scale[4], viewport_trans[4];
    int texture_count;
    int texture[2];
    Rs64GfxTile tile[2];
    float picture_s[2], picture_t[2];
    float picture_fit_s[2], picture_fit_t[2];
    float picture_side;
    int screen_space;
    u8 st_in_texels;
    u8 terrain;
    u8 film;
    u32 texture_scale_s, texture_scale_t;
    u32 cimg, zimg;
    u8 wide;
    u8 stretch;
    u8 area;
    u8 far_sky;
    float x_shift;
    u8 light;
    u8 water, water_view;
    float water_mix;
    u8 sunlit;
    u8 bright;
    u8 wet;
    u32 model;
    u8 dome;
    u32 first_vertex, vertex_count;
} Rs64GfxDraw;

#define RS64_FAR_PRIM_Z 32688

#define RS64_BOLT_COMBINE_HI 0xFFFFFFu
#define RS64_BOLT_COMBINE_LO 0xFFFE7638u
#define RS64_FIRE_COMBINE_HI 0x1197FFu
#define RS64_FLASH_COMBINE_HI 0x11A7FFu
#define RS64_FIRE_COMBINE_LO 0xFFFFFE38u

static inline int rs64_gfx_at_far_plane(const Rs64GfxDraw *d) {
    return d->far_sky && !d->screen_space && (d->othermode_l & (G_ZS_PRIM | Z_CMP)) == G_ZS_PRIM &&
           d->prim_z >= RS64_FAR_PRIM_Z;
}

static inline int rs64_gfx_shines(const Rs64GfxDraw *d) {
    if (d->screen_space || d->light) {
        return d->light && !d->screen_space;
    }
    if (d->texture_count == 0) {
        return d->combine_hi == RS64_BOLT_COMBINE_HI && d->combine_lo == RS64_BOLT_COMBINE_LO;
    }
    return (d->combine_hi == RS64_FIRE_COMBINE_HI || d->combine_hi == RS64_FLASH_COMBINE_HI) &&
           d->combine_lo == RS64_FIRE_COMBINE_LO;
}

typedef struct {
    int valid;
    float top, height;
    float first_row, lines_per_row;
} Rs64ViPlace;

typedef struct {
    float offset, scale;
    float top, bottom;
} Rs64ViOutput;

#define RS64_GFX_WATER_VIEWS 4
#define RS64_GFX_DOMES 8

enum { RS64_DOME_FRONT, RS64_DOME_BACK = 128, RS64_DOME_HALO = 255 };

typedef struct {
    float inverse[16];
    float eye[3];
    Rs64Dome dome;
} Rs64GfxDomeView;

typedef struct {
    float inverse[16];
    float eye[3];
    float tall;
    float origin_x, origin_z, time;
    int shine, level;
} Rs64GfxWaterView;

typedef struct {
    u8 on;
    float world[16];
    float eye[3], ahead[3], towards[3];
    float shadow[3], beam[3];
} Rs64GfxSun;

typedef struct {
    u32 model;
    u32 first_index, index_count;
    float modelview[16], projection[16];
    s32 fog_multiplier, fog_offset;
    u8 fogged;
    u8 picture;
    u8 outward;
    Rs64ModelLighting lighting;
} Rs64GfxModelView;

typedef struct Rs64GfxFrame {
    Rs64GfxVertex *vertices;
    u32 vertex_count, vertex_cap;
    Rs64GfxDraw *draws;
    u32 draw_count, draw_cap;
    Rs64GfxTexture *textures;
    u32 texture_count, texture_cap;
    u32 cimg;
    u32 width, height;
    u32 commands;
    u32 unknown;
    u32 errors;
    u32 lit_reported;
    u32 hd_new;
    u8 hd_all;
    u8 hd_begun;
    u8 original_art;
    u8 wide_art;
    u8 boot_logos;
    u8 area;
    u8 scene_look;
    u32 scene_end;
    Rs64GfxWaterView water_views[RS64_GFX_WATER_VIEWS];
    u32 water_view_count;
    Rs64GfxDomeView domes[RS64_GFX_DOMES];
    u32 dome_count;
    Rs64GfxSun sun;
    Rs64Lamp lamps[RS64_LAMPS];
    u32 lamp_count;
    u8 sky;
    float sky_time;
    Rs64GfxDraw *casts;
    u32 cast_count, cast_cap;
    Rs64GfxVertex *cast_vertices;
    u32 cast_vertex_count, cast_vertex_cap;
    Rs64GfxModelView *models;
    u32 model_count, model_cap;
    Rs64ViPlace vi;
    const void *open_state;
    u8 open_terrain;
} Rs64GfxFrame;

typedef struct {
    u32 model, tint;
    Rs64LevelLight light;
    u8 hide, drawn, rubble, pose;
} Rs64GfxWhole;

typedef struct {
    Rs64GfxDraw draw;
    u32 texture_scale_s, texture_scale_t;
    u8 texture_level, texture_tile, texture_on;
    u32 cimg;
    u16 cimg_width;
    u8 cimg_fmt, cimg_siz;
    u32 zimg;
    s32 fog_multiplier, fog_offset;
    u32 water;
    u8 casting;
    u32 sun_words[16];
    u8 covered;
    Rs64GfxWhole whole;
    Rs64ModelLighting lighting;
    u8 draw_clean;
} Rs64GfxState;

void rs64_gfx_run_task(OSTask *task);
extern u32 (*rs64_gfx_list_hook)(u32 list);
extern void (*rs64_gfx_level_tile_hook)(void);
void rs64_gfx_task_begin(void);
void rs64_gfx_frame_reset(Rs64GfxFrame *f);
Rs64GfxVertex *rs64_gfx_frame_add_vertices(Rs64GfxFrame *f, u32 count);
Rs64GfxDraw *rs64_gfx_frame_add_draw(Rs64GfxFrame *f);
Rs64GfxModelView *rs64_gfx_frame_add_model(Rs64GfxFrame *f);
Rs64GfxVertex *rs64_gfx_frame_add_cast(Rs64GfxFrame *f, const Rs64GfxDraw *proto);
Rs64GfxDraw *rs64_gfx_frame_add_model_cast(Rs64GfxFrame *f, const Rs64GfxDraw *proto);
void rs64_gfx_sun_word(Rs64GfxFrame *f, Rs64GfxState *s, u32 at, u32 word);
void rs64_gfx_model_light_word(Rs64GfxState *s, u32 at, u32 word);
int rs64_gfx_model(Rs64GfxFrame *f, Rs64GfxState *s, u32 mark);
void rs64_gfx_whole_word(Rs64GfxState *s, u32 w0, u32 w1);
void rs64_gfx_light_word(Rs64GfxFrame *f, Rs64GfxState *s, u32 at, u32 word);
void rs64_gfx_lamp_word(Rs64GfxFrame *f, u32 at, u32 word);
void rs64_gfx_error(Rs64GfxFrame *f, const char *what, u32 op, u32 addr);
int rs64_gfx_geometry(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd);
int rs64_gfx_texture_command(Rs64GfxFrame *f, u32 op, u32 w0, u32 w1);
const Rs64GfxTile *rs64_gfx_tile(int tile);
const u8 *rs64_gfx_tmem(void);
u32 rs64_gfx_tmem_byte_writes(void);
u32 rs64_gfx_tmem_tag_clears(void);
const char *rs64_gfx_tmem_tag(u16 tmem_word);
const Rs64GfxPicturePart *rs64_gfx_tmem_tag_part(u16 tmem_word, u16 *out_w);
const char *rs64_gfx_tmem_tag_info(u16 tmem_word, u16 *out_w, u16 *out_h);
int rs64_gfx_texture_addr_key(u32 rdram_addr, char *key, size_t size, Rs64GfxPicturePart *part);
void rs64_gfx_tag_texture_addr(u32 rdram_addr, const char *asset_key);
void rs64_gfx_tag_texture_addr_sized(u32 rdram_addr, const char *asset_key, u16 width, u16 height);
void rs64_gfx_on_texture_arena_free(u32 freed_addr, u32 freed_size, u32 arena_end);
void rs64_gfx_clear_texture_tags(void);
u32 rs64_gfx_texture_tag_clears(void);
void rs64_gfx_texture_tags_enable(int on);
int rs64_gfx_tmem_guard_intact(void);
u32 rs64_gfx_texture_epoch(void);
void rs64_gfx_texture_epoch_bump(void);
u32 rs64_gfx_tmem_load_gen(void);
u32 rs64_gfx_tmem_span_gen(u32 start, u32 len);
u64 rs64_gfx_tmem_span_key(u64 h, u32 start, u32 len);
typedef struct {
    u8 fmt, siz;
    u16 width, height;
    u32 line;
    const u8 *texels;
    const u8 *tlut;
    u32 tlut_type;
    u8 swap_odd_rows;
} Rs64GfxImage;

int rs64_gfx_texture_for_tile(Rs64GfxFrame *f, int tile);
void rs64_gfx_bind_unit(Rs64GfxFrame *f, Rs64GfxDraw *d, int unit, int tile);
int rs64_gfx_picture_view(const Rs64GfxFrame *f, int tile, int texture, Rs64GfxPictureView *out);
void rs64_gfx_decode_image(const Rs64GfxImage *img, u32 *out);
u32 rs64_gfx_texture_decode_count(void);
int rs64_gfx_over_water(const Rs64GfxState *s);
int rs64_gfx_bind_water(Rs64GfxFrame *f, Rs64GfxState *s);
void rs64_gfx_bind_textures(Rs64GfxFrame *f, Rs64GfxState *s);
Rs64GfxDraw *rs64_gfx_open_draw(Rs64GfxFrame *f, const Rs64GfxDraw *proto);
Rs64GfxDraw *rs64_gfx_open_state_draw(Rs64GfxFrame *f, Rs64GfxState *s, u8 terrain);
int rs64_gfx_inline_fits(Rs64GfxFrame *f, const Gfx *cmd, u32 slots, u32 op);
int rs64_gfx_slot_clip(int slot, float out[4]);
void rs64_gfx_projection_scale(float *sx, float *sy);
u8 rs64_gfx_fog_alpha(const Rs64GfxState *s, float z, float w);
int rs64_gfx_rect_command(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd);
void rs64_gfx_interpret(u32 list, Rs64GfxFrame *f);
u32 rs64_gfx_op_count(u32 op);
u32 rs64_gfx_wide_words(void);
int rs64_vi_place(const OSViMode *m, u32 fb_width, Rs64ViPlace *p);
float rs64_vi_place_zoom(const Rs64ViPlace *p, int out_w, int out_h, u32 area);
void rs64_vi_place_output(const Rs64ViPlace *p, int out_h, float zoom, Rs64ViOutput *o);
int rs64_gfx_op_handled(u32 op);
const Rs64GfxState *rs64_gfx_debug_state(void);
void rs64_gfx_segment_set(int segment, u32 base);
void rs64_gfx_segments_reset(void);
void *rs64_gfx_resolve(u32 addr);
void *rs64_gfx_resolve_range(u32 addr, u32 size);
u32 rs64_gfx_resolve_count(void);
const u8 *rs64_gfx_region_end(const void *p);
int rs64_gfx_window_aliases_arena(uintptr_t first, uintptr_t last);
int rs64_image_bounds(uintptr_t *first, uintptr_t *last);
int rs64_gfx_image_aliases_arena(void);
enum { RS64_IMAGE_OK, RS64_IMAGE_RETRY, RS64_IMAGE_CROSSES, RS64_IMAGE_ALIASES, RS64_IMAGE_EXEC_FAILED };
#define RS64_IMAGE_MAX_TRIES 8
int rs64_gfx_image_placement(uintptr_t first, uintptr_t last, int tries);
int rs64_gfx_image_reexec(char **argv, const char *exe, uintptr_t first, uintptr_t last);
int rs64_gfx_reexec_if_aliased(char **argv);
const char *rs64_gfx_image_placement_error(int verdict, int err);

#endif

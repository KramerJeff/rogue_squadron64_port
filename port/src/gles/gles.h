#ifndef RS64_GLES_H
#define RS64_GLES_H

#include <PR/ultratypes.h>

#include "../gfx/gfx.h"
#include "../perf.h"

#define RS64_GLES_DRAW_BLOCK 0

enum { RS64_PASS_TOP, RS64_PASS_TARGET, RS64_PASS_OVER };

typedef struct {
    unsigned int program;
    int tex[2];
} Rs64GlesProgram;

typedef struct Rs64GlesTarget Rs64GlesTarget;

Rs64GlesTarget *rs64_gles_target_create(int width, int height);
void rs64_gles_target_destroy(Rs64GlesTarget *t);
void rs64_gles_draw_frame_to(Rs64GlesTarget *t, const Rs64GfxFrame *f);
void rs64_gles_target_read_rgba(Rs64GlesTarget *t, u8 *out);
unsigned int rs64_gles_target_framebuffer(const Rs64GlesTarget *t);
int rs64_gles_offscreen_init(int width, int height);
int rs64_gles_target_init(int width, int height);
int rs64_gles_window_bind(void);
void rs64_gles_draw_frame(const Rs64GfxFrame *f);
void rs64_gles_draw_frame_over(const Rs64GfxFrame *f, int out_w, int out_h);
void rs64_gles_read_rgba(u8 *out);
void rs64_gles_size(int *width, int *height);
unsigned int rs64_gles_framebuffer(void);
int rs64_msaa_samples(int setting, int gl_max_samples);
int rs64_gles_msaa_set(int setting);
unsigned int rs64_gles_draw_framebuffer(void);
void rs64_gles_msaa_resize(int width, int height);
void rs64_gles_msaa_resolve(void);
void rs64_gles_msaa_forget(void);
int rs64_gles_msaa_on(void);
int rs64_gles_supersample_set(int on);
void rs64_gles_supersample_resize(void);
void rs64_gles_supersample_resolve(void);
void rs64_gles_supersample_forget(void);
void rs64_gles_draw_size(int *width, int *height);
unsigned int rs64_gles_scene_framebuffer(void);
unsigned int rs64_gles_link(const char *const *vertex, int count, const char *fragment);
extern const char rs64_gles_draw_block[];
const Rs64GlesProgram *rs64_gles_program(const Rs64GfxDraw *d, int sharp, int smooth, int light);
const Rs64GlesProgram *rs64_gles_solid_program(void);
int rs64_gles_has_holes(const Rs64GfxDraw *d, int smooth);
void rs64_gles_test_break_next_shader(void);
void rs64_gles_context_lost(void);
void rs64_gles_draw_forget(void);
void rs64_gles_shader_forget(void);
int rs64_gles_warm_shaders(int sun);
int rs64_gles_warm_sky(void);
int rs64_gles_warm_land(int sun);
int rs64_gles_warm_lamps(int sun);
int rs64_gles_warm_buildings(int sun);
void rs64_gles_warm_dome(void);
unsigned int rs64_gles_generation(void);
void rs64_gles_gpu_timer_begin(void);
void rs64_gles_gpu_timer_end(void);
float rs64_gles_decal_factor(int out_h);
void rs64_gles_span(double a, double b, double scale, double offset, int *start, int *length);
void rs64_gles_columns(float fb_w, int out_w, int out_h, int wide, float zoom, double *scale, double *offset);
void rs64_gles_set_widescreen(int on);
void rs64_gles_set_sharp_textures(int on);
void rs64_gles_set_grading(int on);
void rs64_gles_set_glow(int strength);
void rs64_gles_set_land(int on);
void rs64_gles_set_hills(int on);
int rs64_gles_sun_works(void);
extern const float *rs64_gles_bar_colour;
extern void (*rs64_gles_frame_hook)(const Rs64GfxFrame *f, int pass);
float rs64_gles_virtual_width(float fb_w, int out_w, int out_h, int wide, float zoom);

#endif

#ifndef RS64_PRESENT_H
#define RS64_PRESENT_H

#include "bottom/snapshot.h"
#include "gfx/gfx.h"
#include "gles/gles.h"
#include "present_bottom.h"
#include "present_events.h"

enum { RS64_PRESENT_HEADLESS, RS64_PRESENT_OFFSCREEN, RS64_PRESENT_WINDOW };
enum { RS64_IDLE_POLL, RS64_IDLE_TICK, RS64_IDLE_SLEEP, RS64_IDLE_SWAP };
enum { RS64_EVENT_NONE, RS64_EVENT_QUIT, RS64_EVENT_MAIN, RS64_EVENT_BOTTOM, RS64_EVENT_CLOSE_BOTTOM };

typedef int (*Rs64BottomLatest)(Rs64BottomState *out);
typedef void (*Rs64BottomBuild)(const Rs64BottomState *s, Rs64GfxFrame *f);

void rs64_present_bottom_source(Rs64BottomLatest latest, Rs64BottomBuild build);
int rs64_present_bottom_screenshot_at_exit(const char *path);
int rs64_present_write_bottom_screenshot(const char *path);
void rs64_present_bottom_surface_lost(void);
void rs64_present_bottom_surface_restored(void);

int rs64_present_start(int mode, int width, int height);
void rs64_present_set_render_size(int width, int height);
void rs64_present_pace(void (*display_frame)(long long ns));
int rs64_present_idle_kind(int paced_window, int feeds, int panel_open, int pausing);
long long rs64_present_idle_wait_ns(int kind, long long to_next_idle_ns);
void rs64_present_submit(Rs64GfxFrame *f);
void rs64_present_show(u32 colour_image);
extern void (*rs64_present_shown_hook)(Rs64GlesTarget *bottom);
void rs64_present_screenshot_at_exit(const char *path);
int rs64_present_exit_after_frames(int frames);
int rs64_present_frame_sent(void);
int rs64_present_draw_every(const char *text);
int rs64_present_write_screenshot(const char *path);
int rs64_present_run(int (*fn)(void *arg), void *arg);
u32 rs64_present_presented(void);
void rs64_present_surface_lost(void);
void rs64_present_surface_restored(void);
int rs64_present_surface_ok(void);
void rs64_present_window_event(int event);
int rs64_present_event_goes_to(unsigned int type, int event, unsigned int id, unsigned int main_id,
                               unsigned int bottom_id);
void rs64_viewport_4_3(int w, int h, int *x, int *y, int *vw, int *vh);
float rs64_widescreen_aspect(int wide, int drawable_w, int drawable_h);
void rs64_viewport_aspect(int w, int h, int wide, int *x, int *y, int *vw, int *vh);
void rs64_viewport_target(int w, int h, int wide, int tw, int th, int *x, int *y, int *vw, int *vh);
void rs64_render_size(int fixed_w, int fixed_h, int windowed, int drawable_w, int drawable_h, int *w, int *h);
void rs64_render_size_for(int setting_res, int wide, int fixed_w, int fixed_h, int windowed, int drawable_w, int drawable_h, int *w, int *h);
int rs64_render_size_parse(const char *s, int *w, int *h);

#endif

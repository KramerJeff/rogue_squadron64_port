#ifndef RS64_PRESENT_BOTTOM_H
#define RS64_PRESENT_BOTTOM_H

typedef struct {
    void (*ready)(void);
    int (*open)(void *window);
    void (*show)(unsigned int framebuffer, int width, int height);
    void (*close)(void);
} Rs64BottomSurfaceOps;

void rs64_present_bottom_surface_ops(const Rs64BottomSurfaceOps *ops);
void rs64_present_bottom_surface_window(void *window);
void rs64_present_bottom_enable(int on);
void rs64_present_bottom_blit(unsigned int framebuffer, int width, int height, int w, int h);
void rs64_viewport_fit(int w, int h, int aspect_w, int aspect_h, int *x, int *y, int *vw, int *vh);

#endif

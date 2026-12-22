#include <math.h>

#include "gles.h"

#define N64_ROWS 240.0f
#define SNAP 4096.0

float rs64_gles_decal_factor(int out_h) {
    return -(float)out_h / N64_ROWS;
}

void rs64_gles_span(double a, double b, double scale, double offset, int *start, int *length) {
    int s = (int)floor(llround((a * scale + offset) * SNAP) / SNAP);
    int e = (int)floor(llround((b * scale + offset) * SNAP) / SNAP);

    *start = s;
    *length = e > s ? e - s : 0;
}

float rs64_gles_virtual_width(float fb_w, int out_w, int out_h, int wide, float zoom) {
    if (!wide || out_h <= 0 || (long long)out_w * 3 <= (long long)out_h * 4) {
        return fb_w;
    }
    return fb_w * (float)out_w * 3.0f / ((float)out_h * 4.0f * zoom);
}

void rs64_gles_columns(float fb_w, int out_w, int out_h, int wide, float zoom, double *scale, double *offset) {
    int uniform = rs64_gles_virtual_width(fb_w, out_w, out_h, wide, 1.0f) > fb_w;

    *scale = uniform ? 4.0 * out_h * zoom / (3.0 * fb_w) : (double)out_w / fb_w;
    *offset = (out_w - fb_w * *scale) / 2.0;
}

#ifndef RS64_PNG_H
#define RS64_PNG_H

#include <stddef.h>

#include <PR/ultratypes.h>

extern const u8 rs64_png_signature[8];

u32 rs64_png_crc(const u8 *p, size_t n);
u32 rs64_png_adler(const u8 *p, size_t n);
int rs64_png_write(const char *path, const u8 *rgba, int width, int height);
int rs64_png_read(const char *path, u8 **rgba, int *width, int *height);

#endif

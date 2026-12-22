#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../byte_order.h"
#include "../png.h"

static u8 *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    long n;
    u8 *data;

    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    data = n > 0 ? malloc((size_t)n) : NULL;
    if (data != NULL && fread(data, 1, (size_t)n, f) != (size_t)n) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *size = (size_t)n;
    return data;
}

static int inflate_stored(const u8 *z, size_t zn, u8 *out, size_t out_size) {
    size_t at = 2;
    size_t done = 0;
    int last = 0;

    if (zn < 6 || (z[0] & 0x0F) != 8 || ((z[0] << 8) | z[1]) % 31 != 0 || (z[1] & 0x20)) {
        return 0;
    }
    while (!last) {
        size_t n;
        if (at + 5 > zn || (z[at] & 0x06) != 0) {
            return 0;
        }
        last = z[at] & 1;
        n = z[at + 1] | (z[at + 2] << 8);
        if ((n ^ (z[at + 3] | (z[at + 4] << 8))) != 0xFFFF) {
            return 0;
        }
        at += 5;
        if (at + n > zn || done + n > out_size) {
            return 0;
        }
        memcpy(out + done, z + at, n);
        at += n;
        done += n;
    }
    return done == out_size && at + 4 <= zn && be32(z + at) == rs64_png_adler(out, out_size);
}

int rs64_png_read(const char *path, u8 **rgba, int *width, int *height) {
    size_t size = 0;
    u8 *file = read_file(path, &size);
    u8 *z = NULL;
    size_t zn = 0;
    u8 *raw = NULL;
    u8 *pixels = NULL;
    size_t at = 8;
    u32 w = 0;
    u32 h = 0;
    int ended = 0;
    size_t row;
    size_t y;

    *rgba = NULL;
    if (file == NULL || size < 8 || memcmp(file, rs64_png_signature, 8) != 0) {
        goto fail;
    }
    while (!ended) {
        u32 n;
        const u8 *kind;
        if (at + 12 > size) {
            goto fail;
        }
        n = be32(file + at);
        kind = file + at + 4;
        if (n > size - at - 12 || rs64_png_crc(kind, n + 4) != be32(file + at + 8 + n)) {
            goto fail;
        }
        if (memcmp(kind, "IHDR", 4) == 0) {
            const u8 *d = file + at + 8;
            if (n != 13 || d[8] != 8 || d[9] != 6 || d[10] != 0 || d[11] != 0 || d[12] != 0) {
                goto fail;
            }
            w = be32(d);
            h = be32(d + 4);
            if (w == 0 || h == 0 || w > 16384 || h > 16384) {
                goto fail;
            }
        } else if (memcmp(kind, "IDAT", 4) == 0) {
            u8 *grown = realloc(z, zn + n);
            if (grown == NULL) {
                goto fail;
            }
            z = grown;
            memcpy(z + zn, file + at + 8, n);
            zn += n;
        } else if (memcmp(kind, "IEND", 4) == 0) {
            ended = 1;
        }
        at += 12 + n;
    }
    if (w == 0) {
        goto fail;
    }
    row = (size_t)w * 4 + 1;
    raw = malloc(row * h);
    pixels = malloc((size_t)w * h * 4);
    if (raw == NULL || pixels == NULL || !inflate_stored(z, zn, raw, row * h)) {
        goto fail;
    }
    for (y = 0; y < h; y++) {
        if (raw[y * row] != 0) {
            goto fail;
        }
        memcpy(pixels + y * (size_t)w * 4, raw + y * row + 1, (size_t)w * 4);
    }
    free(file);
    free(z);
    free(raw);
    *rgba = pixels;
    *width = (int)w;
    *height = (int)h;
    return 0;

fail:
    free(file);
    free(z);
    free(raw);
    free(pixels);
    return -1;
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "byte_order.h"
#include "png.h"

#define STORED_MAX 65535u

static const u8 signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

static u32 crc_table[256];

static void crc_init(void) {
    u32 n;
    if (crc_table[1] != 0) {
        return;
    }
    for (n = 0; n < 256; n++) {
        u32 c = n;
        int k;
        for (k = 0; k < 8; k++) {
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        crc_table[n] = c;
    }
}

static u32 crc(const u8 *p, size_t n) {
    u32 c = 0xFFFFFFFFu;
    size_t i;
    crc_init();
    for (i = 0; i < n; i++) {
        c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

static u32 adler(const u8 *p, size_t n) {
    u32 a = 1;
    u32 b = 0;
    size_t i;
    for (i = 0; i < n; i++) {
        a = (a + p[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

static void put32(u8 *p, u32 v) {
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

static int write_chunk(FILE *f, const char *kind, const u8 *data, size_t n) {
    u8 head[8];
    u8 tail[4];
    u8 *body = malloc(n + 4);
    int ok;

    if (body == NULL) {
        return 0;
    }
    put32(head, (u32)n);
    memcpy(head + 4, kind, 4);
    memcpy(body, kind, 4);
    if (n != 0) {
        memcpy(body + 4, data, n);
    }
    put32(tail, crc(body, n + 4));
    ok = fwrite(head, 1, 8, f) == 8 && (n == 0 || fwrite(data, 1, n, f) == n) && fwrite(tail, 1, 4, f) == 4;
    free(body);
    return ok;
}

int rs64_png_write(const char *path, const u8 *rgba, int width, int height) {
    size_t row = (size_t)width * 4 + 1;
    size_t raw_size = row * (size_t)height;
    size_t blocks = raw_size / STORED_MAX + 1;
    size_t zsize = 2 + raw_size + blocks * 5 + 4;
    u8 *raw = malloc(raw_size);
    u8 *z = malloc(zsize);
    u8 ihdr[13];
    size_t i;
    size_t at = 0;
    size_t done = 0;
    FILE *f;
    int ok;

    if (width <= 0 || height <= 0 || raw == NULL || z == NULL) {
        free(raw);
        free(z);
        return -1;
    }
    for (i = 0; i < (size_t)height; i++) {
        raw[i * row] = 0;
        memcpy(raw + i * row + 1, rgba + i * (size_t)width * 4, (size_t)width * 4);
    }
    z[at++] = 0x78;
    z[at++] = 0x01;
    do {
        size_t n = raw_size - done > STORED_MAX ? STORED_MAX : raw_size - done;
        z[at++] = done + n == raw_size ? 1 : 0;
        z[at++] = (u8)n;
        z[at++] = (u8)(n >> 8);
        z[at++] = (u8)~n;
        z[at++] = (u8)(~n >> 8);
        memcpy(z + at, raw + done, n);
        at += n;
        done += n;
    } while (done < raw_size);
    put32(z + at, adler(raw, raw_size));
    at += 4;

    put32(ihdr, (u32)width);
    put32(ihdr + 4, (u32)height);
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;

    f = fopen(path, "wb");
    ok = f != NULL && fwrite(signature, 1, 8, f) == 8 && write_chunk(f, "IHDR", ihdr, 13) &&
         write_chunk(f, "IDAT", z, at) && write_chunk(f, "IEND", NULL, 0);
    if (f != NULL && fclose(f) != 0) {
        ok = 0;
    }
    free(raw);
    free(z);
    return ok ? 0 : -1;
}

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
    return done == out_size && at + 4 <= zn && be32(z + at) == adler(out, out_size);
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
    if (file == NULL || size < 8 || memcmp(file, signature, 8) != 0) {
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
        if (n > size - at - 12 || crc(kind, n + 4) != be32(file + at + 8 + n)) {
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "png.h"

#define STORED_MAX 65535u

const u8 rs64_png_signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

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

u32 rs64_png_crc(const u8 *p, size_t n) {
    u32 c = 0xFFFFFFFFu;
    size_t i;
    crc_init();
    for (i = 0; i < n; i++) {
        c = crc_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

u32 rs64_png_adler(const u8 *p, size_t n) {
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
    put32(tail, rs64_png_crc(body, n + 4));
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
    put32(z + at, rs64_png_adler(raw, raw_size));
    at += 4;

    put32(ihdr, (u32)width);
    put32(ihdr + 4, (u32)height);
    ihdr[8] = 8;
    ihdr[9] = 6;
    ihdr[10] = ihdr[11] = ihdr[12] = 0;

    f = fopen(path, "wb");
    ok = f != NULL && fwrite(rs64_png_signature, 1, 8, f) == 8 && write_chunk(f, "IHDR", ihdr, 13) &&
         write_chunk(f, "IDAT", z, at) && write_chunk(f, "IEND", NULL, 0);
    if (f != NULL && fclose(f) != 0) {
        ok = 0;
    }
    free(raw);
    free(z);
    return ok ? 0 : -1;
}

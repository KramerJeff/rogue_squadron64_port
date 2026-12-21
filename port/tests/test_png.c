#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <PR/ultratypes.h>

#include "../src/png.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    long n;
    if (f == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n;
}

static char path[512];
static char bad[600];

TEST(round_trip) {
    static const u8 image[3 * 2 * 4] = {
        255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255,
        10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 0,
    };
    u8 *back = NULL;
    int w = 0;
    int h = 0;

    check(rs64_png_write(path, image, 3, 2) == 0, "write a 3x2 image");
    check(rs64_png_read(path, &back, &w, &h) == 0, "read it back");
    check(w == 3 && h == 2, "size is 3x2");
    check(back != NULL && memcmp(back, image, sizeof(image)) == 0, "pixels equal");
    free(back);
}

TEST(bad_crc_rejected) {
    FILE *in = fopen(path, "rb");
    long n = file_size(path);
    u8 *bytes = malloc((size_t)n);
    u8 *back = NULL;
    int w;
    int h;
    FILE *out;

    if (in == NULL || n < 64 || bytes == NULL || fread(bytes, 1, (size_t)n, in) != (size_t)n) {
        check(0, "reread the written file");
        return;
    }
    fclose(in);
    bytes[8 + 8 + 13] ^= 0xFF;
    out = fopen(bad, "wb");
    fwrite(bytes, 1, (size_t)n, out);
    fclose(out);
    check(rs64_png_read(bad, &back, &w, &h) != 0, "a file with a bad IHDR CRC is rejected");
    check(back == NULL, "no pixels returned for a bad file");
    free(bytes);
}

TEST(big_image_spans_blocks) {
    int w = 200;
    int h = 100;
    u8 *image = malloc((size_t)w * h * 4);
    u8 *back = NULL;
    int rw;
    int rh;
    int i;

    for (i = 0; i < w * h * 4; i++) {
        image[i] = (u8)(i * 7);
    }
    check(rs64_png_write(path, image, w, h) == 0, "write a 200x100 image");
    check(rs64_png_read(path, &back, &rw, &rh) == 0 && rw == w && rh == h, "read the 200x100 image");
    check(back != NULL && memcmp(back, image, (size_t)w * h * 4) == 0, "more than one stored block round-trips");
    free(image);
    free(back);
}

int main(void) {
    int fd;
    int result;

    snprintf(path, sizeof(path), "%s/rs64_png_XXXXXX", getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp");
    fd = mkstemp(path);
    if (fd < 0) {
        return 1;
    }
    close(fd);
    snprintf(bad, sizeof(bad), "%s.bad", path);
    result = rs64_test_run();
    unlink(path);
    unlink(bad);
    return result;
}

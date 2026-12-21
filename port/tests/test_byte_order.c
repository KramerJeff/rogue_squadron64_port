#include "PR/ultratypes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/assets/trace.h"

#include "rs64_test.h"

TEST(test_be_reads) {
    const u8 b[4] = {0x12, 0x34, 0xAB, 0xCD};
    CHECK(be16(b) == 0x1234);
    CHECK(be16(b + 2) == 0xABCD);
    CHECK(be32(b) == 0x1234ABCDu);
}

TEST(test_be_swaps) {
    u8 h[6] = {0x12, 0x34, 0xFF, 0x00, 0x00, 0x05};
    u8 w[8] = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0};
    u16 hv[3];
    u32 wv[2];
    be_swap16(h, 3);
    be_swap32(w, 2);
    memcpy(hv, h, sizeof(hv));
    memcpy(wv, w, sizeof(wv));
    CHECK(hv[0] == 0x1234 && hv[1] == 0xFF00 && hv[2] == 5);
    CHECK(wv[0] == 0x12345678u && wv[1] == 0x9ABCDEF0u);
}

static char *traced(int enabled) {
    static char text[256];
    FILE *f = tmpfile();
    int saved = dup(fileno(stderr));
    size_t n;
    if (enabled) {
        setenv("RS64_ASSET_TRACE", "1", 1);
    } else {
        unsetenv("RS64_ASSET_TRACE");
    }
    fflush(stderr);
    dup2(fileno(f), fileno(stderr));
    asset_trace("hmp %ux%u lights %u\n", 2u, 3u, 4u);
    fflush(stderr);
    dup2(saved, fileno(stderr));
    close(saved);
    rewind(f);
    n = fread(text, 1, sizeof(text) - 1, f);
    text[n] = 0;
    fclose(f);
    unsetenv("RS64_ASSET_TRACE");
    return text;
}

TEST(test_asset_tracing) {
    setenv("RS64_ASSET_TRACE", "1", 1);
    CHECK(asset_tracing());
    unsetenv("RS64_ASSET_TRACE");
    CHECK(!asset_tracing());
}

TEST(test_asset_trace) {
    CHECK(strcmp(traced(1), "asset: hmp 2x3 lights 4\n") == 0);
    CHECK(strcmp(traced(0), "") == 0);
}

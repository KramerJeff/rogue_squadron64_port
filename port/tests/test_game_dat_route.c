#include "main/dat_file_loading.c"

#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <sys/mman.h>

void evalCubicSplineAtTime(void *spline, f32 t, void *out);

#include "rs64_test.h"

static u8 *alloc_low(void) {
    unsigned long hint;
    for (hint = 0x20000000ul; hint < 0xF0000000ul; hint += 0x01000000ul) {
        void *p = mmap((void *)hint, 0x10000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) {
            continue;
        }
        if ((unsigned long)p + 0x10000 <= 0xFFFFFFFFul) {
            return p;
        }
        munmap(p, 0x10000);
    }
    return NULL;
}

struct Route {
    u8 anchor[0xC];
    void *pos;
};

TEST(route_anchor_feeds_the_spline) {
    static struct Route route;
    static const char name[] = "camroute_0";
    u8 *low = alloc_low();
    struct dat_file_header *hdr;
    struct data_hashmap_bucket *b;
    u32 *table;
    u8 *item;
    f32 *pts, *keys, out[3];
    char *s;
    u32 hash = 0xFFFF;
    const u8 *c;
    int i;

    check(low != NULL, "route_anchor_feeds_the_spline: low memory");
    if (low == NULL) {
        return;
    }
    hdr = (struct dat_file_header *)low;
    table = (u32 *)(low + 0x100);
    b = (struct data_hashmap_bucket *)(low + 0x600);
    s = (char *)(low + 0x700);
    item = low + 0x800;
    pts = (f32 *)(low + 0x900);
    keys = pts + 5 * 3;
    for (i = 0; name[i] != 0; i++) {
        s[i] = name[i];
    }
    s[i] = 0;
    for (c = (const u8 *)name; *c != 0; c++) {
        hash = *c + (u16)hash * 33;
    }
    hdr->buckets = RS64_U32(table);
    table[hash & 0xFF] = RS64_U32(b);
    b[0].dat_entry = RS64_U32(item);
    b[0].entry_name = RS64_U32(s);
    b[1].dat_entry = 0xFFFFFFFF;
    *(u32 *)(item + 0x1C) = 5;
    *(u32 *)(item + 0x20) = RS64_U32(pts);
    for (i = 0; i < 5; i++) {
        pts[i * 3 + 0] = (f32)(i * 10);
        pts[i * 3 + 1] = (f32)(i * -3);
        pts[i * 3 + 2] = 7.0f;
        keys[i] = (f32)i;
    }
    check(findDatItemInTableByName(hdr, (u32 *)route.anchor, (char *)name) == item,
          "route_anchor_feeds_the_spline: item found");
    evalCubicSplineAtTime(route.anchor, 1.0f, out);
    check(fabsf(out[0] - 20.0f) < 1e-4f && fabsf(out[1] + 6.0f) < 1e-4f && fabsf(out[2] - 7.0f) < 1e-4f,
          "route_anchor_feeds_the_spline: key 1 gives point 2");
    evalCubicSplineAtTime(route.anchor, 1.5f, out);
    check(fabsf(out[0] - 25.0f) < 1e-3f && fabsf(out[1] + 7.5f) < 1e-3f && fabsf(out[2] - 7.0f) < 1e-3f,
          "route_anchor_feeds_the_spline: halfway along a straight route");
}

s32 gDataManifestSlot;
static jmp_buf exit_jump;
static int exit_code = -1;
static u8 dat_buffer[0x100];

void rs64_exit(int code) {
    exit_code = code;
    longjmp(exit_jump, 1);
}

void *load_asset(char *path) {
    return dat_buffer;
}

s32 get_asset_size_extra(s32 slot, char *path) {
    return sizeof(dat_buffer);
}

int rs64_dat_swap(unsigned char *file, unsigned int size) {
    return -1;
}

TEST(unconvertible_dat_stops_the_game) {
    exit_code = -1;
    if (setjmp(exit_jump) == 0) {
        loadDatFile("levels/test");
    }
    check(exit_code == 1, "unconvertible_dat_stops_the_game: a dat the converter rejects exits with 1");
}

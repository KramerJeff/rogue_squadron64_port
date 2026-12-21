#include "PR/ultratypes.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/assets/convert.h"

void *rs_malloc(u32 size, u16 flags) {
    return calloc(1, size);
}

#include "rs64_test.h"

static void put32(u8 *p, u32 v) {
    p[0] = v >> 24;
    p[1] = v >> 16;
    p[2] = v >> 8;
    p[3] = v;
}

static void put16(u8 *p, u16 v) {
    p[0] = v >> 8;
    p[1] = v;
}

struct Scalars {
    u8 a;
    u16 b;
    u32 c;
    f32 d;
};

static const Rs64Field scalar_fields[] = {
    {RS64_F_U8, 0, offsetof(struct Scalars, a), 1, NULL},
    {RS64_F_U16, 2, offsetof(struct Scalars, b), 1, NULL},
    {RS64_F_U32, 4, offsetof(struct Scalars, c), 1, NULL},
    {RS64_F_F32, 8, offsetof(struct Scalars, d), 1, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct scalar_struct = {"Scalars", 12, sizeof(struct Scalars), scalar_fields};

struct Node {
    struct Node *next;
    struct Node *prev;
    u32 value;
};

extern const Rs64Struct node_struct;
static const Rs64Field node_fields[] = {
    {RS64_F_OFFSET, 0, offsetof(struct Node, next), 1, &node_struct},
    {RS64_F_OFFSET, 4, offsetof(struct Node, prev), 1, &node_struct},
    {RS64_F_U32, 8, offsetof(struct Node, value), 1, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
const Rs64Struct node_struct = {"Node", 12, sizeof(struct Node), node_fields};

struct Header {
    struct Node *first;
    struct Node *again;
    u8 *raw;
};

static const Rs64Field header_fields[] = {
    {RS64_F_OFFSET, 0, offsetof(struct Header, first), 1, &node_struct},
    {RS64_F_OFFSET, 4, offsetof(struct Header, again), 1, &node_struct},
    {RS64_F_OFFSET, 8, offsetof(struct Header, raw), 1, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct header_struct = {"Header", 12, sizeof(struct Header), header_fields};

TEST(test_scalars) {
    u8 file[12] = {0};
    union { f32 f; u32 u; } v;
    Rs64Convert *c;
    struct Scalars *s;
    file[0] = 0xAB;
    put16(file + 2, 0x1234);
    put32(file + 4, 0xDEADBEEF);
    v.f = 1.5f;
    put32(file + 8, v.u);
    c = rs64_convert_begin(file, sizeof(file), 0);
    s = rs64_convert_at(c, &scalar_struct, 0, 1);
    check(s != NULL && s->a == 0xAB && s->b == 0x1234 && s->c == 0xDEADBEEF && s->d == 1.5f, "scalars_swap");
    check(rs64_convert_end(c) == 0, "scalars_end");
}

TEST(test_links) {
    u8 file[48] = {0};
    Rs64Convert *c;
    struct Header *h;
    put32(file + 0, 12);
    put32(file + 4, 12);
    put32(file + 8, 36);
    put32(file + 12, 24);
    put32(file + 16, 0);
    put32(file + 20, 7);
    put32(file + 24, 0);
    put32(file + 28, 12);
    put32(file + 32, 9);
    file[36] = 0x55;
    file[37] = 0x66;
    c = rs64_convert_begin(file, sizeof(file), 0);
    h = rs64_convert_at(c, &header_struct, 0, 1);
    check(h != NULL && h->first != NULL && h->first->value == 7, "offset_becomes_pointer");
    check(h != NULL && h->first == h->again, "shared_target_converted_once");
    check(h != NULL && h->first->prev == NULL, "zero_offset_is_null");
    check(h != NULL && h->first->next != NULL && h->first->next->value == 9 && h->first->next->prev == h->first,
          "circular_list");
    check(h != NULL && h->raw != NULL && h->raw[0] == 0x55 && h->raw[1] == 0x66, "raw_offset_points_into_copy");
    check(rs64_convert_end(c) == 0, "links_end");
}

TEST(test_out_of_range) {
    u8 file[12] = {0};
    Rs64Convert *c;
    struct Header *h;
    put32(file + 0, 400);
    c = rs64_convert_begin(file, sizeof(file), 0);
    h = rs64_convert_at(c, &header_struct, 0, 1);
    check(h != NULL && h->first == NULL, "out_of_range_null");
    check(rs64_convert_end(c) == -1, "out_of_range_fails");
}

TEST(test_bytes) {
    u8 file[8] = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0};
    Rs64Convert *c = rs64_convert_begin(file, sizeof(file), 0);
    u16 *h = rs64_convert_bytes(c, 2, 4, 2);
    u32 *w = rs64_convert_bytes(c, 4, 4, 4);
    check(h != NULL && h[0] == 0x5678 && h[1] == 0x9ABC, "bytes_swap_16");
    check(w != NULL && w[0] == 0x9ABCDEF0, "bytes_swap_32");
    check(rs64_convert_end(c) == 0, "bytes_end");
}

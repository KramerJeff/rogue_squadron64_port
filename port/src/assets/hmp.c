#include <stddef.h>

#include "trace.h"
#include "convert.h"
#include "hmp_load.h"

void *rs_malloc(u32 size, u16 flags);

#define N64_HEADER 0x28
#define N64_TILE 0x1E
#define N64_LIGHT 0x20
#define LIGHT_HEAD 0xC

static const Rs64Field header_fields[] = {
    {RS64_F_U32, 0x00, offsetof(struct hmp_header, floats), 6, NULL},
    {RS64_F_U16, 0x18, offsetof(struct hmp_header, tile_count), 2, NULL},
    {RS64_F_OFFSET, 0x1C, offsetof(struct hmp_header, tiles), 2, NULL},
    {RS64_F_U16, 0x24, offsetof(struct hmp_header, width), 2, NULL},
    {RS64_F_END, 0, 0, 0, NULL},
};
static const Rs64Struct header_struct = {"hmp header", N64_HEADER, sizeof(struct hmp_header), header_fields};

static int fits(u32 offset, u32 length, u32 size) {
    return offset <= size && length <= size - offset;
}

struct hmp_header *rs64_hmp_load(const u8 *file, u32 size) {
    size_t head = offsetof(struct hmp_header, tile_indices);
    struct hmp_header *h;
    u8 *body;
    u32 tiles, lights, count, cells, i;

    if (size < N64_HEADER) {
        return NULL;
    }
    tiles = be32(file + 0x1C);
    lights = be32(file + 0x20);
    cells = (u32)be16(file + 0x24) * be16(file + 0x26);
    if (!fits(N64_HEADER, cells * 2, size) || !fits(tiles, (u32)be16(file + 0x18) * N64_TILE, size) ||
        tiles < N64_HEADER || lights < N64_HEADER || !fits(lights, LIGHT_HEAD, size)) {
        fprintf(stderr, "asset: hmp offsets out of range\n");
        return NULL;
    }
    count = be32(file + lights);
    if (count > (size - lights - LIGHT_HEAD) / N64_LIGHT) {
        fprintf(stderr, "asset: hmp light count %u out of range\n", count);
        return NULL;
    }
    h = rs_malloc((u32)(head + size - N64_HEADER), 0);
    if (h == NULL) {
        return NULL;
    }
    body = (u8 *)h + head - N64_HEADER;
    memcpy(body + N64_HEADER, file + N64_HEADER, size - N64_HEADER);
    rs64_convert_into(&header_struct, 1, file, h, body, size);
    be_swap16(h->tile_indices, cells);
    for (i = 0; i < h->tile_count; i++) {
        be_swap16(body + tiles + i * N64_TILE, 1);
    }
    be_swap32(body + lights, 1);
    for (i = 0; i < count; i++) {
        u8 *l = body + lights + LIGHT_HEAD + i * N64_LIGHT;
        be_swap32(l, 3);
        be_swap32(l + 0x10, 4);
    }
    asset_trace("hmp %ux%u tiles %u textures %u lights %u\n", h->width, h->height, h->tile_count, h->texture_count,
                count);
    return h;
}

void rs64_hmp_tex_swap(void *tex, u32 size) {
    be_swap16(tex, size / 2);
}

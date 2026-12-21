#include "trace.h"
#include "textures.h"
#include "images.h"

void *rs_malloc(u32 size, u16 flags);
void rs_free(void *p);

#define N64_HEADER 0x38
#define N64_ENT 4
#define NATIVE_HEADER ((u32)((sizeof(struct full_image_header) + 7) & ~(size_t)7))

static u32 record_length(const u8 *rec) {
    return (be32(rec) + 7) & ~3u;
}

void rs64_image_fix_partial(struct partial_image_header *img) {
    u8 *p = (u8 *)img;
    img->flags_type.as_u16 = be16(p);
    img->image_pixel_width = be16(p + 4);
    img->image_pixel_height = be16(p + 6);
    asset_trace("partial image %ux%u flags 0x%04X\n", img->image_pixel_width, img->image_pixel_height,
                img->flags_type.as_u16);
}

static u32 fitted_length(const u8 *file, u32 off, u32 size) {
    u32 len = record_length(file + off);
    if (off + len > size && be32(file + off) + 4 <= size - off) {
        len = size - off;
    }
    return len;
}

static u32 native_record_length(u32 n64_len) {
    u32 body = n64_len > N64_HEADER ? n64_len - N64_HEADER : 0;
    return (NATIVE_HEADER + body + 7) & ~7u;
}

static void *resolve(const u8 *rec, u32 n64_len, u8 *nrec, u32 offset, int *bad) {
    u32 at;
    if (offset == 0) {
        return NULL;
    }
    at = N64_ENT + offset;
    if (at < N64_HEADER || at >= n64_len) {
        *bad = 1;
        return NULL;
    }
    return nrec + NATIVE_HEADER + (at - N64_HEADER);
}

static void *image_convert(const u8 *file, u32 size, u32 walk_end, u32 *native_size) {
    u32 off = 0;
    u32 total = 0;
    u32 noff = 0;
    u32 tail;
    u8 *out;
    int bad = 0;
    int i;

    while (off < walk_end) {
        u32 len = fitted_length(file, off, size);
        if (len < N64_HEADER || off + len > size) {
            fprintf(stderr, "rs64: image record at 0x%X has length 0x%X past the file (size 0x%X)\n", off, len, size);
            return NULL;
        }
        total += native_record_length(len);
        off += len;
    }
    tail = size - off;
    out = rs_malloc(total + tail, 0);
    if (out == NULL) {
        return NULL;
    }
    memset(out, 0, total + tail);
    off = 0;
    while (off < walk_end) {
        const u8 *rec = file + off;
        u32 len = fitted_length(file, off, size);
        u32 nlen = native_record_length(len);
        u8 *nrec = out + noff;
        struct full_image_header *h = (struct full_image_header *)nrec;
        const u8 *ent = rec + N64_ENT;
        h->image_size = nlen - 4;
        for (i = 0; i < 8; i++) {
            h->ent.pixel_offsets[i] = resolve(rec, len, nrec, be32(ent + i * 4), &bad);
        }
        h->ent.plte_offset = resolve(rec, len, nrec, be32(ent + 0x20), &bad);
        h->ent.texture_name_offset = resolve(rec, len, nrec, be32(ent + 0x24), &bad);
        h->ent.width = be16(ent + 0x28);
        h->ent.height = be16(ent + 0x2A);
        h->ent.one = ent[0x2C];
        h->ent.bit_depth = ent[0x2D];
        h->ent.flags_type = be16(ent + 0x2E);
        memcpy(&h->ent.transparency_color, ent + 0x30, 4);
        memcpy(nrec + NATIVE_HEADER, rec + N64_HEADER, len - N64_HEADER);
        off += len;
        noff += nlen;
    }
    memcpy(out + noff, file + off, tail);
    if (asset_tracing()) {
        asset_trace("image file size 0x%X native 0x%X first %ux%u flags 0x%04X\n", size, total + tail,
                ((struct full_image_header *)out)->ent.width, ((struct full_image_header *)out)->ent.height,
                ((struct full_image_header *)out)->ent.flags_type);
    }
    if (bad) {
        fprintf(stderr, "rs64: image file has an offset outside its record\n");
    }
    *native_size = total + tail;
    return out;
}

void *rs64_image_file_native(const u8 *file, u32 size, u32 *native_size) {
    if (size < 0x10) {
        return NULL;
    }
    return image_convert(file, size, size - 0x10, native_size);
}

void *rs64_image_file_replace(void *file, u32 size, u32 *native_size) {
    void *n = rs64_image_file_native(file, size, native_size);
    if (n != NULL) {
        rs_free(file);
        return n;
    }
    *native_size = size;
    return file;
}

void *rs64_image_single_replace(void *file) {
    u32 native_size;
    void *n = image_convert(file, record_length(file), 1, &native_size);
    if (n == NULL) {
        return file;
    }
    rs_free(file);
    return n;
}

#ifndef RS64_ASSETS_CONVERT_H
#define RS64_ASSETS_CONVERT_H

#include "PR/ultratypes.h"

enum { RS64_F_U8, RS64_F_U16, RS64_F_U32, RS64_F_F32, RS64_F_BYTES, RS64_F_OFFSET, RS64_F_END };

struct Rs64Struct;

typedef struct Rs64Field {
    u8 kind;
    u16 n64_offset;
    u16 native_offset;
    u16 count;
    const struct Rs64Struct *target;
} Rs64Field;

typedef struct Rs64Struct {
    const char *name;
    u16 n64_size;
    u16 native_size;
    const Rs64Field *fields;
} Rs64Struct;

typedef struct Rs64Convert Rs64Convert;

Rs64Convert *rs64_convert_begin(const u8 *file, u32 size, u16 heap_flags);
void *rs64_convert_at(Rs64Convert *c, const Rs64Struct *s, u32 file_offset, u32 count);
void *rs64_convert_bytes(Rs64Convert *c, u32 file_offset, u32 size, int swap_width);
void *rs64_convert_raw(Rs64Convert *c, u32 file_offset);
int rs64_convert_into(const Rs64Struct *s, u32 count, const u8 *src, void *dst, u8 *raw, u32 size);
int rs64_convert_end(Rs64Convert *c);

#endif

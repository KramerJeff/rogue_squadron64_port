#ifndef RS64_BYTE_ORDER_H
#define RS64_BYTE_ORDER_H

#include "PR/ultratypes.h"

static inline u16 be16(const u8 *p) {
    return (u16)((p[0] << 8) | p[1]);
}

static inline u32 be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static inline void be_swap16(void *p, u32 count) {
    u8 *b = p;
    u32 i;
    for (i = 0; i < count; i++, b += 2) {
        u16 v = be16(b);
        __builtin_memcpy(b, &v, 2);
    }
}

static inline void be_swap32(void *p, u32 count) {
    u8 *b = p;
    u32 i;
    for (i = 0; i < count; i++, b += 4) {
        u32 v = be32(b);
        __builtin_memcpy(b, &v, 4);
    }
}

#endif

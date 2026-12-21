#ifndef RS64_HASH_H
#define RS64_HASH_H

#include <stddef.h>

static inline unsigned long long rs64_hash_mix(unsigned long long h) {
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

static inline unsigned long long rs64_hash_bytes(unsigned long long h, const void *p, size_t n) {
    const unsigned char *b = p;
    unsigned long long lane[4] = {h, h ^ 0x9E3779B97F4A7C15ull, h ^ 0xBF58476D1CE4E5B9ull, h ^ 0x94D049BB133111EBull};
    size_t i = 0;
    int k;

    for (; i + 32 <= n; i += 32) {
        for (k = 0; k < 4; k++) {
            unsigned long long w;
            __builtin_memcpy(&w, b + i + k * 8, 8);
            lane[k] = (lane[k] ^ w) * 0x100000001B3ull;
            lane[k] ^= lane[k] >> 29;
        }
    }
    h = rs64_hash_mix(lane[0]) ^ rs64_hash_mix(lane[1] + 1) ^ rs64_hash_mix(lane[2] + 2) ^ rs64_hash_mix(lane[3] + 3) ^ n;
    for (; i < n; i++) {
        h ^= b[i];
        h *= 0x100000001B3ull;
    }
    return rs64_hash_mix(h);
}

static inline unsigned long long rs64_hash_str(unsigned long long h, const char *s) {
    return rs64_hash_bytes(h, s, __builtin_strlen(s));
}

static inline unsigned long long rs64_hash_combine(unsigned long long h, unsigned long long v) {
    return rs64_hash_mix(h ^ (v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2)));
}

static inline unsigned int rs64_hash_u32(unsigned int a) {
    a ^= a >> 16;
    a *= 0x7FEB352Du;
    a ^= a >> 15;
    a *= 0x846CA68Bu;
    a ^= a >> 16;
    return a;
}

#endif

#define _FILE_OFFSET_BITS 64
#include <ctype.h>
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "hd_pack.h"
#include "../hash.h"

#define KTX2_HEADER_SIZE 80u
#define KTX2_LEVEL_SIZE 24u
#define KTX2_MAX_DIMENSION 16384u
#define KTX2_MAX_LEVELS 16u
#define ZIP_EOCD_SIG 0x06054B50u
#define ZIP_CD_SIG 0x02014B50u
#define ZIP_LFH_SIG 0x04034B50u

static const u8 ktx2_magic[12] = {0xAB, 'K', 'T', 'X', ' ', '2', '0', 0xBB, '\r', '\n', 0x1A, '\n'};

static u16 rd16(const u8 *p) {
    return (u16)p[0] | ((u16)p[1] << 8);
}

static u32 rd32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 rd64(const u8 *p) {
    return (u64)rd32(p) | ((u64)rd32(p + 4) << 32);
}

static u64 expected_mip_bytes(u32 vk_format, u32 w, u32 h) {
    if (vk_format == RS64_VK_FORMAT_R8G8B8A8_UNORM) {
        return (u64)w * (u64)h * 4ull;
    }
    if (vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK) {
        return ((u64)(w + 3u) / 4ull) * ((u64)(h + 3u) / 4ull) * 16ull;
    }
    return 0;
}

static int parse_ktx2_header_bytes(const u8 *data, size_t size, Rs64Ktx2Info *info) {
    u32 depth;
    u32 layers;
    u32 faces;
    u32 supercomp;
    if (data == NULL || info == NULL || size < KTX2_HEADER_SIZE) {
        return 0;
    }
    if (memcmp(data, ktx2_magic, sizeof(ktx2_magic)) != 0) {
        return 0;
    }
    info->vk_format = rd32(data + 12);
    info->width = rd32(data + 20);
    info->height = rd32(data + 24);
    depth = rd32(data + 28);
    layers = rd32(data + 32);
    faces = rd32(data + 36);
    info->level_count = rd32(data + 40);
    supercomp = rd32(data + 44);
    if (info->vk_format != RS64_VK_FORMAT_R8G8B8A8_UNORM &&
        info->vk_format != RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK) {
        return 0;
    }
    if (info->width == 0 || info->width > KTX2_MAX_DIMENSION ||
        info->height == 0 || info->height > KTX2_MAX_DIMENSION ||
        depth != 0 || layers != 0 || faces != 1 || supercomp != 0) {
        return 0;
    }
    if (info->level_count == 0 || info->level_count > KTX2_MAX_LEVELS) {
        return 0;
    }
    return 1;
}

int rs64_ktx2_parse(const u8 *data, size_t size, Rs64Ktx2Info *info) {
    if (!parse_ktx2_header_bytes(data, size, info)) {
        return 0;
    }
    if (size < KTX2_HEADER_SIZE + (size_t)info->level_count * KTX2_LEVEL_SIZE) {
        return 0;
    }
    return 1;
}

int rs64_ktx2_level(const u8 *data, size_t size, const Rs64Ktx2Info *info, u32 level, Rs64Ktx2Level *out) {
    size_t idx_off;
    u64 off;
    u64 len;
    u64 ulen;
    u64 expected;
    u32 w;
    u32 h;

    if (data == NULL || info == NULL || out == NULL || level >= info->level_count) {
        return 0;
    }
    idx_off = KTX2_HEADER_SIZE + (size_t)level * KTX2_LEVEL_SIZE;
    if (size < idx_off + KTX2_LEVEL_SIZE) {
        return 0;
    }
    off = rd64(data + idx_off);
    len = rd64(data + idx_off + 8);
    ulen = rd64(data + idx_off + 16);
    w = info->width >> level;
    h = info->height >> level;
    w = w > 0 ? w : 1u;
    h = h > 0 ? h : 1u;
    expected = expected_mip_bytes(info->vk_format, w, h);
    if (expected == 0 || len != ulen || len != expected || off > size || len > size - off) {
        return 0;
    }
    out->width = w;
    out->height = h;
    out->offset = off;
    out->length = len;
    return 1;
}

typedef struct {
    char *name;
    u64 local_header_off;
    u32 size;
} ZipFileEntry;

typedef struct {
    char *key;
    char *ktx2_path;
    u32 vk_format;
    u16 gpu_w;
    u16 gpu_h;
    u16 n64_w;
    u16 n64_h;
    u8 meta_state;
    int zip_index;
} PackEntry;

typedef struct {
    FILE *fp;
    u64 file_len;
    ZipFileEntry *zip_files;
    u32 zip_count;
    PackEntry *entries;
    u32 entry_count;
    int *hash_slots;
    u32 hash_cap;
} Rs64HdPack;

static pthread_mutex_t g_pack_lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64HdPack *g_packs;
static u32 g_pack_count;
static volatile int g_astc_supported = 1;

void rs64_hd_pack_set_astc_supported(int supported) {
    g_astc_supported = supported ? 1 : 0;
}

int rs64_hd_pack_format_supported(u32 vk_format) {
    if (vk_format == RS64_VK_FORMAT_R8G8B8A8_UNORM) {
        return 1;
    }
    if (vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK) {
        return g_astc_supported != 0;
    }
    return 0;
}

static int seek_abs(FILE *fp, u64 off) {
#ifdef _WIN32
    return _fseeki64(fp, (__int64)off, SEEK_SET) == 0;
#else
    return fseeko(fp, (off_t)off, SEEK_SET) == 0;
#endif
}

static u32 hash_key_str(const char *s) {
    return (u32)rs64_hash_str(0, s);
}

static void free_pack(Rs64HdPack *pk) {
    u32 i;
    if (pk == NULL) {
        return;
    }
    if (pk->fp != NULL) {
        fclose(pk->fp);
    }
    for (i = 0; i < pk->zip_count; i++) {
        free(pk->zip_files[i].name);
    }
    free(pk->zip_files);
    for (i = 0; i < pk->entry_count; i++) {
        free(pk->entries[i].key);
        free(pk->entries[i].ktx2_path);
    }
    free(pk->entries);
    free(pk->hash_slots);
    memset(pk, 0, sizeof(*pk));
}

static int build_zip_hash(const Rs64HdPack *pk, int **out_slots, u32 *out_cap) {
    u32 cap = 16;
    int *slots;
    u32 i;
    while (cap < pk->zip_count * 2u + 8u) {
        cap *= 2u;
    }
    slots = malloc(cap * sizeof(*slots));
    if (slots == NULL) {
        return 0;
    }
    for (i = 0; i < cap; i++) {
        slots[i] = -1;
    }
    for (i = 0; i < pk->zip_count; i++) {
        u32 mask = cap - 1u;
        u32 slot = hash_key_str(pk->zip_files[i].name) & mask;
        while (slots[slot] >= 0) {
            slot = (slot + 1u) & mask;
        }
        slots[slot] = (int)i;
    }
    *out_slots = slots;
    *out_cap = cap;
    return 1;
}

static int find_zip_file_hashed(const Rs64HdPack *pk, const int *zslots, u32 zcap, const char *name) {
    u32 mask;
    u32 slot;
    if (zslots == NULL || zcap == 0) {
        return -1;
    }
    mask = zcap - 1u;
    slot = hash_key_str(name) & mask;
    while (zslots[slot] >= 0) {
        int idx = zslots[slot];
        if (strcmp(pk->zip_files[idx].name, name) == 0) {
            return idx;
        }
        slot = (slot + 1u) & mask;
    }
    return -1;
}

static int resolve_zip_entry_data(Rs64HdPack *pk, int zip_idx, u64 *out_data_off, u32 *out_size) {
    const ZipFileEntry *ze;
    u8 lfh[30];
    u16 method;
    u16 name_len;
    u16 extra_len;
    u64 data_off;

    if (pk == NULL || zip_idx < 0 || (u32)zip_idx >= pk->zip_count || pk->fp == NULL) {
        return 0;
    }
    ze = &pk->zip_files[zip_idx];
    if (ze->local_header_off > pk->file_len || pk->file_len - ze->local_header_off < 30ull) {
        return 0;
    }
    if (!seek_abs(pk->fp, ze->local_header_off) || fread(lfh, 1, 30, pk->fp) != 30) {
        return 0;
    }
    if (rd32(lfh) != ZIP_LFH_SIG) {
        return 0;
    }
    method = rd16(lfh + 8);
    if (method != 0) {
        return 0;
    }
    name_len = rd16(lfh + 26);
    extra_len = rd16(lfh + 28);
    data_off = ze->local_header_off + 30ull + (u64)name_len + (u64)extra_len;
    if (data_off > pk->file_len || (u64)ze->size > pk->file_len - data_off) {
        return 0;
    }
    *out_data_off = data_off;
    *out_size = ze->size;
    return 1;
}

static int read_zip_entry_bytes(Rs64HdPack *pk, int zip_idx, u8 **out_buf, u32 *out_size) {
    u64 data_off = 0;
    u32 size = 0;
    u8 *buf;

    if (!resolve_zip_entry_data(pk, zip_idx, &data_off, &size)) {
        return 0;
    }
    buf = malloc(size > 0 ? size : 1u);
    if (buf == NULL) {
        return 0;
    }
    if (size > 0 && (!seek_abs(pk->fp, data_off) || fread(buf, 1, size, pk->fp) != size)) {
        free(buf);
        return 0;
    }
    *out_buf = buf;
    *out_size = size;
    return 1;
}

static int ensure_entry_meta(Rs64HdPack *pk, PackEntry *pe) {
    u64 data_off = 0;
    u32 size = 0;
    u8 hdr[KTX2_HEADER_SIZE];
    Rs64Ktx2Info info;

    if (pe->meta_state == 1) {
        return 1;
    }
    if (pe->meta_state == 2) {
        return 0;
    }
    if (pe->gpu_w > 0 && pe->gpu_h > 0 &&
        (pe->vk_format == RS64_VK_FORMAT_R8G8B8A8_UNORM ||
         pe->vk_format == RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK)) {
        pe->meta_state = 1;
        return 1;
    }
    if (!resolve_zip_entry_data(pk, pe->zip_index, &data_off, &size) || size < KTX2_HEADER_SIZE) {
        pe->meta_state = 2;
        return 0;
    }
    if (!seek_abs(pk->fp, data_off) || fread(hdr, 1, KTX2_HEADER_SIZE, pk->fp) != KTX2_HEADER_SIZE ||
        !parse_ktx2_header_bytes(hdr, KTX2_HEADER_SIZE, &info) ||
        size < KTX2_HEADER_SIZE + (u64)info.level_count * KTX2_LEVEL_SIZE) {
        pe->meta_state = 2;
        return 0;
    }
    pe->vk_format = info.vk_format;
    pe->gpu_w = (u16)info.width;
    pe->gpu_h = (u16)info.height;
    pe->meta_state = 1;
    return 1;
}

static const char *skip_ws(const char *p, const char *end) {
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) {
        p++;
    }
    return p;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

static const char *parse_json_string(const char *p, const char *end, char **out) {
    const char *scan;
    size_t max_len;
    char *s;
    size_t w = 0;

    p = skip_ws(p, end);
    if (p >= end || *p != '"') {
        return NULL;
    }
    p++;
    scan = p;
    while (scan < end && *scan != '"') {
        if (*scan == '\\') {
            scan++;
            if (scan >= end) {
                return NULL;
            }
        }
        scan++;
    }
    if (scan >= end) {
        return NULL;
    }
    max_len = (size_t)(scan - p);
    s = malloc(max_len + 1);
    if (s == NULL) {
        return NULL;
    }
    while (p < scan) {
        char c = *p++;
        if (c == '\\') {
            char esc = *p++;
            switch (esc) {
                case '"':  s[w++] = '"'; break;
                case '\\': s[w++] = '\\'; break;
                case '/':  s[w++] = '/'; break;
                case 'b':  s[w++] = '\b'; break;
                case 'f':  s[w++] = '\f'; break;
                case 'n':  s[w++] = '\n'; break;
                case 'r':  s[w++] = '\r'; break;
                case 't':  s[w++] = '\t'; break;
                case 'u': {
                    int h0, h1, h2, h3;
                    unsigned int cp;
                    if (p + 4 > scan) {
                        free(s);
                        return NULL;
                    }
                    h0 = hex_val(p[0]);
                    h1 = hex_val(p[1]);
                    h2 = hex_val(p[2]);
                    h3 = hex_val(p[3]);
                    if (h0 < 0 || h1 < 0 || h2 < 0 || h3 < 0) {
                        free(s);
                        return NULL;
                    }
                    cp = ((unsigned int)h0 << 12) | ((unsigned int)h1 << 8) |
                         ((unsigned int)h2 << 4) | (unsigned int)h3;
                    p += 4;
                    if (cp <= 0x7Fu) {
                        s[w++] = (char)cp;
                    } else if (cp <= 0x7FFu) {
                        s[w++] = (char)(0xC0u | (cp >> 6));
                        s[w++] = (char)(0x80u | (cp & 0x3Fu));
                    } else {
                        s[w++] = (char)(0xE0u | (cp >> 12));
                        s[w++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                        s[w++] = (char)(0x80u | (cp & 0x3Fu));
                    }
                    break;
                }
                default:
                    s[w++] = esc;
                    break;
            }
        } else {
            s[w++] = c;
        }
    }
    s[w] = '\0';
    *out = s;
    return scan + 1;
}

static const char *skip_json_value(const char *p, const char *end) {
    int depth = 0;
    int in_str = 0;
    p = skip_ws(p, end);
    if (p >= end) {
        return NULL;
    }
    if (*p != '{' && *p != '[' && *p != '"') {
        while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') {
            p++;
        }
        return p;
    }
    while (p < end) {
        char c = *p++;
        if (in_str) {
            if (c == '\\' && p < end) {
                p++;
            } else if (c == '"') {
                in_str = 0;
                if (depth == 0) {
                    return p;
                }
            }
        } else if (c == '"') {
            in_str = 1;
        } else if (c == '{' || c == '[') {
            depth++;
        } else if (c == '}' || c == ']') {
            depth--;
            if (depth <= 0) {
                return p;
            }
        }
    }
    return NULL;
}

static const char *parse_json_u32(const char *p, const char *end, u32 *out) {
    u64 v = 0;
    p = skip_ws(p, end);
    if (p >= end || *p < '0' || *p > '9') {
        return NULL;
    }
    while (p < end && *p >= '0' && *p <= '9') {
        v = v * 10ull + (u64)(*p - '0');
        if (v > 0xFFFFFFFFull) {
            return NULL;
        }
        p++;
    }
    *out = (u32)v;
    return p;
}

static const char *parse_json_u16(const char *p, const char *end, u16 *out) {
    u32 v = 0;
    p = parse_json_u32(p, end, &v);
    if (p == NULL || v > 0xFFFFu) {
        return NULL;
    }
    *out = (u16)v;
    return p;
}

static int parse_pack_json(Rs64HdPack *pk, const int *zslots, u32 zcap, const u8 *json, u32 size) {
    const char *p = (const char *)json;
    const char *end = p + size;
    u32 cap = 0;
    u32 pack_vk_format = 0;
    u32 i;

    p = skip_ws(p, end);
    if (p >= end || *p != '{') {
        return 0;
    }
    p++;
    while (p < end) {
        char *top_key = NULL;
        p = skip_ws(p, end);
        if (p < end && *p == '}') {
            break;
        }
        p = parse_json_string(p, end, &top_key);
        if (p == NULL) {
            return 0;
        }
        p = skip_ws(p, end);
        if (p >= end || *p != ':') {
            free(top_key);
            return 0;
        }
        p++;
        if (strcmp(top_key, "vk_format") == 0) {
            free(top_key);
            p = parse_json_u32(p, end, &pack_vk_format);
            if (p == NULL) {
                return 0;
            }
        } else if (strcmp(top_key, "entries") == 0) {
            free(top_key);
            p = skip_ws(p, end);
            if (p >= end || *p != '{') {
                return 0;
            }
            p++;
            while (p < end) {
                char *ekey = NULL;
                PackEntry pe;
                memset(&pe, 0, sizeof(pe));
                p = skip_ws(p, end);
                if (p < end && *p == '}') {
                    p++;
                    break;
                }
                p = parse_json_string(p, end, &ekey);
                if (p == NULL) {
                    return 0;
                }
                pe.key = ekey;
                p = skip_ws(p, end);
                if (p >= end || *p != ':') {
                    free(pe.key);
                    return 0;
                }
                p = skip_ws(p + 1, end);
                if (p >= end || *p != '{') {
                    free(pe.key);
                    return 0;
                }
                p++;
                while (p < end) {
                    char *fk = NULL;
                    p = skip_ws(p, end);
                    if (p < end && *p == '}') {
                        p++;
                        break;
                    }
                    p = parse_json_string(p, end, &fk);
                    if (p == NULL) {
                        free(pe.key);
                        free(pe.ktx2_path);
                        return 0;
                    }
                    p = skip_ws(p, end);
                    if (p >= end || *p != ':') {
                        free(fk);
                        free(pe.key);
                        free(pe.ktx2_path);
                        return 0;
                    }
                    p++;
                    if (strcmp(fk, "ktx2") == 0) {
                        free(pe.ktx2_path);
                        pe.ktx2_path = NULL;
                        p = parse_json_string(p, end, &pe.ktx2_path);
                    } else if (strcmp(fk, "n64_width") == 0) {
                        p = parse_json_u16(p, end, &pe.n64_w);
                    } else if (strcmp(fk, "n64_height") == 0) {
                        p = parse_json_u16(p, end, &pe.n64_h);
                    } else if (strcmp(fk, "gpu_width") == 0) {
                        p = parse_json_u16(p, end, &pe.gpu_w);
                    } else if (strcmp(fk, "gpu_height") == 0) {
                        p = parse_json_u16(p, end, &pe.gpu_h);
                    } else if (strcmp(fk, "vk_format") == 0) {
                        p = parse_json_u32(p, end, &pe.vk_format);
                    } else {
                        p = skip_json_value(p, end);
                    }
                    free(fk);
                    if (p == NULL) {
                        free(pe.key);
                        free(pe.ktx2_path);
                        return 0;
                    }
                    p = skip_ws(p, end);
                    if (p < end && *p == ',') {
                        p++;
                    }
                }
                if (pe.gpu_w > KTX2_MAX_DIMENSION || pe.gpu_h > KTX2_MAX_DIMENSION) {
                    pe.gpu_w = 0;
                    pe.gpu_h = 0;
                }
                if (pe.ktx2_path != NULL) {
                    pe.zip_index = find_zip_file_hashed(pk, zslots, zcap, pe.ktx2_path);
                    if (pe.zip_index >= 0) {
                        if (pk->entry_count == cap) {
                            u32 ncap = cap ? cap * 2u : 256u;
                            PackEntry *grown = realloc(pk->entries, ncap * sizeof(*grown));
                            if (grown == NULL) {
                                free(pe.key);
                                free(pe.ktx2_path);
                                return 0;
                            }
                            pk->entries = grown;
                            cap = ncap;
                        }
                        pk->entries[pk->entry_count++] = pe;
                    } else {
                        free(pe.key);
                        free(pe.ktx2_path);
                    }
                } else {
                    free(pe.key);
                }
                p = skip_ws(p, end);
                if (p < end && *p == ',') {
                    p++;
                }
            }
        } else {
            free(top_key);
            p = skip_json_value(p, end);
            if (p == NULL) {
                return 0;
            }
        }
        p = skip_ws(p, end);
        if (p < end && *p == ',') {
            p++;
        }
    }
    if (pack_vk_format != 0) {
        for (i = 0; i < pk->entry_count; i++) {
            if (pk->entries[i].vk_format == 0) {
                pk->entries[i].vk_format = pack_vk_format;
            }
        }
    }
    return 1;
}

static int build_hash_index(Rs64HdPack *pk) {
    u32 cap = 16;
    u32 i;
    while (cap < pk->entry_count * 2u + 8u) {
        cap *= 2u;
    }
    pk->hash_slots = malloc(cap * sizeof(*pk->hash_slots));
    if (pk->hash_slots == NULL) {
        return 0;
    }
    pk->hash_cap = cap;
    for (i = 0; i < cap; i++) {
        pk->hash_slots[i] = -1;
    }
    for (i = 0; i < pk->entry_count; i++) {
        u32 mask = cap - 1u;
        u32 slot = hash_key_str(pk->entries[i].key) & mask;
        while (pk->hash_slots[slot] >= 0) {
            slot = (slot + 1u) & mask;
        }
        pk->hash_slots[slot] = (int)i;
    }
    return 1;
}

static int open_pack_into(Rs64HdPack *pk, const char *zip_path) {
    struct stat st;
    size_t tail_len;
    u8 *tail;
    long eocd_off = -1;
    u16 cd_count;
    u32 cd_size;
    u32 cd_off;
    u8 *cd;
    u32 pos;
    u32 i;
    int *zslots = NULL;
    u32 zcap = 0;
    int json_idx;
    u8 *json_buf = NULL;
    u32 json_size = 0;

    memset(pk, 0, sizeof(*pk));
    if (zip_path == NULL) {
        return 0;
    }
    if (stat(zip_path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 22) {
        return 0;
    }
    pk->file_len = (u64)st.st_size;
    pk->fp = fopen(zip_path, "rb");
    if (pk->fp == NULL) {
        return 0;
    }
    tail_len = (size_t)(pk->file_len > 65558ull ? 65558u : (size_t)pk->file_len);
    tail = malloc(tail_len);
    if (tail == NULL || !seek_abs(pk->fp, pk->file_len - (u64)tail_len) ||
        fread(tail, 1, tail_len, pk->fp) != tail_len) {
        free(tail);
        free_pack(pk);
        return 0;
    }
    for (pos = (u32)(tail_len - 22); ; pos--) {
        if (rd32(tail + pos) == ZIP_EOCD_SIG) {
            u16 comment_len = rd16(tail + pos + 20);
            if ((size_t)pos + 22u + (size_t)comment_len == tail_len) {
                eocd_off = (long)pos;
                break;
            }
        }
        if (pos == 0) {
            break;
        }
    }
    if (eocd_off < 0) {
        free(tail);
        free_pack(pk);
        return 0;
    }
    cd_count = rd16(tail + eocd_off + 10);
    cd_size = rd32(tail + eocd_off + 12);
    cd_off = rd32(tail + eocd_off + 16);
    free(tail);
    if ((u64)cd_off + (u64)cd_size > pk->file_len) {
        free_pack(pk);
        return 0;
    }
    cd = malloc(cd_size > 0 ? cd_size : 1u);
    if (cd == NULL || (cd_size > 0 && (!seek_abs(pk->fp, (u64)cd_off) || fread(cd, 1, cd_size, pk->fp) != cd_size))) {
        free(cd);
        free_pack(pk);
        return 0;
    }
    pk->zip_files = calloc(cd_count > 0 ? cd_count : 1u, sizeof(*pk->zip_files));
    if (pk->zip_files == NULL) {
        free(cd);
        free_pack(pk);
        return 0;
    }
    pos = 0;
    for (i = 0; i < cd_count && pos + 46u <= cd_size; i++) {
        u16 method = rd16(cd + pos + 10);
        u32 usize = rd32(cd + pos + 24);
        u16 nlen = rd16(cd + pos + 28);
        u16 xlen = rd16(cd + pos + 30);
        u16 clen = rd16(cd + pos + 32);
        u32 lhoff = rd32(cd + pos + 42);
        if (rd32(cd + pos) != ZIP_CD_SIG || pos + 46u + nlen + xlen + clen > cd_size) {
            break;
        }
        if (method == 0 && (u64)lhoff + 30ull + (u64)usize <= pk->file_len) {
            char *nm = malloc(nlen + 1u);
            if (nm == NULL) {
                break;
            }
            memcpy(nm, cd + pos + 46, nlen);
            nm[nlen] = '\0';
            pk->zip_files[pk->zip_count].name = nm;
            pk->zip_files[pk->zip_count].local_header_off = lhoff;
            pk->zip_files[pk->zip_count].size = usize;
            pk->zip_count++;
        }
        pos += 46u + nlen + xlen + clen;
    }
    free(cd);

    if (!build_zip_hash(pk, &zslots, &zcap)) {
        free_pack(pk);
        return 0;
    }
    json_idx = find_zip_file_hashed(pk, zslots, zcap, "manifest.json");
    if (json_idx < 0) {
        json_idx = find_zip_file_hashed(pk, zslots, zcap, "pack.json");
    }
    if (json_idx < 0 || !read_zip_entry_bytes(pk, json_idx, &json_buf, &json_size) ||
        !parse_pack_json(pk, zslots, zcap, json_buf, json_size) || !build_hash_index(pk)) {
        free(zslots);
        free(json_buf);
        free_pack(pk);
        return 0;
    }
    free(zslots);
    free(json_buf);
    return 1;
}

int rs64_hd_pack_mount(const char *zip_path) {
    Rs64HdPack pk;
    Rs64HdPack *grown;
    if (!open_pack_into(&pk, zip_path)) {
        return 0;
    }
    pthread_mutex_lock(&g_pack_lock);
    grown = realloc(g_packs, (g_pack_count + 1u) * sizeof(*grown));
    if (grown == NULL) {
        pthread_mutex_unlock(&g_pack_lock);
        free_pack(&pk);
        return 0;
    }
    g_packs = grown;
    g_packs[g_pack_count++] = pk;
    pthread_mutex_unlock(&g_pack_lock);
    return 1;
}

int rs64_hd_pack_open(const char *zip_path) {
    rs64_hd_pack_close();
    return rs64_hd_pack_mount(zip_path);
}

static int has_zip_ext(const char *name) {
    size_t len = strlen(name);
    if (len < 4) {
        return 0;
    }
    return tolower((unsigned char)name[len - 4]) == '.' &&
           tolower((unsigned char)name[len - 3]) == 'z' &&
           tolower((unsigned char)name[len - 2]) == 'i' &&
           tolower((unsigned char)name[len - 1]) == 'p';
}

static int cmp_str_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

int rs64_hd_pack_mount_dir(const char *dir_path) {
    DIR *dir;
    struct dirent *ent;
    char **paths = NULL;
    u32 count = 0;
    u32 cap = 0;
    u32 i;
    int mounted = 0;

    if (dir_path == NULL) {
        return 0;
    }
    dir = opendir(dir_path);
    if (dir == NULL) {
        return 0;
    }
    while ((ent = readdir(dir)) != NULL) {
        size_t need;
        char *full;
        struct stat st;
        if (ent->d_name[0] == '.' || !has_zip_ext(ent->d_name)) {
            continue;
        }
        need = strlen(dir_path) + 1u + strlen(ent->d_name) + 1u;
        full = malloc(need);
        if (full == NULL) {
            continue;
        }
        snprintf(full, need, "%s/%s", dir_path, ent->d_name);
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) {
            free(full);
            continue;
        }
        if (count == cap) {
            u32 ncap = cap ? cap * 2u : 8u;
            char **grown = realloc(paths, ncap * sizeof(*grown));
            if (grown == NULL) {
                free(full);
                continue;
            }
            paths = grown;
            cap = ncap;
        }
        paths[count++] = full;
    }
    closedir(dir);
    if (count > 1) {
        qsort(paths, count, sizeof(*paths), cmp_str_ptr);
    }
    for (i = 0; i < count; i++) {
        if (rs64_hd_pack_mount(paths[i])) {
            mounted++;
        }
        free(paths[i]);
    }
    free(paths);
    return mounted;
}

void rs64_hd_pack_close(void) {
    u32 i;
    pthread_mutex_lock(&g_pack_lock);
    for (i = 0; i < g_pack_count; i++) {
        free_pack(&g_packs[i]);
    }
    free(g_packs);
    g_packs = NULL;
    g_pack_count = 0;
    pthread_mutex_unlock(&g_pack_lock);
}

int rs64_hd_pack_is_open(void) {
    int open;
    pthread_mutex_lock(&g_pack_lock);
    open = g_pack_count > 0;
    pthread_mutex_unlock(&g_pack_lock);
    return open;
}

u32 rs64_hd_pack_entry_count(void) {
    u32 i;
    u32 total = 0;
    pthread_mutex_lock(&g_pack_lock);
    for (i = 0; i < g_pack_count; i++) {
        total += g_packs[i].entry_count;
    }
    pthread_mutex_unlock(&g_pack_lock);
    return total;
}

static int find_pack_entry_locked(const char *key, Rs64HdPack **out_pk, PackEntry **out_pe) {
    u32 p;
    u32 h = hash_key_str(key);
    for (p = g_pack_count; p > 0; p--) {
        Rs64HdPack *pk = &g_packs[p - 1u];
        u32 mask;
        u32 slot;
        if (pk->hash_cap == 0 || pk->hash_slots == NULL) {
            continue;
        }
        mask = pk->hash_cap - 1u;
        slot = h & mask;
        while (pk->hash_slots[slot] >= 0) {
            int idx = pk->hash_slots[slot];
            if (strcmp(pk->entries[idx].key, key) == 0) {
                *out_pk = pk;
                *out_pe = &pk->entries[idx];
                return 1;
            }
            slot = (slot + 1u) & mask;
        }
    }
    return 0;
}

int rs64_hd_pack_lookup(const char *key, Rs64HdPackMeta *out) {
    Rs64HdPack *pk = NULL;
    PackEntry *pe = NULL;
    int ok = 0;

    if (key == NULL || out == NULL) {
        return 0;
    }
    pthread_mutex_lock(&g_pack_lock);
    if (find_pack_entry_locked(key, &pk, &pe) && ensure_entry_meta(pk, pe)) {
        out->vk_format = pe->vk_format;
        out->gpu_width = pe->gpu_w;
        out->gpu_height = pe->gpu_h;
        out->n64_width = pe->n64_w;
        out->n64_height = pe->n64_h;
        ok = 1;
    }
    pthread_mutex_unlock(&g_pack_lock);
    return ok;
}

int rs64_hd_pack_load(const char *key, u8 **out_ktx2, u32 *out_size, u16 *out_n64_w, u16 *out_n64_h) {
    Rs64HdPack *pk = NULL;
    PackEntry *pe = NULL;
    int ok = 0;

    if (key == NULL || out_ktx2 == NULL || out_size == NULL) {
        return 0;
    }
    pthread_mutex_lock(&g_pack_lock);
    if (find_pack_entry_locked(key, &pk, &pe) && read_zip_entry_bytes(pk, pe->zip_index, out_ktx2, out_size)) {
        if (out_n64_w != NULL) {
            *out_n64_w = pe->n64_w;
        }
        if (out_n64_h != NULL) {
            *out_n64_h = pe->n64_h;
        }
        ok = 1;
    }
    pthread_mutex_unlock(&g_pack_lock);
    return ok;
}

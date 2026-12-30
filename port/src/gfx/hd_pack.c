#define _FILE_OFFSET_BITS 64
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "hd_pack.h"
#include "../hash.h"

#define KTX2_HEADER_SIZE 80u
#define KTX2_LEVEL_SIZE 24u
#define KTX2_MAX_DIMENSION 16384u
#define KTX2_MAX_LEVELS 16u
#define ZIP_EOCD_SIG 0x06054B50u
#define ZIP_CD_SIG 0x02014B50u
#define ZIP_LFH_SIG 0x04034B50u
#define ZIP_TAIL_MAX 65558u
#define ZIP_CD_MAX (64u << 20)
#define INDEX_MAX (64u << 20)
#define INDEX_HEADER_SIZE 16u
#define INDEX_ENTRY_SIZE 32u
#define DRAWN_SLOTS 16384u
#define DRAWN_GONE 1u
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
    u64 off;
    u32 size;
    u32 vk_format;
    u16 gpu_w, gpu_h, n64_w, n64_h;
    int fd;
    const char *key;
} Entry;

typedef struct Snapshot {
    u32 gen;
    u32 count;
    Entry *entries;
    u32 *slots;
    u32 mask;
    struct Snapshot *older;
} Snapshot;

typedef struct PackFile {
    int fd;
    u8 *index;
    struct PackFile *next;
} PackFile;

static const u8 index_magic[8] = {'R', 'S', '6', '4', 'H', 'D', 'I', '1'};
static pthread_mutex_t mount_lock = PTHREAD_MUTEX_INITIALIZER;
static Snapshot *current;
static PackFile *files;
static u32 last_gen;
static int wide_art_only;
static u32 file_reads;
static u64 drawn[DRAWN_SLOTS];
static u32 drawn_count;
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

static Snapshot *snapshot(void) {
    return __atomic_load_n(&current, __ATOMIC_ACQUIRE);
}

static int read_at(int fd, u64 off, void *buf, size_t n) {
    u8 *p = buf;
    __atomic_add_fetch(&file_reads, 1, __ATOMIC_RELAXED);
    while (n > 0) {
        ssize_t got = pread(fd, p, n, (off_t)off);
        if (got < 0 && errno == EINTR) {
            continue;
        }
        if (got <= 0) {
            return 0;
        }
        p += got;
        off += (u64)got;
        n -= (size_t)got;
    }
    return 1;
}

static int find_index(int fd, u64 len, u64 *out_off, u32 *out_size, int *has_manifest) {
    size_t tail_len = (size_t)(len > ZIP_TAIL_MAX ? ZIP_TAIL_MAX : len);
    u8 *tail = malloc(tail_len);
    u8 *cd = NULL;
    u8 lfh[30];
    u32 cd_size;
    u32 cd_off;
    u32 count;
    u32 pos = 0;
    u32 i;
    long eocd = -1;
    u32 at;
    int found = 0;

    if (tail == NULL || !read_at(fd, len - tail_len, tail, tail_len)) {
        free(tail);
        return -1;
    }
    for (at = (u32)(tail_len - 22); ; at--) {
        if (rd32(tail + at) == ZIP_EOCD_SIG && (size_t)at + 22u + rd16(tail + at + 20) == tail_len) {
            eocd = (long)at;
            break;
        }
        if (at == 0) {
            break;
        }
    }
    if (eocd < 0) {
        free(tail);
        return -1;
    }
    count = rd16(tail + eocd + 10);
    cd_size = rd32(tail + eocd + 12);
    cd_off = rd32(tail + eocd + 16);
    free(tail);
    if (cd_size > ZIP_CD_MAX || (u64)cd_off + cd_size > len || (cd = malloc((size_t)cd_size + 1u)) == NULL ||
        (cd_size > 0 && !read_at(fd, cd_off, cd, cd_size))) {
        free(cd);
        return -1;
    }
    for (i = 0; i < count && pos + 46u <= cd_size; i++) {
        const u8 *e = cd + pos;
        u16 nlen = rd16(e + 28);
        u32 next = pos + 46u + nlen + rd16(e + 30) + rd16(e + 32);
        if (rd32(e) != ZIP_CD_SIG || next > cd_size) {
            break;
        }
        if ((nlen == 13 && memcmp(e + 46, "manifest.json", 13) == 0) ||
            (nlen == 9 && memcmp(e + 46, "pack.json", 9) == 0)) {
            *has_manifest = 1;
        }
        if (nlen == 9 && memcmp(e + 46, "index.bin", 9) == 0) {
            u64 lh = rd32(e + 42);
            u32 size = rd32(e + 24);
            u64 off;
            if (found || rd16(e + 10) != 0 || size > INDEX_MAX || lh + 30u > len || !read_at(fd, lh, lfh, 30) ||
                rd32(lfh) != ZIP_LFH_SIG || rd16(lfh + 8) != 0) {
                free(cd);
                return -1;
            }
            off = lh + 30u + rd16(lfh + 26) + rd16(lfh + 28);
            if (off > len || size > len - off) {
                free(cd);
                return -1;
            }
            *out_off = off;
            *out_size = size;
            found = 1;
        }
        pos = next;
    }
    free(cd);
    return found;
}

static int valid_index(const u8 *b, u32 size, u64 file_len) {
    u32 count;
    u32 strings;
    const u8 *names;
    u32 i;

    if (size < INDEX_HEADER_SIZE || memcmp(b, index_magic, sizeof(index_magic)) != 0) {
        return 0;
    }
    count = rd32(b + 8);
    strings = rd32(b + 12);
    if (count > (size - INDEX_HEADER_SIZE) / INDEX_ENTRY_SIZE ||
        size != INDEX_HEADER_SIZE + count * INDEX_ENTRY_SIZE + strings) {
        return 0;
    }
    names = b + INDEX_HEADER_SIZE + count * INDEX_ENTRY_SIZE;
    for (i = 0; i < count; i++) {
        const u8 *e = b + INDEX_HEADER_SIZE + i * INDEX_ENTRY_SIZE;
        u64 off = rd64(e);
        u32 key_off = rd32(e + 12);
        u32 key_len = rd32(e + 16);
        u32 vk = rd32(e + 20);
        if (off > file_len || rd32(e + 8) > file_len - off || key_len == 0 || key_off >= strings ||
            key_len >= strings - key_off || names[key_off + key_len] != '\0' ||
            (vk != RS64_VK_FORMAT_R8G8B8A8_UNORM && vk != RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK) ||
            rd16(e + 24) == 0 || rd16(e + 24) > KTX2_MAX_DIMENSION || rd16(e + 26) == 0 ||
            rd16(e + 26) > KTX2_MAX_DIMENSION) {
            return 0;
        }
    }
    return 1;
}

static u32 slot_of(const Snapshot *s, const char *key) {
    return (u32)rs64_hash_str(0, key) & s->mask;
}

static Snapshot *grow_snapshot(const Snapshot *old, const u8 *index, int fd) {
    u32 added = rd32(index + 8);
    const u8 *names = index + INDEX_HEADER_SIZE + added * INDEX_ENTRY_SIZE;
    u32 base = old != NULL ? old->count : 0;
    Snapshot *s = calloc(1, sizeof(*s));
    u32 cap = 16;
    u32 i;

    if (s == NULL) {
        return NULL;
    }
    s->count = base + added;
    while (cap < s->count * 2u + 8u) {
        cap *= 2u;
    }
    s->mask = cap - 1u;
    s->entries = malloc((s->count > 0 ? s->count : 1u) * sizeof(*s->entries));
    s->slots = calloc(cap, sizeof(*s->slots));
    if (s->entries == NULL || s->slots == NULL) {
        free(s->entries);
        free(s->slots);
        free(s);
        return NULL;
    }
    if (base > 0) {
        memcpy(s->entries, old->entries, base * sizeof(*s->entries));
    }
    for (i = 0; i < added; i++) {
        const u8 *e = index + INDEX_HEADER_SIZE + i * INDEX_ENTRY_SIZE;
        Entry *d = &s->entries[base + i];
        d->off = rd64(e);
        d->size = rd32(e + 8);
        d->key = (const char *)names + rd32(e + 12);
        d->vk_format = rd32(e + 20);
        d->gpu_w = rd16(e + 24);
        d->gpu_h = rd16(e + 26);
        d->n64_w = rd16(e + 28);
        d->n64_h = rd16(e + 30);
        d->fd = fd;
    }
    for (i = 0; i < s->count; i++) {
        u32 at = slot_of(s, s->entries[i].key);
        while (s->slots[at] != 0 && strcmp(s->entries[s->slots[at] - 1u].key, s->entries[i].key) != 0) {
            at = (at + 1u) & s->mask;
        }
        s->slots[at] = i + 1u;
    }
    return s;
}

static void free_snapshots(Snapshot *s) {
    while (s != NULL) {
        Snapshot *older = s->older;
        free(s->entries);
        free(s->slots);
        free(s);
        s = older;
    }
}

int rs64_hd_pack_mount(const char *zip_path) {
    struct stat st;
    PackFile *pf;
    Snapshot *s;
    u8 *index;
    u64 index_off = 0;
    u32 index_size = 0;
    int has_manifest = 0;
    int fd;
    int found;

    if (zip_path == NULL || (fd = open(zip_path, O_RDONLY | O_CLOEXEC)) < 0) {
        return 0;
    }
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 22) {
        close(fd);
        return 0;
    }
    found = find_index(fd, (u64)st.st_size, &index_off, &index_size, &has_manifest);
    if (found <= 0) {
        if (found == 0 && has_manifest) {
            fprintf(stderr,
                    "hd_pack: %s has no index.bin (it was built before the binary index); add one with: "
                    "python3 tools/build_hd_pack.py --add-index %s\n",
                    zip_path, zip_path);
        }
        close(fd);
        return 0;
    }
    index = malloc(index_size > 0 ? index_size : 1u);
    pf = calloc(1, sizeof(*pf));
    if (index == NULL || pf == NULL || !read_at(fd, index_off, index, index_size) ||
        !valid_index(index, index_size, (u64)st.st_size)) {
        fprintf(stderr, "hd_pack: %s has a damaged index.bin; rebuild it with tools/build_hd_pack.py\n", zip_path);
        free(index);
        free(pf);
        close(fd);
        return 0;
    }
    pthread_mutex_lock(&mount_lock);
    s = grow_snapshot(current, index, fd);
    if (s == NULL) {
        pthread_mutex_unlock(&mount_lock);
        free(index);
        free(pf);
        close(fd);
        return 0;
    }
    pf->fd = fd;
    pf->index = index;
    pf->next = files;
    files = pf;
    s->older = current;
    s->gen = ++last_gen;
    __atomic_store_n(&current, s, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&mount_lock);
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
    Snapshot *s;
    PackFile *pf;

    pthread_mutex_lock(&mount_lock);
    s = current;
    pf = files;
    __atomic_store_n(&current, NULL, __ATOMIC_RELEASE);
    files = NULL;
    pthread_mutex_unlock(&mount_lock);
    free_snapshots(s);
    while (pf != NULL) {
        PackFile *next = pf->next;
        close(pf->fd);
        free(pf->index);
        free(pf);
        pf = next;
    }
}

int rs64_hd_pack_is_open(void) {
    return snapshot() != NULL;
}

void rs64_hd_pack_set_wide_art_only(int on) {
    __atomic_store_n(&wide_art_only, on, __ATOMIC_RELAXED);
}

int rs64_hd_pack_wide_art_only(void) {
    return __atomic_load_n(&wide_art_only, __ATOMIC_RELAXED);
}

u32 rs64_hd_pack_entry_count(void) {
    Snapshot *s = snapshot();
    return s != NULL ? s->count : 0;
}

u32 rs64_hd_pack_generation(void) {
    Snapshot *s = snapshot();
    return s != NULL ? s->gen : 0;
}

u32 rs64_hd_pack_file_reads(void) {
    return __atomic_load_n(&file_reads, __ATOMIC_RELAXED);
}

static u64 *drawn_at(u64 key) {
    u32 slot = (u32)key & (DRAWN_SLOTS - 1);
    u32 i;

    for (i = 0; i < DRAWN_SLOTS; i++) {
        u64 at = __atomic_load_n(&drawn[slot], __ATOMIC_RELAXED);
        if (at == key) {
            return &drawn[slot];
        }
        if (at == 0) {
            return NULL;
        }
        slot = (slot + 1) & (DRAWN_SLOTS - 1);
    }
    return NULL;
}

int rs64_hd_pack_is_drawn(u64 key) {
    return drawn_at(key) != NULL;
}

void rs64_hd_pack_mark_drawn(u64 key) {
    u32 slot = (u32)key & (DRAWN_SLOTS - 1);
    u32 i;

    if (drawn_at(key) != NULL) {
        return;
    }
    for (i = 0; i < DRAWN_SLOTS; i++) {
        u64 at = __atomic_load_n(&drawn[slot], __ATOMIC_RELAXED);
        if (at <= DRAWN_GONE) {
            drawn_count += at == 0;
            __atomic_store_n(&drawn[slot], key, __ATOMIC_RELAXED);
            return;
        }
        slot = (slot + 1) & (DRAWN_SLOTS - 1);
    }
}

void rs64_hd_pack_forget_drawn(u64 key) {
    u64 *at = drawn_at(key);

    if (at != NULL) {
        __atomic_compare_exchange_n(at, &key, DRAWN_GONE, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
    }
}

int rs64_hd_pack_trim_drawn(void) {
    u32 i;

    if (drawn_count < DRAWN_SLOTS / 2) {
        return 0;
    }
    for (i = 0; i < DRAWN_SLOTS; i++) {
        __atomic_store_n(&drawn[i], 0, __ATOMIC_RELAXED);
    }
    drawn_count = 0;
    return 1;
}

u32 rs64_hd_pack_find(const char *key) {
    Snapshot *s = snapshot();
    u32 at;

    if (s == NULL || key == NULL) {
        return 0;
    }
    for (at = slot_of(s, key); s->slots[at] != 0; at = (at + 1u) & s->mask) {
        if (strcmp(s->entries[s->slots[at] - 1u].key, key) == 0) {
            return s->slots[at];
        }
    }
    return 0;
}

static const Entry *entry_of(u32 id) {
    Snapshot *s = snapshot();
    return s != NULL && id != 0 && id <= s->count ? &s->entries[id - 1u] : NULL;
}

int rs64_hd_pack_meta(u32 id, Rs64HdPackMeta *out) {
    const Entry *e = entry_of(id);

    if (e == NULL || out == NULL) {
        return 0;
    }
    out->vk_format = e->vk_format;
    out->gpu_width = e->gpu_w;
    out->gpu_height = e->gpu_h;
    out->n64_width = e->n64_w;
    out->n64_height = e->n64_h;
    out->key = e->key;
    return 1;
}

int rs64_hd_pack_load_id(u32 id, u8 **out_ktx2, u32 *out_size, u16 *out_n64_w, u16 *out_n64_h) {
    const Entry *e = entry_of(id);
    u8 *buf;

    if (e == NULL || out_ktx2 == NULL || out_size == NULL) {
        return 0;
    }
    buf = malloc(e->size > 0 ? e->size : 1u);
    if (buf == NULL || !read_at(e->fd, e->off, buf, e->size)) {
        free(buf);
        return 0;
    }
    *out_ktx2 = buf;
    *out_size = e->size;
    if (out_n64_w != NULL) {
        *out_n64_w = e->n64_w;
    }
    if (out_n64_h != NULL) {
        *out_n64_h = e->n64_h;
    }
    return 1;
}

int rs64_hd_pack_load(const char *key, u8 **out_ktx2, u32 *out_size, u16 *out_n64_w, u16 *out_n64_h) {
    return rs64_hd_pack_load_id(rs64_hd_pack_find(key), out_ktx2, out_size, out_n64_w, out_n64_h);
}

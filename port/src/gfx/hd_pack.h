#ifndef RS64_HD_PACK_H
#define RS64_HD_PACK_H

#include <stddef.h>
#include <PR/ultratypes.h>

#define RS64_VK_FORMAT_R8G8B8A8_UNORM 37u
#define RS64_VK_FORMAT_ASTC_4x4_UNORM_BLOCK 157u
#define RS64_GL_COMPRESSED_RGBA_ASTC_4x4_KHR 0x93B0u

typedef struct {
    u32 vk_format;
    u32 width;
    u32 height;
    u32 level_count;
} Rs64Ktx2Info;

typedef struct {
    u32 width;
    u32 height;
    u64 offset;
    u64 length;
} Rs64Ktx2Level;

typedef struct {
    u32 vk_format;
    u16 gpu_width;
    u16 gpu_height;
    u16 n64_width;
    u16 n64_height;
    const char *key;
} Rs64HdPackMeta;

int rs64_ktx2_parse(const u8 *data, size_t size, Rs64Ktx2Info *info);
int rs64_ktx2_level(const u8 *data, size_t size, const Rs64Ktx2Info *info, u32 level, Rs64Ktx2Level *out);

void rs64_hd_pack_set_astc_supported(int supported);
int rs64_hd_pack_format_supported(u32 vk_format);

int rs64_hd_pack_open(const char *zip_path);
int rs64_hd_pack_mount(const char *zip_path);
int rs64_hd_pack_mount_dir(const char *dir_path);
void rs64_hd_pack_close(void);
int rs64_hd_pack_is_open(void);
void rs64_hd_pack_set_wide_art_only(int on);
int rs64_hd_pack_wide_art_only(void);
u32 rs64_hd_pack_entry_count(void);
u32 rs64_hd_pack_generation(void);
u32 rs64_hd_pack_find(const char *key);
int rs64_hd_pack_meta(u32 id, Rs64HdPackMeta *out);
int rs64_hd_pack_load_id(u32 id, u8 **out_ktx2, u32 *out_size, u16 *out_n64_w, u16 *out_n64_h);
int rs64_hd_pack_load(const char *key, u8 **out_ktx2, u32 *out_size, u16 *out_n64_w, u16 *out_n64_h);
u32 rs64_hd_pack_file_reads(void);

int rs64_hd_pack_is_drawn(u64 key);
void rs64_hd_pack_mark_drawn(u64 key);
void rs64_hd_pack_forget_drawn(u64 key);
int rs64_hd_pack_trim_drawn(void);

u32 rs64_gfx_tmem_tag_id(u16 tmem_word, u16 *out_w, u16 *out_h);

int rs64_hd_find(const char *cli, const char *env, const char *save_dir, char *out, size_t n);

#endif

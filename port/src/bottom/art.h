#ifndef RS64_BOTTOM_ART_H
#define RS64_BOTTOM_ART_H

#include "PR/ultratypes.h"

typedef struct {
    u16 width, height;
    const u32 *rgba;
} Rs64BottomImage;

typedef struct {
    char key[128];
    u16 y, sheet_height;
} Rs64BottomPackPart;

enum { RS64_FONT_ITALIC35, RS64_FONT_SUBTITLE, RS64_FONT_HATTEN, RS64_FONT_COUNT };

enum {
    RS64_HEADING_FONT = RS64_FONT_ITALIC35,
    RS64_HEADING_SCALE = 1,
    RS64_OBJECTIVE_FONT = RS64_FONT_SUBTITLE,
    RS64_OBJECTIVE_SCALE = 2,
    RS64_NUMBER_FONT = RS64_FONT_HATTEN,
    RS64_NUMBER_SCALE = 4,
    RS64_WORD_SCALE = 3
};

void rs64_bottom_art_prepare_on_game_thread(const u16 *texture_ids, int count);
void rs64_bottom_art_load_fonts_on_game_thread(void);
void rs64_bottom_art_reset(void);
u32 rs64_bottom_art_version(void);

u32 *rs64_bottom_game_image_copy(u16 texture_id, u16 *width, u16 *height);
int rs64_bottom_game_image_pack(u16 texture_id, Rs64BottomPackPart *out);
int rs64_bottom_glyph(int font, unsigned char c, Rs64BottomImage *out, int *advance);
int rs64_bottom_text_width(int font, const char *s, int scale);
int rs64_bottom_wrap(int font, const char *s, int scale, int max_width, int *line_starts, int max_lines);
int rs64_bottom_line_height(int font, int scale);
int rs64_bottom_rom_asset(const char *path, u8 **data, u32 *size);

#endif

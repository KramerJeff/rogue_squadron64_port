#ifndef RS64_MODEL_BOOK_H
#define RS64_MODEL_BOOK_H

#include <PR/ultratypes.h>

#define RS64_BOOK_NAME 16
#define RS64_BOOK_MODELS 256

struct meshdef1;

typedef struct {
    u32 entry;
    float scale;
    u32 model;
} Rs64BookModel;

typedef struct {
    const u8 *file;
    float picture_scale;
    u32 first_picture;
    Rs64BookModel made[RS64_BOOK_MODELS];
    u32 made_count;
} Rs64ModelBook;

u32 rs64_book_size(const Rs64ModelBook *book);
u32 rs64_book_find(const Rs64ModelBook *book, const char *name);
const char *rs64_book_name(const Rs64ModelBook *book, u32 model);
const char *rs64_book_entry(const Rs64ModelBook *book, u32 entry);
u32 rs64_book_height(const Rs64ModelBook *book, u32 entry);
const void *rs64_book_end(const Rs64ModelBook *book);
u32 rs64_book_model(Rs64ModelBook *book, u32 entry, float scale);
void rs64_mesh_brightest(const struct meshdef1 *mesh, u8 most[4]);

#endif

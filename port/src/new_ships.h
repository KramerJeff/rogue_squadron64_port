#ifndef RS64_NEW_SHIPS_H
#define RS64_NEW_SHIPS_H

#include <PR/ultratypes.h>

struct object_entry;

void rs64_ships_set(int detail);
int rs64_ships_on(void);
void rs64_ships_loaded(const struct object_entry *objects, u32 count);
void rs64_ships_forget(const void *from, unsigned int size);
int rs64_ships_held(void);
int rs64_ship_words(const void *node, int hide, u32 *out);
int rs64_ship_glows(const char *object, int count);
float *rs64_ship_glow(const char *object, int point, const float (*node)[3], float *made, float *out);
const char *rs64_ships_name(u32 model);

#endif

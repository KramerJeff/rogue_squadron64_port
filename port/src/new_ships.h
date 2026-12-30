#ifndef RS64_NEW_SHIPS_H
#define RS64_NEW_SHIPS_H

#include <PR/ultratypes.h>

#define RS64_SHIP_AMBIENT 0.80f
#define RS64_SHIP_SUN 0.34f

struct object_entry;

void rs64_ships_set(int detail);
int rs64_ships_on(void);
void rs64_ships_loaded(const struct object_entry *objects, u32 count);
void rs64_ships_forget(const void *from, unsigned int size);
int rs64_ships_held(void);
int rs64_ship_words(const void *node, int hide, u32 *out);
int rs64_ship_light(int scene, const float *shadow, const float *beam, const float *tint, u32 *out);
const char *rs64_ships_name(u32 model);

#endif

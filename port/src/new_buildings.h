#ifndef RS64_NEW_BUILDINGS_H
#define RS64_NEW_BUILDINGS_H

#include <PR/ultratypes.h>

struct object_entry;

void rs64_buildings_set(int on);
int rs64_buildings_on(void);
const char *rs64_buildings_name(u32 model);
void rs64_buildings_loaded(const struct object_entry *objects, u32 count);
void rs64_buildings_forget(const void *from, unsigned int size);

#endif

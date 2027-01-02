#ifndef RS64_NEW_PEOPLE_H
#define RS64_NEW_PEOPLE_H

#include <PR/ultratypes.h>

struct object_entry;

typedef struct {
    int hidden, look, shoots;
    float later;
} Rs64PeopleView;

void rs64_people_set(int on);
int rs64_people_on(void);
void rs64_people_loaded(const struct object_entry *objects, u32 count);
void rs64_people_forget(const void *from, unsigned int size);
const char *rs64_people_name(u32 model);
float rs64_people_stride(u32 model);
void rs64_people_view(const Rs64PeopleView *wanted);

#endif

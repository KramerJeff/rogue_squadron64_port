#include "new_buildings.h"
#include "rs64_native.h"

static int wanted;
static int on;

void rs64_buildings_set(int now) {
    __atomic_store_n(&wanted, now, __ATOMIC_RELAXED);
}

void rs64_buildings_latch(void) {
    on = __atomic_load_n(&wanted, __ATOMIC_RELAXED);
}

int rs64_buildings_on(void) {
    return on;
}

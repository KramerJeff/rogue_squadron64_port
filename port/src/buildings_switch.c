#include "new_buildings.h"
#include "new_people.h"
#include "new_ships.h"
#include "rs64_native.h"
#include "gfx/dome.h"

static int wanted;
static int on;
static int ships_wanted;
static int ships_on;
static int people_wanted;
static int people_on;

void rs64_buildings_set(int now) {
    __atomic_store_n(&wanted, now, __ATOMIC_RELAXED);
}

void rs64_buildings_latch(void) {
    on = __atomic_load_n(&wanted, __ATOMIC_RELAXED);
    ships_on = __atomic_load_n(&ships_wanted, __ATOMIC_RELAXED);
    people_on = __atomic_load_n(&people_wanted, __ATOMIC_RELAXED);
    rs64_domes_latch();
}

int rs64_buildings_on(void) {
    return on;
}

void rs64_ships_set(int now) {
    __atomic_store_n(&ships_wanted, now, __ATOMIC_RELAXED);
}

int rs64_ships_on(void) {
    return ships_on;
}

void rs64_people_set(int now) {
    __atomic_store_n(&people_wanted, now, __ATOMIC_RELAXED);
}

int rs64_people_on(void) {
    return people_on;
}

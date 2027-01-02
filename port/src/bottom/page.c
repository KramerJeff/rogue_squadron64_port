#include "page.h"
#include "../settings.h"

static int allowed;
static int medals_here;
static int page;
static int drops;
static int next_held;
static int back_held;

static int turned_on(int which) {
    switch (which) {
    case RS64_PAGE_PERFORMANCE:
        return rs64_settings_get(RS64_SET_PERFORMANCE_PAGE) == RS64_PERF_PAGE_ON;
    case RS64_PAGE_MEDALS:
        return rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON;
    default:
        return 1;
    }
}

int rs64_bottom_page_there(int which, int medals) {
    return turned_on(which) && (which != RS64_PAGE_MEDALS || medals);
}

static int step_from(int which, int step, int medals) {
    do {
        which = (which + step + RS64_PAGES) % RS64_PAGES;
    } while (!rs64_bottom_page_there(which, medals));
    return which;
}

void rs64_bottom_page_around(int which, int medals, int *prev, int *next) {
    *next = step_from(which, 1, medals);
    *prev = step_from(which, -1, medals);
    if (*prev == *next) {
        *prev = RS64_PAGE_NONE;
    }
    if (*next == which) {
        *next = RS64_PAGE_NONE;
    }
}

void rs64_bottom_page_allow(int allow, int medals) {
    __atomic_store_n(&medals_here, medals != 0, __ATOMIC_RELEASE);
    __atomic_store_n(&allowed, allow != 0, __ATOMIC_RELEASE);
}

void rs64_bottom_page_follow_setting(void) {
    int now = __atomic_load_n(&page, __ATOMIC_ACQUIRE);

    if (!turned_on(now) &&
        __atomic_compare_exchange_n(&page, &now, RS64_PAGE_FLIGHT, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        __atomic_add_fetch(&drops, 1, __ATOMIC_ACQ_REL);
    }
}

static void turn(int step) {
    int medals = __atomic_load_n(&medals_here, __ATOMIC_ACQUIRE);
    int now = __atomic_load_n(&page, __ATOMIC_ACQUIRE);
    int from = rs64_bottom_page_there(now, medals) ? now : RS64_PAGE_FLIGHT;

    if (!__atomic_load_n(&allowed, __ATOMIC_ACQUIRE)) {
        return;
    }
    __atomic_compare_exchange_n(&page, &now, step_from(from, step, medals), 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void rs64_bottom_page_press(void) {
    turn(1);
}

void rs64_bottom_page_input(int next, int back, int swallowed) {
    int go_next = next && !next_held && !swallowed;
    int go_back = back && !back_held && !swallowed;

    next_held = next;
    back_held = back;
    rs64_bottom_page_follow_setting();
    if (go_next) {
        rs64_bottom_page_press();
    } else if (go_back) {
        turn(-1);
    }
}

int rs64_bottom_page(void) {
    int now = __atomic_load_n(&page, __ATOMIC_ACQUIRE);

    return turned_on(now) ? now : RS64_PAGE_FLIGHT;
}

int rs64_bottom_page_drops(void) {
    return __atomic_load_n(&drops, __ATOMIC_ACQUIRE);
}

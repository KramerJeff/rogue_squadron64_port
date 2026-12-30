#include "page.h"
#include "../settings.h"

static int allowed;
static int medals_here;
static int page;
static int drops;
static int was_held;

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

static int reachable(int which) {
    return turned_on(which) && (which != RS64_PAGE_MEDALS || __atomic_load_n(&medals_here, __ATOMIC_ACQUIRE));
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

void rs64_bottom_page_press(void) {
    int now = __atomic_load_n(&page, __ATOMIC_ACQUIRE);
    int next = reachable(now) ? now : RS64_PAGE_FLIGHT;

    if (!__atomic_load_n(&allowed, __ATOMIC_ACQUIRE)) {
        return;
    }
    do {
        next = (next + 1) % RS64_PAGES;
    } while (!reachable(next));
    __atomic_compare_exchange_n(&page, &now, next, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

void rs64_bottom_page_input(int held, int swallowed) {
    int pressed = held && !was_held && !swallowed;
    was_held = held;
    rs64_bottom_page_follow_setting();
    if (pressed) {
        rs64_bottom_page_press();
    }
}

int rs64_bottom_page(void) {
    int now = __atomic_load_n(&page, __ATOMIC_ACQUIRE);

    return turned_on(now) ? now : RS64_PAGE_FLIGHT;
}

int rs64_bottom_page_drops(void) {
    return __atomic_load_n(&drops, __ATOMIC_ACQUIRE);
}

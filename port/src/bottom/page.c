#include "page.h"
#include "../settings.h"

static int allowed;
static int page;
static int drops;
static int was_held;

static int turned_on(void) {
    return rs64_settings_get(RS64_SET_MEDAL_PAGE) == RS64_MEDALS_ON;
}

void rs64_bottom_page_allow(int allow) {
    __atomic_store_n(&allowed, allow != 0, __ATOMIC_RELEASE);
}

void rs64_bottom_page_follow_setting(void) {
    if (!turned_on()) {
        if (__atomic_exchange_n(&page, RS64_PAGE_FLIGHT, __ATOMIC_ACQ_REL) == RS64_PAGE_MEDALS) {
            __atomic_add_fetch(&drops, 1, __ATOMIC_ACQ_REL);
        }
    }
}

void rs64_bottom_page_press(void) {
    if (turned_on() && __atomic_load_n(&allowed, __ATOMIC_ACQUIRE)) {
        __atomic_fetch_xor(&page, 1, __ATOMIC_ACQ_REL);
    }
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
    return turned_on() ? __atomic_load_n(&page, __ATOMIC_ACQUIRE) : RS64_PAGE_FLIGHT;
}

int rs64_bottom_page_drops(void) {
    return __atomic_load_n(&drops, __ATOMIC_ACQUIRE);
}

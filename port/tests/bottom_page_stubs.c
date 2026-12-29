#include "../src/bottom/medal_live.h"
#include "../src/bottom/page.h"

void rs64_medal_live_read(Rs64Medals *out) {
    __builtin_memset(out, 0, sizeof(*out));
}

int rs64_medal_live_demo(void) {
    return 0;
}

int rs64_bottom_page(void) {
    return RS64_PAGE_FLIGHT;
}

void rs64_bottom_page_allow(int allow, int medals) {
    (void)allow;
    (void)medals;
}

int rs64_bottom_page_drops(void) {
    return 0;
}

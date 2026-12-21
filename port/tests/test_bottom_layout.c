#include <stdio.h>

#include "../src/bottom/layout.h"
#include "../src/bottom/placement.h"

#include "rs64_test.h"

static int overlap(Rs64Box a, Rs64Box b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

TEST(boxes_never_overlap) {
    int i, j;
    char what[96];

    for (i = 0; i < RS64_HUD_ITEMS; i++) {
        Rs64Box a = rs64_bottom_box(i);
        snprintf(what, sizeof(what), "item %d has a size", i);
        check(a.w > 0 && a.h > 0, what);
        snprintf(what, sizeof(what), "item %d is on the screen", i);
        check(a.x >= 0 && a.y >= 0 && a.x + a.w <= RS64_BOTTOM_W && a.y + a.h <= RS64_BOTTOM_H, what);
        for (j = i + 1; j < RS64_HUD_ITEMS; j++) {
            snprintf(what, sizeof(what), "items %d and %d do not overlap", i, j);
            check(!overlap(a, rs64_bottom_box(j)), what);
        }
    }
    check(rs64_bottom_box(-1).w == 0 && rs64_bottom_box(RS64_HUD_ITEMS).w == 0, "unknown items have no box");
}

TEST(radar_box_is_800_square_at_440_540) {
    Rs64Box r = rs64_bottom_box(RS64_HUD_RADAR);

    check(r.w == 800 && r.h == 800, "radar box is 800 square");
    check(r.x + r.w / 2 == 440 && r.y + r.h / 2 == 540, "radar centre is 440,540");
}

TEST(objectives_column_is_888_to_1200) {
    Rs64Box o = rs64_bottom_box(RS64_HUD_OBJECTIVES);
    Rs64Box w = rs64_bottom_box(RS64_HUD_WEAPON);

    check(o.x == 888 && o.x + o.w == 1200, "objectives column runs from 888 to 1200");
    check(w.x == 888 && w.y + w.h / 2 == 884, "weapon ring row is centred on y 884");
    check(rs64_bottom_box(RS64_HUD_SHIELDS).y == 692, "shields row starts at y 692");
}

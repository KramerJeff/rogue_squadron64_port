#include <stdio.h>

#include "../src/bottom/layout.h"
#include "../src/bottom/placement.h"

#include "rs64_test.h"

static int overlap(Rs64Box a, Rs64Box b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

TEST(boxes_never_overlap) {
    int layout, i, j;

    for (layout = RS64_BOTTOM_WITH_RADAR; layout <= RS64_BOTTOM_NO_RADAR; layout++) {
        for (i = layout == RS64_BOTTOM_NO_RADAR ? RS64_HUD_RADAR + 1 : 0; i < RS64_HUD_ITEMS; i++) {
            Rs64Box a = rs64_bottom_box(layout, i);
            checkf(a.w > 0 && a.h > 0, "layout %d: item %d has a size", layout, i);
            checkf(a.x >= 0 && a.y >= 0 && a.x + a.w <= RS64_BOTTOM_W && a.y + a.h <= RS64_BOTTOM_H,
                   "layout %d: item %d is on the screen", layout, i);
            for (j = i + 1; j < RS64_HUD_ITEMS; j++) {
                checkf(!overlap(a, rs64_bottom_box(layout, j)), "layout %d: items %d and %d do not overlap", layout, i, j);
            }
        }
        check(rs64_bottom_box(layout, -1).w == 0 && rs64_bottom_box(layout, RS64_HUD_ITEMS).w == 0,
              "unknown items have no box");
    }
}

TEST(without_the_radar_the_objectives_take_its_place) {
    Rs64Box radar = rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, RS64_HUD_RADAR);
    Rs64Box o = rs64_bottom_box(RS64_BOTTOM_NO_RADAR, RS64_HUD_OBJECTIVES);
    int i;

    check(rs64_bottom_box(RS64_BOTTOM_NO_RADAR, RS64_HUD_RADAR).w == 0, "the radar has no box");
    check(o.x == radar.x && o.y == radar.y && o.w == radar.w && o.h == radar.h, "the objectives have the radar's box");
    for (i = RS64_HUD_SHIELDS; i <= RS64_HUD_WEAPON; i++) {
        Rs64Box a = rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, i);
        Rs64Box b = rs64_bottom_box(RS64_BOTTOM_NO_RADAR, i);
        checkf(b.x == a.x && b.w == a.w && b.h == a.h && a.y - b.y == RS64_LAYOUT_RAISE, "item %d moves straight up", i);
    }
    check(rs64_bottom_box(RS64_BOTTOM_NO_RADAR, RS64_HUD_SHIELDS).y == o.y, "the column starts level with the objectives");
}

TEST(radar_box_is_800_square_at_440_540) {
    Rs64Box r = rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, RS64_HUD_RADAR);

    check(r.w == 800 && r.h == 800, "radar box is 800 square");
    check(r.x + r.w / 2 == 440 && r.y + r.h / 2 == 540, "radar centre is 440,540");
}

TEST(objectives_column_is_888_to_1200) {
    Rs64Box o = rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, RS64_HUD_OBJECTIVES);
    Rs64Box w = rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, RS64_HUD_WEAPON);

    check(o.x == 888 && o.x + o.w == 1200, "objectives column runs from 888 to 1200");
    check(w.x == 888 && w.y + w.h / 2 == 884, "weapon ring row is centred on y 884");
    check(rs64_bottom_box(RS64_BOTTOM_WITH_RADAR, RS64_HUD_SHIELDS).y == 692, "shields row starts at y 692");
}

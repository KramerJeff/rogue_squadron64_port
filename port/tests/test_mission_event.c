#include <string.h>

#include "../src/debug/mission_event.h"

#include "rs64_test.h"

TEST(a_count_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "300:count:1:21"), "a count event is accepted");
    check(e.frame == 300 && e.index == 1 && e.value == 21, "the count event keeps its numbers");
}

TEST(a_camera_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:camera:CameraPosition_01"), "a camera event is accepted");
    check(e.frame == 60 && e.index == 0 && strcmp(e.camera, "CameraPosition_01") == 0, "the camera event keeps its name");
}

TEST(bad_events_are_rejected) {
    static const char *const bad[] = { "", "300", "0:count:1:21", "300:count:0:21", "300:count:129:1", "300:count:1",
                                       "300:count:1:21x", "300:camera:", "0:camera:Cam", "300:camera:a b", "300:other:1" };
    struct Rs64MissionEvent e;
    unsigned i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        checkf(!rs64_mission_event_parse(&e, bad[i]), "\"%s\" is rejected", bad[i]);
    }
}

TEST(aim_error_is_the_angle_to_the_target) {
    float from[3] = { 1, 2, 3 };
    float forward[3] = { 0, 0, 1 };
    float ahead[3] = { 1, 2, 9 };
    float side[3] = { 5, 2, 3 };
    float behind[3] = { 1, 2, -9 };

    check(rs64_aim_error(from, forward, ahead) < 0.1f, "a target straight ahead is 0 degrees off");
    check(rs64_aim_error(from, forward, side) > 89.9f && rs64_aim_error(from, forward, side) < 90.1f, "a target to the side is 90 degrees off");
    check(rs64_aim_error(from, forward, behind) > 179.9f, "a target behind is 180 degrees off");
}

#include <string.h>

#include "../src/debug/mission_event.h"

#include "rs64_test.h"

TEST(a_count_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "300:count:1:21"), "a count event is accepted");
    check(e.frame == 300 && e.kind == RS64_EVENT_COUNT && e.index == 1 && e.value == 21, "the count event keeps its numbers");
}

TEST(a_camera_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:camera:CameraPosition_01"), "a camera event is accepted");
    check(e.frame == 60 && e.kind == RS64_EVENT_CAMERA && strcmp(e.name, "CameraPosition_01") == 0, "the camera event keeps its name");
}

TEST(a_flag_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:flag:12:1"), "a flag event is accepted");
    check(e.kind == RS64_EVENT_FLAG && e.index == 12 && e.value == 1, "the flag event keeps its numbers");
}

TEST(a_damage_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:damage:cut_tie_int1:200"), "a damage event is accepted");
    check(e.kind == RS64_EVENT_DAMAGE && strcmp(e.name, "cut_tie_int1") == 0 && e.value == 200, "the damage event keeps its item");
}

TEST(a_hit_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:hit:Dev_South:f_11:900"), "a hit event is accepted");
    check(e.kind == RS64_EVENT_HIT && strcmp(e.name, "Dev_South") == 0 && strcmp(e.part, "f_11") == 0 && e.value == 900,
          "the hit event keeps its item and part");
}

TEST(a_near_event_parses) {
    struct Rs64MissionEvent e;

    check(rs64_mission_event_parse(&e, "60:near:Dev_South:0:-6.5:30"), "a near event is accepted");
    check(e.kind == RS64_EVENT_NEAR && strcmp(e.name, "Dev_South") == 0 && e.offset[0] == 0.0f && e.offset[1] == -6.5f &&
              e.offset[2] == 30.0f, "the near event keeps its offset");
}

TEST(several_events_parse) {
    struct Rs64MissionEvent e[RS64_MISSION_EVENTS];

    check(rs64_mission_events_parse(e, "60:flag:12:1;120:camera:Cam;180:count:2:3") == 3, "three events are accepted");
    check(e[0].frame == 60 && e[1].frame == 120 && e[2].frame == 180, "the events keep their order");
    check(rs64_mission_events_parse(e, "60:flag:12:1;") == 0, "an empty event is rejected");
    check(rs64_mission_events_parse(e, "60:flag:1:1;60:flag:1:1;60:flag:1:1;60:flag:1:1;60:flag:1:1;60:flag:1:1;60:flag:1:1;"
                                       "60:flag:1:1;60:flag:1:1") == 0, "too many events are rejected");
}

TEST(bad_events_are_rejected) {
    static const char *const bad[] = { "", "300", "0:count:1:21", "300:count:0:21", "300:count:129:1", "300:count:1",
                                       "300:count:1:21x", "300:camera:", "0:camera:Cam", "300:camera:a b", "300:other:1", "300:flag:0:1", "300:flag:129:1", "300:flag:1:2",
                                       "300:damage::5", "300:damage:a", "300:hit:a:5", "300:near:a:1:2", "300:near:a:1:2:3x" };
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

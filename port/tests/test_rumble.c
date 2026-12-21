#include "PR/ultratypes.h"
#include <PR/os_cont.h>
#include <PR/os_pfs.h>
#include <PR/os_motor.h>
#include <stdio.h>
#include <string.h>

#include "../src/input/rumble.h"


#include "rs64_test.h"

static int calls;
static int last;

static void sink(int on) {
    calls++;
    last = on;
}

static void reset(void (*s)(int on)) {
    rs64_rumble_sink = NULL;
    rs64_rumble_pause(0);
    rs64_rumble_set(0);
    rs64_rumble_sink = s;
    calls = 0;
    last = -1;
}

TEST(test_motor_start_stop_reach_sink) {
    OSPfs pfs;
    OSMesgQueue mq;
    memset(&pfs, 0, sizeof(pfs));
    reset(sink);
    check(osMotorInit(&mq, &pfs, 0) == 0, "port 0 reports a Rumble Pak when a sink is set");
    check(osMotorStart(&pfs) == 0 && calls == 1 && last == 1, "osMotorStart turns the sink on");
    check(osMotorStop(&pfs) == 0 && calls == 2 && last == 0, "osMotorStop turns the sink off");
}

TEST(test_desktop_reports_no_pak) {
    OSPfs pfs;
    OSMesgQueue mq;
    memset(&pfs, 0, sizeof(pfs));
    reset(NULL);
    check(osMotorInit(&mq, &pfs, 0) == PFS_ERR_NOPACK, "no sink: osMotorInit reports no pak");
    check(osMotorStart(&pfs) == PFS_ERR_NOPACK, "no sink: osMotorStart reports no pak");
    check(osMotorStop(&pfs) == PFS_ERR_NOPACK, "no sink: osMotorStop reports no pak");
}

TEST(test_only_port_0_has_a_pak) {
    OSPfs pfs;
    OSMesgQueue mq;
    int port;
    memset(&pfs, 0, sizeof(pfs));
    reset(sink);
    for (port = 1; port < MAXCONTROLLERS; port++) {
        check(osMotorInit(&mq, &pfs, port) == PFS_ERR_NOPACK, "ports 1-3 have no pak");
    }
    check(osPfsInitPak(&mq, &pfs, 0) == PFS_ERR_NOPACK, "the Controller Pak stays absent");
}

TEST(test_repeated_state_reaches_sink_once) {
    reset(sink);
    rs64_rumble_set(1);
    rs64_rumble_set(1);
    check(calls == 1 && last == 1, "a second start does not reach the sink");
    rs64_rumble_set(0);
    rs64_rumble_set(0);
    check(calls == 2 && last == 0, "a second stop does not reach the sink");
}

TEST(test_pause_stops_motor_and_resume_restores) {
    reset(sink);
    rs64_rumble_set(1);
    rs64_rumble_pause(1);
    check(calls == 2 && last == 0, "a pause stops a running motor");
    rs64_rumble_set(0);
    rs64_rumble_set(1);
    check(calls == 2, "the sink hears nothing while paused");
    rs64_rumble_pause(0);
    check(calls == 3 && last == 1, "a resume restarts a motor the game left on");
    rs64_rumble_set(0);
    rs64_rumble_pause(1);
    rs64_rumble_pause(0);
    check(calls == 4 && last == 0, "a pause and resume with the motor off reach no sink");
}

static int pad_result;
static int pad_calls;
static int device_calls;
static int device_last;

static int pad(int on) {
    pad_calls++;
    return pad_result;
}

static void device(int on) {
    device_calls++;
    device_last = on;
}

TEST(test_route_prefers_the_pad) {
    pad_result = 0;
    pad_calls = device_calls = 0;
    rs64_rumble_route(1, pad, device);
    rs64_rumble_route(0, pad, device);
    check(pad_calls == 2 && device_calls == 0, "a pad that rumbles keeps the device motor out of it");
}

TEST(test_route_falls_back_to_the_device) {
    pad_result = -1;
    pad_calls = device_calls = 0;
    rs64_rumble_route(1, pad, device);
    check(device_calls == 1 && device_last == 1, "a pad that cannot rumble starts the device motor");
    rs64_rumble_route(0, pad, device);
    check(device_calls == 2 && device_last == 0, "the stop reaches the device motor");
    rs64_rumble_route(0, pad, device);
    check(device_calls == 2, "a stop with the device motor off does not reach it");
}

TEST(test_route_stops_the_device_after_a_pad_appears) {
    pad_result = -1;
    pad_calls = device_calls = 0;
    rs64_rumble_route(1, pad, device);
    pad_result = 0;
    rs64_rumble_route(0, pad, device);
    check(device_calls == 2 && device_last == 0, "a device motor started before the pad rumbled is still stopped");
}

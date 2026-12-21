#include <pthread.h>
#include <stdio.h>

#include "../src/app_pause.h"

#include "rs64_test.h"

static void *request_many(void *unused) {
    int i;
    for (i = 0; i < 1000; i++) {
        rs64_app_pause_request();
    }
    return NULL;
}

TEST(app_pause_requests) {
    pthread_t t;
    int taken = 0;
    int i;

    check(!rs64_app_pause_take(1), "no request: a playing frame does not pause");

    rs64_app_pause_request();
    check(rs64_app_pause_take(1), "a request pauses the next playing frame");
    check(!rs64_app_pause_take(1), "a request pauses only once");

    rs64_app_pause_request();
    rs64_app_pause_request();
    check(rs64_app_pause_take(1), "two requests before a frame pause once");
    check(!rs64_app_pause_take(1), "two requests before a frame do not pause twice");

    rs64_app_pause_request();
    check(!rs64_app_pause_take(0), "a frame that is not playing does not pause");
    check(!rs64_app_pause_take(1), "a request seen while not playing is dropped, so an open pause menu is not closed");

    rs64_app_pause_request();
    rs64_app_pause_mission_start();
    check(!rs64_app_pause_take(1), "a request from before the mission started is dropped");

    pthread_create(&t, NULL, request_many, NULL);
    for (i = 0; i < 100000; i++) {
        taken += rs64_app_pause_take(1);
    }
    pthread_join(t, NULL);
    taken += rs64_app_pause_take(1);
    check(taken >= 1 && taken <= 1000, "requests from another thread are each taken at most once");

    if (failures == 0) {
        printf("test_app_pause: ok\n");
    }
}

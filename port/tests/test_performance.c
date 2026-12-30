#include <string.h>

#include "../src/performance.h"
#include "../src/settings.h"

#include "rs64_test.h"
#include "fixtures.h"

static int battery(Rs64Battery *out) {
    *out = (Rs64Battery){-1000, 4000, 0, 77, 4000};
    return 1;
}

TEST(the_gpu_name_loses_its_trademark) {
    Rs64Performance p;
    rs64_performance_gpu_name("Adreno (TM) 740");
    rs64_performance_read(&p);
    check(strcmp(p.gpu, "Adreno 740") == 0, "Adreno 740");
    rs64_performance_gpu_name(NULL);
    rs64_performance_read(&p);
    check(p.gpu[0] == '\0', "no name is no text");
    rs64_performance_gpu_name("A driver name so long that it cannot fit the page at all, not even nearly");
    rs64_performance_read(&p);
    check(strlen(p.gpu) == sizeof(p.gpu) - 1, "a long one is cut");
}

TEST(the_target_follows_the_frame_rate_setting) {
    Rs64Performance p;
    rs64_settings_reset();
    rs64_performance_read(&p);
    check(p.target_fps == 30 && near(p.target_ms, 33.3, 0.1), "30");
    rs64_settings_set(RS64_SET_FRAME_RATE, RS64_FPS_60);
    rs64_performance_read(&p);
    check(p.target_fps == 60 && near(p.target_ms, 16.7, 0.1), "60");
    check(rs64_performance_target_ns() == 16666666LL || rs64_performance_target_ns() == 16666667LL, "the same for the history");
    rs64_settings_reset();
}

TEST(the_profile_and_the_run) {
    Rs64Performance p;
    rs64_settings_reset();
    rs64_performance_read(&p);
    check(strcmp(p.profile, "N64") == 0, "the profile in use");
    check(p.run_seconds >= 0 && p.run_seconds < 60, "seconds since the start");
}

TEST(old_device_numbers_are_missing) {
    Rs64Performance p;
    int i;
    rs64_device_battery = battery;
    for (i = 0; i < 2000; i++) {
        rs64_performance_read(&p);
        if (p.device.has_battery) {
            break;
        }
        sleep_ms(1);
    }
    check(p.device.has_battery && p.device.battery.percent == 77, "reading the page asks for the numbers");
    rs64_performance_age(&p.device, p.device.taken_ns + 2900000000LL);
    check(p.device.has_battery, "three seconds are fresh enough");
    rs64_performance_age(&p.device, p.device.taken_ns + 3100000000LL);
    check(!p.device.has_battery && p.device.used_mb == -1, "older ones are not shown");
}

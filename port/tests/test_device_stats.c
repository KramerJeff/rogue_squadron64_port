#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/device_stats.h"

#include "rs64_test.h"
#include "fixtures.h"

#define SECOND 1000000000LL

static char root[64];
static long long now = 5 * SECOND;
static Rs64Battery battery_now;
static int battery_ok;
static int asked;

static int battery(Rs64Battery *out) {
    __atomic_fetch_add(&asked, 1, __ATOMIC_SEQ_CST);
    *out = battery_now;
    return battery_ok;
}

static void put(const char *name, const char *text) {
    char path[256];
    char *at;
    FILE *f;

    snprintf(path, sizeof(path), "%s/%s", root, name);
    for (at = path + strlen(root) + 1; (at = strchr(at, '/')) != NULL; at++) {
        *at = '\0';
        mkdir(path, 0700);
        *at = '/';
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        exit(1);
    }
    fputs(text, f);
    fclose(f);
}

static void start(void) {
    snprintf(root, sizeof(root), "/tmp/rs64_device_XXXXXX");
    if (mkdtemp(root) == NULL) {
        perror("mkdtemp");
        exit(1);
    }
    rs64_device_stats_set_root(root);
    rs64_device_battery = battery;
    battery_ok = 0;
    memset(&battery_now, 0, sizeof(battery_now));
}

static Rs64DeviceStats reading(void) {
    Rs64DeviceStats s;
    rs64_device_stats_read(&s);
    return s;
}

TEST(nothing_there_is_missing_not_zero) {
    Rs64DeviceStats s;
    start();
    s = reading();
    check(s.gpu_load == -1 && s.gpu_mhz == -1 && s.gpu_max_mhz == -1 && s.gpu_mb == -1, "graphics chip");
    check(s.cpu_mhz == -1 && s.cpu_max_mhz == -1 && s.temp_tenths == -1, "processor");
    check(s.app_mb == -1 && s.used_mb == -1 && s.total_mb == -1, "memory");
    check(!s.has_battery && s.minutes_left == -1, "battery");
}

TEST(the_graphics_chip) {
    Rs64DeviceStats s;
    start();
    put("sys/class/kgsl/kgsl-3d0/gpu_busy_percentage", "20 %\n");
    put("sys/class/kgsl/kgsl-3d0/gpuclk", "401000000\n");
    put("sys/class/kgsl/kgsl-3d0/max_gpuclk", "680000000\n");
    s = reading();
    check(s.gpu_load == 20 && s.gpu_mhz == 401 && s.gpu_max_mhz == 680, "load and clocks");
    put("sys/class/kgsl/kgsl-3d0/gpu_busy_percentage", "nonsense\n");
    check(reading().gpu_load == -1, "text that is no number is missing");
    put("sys/class/kgsl/kgsl-3d0/gpu_busy_percentage", "");
    check(reading().gpu_load == -1, "so is an empty file");
}

TEST(this_programs_graphics_memory) {
    char name[96];
    start();
    snprintf(name, sizeof(name), "sys/class/kgsl/kgsl/proc/%d/kernel", (int)getpid());
    put("sys/class/kgsl/kgsl/proc/1/kernel", "104857600\n");
    check(reading().gpu_mb == -1, "another program's is not ours");
    put(name, "314572800\n");
    check(reading().gpu_mb == 300, "bytes to MB");
}

TEST(the_fastest_core_and_its_own_highest_clock) {
    Rs64DeviceStats s;
    start();
    put("sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "1000000\n");
    put("sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "2016000\n");
    put("sys/devices/system/cpu/cpu3/cpufreq/scaling_cur_freq", "1700000\n");
    put("sys/devices/system/cpu/cpu3/cpufreq/cpuinfo_max_freq", "2803200\n");
    put("sys/devices/system/cpu/cpu7/cpufreq/scaling_cur_freq", "595200\n");
    put("sys/devices/system/cpu/cpu7/cpufreq/cpuinfo_max_freq", "3187200\n");
    s = reading();
    check(s.cpu_mhz == 1700 && s.cpu_max_mhz == 2803, "core 3");
}

TEST(the_hottest_processor_zone) {
    start();
    put("sys/class/thermal/thermal_zone0/type", "vbat\n");
    put("sys/class/thermal/thermal_zone0/temp", "99000\n");
    put("sys/class/thermal/thermal_zone4/type", "cpu-0-1\n");
    put("sys/class/thermal/thermal_zone4/temp", "61500\n");
    put("sys/class/thermal/thermal_zone12/type", "cpu-1-10\n");
    put("sys/class/thermal/thermal_zone12/temp", "73400\n");
    put("sys/class/thermal/thermal_zone13/type", "cpu-1-2\n");
    put("sys/class/thermal/thermal_zone13/temp", "-40000\n");
    put("sys/class/thermal/thermal_zone14/type", "cpuss-0\n");
    put("sys/class/thermal/thermal_zone14/temp", "90000\n");
    check(reading().temp_tenths == 734, "73.4 degrees");
    put("sys/class/thermal/thermal_zone12/temp", "80000\n");
    check(reading().temp_tenths == 800, "read again each time");
}

TEST(the_memory) {
    Rs64DeviceStats s;
    start();
    put("proc/meminfo", "MemTotal:       15728640 kB\nMemFree:          100 kB\nMemAvailable:   10485760 kB\n");
    put("proc/thread-self/smaps_rollup", "00-ff ---p 00000000 00:00 0  [rollup]\nRss:  900000 kB\nPss:  819200 kB\nPss_Dirty: 5 kB\n");
    s = reading();
    check(s.total_mb == 15360 && s.used_mb == 5120 && s.app_mb == 800, "total, used and this app's");
}

TEST(battery_time_left_from_the_average_use) {
    Rs64DeviceStats s;
    int i;
    start();
    battery_ok = 1;
    battery_now = (Rs64Battery){-2000, 3850, 0, 80, 5000};
    s = reading();
    check(s.has_battery && s.battery.milliamps == -2000 && s.battery.percent == 80, "as Android gave it");
    check(s.minutes_left == 150, "5000 mAh at 2000 mA are 2 h 30");
    battery_now.milliamps = -1000;
    check(reading().minutes_left == 200, "the average of the two");
    for (i = 0; i < 60; i++) {
        s = reading();
    }
    check(s.minutes_left == 300, "over the last 60 readings");
    battery_now.plugged = 1;
    battery_now.milliamps = 1500;
    check(reading().minutes_left == -1, "none while plugged in");
    battery_now.plugged = 0;
    battery_now.milliamps = -5000;
    check(reading().minutes_left == 60, "and the average starts again after it");
    battery_now.charge_mah = -1;
    check(reading().minutes_left == -1, "none without the charge");
}

static unsigned wait_for(unsigned after, Rs64DeviceStats *s) {
    unsigned n = 0;
    int i;
    for (i = 0; i < 2000 && (n = rs64_device_stats_latest(s)) == after; i++) {
        sleep_ms(1);
    }
    return n;
}

TEST(asked_once_a_second_on_a_thread_of_its_own) {
    Rs64DeviceStats s;
    unsigned before;
    unsigned n;
    int i;

    start();
    battery_ok = 1;
    battery_now = (Rs64Battery){-900, 4100, 0, 50, 3000};
    before = rs64_device_stats_latest(&s);
    asked = 0;
    sleep_ms(20);
    check(__atomic_load_n(&asked, __ATOMIC_SEQ_CST) == 0, "nobody asks, nothing is read");
    now += 10 * SECOND;
    rs64_device_stats_ask(now);
    n = wait_for(before, &s);
    check(n == before + 1 && s.battery.milliamps == -900 && s.taken_ns > 0, "one reading");
    for (i = 0; i < 20; i++) {
        now += SECOND / 40;
        rs64_device_stats_ask(now);
        sleep_ms(1);
    }
    check(rs64_device_stats_latest(&s) == n, "asking more often reads no more often");
    now += SECOND;
    rs64_device_stats_ask(now);
    check(wait_for(n, &s) == n + 1, "the next second does");
}

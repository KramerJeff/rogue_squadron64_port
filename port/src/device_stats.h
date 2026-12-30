#ifndef RS64_DEVICE_STATS_H
#define RS64_DEVICE_STATS_H

typedef struct {
    int milliamps;
    int millivolts;
    int plugged;
    int percent;
    int charge_mah;
} Rs64Battery;

typedef struct {
    int gpu_load;
    int gpu_mhz;
    int gpu_max_mhz;
    int gpu_mb;
    int cpu_mhz;
    int cpu_max_mhz;
    int temp_tenths;
    int app_mb;
    int used_mb;
    int total_mb;
    int has_battery;
    Rs64Battery battery;
    int minutes_left;
    long long taken_ns;
} Rs64DeviceStats;

extern int (*rs64_device_battery)(Rs64Battery *out);

void rs64_device_stats_set_root(const char *root);
void rs64_device_stats_clear(Rs64DeviceStats *out);
void rs64_device_stats_read(Rs64DeviceStats *out);
void rs64_device_stats_ask(long long now_ns);
unsigned rs64_device_stats_latest(Rs64DeviceStats *out);

#endif

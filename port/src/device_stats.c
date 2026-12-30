#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "device_stats.h"

#define ASK_NS 900000000LL
#define CORES 32
#define ZONES 32
#define USES 60
#define COOLEST 1000
#define HOTTEST 150000
#define GPU "sys/class/kgsl/kgsl-3d0"
#define GPU_MEMORY "sys/class/kgsl/kgsl/proc/%d/kernel"
#define CPU "sys/devices/system/cpu/cpu%d/cpufreq"
#define THERMAL "sys/class/thermal"

int (*rs64_device_battery)(Rs64Battery *out);

static char root[256];
static int zones[ZONES];
static int zone_count = -1;
static int uses[USES];
static int use_count;
static int use_next;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static int running;
static int wanted;
static int asked;
static long long asked_ns;
static unsigned sequence;
static Rs64DeviceStats latest;

static FILE *open_file(const char *name) {
    char path[512];

    if (snprintf(path, sizeof(path), "%s/%s", root, name) >= (int)sizeof(path)) {
        return NULL;
    }
    return fopen(path, "rb");
}

static int read_text(const char *name, char *out, int size) {
    FILE *f = open_file(name);
    int ok;

    if (f == NULL) {
        return 0;
    }
    ok = fgets(out, size, f) != NULL;
    fclose(f);
    if (ok) {
        out[strcspn(out, "\r\n")] = '\0';
    }
    return ok;
}

static long read_number(const char *name) {
    char text[64];
    char *end;
    long value;

    if (!read_text(name, text, sizeof(text))) {
        return -1;
    }
    value = strtol(text, &end, 10);
    return end != text && value >= 0 ? value : -1;
}

static int scaled(long value, long unit) {
    return value < 0 ? -1 : (int)(value / unit);
}

static void read_gpu(Rs64DeviceStats *s) {
    char name[96];

    s->gpu_load = scaled(read_number(GPU "/gpu_busy_percentage"), 1);
    s->gpu_mhz = scaled(read_number(GPU "/gpuclk"), 1000000);
    s->gpu_max_mhz = scaled(read_number(GPU "/max_gpuclk"), 1000000);
    snprintf(name, sizeof(name), GPU_MEMORY, (int)getpid());
    s->gpu_mb = scaled(read_number(name), 1024 * 1024);
}

static void read_cpu(Rs64DeviceStats *s) {
    char name[96];
    int fastest = -1;
    int i;

    for (i = 0; i < CORES; i++) {
        int mhz;

        snprintf(name, sizeof(name), CPU "/scaling_cur_freq", i);
        mhz = scaled(read_number(name), 1000);
        if (mhz > s->cpu_mhz) {
            s->cpu_mhz = mhz;
            fastest = i;
        }
    }
    if (fastest >= 0) {
        snprintf(name, sizeof(name), CPU "/cpuinfo_max_freq", fastest);
        s->cpu_max_mhz = scaled(read_number(name), 1000);
    }
}

static void find_zones(void) {
    char path[512];
    DIR *d;
    struct dirent *e;

    zone_count = 0;
    if (snprintf(path, sizeof(path), "%s/" THERMAL, root) >= (int)sizeof(path) || (d = opendir(path)) == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL && zone_count < ZONES) {
        char name[96];
        char type[64];
        int n;

        if (sscanf(e->d_name, "thermal_zone%d", &n) != 1) {
            continue;
        }
        snprintf(name, sizeof(name), THERMAL "/thermal_zone%d/type", n);
        if (read_text(name, type, sizeof(type)) && (strncmp(type, "cpu-0-", 6) == 0 || strncmp(type, "cpu-1-", 6) == 0)) {
            zones[zone_count++] = n;
        }
    }
    closedir(d);
}

static void read_temperature(Rs64DeviceStats *s) {
    int i;

    if (zone_count < 0) {
        find_zones();
    }
    for (i = 0; i < zone_count; i++) {
        char name[96];
        long value;

        snprintf(name, sizeof(name), THERMAL "/thermal_zone%d/temp", zones[i]);
        value = read_number(name);
        if (value > COOLEST && value < HOTTEST && value / 100 > s->temp_tenths) {
            s->temp_tenths = (int)(value / 100);
        }
    }
}

static long find_kb(const char *file, const char *key) {
    char line[256];
    size_t n = strlen(key);
    long value = -1;
    FILE *f = open_file(file);

    if (f == NULL) {
        return -1;
    }
    while (value < 0 && fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, key, n) == 0 && line[n] == ':') {
            value = strtol(line + n + 1, NULL, 10);
        }
    }
    fclose(f);
    return value;
}

static void read_memory(Rs64DeviceStats *s) {
    long total = find_kb("proc/meminfo", "MemTotal");
    long available = find_kb("proc/meminfo", "MemAvailable");

    s->app_mb = scaled(find_kb("proc/thread-self/smaps_rollup", "Pss"), 1024);
    s->total_mb = scaled(total, 1024);
    s->used_mb = total >= 0 && available >= 0 ? scaled(total - available, 1024) : -1;
}

static int average_use(int milliamps) {
    long sum = 0;
    int i;

    uses[use_next] = abs(milliamps);
    use_next = (use_next + 1) % USES;
    use_count += use_count < USES;
    for (i = 0; i < use_count; i++) {
        sum += uses[i];
    }
    return (int)(sum / use_count);
}

static void read_battery(Rs64DeviceStats *s) {
    int use;

    s->has_battery = rs64_device_battery != NULL && rs64_device_battery(&s->battery);
    if (!s->has_battery || s->battery.plugged) {
        use_count = 0;
        use_next = 0;
        return;
    }
    use = average_use(s->battery.milliamps);
    if (use > 0 && s->battery.charge_mah >= 0) {
        s->minutes_left = (int)((long long)s->battery.charge_mah * 60 / use);
    }
}

void rs64_device_stats_clear(Rs64DeviceStats *out) {
    memset(out, 0, sizeof(*out));
    out->gpu_load = out->gpu_mhz = out->gpu_max_mhz = out->gpu_mb = -1;
    out->cpu_mhz = out->cpu_max_mhz = out->temp_tenths = -1;
    out->app_mb = out->used_mb = out->total_mb = -1;
    out->minutes_left = -1;
}

void rs64_device_stats_read(Rs64DeviceStats *out) {
    struct timespec t;

    rs64_device_stats_clear(out);
    read_gpu(out);
    read_cpu(out);
    read_temperature(out);
    read_memory(out);
    read_battery(out);
    clock_gettime(CLOCK_MONOTONIC, &t);
    out->taken_ns = (long long)t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void *run(void *unused) {
    (void)unused;
    pthread_mutex_lock(&lock);
    for (;;) {
        Rs64DeviceStats now;

        while (!wanted) {
            pthread_cond_wait(&wake, &lock);
        }
        wanted = 0;
        pthread_mutex_unlock(&lock);
        rs64_device_stats_read(&now);
        pthread_mutex_lock(&lock);
        latest = now;
        sequence++;
    }
    return NULL;
}

void rs64_device_stats_ask(long long now_ns) {
    pthread_t thread;

    pthread_mutex_lock(&lock);
    if (!asked || now_ns - asked_ns >= ASK_NS || now_ns < asked_ns) {
        asked = 1;
        asked_ns = now_ns;
        if (!running && pthread_create(&thread, NULL, run, NULL) == 0) {
            pthread_detach(thread);
            running = 1;
        }
        wanted = 1;
        pthread_cond_signal(&wake);
    }
    pthread_mutex_unlock(&lock);
}

unsigned rs64_device_stats_latest(Rs64DeviceStats *out) {
    unsigned n;

    pthread_mutex_lock(&lock);
    n = sequence;
    if (n == 0) {
        rs64_device_stats_clear(out);
    } else {
        *out = latest;
    }
    pthread_mutex_unlock(&lock);
    return n;
}

void rs64_device_stats_set_root(const char *path) {
    snprintf(root, sizeof(root), "%s", path);
    zone_count = -1;
    use_count = 0;
    use_next = 0;
}

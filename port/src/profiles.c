#include <ctype.h>
#include <pthread.h>
#include <string.h>

#include "profiles.h"

typedef struct {
    int used;
    char name[RS64_PROFILE_NAME_MAX + 1];
    unsigned char values[RS64_SET_COUNT];
} Profile;

static const unsigned char remaster_values[RS64_SET_COUNT] = {
    [RS64_SET_ANTI_ALIASING] = RS64_AA_4X,
    [RS64_SET_WIDESCREEN] = RS64_WIDE_FILL,
    [RS64_SET_FRAME_RATE] = RS64_FPS_60,
    [RS64_SET_DRAW_DISTANCE] = RS64_DIST_MAX,
    [RS64_SET_TEXTURE_FILTER] = RS64_FILTER_SHARP,
    [RS64_SET_LOOK] = RS64_LOOK_REMASTER,
};
static const unsigned char n64_values[RS64_SET_COUNT];

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Profile own[RS64_PROFILES_OWN_MAX];
static int own_count;
static int current;
static int wanted = -1;

int rs64_profile_holds(Rs64Setting s) {
    return (int)s >= 0 && s < RS64_SET_COUNT && s != RS64_SET_FRAME_TIMES && s != RS64_SET_PERFORMANCE_LOG;
}

static const unsigned char *values_of(int profile) {
    if (profile == RS64_PROFILE_N64) {
        return n64_values;
    }
    return profile == RS64_PROFILE_REMASTER ? remaster_values : own[profile - RS64_PROFILE_OWN].values;
}

static void keep_values(Profile *p) {
    int s;
    for (s = 0; s < RS64_SET_COUNT; s++) {
        p->values[s] = (unsigned char)rs64_settings_stored((Rs64Setting)s);
    }
}

static void use(int profile) {
    const unsigned char *values = values_of(profile);
    int s;
    current = profile;
    for (s = 0; s < RS64_SET_COUNT; s++) {
        if (rs64_profile_holds((Rs64Setting)s)) {
            rs64_settings_set((Rs64Setting)s, values[s]);
        }
    }
}

static void number_name(char out[RS64_PROFILE_NAME_MAX + 1]) {
    int n, i;
    for (n = 1;; n++) {
        snprintf(out, RS64_PROFILE_NAME_MAX + 1, "Profile %d", n % 100);
        for (i = 0; i < own_count && strcmp(own[i].name, out) != 0; i++) {
        }
        if (i == own_count) {
            return;
        }
    }
}

static int clean_name(const char *name, char out[RS64_PROFILE_NAME_MAX + 1]) {
    int n = 0;
    for (; *name != '\0' && n < RS64_PROFILE_NAME_MAX; name++) {
        if (isalnum((unsigned char)*name) || (*name == ' ' && n > 0)) {
            out[n++] = *name;
        }
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = '\0';
    return n > 0;
}

static int add_own(void) {
    Profile *p;
    char name[RS64_PROFILE_NAME_MAX + 1];
    if (own_count == RS64_PROFILES_OWN_MAX) {
        return 0;
    }
    number_name(name);
    p = &own[own_count++];
    memset(p, 0, sizeof(*p));
    p->used = 1;
    memcpy(p->name, name, sizeof(name));
    keep_values(p);
    current = RS64_PROFILE_OWN + own_count - 1;
    return 1;
}

int rs64_profile_count(void) {
    int n;
    pthread_mutex_lock(&lock);
    n = RS64_PROFILE_OWN + own_count;
    pthread_mutex_unlock(&lock);
    return n;
}

int rs64_profile_current(void) {
    int n;
    pthread_mutex_lock(&lock);
    n = current;
    pthread_mutex_unlock(&lock);
    return n;
}

int rs64_profile_locked(void) {
    return rs64_profile_current() < RS64_PROFILE_OWN;
}

void rs64_profile_name(int profile, char out[RS64_PROFILE_NAME_MAX + 1]) {
    const char *name = "";
    pthread_mutex_lock(&lock);
    if (profile == RS64_PROFILE_N64) {
        name = "N64";
    } else if (profile == RS64_PROFILE_REMASTER) {
        name = "Remaster";
    } else if (profile >= RS64_PROFILE_OWN && profile < RS64_PROFILE_OWN + own_count) {
        name = own[profile - RS64_PROFILE_OWN].name;
    }
    snprintf(out, RS64_PROFILE_NAME_MAX + 1, "%s", name);
    pthread_mutex_unlock(&lock);
}

void rs64_profile_select(int profile) {
    pthread_mutex_lock(&lock);
    if (profile >= 0 && profile < RS64_PROFILE_OWN + own_count) {
        use(profile);
    }
    pthread_mutex_unlock(&lock);
}

void rs64_profile_step(int dir) {
    int n;
    pthread_mutex_lock(&lock);
    n = RS64_PROFILE_OWN + own_count;
    use((current + dir + n) % n);
    pthread_mutex_unlock(&lock);
}

int rs64_profile_copy(void) {
    int ok;
    rs64_look_restore();
    pthread_mutex_lock(&lock);
    ok = add_own();
    pthread_mutex_unlock(&lock);
    return ok;
}

int rs64_profile_rename(const char *name) {
    char clean[RS64_PROFILE_NAME_MAX + 1];
    int ok = clean_name(name, clean);
    pthread_mutex_lock(&lock);
    ok = ok && current >= RS64_PROFILE_OWN;
    if (ok) {
        memcpy(own[current - RS64_PROFILE_OWN].name, clean, sizeof(clean));
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

int rs64_profile_delete(void) {
    int ok;
    int at;
    pthread_mutex_lock(&lock);
    at = current - RS64_PROFILE_OWN;
    ok = at >= 0;
    if (ok) {
        own_count--;
        memmove(&own[at], &own[at + 1], (size_t)(own_count - at) * sizeof(own[0]));
        memset(&own[own_count], 0, sizeof(own[0]));
        use(RS64_PROFILE_REMASTER);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

int rs64_profile_before_change(void) {
    if (!rs64_profile_locked()) {
        return RS64_PROFILE_KEPT;
    }
    return rs64_profile_copy() ? RS64_PROFILE_COPIED : RS64_PROFILE_FULL;
}

void rs64_profile_after_change(void) {
    pthread_mutex_lock(&lock);
    if (current >= RS64_PROFILE_OWN) {
        keep_values(&own[current - RS64_PROFILE_OWN]);
    }
    pthread_mutex_unlock(&lock);
}

void rs64_profiles_reset(void) {
    pthread_mutex_lock(&lock);
    memset(own, 0, sizeof(own));
    own_count = 0;
    current = RS64_PROFILE_N64;
    wanted = -1;
    pthread_mutex_unlock(&lock);
}

static void parse_current(const char *value) {
    if (strcmp(value, "n64") == 0) {
        wanted = RS64_PROFILE_N64;
    } else if (strcmp(value, "remaster") == 0) {
        wanted = RS64_PROFILE_REMASTER;
    } else if (value[0] >= '1' && value[0] < '1' + RS64_PROFILES_OWN_MAX && value[1] == '\0') {
        wanted = RS64_PROFILE_OWN + value[0] - '1';
    }
}

static void parse_own(Profile *p, const char *key, const char *value) {
    int s, v;
    if (strcmp(key, "name") == 0) {
        p->used = 1;
        clean_name(value, p->name);
        return;
    }
    for (s = 0; s < RS64_SET_COUNT; s++) {
        if (rs64_profile_holds((Rs64Setting)s) && strcmp(key, rs64_settings_key((Rs64Setting)s)) == 0) {
            for (v = 0; v < rs64_settings_values((Rs64Setting)s); v++) {
                if (strcmp(value, rs64_settings_value_name((Rs64Setting)s, v)) == 0) {
                    p->values[s] = (unsigned char)v;
                }
            }
        }
    }
}

int rs64_profiles_parse(const char *key, const char *value) {
    if (strcmp(key, "profile") == 0) {
        parse_current(value);
        return 1;
    }
    if (strncmp(key, "profile_", 8) != 0) {
        return 0;
    }
    if (key[8] >= '1' && key[8] < '1' + RS64_PROFILES_OWN_MAX && key[9] == '_') {
        parse_own(&own[key[8] - '1'], key + 10, value);
    }
    return 1;
}

static void close_gaps(void) {
    int was = wanted;
    int i;
    own_count = 0;
    wanted = was < RS64_PROFILE_OWN ? was : -1;
    for (i = 0; i < RS64_PROFILES_OWN_MAX; i++) {
        Profile p = own[i];
        memset(&own[i], 0, sizeof(own[i]));
        if (!p.used) {
            continue;
        }
        if (p.name[0] == '\0') {
            number_name(p.name);
        }
        if (was == RS64_PROFILE_OWN + i) {
            wanted = RS64_PROFILE_OWN + own_count;
        }
        own[own_count++] = p;
    }
}

static void keep_old_remaster(void) {
    int s;
    if (rs64_settings_stored(RS64_SET_LOOK) != RS64_LOOK_REMASTER) {
        return;
    }
    for (s = RS64_SET_LOOK + 1; s < RS64_SET_BOTTOM_LOGO; s++) {
        rs64_settings_set((Rs64Setting)s, rs64_look_value((Rs64Setting)s));
    }
    rs64_settings_set(RS64_SET_LOOK_WATER, RS64_WATER_SMOOTH);
    rs64_settings_set(RS64_SET_LOOK, RS64_LOOK_CUSTOM);
}

void rs64_profiles_loaded(void) {
    pthread_mutex_lock(&lock);
    close_gaps();
    if (wanted >= RS64_PROFILE_OWN) {
        current = wanted;
        keep_values(&own[current - RS64_PROFILE_OWN]);
    } else if (wanted >= 0) {
        use(wanted);
    } else if (own_count < RS64_PROFILES_OWN_MAX) {
        keep_old_remaster();
        add_own();
    } else {
        use(RS64_PROFILE_OWN);
    }
    pthread_mutex_unlock(&lock);
}

static int as_built_in(void) {
    const unsigned char *values = values_of(current);
    int s;
    for (s = 0; s < RS64_SET_COUNT; s++) {
        if (rs64_profile_holds((Rs64Setting)s) && rs64_settings_stored((Rs64Setting)s) != values[s]) {
            return 0;
        }
    }
    return 1;
}

static int write_current(FILE *f) {
    if (current >= RS64_PROFILE_OWN) {
        return fprintf(f, "profile=%d\n", current - RS64_PROFILE_OWN + 1) >= 0;
    }
    if (!as_built_in()) {
        return 1;
    }
    return fprintf(f, "profile=%s\n", current == RS64_PROFILE_N64 ? "n64" : "remaster") >= 0;
}

int rs64_profiles_write(FILE *f) {
    int ok;
    int i, s;
    pthread_mutex_lock(&lock);
    ok = write_current(f);
    for (i = 0; i < own_count; i++) {
        ok = fprintf(f, "profile_%d_name=%s\n", i + 1, own[i].name) >= 0 && ok;
        for (s = 0; s < RS64_SET_COUNT; s++) {
            if (rs64_profile_holds((Rs64Setting)s)) {
                ok = fprintf(f, "profile_%d_%s=%s\n", i + 1, rs64_settings_key((Rs64Setting)s),
                             rs64_settings_value_name((Rs64Setting)s, own[i].values[s])) >= 0 && ok;
            }
        }
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

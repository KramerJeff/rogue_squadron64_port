#include "land_look_file.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name;
    size_t at;
    int count;
} Setting;

#define ONE(name, field) {"\"" name "\":", offsetof(Rs64LandLook, field), 1}

static const Setting settings[] = {
    ONE("RELIEF", relief), ONE("STEEP", steep), ONE("HOLLOW", hollow), ONE("BUMPS", bumps), ONE("GRAIN", grain),
    ONE("GRAIN_SIZE", grain_size), ONE("MOTTLE", mottle), ONE("BRIGHTNESS", brightness), ONE("CONTRAST", contrast),
    ONE("SATURATION", saturation), {"\"TINT\":[", offsetof(Rs64LandLook, tint), 3},
    ONE("BROAD", broad), ONE("ROCK", rock), ONE("RIPPLES", ripples), ONE("SHINE", shine), ONE("SPARKLE", sparkle),
    ONE("HEAT", heat), ONE("ROUND", round), ONE("CLIFFS", cliffs),
};

int rs64_land_look_read(const char *text, Rs64LandLook *look) {
    unsigned i;
    int j;

    memset(look, 0, sizeof(*look));
    for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++) {
        const char *at = strstr(text, settings[i].name);
        float *out = (float *)((char *)look + settings[i].at);
        char *end;

        if (at == NULL) {
            return 0;
        }
        at += strlen(settings[i].name);
        for (j = 0; j < settings[i].count; j++) {
            out[j] = strtof(at, &end);
            if (end == at || !isfinite(out[j])) {
                return 0;
            }
            at = end + 1;
        }
    }
    return 1;
}

int rs64_land_look_load(const char *path, Rs64LandLook *look) {
    char text[4096];
    FILE *in = fopen(path, "rb");

    if (in == NULL) {
        return 0;
    }
    text[fread(text, 1, sizeof(text) - 1, in)] = 0;
    fclose(in);
    return rs64_land_look_read(text, look);
}

void rs64_land_look_write(FILE *out, const Rs64LandLook *look) {
    unsigned i;
    int j;

    for (i = 0; i < sizeof(settings) / sizeof(settings[0]); i++) {
        const float *value = (const float *)((const char *)look + settings[i].at);

        fprintf(out, "%s%s", i == 0 ? "" : ",", settings[i].name);
        for (j = 0; j < settings[i].count; j++) {
            fprintf(out, "%s%.6g", j == 0 ? "" : ",", (double)value[j]);
        }
        fprintf(out, "%s", settings[i].count > 1 ? "]" : "");
    }
}

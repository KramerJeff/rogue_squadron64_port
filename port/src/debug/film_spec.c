#include <stdio.h>
#include <string.h>

#include "film_spec.h"

#define FASTEST 16
#define SLOWEST 100
#define MOST_FRAMES 1000000
#define SIZE_WORD "{size}"

static int number(const char *text, int most, int *out) {
    int end = 0;

    return sscanf(text, "%7d%n", out, &end) == 1 && text[end] == '\0' && *out >= 1 && *out <= most;
}

static int words(char *out, size_t size, const char *text) {
    return text[0] != '\0' && snprintf(out, size, "%s", text) < (int)size;
}

static int start(struct Rs64FilmSpec *spec, const char *text) {
    int end = 0;

    if (sscanf(text, "mission %7d%n", &spec->from, &end) == 1 && text[end] == '\0') {
        spec->start = RS64_FILM_MISSION;
        return spec->from >= 0;
    }
    end = 0;
    if (sscanf(text, "milestone %31s %lf%n", spec->milestone, &spec->after, &end) == 2 && text[end] == '\0') {
        spec->start = RS64_FILM_MILESTONE;
        return spec->after >= 0;
    }
    return 0;
}

static int camera(struct Rs64FilmSpec *spec, const char *text) {
    static const char marks[] = {[RS64_FILM_FIXED] = '!', [RS64_FILM_STILL] = '=', [RS64_FILM_RIDE] = '^'};
    struct Rs64FilmCamera *c = &spec->camera;
    int end = 0;
    int i;

    for (i = RS64_FILM_FIXED; i <= RS64_FILM_RIDE; i++) {
        c->kind = text[0] == marks[i] ? i : c->kind;
    }
    text += c->kind != RS64_FILM_ORBIT;
    spec->moves = 1;
    if (sscanf(text, "%31s %f %f %f %f %f %d %f%n", c->target, &c->distance[0], &c->turn[0], &c->turn[1], &c->tilt[0],
               &c->tilt[1], &c->frames, &c->lift, &end) != 8) {
        return 0;
    }
    c->distance[1] = c->distance[0];
    return text[end] == '\0' && c->distance[0] > 0.0f && c->frames > 0;
}

static int framing(struct Rs64FilmSpec *spec, const char *text) {
    struct Rs64FilmCamera *c = &spec->camera;
    int end = 0;

    if (sscanf(text, "%f %f %f %f %f %f %f %f %f %f %31s%n", &c->distance[1], &c->roll[0], &c->roll[1], &c->across[0],
               &c->across[1], &c->above[0], &c->above[1], &c->bank, &c->lag, &c->ahead, c->first, &end) != 11) {
        return 0;
    }
    if (strcmp(c->first, "-") == 0) {
        c->first[0] = '\0';
    }
    return spec->moves && text[end] == '\0' && c->distance[1] > 0.0f && c->lag >= 0.0f;
}

static int switch_look(struct Rs64FilmSpec *spec, const char *text) {
    return spec->switch_count < RS64_FILM_SWITCHES && number(text, MOST_FRAMES, &spec->switches[spec->switch_count++]);
}

static int flag(int *out, const char *text) {
    *out = 1;
    return text[0] == '\0';
}

static int take(struct Rs64FilmSpec *spec, const char *key, const char *value) {
    if (strcmp(key, "video") == 0) {
        return words(spec->video, sizeof(spec->video), value);
    }
    if (strcmp(key, "bottom") == 0) {
        return words(spec->bottom, sizeof(spec->bottom), value);
    }
    if (strcmp(key, "log") == 0) {
        return words(spec->log, sizeof(spec->log), value);
    }
    if (strcmp(key, "start") == 0) {
        return start(spec, value);
    }
    if (strcmp(key, "frames") == 0) {
        return number(value, MOST_FRAMES, &spec->frames);
    }
    if (strcmp(key, "fast") == 0) {
        return number(value, FASTEST, &spec->fast);
    }
    if (strcmp(key, "slow") == 0) {
        return number(value, SLOWEST, &spec->slow);
    }
    if (strcmp(key, "camera") == 0) {
        return camera(spec, value);
    }
    if (strcmp(key, "framing") == 0) {
        return framing(spec, value);
    }
    if (strcmp(key, "switch") == 0) {
        return switch_look(spec, value);
    }
    if (strcmp(key, "names") == 0) {
        return flag(&spec->names, value);
    }
    if (strcmp(key, "each") == 0) {
        return flag(&spec->each, value);
    }
    if (strcmp(key, "quiet") == 0) {
        return flag(&spec->quiet, value);
    }
    return 0;
}

static int missing(const struct Rs64FilmSpec *spec, char *err, size_t errlen) {
    const char *what = spec->video[0] == '\0'               ? "video"
                       : spec->log[0] == '\0'               ? "log"
                       : spec->frames == 0                  ? "frames"
                       : spec->start == RS64_FILM_NO_START ? "start"
                                                            : NULL;

    if (what != NULL) {
        snprintf(err, errlen, "no %s line", what);
    }
    return what != NULL;
}

int rs64_film_parse(struct Rs64FilmSpec *spec, const char *text, char *err, size_t errlen) {
    int line = 0;

    memset(spec, 0, sizeof(*spec));
    spec->fast = 1;
    spec->slow = 1;
    while (*text != '\0') {
        char row[RS64_FILM_COMMAND + 16];
        size_t length = strcspn(text, "\n");
        size_t keep = length;
        char *value;

        line++;
        while (keep > 0 && (text[keep - 1] == '\r' || text[keep - 1] == ' ')) {
            keep--;
        }
        if (keep >= sizeof(row)) {
            snprintf(err, errlen, "line %d is too long", line);
            return 0;
        }
        memcpy(row, text, keep);
        row[keep] = '\0';
        text += length + (text[length] == '\n');
        if (keep == 0) {
            continue;
        }
        value = strchr(row, ' ');
        if (value != NULL) {
            *value++ = '\0';
        }
        if (!take(spec, row, value == NULL ? "" : value)) {
            snprintf(err, errlen, "line %d: bad %s", line, row);
            return 0;
        }
    }
    return !missing(spec, err, errlen);
}

int rs64_film_command(char *out, size_t size, const char *command, int width, int height) {
    char picture[32];
    size_t used = 0;

    snprintf(picture, sizeof(picture), "%dx%d", width, height);
    while (*command != '\0') {
        int here = strncmp(command, SIZE_WORD, strlen(SIZE_WORD)) == 0;
        size_t length = here ? strlen(picture) : 1;

        if (used + length >= size) {
            return 0;
        }
        memcpy(out + used, here ? picture : command, length);
        used += length;
        command += here ? strlen(SIZE_WORD) : 1;
    }
    out[used] = '\0';
    return 1;
}

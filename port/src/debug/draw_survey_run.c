#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "../gles/gles.h"
#include "debug.h"
#include "draw_survey.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64DrawSurvey *survey;
static int paint;

static void drawn(const Rs64GfxFrame *f, int pass) {
    char line[512];

    pthread_mutex_lock(&lock);
    rs64_survey_frame(survey, f, pass);
    rs64_survey_line(survey, line, sizeof(line));
    pthread_mutex_unlock(&lock);
    fputs(line, stderr);
    if (paint) {
        rs64_survey_paint((Rs64GfxFrame *)f, pass);
    }
}

static void report(void) {
    pthread_mutex_lock(&lock);
    rs64_survey_report(survey, stderr);
    pthread_mutex_unlock(&lock);
}

void rs64_draw_survey_from_env(void) {
    const char *v = getenv("RS64_DRAW_SURVEY");

    if (v == NULL || (strcmp(v, "1") != 0 && strcmp(v, "paint") != 0)) {
        return;
    }
    survey = calloc(1, sizeof(*survey));
    if (survey == NULL) {
        return;
    }
    paint = v[0] == 'p';
    rs64_gles_frame_hook = drawn;
    atexit(report);
}

#include <pthread.h>
#include <stddef.h>
#include <string.h>

#include "art.h"
#include "medal_live.h"
#include "page.h"
#include "placement.h"
#include "snapshot.h"

#define FADES_PER_SECOND 2.0f
#define PAGE_SECONDS 0.3f
#define PAGE_UNSET -1

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Rs64BottomState current;
static float clock_seen;
static float pause_seen;
static int hud_hidden;
static float hud_shown;
static float logo_shown = 1.0f;
static int page_shown = PAGE_UNSET;
static float page_dark;
static float page_step;
static int drops_seen;

static void fades_restart(void) {
    clock_seen = 0.0f;
    pause_seen = 0.0f;
    hud_hidden = 0;
    hud_shown = 0.0f;
    logo_shown = 1.0f;
    page_shown = PAGE_UNSET;
    page_step = 0.0f;
}

static float toward(float from, float to, float step) {
    if (from < to) {
        return from + step < to ? from + step : to;
    }
    return from - step > to ? from - step : to;
}

static void fades_step(Rs64BottomState *next) {
    float target = next->hud_opacity;
    float step;

    if (next->mission_time < clock_seen) {
        fades_restart();
    }
    step = next->mission_time - clock_seen;
    clock_seen = next->mission_time;
    if (next->pause_time > pause_seen) {
        step += next->pause_time - pause_seen;
    }
    pause_seen = next->pause_time;
    step *= FADES_PER_SECOND;
    if (next->paused) {
        target = hud_hidden ? 0.0f : 1.0f;
    } else {
        hud_hidden = next->hud_hidden;
    }
    hud_shown = toward(hud_shown, target, step);
    logo_shown = toward(logo_shown, next->cutscene ? 1.0f : 0.0f, step);
    next->hud_opacity = hud_shown;
    next->logo = logo_shown;
}

void rs64_bottom_tick(float seconds) {
    page_step += seconds;
}

static void page_fade(int want) {
    float step = page_step * 2.0f / PAGE_SECONDS;

    if (page_shown != want) {
        page_dark += step;
        if (page_dark < 1.0f) {
            return;
        }
        step = page_dark - 1.0f;
        page_dark = 1.0f;
        page_shown = want;
    }
    page_dark = step < page_dark ? page_dark - step : 0.0f;
}

static void page_follow(Rs64BottomState *next) {
    Rs64Medals medals;
    int possible = next->in_mission && !rs64_medal_live_demo();
    int drops = rs64_bottom_page_drops();
    int has_medals;
    int want;

    rs64_medal_live_read(&medals);
    has_medals = possible && medals.rule != RS64_MEDALS_NONE;
    rs64_bottom_page_allow(possible && rs64_placement_has_bottom() && !next->cutscene && !hud_hidden &&
                               next->exit_fade == 0.0f,
                           has_medals);
    want = possible ? rs64_bottom_page() : RS64_PAGE_FLIGHT;
    if (want == RS64_PAGE_MEDALS && !has_medals) {
        want = RS64_PAGE_FLIGHT;
    }
    if (page_shown == PAGE_UNSET || !possible) {
        page_shown = want;
        page_dark = 0.0f;
    } else {
        if (drops != drops_seen) {
            page_shown = RS64_PAGE_FLIGHT;
            page_dark = 0.0f;
        }
        page_fade(want);
    }
    drops_seen = drops;
    page_step = 0.0f;
    next->page = page_shown;
    next->page_dark = page_dark;
    next->page_drops = drops;
    next->can_turn = possible;
    next->has_medals = has_medals;
    if (page_shown == RS64_PAGE_MEDALS || want == RS64_PAGE_MEDALS) {
        next->medals = medals;
    }
}

static int fades_differ(const Rs64BottomState *a, const Rs64BottomState *b) {
    return a->exit_fade != b->exit_fade || a->hud_opacity != b->hud_opacity || a->logo != b->logo ||
           a->page != b->page || a->page_dark != b->page_dark || a->page_drops != b->page_drops ||
           a->can_turn != b->can_turn || a->has_medals != b->has_medals ||
           memcmp(&a->medals, &b->medals, sizeof(a->medals)) != 0;
}

static int looks_different(const Rs64BottomState *a, const Rs64BottomState *b) {
    if (a->in_mission && b->in_mission && a->page != RS64_PAGE_FLIGHT && a->page == b->page && a->page_dark == 0.0f &&
        b->page_dark == 0.0f) {
        return a->art_version != b->art_version || fades_differ(a, b);
    }
    return memcmp(a, b, offsetof(Rs64BottomState, sequence)) != 0;
}

void rs64_bottom_capture(void *hud, void *radar) {
    static Rs64BottomState next;

    if (hud == NULL) {
        return;
    }
    memset(&next, 0, sizeof(next));
    rs64_bottom_read_game(hud, radar, &next);
    fades_step(&next);
    page_follow(&next);
    rs64_bottom_art_prepare_on_game_thread(next.image_ids, RS64_IMAGE_COUNT);
    next.art_version = rs64_bottom_art_version();
    pthread_mutex_lock(&lock);
    if (next.paused && current.in_mission) {
        if (!current.paused || fades_differ(&current, &next)) {
            current.paused = 1;
            current.exit_fade = next.exit_fade;
            current.hud_opacity = next.hud_opacity;
            current.logo = next.logo;
            current.page = next.page;
            current.page_dark = next.page_dark;
            current.page_drops = next.page_drops;
            current.can_turn = next.can_turn;
            current.has_medals = next.has_medals;
            current.medals = next.medals;
            current.sequence++;
        }
    } else {
        next.sequence = current.sequence + (looks_different(&next, &current) ? 1 : 0);
        current = next;
    }
    pthread_mutex_unlock(&lock);
}

void rs64_bottom_mission_ended(void) {
    rs64_bottom_page_allow(0, 0);
    rs64_bottom_art_reset();
    fades_restart();
    pthread_mutex_lock(&lock);
    {
        u32 sequence = current.sequence + 1;
        memset(&current, 0, sizeof(current));
        current.sequence = sequence;
    }
    pthread_mutex_unlock(&lock);
}

int rs64_bottom_latest(Rs64BottomState *out) {
    int sequence;

    pthread_mutex_lock(&lock);
    *out = current;
    sequence = (int)current.sequence;
    pthread_mutex_unlock(&lock);
    return sequence;
}

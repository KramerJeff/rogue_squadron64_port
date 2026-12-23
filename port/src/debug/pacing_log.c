#include <semaphore.h>
#include <stdio.h>
#include <string.h>

#include "../present_events.h"
#include "pacing_log.h"

#define EVENTS 1024
#define WAITING 32
#define GIVE_UP 16

typedef struct {
    int kind;
    int late;
    int window;
    int has_id;
    int after_loss;
    Rs64PacingId id;
    long long now_ns;
    long long paused_ns;
} Event;

typedef struct {
    unsigned turn;
    Event event;
} Slot;

typedef struct {
    long long asked_ns;
    int late;
} Asked;

typedef struct {
    Rs64PacingFrame frame;
    int pending;
    Rs64PacingId id;
} Shown;

static Rs64PacingSource source;
static Slot slots[EVENTS];
static unsigned tail;
static unsigned head;
static int dropped;
static sem_t stored;
static Rs64PacingId swap_id;
static int has_swap_id;

static Rs64Pacing pacing;
static Asked asked[WAITING];
static unsigned asked_head;
static unsigned asked_count;
static Shown waiting[WAITING];
static unsigned waiting_head;
static unsigned waiting_count;
static unsigned long long frame_number;
static int broken;
static long long paused_ns;

static void store(Event *e) {
    unsigned at = __atomic_load_n(&tail, __ATOMIC_RELAXED);

    e->after_loss = __atomic_exchange_n(&dropped, 0, __ATOMIC_ACQ_REL);
    for (;;) {
        Slot *s = &slots[at % EVENTS];
        int ahead = (int)(__atomic_load_n(&s->turn, __ATOMIC_ACQUIRE) - at);

        if (ahead < 0) {
            __atomic_store_n(&dropped, 1, __ATOMIC_RELEASE);
            break;
        }
        if (ahead > 0) {
            at = __atomic_load_n(&tail, __ATOMIC_RELAXED);
        } else if (__atomic_compare_exchange_n(&tail, &at, at + 1, 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            s->event = *e;
            __atomic_store_n(&s->turn, at + 1, __ATOMIC_RELEASE);
            break;
        }
    }
    sem_post(&stored);
}

static int take(Event *e) {
    Slot *s = &slots[head % EVENTS];

    if (__atomic_load_n(&s->turn, __ATOMIC_ACQUIRE) != head + 1) {
        return 0;
    }
    *e = s->event;
    __atomic_store_n(&s->turn, head + EVENTS, __ATOMIC_RELEASE);
    head++;
    return 1;
}

static long long period(long long *panel, long long *callbacks) {
    *panel = 0;
    *callbacks = 0;
    source.periods(panel, callbacks);
    return *panel > 0 && (*callbacks <= 0 || *panel < *callbacks) ? *panel : *callbacks;
}

static void write_stats(const Rs64PacingStats *s, const char *name, long long panel, long long callbacks) {
    char line[1024];

    rs64_pacing_format(s, name, panel, callbacks, line, sizeof(line));
    source.write(line);
}

static void feed(const Rs64PacingFrame *f) {
    long long panel;
    long long callbacks;
    long long refresh = period(&panel, &callbacks);
    unsigned covered;

    if (!rs64_pacing_frame(&pacing, f, refresh)) {
        return;
    }
    write_stats(&pacing.seconds[(pacing.second_count - 1) % RS64_PACING_SECONDS], "pacing", panel, callbacks);
    if (pacing.second_count % RS64_PACING_SUMMARY_EVERY == 0) {
        Rs64PacingStats minute = rs64_pacing_last_minute(&pacing);
        char name[32];
        covered = pacing.second_count < RS64_PACING_SECONDS ? pacing.second_count : RS64_PACING_SECONDS;
        snprintf(name, sizeof(name), "pacing %u s", covered);
        write_stats(&minute, name, panel, callbacks);
    }
}

static void settle(void) {
    while (waiting_count > 0) {
        Shown *s = &waiting[waiting_head];

        if (s->pending) {
            long long ns = 0;
            int known = source.display_time(&s->id, &ns);
            if (known == 0 && waiting_count <= GIVE_UP) {
                return;
            }
            s->frame.shown_ns = known > 0 ? ns : 0;
        }
        feed(&s->frame);
        waiting_head = (waiting_head + 1) % WAITING;
        waiting_count--;
    }
}

static void ask(const Event *e) {
    if (asked_count == WAITING) {
        asked_head = (asked_head + 1) % WAITING;
        asked_count--;
    }
    asked[(asked_head + asked_count++) % WAITING] = (Asked){e->now_ns, e->late};
}

static void show(const Event *e) {
    Asked a;
    Shown s;

    if (asked_count == 0) {
        return;
    }
    a = asked[asked_head];
    asked_head = (asked_head + 1) % WAITING;
    asked_count--;
    memset(&s, 0, sizeof(s));
    s.frame.id = ++frame_number;
    s.frame.asked_ns = a.asked_ns;
    s.frame.late = a.late;
    s.frame.after_break = broken || e->paused_ns != paused_ns;
    s.frame.shown_ns = e->now_ns;
    s.frame.times = !e->window ? RS64_TIMES_DRAW : e->has_id ? RS64_TIMES_DISPLAY : RS64_TIMES_SWAP;
    s.pending = e->has_id;
    s.id = e->id;
    broken = 0;
    paused_ns = e->paused_ns;
    waiting[(waiting_head + waiting_count++) % WAITING] = s;
    settle();
}

static void lose(void) {
    asked_count = 0;
    waiting_count = 0;
    broken = 1;
}

void rs64_pacing_log_start(const Rs64PacingSource *from) {
    unsigned i;

    source = *from;
    memset(&pacing, 0, sizeof(pacing));
    for (i = 0; i < EVENTS; i++) {
        slots[i].turn = i;
    }
    head = tail = 0;
    dropped = 0;
    has_swap_id = 0;
    asked_count = 0;
    waiting_count = 0;
    frame_number = 0;
    broken = 0;
    paused_ns = source.paused();
    sem_init(&stored, 0, 0);
    rs64_present_show_hook = rs64_pacing_log_event;
}

void rs64_pacing_log_event(int event) {
    Event e;

    if (event == RS64_SHOW_SWAP) {
        has_swap_id = source.frame_id(&swap_id);
        return;
    }
    memset(&e, 0, sizeof(e));
    e.kind = event;
    e.now_ns = source.now();
    if (event == RS64_SHOW_ASKED) {
        e.late = !source.on_retrace();
    } else if (event != RS64_SHOW_LOST) {
        e.paused_ns = source.paused();
        e.window = event == RS64_SHOW_SWAPPED;
        e.has_id = e.window && has_swap_id;
        e.id = swap_id;
        has_swap_id = 0;
    }
    store(&e);
}

void rs64_pacing_log_wait(void) {
    while (sem_wait(&stored) != 0) {
    }
}

void rs64_pacing_log_wake(void) {
    sem_post(&stored);
}

int rs64_pacing_log_drain(void) {
    Event e;
    int count = 0;

    while (take(&e)) {
        count++;
        if (e.after_loss) {
            lose();
        }
        if (e.kind == RS64_SHOW_ASKED) {
            ask(&e);
        } else if (e.kind == RS64_SHOW_LOST) {
            lose();
        } else {
            show(&e);
        }
    }
    return count;
}

void rs64_pacing_log_total(void) {
    long long panel;
    long long callbacks;
    Rs64PacingStats total;

    rs64_pacing_log_drain();
    period(&panel, &callbacks);
    total = pacing.total;
    total.breaks += (unsigned)__atomic_load_n(&dropped, __ATOMIC_ACQUIRE);
    write_stats(&total, "pacing total", panel, callbacks);
}

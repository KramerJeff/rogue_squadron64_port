#include <stdio.h>
#include <string.h>

#include "pacing_stats.h"

#define SECOND 1000000000LL

static const char *const time_names[] = {"display times", "swap times", "draw times"};

int rs64_pacing_refreshes(long long hold_ns, long long period_ns) {
    long long period = period_ns > 0 ? period_ns : RS64_PACING_ASSUMED_NS;

    return hold_ns <= 0 ? 0 : (int)((hold_ns + period / 2) / period);
}

static int same_rate(long long a, long long b) {
    long long apart = a > b ? a - b : b - a;

    return apart * 20 <= b;
}

static Rs64PacingRate *rate_for(Rs64PacingStats *s, long long period_ns) {
    int i = 0;

    while (i < RS64_PACING_RATES - 1 && s->rates[i].frames != 0 && !same_rate(s->rates[i].period_ns, period_ns)) {
        i++;
    }
    if (s->rates[i].frames == 0) {
        s->rates[i].period_ns = period_ns;
    }
    return &s->rates[i];
}

void rs64_pacing_sum(Rs64PacingStats *into, const Rs64PacingStats *from) {
    int i;
    int k;

    into->frames += from->frames;
    for (i = 0; i < RS64_PACING_RATES; i++) {
        const Rs64PacingRate *r = &from->rates[i];
        if (r->frames != 0) {
            Rs64PacingRate *to = rate_for(into, r->period_ns);
            to->frames += r->frames;
            for (k = 0; k < RS64_PACING_HOLDS; k++) {
                to->holds[k] += r->holds[k];
            }
        }
    }
    for (i = 0; i < RS64_TIMES_KINDS; i++) {
        into->times[i] += from->times[i];
    }
    into->rate_changes += from->rate_changes;
    into->hold_changes += from->hold_changes;
    into->late += from->late;
    into->unseen += from->unseen;
    into->breaks += from->breaks;
    into->delays += from->delays;
    into->delay_ns += from->delay_ns;
    if (from->worst_delay_ns > into->worst_delay_ns) {
        into->worst_delay_ns = from->worst_delay_ns;
    }
    if (from->worst_ns > into->worst_ns) {
        into->worst_ns = from->worst_ns;
    }
}

Rs64PacingStats rs64_pacing_last_minute(const Rs64Pacing *p) {
    Rs64PacingStats sum;
    unsigned i;

    memset(&sum, 0, sizeof(sum));
    for (i = 0; i < p->second_count && i < RS64_PACING_SECONDS; i++) {
        rs64_pacing_sum(&sum, &p->seconds[i]);
    }
    return sum;
}

int rs64_pacing_usual(const Rs64PacingRate *r) {
    int best = 0;
    int i;

    for (i = 1; i < RS64_PACING_HOLDS; i++) {
        if (r->holds[i] > r->holds[best]) {
            best = i;
        }
    }
    return best;
}

int rs64_pacing_even_permille(const Rs64PacingStats *s) {
    unsigned long long even = 0;
    int i;

    for (i = 0; i < RS64_PACING_RATES; i++) {
        even += s->rates[i].holds[rs64_pacing_usual(&s->rates[i])];
    }
    return s->frames == 0 ? 0 : (int)(even * 1000 / s->frames);
}

static void hold(Rs64Pacing *p, Rs64PacingStats *s, long long hold_ns, long long period) {
    int refreshes = rs64_pacing_refreshes(hold_ns, period);
    Rs64PacingRate *r = rate_for(s, period);

    s->frames++;
    r->frames++;
    r->holds[refreshes < RS64_PACING_HOLDS ? refreshes : RS64_PACING_HOLDS - 1]++;
    if (p->last_period_ns != 0 && !same_rate(p->last_period_ns, period)) {
        s->rate_changes++;
        p->last_period_ns = 0;
    } else if (p->last_period_ns != 0 && p->last_hold >= 0 && p->last_hold != refreshes) {
        s->hold_changes++;
    }
    if (p->last_period_ns == 0) {
        p->last_period_ns = period;
    }
    p->last_hold = refreshes;
    if (hold_ns > s->worst_ns) {
        s->worst_ns = hold_ns;
    }
}

int rs64_pacing_frame(Rs64Pacing *p, const Rs64PacingFrame *f, long long period_ns) {
    long long period = period_ns > 0 ? period_ns : RS64_PACING_ASSUMED_NS;
    Rs64PacingStats one;
    int closed = 0;

    if (p->started && f->id == p->last_id) {
        return 0;
    }
    memset(&one, 0, sizeof(one));
    p->broken |= f->after_break;
    one.late = f->late != 0;
    if (f->shown_ns <= 0) {
        one.unseen = 1;
    } else {
        one.times[f->times] = 1;
        if (f->asked_ns > 0) {
            one.delays = 1;
            one.delay_ns = one.worst_delay_ns = f->shown_ns - f->asked_ns;
        }
        if (!p->started) {
            p->started = 1;
            p->second_ns = f->shown_ns;
        } else if (p->broken || f->times != p->last_times) {
            p->last_hold = -1;
            one.breaks = 1;
            p->second_ns += f->shown_ns - p->last_ns;
        } else {
            hold(p, &one, f->shown_ns - p->last_ns, period);
        }
        p->last_ns = f->shown_ns;
        p->last_id = f->id;
        p->last_times = f->times;
        p->broken = 0;
    }
    rs64_pacing_sum(&p->now, &one);
    rs64_pacing_sum(&p->total, &one);
    if (p->started && p->last_ns - p->second_ns >= SECOND - period / 2) {
        p->seconds[p->second_count++ % RS64_PACING_SECONDS] = p->now;
        memset(&p->now, 0, sizeof(p->now));
        p->second_ns = p->last_ns;
        closed = 1;
    }
    return closed;
}

static size_t hz(char *out, size_t size, size_t at, const char *name, long long period_ns) {
    if (at >= size) {
        return at;
    }
    if (period_ns <= 0) {
        return at + (size_t)snprintf(out + at, size - at, ", %s unknown", name);
    }
    return at + (size_t)snprintf(out + at, size - at, ", %s %.1f Hz", name, (double)SECOND / period_ns);
}

static size_t holds(char *out, size_t size, size_t at, const Rs64PacingRate *r, int name_rate) {
    int i;

    if (name_rate && r->frames != 0 && at < size) {
        at += (size_t)snprintf(out + at, size - at, " at %.0f Hz", (double)SECOND / r->period_ns);
    }
    for (i = 0; i < RS64_PACING_HOLDS && at < size; i++) {
        if (r->holds[i] != 0) {
            at += (size_t)snprintf(out + at, size - at, " %d%s:%u", i, i == RS64_PACING_HOLDS - 1 ? "+" : "", r->holds[i]);
        }
    }
    return at;
}

static void kinds(const Rs64PacingStats *s, char *out, size_t size, size_t at) {
    unsigned all = s->times[0] + s->times[1] + s->times[2];
    const char *before = " (";
    int i;

    for (i = 0; i < RS64_TIMES_KINDS && at < size; i++) {
        if (s->times[i] != 0 && s->times[i] == all) {
            at += (size_t)snprintf(out + at, size - at, " (%s", time_names[i]);
        } else if (s->times[i] != 0) {
            at += (size_t)snprintf(out + at, size - at, "%s%u %s", before, s->times[i], time_names[i]);
            before = ", ";
        }
    }
    if (at < size) {
        snprintf(out + at, size - at, all != 0 ? ")\n" : " (no times)\n");
    }
}

void rs64_pacing_format(const Rs64PacingStats *s, const char *name, long long panel_ns, long long callback_ns, char *out,
                        size_t size) {
    int even = rs64_pacing_even_permille(s);
    size_t at = (size_t)snprintf(out, size, "%s: %u frames", name, s->frames);
    int i;

    at = hz(out, size, at, "panel", panel_ns);
    at = hz(out, size, at, "callbacks", callback_ns);
    if (at < size) {
        at += (size_t)snprintf(out + at, size - at, "%s, refreshes per frame",
                               panel_ns <= 0 && callback_ns <= 0 ? ", counted as 60 Hz" : "");
    }
    for (i = 0; i < RS64_PACING_RATES; i++) {
        at = holds(out, size, at, &s->rates[i], s->rates[1].frames != 0);
    }
    if (at < size) {
        at += (size_t)snprintf(out + at, size - at, ", even %d.%d%%, hold changes %u, worst %.1f ms, late %u, delay %.1f ms worst %.1f ms",
                               even / 10, even % 10, s->hold_changes, s->worst_ns / 1e6, s->late,
                               s->delays != 0 ? (double)s->delay_ns / s->delays / 1e6 : 0.0, s->worst_delay_ns / 1e6);
    }
    if (s->unseen != 0 && at < size) {
        at += (size_t)snprintf(out + at, size - at, ", never shown %u", s->unseen);
    }
    if (s->breaks != 0 && at < size) {
        at += (size_t)snprintf(out + at, size - at, ", breaks %u", s->breaks);
    }
    if (s->rate_changes != 0 && at < size) {
        at += (size_t)snprintf(out + at, size - at, ", rate changes %u", s->rate_changes);
    }
    kinds(s, out, size, at);
}

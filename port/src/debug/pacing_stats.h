#ifndef RS64_PACING_STATS_H
#define RS64_PACING_STATS_H

#include <stddef.h>

#define RS64_PACING_HOLDS 17
#define RS64_PACING_RATES 6
#define RS64_PACING_SECONDS 60
#define RS64_PACING_SUMMARY_EVERY 10
#define RS64_PACING_ASSUMED_NS (1000000000LL / 60)

enum { RS64_TIMES_DISPLAY, RS64_TIMES_SWAP, RS64_TIMES_DRAW, RS64_TIMES_KINDS };

typedef struct {
    long long period_ns;
    unsigned frames;
    unsigned holds[RS64_PACING_HOLDS];
} Rs64PacingRate;

typedef struct {
    unsigned frames;
    Rs64PacingRate rates[RS64_PACING_RATES];
    unsigned rate_changes;
    unsigned hold_changes;
    unsigned late;
    unsigned unseen;
    unsigned breaks;
    unsigned delays;
    long long delay_ns;
    long long worst_delay_ns;
    long long worst_ns;
    unsigned times[RS64_TIMES_KINDS];
} Rs64PacingStats;

typedef struct {
    unsigned long long id;
    long long asked_ns;
    long long shown_ns;
    int late;
    int after_break;
    int times;
} Rs64PacingFrame;

typedef struct {
    Rs64PacingStats now;
    Rs64PacingStats total;
    Rs64PacingStats seconds[RS64_PACING_SECONDS];
    unsigned second_count;
    int started;
    int broken;
    int last_times;
    int last_hold;
    long long last_period_ns;
    unsigned long long last_id;
    long long last_ns;
    long long second_ns;
} Rs64Pacing;

int rs64_pacing_refreshes(long long hold_ns, long long period_ns);
int rs64_pacing_frame(Rs64Pacing *p, const Rs64PacingFrame *f, long long period_ns);
void rs64_pacing_sum(Rs64PacingStats *into, const Rs64PacingStats *from);
Rs64PacingStats rs64_pacing_last_minute(const Rs64Pacing *p);
int rs64_pacing_usual(const Rs64PacingRate *r);
int rs64_pacing_even_permille(const Rs64PacingStats *s);
void rs64_pacing_format(const Rs64PacingStats *s, const char *name, long long panel_ns, long long callback_ns, char *out,
                        size_t size);

#endif

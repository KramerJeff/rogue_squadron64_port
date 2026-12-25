#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "overlay_state.h"

void rs64_sp_wait_idle(void);

#ifdef _WIN32
#define EDGE(section_name, name) __attribute__((section(section_name), used, aligned(16))) static char name[16] = {1}
#define OVERLAY_EDGES(overlay, code)                    \
    EDGE("rs" code "d$a", overlay##_data_first);        \
    EDGE("rs" code "d$z", overlay##_data_last);         \
    EDGE("rs" code "b$a", overlay##_bss_first);         \
    EDGE("rs" code "b$z", overlay##_bss_last)

OVERLAY_EDGES(mission, "mis");
OVERLAY_EDGES(menu, "men");
OVERLAY_EDGES(cinematic, "cin");

#define RANGES(overlay)                                                                            \
    (struct overlay_ranges){ overlay##_data_first + sizeof(overlay##_data_first), overlay##_data_last, \
                             overlay##_bss_first + sizeof(overlay##_bss_first), overlay##_bss_last, NULL }
#else
extern char __start_rs64_ovl_mission_data[] __attribute__((weak));
extern char __stop_rs64_ovl_mission_data[] __attribute__((weak));
extern char __start_rs64_ovl_mission_bss[] __attribute__((weak));
extern char __stop_rs64_ovl_mission_bss[] __attribute__((weak));
extern char __start_rs64_ovl_menu_data[] __attribute__((weak));
extern char __stop_rs64_ovl_menu_data[] __attribute__((weak));
extern char __start_rs64_ovl_menu_bss[] __attribute__((weak));
extern char __stop_rs64_ovl_menu_bss[] __attribute__((weak));
extern char __start_rs64_ovl_cinematic_data[] __attribute__((weak));
extern char __stop_rs64_ovl_cinematic_data[] __attribute__((weak));
extern char __start_rs64_ovl_cinematic_bss[] __attribute__((weak));
extern char __stop_rs64_ovl_cinematic_bss[] __attribute__((weak));

#define RANGES(overlay)                                                                               \
    (struct overlay_ranges){ __start_rs64_ovl_##overlay##_data, __stop_rs64_ovl_##overlay##_data,     \
                             __start_rs64_ovl_##overlay##_bss, __stop_rs64_ovl_##overlay##_bss, NULL }
#endif

struct overlay_ranges {
    char *data;
    char *data_end;
    char *bss;
    char *bss_end;
    char *saved;
};

static struct overlay_ranges overlays[3];

static size_t span(const char *start, const char *end) {
    return start != NULL && end > start ? (size_t)(end - start) : 0;
}

void rs64_overlay_snapshot(void) {
    int i;
    overlays[0] = RANGES(mission);
    overlays[1] = RANGES(menu);
    overlays[2] = RANGES(cinematic);
    for (i = 0; i < 3; i++) {
        size_t size = span(overlays[i].data, overlays[i].data_end);
        if (size == 0) {
            continue;
        }
        overlays[i].saved = malloc(size);
        if (overlays[i].saved == NULL) {
            fprintf(stderr, "rs64: no memory for the overlay %d snapshot\n", i);
            abort();
        }
        memcpy(overlays[i].saved, overlays[i].data, size);
    }
}

void rs64_overlay_restore(int overlay) {
    struct overlay_ranges *o;
    if (overlay < 0 || overlay >= 3) {
        return;
    }
    o = &overlays[overlay];
    rs64_sp_wait_idle();
    if (o->saved != NULL) {
        memcpy(o->data, o->saved, span(o->data, o->data_end));
    }
    if (span(o->bss, o->bss_end) != 0) {
        memset(o->bss, 0, span(o->bss, o->bss_end));
    }
}

#include "dome.h"

#include <math.h>
#include <stddef.h>

#define SHOWN 32
#define PICTURES 2

typedef struct {
    const void *mesh;
    u32 picture;
    Rs64Dome dome;
} Shown;

static Shown shown[SHOWN];
static u32 newest;
static u32 picture = PICTURES;
static int wanted;
static int domes_on;
static int hidden;
static float later;

void rs64_domes_set(int on) {
    __atomic_store_n(&wanted, on, __ATOMIC_RELAXED);
}

void rs64_domes_latch(void) {
    domes_on = __atomic_load_n(&wanted, __ATOMIC_RELAXED);
    picture++;
}

void rs64_domes_view(int on, float more) {
    __atomic_store_n(&hidden, !on, __ATOMIC_RELAXED);
    __atomic_store(&later, &more, __ATOMIC_RELAXED);
}

void rs64_dome_show(const void *mesh, float clock, float up) {
    Shown *s;
    float more;

    __atomic_load(&later, &more, __ATOMIC_RELAXED);
    newest = (newest + 1) % SHOWN;
    s = &shown[newest];
    s->mesh = mesh;
    s->picture = picture;
    s->dome.clock = clock + more;
    s->dome.up = up < 0.0f ? 0.0f : up > 1.0f ? 1.0f : up;
    s->dome.hits = 0;
}

void rs64_dome_hit(const short *way, float age, int green) {
    Rs64Dome *d = &shown[newest].dome;
    Rs64DomeHit *h;
    float length = sqrtf((float)(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]));

    if (d->hits == RS64_DOME_HITS || length == 0.0f) {
        return;
    }
    h = &d->hit[d->hits++];
    h->way[0] = way[0] / length;
    h->way[1] = -way[1] / length;
    h->way[2] = way[2] / length;
    h->age = age;
    h->green = green;
}

int rs64_dome_words(const void *mesh, int hide, u32 *out) {
    u32 i;

    if (!domes_on || mesh == NULL || __atomic_load_n(&hidden, __ATOMIC_RELAXED)) {
        return 0;
    }
    for (i = 0; i < SHOWN; i++) {
        u32 at = (newest + SHOWN - i) % SHOWN;

        if (shown[at].mesh == mesh) {
            if (picture - shown[at].picture >= PICTURES) {
                return 0;
            }
            out[0] = RS64_DOME_FLAG | at | (hide ? RS64_WHOLE_HIDE : 0);
            out[1] = 0;
            return 1;
        }
    }
    return 0;
}

const Rs64Dome *rs64_dome_view(u32 word) {
    u32 at = word & ~RS64_DOME_FLAG;

    return (word & RS64_DOME_FLAG) && at < SHOWN ? &shown[at].dome : NULL;
}

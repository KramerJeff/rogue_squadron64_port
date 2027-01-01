#include "new_people.h"

#include <math.h>
#include <string.h>

#include "rs64_game_prelude.h"
#include "common.h"
#include "hob.h"
#include "main/animation_phase_pools.h"
#include "model_book.h"

#define LOADED 16
#define ENTRIES 0x200
#define PEOPLE 256
#define RUN_POSES 20
#define SHOOT_POSES 30
#define PICTURE_SCALE (1.0f / 16384.0f)
#define APART 0.618034f
#define VIEW_SPEED 5.3f
#define VIEW_SHOT 2.08f

typedef struct {
    const char *object;
    u8 kind, shoots;
} Card;

typedef struct {
    const char *const *looks;
    u32 count;
} Kind;

typedef struct {
    const struct meshdef1 *mesh;
    const Card *card;
    u32 tint;
} Loaded;

typedef struct {
    const void *node;
    u32 seen, model;
    float stride, run, x, z;
    u8 kind;
} Person;

typedef struct {
    u32 model, tint, pose;
} Shown;

static const char *const troopers[] = {"trooper"};
static const char *const civilians[] = {"civil.traveller", "civil.woman", "civil.mechanic", "civil.townsman", "civil.trader", "civil.farmer"};
static const char *const pilots[] = {"pilot.dark", "pilot.fair", "pilot.liner", "pilot.woman", "pilot.crop"};
static const Kind kinds[] = {{troopers, 1}, {civilians, 6}, {pilots, 5}};
static const Card cards[] = {{"gt_strun", 0, 0}, {"gt_stsht", 0, 1}, {"gt_civrun", 1, 0}, {"gt_rprun", 2, 0}};

extern u16 gGroundTroopAnimSlots[8];
extern const u8 rs64_people_file[] __attribute__((visibility("hidden")));

static Rs64ModelBook book = {rs64_people_file, PICTURE_SCALE, 0, {{0}}, 0};
static Loaded loaded[LOADED];
static u32 loaded_count;
static Person people[PEOPLE];
static u32 met[sizeof(kinds) / sizeof(kinds[0])];
static u32 clock_now;
static Shown now;
static Rs64PeopleView view;
static int viewed;
static Shown shown[2][ENTRIES];

static const Card *card_of(const char *object) {
    u32 i;

    for (i = 0; i < sizeof(cards) / sizeof(cards[0]); i++) {
        if (strncmp(cards[i].object, object, RS64_BOOK_NAME) == 0) {
            return &cards[i];
        }
    }
    return NULL;
}

void rs64_people_loaded(const struct object_entry *objects, u32 count) {
    u32 i;

    for (i = 0; i < count; i++) {
        const struct meshdef1_prelude *list = objects[i].offs.hdr.meshdef1_prelude_offsets[0];
        const Card *card = list == NULL ? NULL : card_of(objects[i].object_name);

        if (card != NULL && list->meshdef1_offsets_mostly[0] != NULL && loaded_count < LOADED) {
            loaded[loaded_count++] = (Loaded){list->meshdef1_offsets_mostly[0], card, 0};
        }
    }
}

void rs64_people_forget(const void *from, unsigned int size) {
    u32 before = loaded_count;
    u32 i = 0;

    while (i < loaded_count) {
        if ((uintptr_t)loaded[i].mesh - (uintptr_t)from < size) {
            loaded[i] = loaded[--loaded_count];
        } else {
            i++;
        }
    }
    if (before != 0 && loaded_count == 0) {
        memset(people, 0, sizeof(people));
        memset(met, 0, sizeof(met));
        memset(shown, 0, sizeof(shown));
        memset(&now, 0, sizeof(now));
    }
}

static int wanted(void) {
    return rs64_people_on() && loaded_count != 0 && !view.hidden;
}

int rs64_people_lit(void) {
    return wanted();
}

void rs64_people_view(const Rs64PeopleView *asked) {
    view = *asked;
    viewed = 1;
}

const char *rs64_people_name(u32 model) {
    return rs64_book_name(&book, model);
}

static float stride_of(const char *name) {
    return (float)rs64_book_height(&book, rs64_book_find(&book, name)) / 256.0f;
}

float rs64_people_stride(u32 model) {
    const char *name = rs64_people_name(model);

    return name == NULL ? 0.0f : stride_of(name);
}

static u32 tint_of(Loaded *l) {
    u8 most[4] = {0, 0, 0, 255};

    if (l->tint == 0) {
        rs64_mesh_brightest(l->mesh, most);
        memcpy(&l->tint, most, sizeof(l->tint));
    }
    return l->tint;
}

static u32 model_called(const char *name) {
    return rs64_book_model(&book, rs64_book_find(&book, name), 1.0f);
}

static Person *person_of(const void *node, const float *at, u8 kind) {
    Person *oldest = people;
    const char *name;
    u32 number;
    u32 i;

    for (i = 0; i < PEOPLE; i++) {
        if (people[i].node == node && people[i].kind == kind) {
            return &people[i];
        }
        oldest = people[i].seen < oldest->seen ? &people[i] : oldest;
    }
    number = met[kind]++;
    name = kinds[kind].looks[number % kinds[kind].count];
    *oldest = (Person){node, 0, model_called(name), stride_of(name),
                       fmodf((float)number * APART, 1.0f), at[0], at[2], kind};
    return oldest;
}

static u32 pose_in(float phase, u32 poses) {
    u32 pose = (u32)(phase * (float)poses);

    return pose < poses ? pose : poses - 1;
}

void rs64_people_object(const void *object) {
    const struct meshdef0_inner *node = object;
    const struct meshdef1 *mesh = node->meshdef1_pointer;
    const float *at = node->mtx[3];
    Loaded *l = NULL;
    Person *p;
    float size;
    float shot;
    u32 i;

    now.model = 0;
    if (!wanted() || mesh == NULL) {
        return;
    }
    for (i = 0; i < loaded_count && l == NULL; i++) {
        l = loaded[i].mesh == mesh || loaded[i].mesh == mesh->sourceMesh ? &loaded[i] : NULL;
    }
    if (l == NULL) {
        return;
    }
    p = person_of(node, at, l->card->kind);
    size = sqrtf(node->mtx[0][0] * node->mtx[0][0] + node->mtx[0][1] * node->mtx[0][1] + node->mtx[0][2] * node->mtx[0][2]);
    if (size > 0.0f) {
        p->run = fmodf(p->run + hypotf(at[0] - p->x, at[2] - p->z) / size / p->stride, 1.0f);
    }
    p->x = at[0];
    p->z = at[2];
    p->seen = ++clock_now;
    shot = getPoolEntryPhase(gGroundTroopAnimSlots[1]);
    now = (Shown){p->model, tint_of(l), l->card->shoots ? RUN_POSES + pose_in(shot, SHOOT_POSES) : pose_in(p->run, RUN_POSES)};
    if (viewed) {
        const Kind *kind = &kinds[l->card->kind];

        now.model = model_called(kind->looks[(u32)view.look % kind->count]);
        now.pose = view.shoots ? RUN_POSES + pose_in(fmodf(view.later / VIEW_SHOT, 1.0f), SHOOT_POSES) : pose_in(fmodf(view.later * VIEW_SPEED / p->stride, 1.0f), RUN_POSES);
    }
}

void rs64_people_drawn(int first, int last, int first_sorted, int last_sorted) {
    int i;

    for (i = first < 0 ? 0 : first; i < last && i < ENTRIES; i++) {
        shown[0][i] = now;
    }
    for (i = first_sorted < 0 ? 0 : first_sorted; i < last_sorted && i < ENTRIES; i++) {
        shown[1][i] = now;
    }
}

int rs64_people_words(int sorted, int index, int hide, u32 *out) {
    const Shown *s = &shown[sorted][index >= 0 && index < ENTRIES ? index : 0];

    if (index < 0 || index >= ENTRIES || s->model == 0 || !wanted()) {
        return 0;
    }
    out[0] = s->model | (hide ? RS64_WHOLE_HIDE : 0);
    out[1] = s->tint;
    out[2] = s->pose;
    return 1;
}

#include "static_model.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    u32 model;
    u16 serial;
    u8 removed;
    void *storage;
    Rs64ModelShape shape;
} Slot;

#define LAST_SERIAL ((1u << 24) / RS64_MODELS - 1)

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Slot slots[RS64_MODELS];
static int path_on;
static u32 found_count;
static Rs64ModelPicture pictures[RS64_MODEL_PICTURES];
static u32 picture_count;

void rs64_models_set(int on) {
    __atomic_store_n(&path_on, on, __ATOMIC_RELAXED);
}

int rs64_models_on(void) {
    return __atomic_load_n(&path_on, __ATOMIC_RELAXED);
}

static int sound(const Rs64ModelShape *s) {
    u32 i;

    if (s->vertex_count == 0 || s->vertex_count > RS64_MODEL_VERTICES || s->group_count == 0 ||
        s->group_count > RS64_MODEL_GROUPS) {
        return 0;
    }
    for (i = 0; i < s->group_count; i++) {
        const Rs64ModelGroup *g = &s->groups[i];
        if (g->index_count == 0 || g->index_count % 3 != 0 || g->index_count > s->index_count ||
            g->first_index > s->index_count - g->index_count) {
            return 0;
        }
    }
    for (i = 0; i < s->index_count; i++) {
        if (s->indices[i] >= s->vertex_count) {
            return 0;
        }
    }
    return 1;
}

static int copy_shape(Slot *slot, const Rs64ModelShape *s) {
    size_t vertices = s->vertex_count * sizeof(*s->vertices);
    size_t groups = s->group_count * sizeof(*s->groups);
    size_t indices = s->index_count * sizeof(*s->indices);
    u8 *to = malloc(vertices + groups + indices);

    if (to == NULL) {
        return 0;
    }
    memcpy(to, s->vertices, vertices);
    memcpy(to + vertices, s->groups, groups);
    memcpy(to + vertices + groups, s->indices, indices);
    slot->storage = to;
    slot->shape = *s;
    slot->shape.vertices = (const Rs64ModelVertex *)to;
    slot->shape.groups = (const Rs64ModelGroup *)(to + vertices);
    slot->shape.indices = (const u16 *)(to + vertices + groups);
    return 1;
}

static Slot *room(void) {
    Slot *oldest = NULL;
    u32 i;

    for (i = 0; i < RS64_MODELS; i++) {
        if (slots[i].model == 0) {
            return &slots[i];
        }
        if (slots[i].removed && oldest == NULL) {
            oldest = &slots[i];
        }
    }
    return oldest;
}

static void empty(Slot *slot) {
    free(slot->storage);
    slot->storage = NULL;
    slot->model = 0;
    slot->removed = 0;
}

u32 rs64_model_add(const Rs64ModelShape *shape) {
    u32 model = 0;
    Slot *slot;

    if (!sound(shape)) {
        return 0;
    }
    pthread_mutex_lock(&lock);
    slot = room();
    if (slot != NULL) {
        empty(slot);
        if (copy_shape(slot, shape)) {
            slot->serial = slot->serial == LAST_SERIAL ? 1 : slot->serial + 1;
            model = (u32)slot->serial * RS64_MODELS + (u32)(slot - slots);
            slot->model = model;
        }
    }
    pthread_mutex_unlock(&lock);
    return model;
}

static Slot *slot_of(u32 model) {
    Slot *slot = &slots[model % RS64_MODELS];

    return model != 0 && slot->model == model ? slot : NULL;
}

void rs64_model_remove(u32 model) {
    Slot *slot;

    pthread_mutex_lock(&lock);
    slot = slot_of(model);
    if (slot != NULL) {
        slot->removed = 1;
    }
    pthread_mutex_unlock(&lock);
}

int rs64_model_removed(u32 model) {
    const Slot *slot;
    int removed;

    pthread_mutex_lock(&lock);
    slot = slot_of(model);
    removed = slot == NULL || slot->removed;
    pthread_mutex_unlock(&lock);
    return removed;
}

void rs64_model_finish(u32 model) {
    Slot *slot;

    pthread_mutex_lock(&lock);
    slot = slot_of(model);
    if (slot != NULL && slot->removed) {
        empty(slot);
    }
    pthread_mutex_unlock(&lock);
}

u32 rs64_model_mark(u32 model, u32 group) {
    const Slot *slot;
    u32 mark = 0;

    if (!rs64_models_on()) {
        return 0;
    }
    pthread_mutex_lock(&lock);
    slot = slot_of(model);
    if (slot != NULL && !slot->removed && group < slot->shape.group_count) {
        mark = model << 8 | group;
    }
    pthread_mutex_unlock(&lock);
    return mark;
}

int rs64_model_find(u32 mark, u32 *model, Rs64ModelGroup *group) {
    const Slot *slot;
    int found;

    pthread_mutex_lock(&lock);
    slot = slot_of(mark >> 8);
    found = slot != NULL && !slot->removed && (mark & 0xFF) < slot->shape.group_count;
    if (found) {
        found_count++;
        *model = slot->model;
        *group = slot->shape.groups[mark & 0xFF];
    }
    pthread_mutex_unlock(&lock);
    return found;
}

const Rs64ModelShape *rs64_model_lock(u32 model) {
    const Slot *slot;

    pthread_mutex_lock(&lock);
    slot = slot_of(model);
    if (slot == NULL) {
        pthread_mutex_unlock(&lock);
        return NULL;
    }
    return &slot->shape;
}

void rs64_model_unlock(void) {
    pthread_mutex_unlock(&lock);
}

u32 rs64_models_found(void) {
    u32 count;

    pthread_mutex_lock(&lock);
    count = found_count;
    pthread_mutex_unlock(&lock);
    return count;
}

u32 rs64_model_picture_add(const Rs64ModelPicture *picture) {
    u32 count = __atomic_load_n(&picture_count, __ATOMIC_RELAXED);

    if (count == RS64_MODEL_PICTURES) {
        return 0;
    }
    pictures[count] = *picture;
    __atomic_store_n(&picture_count, count + 1, __ATOMIC_RELEASE);
    return count + 1;
}

const Rs64ModelPicture *rs64_model_picture(u32 number) {
    return number != 0 && number <= __atomic_load_n(&picture_count, __ATOMIC_ACQUIRE) ? &pictures[number - 1] : NULL;
}

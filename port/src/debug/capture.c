#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../audio/swap.h"
#include "capture.h"

extern void (*rs64_audio_task_hook)(OSTask *task);

static RS64CaptureLister capture_lister;
static void (*capture_previous)(OSTask *task);
static char capture_dir[512];
static u32 capture_index;

void rs64_capture_add(RS64CaptureList *list, const void *data, u32 size, u32 kind) {
    RS64CaptureRegion *r;
    if (list->count >= RS64_CAPTURE_MAX_REGIONS || data == NULL || size == 0) {
        return;
    }
    r = &list->regions[list->count++];
    r->data = data;
    r->size = size;
    r->kind = kind;
}

static int swap_kind(u32 kind) {
    switch (kind) {
    case RS64_CAPTURE_U16:
    case RS64_CAPTURE_S16:
        return RS64_SWAP_HALVES;
    case RS64_CAPTURE_TASK_BLOCKS:
        return RS64_SWAP_BLOCKS;
    case RS64_CAPTURE_ECHO:
        return RS64_SWAP_ECHO;
    }
    return RS64_SWAP_RAW;
}

static void put_u32(u8 *dst, u32 v) {
    dst[0] = (u8)(v >> 24);
    dst[1] = (u8)(v >> 16);
    dst[2] = (u8)(v >> 8);
    dst[3] = (u8)v;
}

static u32 addr32(const void *p) {
    return (u32)(uintptr_t)p;
}

static u8 *capture_image(const OSTask *task, const RS64CaptureList *list, size_t *size) {
    u32 fields[16];
    size_t total = 8 + 16 * 4 + 4;
    size_t at;
    u8 *out;
    u32 i;
    for (i = 0; i < list->count; i++) {
        total += 8 + list->regions[i].size;
    }
    out = malloc(total);
    if (out == NULL) {
        return NULL;
    }
    fields[0] = task->t.type;
    fields[1] = task->t.flags;
    fields[2] = addr32(task->t.ucode_boot);
    fields[3] = task->t.ucode_boot_size;
    fields[4] = addr32(task->t.ucode);
    fields[5] = task->t.ucode_size;
    fields[6] = addr32(task->t.ucode_data);
    fields[7] = task->t.ucode_data_size;
    fields[8] = addr32(task->t.dram_stack);
    fields[9] = task->t.dram_stack_size;
    fields[10] = addr32(task->t.output_buff);
    fields[11] = addr32(task->t.output_buff_size);
    fields[12] = addr32(task->t.data_ptr);
    fields[13] = task->t.data_size;
    fields[14] = addr32(task->t.yield_data_ptr);
    fields[15] = task->t.yield_data_size;
    memcpy(out, "RS64AUD1", 8);
    at = 8;
    for (i = 0; i < 16; i++) {
        put_u32(out + at, fields[i]);
        at += 4;
    }
    put_u32(out + at, list->count);
    at += 4;
    for (i = 0; i < list->count; i++) {
        const RS64CaptureRegion *r = &list->regions[i];
        put_u32(out + at, addr32(r->data));
        put_u32(out + at + 4, r->size);
        rs64_swap_to_be(out + at + 8, r->data, r->size, swap_kind(r->kind));
        at += 8 + r->size;
    }
    *size = total;
    return out;
}

static int write_file(const char *path, const u8 *bytes, size_t size) {
    FILE *f = fopen(path, "wb");
    int err = 0;
    if (f == NULL) {
        return -1;
    }
    if (fwrite(bytes, 1, size, f) != size) {
        err = -1;
    }
    if (fclose(f) != 0) {
        err = -1;
    }
    return err;
}

int rs64_capture_write(const char *path, const OSTask *task, const RS64CaptureList *list) {
    size_t size = 0;
    u8 *bytes = capture_image(task, list, &size);
    int err;
    if (bytes == NULL) {
        return -1;
    }
    err = write_file(path, bytes, size);
    free(bytes);
    return err;
}

typedef struct PendingFile {
    struct PendingFile *next;
    u32 index;
    size_t size;
    u8 *bytes;
} PendingFile;

static pthread_mutex_t pending_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t pending_cond = PTHREAD_COND_INITIALIZER;
static PendingFile *pending_head;
static PendingFile *pending_tail;
static int writer_busy;
static int writer_started;
static int capture_closed;

static void *writer_main(void *arg) {
    char path[600];
    for (;;) {
        PendingFile *p;
        pthread_mutex_lock(&pending_lock);
        while (pending_head == NULL) {
            writer_busy = 0;
            pthread_cond_broadcast(&pending_cond);
            pthread_cond_wait(&pending_cond, &pending_lock);
        }
        p = pending_head;
        pending_head = p->next;
        if (pending_head == NULL) {
            pending_tail = NULL;
        }
        writer_busy = 1;
        pthread_mutex_unlock(&pending_lock);
        snprintf(path, sizeof(path), "%s/task_%05u.bin", capture_dir, p->index);
        if (write_file(path, p->bytes, p->size) != 0) {
            fprintf(stderr, "audio capture: cannot write %s\n", path);
        }
        free(p->bytes);
        free(p);
    }
    return NULL;
}

static void start_writer(void) {
    pthread_t t;
    if (writer_started) {
        return;
    }
    if (pthread_create(&t, NULL, writer_main, NULL) == 0) {
        pthread_detach(t);
        writer_started = 1;
    }
}

void rs64_audio_capture_flush(void) {
    pthread_mutex_lock(&pending_lock);
    while (writer_started && (pending_head != NULL || writer_busy)) {
        pthread_cond_wait(&pending_cond, &pending_lock);
    }
    pthread_mutex_unlock(&pending_lock);
}

static void finish_capture(void) {
    pthread_mutex_lock(&pending_lock);
    capture_closed = 1;
    pthread_mutex_unlock(&pending_lock);
    rs64_audio_capture_flush();
}

static int queue_file(PendingFile *p) {
    int accepted;
    pthread_mutex_lock(&pending_lock);
    accepted = !capture_closed;
    if (accepted) {
        if (pending_tail != NULL) {
            pending_tail->next = p;
        } else {
            pending_head = p;
        }
        pending_tail = p;
        writer_busy = 1;
        pthread_cond_broadcast(&pending_cond);
    }
    pthread_mutex_unlock(&pending_lock);
    return accepted;
}

static void capture_hook(OSTask *task) {
    RS64CaptureList list;
    PendingFile *p = malloc(sizeof(PendingFile));
    list.count = 0;
    capture_lister(task, &list);
    if (p != NULL) {
        p->next = NULL;
        p->index = capture_index;
        p->bytes = capture_image(task, &list, &p->size);
    }
    if (p == NULL || p->bytes == NULL) {
        fprintf(stderr, "audio capture: out of memory at task %u\n", capture_index);
        free(p);
    } else if (!queue_file(p)) {
        free(p->bytes);
        free(p);
    }
    capture_index++;
    if (capture_previous != NULL) {
        capture_previous(task);
    }
}

void rs64_audio_capture_install(RS64CaptureLister lister) {
    const char *dir = getenv("RS64_AUDIO_CAPTURE");
    if (dir == NULL || dir[0] == '\0' || rs64_audio_task_hook == capture_hook) {
        return;
    }
    snprintf(capture_dir, sizeof(capture_dir), "%s", dir);
    mkdir(capture_dir, 0777);
    capture_lister = lister;
    capture_index = 0;
    capture_previous = rs64_audio_task_hook;
    rs64_audio_task_hook = capture_hook;
    start_writer();
    atexit(finish_capture);
}

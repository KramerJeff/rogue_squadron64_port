#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <PR/mbi.h>
#include "../src/debug/capture.h"
#include "../src/audio/musyx_frame.h"

void (*rs64_audio_task_hook)(OSTask *task);

#include "rs64_test.h"
#include "fixtures.h"

static RS64TaskBlock blocks[2];
static RS64Echo echo;
static s16 pcm[4] = {0x1234, -2, 0x7FFF, -0x8000};
static u8 raw[6] = {1, 2, 3, 4, 5, 6};
static OSTask task;

static void fill(void) {
    RS64VoiceRecord *r;
    memset(blocks, 0, sizeof(blocks));
    blocks[0].count = 2;
    blocks[0].echoPos = -3;
    blocks[0].mask = 0x80000001u;
    blocks[0].state = 0x10203040u;
    blocks[0].echo = 0x50607080u;
    r = &blocks[0].records[0];
    r->vol[0] = 0x11223344;
    r->volStep[3] = -1;
    r->frac = 0xABCD;
    r->pitch = 0x1000;
    r->rangeA.addr0 = 0xB0001000u;
    r->rangeA.len0 = 0x28;
    r->blocksA = 3;
    r->offA = 7;
    r->source.addr = 0x10002000u;
    r->out = 0x10003000u;
    r->phase = 0x4321;
    r = &blocks[0].records[1];
    r->blocksA = 0;
    r->source.len[0] = 0x0102;
    r->source.len[1] = 0x0304;
    blocks[1].count = 0;
    blocks[1].mask = 7;
    memset(&echo, 0, sizeof(echo));
    echo.buf = 0x10004000u;
    echo.size = 0xC0;
    echo.taps = 2;
    echo.feedback = 0x4000;
    echo.delay[1] = 0x12345678u;
    echo.gain[7] = 0xBEEF;
    echo.filter[3] = 0x7FFF;
    memset(&task, 0, sizeof(task));
    task.t.type = M_AUDTASK;
    task.t.ucode_size = 0x1000;
    task.t.ucode_data_size = 0x800;
    task.t.data_ptr = (u64 *)blocks;
    task.t.data_size = 2;
}

static void list_regions(const OSTask *t, RS64CaptureList *list) {
    rs64_capture_add(list, t->t.data_ptr, t->t.data_size * RS64_TASK_BLOCK_SIZE, RS64_CAPTURE_TASK_BLOCKS);
    rs64_capture_add(list, &echo, sizeof(echo), RS64_CAPTURE_ECHO);
    rs64_capture_add(list, pcm, sizeof(pcm), RS64_CAPTURE_S16);
    rs64_capture_add(list, raw, sizeof(raw), RS64_CAPTURE_RAW);
}

static void check_file(const char *path) {
    long size = 0;
    u8 *d = slurp(path, &size);
    const u8 *p;
    const u8 *rec;
    CHECK(d != NULL);
    if (d == NULL) {
        return;
    }
    CHECK(size == (long)(sizeof(RS64AudioCaptureHeader) + 4 * 8 + 2 * RS64_TASK_BLOCK_SIZE + sizeof(echo) +
                         sizeof(pcm) + sizeof(raw)));
    CHECK(memcmp(d, "RS64AUD1", 8) == 0);
    CHECK(be32(d + 8) == M_AUDTASK);
    CHECK(be32(d + 8 + 5 * 4) == 0x1000);
    CHECK(be32(d + 8 + 7 * 4) == 0x800);
    CHECK(be32(d + 8 + 12 * 4) == (u32)(uintptr_t)blocks);
    CHECK(be32(d + 8 + 13 * 4) == 2);
    CHECK(be32(d + 8 + 16 * 4) == 4);
    p = d + sizeof(RS64AudioCaptureHeader);
    CHECK(be32(p) == (u32)(uintptr_t)blocks);
    CHECK(be32(p + 4) == 2 * RS64_TASK_BLOCK_SIZE);
    p += 8;
    CHECK(be16(p) == 2);
    CHECK(be16(p + 2) == 0xFFFD);
    CHECK(be32(p + 4) == 0x80000001u);
    CHECK(be32(p + 8) == 0x10203040u);
    CHECK(be32(p + 0xC) == 0x50607080u);
    rec = p + 0x10;
    CHECK(be32(rec) == 0x11223344u);
    CHECK(be32(rec + 0x1C) == 0xFFFFFFFFu);
    CHECK(be16(rec + 0x20) == 0xABCD);
    CHECK(be16(rec + 0x22) == 0x1000);
    CHECK(be32(rec + 0x24) == 0xB0001000u);
    CHECK(be16(rec + 0x2C) == 0x28);
    CHECK(rec[0x3C] == 3);
    CHECK(rec[0x3E] == 7);
    CHECK(be32(rec + 0x40) == 0x10002000u);
    CHECK(be32(rec + 0x44) == 0x10003000u);
    CHECK(be16(rec + 0x4C) == 0x4321);
    rec += 0x50;
    CHECK(be16(rec + 0x40) == 0x0102);
    CHECK(be16(rec + 0x42) == 0x0304);
    CHECK(be32(p + RS64_TASK_BLOCK_SIZE + 4) == 7);
    p += 2 * RS64_TASK_BLOCK_SIZE;
    CHECK(be32(p) == (u32)(uintptr_t)&echo);
    CHECK(be32(p + 4) == sizeof(echo));
    p += 8;
    CHECK(be32(p) == 0x10004000u);
    CHECK(be32(p + 4) == 0xC0);
    CHECK(be16(p + 8) == 2);
    CHECK(be16(p + 0xA) == 0x4000);
    CHECK(be32(p + 0x10) == 0x12345678u);
    CHECK(be16(p + 0x3A) == 0xBEEF);
    CHECK(be16(p + 0x46) == 0x7FFF);
    p += sizeof(echo);
    CHECK(be32(p + 4) == sizeof(pcm));
    p += 8;
    CHECK(be16(p) == 0x1234);
    CHECK(be16(p + 2) == 0xFFFE);
    CHECK(be16(p + 4) == 0x7FFF);
    CHECK(be16(p + 6) == 0x8000);
    p += sizeof(pcm);
    CHECK(be32(p + 4) == sizeof(raw));
    CHECK(memcmp(p + 8, raw, sizeof(raw)) == 0);
    free(d);
}

static int previous_calls;

static void previous_hook(OSTask *t) {
    previous_calls++;
}

static void late_task(void) {
    rs64_audio_task_hook(&task);
    rs64_audio_capture_flush();
}

static void capture_and_exit(const char *dir) {
    atexit(late_task);
    rs64_audio_task_hook = NULL;
    setenv("RS64_AUDIO_CAPTURE", dir, 1);
    rs64_audio_capture_install(list_regions);
    rs64_audio_task_hook(&task);
    rs64_audio_capture_flush();
    rs64_audio_task_hook(&task);
    exit(0);
}

TEST(task_after_exit_flush_writes_no_file) {
    char dir[] = "/tmp/rs64_capture_XXXXXX";
    char path[256];
    int status = -1;
    pid_t pid;
    fill();
    if (!check(mkdtemp(dir) != NULL, "mkdtemp")) {
        return;
    }
    fflush(NULL);
    pid = fork();
    if (pid == 0) {
        capture_and_exit(dir);
    }
    CHECK(pid > 0 && waitpid(pid, &status, 0) == pid);
    CHECK(status == 0);
    snprintf(path, sizeof(path), "%s/task_00000.bin", dir);
    check_file(path);
    unlink(path);
    snprintf(path, sizeof(path), "%s/task_00001.bin", dir);
    check_file(path);
    unlink(path);
    snprintf(path, sizeof(path), "%s/task_00002.bin", dir);
    CHECK(access(path, F_OK) != 0);
    unlink(path);
    rmdir(dir);
}

TEST(capture_writes_one_file_per_task) {
    char dir[] = "/tmp/rs64_capture_XXXXXX";
    char path[256];
    RS64CaptureList list;
    u8 saved[sizeof(raw)];
    fill();
    if (!check(mkdtemp(dir) != NULL, "mkdtemp")) {
        return;
    }
    snprintf(path, sizeof(path), "%s/direct.bin", dir);
    list.count = 0;
    list_regions(&task, &list);
    CHECK(list.count == 4);
    CHECK(rs64_capture_write(path, &task, &list) == 0);
    check_file(path);
    unlink(path);
    rs64_audio_task_hook = previous_hook;
    setenv("RS64_AUDIO_CAPTURE", dir, 1);
    rs64_audio_capture_install(list_regions);
    CHECK(rs64_audio_task_hook != previous_hook);
    if (rs64_audio_task_hook != NULL) {
        rs64_audio_task_hook(&task);
        rs64_audio_task_hook(&task);
    }
    CHECK(previous_calls == 2);
    memcpy(saved, raw, sizeof(raw));
    memset(raw, 0xEE, sizeof(raw));
    rs64_audio_capture_flush();
    memcpy(raw, saved, sizeof(raw));
    snprintf(path, sizeof(path), "%s/task_00000.bin", dir);
    check_file(path);
    unlink(path);
    snprintf(path, sizeof(path), "%s/task_00001.bin", dir);
    check_file(path);
    unlink(path);
    rmdir(dir);
    if (failures == 0) {
        printf("audio capture ok\n");
    }
}

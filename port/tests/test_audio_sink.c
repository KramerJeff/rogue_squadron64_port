#include "PR/ultratypes.h"
#include <PR/os_ai.h>
#include <PR/os_message.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/audio/sink.h"
#include "../src/os/os_internal.h"

static OSMesgQueue queue;
static OSMesg queue_buf[8];
static u8 samples[0x300];
static char path[512];

static void dump_written_without_close(void) {
    OSMesg m;
    int i;
    for (i = 0; i < 0x300; i++) {
        samples[i] = (u8)(i * 7);
    }
    if (rs64_audio_sink_open(RS64_SINK_NULL, path) != 0) {
        exit(2);
    }
    osCreateMesgQueue(&queue, queue_buf, 8);
    osSetEventMesg(OS_EVENT_AI, &queue, (OSMesg)1);
    osAiSetFrequency(22050);
    osAiSetNextBuffer(samples, 0x300);
    osAiSetNextBuffer(samples, 0x300);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    _exit(rs64_audio_sink_written() == 2 * 0x300 ? 0 : 3);
}

int main(void) {
    pid_t pid;
    int status;
    unsigned char back[64];
    FILE *f;
    long size;
    int fd;

    snprintf(path, sizeof(path), "%s/rs64_sink_XXXXXX", getenv("TMPDIR") != NULL ? getenv("TMPDIR") : "/tmp");
    fd = mkstemp(path);
    if (fd < 0) {
        return 1;
    }
    close(fd);
    pid = fork();
    if (pid == 0) {
        alarm(5);
        rs64_os_run(dump_written_without_close);
        _exit(5);
    }
    waitpid(pid, &status, 0);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 1;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fread(back, 1, sizeof(back), f) != sizeof(back)) {
        size = -1;
    }
    fclose(f);
    remove(path);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || size != 44 + 2 * 0x300 ||
        back[40] != 0x00 || back[41] != 0x06 || back[44] != 7 || back[45] != 0) {
        fprintf(stderr, "FAIL dump_written_without_close (status 0x%x size %ld)\n", status, size);
        return 1;
    }
    return 0;
}

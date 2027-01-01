#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "run_log.h"

int rs64_run_log_open(const char *dir) {
    char last[1024];
    char previous[1024];
    int fd;

    if (mkdir(dir, 0700) != 0 && errno != EEXIST) {
        return -1;
    }
    if (snprintf(last, sizeof(last), "%s/last_run.log", dir) >= (int)sizeof(last) ||
        snprintf(previous, sizeof(previous), "%s/previous_run.log", dir) >= (int)sizeof(previous)) {
        return -1;
    }
    if (rename(last, previous) != 0 && errno != ENOENT) {
        return -1;
    }
    fd = open(last, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0600);
    if (fd < 0) {
        return -1;
    }
    fflush(stderr);
    if (dup2(fd, 2) < 0) {
        close(fd);
        return -1;
    }
    if (fileno(stderr) != 2 && fileno(stderr) != fd && dup2(fd, fileno(stderr)) < 0) {
        close(fd);
        return -1;
    }
    if (fd != 2 && fd != fileno(stderr)) {
        close(fd);
    }
    return 0;
}

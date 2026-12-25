#ifndef RS64_WINDOWS_EXECINFO_H
#define RS64_WINDOWS_EXECINFO_H

int backtrace(void **frames, int size);
void backtrace_symbols_fd(void *const *frames, int size, int fd);

#endif

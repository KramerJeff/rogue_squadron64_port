#ifndef RS64_ASSETS_TRACE_H
#define RS64_ASSETS_TRACE_H

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../byte_order.h"

static inline int asset_tracing(void) {
    return getenv("RS64_ASSET_TRACE") != NULL;
}

__attribute__((format(printf, 1, 2))) static inline void asset_trace(const char *fmt, ...) {
    va_list args;
    if (!asset_tracing()) {
        return;
    }
    fputs("asset: ", stderr);
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
}

#endif

#ifndef RS64_HOST_MEMORY_H
#define RS64_HOST_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#define RS64_LOW_START 0x10000ULL
#define RS64_LOW_END 0x100000000ULL

void *rs64_host_map(uintptr_t at, size_t size);
void rs64_host_unmap(void *p, size_t size);
int rs64_host_image_bounds(uintptr_t self, uintptr_t *first, uintptr_t *last);
void rs64_warn_if_aliased(unsigned long long lo, unsigned long long hi);

#endif

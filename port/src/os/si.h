#ifndef RS64_SI_H
#define RS64_SI_H

#include "PR/ultratypes.h"
#pragma push_macro("errno")
#undef errno
#include <PR/os_cont.h>
#pragma pop_macro("errno")

extern void (*rs64_cont_read_hook)(OSContPad *pad);
extern void (*rs64_cont_consume_hook)(void);
extern int (*rs64_cont_fresh_hook)(OSContPad *pad);
void rs64_cont_consumed(void);
void rs64_cont_fresh(void *pad);

#endif

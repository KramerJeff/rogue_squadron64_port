#ifndef RS64_INPUT_SCRIPT_H
#define RS64_INPUT_SCRIPT_H

#include "PR/ultratypes.h"
#pragma push_macro("errno")
#undef errno
#include <PR/os_cont.h>
#pragma pop_macro("errno")
#include <stdio.h>

int rs64_script_load(const char *text, char *err, int errlen);
void rs64_script_milestone(const char *name);
int rs64_script_poll(OSContPad *out);
int rs64_script_done(void);
void rs64_script_buttons(u16 bits, char *out, size_t size);
const char *rs64_script_waiting(int *line);
void rs64_script_echo(FILE *f);
void rs64_script_consumed(void);
void rs64_script_per_read(int (*polls)(void));
int rs64_script_read(OSContPad *out);

#endif

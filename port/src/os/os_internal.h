#ifndef RS64_OS_INTERNAL_H
#define RS64_OS_INTERNAL_H

#include "PR/ultratypes.h"
#include <PR/os_thread.h>
#include <PR/os_message.h>
#include <PR/os_vi.h>

void rs64_os_run(void (*entry)(void));
void rs64_os_post_mesg(OSMesgQueue *mq, OSMesg msg, int jam);
void rs64_os_post_event(OSEvent e);
void rs64_sp_wait_idle(void);
void rs64_os_idle(void);
void rs64_os_dump(void);
void rs64_os_set_timeout_ms(long long ms);
extern void (*rs64_os_timeout_hook)(void);
void rs64_os_mark_progress(void);
void rs64_os_host_wait(int waiting);
void rs64_ai_set_sink(void (*sink)(const u8 *bytes, u32 size, u32 rate));
struct timespec;
void rs64_ai_set_clock(void (*now)(struct timespec *t), void (*sleep_until)(const struct timespec *t));

#include <stddef.h>
#include <PR/sptask.h>

void rs64_unimplemented(const char *name);
void rs64_sha1(const void *data, size_t len, u8 out[20]);
int rs64_rom_load(const char *path, char *err, size_t errlen);
void rs64_rom_set_for_test(const u8 *data, size_t len);
const u8 *rs64_rom_data(size_t *len);
u32 rs64_vi_swap_count(void);
void rs64_vi_retrace(void);
extern void (*rs64_vi_swap_hook)(void *frame_buffer);
void *rs64_vi_current_fb(void);
int rs64_vi_mode(OSViMode *mode, u32 *special_features);
extern void (*rs64_gfx_task_hook)(OSTask *task);
extern void (*rs64_audio_task_hook)(OSTask *task);
void rs64_eeprom_set_path(const char *path);
extern int (*rs64_eeprom_rename)(const char *from, const char *to);
extern int (*rs64_eeprom_fsync)(int fd);
void rs64_clock_pause(void);
void rs64_clock_resume(void);
long long rs64_clock_paused_ns(void);
long long rs64_clock_now_ns(void);
void rs64_vi_pause(int paused);
int rs64_vi_paused(void);
extern void (*rs64_vi_resume_hook)(void);
unsigned long rs64_vi_ticks(void);
long long rs64_vi_display_period(void);
void rs64_vi_display_pacing(int on);
int rs64_vi_display_frame(long long frame_ns);
int rs64_choreographer_start(void);
void rs64_os_gate_close(void);
void rs64_os_gate_open(void);

typedef struct Rs64Thread Rs64Thread;

void rs64_sched_lock(void);
void rs64_sched_unlock(void);
Rs64Thread *rs64_sched_self(void);
void rs64_sched_enter(void);
void rs64_sched_block_on(OSMesgQueue *mq, int sending);
void rs64_sched_wake_one(OSMesgQueue *mq, int sending);
void rs64_sched_preempt_check(void);
void rs64_sched_host_progress(void);
int rs64_sched_retrace_due(OSMesgQueue *mq);
void rs64_os_post_retrace(OSMesgQueue *mq, OSMesg msg);
unsigned rs64_sched_wakeups(OSThread *os);

#endif

#ifndef RS64_LIFECYCLE_H
#define RS64_LIFECYCLE_H

#include <pthread.h>

void rs64_game_pause(void);
void rs64_game_resume(void);
int rs64_game_paused(void);
int rs64_game_pause_requested(void);
void rs64_game_request_pause(int pause);
void rs64_game_hush(void);
void rs64_game_request_preview(void);
extern int (*rs64_lifecycle_thread_create)(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *),
                                           void *arg);

#endif

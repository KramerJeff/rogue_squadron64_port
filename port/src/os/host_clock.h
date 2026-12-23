#ifndef RS64_HOST_CLOCK_H
#define RS64_HOST_CLOCK_H

long long rs64_host_now_ns(void);
void rs64_host_sleep_until_ns(long long until);
int rs64_host_clock_set_speed(const char *text);
int rs64_host_clock_speed(void);

#endif

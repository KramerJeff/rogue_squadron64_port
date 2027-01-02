#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "PR/ultratypes.h"
#include <PR/os_thread.h>
#include <PR/os_message.h>
#include <PR/os_eeprom.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/os/os_internal.h"

static char order[64];
static int order_len;
static OSThread threads[4];
static OSMesgQueue queue;
static OSMesg queue_buf[2];
static volatile int spin_forever;

#define SCRIPTED_ORDER "mnC0c<CC1c<CD2d<DD3d<DA4a<AA5a<AB6b<BB7b<BE8eE9e<E<E"

static void mark(char c) {
    order[order_len++] = c;
    order[order_len] = '\0';
}

static void finish(const char *expected) {
    if (strcmp(order, expected) != 0) {
        fprintf(stderr, "order %s, expected %s\n", order, expected);
        exit(1);
    }
    exit(0);
}

void high_marks(void *arg) {
    mark((char)(long)arg);
}

static void case_start_higher_runs_first(void) {
    osSetThreadPri(NULL, 10);
    osCreateThread(&threads[0], 1, high_marks, (void *)'H', NULL, 20);
    mark('a');
    osStartThread(&threads[0]);
    mark('b');
    finish("aHb");
}

static void low_marks(void *arg) {
    mark((char)(long)arg);
    osSendMesg(&queue, NULL, OS_MESG_BLOCK);
}

static void starter_low(void *arg) {
    osCreateMesgQueue(&queue, queue_buf, 2);
    osCreateThread(&threads[1], 2, low_marks, (void *)'L', NULL, 5);
    osStartThread(&threads[1]);
    mark('a');
    osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
    mark('b');
    finish("aLb");
}

static void case_start_lower_waits(void) {
    osCreateThread(&threads[0], 1, starter_low, NULL, NULL, 10);
    osStartThread(&threads[0]);
    osSetThreadPri(NULL, 1);
    for (;;) {
        rs64_os_idle();
    }
}

static void receiver_marks(void *arg) {
    osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
    mark('R');
}

static void case_send_switches_to_waiting_higher(void) {
    osSetThreadPri(NULL, 100);
    osCreateMesgQueue(&queue, queue_buf, 2);
    osCreateThread(&threads[0], 1, receiver_marks, NULL, NULL, 120);
    osStartThread(&threads[0]);
    mark('a');
    osSendMesg(&queue, NULL, OS_MESG_NOBLOCK);
    mark('b');
    finish("aRb");
}

static void case_noblock_empty_and_full(void) {
    OSMesg m;
    osCreateMesgQueue(&queue, queue_buf, 2);
    if (osRecvMesg(&queue, &m, OS_MESG_NOBLOCK) != -1 || queue.validCount != 0) {
        exit(1);
    }
    osSendMesg(&queue, (OSMesg)1, OS_MESG_NOBLOCK);
    osSendMesg(&queue, (OSMesg)2, OS_MESG_NOBLOCK);
    if (osSendMesg(&queue, (OSMesg)3, OS_MESG_NOBLOCK) != -1 || queue.validCount != 2) {
        exit(1);
    }
    exit(0);
}

static volatile int host_posted;
static OSMesgQueue empty_queue;
static OSMesg empty_buf[1];

static void *post_queue_now(void *arg) {
    rs64_os_post_mesg(&queue, NULL, 0);
    host_posted = 1;
    return NULL;
}

static void noblock_after_host_post(int sending) {
    pthread_t t;
    osSetThreadPri(NULL, 10);
    osCreateMesgQueue(&queue, queue_buf, 2);
    osCreateMesgQueue(&empty_queue, empty_buf, 1);
    if (sending) {
        osSendMesg(&empty_queue, NULL, OS_MESG_NOBLOCK);
    }
    osCreateThread(&threads[0], 1, receiver_marks, NULL, NULL, 20);
    osStartThread(&threads[0]);
    pthread_create(&t, NULL, post_queue_now, NULL);
    while (!host_posted) {
    }
    if (sending) {
        osSendMesg(&empty_queue, NULL, OS_MESG_NOBLOCK);
    } else {
        osRecvMesg(&empty_queue, NULL, OS_MESG_NOBLOCK);
    }
    mark('m');
    finish("Rm");
}

static void case_noblock_recv_runs_woken_higher(void) {
    noblock_after_host_post(0);
}

static void case_noblock_send_runs_woken_higher(void) {
    noblock_after_host_post(1);
}

static OSMesgQueue vi_queue;
static OSMesg vi_buf[1];
static OSMesgQueue busy_queue;
static OSMesg busy_buf[1];

static void retrace_handler(void *arg) {
    osRecvMesg(&vi_queue, NULL, OS_MESG_BLOCK);
    mark('1');
    osRecvMesg(&busy_queue, NULL, OS_MESG_BLOCK);
    mark(osRecvMesg(&vi_queue, NULL, OS_MESG_NOBLOCK) == 0 ? 'X' : 'n');
}

static void *retrace_now(void *arg) {
    rs64_vi_retrace();
    return NULL;
}

static void host_retrace(void) {
    pthread_t t;
    pthread_create(&t, NULL, retrace_now, NULL);
    pthread_join(t, NULL);
}

static void case_retrace_dropped_while_handler_busy(void) {
    osSetThreadPri(NULL, 10);
    osCreateMesgQueue(&vi_queue, vi_buf, 1);
    osCreateMesgQueue(&busy_queue, busy_buf, 1);
    osViSetEvent(&vi_queue, NULL, 1);
    osCreateThread(&threads[0], 1, retrace_handler, NULL, NULL, 20);
    osStartThread(&threads[0]);
    host_retrace();
    osYieldThread();
    host_retrace();
    osSendMesg(&busy_queue, NULL, OS_MESG_NOBLOCK);
    mark('m');
    finish("1nm");
}

static OSMesgQueue wake_queue;
static OSMesg wake_buf[1];
static OSMesgQueue high_queue;
static OSMesg high_buf[1];

static void *post_high_now(void *arg) {
    rs64_os_post_mesg(&high_queue, NULL, 0);
    return NULL;
}

static void retrace_handler_wakes_high(void *arg) {
    pthread_t t;
    osRecvMesg(&wake_queue, NULL, OS_MESG_BLOCK);
    pthread_create(&t, NULL, post_high_now, NULL);
    pthread_join(t, NULL);
    osRecvMesg(&vi_queue, NULL, OS_MESG_BLOCK);
    mark('v');
}

static void high_ticks(void *arg) {
    osRecvMesg(&high_queue, NULL, OS_MESG_BLOCK);
    mark('s');
    host_retrace();
}

static void case_retrace_held_until_preempted_thread_runs(void) {
    osSetThreadPri(NULL, 10);
    osCreateMesgQueue(&vi_queue, vi_buf, 1);
    osCreateMesgQueue(&wake_queue, wake_buf, 1);
    osCreateMesgQueue(&high_queue, high_buf, 1);
    osViSetEvent(&vi_queue, NULL, 1);
    osCreateThread(&threads[0], 1, retrace_handler_wakes_high, NULL, NULL, 117);
    osStartThread(&threads[0]);
    osCreateThread(&threads[1], 2, high_ticks, NULL, NULL, 122);
    osStartThread(&threads[1]);
    osSendMesg(&wake_queue, NULL, OS_MESG_NOBLOCK);
    mark('m');
    finish("sm");
}

static void retrace_once(void *arg) {
    osRecvMesg(&vi_queue, NULL, OS_MESG_BLOCK);
    mark('v');
}

static void case_retrace_delivered_while_low_thread_starves(void) {
    osSetThreadPri(NULL, 10);
    osCreateMesgQueue(&vi_queue, vi_buf, 1);
    osViSetEvent(&vi_queue, NULL, 1);
    osCreateThread(&threads[0], 1, high_marks, (void *)'L', NULL, 4);
    osStartThread(&threads[0]);
    osCreateThread(&threads[1], 2, retrace_once, NULL, NULL, 117);
    osStartThread(&threads[1]);
    host_retrace();
    osYieldThread();
    mark('m');
    finish("vm");
}

static void case_jam_goes_first(void) {
    OSMesg m;
    static OSMesg buf[3];
    osCreateMesgQueue(&queue, buf, 3);
    osSendMesg(&queue, (OSMesg)'1', OS_MESG_NOBLOCK);
    osSendMesg(&queue, (OSMesg)'2', OS_MESG_NOBLOCK);
    osJamMesg(&queue, (OSMesg)'3', OS_MESG_NOBLOCK);
    while (osRecvMesg(&queue, &m, OS_MESG_NOBLOCK) == 0) {
        mark((char)(long)m);
    }
    finish("312");
}

static void yielder(void *arg) {
    int i;
    for (i = 0; i < 2; i++) {
        mark((char)(long)arg);
        osYieldThread();
    }
    if ((char)(long)arg == 'C') {
        finish("ABCABC");
    }
}

static void case_yield_rotates_equal_priority(void) {
    osCreateThread(&threads[0], 1, yielder, (void *)'A', NULL, 10);
    osCreateThread(&threads[1], 2, yielder, (void *)'B', NULL, 10);
    osCreateThread(&threads[2], 3, yielder, (void *)'C', NULL, 10);
    osStartThread(&threads[0]);
    osStartThread(&threads[1]);
    osStartThread(&threads[2]);
    osSetThreadPri(NULL, 1);
    for (;;) {
        rs64_os_idle();
    }
}

static void *post_vi_later(void *arg) {
    struct timespec ts = {0, 50 * 1000 * 1000};
    nanosleep(&ts, NULL);
    rs64_os_post_event(OS_EVENT_VI);
    return NULL;
}

static void case_event_from_host_thread(void) {
    pthread_t t;
    OSMesg m = NULL;
    osCreateMesgQueue(&queue, queue_buf, 2);
    osSetEventMesg(OS_EVENT_VI, &queue, (OSMesg)7);
    pthread_create(&t, NULL, post_vi_later, NULL);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    exit(m == (OSMesg)7 ? 0 : 1);
}

static void case_stop_then_start(void) {
    osCreateThread(&threads[0], 1, high_marks, (void *)'S', NULL, 5);
    osStartThread(&threads[0]);
    osStopThread(&threads[0]);
    osSetThreadPri(NULL, 1);
    osYieldThread();
    mark('a');
    osSetThreadPri(NULL, 10);
    osStartThread(&threads[0]);
    osSetThreadPri(NULL, 1);
    mark('b');
    finish("aSb");
}

static void case_raise_priority_switches(void) {
    osSetThreadPri(NULL, 20);
    osCreateThread(&threads[0], 1, high_marks, (void *)'P', NULL, 5);
    osStartThread(&threads[0]);
    mark('a');
    osSetThreadPri(&threads[0], 50);
    mark('b');
    finish("aPb");
}

static void idle_low(void *arg) {
    for (;;) {
        rs64_os_idle();
    }
}

static void *post_queue_later(void *arg) {
    struct timespec ts = {0, 50 * 1000 * 1000};
    nanosleep(&ts, NULL);
    rs64_os_post_mesg(&queue, (OSMesg)9, 0);
    return NULL;
}

static void case_idle_wakes_on_post(void) {
    pthread_t t;
    OSMesg m = NULL;
    osCreateMesgQueue(&queue, queue_buf, 2);
    osCreateThread(&threads[0], 1, idle_low, NULL, NULL, 1);
    osStartThread(&threads[0]);
    pthread_create(&t, NULL, post_queue_later, NULL);
    osRecvMesg(&queue, &m, OS_MESG_BLOCK);
    exit(m == (OSMesg)9 ? 0 : 1);
}

void spinner(void *arg) {
    while (!spin_forever) {
    }
}

static void case_watchdog_reports_spin(void) {
    osCreateThread(&threads[0], 1, spinner, NULL, NULL, 20);
    osCreateThread(&threads[1], 2, high_marks, (void *)'x', NULL, 10);
    osStartThread(&threads[1]);
    osSetThreadPri(NULL, 30);
    osStartThread(&threads[0]);
    osSetThreadPri(NULL, 1);
    for (;;) {
        rs64_os_idle();
    }
}

static double seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void starved(void *arg) {
    struct sched_param none = {0};
    double start;
    cpu_set_t one;
    pid_t hog;
    CPU_ZERO(&one);
    CPU_SET(sched_getcpu(), &one);
    sched_setaffinity(0, sizeof(one), &one);
    hog = fork();
    if (hog == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        for (;;) {
        }
    }
    sched_setscheduler(0, SCHED_IDLE, &none);
    start = seconds();
    while (seconds() - start < 7.0) {
    }
    kill(hog, SIGKILL);
    _exit(0);
}

static void case_starved_thread_is_not_a_spin(void) {
    osCreateThread(&threads[0], 1, starved, NULL, NULL, 20);
    osCreateThread(&threads[1], 2, high_marks, (void *)'x', NULL, 10);
    osStartThread(&threads[1]);
    osSetThreadPri(NULL, 30);
    osStartThread(&threads[0]);
    osSetThreadPri(NULL, 1);
    for (;;) {
        rs64_os_idle();
    }
}

static OSThread churn[80];

static void returns_at_once(void *arg) {
}

static void case_finished_threads_free_their_slots(void) {
    int i;
    osSetThreadPri(NULL, 10);
    for (i = 0; i < 80; i++) {
        osCreateThread(&churn[i], 1, returns_at_once, NULL, NULL, 20);
        osStartThread(&churn[i]);
    }
    exit(0);
}

static int host_threads(void) {
    DIR *d = opendir("/proc/self/task");
    struct dirent *e;
    int n = 0;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.') {
            n++;
        }
    }
    closedir(d);
    return n;
}

static void case_destroy_then_recreate_retires_old_host_thread(void) {
    struct timespec pause = {0, 200 * 1000 * 1000};
    int before;
    osSetThreadPri(NULL, 100);
    osCreateMesgQueue(&queue, queue_buf, 2);
    before = host_threads();
    osCreateThread(&threads[0], 1, receiver_marks, NULL, NULL, 120);
    osStartThread(&threads[0]);
    osDestroyThread(&threads[0]);
    osCreateThread(&threads[0], 1, high_marks, (void *)'n', NULL, 120);
    osStartThread(&threads[0]);
    osSendMesg(&queue, NULL, OS_MESG_NOBLOCK);
    nanosleep(&pause, NULL);
    if (host_threads() != before) {
        fprintf(stderr, "host threads %d, expected %d\n", host_threads(), before);
        exit(1);
    }
    finish("n");
}

void lone_waiter(void *arg) {
    osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
}

static void case_watchdog_reports_lone_spin(void) {
    osCreateMesgQueue(&queue, queue_buf, 2);
    osSetThreadPri(NULL, 30);
    osCreateThread(&threads[0], 1, spinner, NULL, NULL, 20);
    osStartThread(&threads[0]);
    osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
}

static void case_timeout_dumps_and_exits_4(void) {
    osCreateMesgQueue(&queue, queue_buf, 2);
    osCreateThread(&threads[0], 1, lone_waiter, NULL, NULL, 20);
    osStartThread(&threads[0]);
    rs64_os_set_timeout_ms(300);
    osRecvMesg(&queue, NULL, OS_MESG_BLOCK);
}

static int slow_fsync(int fd) {
    struct timespec stall = {6, 0};
    nanosleep(&stall, NULL);
    return fsync(fd);
}

static void case_slow_save_is_not_a_spin(void) {
    char dir[] = "/tmp/rs64_slow_save_XXXXXX";
    char path[64];
    u8 block[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    if (mkdtemp(dir) == NULL) {
        exit(1);
    }
    snprintf(path, sizeof(path), "%s/eeprom.bin", dir);
    rs64_eeprom_set_path(path);
    rs64_eeprom_fsync = slow_fsync;
    osCreateThread(&threads[1], 2, high_marks, (void *)'x', NULL, 10);
    osStartThread(&threads[1]);
    osEepromLongWrite(NULL, 0, block, sizeof(block));
    unlink(path);
    rmdir(dir);
    exit(0);
}

static void case_blocked_host_call_is_not_a_spin(void) {
    struct timespec blocked = {6, 0};
    osCreateThread(&threads[1], 2, high_marks, (void *)'x', NULL, 10);
    osStartThread(&threads[1]);
    nanosleep(&blocked, NULL);
    exit(0);
}

static long long clock_ns(clockid_t id) {
    struct timespec ts;
    clock_gettime(id, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static void case_process_stall_is_not_a_spin(void) {
    long long start = clock_ns(CLOCK_MONOTONIC);
    osCreateThread(&threads[1], 2, high_marks, (void *)'x', NULL, 10);
    osStartThread(&threads[1]);
    while (clock_ns(CLOCK_MONOTONIC) - start < 10LL * 1000000000LL) {
        long long chunk = clock_ns(CLOCK_THREAD_CPUTIME_ID);
        while (clock_ns(CLOCK_THREAD_CPUTIME_ID) - chunk < 300LL * 1000000LL) {
        }
        osYieldThread();
    }
    exit(0);
}

static void says_still_waiting(void) {
    fprintf(stderr, "timeout hook ran\n");
}

static void case_timeout_runs_hook(void) {
    rs64_os_timeout_hook = says_still_waiting;
    case_timeout_dumps_and_exits_4();
}

static OSThread order_threads[5];
static OSMesgQueue order_q;
static OSMesg order_buf[1];
static OSMesgQueue reply_q;
static OSMesg reply_buf[16];

static void order_worker(void *arg) {
    char c = (char)(long)arg;
    OSMesg m;
    int i;
    for (i = 0; i < 2; i++) {
        osRecvMesg(&order_q, &m, OS_MESG_BLOCK);
        mark(c);
        mark((char)(long)m);
        if (c == 'B' && i == 0) {
            osSetThreadPri(NULL, 35);
        }
        if (c == 'C' || c == 'E') {
            osYieldThread();
        }
        mark((char)(c + ('a' - 'A')));
        if (c == 'D') {
            osJamMesg(&reply_q, (OSMesg)(long)c, OS_MESG_BLOCK);
        } else {
            osSendMesg(&reply_q, (OSMesg)(long)c, OS_MESG_BLOCK);
        }
    }
}

static void drain_replies(void) {
    OSMesg m;
    while (osRecvMesg(&reply_q, &m, OS_MESG_NOBLOCK) == 0) {
        mark('<');
        mark((char)(long)m);
    }
}

static void case_scripted_run_order(void) {
    static const char names[] = "ABCDE";
    static const int pris[] = {10, 20, 20, 30, 20};
    OSMesg m;
    int i;
    osSetThreadPri(NULL, 50);
    osCreateMesgQueue(&order_q, order_buf, 1);
    osCreateMesgQueue(&reply_q, reply_buf, 16);
    for (i = 0; i < 5; i++) {
        osCreateThread(&order_threads[i], i + 1, order_worker, (void *)(long)names[i], NULL, pris[i]);
        osStartThread(&order_threads[i]);
    }
    mark('m');
    osSetThreadPri(NULL, 15);
    mark('n');
    osSetThreadPri(&order_threads[2], 40);
    osSetThreadPri(&order_threads[4], 12);
    for (i = 0; i < 8; i++) {
        osSendMesg(&order_q, (OSMesg)(long)('0' + i), OS_MESG_BLOCK);
        if (i == 2) {
            osSetThreadPri(NULL, 25);
        }
        if (i == 4) {
            osYieldThread();
            osSetThreadPri(&order_threads[0], 26);
        }
        if (i == 5) {
            osSetThreadPri(NULL, 5);
        }
        drain_replies();
    }
    osSetThreadPri(NULL, 1);
    osSendMesg(&order_q, (OSMesg)'8', OS_MESG_BLOCK);
    osSendMesg(&order_q, (OSMesg)'9', OS_MESG_BLOCK);
    for (i = 0; i < 2; i++) {
        osRecvMesg(&reply_q, &m, OS_MESG_BLOCK);
        mark('<');
        mark((char)(long)m);
    }
    drain_replies();
    finish(SCRIPTED_ORDER);
}

static OSThread hop_threads[4];
static OSMesgQueue hop_q[4];
static OSMesg hop_buf[4][1];

static void hop_waiter(void *arg) {
    int i = (int)(long)arg;
    for (;;) {
        osRecvMesg(&hop_q[i], NULL, OS_MESG_BLOCK);
        mark((char)('0' + i));
    }
}

static void case_message_hop_wakes_one_thread(void) {
    unsigned before[5];
    unsigned after[5];
    int i;
    osSetThreadPri(NULL, 10);
    for (i = 0; i < 4; i++) {
        osCreateMesgQueue(&hop_q[i], hop_buf[i], 1);
        osCreateThread(&hop_threads[i], i + 1, hop_waiter, (void *)(long)i, NULL, 20 + i);
        osStartThread(&hop_threads[i]);
    }
    for (i = 0; i < 4; i++) {
        before[i] = rs64_sched_wakeups(&hop_threads[i]);
    }
    before[4] = rs64_sched_wakeups(NULL);
    osSendMesg(&hop_q[1], NULL, OS_MESG_NOBLOCK);
    for (i = 0; i < 4; i++) {
        after[i] = rs64_sched_wakeups(&hop_threads[i]);
    }
    after[4] = rs64_sched_wakeups(NULL);
    for (i = 0; i < 5; i++) {
        unsigned want = i == 1 || i == 4 ? 1 : 0;
        if (after[i] - before[i] != want) {
            fprintf(stderr, "thread %d woke %u times, expected %u\n", i, after[i] - before[i], want);
            exit(1);
        }
    }
    finish("1");
}

#ifdef RS64_TEST_UNNAMED
#define WAITER_NAME "+0x"
#else
#define WAITER_NAME "lone_waiter"
#endif

struct test_case {
    const char *name;
    void (*entry)(void);
    int expect_abort;
    int exit_code;
    const char *text;
    unsigned alarm_s;
    int slow;
    unsigned stall_s;
};

static const struct test_case cases[] = {
    {"start_higher_runs_first", case_start_higher_runs_first, 0},
    {"start_lower_waits", case_start_lower_waits, 0},
    {"send_switches_to_waiting_higher", case_send_switches_to_waiting_higher, 0},
    {"noblock_empty_and_full", case_noblock_empty_and_full, 0},
    {"noblock_recv_runs_woken_higher", case_noblock_recv_runs_woken_higher, 0},
    {"noblock_send_runs_woken_higher", case_noblock_send_runs_woken_higher, 0},
    {"retrace_dropped_while_handler_busy", case_retrace_dropped_while_handler_busy, 0},
    {"retrace_held_until_preempted_thread_runs", case_retrace_held_until_preempted_thread_runs, 0},
    {"retrace_delivered_while_low_thread_starves", case_retrace_delivered_while_low_thread_starves, 0},
    {"jam_goes_first", case_jam_goes_first, 0},
    {"yield_rotates_equal_priority", case_yield_rotates_equal_priority, 0},
    {"event_from_host_thread", case_event_from_host_thread, 0},
    {"stop_then_start", case_stop_then_start, 0},
    {"raise_priority_switches", case_raise_priority_switches, 0},
    {"idle_wakes_on_post", case_idle_wakes_on_post, 0},
    {"watchdog_reports_spin", case_watchdog_reports_spin, 1},
    {"watchdog_reports_lone_spin", case_watchdog_reports_lone_spin, 1, 0, "without an OS call", 16},
    {"timeout_dumps_and_exits_4", case_timeout_dumps_and_exits_4, 0, 4, WAITER_NAME, 4},
    {"timeout_runs_hook", case_timeout_runs_hook, 0, 4, "timeout hook ran", 4},
    {"finished_threads_free_their_slots", case_finished_threads_free_their_slots, 0},
    {"destroy_then_recreate_retires_old_host_thread", case_destroy_then_recreate_retires_old_host_thread, 0},
    {"slow_save_is_not_a_spin", case_slow_save_is_not_a_spin, 0, 0, NULL, 20, 1},
    {"blocked_host_call_is_not_a_spin", case_blocked_host_call_is_not_a_spin, 0, 0, NULL, 20, 1},
    {"process_stall_is_not_a_spin", case_process_stall_is_not_a_spin, 0, 0, NULL, 25, 1, 7},
    {"starved_thread_is_not_a_spin", case_starved_thread_is_not_a_spin, 0, 0, NULL, 25, 1},
    {"scripted_run_order", case_scripted_run_order, 0},
    {"message_hop_wakes_one_thread", case_message_hop_wakes_one_thread, 0},
};

static int run_case(const struct test_case *c) {
    int fds[2];
    pid_t pid;
    int status;
    char err[4096];
    ssize_t n;
    size_t got = 0;

    if (pipe(fds) != 0) {
        return 1;
    }
    pid = fork();
    if (pid == 0) {
        close(fds[0]);
        dup2(fds[1], 2);
        prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
        alarm(c->alarm_s != 0 ? c->alarm_s : c->expect_abort ? 9 : 5);
        rs64_os_run(c->entry);
        _exit(5);
    }
    close(fds[1]);
    if (c->stall_s != 0) {
        sleep(1);
        kill(pid, SIGSTOP);
        sleep(c->stall_s);
        kill(pid, SIGCONT);
    }
    while ((n = read(fds[0], err + got, sizeof(err) - 1 - got)) > 0) {
        got += (size_t)n;
    }
    err[got] = '\0';
    close(fds[0]);
    waitpid(pid, &status, 0);
    if (c->expect_abort) {
        if (WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT && strstr(err, "spinner") &&
            strstr(err, c->text != NULL ? c->text : "high_marks")) {
            return 0;
        }
    } else if (c->exit_code != 0) {
        if (WIFEXITED(status) && WEXITSTATUS(status) == c->exit_code && strstr(err, "timed out") && strstr(err, c->text)) {
            return 0;
        }
    } else if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        return 0;
    }
    fprintf(stderr, "FAIL %s (status 0x%x)\n%s", c->name, status, err);
    return 1;
}

int main(int argc, char **argv) {
    size_t i;
    int failures = 0;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (argc > 1 ? strcmp(argv[1], cases[i].name) != 0 : cases[i].slow) {
            continue;
        }
        failures += run_case(&cases[i]);
    }
    return failures != 0;
}

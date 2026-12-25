#include "os_internal.h"
#include "si.h"
#include "../input/rumble.h"
#include <PR/os_cont.h>
#include <PR/os_pfs.h>
#include <PR/os_motor.h>

#undef errno
#undef osMotorStart
#undef osMotorStop

void (*rs64_cont_read_hook)(OSContPad *pad);
void (*rs64_cont_consume_hook)(void);
int (*rs64_cont_fresh_hook)(OSContPad *pad);

void rs64_cont_consumed(void) {
    if (rs64_cont_consume_hook != NULL) {
        rs64_cont_consume_hook();
    }
}

void rs64_cont_fresh(void *pad) {
    if (rs64_cont_fresh_hook != NULL) {
        rs64_cont_fresh_hook(pad);
    }
}

static void fill_status(OSContStatus *status) {
    int i;
    for (i = 0; i < MAXCONTROLLERS; i++) {
        status[i].type = i == 0 ? CONT_TYPE_NORMAL : 0;
        status[i].status = 0;
        status[i].errno = i == 0 ? 0 : CONT_NO_RESPONSE_ERROR;
    }
}

s32 osContInit(OSMesgQueue *mq, u8 *bitpattern, OSContStatus *status) {
    *bitpattern = 1;
    fill_status(status);
    return 0;
}

s32 osContStartQuery(OSMesgQueue *mq) {
    rs64_os_post_event(OS_EVENT_SI);
    return 0;
}

s32 osContStartReadData(OSMesgQueue *mq) {
    rs64_os_post_event(OS_EVENT_SI);
    return 0;
}

void osContGetQuery(OSContStatus *status) {
    fill_status(status);
}

void osContGetReadData(OSContPad *pad) {
    rs64_os_mark_progress();
    int i;
    for (i = 0; i < MAXCONTROLLERS; i++) {
        pad[i].button = 0;
        pad[i].stick_x = 0;
        pad[i].stick_y = 0;
        pad[i].errno = i == 0 ? 0 : CONT_NO_RESPONSE_ERROR;
    }
    if (rs64_cont_read_hook != NULL) {
        rs64_cont_read_hook(&pad[0]);
        pad[0].errno = 0;
    }
}

s32 osMotorInit(OSMesgQueue *mq, OSPfs *pfs, int channel) {
    return rs64_rumble_sink != NULL && channel == 0 ? 0 : PFS_ERR_NOPACK;
}

s32 __osMotorAccess(OSPfs *pfs, s32 flag) {
    if (rs64_rumble_sink == NULL) {
        return PFS_ERR_NOPACK;
    }
    rs64_rumble_set(flag != 0);
    return 0;
}

s32 osMotorStart(OSPfs *pfs) {
    return __osMotorAccess(pfs, 1);
}

s32 osMotorStop(OSPfs *pfs) {
    return __osMotorAccess(pfs, 0);
}

s32 osPfsInitPak(OSMesgQueue *mq, OSPfs *pfs, int channel) {
    return PFS_ERR_NOPACK;
}

s32 osPfsRepairId(OSPfs *pfs) {
    return PFS_ERR_NOPACK;
}

s32 osPfsAllocateFile(OSPfs *pfs, u16 company, u32 game, u8 *name, u8 *ext, int size, s32 *file) {
    return PFS_ERR_NOPACK;
}

s32 osPfsFindFile(OSPfs *pfs, u16 company, u32 game, u8 *name, u8 *ext, s32 *file) {
    return PFS_ERR_NOPACK;
}

s32 osPfsDeleteFile(OSPfs *pfs, u16 company, u32 game, u8 *name, u8 *ext) {
    return PFS_ERR_NOPACK;
}

s32 osPfsReadWriteFile(OSPfs *pfs, s32 file, u8 flag, int offset, int size, u8 *data) {
    return PFS_ERR_NOPACK;
}

#ifndef RS64_JNI_BRIDGE_H
#define RS64_JNI_BRIDGE_H

#include "input/pads.h"

void rs64_android_request_relaunch(void);
void rs64_android_fatal(const char *message);
void rs64_android_rom_rejected(const char *message);
void rs64_android_vibrate(int on);
void rs64_android_bottom_ready(void);
int rs64_android_battery(int *milliamps, int *millivolts, int *plugged);
int rs64_android_internal_pads(Rs64PadId *out, int max);

#endif

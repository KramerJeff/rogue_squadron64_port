// Lends the vram between the loaded overlay's end and main BSS to the heap as gOverlayGapHeap (main_heap.c).
// addOverlayGapToHeap(1) is called by the menu overlay, (2) by the cinematic overlay; releaseOverlayGapHeap drops it.
#include "common.h"

#include "main/main_heap.h"
#include "main/scene_bss_clear.h"
#include "PR/ultratypes.h"
#include "main/boot_threads.h"

#include "controller_settings.h"
#include "main/data_9E9D0.h"

union ControllerSettings WedgesControllerSettings = { { 0x1000, 0x0008, 0x0200, 0x0004, 0x0800, 0x0100, 0x0400, 0x0800, 0x0400, 0x2000, 0x2000, 0x0010, 0x8000, 0x4000, 0x0002, 0x0020, 0x0010, 0x0001 } };
union ControllerSettings JansonsControllerSettings = { { 0x1000, 0x0008, 0x0200, 0x0004, 0x0800, 0x0100, 0x0400, 0x0800, 0x0400, 0x2000, 0x2000, 0x2000, 0x8000, 0x4000, 0x0002, 0x0020, 0x0010, 0x0001 } };
union ControllerSettings LukesControllerSettings = { { 0x1000, 0x0020, 0x0200, 0x0008, 0x0800, 0x0100, 0x0400, 0x0800, 0x0400, 0x2000, 0x2000, 0x0010, 0x8000, 0x4000, 0x0002, 0x0004, 0x0010, 0x0001 } };
union ControllerSettings HobbiesControllerSettings = { { 0x1000, 0x0020, 0x0200, 0x0008, 0x0800, 0x0100, 0x0400, 0x0800, 0x0400, 0x8000, 0x8000, 0x8000, 0x4000, 0x2000, 0x0004, 0x0002, 0x0010, 0x0001 } };
u32 D_main_8009DE60[9] = { 0, 0, 0, 0, 0x41000000, 0, 0, 0, 0 };
u32 D_main_8009DE84[3] = { 0x8FC50004, 0x00851821, 0x00431021 };

extern u8 D_800B1EF0[];
extern u8 D_800D03E0[];


void addOverlayGapToHeap(u8 overlay) {
    setOverlayGapHeap(NULL, 0);
}

void releaseOverlayGapHeap(void) {
    setOverlayGapHeap(NULL, 0);
}

INCLUDE_ASM("asm/nonmatchings/main/scene_bss_clear", fake_func_8003DF98);

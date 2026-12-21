#include "PR/ultratypes.h"
#include <PR/mbi.h>
#include <PR/sptask.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/os/os_internal.h"
#include "../src/overlay_state.h"

#include "../src/overlay_sections/menu.h"
int menuCounter = 5;
char menuName[8] = "BRIDGE";
int menuBss;
static int menuStaticBss;
static float menuStaticData = 2.5f;
int menuArray[64];

static int *menuStaticLocal(void) {
    static int local = 9;
    return &local;
}

#include "../src/overlay_sections/mission.h"
int missionCounter = 7;
int missionBss;

#pragma clang section data="" bss=""
int mainCounter = 11;

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static int hook_done;

static void touch_everything(void) {
    menuCounter = 50;
    strcpy(menuName, "TITLE");
    menuBss = 3;
    menuStaticBss = 4;
    menuStaticData = -1.0f;
    menuArray[63] = 8;
    *menuStaticLocal() = 90;
    missionCounter = 70;
    missionBss = 6;
    mainCounter = 110;
}

TEST(restore_menu_puts_back_data_and_zeroes_bss) {
    touch_everything();
    rs64_overlay_restore(1);
    check(menuCounter == 5, "menu data restored");
    check(strcmp(menuName, "BRIDGE") == 0, "menu array data restored");
    check(menuStaticData == 2.5f, "menu static data restored");
    check(*menuStaticLocal() == 9, "menu function static restored");
    check(menuBss == 0, "menu bss zeroed");
    check(menuStaticBss == 0, "menu static bss zeroed");
    check(menuArray[63] == 0, "menu tentative array zeroed");
    check(missionCounter == 70, "mission data untouched by a menu restore");
    check(missionBss == 6, "mission bss untouched by a menu restore");
    check(mainCounter == 110, "main data untouched by a menu restore");
}

TEST(restore_mission_leaves_menu_alone) {
    touch_everything();
    rs64_overlay_restore(0);
    check(missionCounter == 7, "mission data restored");
    check(missionBss == 0, "mission bss zeroed");
    check(menuCounter == 50, "menu data untouched by a mission restore");
    check(menuBss == 3, "menu bss untouched by a mission restore");
    check(mainCounter == 110, "main data untouched by a mission restore");
}

TEST(restore_of_empty_or_unknown_overlay_changes_nothing) {
    touch_everything();
    rs64_overlay_restore(2);
    rs64_overlay_restore(-1);
    rs64_overlay_restore(3);
    check(menuCounter == 50 && missionCounter == 70 && mainCounter == 110, "nothing restored");
}

static void slow_hook(OSTask *task) {
    struct timespec ts = { 0, 300 * 1000000L };
    nanosleep(&ts, NULL);
    __atomic_store_n(&hook_done, 1, __ATOMIC_SEQ_CST);
}

TEST(restore_waits_for_the_render_thread) {
    static OSTask task;
    rs64_gfx_task_hook = slow_hook;
    task.t.type = M_GFXTASK;
    osSpTaskLoad(&task);
    osSpTaskStartGo(&task);
    rs64_overlay_restore(1);
    check(__atomic_load_n(&hook_done, __ATOMIC_SEQ_CST) == 1, "restore waited for the graphics task in flight");
}

int main(void) {
    rs64_overlay_snapshot();
    return rs64_test_run();
}

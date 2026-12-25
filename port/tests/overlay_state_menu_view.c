#include "../src/overlay_sections/menu.h"
#include "overlay_state_view.h"

int menuCounter = 5;
char menuName[8] = "BRIDGE";
int menuBss;
static int menuStaticBss;
static float menuStaticData = 2.5f;
int menuArray[64];

int *menuStaticBssAt(void) {
    return &menuStaticBss;
}

float *menuStaticDataAt(void) {
    return &menuStaticData;
}

int *menuStaticLocal(void) {
    static int local = 9;
    return &local;
}

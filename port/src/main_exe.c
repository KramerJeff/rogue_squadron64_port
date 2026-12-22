#include "app_start.h"
#include "debug/debug.h"
#include "debug/mission_event.h"

int main(int argc, char **argv) {
    rs64_debug_install();
    rs64_mission_event_install();
    return rs64_main(argc, argv);
}

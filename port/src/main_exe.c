#include "app_start.h"
#include "debug/debug.h"

int main(int argc, char **argv) {
    rs64_debug_install();
    return rs64_main(argc, argv);
}

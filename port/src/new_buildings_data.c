__asm__(".section .rodata,\"a\"\n"
        ".balign 16\n"
        ".global rs64_buildings_file\n"
        ".hidden rs64_buildings_file\n"
        "rs64_buildings_file:\n"
        ".incbin \"" RS64_BUILDINGS_FILE "\"\n"
        ".previous\n");

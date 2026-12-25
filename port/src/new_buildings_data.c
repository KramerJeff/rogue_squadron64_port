#ifdef _WIN32
#define READ_ONLY ".section .rdata,\"dr\"\n"
#define HIDDEN ""
#define BACK ".text\n"
#else
#define READ_ONLY ".section .rodata,\"a\"\n"
#define HIDDEN ".hidden rs64_buildings_file\n"
#define BACK ".previous\n"
#endif

__asm__(READ_ONLY
        ".balign 16\n"
        ".global rs64_buildings_file\n"
        HIDDEN
        "rs64_buildings_file:\n"
        ".incbin \"" RS64_BUILDINGS_FILE "\"\n"
        BACK);

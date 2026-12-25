#ifdef _WIN32
#pragma data_seg("rsmisd$m")
#pragma bss_seg("rsmisb$m")
#else
#pragma clang section data="rs64_ovl_mission_data" bss="rs64_ovl_mission_bss"
#endif

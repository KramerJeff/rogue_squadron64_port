#ifdef _WIN32
#pragma data_seg("rsmend$m")
#pragma bss_seg("rsmenb$m")
#else
#pragma clang section data="rs64_ovl_menu_data" bss="rs64_ovl_menu_bss"
#endif

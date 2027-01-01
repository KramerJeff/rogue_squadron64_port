#include <windows.h>
#include <commctrl.h>

#include "drag.h"

#define TIMER 0x5264
#define SUBCLASS 0x5264

static LRESULT CALLBACK on_message(HWND w, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR draw) {
    switch (message) {
        case WM_ENTERSIZEMOVE:
        case WM_ENTERMENULOOP:
            SetTimer(w, TIMER, USER_TIMER_MINIMUM, NULL);
            break;
        case WM_EXITSIZEMOVE:
        case WM_EXITMENULOOP:
            KillTimer(w, TIMER);
            break;
        case WM_TIMER:
            if (wp == TIMER) {
                ((void (*)(void))draw)();
                return 0;
            }
            break;
        case WM_NCDESTROY:
            KillTimer(w, TIMER);
            RemoveWindowSubclass(w, on_message, id);
            break;
    }
    return DefSubclassProc(w, message, wp, lp);
}

int rs64_windows_draw_while_held(void *hwnd, void (*draw)(void)) {
    return SetWindowSubclass(hwnd, on_message, SUBCLASS, (DWORD_PTR)draw) ? 0 : -1;
}

#include <windows.h>

#include "../src/windows/drag.h"
#include "rs64_test.h"

static int draws;

static void draw(void) {
    draws++;
}

static void run_for(DWORD ms) {
    DWORD end = GetTickCount() + ms;
    MSG m;
    while ((int)(end - GetTickCount()) > 0) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            DispatchMessageA(&m);
        }
        Sleep(1);
    }
}

static HWND open_window(void) {
    HWND w = CreateWindowA("STATIC", "drag", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, NULL, NULL);
    CHECK(w != NULL);
    CHECK(rs64_windows_draw_while_held(w, draw) == 0);
    draws = 0;
    return w;
}

static void held_between(UINT enter, UINT leave) {
    HWND w = open_window();
    run_for(100);
    CHECK(draws == 0);
    SendMessageA(w, enter, 0, 0);
    run_for(300);
    CHECK(draws >= 8);
    SendMessageA(w, leave, 0, 0);
    draws = 0;
    run_for(100);
    CHECK(draws == 0);
    DestroyWindow(w);
}

TEST(the_game_draws_while_the_window_is_dragged) {
    held_between(WM_ENTERSIZEMOVE, WM_EXITSIZEMOVE);
}

TEST(the_game_draws_while_the_window_menu_is_open) {
    held_between(WM_ENTERMENULOOP, WM_EXITMENULOOP);
}

TEST(closing_a_held_window_stops_the_drawing) {
    HWND w = open_window();
    SendMessageA(w, WM_ENTERSIZEMOVE, 0, 0);
    DestroyWindow(w);
    draws = 0;
    run_for(100);
    CHECK(draws == 0);
}

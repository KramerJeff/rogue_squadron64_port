#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "../src/input/input.h"
#include "../src/present.h"

#undef errno

#include "rs64_test.h"

static int requests;
static int last_request;
static int hushes;
static int hushed_before_request;

void rs64_game_request_pause(int pause) {
    requests++;
    last_request = pause;
    hushed_before_request = hushes > 0;
}

void rs64_game_hush(void) {
    hushes++;
}

int rs64_game_paused(void) {
    return 0;
}

int rs64_game_pause_requested(void) {
    return 0;
}

void rs64_input_state(RS64InputState *s) {
    memset(s, 0, sizeof(*s));
}

static void expect(int event, int pause, const char *what) {
    int before = requests;
    rs64_present_window_event(event);
    check(requests == before + 1 && last_request == pause, what);
    check(rs64_present_surface_ok() == !pause, what);
}

TEST(app_events) {
    int before = requests;

    hushes = 0;
    rs64_present_app_event(SDL_APP_WILLENTERBACKGROUND);
    check(hushes == 1, "going to the background silences sound and rumble at once");
    check(requests == before + 1 && last_request == 1 && hushed_before_request,
          "going to the background then asks for a pause");
    check(!rs64_present_surface_ok(), "going to the background loses the surface");
    rs64_present_app_event(SDL_APP_DIDENTERFOREGROUND);
    check(requests == before + 2 && last_request == 0, "coming back asks for a resume");
    check(rs64_present_surface_ok(), "coming back restores the surface");
    before = requests;
    rs64_present_app_event(SDL_APP_DIDENTERBACKGROUND);
    rs64_present_app_event(SDL_APP_WILLENTERFOREGROUND);
    rs64_present_app_event(SDL_APP_LOWMEMORY);
    check(requests == before && hushes == 1, "other app events do nothing");
}

TEST(window_events_pause_and_resume) {
    int before;

    expect(SDL_WINDOWEVENT_MINIMIZED, 1, "minimised pauses");
    expect(SDL_WINDOWEVENT_RESTORED, 0, "restored resumes");
    expect(SDL_WINDOWEVENT_HIDDEN, 1, "hidden pauses");
    expect(SDL_WINDOWEVENT_SHOWN, 0, "shown resumes");
    expect(SDL_WINDOWEVENT_MINIMIZED, 1, "minimised again pauses");
    expect(SDL_WINDOWEVENT_MAXIMIZED, 0, "maximised resumes");
    before = requests;
    rs64_present_window_event(SDL_WINDOWEVENT_MOVED);
    rs64_present_window_event(SDL_WINDOWEVENT_FOCUS_LOST);
    check(requests == before, "other window events request nothing");
}

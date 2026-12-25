#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "../src/app_pause.h"
#include "../src/input/input.h"
#include "../src/panel.h"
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

TEST(choreographer_idle_wakes_while_a_pause_needs_the_panel) {
    check(rs64_present_idle_kind(1, 0, 0, 1) == RS64_IDLE_TICK,
          "a pause asked for with the panel not yet drawn wakes the present thread every frame");
    check(rs64_present_idle_kind(1, 0, 1, 0) == RS64_IDLE_TICK, "an open panel wakes the present thread every frame");
    check(rs64_present_idle_kind(1, 0, 1, 1) == RS64_IDLE_TICK, "a paused game with the panel open keeps drawing it");
    check(rs64_present_idle_kind(1, 0, 0, 0) == RS64_IDLE_SLEEP, "play with the Choreographer waits for work");
    check(rs64_present_idle_kind(1, 1, 0, 1) == RS64_IDLE_SWAP, "swap pacing keeps its idle swaps while paused");
    check(rs64_present_idle_kind(0, 0, 0, 1) == RS64_IDLE_POLL, "the timer path keeps its 16 ms poll");
}

TEST(every_idle_wait_is_bounded) {
    long long frame = 1000000000LL / 60;
    long long sleep = rs64_present_idle_wait_ns(RS64_IDLE_SLEEP, 0);

    check(sleep > 0 && sleep <= 100000000LL, "a missed wake while waiting for work is recovered within 100 ms");
    check(rs64_present_idle_wait_ns(RS64_IDLE_TICK, 0) == frame, "an open panel or a pause wakes every frame");
    check(rs64_present_idle_wait_ns(RS64_IDLE_POLL, 0) == 16000000LL, "the timer path keeps its 16 ms poll");
    check(rs64_present_idle_wait_ns(RS64_IDLE_SWAP, -5) == 0, "a past idle swap is due now");
    check(rs64_present_idle_wait_ns(RS64_IDLE_SWAP, 4000000LL) == 4000000LL, "an idle swap waits until it is due");
    check(rs64_present_idle_wait_ns(RS64_IDLE_SWAP, 400000000LL) == frame, "a far idle swap still polls every frame");
}

static void tap_select(void) {
    RS64InputState in;

    memset(&in, 0, sizeof(in));
    in.buttons = RS64_PAD_BACK;
    rs64_panel_input(&in);
    in.buttons = 0;
    rs64_panel_input(&in);
}

TEST(going_away_asks_for_the_pause_menu) {
    rs64_app_pause_take(0);
    rs64_present_app_event(SDL_APP_WILLENTERBACKGROUND);
    check(rs64_app_pause_take(1), "going to the background asks for the pause menu");
    rs64_present_app_event(SDL_APP_DIDENTERFOREGROUND);
    check(!rs64_app_pause_take(1), "coming back does not ask again");
    rs64_present_window_event(SDL_WINDOWEVENT_MINIMIZED);
    check(rs64_app_pause_take(1), "minimising asks for the pause menu");
    rs64_present_window_event(SDL_WINDOWEVENT_RESTORED);
    check(!rs64_app_pause_take(1), "restoring does not ask again");
}

TEST(going_away_from_the_panel_asks_for_no_pause_menu) {
    rs64_app_pause_take(0);
    tap_select();
    check(rs64_panel_open(), "the panel is open");
    rs64_present_window_event(SDL_WINDOWEVENT_MINIMIZED);
    check(!rs64_app_pause_take(1), "minimising with the panel open asks for no pause menu");
    rs64_present_window_event(SDL_WINDOWEVENT_RESTORED);
    check(last_request == 1, "the panel keeps the game stopped");
    rs64_present_window_event(SDL_WINDOWEVENT_HIDDEN);
    rs64_present_app_event(SDL_APP_WILLENTERBACKGROUND);
    check(!rs64_app_pause_take(1), "hiding and going to the background with the panel open ask for no pause menu");
    rs64_present_app_event(SDL_APP_DIDENTERFOREGROUND);
    rs64_present_window_event(SDL_WINDOWEVENT_SHOWN);
    check(last_request == 1, "coming back from the background keeps the game stopped behind the panel");
    tap_select();
    check(!rs64_panel_open() && last_request == 0, "closing the panel starts the game");
    check(!rs64_app_pause_take(1), "closing the panel brings no pause menu");
}

TEST(a_pause_menu_due_before_the_panel_opened_stays_due) {
    rs64_app_pause_take(0);
    rs64_present_app_event(SDL_APP_WILLENTERBACKGROUND);
    rs64_present_app_event(SDL_APP_DIDENTERFOREGROUND);
    tap_select();
    rs64_present_app_event(SDL_APP_WILLENTERBACKGROUND);
    rs64_present_app_event(SDL_APP_DIDENTERFOREGROUND);
    tap_select();
    check(rs64_app_pause_take(1), "the pause menu from the trip without the panel is still to come");
}

TEST(closing_the_bottom_window_closes_only_that_window) {
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_CLOSE, 2, 1, 2) == RS64_EVENT_CLOSE_BOTTOM,
          "closing the bottom window closes the bottom window");
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_CLOSE, 1, 1, 2) == RS64_EVENT_QUIT,
          "closing the main window quits");
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_CLOSE, 1, 1, 0) == RS64_EVENT_QUIT,
          "closing the main window quits with the bottom window gone");
    check(rs64_present_event_goes_to(SDL_QUIT, 0, 0, 1, 2) == RS64_EVENT_QUIT, "a quit from the system quits");
}

TEST(events_reach_their_own_window) {
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_MINIMIZED, 1, 1, 2) == RS64_EVENT_MAIN,
          "the main window's events reach the main window");
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_MINIMIZED, 2, 1, 2) == RS64_EVENT_BOTTOM,
          "the bottom window's events reach the bottom window");
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_HIDDEN, 2, 1, 0) == RS64_EVENT_NONE,
          "a late event of a closed bottom window does not pause the game");
    check(rs64_present_event_goes_to(SDL_WINDOWEVENT, SDL_WINDOWEVENT_CLOSE, 2, 1, 0) == RS64_EVENT_NONE,
          "a second close of the bottom window does not quit");
    check(rs64_present_event_goes_to(SDL_KEYDOWN, 0, 1, 1, 2) == RS64_EVENT_NONE, "other events go nowhere");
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

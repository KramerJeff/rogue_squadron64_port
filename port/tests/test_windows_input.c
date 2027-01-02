#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "../src/input/input.h"
#include "../src/bottom/page.h"
#include "../src/look_toggle.h"
#include "../src/panel.h"
#include "../src/input/script.h"

#include "rs64_test.h"

void rs64_panel_input(const RS64InputState *in) {
}

int rs64_panel_swallowing(void) {
    return 0;
}

void rs64_bottom_page_input(int held, int back, int blocked) {
}

void rs64_look_toggle_input(int held, int blocked) {
}

int rs64_script_poll(OSContPad *out) {
    return 0;
}

TEST(a_gamepad_plugged_in_after_the_start_is_read) {
    RS64InputState s;
    SDL_Joystick *pad;
    int index;

    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    rs64_input_start();
    check(SDL_WasInit(SDL_INIT_GAMECONTROLLER) != 0, "SDL reads gamepads");
    check(SDL_GetHintBoolean(SDL_HINT_JOYSTICK_THREAD, SDL_FALSE), "gamepads are watched on SDL's own thread");
    rs64_input_state(&s);
    index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                      SDL_CONTROLLER_BUTTON_MAX, 0);
    check(index >= 0, "a virtual gamepad can be plugged in");
    pad = SDL_JoystickOpen(index);
    check(pad != NULL, "the virtual gamepad opens");
    SDL_JoystickSetVirtualButton(pad, SDL_CONTROLLER_BUTTON_A, 1);
    SDL_JoystickSetVirtualAxis(pad, SDL_CONTROLLER_AXIS_LEFTX, 20000);
    rs64_input_state(&s);
    SDL_JoystickUpdate();
    rs64_input_state(&s);
    check((s.buttons & RS64_PAD_A) != 0, "its A button is read");
    check((s.buttons & RS64_PAD_B) == 0, "its B button is not held");
    check(s.lx == 20000, "its left stick is read");
}

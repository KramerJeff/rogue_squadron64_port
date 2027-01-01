#include <SDL.h>
#include <string.h>

#include "../src/panel.h"
#include "../src/text_entry.h"

#include "rs64_test.h"

static int typing;
static char typed[64];
static int last_key = -1;

int rs64_panel_typing(void) {
    return typing;
}

void rs64_panel_type(const char *text) {
    strncat(typed, text, sizeof(typed) - strlen(typed) - 1);
}

void rs64_panel_type_key(int key) {
    last_key = key;
}

static int key(SDL_Keycode sym, int mod) {
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = SDL_KEYDOWN;
    e.key.keysym.sym = sym;
    e.key.keysym.mod = (Uint16)mod;
    last_key = -1;
    rs64_text_entry_event(&e);
    return last_key;
}

TEST(events_reach_the_rename) {
    SDL_Event e;

    memset(&e, 0, sizeof(e));
    e.type = SDL_TEXTINPUT;
    strcpy(e.text.text, "Ab");
    rs64_text_entry_event(&e);
    check(strcmp(typed, "Ab") == 0, "text is typed");
    check(key(SDLK_BACKSPACE, 0) == RS64_PANEL_KEY_ERASE, "Backspace erases");
    check(key(SDLK_RETURN, 0) == RS64_PANEL_KEY_SAVE, "Enter saves");
    check(key(SDLK_KP_ENTER, 0) == RS64_PANEL_KEY_SAVE, "so does the keypad's");
    check(key(SDLK_ESCAPE, 0) == RS64_PANEL_KEY_CANCEL, "Escape cancels");
    check(key(SDLK_x, 0) == -1, "a letter key is only text");
}

TEST(the_keyboard_comes_up_once_per_rename) {
    check(SDL_setenv("SDL_VIDEODRIVER", "dummy", 1) == 0 && SDL_Init(SDL_INIT_VIDEO) == 0, "SDL starts");
    SDL_StopTextInput();
    rs64_text_entry_follow();
    check(!SDL_IsTextInputActive(), "no keyboard without a rename");
    typing = 1;
    rs64_text_entry_follow();
    check(SDL_IsTextInputActive(), "a rename brings it up");
    SDL_StopTextInput();
    rs64_text_entry_follow();
    check(!SDL_IsTextInputActive(), "a keyboard the player closed stays closed");
    typing = 0;
    rs64_text_entry_follow();
    typing = 1;
    rs64_text_entry_follow();
    check(SDL_IsTextInputActive(), "the next rename brings it up again");
    typing = 0;
    rs64_text_entry_follow();
    check(!SDL_IsTextInputActive(), "the end of the rename puts it away");
    SDL_Quit();
}

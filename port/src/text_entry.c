#include "text_entry.h"

#ifdef RS64_HAVE_SDL2
#include <SDL_events.h>
#include <SDL_keyboard.h>

#include "panel.h"

static int following;

void rs64_text_entry_event(const SDL_Event *e) {
    if (e->type == SDL_TEXTINPUT) {
        rs64_panel_type(e->text.text);
    } else if (e->type == SDL_KEYDOWN) {
        switch (e->key.keysym.sym) {
        case SDLK_BACKSPACE:
            rs64_panel_type_key(RS64_PANEL_KEY_ERASE);
            break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            rs64_panel_type_key(RS64_PANEL_KEY_SAVE);
            break;
        case SDLK_ESCAPE:
            rs64_panel_type_key(RS64_PANEL_KEY_CANCEL);
            break;
        default:
            break;
        }
    }
}

void rs64_text_entry_follow(void) {
    int typing = rs64_panel_typing();

    if (typing == following) {
        return;
    }
    following = typing;
    if (typing) {
        SDL_StartTextInput();
    } else {
        SDL_StopTextInput();
    }
}
#endif

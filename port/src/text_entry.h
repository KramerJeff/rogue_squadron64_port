#ifndef RS64_PORT_TEXT_ENTRY_H
#define RS64_PORT_TEXT_ENTRY_H

union SDL_Event;

void rs64_text_entry_event(const union SDL_Event *e);
void rs64_text_entry_follow(void);

#endif

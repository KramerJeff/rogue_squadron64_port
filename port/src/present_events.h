#ifndef RS64_PRESENT_EVENTS_H
#define RS64_PRESENT_EVENTS_H

enum { RS64_SHOW_ASKED, RS64_SHOW_SWAP, RS64_SHOW_SWAPPED, RS64_SHOW_NO_WINDOW, RS64_SHOW_LOST };

extern void (*rs64_present_show_hook)(int event);

void rs64_present_app_event(unsigned int type);

#endif

#ifndef RS64_BOTTOM_PAGE_H
#define RS64_BOTTOM_PAGE_H

enum { RS64_PAGE_FLIGHT, RS64_PAGE_MEDALS };

void rs64_bottom_page_allow(int allow);
void rs64_bottom_page_input(int held, int swallowed);
void rs64_bottom_page_follow_setting(void);
void rs64_bottom_page_press(void);
int rs64_bottom_page(void);
int rs64_bottom_page_drops(void);

#endif

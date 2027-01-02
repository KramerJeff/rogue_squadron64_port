#ifndef RS64_BOTTOM_PAGE_H
#define RS64_BOTTOM_PAGE_H

enum { RS64_PAGE_FLIGHT, RS64_PAGE_PERFORMANCE, RS64_PAGE_MEDALS, RS64_PAGES, RS64_PAGE_NONE = -1 };

void rs64_bottom_page_allow(int allow, int medals);
void rs64_bottom_page_input(int next, int back, int swallowed);
void rs64_bottom_page_follow_setting(void);
void rs64_bottom_page_press(void);
int rs64_bottom_page_there(int which, int medals);
void rs64_bottom_page_around(int which, int medals, int *prev, int *next);
int rs64_bottom_page(void);
int rs64_bottom_page_drops(void);

#endif

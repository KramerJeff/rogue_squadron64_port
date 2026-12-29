#ifndef RS64_BOTTOM_PAGE_H
#define RS64_BOTTOM_PAGE_H

enum { RS64_PAGE_FLIGHT, RS64_PAGE_PERFORMANCE, RS64_PAGE_MEDALS, RS64_PAGES };

void rs64_bottom_page_allow(int allow, int medals);
void rs64_bottom_page_input(int held, int swallowed);
void rs64_bottom_page_follow_setting(void);
void rs64_bottom_page_press(void);
int rs64_bottom_page(void);
int rs64_bottom_page_drops(void);

#endif

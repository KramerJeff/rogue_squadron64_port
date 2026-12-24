#ifndef RS64_EXTRA_TRIANGLES_H
#define RS64_EXTRA_TRIANGLES_H

#define RS64_EXTRA_TRIANGLES_MAX 20000

int rs64_extra_triangles_parse(const char *text);
void rs64_extra_triangles_set(int count);
void rs64_extra_triangles_step(int frame);
unsigned int rs64_extra_triangles_list(unsigned int list);
void rs64_extra_triangles_install(void);

#endif

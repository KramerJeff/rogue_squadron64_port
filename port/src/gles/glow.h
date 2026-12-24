#ifndef RS64_GLOW_H
#define RS64_GLOW_H

int rs64_gles_glow_begin(int width, int height, int *glow_width, int *glow_height);
void rs64_gles_glow_end(int strength, unsigned int fbo, int width, int height);
void rs64_gles_glow_forget(void);

#endif

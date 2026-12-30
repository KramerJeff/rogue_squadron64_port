#ifndef RS64_AUDIO_SINK_H
#define RS64_AUDIO_SINK_H

enum { RS64_SINK_NULL, RS64_SINK_SDL };

int rs64_audio_sink_open(int kind, const char *dump_path);
void rs64_audio_sink_pause(int paused);
int rs64_audio_sink_paused(void);
unsigned long rs64_audio_sink_written(void);

#endif

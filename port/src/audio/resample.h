#ifndef RS64_AUDIO_RESAMPLE_H
#define RS64_AUDIO_RESAMPLE_H

#include "PR/ultratypes.h"

#define RS64_DMEM_HALVES 0x800

void rs64_resample_scalar(const s16 *mem, const u16 *sample, const u16 *filter, s16 *out);
void rs64_resample(const s16 *mem, const u16 *sample, const u16 *filter, s16 *out);
s16 rs64_mix_scalar(s16 *bus, const s16 *in, const s16 *vol);
s16 rs64_mix(s16 *bus, const s16 *in, const s16 *vol);

#endif

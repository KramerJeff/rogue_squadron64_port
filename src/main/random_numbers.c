// The game RNG: a 32-bit multiplicative generator (seed *= 0xA8351D63, 15 bits returned from bit 6). setRngSeed
// reseeds it: mainGameLoop with 1 at boot, initMission with 1 before a demo mission.
#include "common.h"

#include "main/random_numbers.h"

u32 rngSeed = 0;

static u32 padding_junk[] UNUSED = {
    0x24C63560,
    0x3C02801A,
    0x2442F240
};

// These functions have `nop`s filling the delay slot after the `jr ra` instruction
// I saw this a lot with GCC 2.7.2SN, but not with GCC 2.8.1SN
// Given that the .data in this file (the rngSeed variable) is awkardly placed directly
//   after the .text section, I wonder if  this was some statically linked library?

u16 rand(void) {
    rngSeed *= 0xA8351D63;
    return (rngSeed >> 6) & 0x7FFF;
}

void setRngSeed(u32 seed) {
    rngSeed = seed;
}

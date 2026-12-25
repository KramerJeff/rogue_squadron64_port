#include <math.h>
#include <stdlib.h>

#include <PR/ultratypes.h>

#include "../src/land_grain.h"

#include "rs64_test.h"

static s8 *level_of(int level) {
    int size = RS64_LAND_GRAIN_SIZE >> level;
    s8 *texels = malloc((size_t)size * (size_t)size * 4);

    rs64_land_grain(level, texels);
    return texels;
}

static float at(const s8 *texels, int size, int x, int y, int channel) {
    return texels[((y & (size - 1)) * size + (x & (size - 1))) * 4 + channel] / 127.0f;
}

static float strength(int level, int channel, float *mean) {
    int size = RS64_LAND_GRAIN_SIZE >> level;
    s8 *texels = level_of(level);
    double sum = 0;
    double squares = 0;
    int i;

    for (i = 0; i < size * size; i++) {
        float v = texels[i * 4 + channel] / 127.0f;
        sum += v;
        squares += v * v;
    }
    free(texels);
    *mean = (float)(sum / size / size);
    return (float)sqrt(squares / size / size);
}

TEST(it_repeats_without_a_seam) {
    int size = RS64_LAND_GRAIN_SIZE;
    s8 *texels = level_of(0);
    float inside = 0;
    float seam = 0;
    int channel;
    int i;
    int k;

    for (channel = 0; channel < 3; channel++) {
        for (i = 0; i < size; i++) {
            for (k = 0; k < size - 1; k += 31) {
                inside = fmaxf(inside, fabsf(at(texels, size, k + 1, i, channel) - at(texels, size, k, i, channel)));
            }
            seam = fmaxf(seam, fabsf(at(texels, size, size, i, channel) - at(texels, size, size - 1, i, channel)));
            seam = fmaxf(seam, fabsf(at(texels, size, i, size, channel) - at(texels, size, i, size - 1, channel)));
        }
    }
    free(texels);
    checkf(seam > 0 && seam <= inside * 1.1f, "the edges join: %f, inside %f", seam, inside);
}

TEST(the_slopes_follow_the_heights) {
    int size = RS64_LAND_GRAIN_SIZE;
    s8 *texels = level_of(0);
    int channel;

    for (channel = 0; channel < 2; channel++) {
        double both = 0;
        double slopes = 0;
        double rises = 0;
        int x;
        int y;
        for (y = 0; y < size; y += 3) {
            for (x = 0; x < size; x++) {
                float rise = at(texels, size, x + !channel, y + channel, 2) - at(texels, size, x - !channel, y - channel, 2);
                float slope = at(texels, size, x, y, channel);
                both += rise * slope;
                slopes += slope * slope;
                rises += rise * rise;
            }
        }
        checkf(both / sqrt(slopes * rises) > 0.9, "direction %d agrees: %f", channel, both / sqrt(slopes * rises));
    }
    free(texels);
}

TEST(it_is_as_strong_as_the_sums_it_replaces) {
    static const float value[RS64_LAND_GRAIN_LEVELS] = {0.228f, 0.187f, 0.185f, 0.185f};
    int level;

    for (level = 0; level < RS64_LAND_GRAIN_LEVELS; level++) {
        float mean;
        float found = strength(level, 2, &mean);
        checkf(fabsf(found - value[level]) < 0.012f, "level %d has strength %f", level, found);
        checkf(fabsf(mean) < 0.01f, "level %d does not change the brightness: %f", level, mean);
    }
}

TEST(no_slope_is_cut_off) {
    int size = RS64_LAND_GRAIN_SIZE;
    s8 *texels = level_of(0);
    int cut = 0;
    int i;

    for (i = 0; i < size * size * 4; i++) {
        cut += abs(texels[i]) >= 127;
    }
    free(texels);
    checkf(cut == 0, "%d numbers at the limit", cut);
}

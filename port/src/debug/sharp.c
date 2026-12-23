#include <stdlib.h>
#include <string.h>

#include "../gles/gles.h"
#include "debug.h"

void rs64_sharp_textures_from_env(void) {
    const char *v = getenv("RS64_SHARP_TEXTURES");

    if (v != NULL && strcmp(v, "1") == 0) {
        rs64_gles_set_sharp_textures(1);
    }
}

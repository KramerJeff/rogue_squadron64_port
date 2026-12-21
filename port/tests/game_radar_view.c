#include "mission_overlay/radar_display.c"

#include <stddef.h>

static u8 radarTarget[0x20];

void *getLevelDatItemByName(char *name) {
    if (name[0] == 'a' && name[1] == 't' && name[2] == '1' && name[3] == 0) {
        return radarTarget;
    }
    return NULL;
}

_Static_assert(offsetof(struct UnkRegisteredObject, pos) == 0x10, "radar marker position");
_Static_assert(offsetof(struct UnkRegisteredObject, linkedItem) == 0x2C, "radar marker linked item word");
_Static_assert(offsetof(struct UnkRegisteredObject, reqBool) == 0x30, "radar marker required boolean");
_Static_assert(offsetof(struct UnkRegisteredObject, maxCount) == 0x44, "radar marker maximum count");

void *rs64t_radar_register(u32 *item) {
    gRadarObjectiveMarkerCount = 0;
    registerRadarObjectiveMarker((struct UnkRegisteredObject *)item);
    return radarTarget;
}

u32 rs64t_radar_centre_st_word(void) {
    static struct Radar radar;
    f32 craft[3] = {0.5f, 0.0f, 0.0f};

    updateRadarMapTexCoords(&radar, craft, 1.0f, 0.0f, 1.0f);
    return *(u32 *)((u8 *)&((struct RadarFaceView *)radar.faces)[8] + offsetof(struct RadarFaceView, tc));
}

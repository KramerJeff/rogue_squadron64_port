#include "main/debris_npcs.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CameraObject, viewMode, struct MeCamera, viewMode);
RS64_PLACE_INSIDE(struct CameraObject, mtx.m, 0x24, struct MeCamera, pos);

RS64_SAME_FIELD(struct object_entry, meshdef0, struct UnkDatMesh, info);

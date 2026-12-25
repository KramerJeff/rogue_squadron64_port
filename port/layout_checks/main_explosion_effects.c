#include "main/explosion_effects.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CameraObject, mtx, struct UnkCameraObject, view);

RS64_SAME_PLACE(struct object_entry, bfloat_list[0], struct UnkLimbModel, boundsMin);
RS64_SAME_PLACE(struct object_entry, bfloat_list[3], struct UnkLimbModel, boundsMax);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct UnkLimbObject, objectEntry);
RS64_SAME_FIELD(struct MeshInstance, meshdef0[0].mtx, struct UnkLimbObject, mtx);

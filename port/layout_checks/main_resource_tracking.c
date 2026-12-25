#include "main/resource_tracking.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct meshdef1, flags, struct OverlayMeshModel, flags);
RS64_SAME_FIELD(struct meshdef1, facegroup_pointer, struct OverlayMeshModel, mesh);
RS64_SAME_PLACE(struct meshdef1, vertex_pointers, struct OverlayMeshModel, positions);

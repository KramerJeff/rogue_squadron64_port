#include "mission_overlay/cockpit_model.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CockpitLightState, obj, struct CockpitNpc, obj);
RS64_SAME_FIELD(struct CockpitLightState, player, struct CockpitNpc, player);
RS64_SAME_PLACE(struct CockpitLightState, sway, struct CockpitNpc, swayX);
RS64_PLACE_INSIDE(struct CockpitLightState, sway, 0x4, struct CockpitNpc, swayY);
RS64_PLACE_INSIDE(struct CockpitLightState, sway, 0x8, struct CockpitNpc, swayZ);
RS64_SAME_FIELD(struct CockpitLightState, timer, struct CockpitNpc, timer);

RS64_SAME_FIELD(struct MeshInstance, meshdef0[0].mtx, struct CockpitModel, mtx);

RS64_SAME_PLACE(struct MeshInstance, meshdef0, struct CockpitMesh, node);

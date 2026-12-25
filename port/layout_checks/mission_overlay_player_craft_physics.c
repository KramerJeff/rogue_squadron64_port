#include "mission_overlay/player_craft_physics.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CameraObject, flags, struct CameraViewModeView, unk0);
RS64_SAME_FIELD(struct CameraObject, motionMode, struct CameraViewModeView, unk2);
RS64_SAME_FIELD(struct CameraObject, viewMode, struct CameraViewModeView, viewMode);

RS64_SAME_FIELD(struct player_struct, inner.stateFlags.flags, struct PlayerCraftFlagsView, craftFlags);

RS64_SAME_FIELD(struct inner_player_struct, groundNormals, struct PlayerNormalView, n);

RS64_SAME_FIELD(struct player_struct, inner.pushVelocity, struct UnkPlayerSlotPos, pushVelocity);

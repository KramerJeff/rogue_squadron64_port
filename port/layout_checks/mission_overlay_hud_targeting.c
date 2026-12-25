#include "mission_overlay/hud_targeting.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct hud_struct, secondaryWeapon, struct HudInstance, secondaryWeapon);
RS64_SAME_FIELD(struct hud_struct, secondaryWeaponState, struct HudInstance, secondaryWeaponState);
RS64_SAME_FIELD(struct hud_struct, secondaryWeaponCount, struct HudInstance, secondaryWeaponCount);
RS64_SAME_FIELD(struct hud_struct, secondaryWeaponReset, struct HudInstance, secondaryWeaponReset);
RS64_SAME_FIELD(struct hud_struct, secondaryWeaponIsAdvanced, struct HudInstance, secondaryWeaponIsAdvanced);
RS64_SAME_FIELD(struct hud_struct, crosshairOnOff, struct HudInstance, crosshairOnOff);
RS64_SAME_FIELD(struct hud_struct, fireOnRelease, struct HudInstance, fireOnRelease);
RS64_SAME_FIELD(struct hud_struct, released, struct HudInstance, released);
RS64_SAME_PLACE(struct hud_struct, fade, struct HudInstance, fade);
RS64_SAME_FIELD(struct hud_struct, texture_ids, struct HudInstance, texture_ids);
RS64_SAME_FIELD(struct hud_struct, timer, struct HudInstance, timer);
RS64_SAME_FIELD(struct hud_struct, alpha_scaling, struct HudInstance, alpha_scaling);
RS64_SAME_PLACE(struct hud_struct, outerCrosshairRingElement, struct HudInstance, elements);
RS64_SAME_PLACE(struct hud_struct, unknown_words208, struct HudInstance, target);
RS64_PLACE_INSIDE(struct hud_struct, unknown_words208, 0x2, struct HudInstance, unk20A);
RS64_PLACE_INSIDE(struct hud_struct, unknown_words208, 0x4, struct HudInstance, lockTimer);
RS64_SAME_FIELD(struct hud_struct, locked, struct HudInstance, locked);
RS64_SAME_FIELD(struct hud_struct, fireUnguided, struct HudInstance, unk211);
RS64_SAME_FIELD(struct hud_struct, lockSlot, struct HudInstance, lockSlot);
RS64_SAME_FIELD(struct hud_struct, switchTimer, struct HudInstance, switchTimer);
RS64_SAME_FIELD(struct hud_struct, chargeTime, struct HudInstance, chargeTime);
RS64_SAME_FIELD(struct hud_struct, targetPos, struct HudInstance, targetPos);
RS64_SAME_FIELD(struct hud_struct, hasImpact, struct HudInstance, hasImpact);
RS64_SAME_PLACE(struct hud_struct, unk229, struct HudInstance, unk229);
RS64_SAME_FIELD(struct hud_struct, holdTime, struct HudInstance, holdTime);
RS64_SAME_FIELD(struct hud_struct, node, struct HudInstance, node);
RS64_SAME_FIELD(struct hud_struct, audioActive, struct HudInstance, audioActive);

RS64_SAME_PLACE(struct hud_struct, secondaryWeapon, struct HudUiElementView, unk00);
RS64_SAME_PLACE(struct hud_struct, outerCrosshairRingElement, struct HudUiElementView, elements);

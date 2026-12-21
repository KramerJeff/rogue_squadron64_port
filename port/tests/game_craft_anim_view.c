#include "mission_overlay/craft_animation_slots.c"

#include <stddef.h>

_Static_assert(offsetof(CraftGlowNode, flags) == offsetof(struct meshdef1, flags), "glow node flags");
_Static_assert(offsetof(CraftGlowNode, mesh) == offsetof(struct meshdef1, facegroup_pointer), "glow node face group");
_Static_assert(offsetof(CraftGlowNode, verts) == offsetof(struct meshdef1, vertex_pointers), "glow node vertices");
_Static_assert(offsetof(CraftGlowMesh, faces) == offsetof(struct facegroup, face_offset), "glow mesh faces");
_Static_assert(offsetof(CraftGlowMesh, faceCount) == offsetof(struct facegroup, face_count), "glow mesh face count");

void rs64t_craft_anim_request(u8 mode) {
    gCraftAnimationSlots[0].requestedMode = mode;
}

u8 rs64t_craft_glow_quads(s16 *center) {
    center[0] = gPlayerEngineGlow.centers[0][0];
    center[1] = gPlayerEngineGlow.centers[0][1];
    center[2] = gPlayerEngineGlow.centers[0][2];
    return gPlayerEngineGlow.quadCount;
}

f32 rs64t_craft_glow_prev_speed(void) {
    return gPlayerEngineGlow.prevSpeed;
}

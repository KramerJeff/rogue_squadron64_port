#include "mission_overlay/hud_and_pause_menu.c"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "../src/lit_faces.h"
#include "dat.h"

#include "rs64_test.h"

void *rs64t_radar_register(u32 *item);

void rs64t_parse_triggers(u32 *list, s32 count);
extern struct UnkRegisteredObject *gRadarObjectiveMarkers[];
extern s16 gRadarObjectiveMarkerCount;

int rs64t_cockpit_timer_setter(void);

int rs64t_cockpit_nudge(f32 *sway);

struct MissionState gMissionState;
struct GameSettings gGameSettings;
enum Level gCurrentLevel;

RS64_ZERO_STUB(spawnNpcOfType);

u32 rs64t_radar_centre_st_word(void);

void rs64t_cockpit_accumulate(f32 *out);

int rs64t_type1_waits(void);

TEST(scripted_actor_waits_and_name_message_by_name) {
    check(rs64t_type1_waits(), "an actor waits on its boolean or count index, not on the value byte");
}

TEST(pause_menu_views_name_their_fields) {
    check(offsetof(struct PauseRenderTarget, unk04) == offsetof(struct SceneViewCamera, lights), "pause target lights");
    check(offsetof(struct PauseRenderTarget, uiHead) == offsetof(struct SceneViewCamera, lateList), "pause target late list");
    check(offsetof(struct PauseRenderTarget, width) == offsetof(struct SceneViewCamera, width), "pause target width");
    check(offsetof(struct PauseRenderTarget, height) == offsetof(struct SceneViewCamera, height), "pause target height");
    check(offsetof(struct PauseRenderTarget, depth) == offsetof(struct SceneViewCamera, nearPlane), "pause target depth is the near plane");
    check(offsetof(struct PauseMedalObj, mesh) == offsetof(struct MeshInstance, meshdef0), "pause medal node");
    check(offsetof(struct PauseMedalModel, light) == offsetof(struct meshdef1, unk10), "pause medal lights");
}

TEST(cockpit_offsets_follow_the_craft_frame) {
    f32 out[3];
    rs64t_cockpit_accumulate(out);
    check(out[0] == 0.0f && out[1] == 2.0f && out[2] == 3.0f, "cockpit offsets turn with the craft's up and forward axes");
}

TEST(hud_render_payload_is_the_camera_pointer_list) {
    check(offsetof(struct PauseRenderCtx, meshList) == 3 * sizeof(void *), "hud payload: mesh list is the fourth pointer");
    check(offsetof(struct PauseRenderCtx, overlayList) == 4 * sizeof(void *), "hud payload: overlay list is the fifth pointer");
}

TEST(radar_map_st_pairs_read_as_words) {
    check(rs64t_radar_centre_st_word() == ((0x1020u << 16) | 0x1000u), "radar map s/t pair is one word, s high");
}

TEST(pause_lights_read_as_scene_lights) {
    struct Rs64Light *first = (struct Rs64Light *)&gPauseMedalLights.first;
    struct Rs64Light *second = (struct Rs64Light *)&gPauseMedalLights.second;

    check(first->type == 1 && second->type == 1, "pause lights are directional");
    check(offsetof(struct PauseLightNode, dir) == offsetof(struct Rs64Light, dir), "pause lights: dir");
    check(offsetof(struct PauseLightNode, color) == offsetof(struct Rs64Light, color), "pause lights: colour");
    check(offsetof(struct PauseLightNode, range) == offsetof(struct Rs64Light, range), "pause lights: range");
    check(sizeof(struct PauseLightNode) >= sizeof(struct Rs64Light), "pause lights: size");
    check(first->next == second && second->prev == first, "pause lights are linked");
}

TEST(radar_marker_links_its_named_item) {
    static u32 item[0x18];
    void *target;
    item[0x2C / 4] = 0x50;
    item[0x50 / 4] = 0;
    __builtin_memcpy((u8 *)item + 0x50, "at1", 4);
    target = rs64t_radar_register(item);
    check(item[0x2C / 4] == (u32)(uintptr_t)target, "radar marker holds its linked item's address");
    check(item[0x30 / 4] == 0, "radar marker leaves the next word alone");
}

TEST(trigger_list_is_a_list_of_words) {
    static u32 first[0x18];
    static u32 second[0x18];
    static u32 list[2];
    ((u16 *)first)[0] = 0x3A;
    ((u16 *)second)[0] = 0x3A;
    list[0] = (u32)(uintptr_t)first;
    list[1] = (u32)(uintptr_t)second;
    rs64t_parse_triggers(list, 2);
    check(gRadarObjectiveMarkerCount == 2, "both radar markers registered");
    check((void *)gRadarObjectiveMarkers[0] == first && (void *)gRadarObjectiveMarkers[1] == second, "markers are the listed items");
}

TEST(cockpit_part_takes_over_the_node_s_face_list) {
    static struct meshdef1 node;
    static struct facegroup group;
    static HudPt verts[4] = {{0, 0, 0, 0}, {10, 0, 0, 0}, {10, 10, 0, 0}, {0, 10, 0, 0}};
    static u8 part[0x48];
    u8 *nodePtr = (u8 *)&node;
    node.flags = 8;
    node.facegroup_pointer = &group;
    node.vertex_pointers[0] = (struct vertex *)verts;
    initCockpitPartFace(part, &nodePtr, 0);
    check(node.flags == 0x20000, "cockpit node flags: unhidden and marked");
    check((u8 *)group.face_offset == part + 0x20, "cockpit node draws the part's face");
    check(*(u16 *)(part + 0x2C) == 0 && *(u16 *)(part + 0x2E) == 1, "cockpit face corners from the node's vertices");
    check(*(u16 *)(part + 0x30) == 2 && *(u16 *)(part + 0x32) == 3, "cockpit face far corners from the node's vertices");
}

TEST(cockpit_part_corners_match_their_place_in_the_picture) {
    static struct meshdef1 node;
    static struct facegroup group;
    static HudPt verts[4] = {{0, 0, 0, 0}, {10, 0, 0, 0}, {10, 10, 0, 0}, {0, 10, 0, 0}};
    static const u32 want[4] = {0, 0x10000000, 0x10001000, 0x1000};
    struct HudCockpitPart part;
    u8 *nodePtr = (u8 *)&node;
    u32 st[4];
    int i;

    node.facegroup_pointer = &group;
    node.vertex_pointers[0] = (struct vertex *)verts;
    initCockpitPartFace((u8 *)&part, &nodePtr, 1);
    __builtin_memcpy(st, (u8 *)&part.faceFlags + (part.faceLayout & 0x3F) * 4, sizeof(st));
    for (i = 0; i < 4; i++) {
        checkf(st[i] == want[i], "cockpit corner %d: texture word %08x, want %08x", i, (unsigned)st[i], (unsigned)want[i]);
    }
    check(part.texS1 == 0x1000 && part.texT1 == 0 && part.texS3 == 0 && part.texT3 == 0x1000,
          "cockpit part: the names in hud.h say which coordinate is which");
}

TEST(cockpit_views_its_mesh_and_messages_by_name) {
    check(rs64t_cockpit_timer_setter(), "cockpit timer is set by name");
}

TEST(cockpit_nudge_moves_the_sway) {
    f32 sway[2];
    int kept = rs64t_cockpit_nudge(sway);
    check(kept, "cockpit nudge leaves the player index alone");
    check(sway[0] == -0.005f && sway[1] == 0.005f, "cockpit nudge moves the sway");
}

TEST(hud_views_share_one_layout) {
    check(offsetof(struct PauseScreenHud, barTexId) == offsetof(struct HudState, barTexIds), "pause hud: bar texture");
    check(offsetof(struct PauseScreenHud, player) == offsetof(struct HudState, player), "pause hud: player");
    check(offsetof(struct PauseScreenHud, medal) == offsetof(struct HudState, medal), "pause hud: medal");
    check(offsetof(struct PauseScreenHud, medalModel) == offsetof(struct HudState, medalModel), "pause hud: medal model");
    check(offsetof(struct PauseScreenHud, dimState) == offsetof(struct HudState, dimState), "pause hud: dim state");
    check(offsetof(struct PauseScreenHud, objective_highlight_countdown) + sizeof(f32) <= offsetof(struct HudState, cockpit),
          "pause hud ends before the cockpit parts");
    check(sizeof(struct HudState) <= 0x4000, "hud fits its npc data block");
}

TEST(secondary_weapon_info_lands_in_the_hud) {
    static struct HudState hud;
    __builtin_memset(&hud, 0, sizeof(hud));
    gMissionState.secondaryWeapon = SECONDARY_WEAPON_BOMBS;
    setHudSecondaryWeaponInfo((struct HudContext *)&hud);
    check(hud.secondaryWeaponType == SECONDARY_WEAPON_TYPE_BOMB, "secondary weapon type in the hud");
}

TEST(health_indicator_writes_the_hud_colours) {
    static struct HudState hud;
    __builtin_memset(&hud, 0, sizeof(hud));
    hud.player = 0;
    hud.playerHealthPercentage = 1.0f;
    gPlayers[0].inner.currentHealth = 1.0f;
    gPlayers[0].inner.maxHealth = 1.0f;
    gPlayers[0].inner.advancedShieldTimer = 0.0f;
    updateHudHealthIndicator((struct HudContext *)&hud, 0.0f);
    check(hud.colors[2].a == 0xB9 && hud.colors[3].a == 0x5C, "health indicator colours in the hud");
    check(hud.playerHealthPercentage == 1.0f && hud.damageFlashTimer == 0.0f, "health indicator state in the hud");
}

TEST(hidden_at_st_level_lists_no_objectives) {
    s32 i;

    check(sizeof(missionObjectiveTextIds) / sizeof(missionObjectiveTextIds[0]) > 0x14, "objective texts: a row for level 0x14");
    gCurrentLevel = 0x14;
    gMissionState.numMissionObjectives = 9;
    spawnHudNpc();
    check(gMissionState.numMissionObjectives == 0, "objective count of level 0x14");
    for (i = 0; i < 4; i++) {
        checkf(missionObjectiveTextIds[gCurrentLevel][i] == 0, "objective text %d of level 0x14", i);
    }
}

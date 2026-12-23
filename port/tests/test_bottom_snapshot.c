#include "mission_overlay/hud_and_pause_menu.c"

#include <pthread.h>
#include <stdio.h>

#include "main/display_list_builder.h"
#include "main/texture_loader.h"

#include "../src/bottom/placement.h"
#include "../src/bottom/snapshot.h"

struct MissionState gMissionState;
struct GameSettings gGameSettings;
struct SceneViewSlot gSceneViewSlots[1];
enum Level gCurrentLevel;
u32 gMissionFlags;
struct gMaterialSlots *gMaterialSlots;
struct TextureDataSlot *gTextureDataSlots;
u16 **gTextureTluts;
u16 gTextureSlotCount;
u16 gTextureTlutSlotCount;
struct FrameRenderState gFrameRenderState;
struct player_struct gPlayers[1];
u32 gMissionMode;
f32 gMissionElapsedTime;

static struct CameraObject camera;

#include "rs64_test.h"
#define RS64_FIXTURES_NO_LIBC
#include "fixtures.h"

static int vehicle;
static u8 ammo;
static f32 craft[6];
static int minimap_calls;

static u8 palette[0x30] = {
    0x00, 0x00, 0x00, 0x16, 0x16, 0x16, 0x2A, 0x2A, 0x2A, 0x3F, 0x3F, 0x3F,
    0x55, 0x55, 0x55, 0x6A, 0x6A, 0x6A, 0x7F, 0x7F, 0x7F, 0x94, 0x94, 0x94,
    0xAA, 0xAA, 0xAA, 0xBF, 0xBF, 0xBF, 0xD4, 0xD4, 0xD4, 0xE9, 0xE9, 0xE9,
    0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
};

void rs64_milestone(const char *name) {
    (void)name;
}

void renderRadarMinimap(struct Radar *radar) {
    (void)radar;
    minimap_calls++;
}

void advanceRadarArcFadeTimer(struct Radar *radar, f32 dt) {
    (void)radar;
    (void)dt;
}

enum PlayerCraft getPlayerVehicleId(s32 playerId) {
    (void)playerId;
    return vehicle;
}

u8 getHudSecondaryWeaponCount(void) {
    return ammo;
}

u16 getScreenWidth(void) {
    return 320;
}

static char text_buf[300];

char *getGameOrFrontText(s32 textId) {
    int i;

    if (textId == 0x4B) {
        return NULL;
    }
    if (textId == 0x4C) {
        for (i = 0; i < 299; i++) {
            text_buf[i] = 'A' + i % 26;
        }
        text_buf[299] = '\0';
        return text_buf;
    }
    return textId == 0x4A ? "PROTECT THE SHIP" : "LOCATE CRASHED REBEL SHIP";
}

f32 *getPlayerCraftPosition(s32 player) {
    (void)player;
    return craft;
}

static struct HudState hud;
static struct Radar radar;
static struct meshdef0_inner radarMesh;
static struct meshdef0_inner *overlay;
static struct meshdef0_inner *meshes;
static struct PauseRenderTarget target;

static void setup(void) {
    int i;

    __builtin_memset(&hud, 0, sizeof(hud));
    __builtin_memset(&radar, 0, sizeof(radar));
    hud.radarMesh = &radarMesh;
    hud.radar = &radar;
    for (i = 0; i < 0x800; i++) {
        radar.colorIndexes[i] = (u8)(i * 7);
    }
    radar.texture.plte_offset = palette;
    radar.arcBearingDeg = 90.0f;
    radar.arcAlpha = 0.5f;
    radar.faces[8].texture_coordinates[0] = ((u32)(0x1000 | 0x340) << 16) | (0x1000 | 0x0C0);
    craft[3] = 0.0f;
    craft[5] = 3.0f;
    hud.colors[2] = (struct rgba){ 0x4F, 0xD9, 0x26, 0xB9 };
    hud.colors[3] = (struct rgba){ 0xFF, 0xFF, 0x00, 0x5C };
    hud.colors[6] = (struct rgba){ 0xD1, 0xB8, 0x07, 0xFF };
    hud.elems[2].rgba = (struct rgba){ 1, 2, 3, 4 };
    hud.secondaryWeaponType = 2;
    hud.secondaryWeaponLevel = 1;
    hud.texIds[7] = 21;
    hud.texIds[8] = 22;
    hud.texIds[9] = 23;
    for (i = 0; i < 10; i++) {
        hud.fontTexIds[i] = (u16)(30 + i);
    }
    hud.dimState = 0;
    camera.viewMode = 2;
    gSceneViewSlots[0].camera = &camera;
    gCurrentLevel = 3;
    gMissionFlags = 0;
    gMissionState.numLives[0] = 3;
    gMissionState.secondaryWeapon = 2;
    gMissionState.completedObjectiveFlags = 0x5;
    gMissionState.hiddenObjectiveFlags = 0x8;
    gHudOpacity = 1.0f;
    gMissionElapsedTime = 1000.0f;
    vehicle = 1;
    ammo = 12;
}

static void draw(void) {
    struct NpcContext self;
    struct PauseRenderCtx ctx;

    __builtin_memset(&self, 0, sizeof(self));
    __builtin_memset(&ctx, 0, sizeof(ctx));
    __builtin_memset(&target, 0, sizeof(target));
    overlay = NULL;
    meshes = NULL;
    self.ctx = (UNIDENTIFIED_TYPE *)&hud;
    ctx.ui = &target;
    ctx.meshList = &meshes;
    ctx.overlayList = &overlay;
    handleHUD(&self, 4, &ctx);
}

static Rs64BottomState latest(void) {
    Rs64BottomState s;
    __builtin_memset(&s, 0xCD, sizeof(s));
    rs64_bottom_latest(&s);
    return s;
}

TEST(capture_copies_map_palette_and_status) {
    Rs64BottomState s;
    u32 before;

    setup();
    rs64_placement_bottom_available(0);
    before = latest().sequence;
    minimap_calls = 0;
    draw();
    s = latest();
    check(minimap_calls == 1, "the game's minimap still ran");
    check(s.sequence == before + 1, "one capture per draw");
    check(s.in_mission == 1 && s.paused == 0, "in mission, not paused");
    check(s.has_radar == 1, "radar present");
    check(__builtin_memcmp(s.map, radar.colorIndexes, sizeof(s.map)) == 0, "map is colorIndexes as stored");
    check(s.palette[0] == RS64_RGBA(0x00, 0x00, 0x00, 210), "palette 0 black at 210");
    check(s.palette[1] == RS64_RGBA(0x16, 0x16, 0x16, 210), "palette 1 grey at 210");
    check(s.palette[12] == RS64_RGBA(0xFF, 0x00, 0x00, 210), "palette 12 red");
    check(s.palette[13] == RS64_RGBA(0x00, 0xFF, 0x00, 210), "palette 13 green");
    check(s.palette[14] == RS64_RGBA(0x00, 0x00, 0xFF, 210), "palette 14 blue");
    check(((const u8 *)&s.palette[12])[0] == 0xFF && ((const u8 *)&s.palette[12])[3] == 210, "PC byte order r first");
    check(near(s.cone_dir_x, 1.0f, 1e-4f) && near(s.cone_dir_z, 0.0f, 1e-4f), "cone points at bearing 90");
    check(near(s.cone_alpha, 0.5f, 1e-4f), "cone alpha");
    check(near(s.heading_x, 0.0f, 1e-4f) && near(s.heading_z, 1.0f, 1e-4f), "heading from craft velocity");
    check(near(s.map_u, 0x340 / 64.0f, 1e-4f) && near(s.map_v, 0x0C0 / 64.0f, 1e-4f), "map centre in texels");
    check(s.objective_count == 4, "level 3 has four objectives");
    check(s.objectives[0].text_id == 0x4A && s.objectives[3].text_id == 0x4D, "objective text ids");
    check(s.objectives[0].done == 1 && s.objectives[1].done == 0 && s.objectives[2].done == 1, "done flags");
    check(s.objectives[3].hidden == 1 && s.objectives[0].hidden == 0, "hidden flags");
    check(__builtin_strcmp(s.objective_text[0], "PROTECT THE SHIP") == 0, "objective text copied on the game thread");
    check(s.objective_text[1][0] == '\0', "a missing text is empty");
    check(__builtin_strlen(s.objective_text[2]) == 127 && s.objective_text[2][0] == 'A', "a long text is cut at 127");
    check(__builtin_strcmp(s.objective_text[3], "LOCATE CRASHED REBEL SHIP") == 0, "hidden objectives keep their text");
    check(s.shield_upper == RS64_RGBA(0x4F, 0xD9, 0x26, 0xB9), "shield upper from colors[2]");
    check(s.shield_lower == RS64_RGBA(0xFF, 0xFF, 0x00, 0x5C), "shield lower from colors[3]");
    check(s.lives == 3, "lives");
    check(s.has_weapon == 1 && s.weapon_id == 2 && s.weapon_level == 1 && s.weapon_ammo == 12, "weapon");
    check(s.weapon_ring == RS64_RGBA(0xD1, 0xB8, 0x07, 0xFF), "ring from colors[6]");
    check(s.image_ids[RS64_IMAGE_CRAFT] == 21 && s.image_ids[RS64_IMAGE_WEAPON] == 22 &&
          s.image_ids[RS64_IMAGE_RING] == 23, "craft, weapon and ring texture ids");
    check(s.image_ids[RS64_IMAGE_DIGIT0] == 30 && s.image_ids[RS64_IMAGE_DIGIT0 + 9] == 39, "digit texture ids");

    rs64_placement_bottom_available(1);
    hud.colors[2] = (struct rgba){ 0xEA, 0x00, 0x00, 0x40 };
    draw();
    s = latest();
    check(s.shield_upper == RS64_RGBA(0xEA, 0x00, 0x00, 0x40), "skipped on top: shields still from colors[2]");
    check(s.sequence == before + 2, "captures with the bottom screen too");
}

TEST(no_radar_on_level_0x14) {
    Rs64BottomState s;
    setup();
    gCurrentLevel = 0x14;
    minimap_calls = 0;
    draw();
    s = latest();
    check(minimap_calls == 0, "0x14: no minimap");
    check(s.in_mission == 0, "0x14: no mission items, as the game draws no HUD");
    check(s.has_radar == 0, "0x14: no radar");
    check(s.cone_alpha == 0.0f, "0x14: no cone");
    check(s.objective_count == 0, "0x14: no objective row");
    {
        int i, zero = 1;
        for (i = 0; i < 2048; i++) {
            zero &= s.map[i] == 0;
        }
        check(zero, "0x14: map cleared");
    }
    hud.dimState = 1;
    rs64_bottom_capture(&hud, &radar);
    s = latest();
    check(s.in_mission == 0 && s.paused == 1, "0x14 paused: still no mission items");
    hud.dimState = 0;
    gCurrentLevel = 3;
    draw();
    check(latest().in_mission == 1, "a level after 0x14 shows the mission items again");
    setup();
    hud.radar = NULL;
    rs64_bottom_capture(&hud, NULL);
    check(latest().has_radar == 0, "no radar object: no radar");
}

TEST(no_weapon_for_vehicle_4_or_0xFF) {
    Rs64BottomState s;

    setup();
    vehicle = 4;
    draw();
    s = latest();
    check(s.has_weapon == 0 && s.weapon_ammo == 0 && s.weapon_ring == 0, "vehicle 4: no weapon");
    check(s.image_ids[RS64_IMAGE_WEAPON] == 0xFFFF && s.image_ids[RS64_IMAGE_RING] == 0xFFFF, "vehicle 4: no weapon images");
    check(s.image_ids[RS64_IMAGE_CRAFT] == 21, "vehicle 4: craft image kept");

    setup();
    gMissionState.secondaryWeapon = 0xFF;
    draw();
    check(latest().has_weapon == 0, "0xFF: no weapon");

    setup();
    vehicle = 0;
    gMissionState.secondaryWeapon = 1;
    draw();
    check(latest().has_weapon == 0, "x-wing weapon 1: no weapon, as the top skips it");

    setup();
    vehicle = 0;
    gMissionState.secondaryWeapon = 2;
    draw();
    check(latest().has_weapon == 1, "x-wing weapon 2: weapon");
}

TEST(unlimited_ammo_is_minus_one) {
    setup();
    ammo = 0xFF;
    draw();
    check(latest().weapon_ammo == -1, "0xFF ammo is -1");
    ammo = 0;
    draw();
    check(latest().weapon_ammo == 0, "0 ammo is 0");
}

TEST(identical_draws_publish_once) {
    Rs64BottomState s;
    u32 seq;
    int i;

    setup();
    draw();
    seq = latest().sequence;
    for (i = 0; i < 59; i++) {
        draw();
    }
    check(latest().sequence == seq, "59 identical draws publish nothing new");
    hud.colors[2] = (struct rgba){ 0xEA, 0x00, 0x00, 0x40 };
    for (i = 0; i < 10; i++) {
        draw();
    }
    s = latest();
    check(s.sequence == seq + 1, "a shield change publishes once");
    check(s.shield_upper == RS64_RGBA(0xEA, 0x00, 0x00, 0x40), "the published state has the new shields");
    hud.secondaryWeaponType = 3;
    gMissionState.secondaryWeapon = 3;
    for (i = 0; i < 10; i++) {
        draw();
    }
    s = latest();
    check(s.sequence == seq + 2, "a weapon switch publishes once");
    check(s.weapon_id == 3, "the published state has the new weapon");
}

static u8 craft_texels[4 * 2 * 2];
static struct gMaterialSlots craft_materials[32];
static struct TextureDataSlot craft_slots[1];

TEST(new_art_publishes_once) {
    u32 seq;
    int i;

    setup();
    draw();
    seq = latest().sequence;
    __builtin_memset(craft_texels, 0xFF, sizeof(craft_texels));
    craft_materials[21].material_type = 1;
    craft_materials[21].textureSlot = 0;
    craft_slots[0].format = 3;
    craft_slots[0].levels = 1;
    craft_slots[0].width = 4;
    craft_slots[0].height = 2;
    craft_slots[0].texture_data = craft_texels;
    gMaterialSlots = craft_materials;
    gTextureDataSlots = craft_slots;
    gTextureSlotCount = 1;
    gFrameRenderState.nMats = 32;
    for (i = 0; i < 10; i++) {
        draw();
    }
    check(latest().sequence == seq + 1, "the craft image arriving publishes once");
    craft_texels[0] = 0x00;
    for (i = 0; i < 10; i++) {
        draw();
    }
    check(latest().sequence == seq + 2, "new craft texels publish once");
    gMaterialSlots = NULL;
    gTextureDataSlots = NULL;
    gTextureSlotCount = 0;
    gFrameRenderState.nMats = 0;
    draw();
    check(latest().sequence == seq + 3, "the craft image going publishes once");
}

TEST(pause_keeps_the_last_mission_frame) {
    Rs64BottomState s;
    u32 seq;

    setup();
    rs64_bottom_capture(&hud, &radar);
    seq = latest().sequence;
    hud.dimState = 1;
    __builtin_memset(radar.colorIndexes, 0x11, sizeof(radar.colorIndexes));
    hud.colors[2] = (struct rgba){ 9, 9, 9, 9 };
    gMissionState.numLives[0] = 1;
    rs64_bottom_capture(&hud, &radar);
    s = latest();
    check(s.paused == 1 && s.in_mission == 1, "paused flag set");
    check(s.sequence == seq + 1, "pausing publishes once");
    check(s.map[1] == 7 && s.lives == 3, "paused keeps the last mission frame");
    check(s.shield_upper == RS64_RGBA(0x4F, 0xD9, 0x26, 0xB9), "paused keeps the shields");
    rs64_bottom_capture(&hud, &radar);
    check(latest().sequence == seq + 1, "still paused: nothing new");
    hud.dimState = 0;
    rs64_bottom_capture(&hud, &radar);
    s = latest();
    check(s.paused == 0 && s.map[1] == 0x11 && s.lives == 1, "unpaused: live again");
}

TEST(mission_end_clears_in_mission) {
    Rs64BottomState s;
    u32 seq;

    setup();
    rs64_bottom_capture(&hud, &radar);
    seq = latest().sequence;
    rs64_bottom_mission_ended();
    s = latest();
    check(s.in_mission == 0, "mission ended: not in mission");
    check(s.has_radar == 0 && s.has_weapon == 0 && s.objective_count == 0 && s.paused == 0, "mission ended: nothing stale");
    check(s.sequence == seq + 1, "mission ended publishes");
    {
        int got = rs64_bottom_latest(&s);
        check(got == (int)s.sequence, "latest returns the sequence");
    }
    hud.dimState = 1;
    rs64_bottom_capture(&hud, &radar);
    check(latest().in_mission == 1, "a later capture starts a mission again");
    hud.dimState = 0;
}

static void step_hud(f32 dt) {
    struct NpcContext self;

    gPlayers[0].inner.maxHealth = gPlayers[0].inner.currentHealth = 100.0f;
    __builtin_memset(&self, 0, sizeof(self));
    self.ctx = (UNIDENTIFIED_TYPE *)&hud;
    handleHUD(&self, 3, &dt);
}

static void start_exit_swipe(void) {
    struct NpcContext self;
    f32 rate = 2.0f;

    __builtin_memset(&self, 0, sizeof(self));
    self.ctx = (UNIDENTIFIED_TYPE *)&hud;
    gHudFadeColor = (struct rgba){ 0, 0, 0, 0xFF };
    handleHUD(&self, 5, &rate);
}

TEST(mission_exit_fade_follows_the_swipe) {
    f32 before = 0.0f;
    int i;

    setup();
    draw();
    check(latest().exit_fade == 0.0f, "play: no exit fade");
    start_exit_swipe();
    draw();
    check(latest().exit_fade == 0.0f, "the swipe's start is the mission picture");
    for (i = 1; i <= 15; i++) {
        f32 now;

        step_hud(1.0f / 30.0f);
        draw();
        now = latest().exit_fade;
        checkf(near(now, i < 15 ? i / 15.0f : 1.0f, 2e-3f), "swipe frame %d: exit fade %f", i, now);
        checkf(now > before, "swipe frame %d: the exit fade only grows", i);
        before = now;
    }
    check(latest().exit_fade == 1.0f, "the exit fade is complete when the swipe is, half a second in");
    step_hud(1.0f / 30.0f);
    draw();
    check(latest().exit_fade == 1.0f, "a held swipe holds the menu picture");
    rs64_bottom_mission_ended();
    check(latest().exit_fade == 0.0f && latest().in_mission == 0, "the mission's end leaves no exit fade");
    hud.fade = 0.0f;
    gHudFadeColor.a = 0;
}

TEST(mission_exit_fade_runs_over_a_paused_mission) {
    Rs64BottomState s;
    u32 seq;

    setup();
    draw();
    hud.dimState = 3;
    rs64_bottom_capture(&hud, &radar);
    seq = latest().sequence;
    gMissionState.numLives[0] = 1;
    gHudFadeColor.a = 0xFF;
    hud.fade = 0.25f;
    rs64_bottom_capture(&hud, &radar);
    s = latest();
    check(s.exit_fade == 0.75f, "quitting from the pause menu fades too");
    check(s.paused == 1 && s.lives == 3, "over the frozen mission picture");
    check(s.sequence == seq + 1, "each fade step publishes once");
    rs64_bottom_capture(&hud, &radar);
    check(latest().sequence == seq + 1, "an unchanged fade publishes nothing");
    rs64_bottom_mission_ended();
    hud.dimState = 0;
    hud.fade = 0.0f;
    gHudFadeColor.a = 0;
}

static void at(f32 time) {
    gMissionElapsedTime = time;
    draw();
}

static int shows(f32 hud_part, f32 logo_part) {
    Rs64BottomState s = latest();

    return near(s.hud_opacity, hud_part, 1e-3f) && near(s.logo, logo_part, 1e-3f);
}

TEST(a_mission_fades_in_from_the_logo) {
    int run;

    for (run = 0; run < 2; run++) {
        rs64_bottom_mission_ended();
        setup();
        at(0.0f);
        checkf(shows(0.0f, 1.0f), "run %d: a mission starts at the logo", run);
        at(0.125f);
        checkf(shows(0.25f, 0.75f), "run %d: a quarter of the way", run);
        at(0.375f);
        checkf(shows(0.75f, 0.25f), "run %d: three quarters", run);
        at(0.5f);
        checkf(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "run %d: the HUD alone after half a second", run);
        at(60.0f);
        checkf(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "run %d: and for the rest of the flight", run);
    }
    at(0.25f);
    check(shows(0.5f, 0.5f), "a clock that starts again is a new mission");
}

TEST(a_mission_cutscene_fades_to_the_logo_and_back) {
    setup();
    draw();
    check(shows(1.0f, 0.0f), "flight: the HUD");
    gMissionFlags = 0x104;
    gHudOpacity = 0.0f;
    draw();
    check(shows(1.0f, 0.0f), "the cutscene's first frame does not cut");
    at(1000.25f);
    check(shows(0.5f, 0.5f), "half way in a quarter of a second");
    at(1001.0f);
    check(latest().hud_opacity == 0.0f && latest().logo == 1.0f, "then the logo alone");
    gMissionFlags = 0;
    gHudOpacity = 0.5f;
    at(1001.25f);
    check(shows(0.5f, 0.5f), "and back with the game's own HUD fade");
    gHudOpacity = 1.0f;
    at(1001.5f);
    check(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "to the HUD alone");
}

static void pause_at(u8 state, f32 fade) {
    gMissionFlags |= 0x101;
    hud.dimState = state;
    ((struct PauseScreenHud *)&hud)->dimFade = fade;
    gHudOpacity = gHudOpacity > 0.2f ? gHudOpacity - 0.2f : 0.0f;
    rs64_bottom_capture(&hud, &radar);
}

static void unpause(void) {
    gMissionFlags &= ~0x101;
    hud.dimState = 0;
    gHudOpacity = 1.0f;
    rs64_bottom_capture(&hud, &radar);
}

TEST(a_pause_at_mission_start_lets_the_fade_finish) {
    u32 seq;

    rs64_bottom_mission_ended();
    setup();
    at(0.1f);
    check(shows(0.2f, 0.8f), "paused a tenth of a second in");
    gMissionState.numLives[0] = 1;
    pause_at(1, 0.0f);
    check(shows(0.2f, 0.8f), "the pause opens on that picture");
    pause_at(1, 0.2f);
    check(shows(0.6f, 0.4f), "the fade goes on while the mission clock stands still");
    pause_at(1, 0.5f);
    check(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "and ends at the HUD alone");
    check(latest().paused == 1 && latest().lives == 3, "over the frozen mission picture");
    seq = latest().sequence;
    pause_at(1, 0.9f);
    pause_at(3, 1.0f);
    pause_at(2, 0.5f);
    check(latest().sequence == seq, "then nothing more is published");
    unpause();
    check(shows(1.0f, 0.0f) && latest().lives == 1, "resuming keeps the HUD and is live again");
}

TEST(a_pause_just_after_a_cutscene_ends_at_the_hud) {
    rs64_bottom_mission_ended();
    setup();
    draw();
    gMissionFlags = 0x104;
    gHudOpacity = 0.0f;
    at(1001.0f);
    check(shows(0.0f, 1.0f), "the cutscene shows the logo");
    gMissionFlags = 0;
    gHudOpacity = 0.2f;
    at(1001.1f);
    check(shows(0.2f, 0.8f), "the HUD is on its way back");
    pause_at(1, 0.1f);
    check(shows(0.4f, 0.6f), "the pause does not stop it");
    pause_at(1, 0.6f);
    check(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "it ends at the HUD at full strength");
    unpause();
}

TEST(resuming_in_mid_fade_goes_on_from_there) {
    rs64_bottom_mission_ended();
    setup();
    at(0.1f);
    pause_at(1, 0.1f);
    check(shows(0.4f, 0.6f), "part way when the pause ends");
    unpause();
    check(shows(0.4f, 0.6f), "no jump on resuming");
    at(0.2f);
    check(shows(0.6f, 0.4f), "the mission clock takes over");
    at(0.5f);
    check(latest().hud_opacity == 1.0f && latest().logo == 0.0f, "to the HUD alone");
}

TEST(a_pause_with_no_fade_publishes_once) {
    static const u32 flags[2] = {0, 0x80};
    int i;

    for (i = 0; i < 2; i++) {
        f32 part = flags[i] == 0 ? 1.0f : 0.0f;
        u32 seq;

        rs64_bottom_mission_ended();
        setup();
        gMissionFlags = flags[i];
        gHudOpacity = part;
        draw();
        seq = latest().sequence;
        pause_at(1, 0.1f);
        pause_at(1, 0.6f);
        pause_at(3, 1.0f);
        checkf(latest().sequence == seq + 1, "flags %x: only the pause itself is published", flags[i]);
        checkf(latest().hud_opacity == part && latest().logo == 0.0f, "flags %x: the picture stays", flags[i]);
        pause_at(2, 0.4f);
        checkf(latest().sequence == seq + 1, "flags %x: closing the menu publishes nothing", flags[i]);
    }
    setup();
    draw();
}

TEST(a_hud_hidden_in_flight_brings_no_logo) {
    static const u32 flags[2] = {0x80, 0x100};
    int i;

    for (i = 0; i < 2; i++) {
        setup();
        draw();
        gMissionFlags = flags[i];
        gHudOpacity = 0.5f;
        at(1000.25f);
        checkf(shows(0.5f, 0.0f), "flag %x: the HUD fades with the game's", flags[i]);
        gHudOpacity = 0.0f;
        at(1010.0f);
        checkf(latest().hud_opacity == 0.0f && latest().logo == 0.0f, "flag %x: and no logo comes", flags[i]);
        rs64_bottom_mission_ended();
    }
}

TEST(the_clock_alone_publishes_nothing) {
    u32 seq;

    setup();
    draw();
    seq = latest().sequence;
    at(1000.5f);
    at(1001.0f);
    check(latest().sequence == seq, "the same picture later is not drawn again");
}

#define ROUNDS 10000

static volatile int writer_done;
static u32 seq_base;
static int bad_reads;

static void *writer(void *arg) {
    int r;
    (void)arg;
    for (r = 1; r <= ROUNDS; r++) {
        __builtin_memset(radar.colorIndexes, r & 0xFF, sizeof(radar.colorIndexes));
        gMissionState.numLives[0] = (u8)r;
        ammo = (u8)(r % 200);
        rs64_bottom_capture(&hud, &radar);
    }
    __atomic_store_n(&writer_done, 1, __ATOMIC_RELEASE);
    return NULL;
}

static void *reader(void *arg) {
    Rs64BottomState s;
    (void)arg;
    while (!__atomic_load_n(&writer_done, __ATOMIC_ACQUIRE)) {
        int i, r, ok = 1;
        u32 seq = (u32)rs64_bottom_latest(&s);
        r = (int)(s.sequence - seq_base);
        if (seq != s.sequence) {
            ok = 0;
        }
        if (r > 0) {
            for (i = 0; i < 2048; i++) {
                ok &= s.map[i] == (u8)r;
            }
            ok &= s.lives == (u8)r;
            ok &= s.weapon_ammo == r % 200;
        }
        if (!ok) {
            bad_reads++;
        }
    }
    return NULL;
}

TEST(latest_is_consistent_under_concurrent_capture) {
    pthread_t w, rd;
    setup();
    rs64_bottom_capture(&hud, &radar);
    seq_base = latest().sequence;
    writer_done = 0;
    bad_reads = 0;
    pthread_create(&rd, NULL, reader, NULL);
    pthread_create(&w, NULL, writer, NULL);
    pthread_join(w, NULL);
    pthread_join(rd, NULL);
    check(bad_reads == 0, "every read matches its sequence");
    check(latest().sequence == seq_base + ROUNDS, "every round published");
}

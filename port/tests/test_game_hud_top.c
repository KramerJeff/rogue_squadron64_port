#include "mission_overlay/hud_and_pause_menu.c"

#include <stdio.h>

#include "main/display_list_builder.h"
#include "main/texture_loader.h"

#include "../src/bottom/placement.h"
#include "../src/settings.h"
#include "../src/widescreen.h"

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
f32 gMissionElapsedTime;
u32 gScreenHeight = 240;
s32 gDisplayFullHeight = 240;

static struct CameraObject camera;

#include "rs64_test.h"

RS64_ZERO_STUB(renderRadarMinimap);

enum PlayerCraft getPlayerVehicleId(s32 playerId) {
    (void)playerId;
    return 1;
}

u8 getHudSecondaryWeaponCount(void) {
    return 5;
}

u16 getScreenWidth(void) {
    return 320;
}

char *getGameOrFrontText(s32 textId) {
    (void)textId;
    return "OBJECTIVE";
}

static struct HudState hud;
static struct meshdef0_inner radarMesh;
static struct meshdef0_inner *overlay;
static struct meshdef0_inner *meshes;
static struct PauseRenderTarget target;

static float swipe;
static float ring_x;

static unsigned linked_after_draw(void) {
    struct NpcContext self;
    struct PauseRenderCtx ctx;
    struct PauseMenuElem *e;
    unsigned mask = 0;
    int i;

    __builtin_memset(&hud, 0, sizeof(hud));
    __builtin_memset(&self, 0, sizeof(self));
    __builtin_memset(&ctx, 0, sizeof(ctx));
    __builtin_memset(&target, 0, sizeof(target));
    hud.radarMesh = &radarMesh;
    hud.fade = swipe;
    hud.elems[7].xpos = ring_x;
    gHudFadeColor.a = swipe > 0.0f ? 0xFF : 0;
    target.width = 320;
    target.height = 240;
    overlay = NULL;
    meshes = NULL;
    camera.viewMode = 2;
    gSceneViewSlots[0].camera = &camera;
    gCurrentLevel = 0;
    gMissionFlags = 0;
    gMissionState.secondaryWeapon = 2;
    gHudOpacity = 1.0f;
    self.ctx = (UNIDENTIFIED_TYPE *)&hud;
    ctx.ui = &target;
    ctx.meshList = &meshes;
    ctx.overlayList = &overlay;
    handleHUD(&self, 4, &ctx);
    for (e = target.uiHead; e != NULL; e = e->next) {
        for (i = 0; i < 9; i++) {
            if (e == &hud.elems[i]) {
                mask |= 1u << i;
            }
        }
    }
    return mask;
}

static void set_all(int place) {
    rs64_settings_set(RS64_SET_HUD_RADAR, place);
    rs64_settings_set(RS64_SET_HUD_SHIELDS, place);
    rs64_settings_set(RS64_SET_HUD_WEAPON, place);
}

TEST(radar_and_status_skip_when_on_bottom) {
    unsigned mask;
    set_all(RS64_HUD_AT_BOTTOM);
    rs64_placement_bottom_available(1);
    mask = linked_after_draw();
    check(overlay == NULL, "bottom: radar mesh not in the overlay list");
    check(mask == 0, "bottom: no lives, shields, weapon or radar element on top");
    check(meshes == NULL, "bottom: mesh list untouched");
}

TEST(one_screen_links_them_as_on_the_n64) {
    unsigned mask;
    set_all(RS64_HUD_AT_BOTTOM);
    rs64_placement_bottom_available(0);
    mask = linked_after_draw();
    check(overlay == &radarMesh, "one screen: radar mesh in the overlay list");
    check(mask == 0x1FE, "one screen: elements 1 to 8 linked");
}

TEST(each_item_skips_only_its_own_elements) {
    static const struct {
        Rs64Setting item;
        unsigned elems;
    } cases[] = {
        {RS64_SET_HUD_SHIELDS, (1u << 1) | (1u << 2) | (1u << 3)},
        {RS64_SET_HUD_WEAPON, (1u << 4) | (1u << 5) | (1u << 6)},
        {RS64_SET_HUD_RADAR, (1u << 7) | (1u << 8)},
    };
    unsigned c;
    rs64_placement_bottom_available(1);
    for (c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        unsigned mask;
        set_all(RS64_HUD_AT_TOP);
        rs64_settings_set(cases[c].item, RS64_HUD_AT_BOTTOM);
        mask = linked_after_draw();
        check(mask == (0x1FEu & ~cases[c].elems), "one item on the bottom skips only its elements");
        check((overlay == NULL) == (cases[c].item == RS64_SET_HUD_RADAR), "radar mesh follows the radar item only");
    }
    set_all(RS64_HUD_AT_BOTH);
    check(linked_after_draw() == 0x1FE && overlay == &radarMesh, "both: every element still on top");
    rs64_placement_bottom_available(0);
}

static void check_swipe(float aspect, const char *what) {
    unsigned mask;

    set_all(RS64_HUD_AT_TOP);
    rs64_widescreen_set_current(aspect);
    swipe = 0.25f;
    mask = linked_after_draw();
    swipe = 0.0f;
    rs64_widescreen_set_current(4.0f / 3.0f);
    checkf((mask & 1) != 0, "%s: the swipe is linked", what);
    checkf(rs64_widescreen_stretched(&hud.elems[0]), "%s: the swipe is a full-width element", what);
    checkf(!rs64_widescreen_stretched(&hud.elems[1]), "%s: the lives are not", what);
    checkf(hud.elems[0].xpos == -80.0f, "%s: the swipe keeps its N64 x, not %f", what, hud.elems[0].xpos);
    rs64_widescreen_shift_clear();
}

TEST(swipe_is_a_full_width_element) {
    check_swipe(4.0f / 3.0f, "off");
    check_swipe(16.0f / 9.0f, "16:9");
}

static float radar_x(float aspect, s32 full_height, u32 height) {
    static Mat4x3 mtx;

    set_all(RS64_HUD_AT_TOP);
    rs64_widescreen_set_current(aspect);
    gDisplayFullHeight = full_height;
    gScreenHeight = height;
    gSceneViewSlots[0].cam.fov = 60.0f;
    mtx[3][0] = 0.55f;
    sRs64RadarMtx = &mtx;
    ring_x = 76.0f;
    linked_after_draw();
    ring_x = 0.0f;
    sRs64RadarMtx = NULL;
    rs64_widescreen_set_current(4.0f / 3.0f);
    return mtx[3][0];
}

TEST(the_wide_radar_map_moves_with_its_ring) {
    static const struct {
        s32 full;
        u32 height;
    } modes[2] = {{240, 224}, {480, 440}};
    int m;

    for (m = 0; m < 2; m++) {
        float aspect = 4.0f / 3.0f * (float)modes[m].full / (float)modes[m].height;
        float x = radar_x(16.0f / 9.0f, modes[m].full, modes[m].height);
        s32 dx = rs64_widescreen_shift_for(&hud.elems[7]);
        float want = 0.55f + (float)dx * 0.9f * aspect * __builtin_tanf(0.5235988f) / 160.0f;
        checkf(dx > 0, "mode %d: the ring moves", m);
        checkf(__builtin_fabsf(x - want) < 0.0005f, "mode %d: the map is at %f, not %f", m, want, x);
        checkf(radar_x(4.0f / 3.0f, modes[m].full, modes[m].height) == 0.55f, "mode %d: 4:3 is the N64's place", m);
        rs64_widescreen_shift_clear();
    }
}

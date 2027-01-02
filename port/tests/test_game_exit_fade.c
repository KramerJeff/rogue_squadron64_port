#include "mission_overlay/hud_and_pause_menu.c"

#include "main/display_list_builder.h"
#include "main/texture_loader.h"
#include "mission_overlay/input_and_demo_playback.h"
#include "mission_overlay/mission_flow.h"
#include "../src/bottom/snapshot.h"

struct MissionState gMissionState;
struct GameSettings gGameSettings;
struct SceneViewSlot gSceneViewSlots[1];
enum Level gCurrentLevel;
struct player_struct gPlayers[1];
u16 gPressOnlyButtonMask[4];
union ControllerSettings gControllerBindings[4];
struct gMaterialSlots *gMaterialSlots;
struct TextureDataSlot *gTextureDataSlots;
u16 **gTextureTluts;
u16 gTextureSlotCount;
u16 gTextureTlutSlotCount;
struct FrameRenderState gFrameRenderState;
f32 gMissionElapsedTime;

#include "rs64_test.h"

RS64_ZERO_STUB(sndVolume);
RS64_ZERO_STUB(stopAllMusicWithFade);

void tickMissionModeExitFade(f32 dt);
void tickMissionModeFailed(void);
s32 handlePlayerKilledOrMissionEnd(s32 eventId);
s32 advanceRespawnSequence(void);

static struct HudState hud;
static struct NpcContext self;
static f32 craft[6];
static int fixed_step;

int rs64_fixed_step(void) {
    return fixed_step;
}

void rs64_milestone(const char *name) {
    (void)name;
}

s32 isSpeechIdle(void) {
    return 1;
}

enum PlayerCraft getPlayerVehicleId(s32 playerId) {
    (void)playerId;
    return 1;
}

u8 getHudSecondaryWeaponCount(void) {
    return 6;
}

u16 getScreenWidth(void) {
    return 320;
}

char *getGameOrFrontText(s32 textId) {
    (void)textId;
    return "OBJECTIVE";
}

f32 *getPlayerCraftPosition(s32 player) {
    (void)player;
    return craft;
}

void rs_memset(void *p, u8 value, u32 size) {
    __builtin_memset(p, value, size);
}

void advanceRadarArcFadeTimer(struct Radar *radar, f32 dt) {
    (void)radar;
    (void)dt;
}

s32 slotDispatcherIter(u16 slot, s32 msg, UNIDENTIFIED_TYPE *arg) {
    (void)slot;
    return handleHUD(&self, msg, arg);
}

static Rs64BottomState latest(void) {
    Rs64BottomState s;

    rs64_bottom_latest(&s);
    return s;
}

static void leave(void) {
    beginMissionExitFade();
}

static void fail(void) {
    gMissionEventRequests = 0;
    handlePlayerKilledOrMissionEnd(2);
    check(gMissionMode == 4, "the mission has failed");
    tickMissionModeFailed();
    check((gMissionEventRequests & 1) != 0, "a failed mission asks for the exit");
    beginMissionExitFade();
}

static void run_exit(const char *what, void (*start)(void), f32 first, f32 second) {
    f32 longest = first > second ? first : second;
    f32 before = 0.0f;
    int cut = 0;
    int backwards = 0;
    int steps = 0;

    __builtin_memset(&hud, 0, sizeof(hud));
    __builtin_memset(&self, 0, sizeof(self));
    self.ctx = (UNIDENTIFIED_TYPE *)&hud;
    gPlayers[0].inner.maxHealth = gPlayers[0].inner.currentHealth = 100.0f;
    gHudOpacity = 1.0f;
    gHudFadeColor = (struct rgba){ 0, 0, 0, 0 };
    gMissionFlags = 0;
    gMissionMode = 0;
    gCurrentLevel = 0;
    rs64_bottom_capture(&hud, NULL);
    checkf(latest().in_mission == 1 && latest().exit_fade == 0.0f, "%s: the exit starts at the mission picture", what);
    start();
    checkf(gMissionMode == 6, "%s: the mission is in its exit mode", what);
    while (!(gMissionFlags & 0x40) && steps < 1000) {
        f32 dt = steps++ & 1 ? second : first;
        f32 now;

        tickMissionModeExitFade(dt);
        handleHUD(&self, 3, &dt);
        rs64_bottom_capture(&hud, NULL);
        now = latest().exit_fade;
        cut += now - before > 2.0f * longest + 0.002f;
        backwards += now < before;
        before = now;
    }
    checkf((gMissionFlags & 0x40) != 0, "%s: the mission loop ends", what);
    checkf(latest().in_mission == 1, "%s: the last frame is still the mission's", what);
    checkf(before == 1.0f, "%s: the fade is complete in the mission's last frame, not %f", what, before);
    checkf(cut == 0 && backwards == 0, "%s: the fade grows without a jump", what);
}

TEST(exit_fade_is_complete_before_the_mission_loop_ends) {
    run_exit("60 fps", leave, 1.0f / 60.0f, 1.0f / 60.0f);
    run_exit("30 fps", leave, 1.0f / 30.0f, 1.0f / 30.0f);
    run_exit("20 fps", leave, 1.0f / 20.0f, 1.0f / 20.0f);
    run_exit("the longest frame", leave, 0.1f, 0.1f);
    run_exit("uneven frames", leave, 1.0f / 60.0f, 0.1f);
    run_exit("uneven frames, long first", leave, 0.1f, 1.0f / 60.0f);
}

TEST(a_failed_mission_ends_in_the_same_fade) {
    run_exit("a failed mission", fail, 1.0f / 30.0f, 1.0f / 30.0f);
}

TEST(the_end_of_the_death_tune_hurries_the_respawn_only_in_real_time) {
    for (fixed_step = 0; fixed_step < 2; fixed_step++) {
        gMissionMode = 1;
        gMissionModeStep = 0;
        check(advanceRespawnSequence() == 1, "the event is dealt with");
        checkf(gMissionModeStep == !fixed_step, "fixed step %d: the respawn is at step %d", fixed_step, gMissionModeStep);
    }
    fixed_step = 0;
    gMissionMode = 0;
}

#include "main/main_game_loop.c"

#include <stdio.h>
#include <unistd.h>

enum PlayerCraft dDefaultCraftForLevel[NUM_LEVELS];
s32 gDataManifestSlot;
u8 gMissionFirstAttempt;

#include "rs64_test.h"

RS64_ZERO_STUB(applyLevelScreenAndCameraSettings);
RS64_ZERO_STUB(applyVideoConfig);
RS64_ZERO_STUB(endMissionCleanup);
RS64_ZERO_STUB(freeManifestSegmentAssets);
RS64_ZERO_STUB(initMission);
RS64_ZERO_STUB(initializeNumLives);
RS64_ZERO_STUB(loadOverlay);
RS64_ZERO_STUB(rs64_milestone);
RS64_ZERO_STUB(rs64_mission_note);
RS64_ZERO_STUB(rs64_mission_result_note);
RS64_ZERO_STUB(rs64_naboo_key_note);

static u32 flagsAtDemoCheck;
static u32 cheatsAtDemoCheck;
static int demoChecks;
static int blocks;
static u8 weaponAtDemoCheck;

void *rs_malloc(u32 size, u16 flags) {
    (void)flags;
    blocks++;
    return __builtin_malloc(size);
}

void rs_free(void *p) {
    blocks--;
    __builtin_free(p);
}

u32 load_naboo_starfighter(u32 key) {
    return key;
}

s32 loadDataBlockManifest(char *name) {
    (void)name;
    return 1;
}

void rs64_exit(int code) {
    _exit(code);
}

u8 getSecondaryWeaponForLevelAndCraft(u8 level, u8 craft, u8 settings) {
    return 0x40 + level + craft + settings;
}

void saveSettingsForDemoMission(void) {
    weaponAtDemoCheck = gGameSettings.secondaryWeapon;
    flagsAtDemoCheck = gGameSettings.unlockAndSettingsFlags[1];
    cheatsAtDemoCheck = gGameSettings.cheatCodeFlags[0];
    demoChecks++;
}

void runMissionLoop(void) {
    gMissionState.missionResult = 3;
}

static void read_stderr_of_cheats(char *out, size_t size) {
    FILE *tmp = tmpfile();
    int saved = dup(2);
    size_t n;

    fflush(stderr);
    dup2(fileno(tmp), 2);
    rs64BootMission(NULL);
    fflush(stderr);
    dup2(saved, 2);
    close(saved);
    rewind(tmp);
    n = fread(out, 1, size - 1, tmp);
    out[n] = '\0';
    fclose(tmp);
}

TEST(unknown_cheats_are_reported) {
    char out[512];

    rs64_cheat_add("ABCDEFGH");
    rs64_cheat_add("HALIFAX?");
    rs64_cheat_add("!YNGWIE!");
    rs64_cheat_add("ZYXWVUTS");
    read_stderr_of_cheats(out, sizeof(out));
    check(__builtin_strcmp(out, "rs64: cheat ABCDEFGH not recognised\nrs64: cheat ZYXWVUTS not recognised\n") == 0,
          "only the codes the game does not know are reported, not HALIFAX? or the code after it");
    check(gGameSettings.nabooStarfighterCheatHash != 0, "the code after HALIFAX? reaches the Naboo key");
    check(demoChecks == 0, "cheats alone run no mission");
}

TEST(the_code_after_halifax_frees_its_table) {
    u8 saved;

    blocks = 0;
    applyCheatCodeFromInput("HALIFAX?", 0, &saved);
    check(blocks == 0, "HALIFAX? leaves nothing behind");
    applyCheatCodeFromInput("!YNGWIE!", 0, &saved);
    checkf(blocks == 0, "the code after it leaves %d blocks behind", blocks);
}

TEST(mission_clears_the_pass_flags) {
    char out[512];

    gGameSettings.unlockAndSettingsFlags[1] = 0x620 | 0x1;
    gGameSettings.cheatCodeFlags[0] = 0x20 | 0x40;
    gGameSettings.eliteRogueRank = 3;
    gMissionState.showLegalScreen = 1;
    gMissionState.unk22 = 1;
    gMissionState.unk23 = 1;
    gMissionState.pilotLoaded = 1;
    check(rs64_mission_parse("0"), "level 0 parses");
    read_stderr_of_cheats(out, sizeof(out));
    check(demoChecks == 1, "the mission runs once");
    check(weaponAtDemoCheck == 0x40, "the craft has its secondary weapon before the mission starts");
    check((flagsAtDemoCheck & 0x60) == 0, "a save with the demo bits does not take the demo path");
    check((flagsAtDemoCheck & 0x620) == 0 && (flagsAtDemoCheck & 1) == 1,
          "the per-pass bits 0x20, 0x200 and 0x400 are cleared and the others kept");
    check((cheatsAtDemoCheck & 0x20) == 0 && (cheatsAtDemoCheck & 0x40) != 0, "cheat bit 0x20 is cleared and the others kept");
    check(gGameSettings.eliteRogueRank == 0 && gMissionState.showLegalScreen == 0 && gMissionState.unk22 == 0 &&
              gMissionState.unk23 == 0,
          "the main menu's zeroing is applied");
    check(gMissionState.missionResult == 0 && gMissionState.pilotLoaded == 0 && gGameSettings.currentLevel == 0,
          "the run leaves no mission result, no pilot and level 0");
}

static const Rs64Screen *wantedScreen;
static int menuRuns;
static int cutsceneRuns;
static int ranScreen;
static int ranLevel;
static int ranType;

static const Rs64Screen *wanted_screen(void) {
    return wantedScreen;
}

void menuOverlayInit(struct GameSettings *settings, u8 startScreen, s32 screenArg) {
    (void)screenArg;
    menuRuns++;
    ranScreen = startScreen;
    ranLevel = settings->currentLevel;
}

void cinematicLoopBody(u16 level, u8 type, u8 controller) {
    (void)controller;
    cutsceneRuns++;
    ranLevel = level;
    ranType = type;
}

TEST(a_wanted_screen_runs_once_before_the_menus) {
    static const Rs64Screen credits = {.screen = 8};
    static const Rs64Screen logo = {.cutscene = 1, .level = 19, .type = 2};

    menuRuns = cutsceneRuns = 0;
    rs64BootScreen();
    check(menuRuns == 0 && cutsceneRuns == 0, "no screen is run by default");
    rs64_screen_boot_hook = wanted_screen;
    wantedScreen = &credits;
    gGameSettings.unlockAndSettingsFlags[1] = 0x620 | 1;
    rs64BootScreen();
    check(menuRuns == 1 && cutsceneRuns == 0 && ranScreen == 8, "the credits run as menu screen 8");
    check(gGameSettings.unlockAndSettingsFlags[1] == 1, "the per-pass bits are cleared and the others kept");
    wantedScreen = &logo;
    rs64BootScreen();
    check(menuRuns == 1 && cutsceneRuns == 1 && ranLevel == 19 && ranType == 2, "the logos run as cutscene 19 type 2");
    rs64_screen_boot_hook = NULL;
}

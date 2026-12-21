#include "main/main_game_loop.c"

#include <stdio.h>
#include <unistd.h>

enum PlayerCraft dDefaultCraftForLevel[NUM_LEVELS];
s32 gDataManifestSlot;
u8 gMissionFirstAttempt;

#include "rs64_test.h"

static u32 flagsAtDemoCheck;
static u32 cheatsAtDemoCheck;
static int demoChecks;

void *rs_malloc(u32 size, u16 flags) {
    (void)flags;
    return __builtin_malloc(size);
}

void rs_free(void *p) {
    __builtin_free(p);
}

u32 load_naboo_starfighter(u32 key) {
    return key;
}

s32 loadDataBlockManifest(char *name) {
    (void)name;
    return 1;
}

s32 freeManifestSegmentAssets(s32 slot) {
    (void)slot;
    return 0;
}

void rs64_naboo_key_note(unsigned int key) {
    (void)key;
}

void rs64_mission_note(int level, int craft) {
    (void)level;
    (void)craft;
}

void rs64_mission_result_note(int result) {
    (void)result;
}

void rs64_milestone(const char *name) {
    (void)name;
}

void rs64_exit(int code) {
    _exit(code);
}

void initializeNumLives(void) {
}

void loadOverlay(s32 n) {
    (void)n;
}

void cinematicLoopBody(u16 level, u8 type, u8 arg) {
    (void)level;
    (void)type;
    (void)arg;
}

void saveSettingsForDemoMission(void) {
    flagsAtDemoCheck = gGameSettings.unlockAndSettingsFlags[1];
    cheatsAtDemoCheck = gGameSettings.cheatCodeFlags[0];
    demoChecks++;
}

void applyLevelScreenAndCameraSettings(void) {
}

s32 applyVideoConfig(struct game_config_0x10 *a, struct game_config_0x2C *b, struct game_config_0x1C *c) {
    (void)a;
    (void)b;
    (void)c;
    return 0;
}

void initMission(void) {
}

void runMissionLoop(void) {
    gMissionState.missionResult = 3;
}

void endMissionCleanup(void) {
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

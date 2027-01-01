#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/os/os_internal.h"
#include "../src/windows/play.h"
#include "rs64_test.h"

#define ROOT "play_test"

static const u8 good[] = "the right rom";
static int picks;
static int agains;
static int keep_asking;
static const char *offered[4];
static char said[256];

static int pick(char *path, size_t size) {
    const char *next = offered[picks++];
    if (next == NULL) {
        return 0;
    }
    snprintf(path, size, "%s", next);
    return 1;
}

static int again(const char *message) {
    agains++;
    snprintf(said, sizeof(said), "%s", message);
    return keep_asking;
}

static int load(const char *path, char *err, size_t errlen) {
    if (strcmp(path, "good.z64") != 0) {
        snprintf(err, errlen, "wrong ROM");
        return -1;
    }
    rs64_rom_set_for_test(good, sizeof(good));
    return 0;
}

static const Rs64PlayUi ui = {pick, again, load};

static void offer(const char *first, const char *second) {
    picks = agains = 0;
    keep_asking = 1;
    offered[0] = first;
    offered[1] = second;
    offered[2] = NULL;
    rs64_play_forget_rom(ROOT);
    CHECK(rs64_play_folders(ROOT) == 0);
}

static long size_of(const char *path) {
    FILE *f = fopen(path, "rb");
    long size;
    if (f == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fclose(f);
    return size;
}

TEST(folders_are_made_once_and_then_kept) {
    struct stat st;
    CHECK(rs64_play_folders(ROOT) == 0);
    CHECK(rs64_play_folders(ROOT) == 0);
    CHECK(stat(ROOT "/save", &st) == 0 && S_ISDIR(st.st_mode));
    CHECK(stat(ROOT "/logs", &st) == 0 && S_ISDIR(st.st_mode));
    CHECK(rs64_play_folders("no_such_folder/inside") != 0);
}

TEST(the_picked_rom_is_copied_and_the_program_starts_again) {
    offer("good.z64", NULL);
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_RESTART);
    CHECK(size_of(ROOT "/rogue_squadron.z64") == sizeof(good));
    CHECK(size_of(ROOT "/rogue_squadron.z64.part") == -1);
    CHECK(agains == 0);
}

TEST(a_kept_rom_is_not_asked_for_again) {
    offer("good.z64", NULL);
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_RESTART);
    picks = 0;
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_READY);
    CHECK(picks == 0);
}

TEST(a_wrong_rom_says_why_and_asks_again) {
    offer("bad.z64", "good.z64");
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_RESTART);
    CHECK(agains == 1 && strstr(said, "wrong ROM") != NULL);
    CHECK(picks == 2);
}

TEST(giving_up_copies_nothing) {
    offer(NULL, NULL);
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_CLOSED);
    offer("bad.z64", "good.z64");
    keep_asking = 0;
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_CLOSED);
    CHECK(size_of(ROOT "/rogue_squadron.z64") == -1);
}

TEST(a_folder_that_cannot_be_written_is_a_failure) {
    offer("good.z64", NULL);
    CHECK(rs64_play_rom("no_such_folder", &ui) == RS64_PLAY_FAILED);
}

TEST(a_refused_rom_is_forgotten) {
    offer("good.z64", NULL);
    CHECK(rs64_play_rom(ROOT, &ui) == RS64_PLAY_RESTART);
    rs64_play_forget_rom(ROOT);
    CHECK(size_of(ROOT "/rogue_squadron.z64") == -1);
}

TEST(the_games_options_come_before_the_players) {
    char *argv[] = {"game.exe", "--one-screen", NULL};
    char **out = rs64_play_args(ROOT, 2, argv);
    CHECK(strcmp(out[0], "game.exe") == 0);
    CHECK(strcmp(out[1], "--rom") == 0 && strcmp(out[2], ROOT "/rogue_squadron.z64") == 0);
    CHECK(strcmp(out[3], "--save-dir") == 0 && strcmp(out[4], ROOT "/save") == 0);
    CHECK(strcmp(out[5], "--log-dir") == 0 && strcmp(out[6], ROOT "/logs") == 0);
    CHECK(strcmp(out[7], "--one-screen") == 0 && out[8] == NULL);
}

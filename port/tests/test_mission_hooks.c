#include <stdio.h>
#include <string.h>

#include "../src/mission_hooks.h"

#include "rs64_native.h"
#include "rs64_test.h"

static int last_stage = -1;

static void note_stage(int stage) {
    last_stage = stage;
}

TEST(scene_stages_reach_the_hook_only_when_set) {
    rs64_scene(1);
    check(last_stage == -1, "nothing listens by default");
    rs64_scene_hook = note_stage;
    rs64_scene(2);
    check(last_stage == 2, "the hook hears the stage");
    rs64_scene_hook = NULL;
}

TEST(hiding_music_silences_music_and_speech) {
    unsigned char music = 100;
    unsigned char speech = 90;

    rs64_hide(RS64_HIDE_SIGHT);
    rs64_volumes(&music, &speech);
    check(music == 100 && speech == 90, "volumes stay as they are");
    check(rs64_hidden(RS64_HIDE_SIGHT) && !rs64_hidden(RS64_HIDE_MUSIC), "only the sight is hidden");
    rs64_hide(RS64_HIDE_MUSIC);
    rs64_volumes(&music, &speech);
    check(music == 0 && speech == 0, "both are silent");
}

TEST(command_line_mission_options) {
    int i;
    int fired = 0;
    check(!rs64_fixed_step(), "fixed step off by default");
    rs64_fixed_step_set(1);
    check(rs64_fixed_step(), "fixed step on after set");
    rs64_fixed_step_set(0);
    check(!rs64_fixed_step(), "fixed step off again");
    for (i = 0; i < 2000; i += 7) {
        fired |= rs64_complete_mission_due(i);
    }
    check(!fired, "unset never fires");
    check(!rs64_complete_mission_parse("0"), "0 rejected");
    check(!rs64_complete_mission_parse("-1"), "negative rejected");
    check(!rs64_complete_mission_parse("x"), "non-number rejected");
    check(!rs64_complete_mission_parse(""), "empty rejected");
    check(!rs64_complete_mission_parse("3x"), "trailing text rejected");
    check(!rs64_complete_mission_parse("1000001"), "too large rejected");
    check(!rs64_complete_mission_parse("99999999999999999999"), "overflow rejected");
    check(!rs64_complete_mission_due(1000000), "rejected values change nothing");
    check(rs64_complete_mission_parse("300"), "300 parses");
    check(!rs64_complete_mission_due(299), "not due before the frame");
    check(rs64_complete_mission_due(300), "due at the frame");
    check(!rs64_complete_mission_due(301), "fires once");
    check(!rs64_complete_mission_due(5000), "stays fired");
    check(rs64_complete_mission_parse("300"), "300 parses again");
    check(!rs64_complete_mission_due(240), "not due at 240");
    check(rs64_complete_mission_due(360), "a jump past the frame fires");
    check(!rs64_complete_mission_due(420), "the jump fires once");
    check(rs64_complete_mission_parse("1000000"), "1000000 parses");
    check(rs64_complete_mission_parse("1"), "1 parses");
    check(rs64_complete_mission_due(1), "due at 1");
    check(rs64_mission_level() == -1, "no mission by default");
    check(!rs64_mission_parse("19"), "logo cutscene rejected");
    check(!rs64_mission_parse("21"), "21 rejected");
    check(!rs64_mission_parse("-1"), "negative level rejected");
    check(!rs64_mission_parse("x"), "non-number level rejected");
    check(!rs64_mission_parse(""), "empty level rejected");
    check(!rs64_mission_parse("3x"), "trailing text level rejected");
    check(!rs64_mission_parse("0x14"), "hex level rejected");
    check(!rs64_mission_parse("99999999999999999999"), "overflowing level rejected");
    check(rs64_mission_level() == -1, "rejected levels change nothing");
    check(rs64_mission_parse("0"), "level 0 parses");
    check(rs64_mission_level() == 0, "level 0 set");
    check(rs64_mission_parse("18"), "level 18 parses");
    check(rs64_mission_level() == 18, "level 18 set");
    check(rs64_mission_parse("20"), "level 20 parses");
    check(rs64_mission_level() == 20, "level 20 set");
    check(!rs64_mission_parse("19"), "logo cutscene rejected after a level");
    check(rs64_mission_level() == 20, "a rejected level keeps the last");
    check(rs64_mission_craft(4) == 4, "default craft when unset");
    check(!rs64_craft_parse("9"), "craft 9 rejected");
    check(!rs64_craft_parse("-1"), "negative craft rejected");
    check(!rs64_craft_parse(""), "empty craft rejected");
    check(!rs64_craft_parse("1x"), "trailing text craft rejected");
    check(rs64_mission_craft(4) == 4, "rejected crafts change nothing");
    for (i = 0; i <= 8; i++) {
        char text[2];
        text[0] = (char)('0' + i);
        text[1] = '\0';
        check(rs64_craft_parse(text), "crafts 0-8 parse");
        check(rs64_mission_craft(4) == i, "parsed craft wins");
    }
    check(rs64_craft_parse("2"), "craft 2 parses");
    check(rs64_mission_craft(4) == 2, "craft 2 set");
    check(!rs64_cutscene(), "cutscene off by default");
    rs64_cutscene_set(1);
    check(rs64_cutscene(), "cutscene on after set");
    rs64_cutscene_set(0);
    check(!rs64_cutscene(), "cutscene off again");
    check(rs64_cheat_count() == 0, "no cheats by default");
    check(!rs64_cheat_add("HALIFAX"), "7-character cheat rejected");
    check(!rs64_cheat_add("HALIFAX??"), "9-character cheat rejected");
    check(!rs64_cheat_add(""), "empty cheat rejected");
    check(rs64_cheat_count() == 0, "rejected cheats change nothing");
    check(rs64_cheat_add("HALIFAX?"), "8-character cheat taken");
    check(rs64_cheat_add("BBBBBBBB"), "second cheat taken");
    check(rs64_cheat_add("CCCCCCCC"), "third cheat taken");
    check(rs64_cheat_add("DDDDDDDD"), "fourth cheat taken");
    check(!rs64_cheat_add("EEEEEEEE"), "fifth cheat rejected");
    check(rs64_cheat_count() == 4, "four cheats kept");
    check(strcmp(rs64_cheat_code(0), "HALIFAX?") == 0, "first cheat kept in order");
    check(strcmp(rs64_cheat_code(3), "DDDDDDDD") == 0, "fourth cheat kept in order");
    check(rs64_mission_craft_ready(0, 0), "a craft other than the Naboo needs no key");
    check(rs64_mission_craft_ready(7, 0), "craft 7 needs no key");
    check(rs64_mission_craft_ready(8, 0x1234), "the Naboo with a key is ready");
    check(!rs64_mission_craft_ready(8, 0), "the Naboo without a key is refused");
    check(rs64_cheat_note("TOUGHGUY", 1), "an accepted cheat is reported as accepted");
    check(!rs64_cheat_note("ABCDEFGH", 0), "a cheat the game does not know is reported as not accepted");
}

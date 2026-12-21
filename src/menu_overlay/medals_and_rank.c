// Medals and pilot rank. loadMedalInfo loads the "medal_info" asset (time, kills, accuracy, friendlies, bonus
// thresholds per level and medal); getMissionMedal finds the best medal a mission_stats earns, getMedalInfo
// returns one level's thresholds (time scaled by 60) in gMedalRequirementScratch, compareStatstoMedalInfo returns
// a bit per met requirement, and calculatePlayerRank turns medalPerLevel into a rank (4 points per rank).
#include "common.h"
#include "levels.h"
#include "medals.h"
#include "ranks.h"
#include "main/lookup_tables_asset_load.h"
#include "menu_overlay/medals_and_rank.h"
#include "main/asset_dma_manifest.h"
#include "main/player_struct_init.h"

void rs64_medal_info_swap(void *info, u32 size);

struct game_medal_info   gMedalRequirementScratch;
struct asset_medal_info *medalInfo;

void loadMedalInfo(void) {
    medalInfo = load_asset("medal_info");
    rs64_medal_info_swap(medalInfo, get_asset_size_extra(gDataManifestSlot, "medal_info"));
}

u8 getMissionMedal(u8 levelId, struct mission_stats *stats) {
    u8 medalU8;
    s32 medal;
    struct asset_medal_info *info;

    if (levelId == LEVEL_BEGGARS_CANYON) return stats->friendlies_saved; 

    for (medal = MEDAL_GOLD; medal > MEDAL_NONE; medal--) {
        medalU8 = medal;
        info = &medalInfo[levelId*3 + medalU8 - 1];
        gMedalRequirementScratch.completion_time = info->completion_time * 60.0f;
        gMedalRequirementScratch.enemies_destroyed = info->enemies_destroyed;
        gMedalRequirementScratch.accuracy = info->accuracy;
        gMedalRequirementScratch.friendlies_saved = info->friendlies_saved;
        gMedalRequirementScratch.bonus_collected = info->bonus_collected;
        if (compareStatstoMedalInfo(&gMedalRequirementScratch, stats) == 0x1F) break;
    }
    return medal;
}

u8 calculatePlayerRank(u8 *medalsPerLevel) {
    u8 levelId;
    u8 points;

    /*
    Bronze medals are worth 1 point, Silvers 2 points, and Golds 4 points.
    And, obviously, no medal at all is worth 0 points.
    Rank is calculated by dividing points by 4, so each Gold medal guarantees a rank increase
    */
    points = 0;
    for (levelId = 0; levelId < NUM_LEVELS; levelId++) {
        if (medalsPerLevel[levelId] != MEDAL_NONE) {
            points += 1 << (medalsPerLevel[levelId] - 1);
        }
    }
    points /= 4;
    if (points > SUPREME_ALLIED_COMMANDER) {
        points = SUPREME_ALLIED_COMMANDER;
    }
    return points;
}

struct game_medal_info *getMedalInfo(u8 levelId, u8 medalType) {
    struct asset_medal_info *info;

    // I really, REALLY, do not like this array access
    info = &medalInfo[levelId*3 + medalType - 1];
    gMedalRequirementScratch.completion_time = info->completion_time * 60.0f;
    gMedalRequirementScratch.enemies_destroyed = info->enemies_destroyed;
    gMedalRequirementScratch.accuracy = info->accuracy;
    gMedalRequirementScratch.friendlies_saved = info->friendlies_saved;
    gMedalRequirementScratch.bonus_collected = info->bonus_collected;
    return &gMedalRequirementScratch;
}

u8 compareStatstoMedalInfo(struct game_medal_info *medal, struct mission_stats *stats) {
    u8 statFlags;
    u8 accuracy;
    s32 accuracyS32; //???

    if (stats->shots_fired != 0) {
        accuracy = (stats->shots_landed * 0x64) / stats->shots_fired;
        if (accuracy > 0x64) {
            accuracy = 0x64;
        }
        statFlags = 0x1F;
    } else {
        accuracy = 0;
        statFlags = 0x1F;
    }
    accuracyS32 = accuracy;
    if (stats->completion_time > medal->completion_time) {
        statFlags = 0x1E;
    }
    if (stats->enemies_destroyed < medal->enemies_destroyed) {
        statFlags &= ~0x2;
    }
    if ((u8)accuracyS32 < medal->accuracy) {
        statFlags &= ~0x4;
    }
    if (stats->friendlies_saved < medal->friendlies_saved) {
        statFlags &= ~0x8;
    }
    if (stats->bonus_collected < medal->bonus_collected) {
        statFlags &= ~0x10;
    }
    return statFlags;
}

u8 calculateShotAccuracy(struct mission_stats *stats) {
    u8 accuracy;

    if (stats->shots_fired != 0) {
        accuracy = (stats->shots_landed * 0x64) / stats->shots_fired;
        if (accuracy > 0x64) {
            accuracy = 0x64;
        }
    } else {
        accuracy = 0;
    }
    return accuracy;
}

INCLUDE_ASM("asm/nonmatchings/menu_overlay/medals_and_rank", fake_func_800CC3D4);

// DO NOT DELETE ME, I am necessary for matching
static const u32 datajunk UNUSED = 0x8FC200C0;

char *gCreditsTextPtr =
    "#m:0#s:1Codesigned and Developed by#s:0Factor 5 and LucasArts##:8#s:1#g:2#e:2Project Leader &\n"
    "Programming#s:0Mark Haigh-Hutchinson#s:1LucasArts#s:1#e:1Lead Programmer &\n"
    "Additional Design#s:0Holger Schmidt#s:1Factor 5##:8#c#s:1#g:2#e:2\n"
    "Lead Level Designer#s:0Kevin Schmitt#s:1LucasArts#s:1#e:1Technical Lead,\n"
    "Sound & Microcode Programming#s:0Thomas Engel#s:1Factor 5##:8#c#s:1#g:2#e:2Level Designers#s:0Chris Klie\n"
    "Jeffrey Kung\n"
    "John Kathrein\n"
    "Ryan Kaufman#s:1LucasArts#s:1#e:1\n"
    "\n"
    "Enemy AI Design &\n"
    "Effects Programming#s:0Jens Petersam#s:1Factor 5##:8#c#s:1#g:2#e:2Lead Artist#s:0Craig Rundels#s:1LucasArts#s:1#e:1Front-End & Cutscene Programming#s:0Florian Sauer#s:1Factor 5##:8#c#s:1#g:2#e:23D Artists#s:0David Bogan\n"
    "Gaurav Mathur\n"
    "Marc Overney\n"
    "Razmig Mavlian\n"
    "Suzanne House#s:1LucasArts#s:1#e:1\n"
    "\n"
    "\n"
    "Level Editor Programming#s:0Dirk Jagalski#s:1Factor 5##:8#c#s:1#g:2#e:2Texture Artists#s:0Buddy Hannon\n"
    "Paul Topolos#s:1LucasArts#s:1#e:13D and 2D Art#s:0Mario Wagner#s:1Factor 5##:8#c#s:1#g:2#e:2Aesthetic Advisor#s:0Paul Topolos#s:1LucasArts#s:1#e:1Additional Art#s:0Bastian Hoppe#s:1Factor 5##:8#c#s:1#g:2#e:2Cutscenes#s:0Marc Overney#s:1LucasArts#s:1\n"
    "Tools Programming#s:0Hwei-Li Tsao#s:1LucasArts#s:1#e:1\n"
    "\n"
    "Original Music\n"
    "Composer & Director#s:0Chris H\374lsbeck#s:1Factor 5##:8#c#s:1#g:2#e:2Production Managers#s:0Brett Tosti\n"
    "Dan Connors#s:1LucasArts#s:1#e:1\n"
    "Sound Design & Voice Editing#s:0Rudolf Stember#s:1Factor 5##:8#c#s:1#g:2#e:2Production Coordinator#s:0Dino Ago#s:1LucasArts#s:1\n"
    "Technical Liaison#s:0Chris Klie#s:1LucasArts#s:1#e:1\n"
    "Cutscenes#s:0Tobias Richter\n"
    "Rudolf Stember#s:1Factor 5##:8#c#s:1#g:2#e:2Lead Tester#s:0Aaron Young#s:1LucasArts#s:1#e:1Producer & President#s:0Julian Eggebrecht#s:1Factor 5##:8#c#s:1#g:2#e:2Assistant Lead Tester#s:0Michael Dillon\n"
    "Corey Navage#s:1LucasArts#s:1#e:1\n"
    "I.S. Department#s:0Ren\351 F. Henke#s:1Factor 5##:8#c#m:1\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "#QUALITY ASSURANCE\n"
    "\n"
    "Testers\tChip Hinnenberg\n"
    "\tDan Mihoerck\n"
    "\tDarren Brown\n"
    "\tDarren Koepp\n"
    "\tErik Ellicock\n"
    "\tJeff Sanders\n"
    "\tJesse Moore\n"
    "\tJohn 'Buzz' Buzolich\n"
    "\tJulio Torres\n"
    "\tLeland Chee\n"
    "\tLeyton Chew\n"
    "\tMarcus Gaines\n"
    "\tScott Tingley\n"
    "\n"
    "International Lead Tester\tDana Fong\n"
    "Quality Assurance Manager\tMark Cartwright\n"
    "Quality Assurance Supervisor\tDan Pettit\n"
    "\n"
    "\n"
    "#VOICE\n"
    "\n"
    "Voice Department Manager\tTamlynn Niglio\n"
    "Voice Producer & Director\tDarragh O' Farrell\n"
    "Voice Editor\tCoya Elliott\n"
    "Assistant Voice Editor\tCindy Wong\n"
    "Voice Production Coordinator\tPeggy Bartlett\n"
    "\n"
    "\n"
    "#VOICE CAST\n"
    "\n"
    "LUKE SKYWALKER\tBob Bergen\n"
    "WEDGE ANTILLES\tRobert Foster\n"
    "KASAN MOOR\tOlivia Hussey\n"
    "HAN SOLO\tNeil Ross\n"
    "DACK RALTER\tRaphael Sbarge\n"
    "CRIX MADINE\tTerry McGovern\n"
    "ROGUE TEN\tPaul Amendt\n"
    "GENERAL RIEEKAN\tNeil Ross\n"
    "WES JANSON\tTerry McGovern\n"
    "\n"
    "OTHER ROGUE MEMBERS\tPaul Amendt\n"
    "\tOlivia Hussey\n"
    "\tRaphael Sbarge\n"
    "\tRobert Foster\n"
    "\tTerry McGovern\n"
    "\n"
    "Voices recorded at\tScreenMusic Studios &\n"
    "\tLucasArts\n"
    "\tEntertainment Company LLC\n"
    "Voice Script\tKevin Schmitt\n"
    "\tRyan Kaufman\n"
    "\n"
    "Star Wars Theme and\n"
    "Incidental Music Composed by\tJohn Williams\n"
    "\n"
    "\n"
    "International Manager\tCarole Degoulet\n"
    "International Programmer\tAndre Bremer\n"
    "International Coordinator\tAdam Pasztory\n"
    "International Development Manager\tAric Wilmunder\n"
    "\n"
    "Product Marketing Manager\tJoel Dreskin\n"
    "\n"
    "Manual Writers\tMollie Boero\n"
    "\tVictor Cross\n"
    "Manual Designer\tPatty Hill\n"
    "\n"
    "Internet Marketing Specialist\tJason Deadrich\n"
    "\n"
    "Package Design\tMoore & Price\n"
    "Box Art\tGreg Winters\n"
    "\n"
    "Public Relations\tTom Sarris\n"
    "\tHeather Twist\n"
    "\tJosh Moore\n"
    "\n"
    "Art Department Technical Manager\tJessica Forys\n"
    "Art Department Coordinator\tLisa Henley\n"
    "Art Department Administrator\tAllison Purdy\n"
    "\n"
    "Product Support Manager\tDan Gossett\n"
    "Product Support Supervisor\tDave Harris\n"
    "Hint Line Supervisor\tTabitha Tosti\n"
    "Senior Hint Line Representative\tBob McGehee\n"
    "\n"
    "I.S. Department\tJames Wood\n"
    "\tAdam Feinglass\n"
    "\tDick Blair\n"
    "\tEd Chin\n"
    "\tErik Ellestad\n"
    "\tIan Campbell\n"
    "\tJim Gordon\n"
    "\tJohn Kenny\n"
    "\tKevin Von Aspern\n"
    "\tLaurel Woods\n"
    "\tRandy Severson\n"
    "\tTom Caudle\n"
    "\n"
    "Lucasfilm Licensing\tAllan Kausch\n"
    "\tAthena Portino\n"
    "\tDan Riha\n"
    "\tHoward Roffman\n"
    "\tStacy Mollema\n"
    "\n"
    "President\tJack Sorensen\n"
    "Director of Development\tSteve Dauterman\n"
    "Director of Sales and Marketing\tMary Bihr\n"
    "\n"
    "Controller\tTom McCarthy\n"
    "Business Affairs\tJeremy Salesin\n"
    "\tJocelyn Lamm\n"
    "Director of Art\tKaren Chelini\n"
    "Manager of Production Operations\tCamela Boswell\n"
    "\n"
    "\n"
    "#THANKS TO NINTENDO OF AMERICA\n"
    "\n"
    "Don James\tJim Merrick\n"
    "Ken Lobb\tMark DeLoura\n"
    "Michael Kelbaugh\tSteve Okimoto\n"
    "\n"
    "Testers NOA\tTim Casey\n"
    "\tPat Wells\n"
    "\tJeffrey Storbo\n"
    "\tRandy Shoemake\n"
    "\tJim Holdeman\n"
    "\tTodd Buechele\n"
    "\tPatrick McArdle\n"
    "\tNOA Bug Squadron\n"
    "\n"
    "\n"
    "#THANKS TO NINTENDO OF EUROPE\n"
    "\n"
    "Wolfgang Ebert\tMichael Friesl\n"
    "\n"
    "#SPECIAL THANKS\n"
    "\n"
    "Amit Shalev\tC. Andrew Nelson\n"
    "Chris Needham\tClint Bajakian\n"
    "Diane Dybalski\tDavid Hunziker\n"
    "Eric Johnston\tGabriel McDonald\n"
    "Garry Gaber\tGillian Libbert\n"
    "Graham Annable\tHaden Blackman\n"
    "Jon Knoles\tKevin Grandt\n"
    "Kristen Monkitas\tLarry the O\n"
    "Mark Blattel\tMartin Simpson\n"
    "Michael Land\tNick Pavis\n"
    "Paul Pierce\tSam Hosier\n"
    "The 'Behind the Magic Team'\tThe 'Rover' Team\n"
    "\n"
    "\n"
    "#PERSONAL THANKS\n"
    "\n"
    "Achim Moller\tAlexander Ehrath\n"
    "Andreas Escher\tAngie & Leigh\n"
    "Anja, Philipp & Timon\tAnnie\n"
    "Axel Klemenz\tBruno Wagner\n"
    "Christian Severin\tChristoph Winkler\n"
    "Cynthia\tDoc Bobo\n"
    "Donald Ago\tGunda & Anja Wegner\n"
    "Harvey\tHeiko Linck\n"
    "Holger Schwendler\tJack Birk\n"
    "Janosch\tJuliarose Kloepping\n"
    "Kai Muscheid Lohnert\tKalani Streicher\n"
    "Kathrin S. Kramer\tKlaus-Dieter Hartwig\n"
    "Lisa, Gus, Olive\tLutz Osterkorn\n"
    "Maren Hoppe\tMatthias Donauer\n"
    "Max\tMelanie and Emma, Diana and Ronnie\n"
    "Michelle Burgdorf\tMichelle, Lucy, and Oscar\n"
    "Mike & Megan\tMom, Daddy, and Radhika\n"
    "Mossy and Zimbo\tMr. and Mrs. Schmitt\n"
    "Multimediapark Langen\tOksana Rundels\n"
    "Peter & Jacek Maron\tPit\n"
    "Rob, Steve & the Team\tRobin Stember\n"
    "Shon Bros.\tSiope & Stefan Schulze\n"
    "Stefan Tsuparidis\tSteffen Blass\n"
    "Sven Werner\tTeddy and Stevie the Cat\n"
    "Thomas & Holle M\374nster\tWilli B\344cker\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "\n"
    "~#m:0#s:1Very Special Thanks to#s:0GEORGE LUCAS#q##:4";
u32 D_menu_overlay_800CD514[3] = { 0x0C01F603, 0x00000000, 0x8FC30024 };
static const u32 rodata_padding_medals_and_rank[] UNUSED = { 0xC7C00024, 0x44801000, 0x4602003C };

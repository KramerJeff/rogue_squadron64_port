#include "mission_overlay/song_slots_cues.c"

#include <stddef.h>

_Static_assert(offsetof(struct SceneDat, count) == offsetof(struct dat_file_header, type6_count), "scene song item count is the type-6 count");
_Static_assert(offsetof(struct SceneDat, items) == offsetof(struct dat_file_header, type6_ptrs), "scene song items are the type-6 list");
_Static_assert(sizeof(((struct SceneDat *)0)->items) == 4, "scene song item list is a word");

void rs64t_level_song_change(int *o) {
    gMusicLevelSong.groupId = 3;
    gMusicLevelSong.songId = 7;
    gMusicQueuedLevelSong.groupId = 4;
    gMusicQueuedLevelSong.songId = 9;
    gMusicZoneStack[0].groupId = 3;
    gMusicZoneStack[0].songId = 7;
    gMusicZoneStack[0].seqId = 11;
    gMusicZoneStack[1].groupId = 3;
    gMusicZoneStack[1].songId = 8;
    gMusicZoneStack[1].seqId = 12;
    gMusicZoneStack[2].groupId = 5;
    gMusicZoneStack[2].songId = 7;
    gMusicZoneStack[2].seqId = 13;
    applyQueuedLevelSong(1);
    o[0] = gMusicZoneStack[0].groupId == 4 && gMusicZoneStack[0].songId == 9 && gMusicZoneStack[0].seqId == -1;
    o[1] = gMusicZoneStack[1].groupId == 3 && gMusicZoneStack[1].songId == 8 && gMusicZoneStack[1].seqId == 12;
    o[2] = gMusicZoneStack[2].groupId == 5 && gMusicZoneStack[2].songId == 7 && gMusicZoneStack[2].seqId == 13;
    o[3] = gMusicLevelSong.groupId == 4 && gMusicLevelSong.songId == 9;
}

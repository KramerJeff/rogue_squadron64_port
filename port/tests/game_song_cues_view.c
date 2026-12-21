#include "mission_overlay/song_slots_cues.c"

#include <stddef.h>

_Static_assert(offsetof(struct SceneDat, count) == offsetof(struct dat_file_header, type6_count), "scene song item count is the type-6 count");
_Static_assert(offsetof(struct SceneDat, items) == offsetof(struct dat_file_header, type6_ptrs), "scene song items are the type-6 list");
_Static_assert(sizeof(((struct SceneDat *)0)->items) == 4, "scene song item list is a word");

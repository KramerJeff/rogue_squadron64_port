#ifndef RS64_CONTROLS_ACTIONS_H
#define RS64_CONTROLS_ACTIONS_H

#include "PR/ultratypes.h"

const char *rs64_controls_action_for(const u16 *layout, int count, u16 n64_bit);
const char *rs64_controls_game_action(u16 n64_bit);

#endif

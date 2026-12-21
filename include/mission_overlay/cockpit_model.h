#ifndef MISSION_COCKPIT_MODEL_H
#define MISSION_COCKPIT_MODEL_H

#include "PR/ultratypes.h"

#include "player.h"

/* scale is unused, but the caller passes it */
void nudgeCockpitSway(struct inner_player_struct *player, f32 *dir, f32 scale);
f32 getCockpitDisplayTimer(void);
void accumulateVectorInObjectFrame(f32 *out, f32 *local, void *object);
struct UnkMat4x3Copy;
void copyCockpitModelMatrix(struct UnkMat4x3Copy *arg0);

void setCockpitNpcTimer(void *ctx, f32 timer);

#endif

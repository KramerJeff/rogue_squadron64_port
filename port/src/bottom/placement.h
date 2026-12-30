#ifndef RS64_BOTTOM_PLACEMENT_H
#define RS64_BOTTOM_PLACEMENT_H

enum { RS64_HUD_RADAR, RS64_HUD_SHIELDS, RS64_HUD_LIVES, RS64_HUD_WEAPON, RS64_HUD_OBJECTIVES, RS64_HUD_ITEMS };

void rs64_placement_bottom_available(int available);
int rs64_placement_has_bottom(void);
int rs64_hud_wants_bottom(int item);
int rs64_hud_on_top(int item);
int rs64_hud_on_bottom(int item);

#endif

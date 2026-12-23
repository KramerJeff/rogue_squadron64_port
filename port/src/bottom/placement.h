#ifndef RS64_BOTTOM_PLACEMENT_H
#define RS64_BOTTOM_PLACEMENT_H

enum { RS64_HUD_RADAR, RS64_HUD_SHIELDS, RS64_HUD_LIVES, RS64_HUD_WEAPON, RS64_HUD_OBJECTIVES, RS64_HUD_ITEMS };
enum { RS64_PLACE_TOP = 1, RS64_PLACE_BOTTOM = 2, RS64_PLACE_BOTH = 3 };

void rs64_placement_set(int item, int place);
void rs64_placement_bottom_available(int available);
int rs64_placement_has_bottom(void);
int rs64_hud_on_top(int item);
int rs64_hud_on_bottom(int item);

#endif

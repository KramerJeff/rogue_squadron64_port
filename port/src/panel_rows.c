#include "panel.h"
#include "panel_rows.h"

#define OFF_ON {"Off", "On", 0}
#define SCREENS {"Bottom", "Top", "Both"}

const Rs64PanelSetting rs64_panel_settings[] = {
    {RS64_SET_RESOLUTION, RS64_PANEL_PICTURE, "Resolution", {"Full", "N64", 0}, "Draws at the screen's own size.", 0},
    {RS64_SET_WIDESCREEN, RS64_PANEL_PICTURE, "Widescreen", {"Off", "16:9", "Fill"}, "Fill uses the whole screen.", 0},
    {RS64_SET_ANTI_ALIASING, RS64_PANEL_PICTURE, "Anti-aliasing", {"Off", "2x", "4x"}, "Smooths jagged edges.", 0},
    {RS64_SET_SUPERSAMPLING, RS64_PANEL_PICTURE, "Supersampling", OFF_ON, "Draws larger, then shrinks.",
     "Uses a lot more battery"},
    {RS64_SET_TEXTURE_FILTER, RS64_PANEL_PICTURE, "Distant textures", {"N64", "Smooth", 0},
     "Smooth makes faraway ground, ships and buildings shimmer less.", 0},
    {RS64_SET_HD_TEXTURES, RS64_PANEL_PICTURE, "HD textures", OFF_ON, "Uses the texture pack, if one is installed.", 0},
    {RS64_SET_MENU_ART, RS64_PANEL_PICTURE, "Menu art", {"Wide", "Original", 0},
     "Wide backdrops in the game's menus, if the pack has them.", 0},
    {RS64_SET_FRAME_RATE, RS64_PANEL_PERFORMANCE, "Frame rate", {"30", "60", 0},
     "60 is smoother. 30 saves battery.", 0},
    {RS64_SET_DRAW_DISTANCE, RS64_PANEL_PERFORMANCE, "Draw distance", {"N64", "Far", "Max"},
     "How far away land and buildings appear.", 0},
    {RS64_SET_SHIP_DETAIL, RS64_PANEL_PERFORMANCE, "Ship detail", {"High", "Low"},
     "Triangles in the new ships. Needs New ships on.", 0},
    {RS64_SET_FRAME_TIMES, RS64_PANEL_PERFORMANCE, "Frame times", OFF_ON,
     "Shows speed numbers. The same in every profile.", 0},
    {RS64_SET_PERFORMANCE_LOG, RS64_PANEL_PERFORMANCE, "Performance log", OFF_ON,
     "Writes a log file while you play. The same in every profile.", 0},
    {RS64_SET_LOOK_GLOW, RS64_PANEL_LOOK, "Glow", {"Off", "Soft", "Strong"}, "Engines and lasers bleed light.", 0},
    {RS64_SET_LOOK_HDR, RS64_PANEL_LOOK, "HDR", OFF_ON, "Brighter lights.", 0},
    {RS64_SET_LOOK_GRADING, RS64_PANEL_LOOK, "Colour grading", OFF_ON, "Warmer, deeper colour for each level.", 0},
    {RS64_SET_LOOK_FOG, RS64_PANEL_LOOK, "Smooth fog", OFF_ON, "Fog without steps.", 0},
    {RS64_SET_LOOK_WATER, RS64_PANEL_LOOK, "Water", {"N64", "Smooth", "Real"}, "Real adds moving waves.", 0},
    {RS64_SET_LOOK_SHINE, RS64_PANEL_LOOK, "Water shine", {"Medium", "High", "Low"},
     "How strongly the sun glints on real water.", 0},
    {RS64_SET_LOOK_SUN, RS64_PANEL_LOOK, "Sun shadows", {"Off", "Craft", "All"},
     "Craft, or craft and scenery, cast shadows.", 0},
    {RS64_SET_LOOK_SKY, RS64_PANEL_LOOK, "Sky", {"N64", "Real", 0}, "Repainted skies, on the levels that have one.", 0},
    {RS64_SET_LOOK_LAND, RS64_PANEL_LOOK, "Terrain", {"N64", "Detail", 0}, "Finer ground and rounder hills.", 0},
    {RS64_SET_LOOK_BUILDINGS, RS64_PANEL_LOOK, "New buildings", OFF_ON,
     "Rebuilt buildings, on the levels that have them.", 0},
    {RS64_SET_LOOK_SHIPS, RS64_PANEL_LOOK, "New ships", OFF_ON, "Rebuilt rebel ships and TIEs.", 0},
    {RS64_SET_LOOK_LAMPS, RS64_PANEL_LOOK, "Lamp light", OFF_ON, "Explosions and lamps light up ships and buildings.", 0},
    {RS64_SET_LOOK_HILLS, RS64_PANEL_LOOK, "Hill shadows", OFF_ON, "Hills cast shadows on the ground, ships and buildings.", 0},
    {RS64_SET_LOOK_TRENCH, RS64_PANEL_LOOK, "Film trench", OFF_ON, "The Death Star trench, panelled and lit like the film.", 0},
    {RS64_SET_HUD_RADAR, RS64_PANEL_SECOND_SCREEN, "Radar", SCREENS, "Which screen shows the radar.", 0},
    {RS64_SET_HUD_SHIELDS, RS64_PANEL_SECOND_SCREEN, "Shields and lives", SCREENS,
     "Which screen shows them. On top, lives fade after a few seconds.", 0},
    {RS64_SET_HUD_WEAPON, RS64_PANEL_SECOND_SCREEN, "Weapon", SCREENS, "Which screen shows the secondary weapon.", 0},
    {RS64_SET_PERFORMANCE_PAGE, RS64_PANEL_SECOND_SCREEN, "Performance page", {"On", "Off", 0},
     "Live speed, heat and power on the bottom screen.", 0},
    {RS64_SET_MEDAL_PAGE, RS64_PANEL_SECOND_SCREEN, "Medal page", {"On", "Off", 0},
     "Live medal targets on the bottom screen.", 0},
    {RS64_SET_BOTTOM_LOGO, RS64_PANEL_SECOND_SCREEN, "Bottom logo", {"On", "Off", 0},
     "The logo on the bottom screen between missions.", 0},
};

const int rs64_panel_setting_count = sizeof(rs64_panel_settings) / sizeof(rs64_panel_settings[0]);

int rs64_panel_setting_step(Rs64Setting s, int value, int dir) {
    static const int shine[3] = {RS64_SHINE_LOW, RS64_SHINE_MEDIUM, RS64_SHINE_HIGH};
    int n = rs64_settings_values(s);
    int at = 0;
    if (s != RS64_SET_LOOK_SHINE) {
        return (value + dir + n) % n;
    }
    while (at < 2 && shine[at] != value) {
        at++;
    }
    return shine[(at + dir + 3) % 3];
}

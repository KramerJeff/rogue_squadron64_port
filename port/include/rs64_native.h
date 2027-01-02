#ifndef RS64_NATIVE_H
#define RS64_NATIVE_H

#include <stdint.h>

#include "../src/bottom/placement.h"
#include "../src/bottom/snapshot.h"
#include "../src/draw_distance.h"
#include "../src/draw_room.h"
#include "../src/far_props.h"
#include "../src/screen_boot.h"

#define RS64_BE8(i) ((i) ^ 3)
#define RS64_BE16(o) ((o) ^ 2)
#define RS64_BE16_INDEX(k) ((k) ^ 1)

unsigned char *rs64_rdram_base(void);
unsigned char *rs64_rdram_end(void);
void *rs64_low_alloc(unsigned int size);
void rs64_milestone(const char *name);
void rs64_panel_request_open(void);
void rs64_frame_sent(void);
void rs64_frame_note(int frame, const float *pos);
void rs64_mission_result_note(int result);
void rs64_mission_stats_note(float elapsed, unsigned int time, unsigned int shots, unsigned int landed, int kills,
                             int saved, int bonus);
int rs64_frame_rate_min_retraces(int game_value, int in_flight);
void rs64_frame_rate_set_in_flight(int on);
int rs64_frame_rate_in_flight(void);
float rs64_frame_rate_fixed_step(void);
void rs64_frame_rate_mission_start(void);
int rs64_frame_rate_mission_step(float dt, int *whole);
int rs64_complete_mission_parse(const char *arg);
int rs64_complete_mission_due(int frame);
enum { RS64_SCENE_BUILD, RS64_SCENE_DRAW, RS64_SCENE_DONE };
enum { RS64_HIDE_DEMO_TEXT = 1, RS64_HIDE_SIGHT = 2, RS64_HIDE_MUSIC = 4 };
void rs64_scene(int stage);
int rs64_hidden(int what);
void rs64_volumes(unsigned char *music, unsigned char *speech);
void rs64_app_pause_mission_start(void);
int rs64_app_pause_take(int playing);
void rs64_fixed_step_set(int on);
int rs64_fixed_step(void);
int rs64_mission_parse(const char *arg);
int rs64_mission_level(void);
int rs64_craft_parse(const char *arg);
int rs64_mission_craft(int default_craft);
void rs64_cutscene_set(int on);
int rs64_cutscene(void);
int rs64_cheat_add(const char *code);
int rs64_cheat_count(void);
const char *rs64_cheat_code(int i);
int rs64_mission_craft_ready(int craft, unsigned int naboo_key);
int rs64_cheat_note(const char *code, int accepted);
void rs64_naboo_key_note(unsigned int key);
void rs64_mission_note(int level, int craft);
int rs64_first_demo(int current);
void rs64_overlay_restore(int overlay);
void rs64_cont_consumed(void);
void rs64_cont_fresh(void *pad);
void rs64_exit(int code);
void rs64_os_idle(void);
void rs64_swap32(void *p, unsigned long nwords);
int rs64_snd_convert_proj(void *file, unsigned int size);
int rs64_snd_convert_pool(void *file, unsigned int size);
int rs64_snd_convert_sdir(void *file, unsigned int size);
int rs64_snd_convert_sng(void *file, unsigned int size);
void rs64_swap16(void *p, unsigned long nhalves);
void rs64_swap_manifest_entries(void *entries, unsigned long count);
struct partial_image_header;
void rs64_image_fix_partial(struct partial_image_header *img);
void *rs64_image_file_replace(void *file, unsigned int size, unsigned int *native_size);
void *rs64_image_single_replace(void *file);
void *rs64_hmt_load(const unsigned char *file, unsigned int size, unsigned short heap_flags);
int rs64_hmt_naboo_check(const unsigned char *file, unsigned int size);
void rs64_hmt_naboo_note(const void *hmt);
void *rs64_hob_load(const unsigned char *file, unsigned int size, unsigned short heap_flags);
void *rs64_hmp_load(const unsigned char *file, unsigned int size);
void rs64_hmp_tex_swap(void *tex, unsigned int size);
int rs64_dat_swap(unsigned char *file, unsigned int size);
char *rs64_arena_string(const char *s);
int rs64_cuts_swap(unsigned char *file, unsigned int size);
void *rs64_anim_replace(void *file, unsigned int size, unsigned short heap_flags);
unsigned int rs64_fn_handle(void *fn);
void *rs64_fn_ptr(unsigned int handle);
void rs64_musyx_voice_in_ram(int voice);
unsigned short rs64_jfif_width(void *state);
unsigned short rs64_jfif_height(void *state);
void rs64_gfx_tag_texture_addr(unsigned int rdram_addr, const char *asset_key);
void rs64_gfx_tag_texture_addr_sized(unsigned int rdram_addr, const char *asset_key, unsigned short width, unsigned short height);
void rs64_gfx_set_pending_asset_key(const char *asset_key);
void rs64_gfx_set_pending_hmt_key(const char *hmt_path, unsigned int tex_index, const char *tex_name);
void rs64_gfx_set_pending_hud_key(const char *asset, unsigned int index, const char *tex_name);
void rs64_gfx_set_pending_hud_frame(const char *asset, const char *tex_name, unsigned int frame, unsigned short width,
                                    unsigned short frame_height, unsigned short sheet_height);
void rs64_gfx_set_pending_backdrop_tile(const char *name, unsigned int index, unsigned short tile_width,
                                        unsigned short tile_height, unsigned short width, unsigned short height);
void rs64_gfx_commit_pending_asset_tag(unsigned int rdram_addr, unsigned short width, unsigned short height);
void rs64_gfx_on_texture_arena_free(unsigned int freed_addr, unsigned int freed_size, unsigned int arena_end);
void rs64_gfx_name_level_tile(unsigned int rdram_addr, unsigned int index);
void rs64_gfx_clear_texture_tags(void);

#define RS64_WIDE_MARK_AREA 0x00575301u
#define RS64_WIDE_MARK_SHIFT 0x00575302u
#define RS64_WIDE_MARK_STRETCH 0x00575303u
#define RS64_FAR_SKY_MARK 0x00575401u
#define RS64_SCENE_END_MARK 0x00575402u
#define RS64_WATER_MARK 0x00575403u
#define RS64_CAST_MARK 0x00575404u
#define RS64_MODEL_MARK 0x00575405u
#define RS64_SKY_MARK 0x00575406u
#define RS64_WHOLE_MARK 0x00575410u
#define RS64_WHOLE_TINT_MARK 0x00575411u
#define RS64_WHOLE_POSE_MARK 0x00575412u
#define RS64_WHOLE_HIDE 0x80000000u
#define RS64_BUILDING_WORDS 2
#define RS64_PERSON_WORDS 3
#define RS64_LIGHT_MARK 0x00575420u
#define RS64_LIGHT_WORDS 12
#define RS64_SUN_MARK 0x00575500u
#define RS64_SUN_WORDS 16
#define RS64_SUN_FULL 1
#define RS64_LAMP_MARK 0x00575700u
#define RS64_LAMPS 16
#define RS64_LAMP_WORDS 7
#define RS64_CUTSCENE_FOV 49.330357f
#define RS64_CUTSCENE_FULL_FOV 62.354587f
static inline int rs64_cutscene_height(int full) {
    return full * 170 / 224;
}
static inline float rs64_n64_view(float fov, int *height) {
    if (fov != RS64_CUTSCENE_FULL_FOV) {
        return fov;
    }
    *height = rs64_cutscene_height(*height);
    return RS64_CUTSCENE_FOV;
}
float rs64_widescreen_x_scale(float aspect);
float rs64_widescreen_current(void);
float rs64_widescreen_wide_scale(void);
int rs64_widescreen_hud_shift(int x, int screen_width);
void rs64_widescreen_shift_set(const void *key, int dx);
int rs64_widescreen_shift_for(const void *key);
void rs64_widescreen_stretch_set(const void *key, int on);
int rs64_widescreen_stretched(const void *key);
void rs64_widescreen_shift_clear(void);
unsigned rs64_screen_area(int mission_camera);
int rs64_far_sky(int mission_camera);
void rs64_scene_marks_latch(void);
int rs64_scene_marks(void);
void rs64_scene_end_next(void);
int rs64_scene_end_take(void);
void rs64_water_reset(void);
int rs64_water_waves(int slot, const unsigned char *heights, int level, float amplitude, float phase_x, float phase_z,
                     float dt);
void rs64_water_normals(int tile, const unsigned short *blocks, float (*normals)[3], float height_scale);
void rs64_water_shore(unsigned int index, const unsigned char *blend, const signed char *land, int tile);
void rs64_water_origin(float x, float z);
void rs64_water_picture_list(unsigned int list, const unsigned short *map, unsigned int count, float at);
unsigned int rs64_water_mark(int level);
int rs64_water_height(const signed char *heights, unsigned int point);
void rs64_sky_tick(float dt);
int rs64_sky_word(unsigned int *time);
void rs64_land_load(int level, const unsigned short *map, const void *tiles, int width, int height, float scale, float base,
                    float x, float z);
void rs64_sun_latch(void);
int rs64_sun_words(int scene, float (*camera)[3], const float *light, unsigned int *out);
void rs64_light_words(int scene, float (*camera)[3], const float *location, const float *base, const float *sun,
                      const float *level, unsigned int *out);
void rs64_lamps_clear(void);
void rs64_lamp_lit(const void *key, const float *grid_place, float grid_range, const float *rgb, const float *origin);
void rs64_lamp_out(const void *key);
int rs64_lamp_words(int scene, float (*camera)[3], unsigned int *out);
int rs64_sun_hides_flat(int player, const float *pos);
void rs64_mesh_cover(const void *mesh, const void *faces, const void *ctx);
void rs64_mesh_uncover(const void *mesh);
void rs64_mesh_forget(const void *from, unsigned int size);
void rs64_buildings_latch(void);
void rs64_dome_show(const void *mesh, float clock, float up);
void rs64_dome_hit(const short *way, float age, int green);
int rs64_building_words(const void *node, int hide, unsigned int *out);
int rs64_new_models_lit(void);
int rs64_ship_glows(const char *object, int count);
float *rs64_ship_glow(const char *object, int point, const float (*node)[3], float *made, float *out);
void rs64_people_object(const void *node);
void rs64_people_drawn(int first, int last, int first_sorted, int last_sorted);
int rs64_people_words(int sorted, int index, int hide, unsigned int *out);
int rs64_people_lit(void);
void rs64_sun_submit(const void *node, int player, const char *name);
void rs64_sun_object(const void *node);
void rs64_sun_drawn(int first, int last, int first_sorted, int last_sorted);
int rs64_sun_casts(int sorted, int index);
float rs64_camera_wide_scale(int mission_camera, float picture_aspect);
int rs64_cutscene_cells(int n64_cells);
float rs64_terrain_wide_scale(int mission_camera, float picture_aspect);
void rs64_fit_screen_wipe(float m[4][3]);
int rs64_wipe_side_columns(int columns);

#endif

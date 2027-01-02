include(${CMAKE_CURRENT_LIST_DIR}/rs64_tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/difftest.cmake)

set(STUBS ${CMAKE_CURRENT_LIST_DIR}/lifecycle_stubs.c)
set(GFX gfx/interp.c gfx/addr.c gfx/frame.c gfx/geometry.c gfx/ground.c gfx/tmem.c gfx/texture.c gfx/hd_pack.c gfx/rect.c gfx/mips.c gfx/static_model.c gfx/dome.c gfx/rubble.c gfx/bunker.c rdram.c host_memory.c widescreen.c water.c level_light.c)
set(GLES_NEEDS perf.c gfx/hd_pack.c gfx/vi_place.c gfx/mips.c gfx/static_model.c)
set(OVERLAY overlay.c font.c settings.c profiles.c controls.c viewport.c)
set(TEXT window_text.c drawer.c ui_font.c look_toggle.c quads.c gfx/frame.c panel.c panel_rows.c bottom/page.c ${STUBS} ${OVERLAY})
set(PRESENT present.c perf_log.c device_stats.c performance.c water.c sun.c level_light.c lamps.c buildings_switch.c gfx/dome.c app_pause.c bottom/placement.c viewport.c widescreen.c overlay.c frame_stats.c png.c font.c settings.c profiles.c controls.c)
set(INPUT input/input.c look_toggle.c controls.c bottom/page.c overlay.c font.c settings.c profiles.c panel.c panel_rows.c ${STUBS} viewport.c)
set(INPUT_DEPENDS)
if(NOT ANDROID)
    list(APPEND INPUT input/script.c ${RS64_MILESTONES})
    set(INPUT_DEPENDS rs64_milestones)
endif()

rs64_add_test(test_rs64_test)
rs64_add_run(compare_check_counts_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_compare_check_counts.py)
rs64_add_run(backdrop_pack_check COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/test_backdrop_pack.py)
rs64_add_run(build_hd_pack_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/test_build_hd_pack.py)
rs64_add_run(terrain_tuner_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/terrain_tuner/test_tuner.py PROPERTIES SKIP_RETURN_CODE 77)
rs64_add_run(building_review_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/building_review/test_building_review.py)
rs64_add_run(new_buildings_unwrap COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/new_buildings/test_unwrap.py)
rs64_add_run(ground_layout_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/test_ground_layout.py)
rs64_add_run(layout_check_cases
    COMMAND ${Python3_EXECUTABLE} -B ${CMAKE_CURRENT_LIST_DIR}/test_layout_check.py ${CMAKE_C_COMPILER} ${RS64_ROOT}/port/layout_checks)
rs64_add_test(test_fp_helpers)
rs64_add_run(test_helper_cases
    COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DHELPERS=${RS64_ROOT}/port/tests
        -P ${RS64_ROOT}/port/tests/test_rs64_tests_cmake.cmake)
rs64_add_run(check_object_count_cases
    COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DCHECK_SCRIPT=${RS64_ROOT}/port/tests/check_object_count.cmake
        -P ${RS64_ROOT}/port/tests/test_check_object_count.cmake)
rs64_add_run(mission_cmake_cases
    COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DMISSION_SCRIPT=${RS64_ROOT}/port/tests/mission.cmake
        -DREPEAT_SCRIPT=${RS64_ROOT}/port/tests/mission_repeat.cmake
        -P ${RS64_ROOT}/port/tests/test_mission_cmake.cmake)
rs64_add_run(check_labels_cases COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/port/tests/test_check_labels.py)
rs64_add_run(trailer_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/trailer/test_trailer.py)
rs64_add_run(compare_off_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_compare_off.py)
rs64_add_run(wide_bars_cases
    COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DPYTHON=${Python3_EXECUTABLE}
        -DCHECK=${RS64_ROOT}/tools/port/check_bars.py -DBARS_SCRIPT=${RS64_ROOT}/port/tests/wide_bars.cmake
        -DMAKE_PNG=${RS64_ROOT}/port/tests/wide_bars_picture.py -P ${RS64_ROOT}/port/tests/test_wide_bars_cmake.cmake)
if(NOT ANDROID)
    include(${CMAKE_CURRENT_LIST_DIR}/wide_bars_tests.cmake)
endif()
rs64_add_rom_test(boot_gfx_tasks SCRIPT boot_gfx_tasks.cmake TIMEOUT 90)
if(NOT ANDROID)
    rs64_add_rom_test(boot_audio_slow SCRIPT boot_audio_slow.cmake TIMEOUT 180)
endif()

if(NOT ANDROID)
    rs64_add_rom_test(backdrop_pack_title SCRIPT backdrop_pack.cmake TIMEOUT 700 SKIP "SKIP: no ROM;SKIP: no EGL display"
        ARGS -DNAME=backdrop_pack_title -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(backdrop_pack_original SCRIPT backdrop_pack.cmake TIMEOUT 1000 SKIP "SKIP: no ROM;SKIP: no EGL display"
        ARGS -DNAME=backdrop_pack_original -DORIGINAL=1 -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(backdrop_pack_hd_off SCRIPT backdrop_pack.cmake TIMEOUT 1000 SKIP "SKIP: no ROM;SKIP: no EGL display"
        ARGS -DNAME=backdrop_pack_hd_off -DHD_OFF=1 -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(backdrop_pack_wipe SCRIPT backdrop_wipe.cmake TIMEOUT 600 LABEL menus
        SKIP "SKIP: no ROM;SKIP: no EGL display" ARGS -DNAME=backdrop_pack_wipe -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(backdrop_pack_wipe_original SCRIPT backdrop_wipe.cmake TIMEOUT 600 LABEL menus
        SKIP "SKIP: no ROM;SKIP: no EGL display" ARGS -DNAME=backdrop_pack_wipe_original -DORIGINAL=1 -DPYTHON=${Python3_EXECUTABLE})
endif()

if(NOT ANDROID)
    rs64_add_rom_test(mission_cutscene_mos_eisley SCRIPT mission_cutscene.cmake TIMEOUT 260
        ARGS -DNAME=mission_cutscene_mos_eisley -DLEVEL=0 -DEVENT=300:count:1:21 -DCAMERA=CameraPosition_01 -DEXIT=8 -DLIMIT=1)
    rs64_add_rom_test(mission_cutscene_level_5 SCRIPT mission_cutscene.cmake TIMEOUT 260
        ARGS -DNAME=mission_cutscene_level_5 -DLEVEL=5 -DEVENT=60:flag:35:1 -DCAMERA=cutscene_camera_on_Luke2 -DEXIT=8 -DLIMIT=1)
    rs64_add_rom_test(mission_cutscene_level_13 SCRIPT mission_cutscene.cmake TIMEOUT 260
        ARGS -DNAME=mission_cutscene_level_13 -DLEVEL=13 -DEVENT=60:count:50:12 -DCAMERA=Camera_01 -DEXIT=8 -DLIMIT=1)
    rs64_add_rom_test(mission_cutscene_level_17 SCRIPT mission_cutscene.cmake TIMEOUT 260
        ARGS -DNAME=mission_cutscene_level_17 -DLEVEL=17 -DEVENT=60:flag:7:1 -DCAMERA=Cam_03 -DEXIT=8 -DLIMIT=1)
    rs64_add_rom_test(mission_bombs SCRIPT mission_event.cmake TIMEOUT 260
        ARGS -DNAME=mission_bombs -DLEVEL=11 -DCRAFT=1 -DEXIT=mission_frame\#4 -DINPUT=drop_bombs.txt
            "-DEVENT=60:near:AT_AT_02:0:-5:9|180:damage:AT_AT_02:0" "-DEXPECT=AT_AT_02 has 19[0-9][0-9] health left")
    rs64_add_rom_test(mission_devastator_falls SCRIPT mission_event.cmake TIMEOUT 260
        ARGS -DNAME=mission_devastator_falls -DLEVEL=15 -DCRAFT=0 -DEXIT=mission_end
            "-DEVENT=60:near:Dev_South:0:-4:-40|60:count:2:2|60:count:10:20|120:hit:Dev_South:shield:9999|180:hit:Dev_South:f_01:9999|240:hit:Dev_South:f_02:9999"
            "-DEXPECT=mission result 1")
endif()

rs64_add_test(test_os_thread LIBS rs64_os)
set_target_properties(test_os_thread PROPERTIES ENABLE_EXPORTS ON)
rs64_add_test(test_os_thread_unnamed MAIN test_os_thread.c DEFS RS64_TEST_UNNAMED LIBS rs64_os ARGS timeout_dumps_and_exits_4)
rs64_add_run(test_os_thread_slow_save LABEL slow COMMAND test_os_thread slow_save_is_not_a_spin)
rs64_add_run(test_os_thread_blocked_host_call LABEL slow COMMAND test_os_thread blocked_host_call_is_not_a_spin)
rs64_add_run(test_os_thread_starved LABEL slow COMMAND test_os_thread starved_thread_is_not_a_spin)
rs64_add_run(test_os_thread_process_stall LABEL slow COMMAND test_os_thread process_stall_is_not_a_spin)
rs64_add_test(test_rom LIBS rs64_os)
rs64_add_test(test_os_services LIBS rs64_os)
rs64_add_test(test_os_sp LIBS rs64_os)
rs64_add_test(test_os_ai LIBS rs64_os)
rs64_add_test(test_os_libc LIBS rs64_os)
rs64_add_test(test_os_exit LIBS rs64_os)
rs64_add_test(test_vi_modes LIBS rs64_os)
rs64_add_test(test_vi_pacing LIBS rs64_os)
rs64_add_test(test_host_clock LIBS rs64_os)
rs64_add_test(test_eeprom_atomic LIBS rs64_os)
rs64_add_test(test_rumble LIBS rs64_os)
rs64_add_test(test_gu LIBS rs64_os)
rs64_add_test(test_overlay_state overlay_state.c ${CMAKE_CURRENT_LIST_DIR}/overlay_state_menu_view.c ${CMAKE_CURRENT_LIST_DIR}/overlay_state_mission_view.c LIBS rs64_os)
target_compile_options(test_overlay_state PRIVATE -fno-common)
target_compile_options(test_overlay_state PRIVATE -fno-common)
rs64_add_test(test_lifecycle lifecycle.c app_pause.c audio/sink.c audio/wav.c panel.c panel_rows.c bottom/page.c controls.c font.c settings.c profiles.c LIBS rs64_os)
rs64_add_run(test_lifecycle_watchdog LABEL slow COMMAND test_lifecycle watchdog_quiet_while_paused)
rs64_add_test(test_rom_symbols rom_symbols.c LIBS rs64_os)
rs64_add_test(test_rdram rdram.c host_memory.c LIBS rs64_os)

rs64_add_test(test_byteswap byteswap.c)
rs64_add_test(test_fn_handle fn_handle.c)
rs64_add_test(test_collider collider.c)
rs64_add_test(test_exit_at exit_at.c)
rs64_add_test(test_first_demo first_demo.c)
rs64_add_test(test_mission_hooks mission_hooks.c)
rs64_add_test(test_screens mission_hooks.c LIBS rs64_debug)
rs64_add_test(test_timing_flags mission_hooks.c LIBS rs64_debug)
rs64_add_test(test_draw_survey gfx/mips.c DEFS F3DEX_GBI LIBS rs64_debug)
rs64_add_test(test_extra_triangles ${GFX} gfx/vi_place.c mission_hooks.c frame_rate.c settings.c profiles.c controls.c DEFS F3DEX_GBI LIBS rs64_debug rs64_os GL)
rs64_add_test(test_pacing_stats LIBS rs64_debug)
rs64_add_test(test_pacing_log LIBS rs64_debug PROPERTIES TIMEOUT 60)
rs64_add_run(check_bars_tool COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_check_bars.py)
rs64_add_test(test_app_pause app_pause.c)
rs64_add_test(test_app_start app_start.c gfx/addr.c rdram.c host_memory.c DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_hand_asm hand_asm.c)
rs64_add_test(test_data_templates data_templates.c)
rs64_add_test(test_png png.c LIBS rs64_debug)
rs64_add_test(test_run_log run_log.c rdram.c host_memory.c)
rs64_add_test(test_frame_stats perf.c frame_stats.c)
rs64_add_test(test_perf perf.c LIBS Threads::Threads)
rs64_add_test(test_device_stats device_stats.c LIBS Threads::Threads)
rs64_add_test(test_performance performance.c device_stats.c frame_stats.c perf.c settings.c profiles.c controls.c LIBS Threads::Threads)
rs64_add_test(test_perf_log perf_log.c device_stats.c perf.c settings.c profiles.c controls.c LIBS Threads::Threads)
rs64_add_test(test_perf_scene perf_scene.c)
rs64_add_test(test_fast_cores fast_cores.c LIBS Threads::Threads)

rs64_add_test(test_asset_convert assets/convert.c)
rs64_add_test(test_asset_images assets/images.c)
rs64_add_test(test_asset_hmt assets/hmt.c assets/convert.c hand_asm.c)
rs64_add_test(test_asset_hob assets/hob.c)
rs64_add_test(test_asset_hmp assets/hmp.c assets/convert.c)
rs64_add_test(test_asset_dat assets/dat.c)
rs64_add_test(test_asset_cuts assets/cuts.c)
rs64_add_test(test_asset_anim assets/anim.c assets/convert.c)
rs64_add_test(test_byte_order)
rs64_add_test(test_asset_convert_into assets/convert.c)
rs64_add_test(test_asset_snd assets/snd.c)
rs64_add_test(test_asset_demo assets/demo.c)
rs64_add_test(test_asset_weapon_info assets/weapon_info.c)
rs64_add_test(test_asset_medal_info assets/medal_info.c)

rs64_add_test(test_vi_place gfx/vi_place.c)
rs64_add_test(test_water water.c)
rs64_add_test(test_dome gfx/dome.c)
rs64_add_test(test_sun sun.c level_light.c)
rs64_add_test(test_level_light level_light.c)
rs64_add_test(test_lamps lamps.c)
rs64_add_test(test_land land.c land_look.c)
rs64_add_test(test_gfx_ground gfx/ground.c)
rs64_add_test(test_land_grain land_grain.c)
rs64_add_test(test_land_look land_look.c DEFS LAND_SETTINGS="${RS64_ROOT}/tools/port/terrain_tuner/settings" LIBS rs64_debug)
rs64_add_test(test_image_bounds gfx/addr.c rdram.c host_memory.c DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_walk ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_geometry ${GFX} DEFS F3DEX_GBI LIBS rs64_os SANITIZE float-cast-overflow)
rs64_add_test(test_gfx_texture ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_texture_cache ${GFX} gfx/vi_place.c DEFS F3DEX_GBI LIBS rs64_os GL)
rs64_add_test(test_gfx_tmem_load ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_rect ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_fast ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_f5 ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_water ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_glow ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_sun ${GFX} sun.c DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_static_model gfx/static_model.c)
rs64_add_test(test_rubble gfx/rubble.c gfx/static_model.c)
rs64_add_test(test_bunker gfx/bunker.c)
rs64_add_test(test_trench trench.c land.c land_look.c gfx/static_model.c)
rs64_add_test(test_new_buildings new_buildings.c trench.c land.c land_look.c new_ships.c model_book.c buildings_switch.c gfx/static_model.c gfx/dome.c gfx/rubble.c gfx/bunker.c LIBS rs64_buildings rs64_ships)
rs64_add_test(test_new_ships new_buildings.c trench.c land.c land_look.c new_ships.c model_book.c buildings_switch.c gfx/static_model.c gfx/dome.c gfx/rubble.c gfx/bunker.c LIBS rs64_buildings rs64_ships rs64_people)
rs64_add_test(test_new_people new_people.c model_book.c buildings_switch.c gfx/static_model.c gfx/dome.c LIBS rs64_people)
rs64_add_test(test_static_models_switch gfx/static_model.c LIBS rs64_debug)
rs64_add_test(test_gfx_model ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_hd_pack ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_backdrop ${GFX} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(test_gfx_mips gfx/mips.c DEFS F3DEX_GBI)
rs64_add_test(test_hd_find gfx/hd_find.c)
rs64_add_test(test_gles_draw ${GLES_NEEDS} DEFS F3DEX_GBI LIBS rs64_debug GL)
rs64_add_test(test_gles_sharp ${GLES_NEEDS} DEFS F3DEX_GBI LIBS rs64_debug GL)
rs64_add_test(test_gles_msaa ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_supersample ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_grade ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_water ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_dome ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_glow ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_sun ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_sky ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_sky_look ${GLES_NEEDS} png.c DEFS F3DEX_GBI SKY_SETTINGS="${RS64_ROOT}/tools/port/sky_tuner/settings" LIBS rs64_debug GL)
rs64_add_test(test_gles_land ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_trench ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_model ${GFX} gfx/vi_place.c lit_faces.c model_lights.c DEFS F3DEX_GBI LIBS rs64_os GL)
rs64_add_test(test_gles_targets ${GLES_NEEDS} DEFS F3DEX_GBI GL)
rs64_add_test(test_gles_scale gles/scale.c)

rs64_add_test(test_present ${PRESENT} ${GFX} gfx/vi_place.c DEFS F3DEX_GBI LIBS rs64_debug rs64_os GL)
rs64_add_test(test_present_bottom ${PRESENT} ${GFX} gfx/vi_place.c DEFS F3DEX_GBI LIBS rs64_debug rs64_os GL)
rs64_add_test(test_present_lifecycle perf.c fast_cores.c land.c land_look.c gfx/ground.c ${PRESENT} DEFS F3DEX_GBI)
if(SDL2_FOUND)
    rs64_add_test(test_present_window ${PRESENT} text_entry.c window_text.c drawer.c ui_font.c look_toggle.c quads.c panel.c panel_rows.c bottom/page.c ${GFX} gfx/vi_place.c
        DEFS F3DEX_GBI RS64_HAVE_SDL2 LIBS rs64_ui_font rs64_gles rs64_os SDL2::SDL2)
    rs64_add_test(test_text_entry text_entry.c DEFS RS64_HAVE_SDL2 LIBS SDL2::SDL2)
    rs64_add_test(test_audio_sink_sdl audio/sink.c audio/wav.c DEFS RS64_HAVE_SDL2 LIBS SDL2::SDL2
        PROPERTIES SKIP_RETURN_CODE 77)
endif()
rs64_add_test(test_bottom_surface perf.c fast_cores.c land.c land_look.c gfx/ground.c ${PRESENT} bottom/snapshot.c ${CMAKE_CURRENT_LIST_DIR}/bottom_page_stubs.c DEFS F3DEX_GBI)
rs64_add_test(test_bottom_placement bottom/placement.c settings.c profiles.c controls.c)
rs64_add_test(test_bottom_page bottom/page.c settings.c profiles.c controls.c)
rs64_add_test(test_bottom_page_hints bottom/page_hints.c bottom/page.c quads.c gfx/frame.c settings.c profiles.c controls.c)
rs64_add_run(bottom_window_flags COMMAND ${CMAKE_COMMAND} -DROOT=${RS64_ROOT} -P ${CMAKE_CURRENT_LIST_DIR}/bottom_window_flags.cmake)
rs64_add_test(test_bottom_layout bottom/layout.c)
rs64_add_test(test_bottom_build bottom/build.c bottom/placement.c bottom/draw.c quads.c bottom/layout.c gfx/frame.c settings.c profiles.c controls.c)
rs64_add_test(test_bottom_medal_page bottom/medal_page.c quads.c gfx/frame.c)
rs64_add_test(test_performance_page bottom/performance_page.c device_stats.c quads.c gfx/frame.c LIBS Threads::Threads)
rs64_add_test(test_bottom_medal_live bottom/medal_live.c bottom/medals.c assets/medal_info.c)
rs64_add_test(test_bottom_logo bottom/logo.c quads.c gfx/frame.c)
rs64_add_test(test_bottom_logo_gl bottom/logo.c quads.c gfx/frame.c ${GLES_NEEDS} DEFS F3DEX_GBI GL)

rs64_add_test(test_viewport viewport.c settings.c profiles.c controls.c)
rs64_add_test(test_widescreen viewport.c settings.c profiles.c controls.c widescreen.c LIBS Threads::Threads SANITIZE thread)
rs64_add_test(test_settings settings.c profiles.c controls.c)
rs64_add_test(test_profiles settings.c profiles.c controls.c)
rs64_add_test(test_controls controls.c)
rs64_add_test(test_look_toggle look_toggle.c settings.c profiles.c controls.c)
rs64_add_test(test_panel_look controls.c panel.c panel_rows.c bottom/page.c font.c settings.c profiles.c ${STUBS} LIBS Threads::Threads)
rs64_add_test(test_controls_actions controls_actions.c DEFS RS64_CONTROLS_ACTIONS_PURE)
rs64_add_test(test_frame_rate frame_rate.c settings.c profiles.c controls.c)
rs64_add_test(test_draw_distance draw_distance.c settings.c profiles.c controls.c)
rs64_add_test(test_overlay_layout ${OVERLAY})
rs64_add_test(test_window_text ${TEXT} DEFS F3DEX_GBI LIBS rs64_ui_font Threads::Threads)
rs64_add_test(test_ui_font ui_font.c quads.c gfx/frame.c LIBS rs64_ui_font)
rs64_add_test(test_panel controls.c panel.c panel_rows.c bottom/page.c font.c settings.c profiles.c LIBS Threads::Threads)
rs64_add_test(test_overlay_gl ${GLES_NEEDS} ${TEXT} png.c DEFS F3DEX_GBI LIBS rs64_ui_font Threads::Threads GL)
rs64_add_test(test_gles_rebuild ${GLES_NEEDS} ${TEXT} DEFS F3DEX_GBI LIBS rs64_ui_font Threads::Threads GL)

rs64_add_test(test_input_ports ${INPUT} LIBS rs64_os DEPENDS ${INPUT_DEPENDS})
rs64_add_test(test_input_map ${INPUT} LIBS rs64_os DEPENDS ${INPUT_DEPENDS})
if(NOT ANDROID)
    rs64_add_test(test_input_script ${INPUT} DEPENDS ${INPUT_DEPENDS})
    rs64_add_test(test_pad_save ${INPUT} debug/pad_save.c DEPENDS ${INPUT_DEPENDS})
endif()

rs64_add_test(test_audio_wav audio/wav.c)
rs64_add_test(test_audio_sink audio/sink.c audio/wav.c LIBS rs64_os)
rs64_add_test(test_audio_capture audio/swap.c LIBS rs64_debug)
rs64_add_test(test_mission_event debug/mission_event.c)
rs64_add_test(test_model_map debug/model_map.c)
rs64_add_test(test_film_spec debug/film_spec.c)
rs64_add_test(test_film_camera debug/film_camera.c)
if(NOT ANDROID)
    rs64_add_test(test_mission_state debug/state_print.c)
    target_link_options(test_mission_state PRIVATE -no-pie)
endif()
rs64_add_test(test_audio_resample audio/resample.c)
rs64_add_test(test_audio_swap audio/swap.c)
rs64_add_test(test_musyx_cpu_mix audio/musyx_cpu_mix.c)
set(MIXER audio/mixer.c audio/swap.c audio/resample.c gfx/addr.c rdram.c host_memory.c)
rs64_add_test(test_audio_mixer ${MIXER} DEFS F3DEX_GBI LIBS rs64_os)
rs64_add_test(audio_mixer_replay ${MIXER} DEFS F3DEX_GBI LIBS rs64_os NO_TEST)
rs64_add_run(audio_replay LABEL slow
    COMMAND ${CMAKE_COMMAND} -DPYTHON=${Python3_EXECUTABLE} -DSCRIPT=${RS64_ROOT}/port/tests/audio_replay.py
        -DREPLAY=${RS64_ROOT}/build/rsp_replay/replay -DDRIVER=$<TARGET_FILE:audio_mixer_replay>
        -DCAPTURES=${RS64_ROOT}/build/rsp_replay/capture -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/audio_replay.cmake
    PROPERTIES SKIP_RETURN_CODE 77 SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600 RESOURCE_LOCK rsp_replay)

rs64_add_difftest(difftest_vec3_cross hand_asm.c
    FUNCS vec3Cross sqrtf_recomp)
rs64_add_difftest(difftest_pitch audio/pitch.c
    FUNCS musyxComputeNotePlaybackRate divideByMixerBaseFrequency scaleFixedPointByRatioA scaleFixedPointByRatioB
        scaleByPitchTableA scaleByPitchTableB computeNoteRatePairFromTableA computeNoteRatePairFromTableB
        computeVoiceVolumePanCoefficients)
rs64_add_difftest(difftest_musyx_voice audio/musyx_voice.c audio/pitch.c
    FUNCS musyxInitVoiceFromSample musyxStartVoiceRelease musyxStoreVoiceAdsrParams musyxTriggerVoiceAttack
        musyxStopVoice noopHandler_80092388 musyxSetVoicePitchBend setVoiceModulationParams hwBreak beginVoiceFadeRelease
        deactivateVoice hwIsActive hwGlobalActivity hwGetPos copyFourHalfwordsWriteback computeVoiceVolumePanCoefficients
    STUBS osWritebackDCache)
rs64_add_difftest(difftest_musyx_frame audio/musyx_frame.c LABEL slow
    FUNCS advanceVolumeFadeEnvelope acquireSampleStreamBlock moveSampleBlockToFront recycleSampleStreamBlock
        fillSampleStreamRange musyxRenderVoiceSamples musyxKeyOnVoice musyxMixActiveVoices musyxBuildVoiceCommandList
        truncDouble ceilDouble)
rs64_add_difftest(difftest_musyx_cpu_mix audio/musyx_cpu_mix.c
    FUNCS decodeAdpcmSampleBlock expandBytesToPcm16ViaTable)
rs64_add_difftest(difftest_gsm audio/gsm.c LABEL slow
    FUNCS decodeGsmRpe filterGsmLongTermSynthesis
    STUBS gsmSmallXmaxcExpMantTable gsmQlbTable)
rs64_add_difftest(difftest_spline spline.c
    FUNCS evalCubicSplineAtTime)
rs64_add_difftest(difftest_lit_faces lit_faces.c
    FUNCS transformAndEmitFaceVertices fetchVertexPositionPrimary fetchIndexedVertexPosition normalizeVec3InPlace)
rs64_add_difftest(difftest_libm n64_libm.c
    FUNCS __sinf __cosf)
rs64_add_difftest(difftest_float_to_int hand_asm.c
    FUNCS floatToInt)
rs64_add_difftest(difftest_udivdi3 hand_asm.c
    FUNCS __udivdi3)
rs64_add_difftest(difftest_decrypt_ns_hmt hand_asm.c
    FUNCS decrypt_ns_hmt)
if(RS64_DIFFTEST_OK)
    add_executable(test_recomp_fr test_recomp_fr.c recomp_runtime.c)
    target_compile_options(test_recomp_fr PRIVATE ${RS64_HOST_FLAGS} -std=gnu11)
    target_compile_definitions(test_recomp_fr PRIVATE RS64_TYLER_ROM="${RS64_TYLER_ROM}")
    target_include_directories(test_recomp_fr PRIVATE ${RS64_ROOT}/port/tests ${RS64_N64RECOMP_INCLUDE})
    rs64_add_run(test_recomp_fr COMMAND test_recomp_fr)
else()
    rs64_add_run(test_recomp_fr
        COMMAND ${Python3_EXECUTABLE} -c "import sys; print('SKIP: needs N64Recomp'); sys.exit(77)"
        PROPERTIES SKIP_RETURN_CODE 77)
endif()

rs64_add_run(decomp_renames
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/decomp_renames.py ${RS64_ROOT})
rs64_add_run(decomp_renames_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_decomp_renames.py)
if(NOT ANDROID)
    rs64_speed_up_game_tests(8 DRAW_EVERY 10)
endif()

cmake_minimum_required(VERSION 3.20)
project(rs64_native C)

set(RS64_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
if(ANDROID)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()

option(RS64_OPTIMIZE "Compile the game with -O2 and the port with -O3; OFF compiles both with -O0" ON)
option(RS64_PACING_LOG "Android: build a librs64.so that logs when each frame reaches the screen; never ship it" OFF)
if(RS64_OPTIMIZE)
    set(RS64_OPT_FLAGS -O2)
else()
    set(RS64_OPT_FLAGS -O0)
endif()

set(RS64_NATIVE_FLAGS
    -std=gnu89
    -g
    ${RS64_OPT_FLAGS}
    -ffp-contract=off
    -fno-delete-null-pointer-checks
    -fasynchronous-unwind-tables
    -DTARGET_NATIVE
    -D_LANGUAGE_C
    -DAVOID_UB
    -ffreestanding
    -fno-builtin
    -fno-strict-aliasing
    -fwrapv
    -fcommon
    -Wno-int-conversion
    -Wno-incompatible-pointer-types
    -Wno-incompatible-function-pointer-types
    -Wno-implicit-function-declaration
    -Wno-pointer-to-int-cast
    -Wno-int-to-pointer-cast
)

if(WIN32)
    list(APPEND RS64_NATIVE_FLAGS -mno-ms-bitfields -femulated-tls -D__USE_MINGW_ANSI_STDIO=1 -D_FILE_OFFSET_BITS=64)
    set(RS64_HOST_MEMORY ${RS64_ROOT}/port/src/windows/host_memory.c)
else()
    set(RS64_HOST_MEMORY ${RS64_ROOT}/port/src/host_memory.c)
endif()

set(RS64_HOST_FLAGS ${RS64_NATIVE_FLAGS})
if(WIN32)
    list(APPEND RS64_HOST_FLAGS -include ${RS64_ROOT}/port/src/windows/rs64_windows.h)
endif()
list(REMOVE_ITEM RS64_HOST_FLAGS -ffreestanding -fno-builtin)
if(RS64_OPTIMIZE)
    list(TRANSFORM RS64_HOST_FLAGS REPLACE "^-O2$" "-O3")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

file(GLOB_RECURSE RS64_GAME_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/src/*.c)
if(WIN32)
    set(RS64_OVERLAY_FLAGS -fms-extensions)
endif()
foreach(overlay IN ITEMS mission menu cinematic)
    set(overlay_sources ${RS64_GAME_SOURCES})
    list(FILTER overlay_sources INCLUDE REGEX "/src/${overlay}_overlay/")
    set_property(SOURCE ${overlay_sources} APPEND PROPERTY COMPILE_OPTIONS
        -include ${RS64_ROOT}/port/src/overlay_sections/${overlay}.h -fno-common ${RS64_OVERLAY_FLAGS})
    set_property(SOURCE ${overlay_sources} APPEND PROPERTY OBJECT_DEPENDS
        ${RS64_ROOT}/port/src/overlay_sections/${overlay}.h)
endforeach()

set(RS64_GBI_DIR ${CMAKE_BINARY_DIR}/port_include)
file(READ ${RS64_ROOT}/ultralib/include/PR/gbi.h RS64_GBI)
string(REPLACE "typedef long\tMtx_t[4][4];" "typedef int\tMtx_t[4][4];" RS64_GBI_NATIVE "${RS64_GBI}")
if(RS64_GBI_NATIVE STREQUAL RS64_GBI)
    message(FATAL_ERROR "ultralib PR/gbi.h no longer declares Mtx_t as long[4][4]")
endif()
set(RS64_GBI_BEFORE "${RS64_GBI_NATIVE}")
string(REPLACE "\t\tunsigned long\tcolor;" "\t\tunsigned int\tcolor;" RS64_GBI_NATIVE "${RS64_GBI_NATIVE}")
if(RS64_GBI_NATIVE STREQUAL RS64_GBI_BEFORE)
    message(FATAL_ERROR "ultralib PR/gbi.h no longer declares Gsetcolor.color as unsigned long")
endif()
set(RS64_GBI_BEFORE "${RS64_GBI_NATIVE}")
string(REGEX REPLACE "    unsigned long (w[0-3]);" "    unsigned int \\1;" RS64_GBI_NATIVE "${RS64_GBI_NATIVE}")
if(RS64_GBI_NATIVE STREQUAL RS64_GBI_BEFORE)
    message(FATAL_ERROR "ultralib PR/gbi.h no longer declares TexRect words as unsigned long")
endif()
file(CONFIGURE OUTPUT ${RS64_GBI_DIR}/PR/gbi.h CONTENT "${RS64_GBI_NATIVE}" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${RS64_ROOT}/ultralib/include/PR/gbi.h)

set(RS64_NATIVE_INCLUDES
    ${RS64_ROOT}/port/include
    ${RS64_GBI_DIR}
    ${RS64_ROOT}/include
    ${RS64_ROOT}/ultralib/include
)

if(WIN32)
    include(cmake/windows_gl.cmake)
    list(PREPEND RS64_NATIVE_INCLUDES ${RS64_ROOT}/port/src/windows/include ${RS64_GL_HEADERS_DIR})
endif()

set(RS64_BUILDINGS_FILE ${RS64_ROOT}/port/data/new_buildings.bin)
add_library(rs64_buildings OBJECT ${RS64_ROOT}/port/src/new_buildings_data.c)
target_compile_options(rs64_buildings PRIVATE ${RS64_HOST_FLAGS})
target_compile_definitions(rs64_buildings PRIVATE RS64_BUILDINGS_FILE="${RS64_BUILDINGS_FILE}")
set_source_files_properties(${RS64_ROOT}/port/src/new_buildings_data.c PROPERTIES OBJECT_DEPENDS ${RS64_BUILDINGS_FILE})

set(RS64_SHIPS_FILE ${RS64_ROOT}/port/data/new_ships.bin)
add_library(rs64_ships OBJECT ${RS64_ROOT}/port/src/new_ships_data.c)
target_compile_options(rs64_ships PRIVATE ${RS64_HOST_FLAGS})
target_compile_definitions(rs64_ships PRIVATE RS64_SHIPS_FILE="${RS64_SHIPS_FILE}")
set_source_files_properties(${RS64_ROOT}/port/src/new_ships_data.c PROPERTIES OBJECT_DEPENDS ${RS64_SHIPS_FILE})

set(RS64_PEOPLE_FILE ${RS64_ROOT}/port/data/new_people.bin)
add_library(rs64_people OBJECT ${RS64_ROOT}/port/src/new_people_data.c)
target_compile_options(rs64_people PRIVATE ${RS64_HOST_FLAGS})
target_compile_definitions(rs64_people PRIVATE RS64_PEOPLE_FILE="${RS64_PEOPLE_FILE}")
set_source_files_properties(${RS64_ROOT}/port/src/new_people_data.c PROPERTIES OBJECT_DEPENDS ${RS64_PEOPLE_FILE})

set(RS64_UI_FONT_FILE ${RS64_ROOT}/port/data/ui_font.bin)
add_library(rs64_ui_font OBJECT ${RS64_ROOT}/port/src/ui_font_data.c)
target_compile_options(rs64_ui_font PRIVATE ${RS64_HOST_FLAGS})
target_compile_definitions(rs64_ui_font PRIVATE RS64_UI_FONT_FILE="${RS64_UI_FONT_FILE}")
set_source_files_properties(${RS64_ROOT}/port/src/ui_font_data.c PROPERTIES OBJECT_DEPENDS ${RS64_UI_FONT_FILE})

find_package(Threads REQUIRED)
file(GLOB RS64_OS_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/port/src/os/*.c)
if(WIN32)
    list(APPEND RS64_OS_SOURCES ${RS64_ROOT}/port/src/windows/posix.c)
endif()
add_library(rs64_os OBJECT ${RS64_OS_SOURCES} ${RS64_ROOT}/port/src/perf.c ${RS64_ROOT}/port/src/fast_cores.c ${RS64_ROOT}/port/src/input/rumble.c ${RS64_ROOT}/ultralib/src/io/vitbl.c)
target_compile_options(rs64_os PRIVATE ${RS64_HOST_FLAGS} -Wall -Wno-unused-parameter)
target_include_directories(rs64_os PRIVATE ${RS64_NATIVE_INCLUDES})
set_source_files_properties(${RS64_ROOT}/ultralib/src/io/vitbl.c PROPERTIES COMPILE_DEFINITIONS BUILD_VERSION=VERSION_I COMPILE_OPTIONS -Wno-incompatible-library-redeclaration)
target_link_libraries(rs64_os PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

file(GLOB RS64_GFX_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/port/src/gfx/*.c)
add_library(rs64_gfx OBJECT ${RS64_GFX_SOURCES})
target_compile_options(rs64_gfx PRIVATE ${RS64_HOST_FLAGS} -Wall -Wno-unused-parameter)
target_include_directories(rs64_gfx PRIVATE ${RS64_NATIVE_INCLUDES})
target_compile_definitions(rs64_gfx PRIVATE F3DEX_GBI)

file(GLOB RS64_AUDIO_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/port/src/audio/*.c)
list(REMOVE_ITEM RS64_AUDIO_SOURCES ${RS64_ROOT}/port/src/audio/sink.c)
add_library(rs64_audio OBJECT ${RS64_AUDIO_SOURCES})
target_compile_options(rs64_audio PRIVATE ${RS64_HOST_FLAGS} -Wall -Wno-unused-parameter)
target_include_directories(rs64_audio PRIVATE ${RS64_NATIVE_INCLUDES})

file(GLOB RS64_DEBUG_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/port/src/debug/*.c)
if(WIN32)
    list(REMOVE_ITEM RS64_DEBUG_SOURCES ${RS64_ROOT}/port/src/debug/pacing_run.c ${RS64_ROOT}/port/src/debug/model_view.c)
endif()
add_library(rs64_debug STATIC ${RS64_DEBUG_SOURCES})
target_compile_options(rs64_debug PRIVATE ${RS64_HOST_FLAGS} -Wall -Wno-unused-parameter)
target_include_directories(rs64_debug PRIVATE ${RS64_NATIVE_INCLUDES})

if(WIN32)
    include(cmake/windows_sdl2.cmake)
elseif(NOT ANDROID)
    find_package(SDL2 CONFIG)
endif()

if(ANDROID)
    set(RS64_GLES_LIBS EGL GLESv3)
elseif(NOT WIN32)
    set(RS64_GLES_LIBS EGL GLESv2)
endif()
file(GLOB RS64_GLES_SOURCES CONFIGURE_DEPENDS ${RS64_ROOT}/port/src/gles/*.c)
list(APPEND RS64_GLES_SOURCES ${RS64_ROOT}/port/src/land.c ${RS64_ROOT}/port/src/land_look.c ${RS64_ROOT}/port/src/land_grain.c ${RS64_ROOT}/port/src/trench.c)
add_library(rs64_gles OBJECT ${RS64_GLES_SOURCES})
target_compile_options(rs64_gles PRIVATE ${RS64_HOST_FLAGS} -Wall -Wno-unused-parameter)
target_include_directories(rs64_gles PRIVATE ${RS64_NATIVE_INCLUDES})
target_compile_definitions(rs64_gles PRIVATE F3DEX_GBI)
target_link_libraries(rs64_gles PUBLIC ${RS64_GLES_LIBS})

if(NOT ANDROID AND NOT WIN32)
    find_package(SDL2 CONFIG)
endif()

enable_testing()
if(NOT ANDROID)
    set(RS64_MILESTONES ${CMAKE_BINARY_DIR}/generated/milestones.c)
    add_custom_target(rs64_milestones
        COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/gen_milestones.py ${RS64_ROOT} ${RS64_MILESTONES}
        BYPRODUCTS ${RS64_MILESTONES}
        COMMENT "Listing milestone names"
        VERBATIM)
endif()

if(NOT WIN32)
    add_subdirectory(tests)
endif()

add_library(rs64_game OBJECT ${RS64_GAME_SOURCES})
set(RS64_GAME_PRELUDE -include ${RS64_ROOT}/port/include/rs64_game_prelude.h)
target_compile_options(rs64_game PRIVATE ${RS64_NATIVE_FLAGS} ${RS64_GAME_PRELUDE})
target_include_directories(rs64_game PRIVATE ${RS64_NATIVE_INCLUDES})

file(GLOB RS64_LAYOUT_CHECKS CONFIGURE_DEPENDS ${RS64_ROOT}/port/layout_checks/*.c)
add_library(rs64_layout_checks OBJECT ${RS64_LAYOUT_CHECKS})
target_compile_options(rs64_layout_checks PRIVATE ${RS64_NATIVE_FLAGS} ${RS64_GAME_PRELUDE} -O0 -g0)
target_include_directories(rs64_layout_checks PRIVATE ${RS64_NATIVE_INCLUDES} ${RS64_ROOT}/src ${RS64_ROOT}/port/layout_checks)
add_dependencies(rs64_game rs64_layout_checks)

if(NOT ANDROID AND NOT WIN32)
    function(rs64_add_game_test name)
        add_library(${name}_objects OBJECT ${RS64_ROOT}/port/tests/${name}.c ${ARGN})
        target_compile_options(${name}_objects PRIVATE ${RS64_NATIVE_FLAGS} ${RS64_GAME_PRELUDE})
        target_include_directories(${name}_objects PRIVATE ${RS64_NATIVE_INCLUDES} ${RS64_ROOT}/src)
        set(stubs ${CMAKE_CURRENT_BINARY_DIR}/generated/${name}_stubs.c)
        add_custom_command(OUTPUT ${stubs}
            COMMAND ${CMAKE_COMMAND} -E env "RS64_CC=${CMAKE_C_COMPILER}" "RS64_NM=${CMAKE_NM}" "RS64_READELF=${CMAKE_READELF}"
                ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/gen_stubs.py --test ${stubs}
                ${CMAKE_CURRENT_BINARY_DIR}/rs64_game_objects.txt $<TARGET_OBJECTS:${name}_objects>
            DEPENDS $<TARGET_OBJECTS:${name}_objects> $<TARGET_OBJECTS:rs64_game>
                ${RS64_ROOT}/tools/port/gen_stubs.py ${RS64_ROOT}/port/src/data_symbols.tsv
            COMMENT "Generating stubs for ${name}"
            VERBATIM COMMAND_EXPAND_LISTS)
        add_executable(${name} $<TARGET_OBJECTS:${name}_objects> ${stubs})
        target_link_options(${name} PRIVATE -no-pie -Wl,--unresolved-symbols=ignore-all)
        target_link_libraries(${name} PRIVATE m)
        add_test(NAME ${name} COMMAND ${name})
        set_tests_properties(${name} PROPERTIES LABELS unit)
    endfunction()
    rs64_add_game_test(test_game_tlut ${RS64_ROOT}/src/main/texture_loader.c ${RS64_ROOT}/port/src/byteswap.c)
    rs64_add_game_test(test_game_jfif ${RS64_ROOT}/port/src/byteswap.c)
    rs64_add_game_test(test_game_musyx_views)
    rs64_add_game_test(test_game_screen_wipe)
    rs64_add_game_test(test_game_video ${RS64_ROOT}/ultralib/src/io/vitbl.c)
    rs64_add_game_test(test_game_pool ${RS64_ROOT}/port/src/object_reserve.c)
    set_tests_properties(test_game_pool PROPERTIES TIMEOUT 30 LABELS slow)
    rs64_add_game_test(test_game_draw_room ${RS64_ROOT}/port/src/draw_room.c ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c)
    rs64_add_game_test(test_game_screen_area ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/src/widescreen.c)
    rs64_add_game_test(test_game_actor ${RS64_ROOT}/port/tests/game_actor_at_at_view.c ${RS64_ROOT}/port/tests/game_actor_at_st_view.c
        ${RS64_ROOT}/port/tests/game_actor_shuttle_view.c ${RS64_ROOT}/port/tests/game_actor_wd_view.c
        ${RS64_ROOT}/port/tests/game_actor_pg_view.c
        ${RS64_ROOT}/port/tests/game_actor_debris_view.c ${RS64_ROOT}/port/tests/game_actor_radar_dish_view.c
        ${RS64_ROOT}/port/tests/game_actor_toward_view.c)
    rs64_add_game_test(test_game_save_slots)
    rs64_add_game_test(test_game_format_text ${RS64_ROOT}/port/src/widescreen.c)
    rs64_add_game_test(test_game_hud_pictures)
    rs64_add_game_test(test_game_cutscene_fade ${RS64_ROOT}/port/src/widescreen.c)
    rs64_add_game_test(test_game_cutscene_debris ${RS64_ROOT}/port/src/rdram.c ${RS64_HOST_MEMORY})
    set_target_properties(test_game_cutscene_debris test_game_cutscene_debris_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_options(test_game_cutscene_debris PRIVATE -pie)
    rs64_add_game_test(test_game_letter_wheel)
    rs64_add_game_test(test_game_mesh_release)
    rs64_add_game_test(test_game_speech_queue)
    rs64_add_game_test(test_game_objective_ticks)
    rs64_add_game_test(test_game_controller_labels)
    target_compile_options(test_game_controller_labels_objects PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(test_game_controller_labels PRIVATE -fsanitize=address)
    rs64_add_game_test(test_game_menu_models ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/port/src/hand_asm.c)
    target_compile_options(test_game_menu_models_objects PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(test_game_menu_models PRIVATE -fsanitize=address)
    rs64_add_game_test(test_game_menu_extras)
    set_target_properties(test_game_menu_extras test_game_menu_extras_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_options(test_game_menu_extras PRIVATE -pie)
    rs64_add_game_test(test_game_typewriter)
    rs64_add_game_test(test_game_bridge)
    rs64_add_game_test(test_game_boot_mission ${RS64_ROOT}/port/src/mission_hooks.c ${RS64_ROOT}/src/main/cheat_codes_crc.c)
    rs64_add_game_test(test_game_intro_crawl)
    rs64_add_game_test(test_game_hit_msg ${RS64_ROOT}/port/tests/game_hit_objective_view.c ${RS64_ROOT}/port/tests/game_hit_slot_action_view.c
        ${RS64_ROOT}/port/tests/game_hit_radius_view.c ${RS64_ROOT}/port/tests/game_hit_anchored_view.c
        ${RS64_ROOT}/port/tests/game_hit_probe_view.c ${RS64_ROOT}/port/tests/game_hit_shuttle_view.c
        ${RS64_ROOT}/port/tests/game_hit_devastator_view.c ${RS64_ROOT}/port/tests/game_hit_wingman_view.c
        ${RS64_ROOT}/port/tests/game_hit_query_view.c ${RS64_ROOT}/port/tests/game_hit_answer_view.c)
    rs64_add_game_test(test_game_hangar)
    rs64_add_game_test(test_game_child_npc)
    rs64_add_game_test(test_game_npc_blocks)
    rs64_add_game_test(test_game_glow ${RS64_ROOT}/src/main/random_numbers.c ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_texture_anim)
    rs64_add_game_test(test_game_extent ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_view_layouts ${RS64_ROOT}/src/mission_overlay/npc_actor_helpers.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_far_view ${RS64_ROOT}/port/tests/game_far_at_st_view.c ${RS64_ROOT}/port/tests/game_far_at_pt_view.c ${RS64_ROOT}/port/tests/game_far_at_at_view.c
        ${RS64_ROOT}/src/main/mesh_objects.c ${RS64_ROOT}/src/main/object_collision.c ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c
        ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/collider.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/src/far_props.c ${RS64_ROOT}/port/src/spline.c ${RS64_ROOT}/src/main/model_projection_helpers.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_far_props ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/far_props.c ${RS64_ROOT}/port/src/spline.c ${RS64_ROOT}/src/main/model_projection_helpers.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/hand_asm.c
        ${RS64_ROOT}/src/main/mesh_objects.c ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c ${RS64_ROOT}/src/main/npc_slots.c
        ${RS64_ROOT}/src/main/dat_file_loading.c ${RS64_ROOT}/src/main/dat_npc_setup.c ${RS64_ROOT}/src/main/craft_npc_spawning.c
        ${RS64_ROOT}/src/mission_overlay/npc_static_structure.c ${RS64_ROOT}/src/mission_overlay/npc_turret.c ${RS64_ROOT}/src/mission_overlay/npc_radar_dish.c ${RS64_ROOT}/src/mission_overlay/npc_power_up.c)
    rs64_add_game_test(test_game_lit_faces ${RS64_ROOT}/port/src/lit_faces.c)
    rs64_add_game_test(test_game_mesh_cover ${RS64_ROOT}/port/src/new_buildings.c ${RS64_ROOT}/port/src/trench.c ${RS64_ROOT}/port/src/land.c ${RS64_ROOT}/port/src/land_look.c ${RS64_ROOT}/port/src/new_ships.c ${RS64_ROOT}/port/src/new_people.c ${RS64_ROOT}/port/src/model_book.c ${RS64_ROOT}/port/src/buildings_switch.c ${RS64_ROOT}/port/src/gfx/dome.c ${RS64_ROOT}/port/src/gfx/rubble.c ${RS64_ROOT}/port/src/gfx/bunker.c ${RS64_ROOT}/port/src/mesh_cover.c ${RS64_ROOT}/port/src/model_lights.c ${RS64_ROOT}/port/src/lit_faces.c
        ${RS64_ROOT}/port/src/gfx/static_model.c ${RS64_ROOT}/port/src/debug/static_models.c)
    rs64_add_game_test(test_game_wide_words ${RS64_ROOT}/port/src/new_buildings.c ${RS64_ROOT}/port/src/trench.c ${RS64_ROOT}/port/src/land.c ${RS64_ROOT}/port/src/land_look.c ${RS64_ROOT}/port/src/new_ships.c ${RS64_ROOT}/port/src/new_people.c ${RS64_ROOT}/port/src/model_book.c ${RS64_ROOT}/port/src/buildings_switch.c ${RS64_ROOT}/port/src/gfx/dome.c ${RS64_ROOT}/port/src/gfx/rubble.c ${RS64_ROOT}/port/src/gfx/bunker.c ${RS64_ROOT}/port/src/gfx/static_model.c ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/src/widescreen.c)
    target_link_libraries(test_game_mesh_cover PRIVATE rs64_buildings rs64_ships rs64_people)
    target_link_libraries(test_game_wide_words PRIVATE rs64_buildings rs64_ships rs64_people)
    rs64_add_game_test(test_game_dat_route ${RS64_ROOT}/port/src/spline.c)
    rs64_add_game_test(test_game_demo ${RS64_ROOT}/port/src/assets/demo.c)
    rs64_add_game_test(test_game_save_readback ${RS64_ROOT}/port/src/byteswap.c ${RS64_ROOT}/src/zlib/adler32.c)
    set_tests_properties(test_game_save_readback PROPERTIES FIXTURES_REQUIRED menus_save SKIP_RETURN_CODE 77
        ENVIRONMENT RS64_SAVE=${CMAKE_CURRENT_BINARY_DIR}/menus_bridge_save/eeprom.bin)
    rs64_add_game_test(test_game_pause_save ${RS64_ROOT}/port/src/byteswap.c ${RS64_ROOT}/src/zlib/adler32.c)
    set_tests_properties(test_game_pause_save PROPERTIES FIXTURES_REQUIRED mission_roundtrip_save SKIP_RETURN_CODE 77
        ENVIRONMENT RS64_SAVE=${CMAKE_CURRENT_BINARY_DIR}/mission_roundtrip_save/eeprom.bin)
    rs64_add_game_test(test_game_results_save ${RS64_ROOT}/port/src/byteswap.c ${RS64_ROOT}/src/zlib/adler32.c)
    set_tests_properties(test_game_results_save PROPERTIES FIXTURES_REQUIRED mission_results_save SKIP_RETURN_CODE 77
        ENVIRONMENT RS64_SAVE=${CMAKE_CURRENT_BINARY_DIR}/mission_results_save/eeprom.bin)
    rs64_add_game_test(test_game_service_workers)
    rs64_add_game_test(test_game_tow_cable ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_overlay_switch ${RS64_ROOT}/src/main/overlay_loading.c
        ${RS64_ROOT}/src/menu_overlay/format_text_elements.c ${RS64_ROOT}/port/src/overlay_state.c)
    target_link_libraries(test_game_overlay_switch PRIVATE rs64_os)
    rs64_add_game_test(test_game_craft ${RS64_ROOT}/port/tests/game_craft_anim_view.c)
    target_compile_options(test_game_craft_objects PRIVATE -fsanitize=float-cast-overflow -fno-sanitize-recover=float-cast-overflow)
    target_link_options(test_game_craft PRIVATE -fsanitize=float-cast-overflow)
    rs64_add_game_test(test_game_scene ${RS64_ROOT}/src/main/level_config.c)
    rs64_add_game_test(test_game_sound ${RS64_ROOT}/src/main/speech_playback.c
        ${RS64_ROOT}/src/main/streamed_voices_3d_audio.c ${RS64_ROOT}/port/tests/game_music_view.c
        ${RS64_ROOT}/port/tests/game_song_cues_view.c)
    target_compile_options(test_game_sound_objects PRIVATE -fsanitize=float-cast-overflow -fno-sanitize-recover=float-cast-overflow)
    target_link_options(test_game_sound PRIVATE -fsanitize=float-cast-overflow)
    rs64_add_game_test(test_game_speech ${RS64_ROOT}/port/src/audio/gsm.c ${RS64_ROOT}/port/src/fn_handle.c
        ${RS64_ROOT}/port/src/byteswap.c)
    rs64_add_game_test(test_game_npc ${RS64_ROOT}/port/tests/game_debris_view.c ${RS64_ROOT}/port/tests/game_dat_setup_view.c)
    rs64_add_game_test(test_game_trail)
    rs64_add_game_test(test_game_wingman ${RS64_ROOT}/port/tests/game_at_pt_shot_view.c ${RS64_ROOT}/port/tests/game_probe_view.c ${RS64_ROOT}/port/tests/game_troop_view.c
        ${RS64_ROOT}/port/tests/game_phased_view.c
        ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c
        ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_hud ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/tests/game_radar_view.c ${RS64_ROOT}/port/tests/game_hud_targeting_view.c ${RS64_ROOT}/port/tests/game_dat_triggers_view.c
        ${RS64_ROOT}/port/tests/game_spline_view.c ${RS64_ROOT}/port/tests/game_cockpit_view.c
        ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/port/src/hand_asm.c)
    set(RS64_ZLIB_SOURCES ${RS64_GAME_SOURCES})
    list(FILTER RS64_ZLIB_SOURCES INCLUDE REGEX "/src/zlib/")
    set(RS64_BOTTOM_ART_TEST_SOURCES ${RS64_ROOT}/port/src/bottom/art.c ${RS64_ROOT}/port/src/gfx/texture.c ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/perf.c
        ${RS64_ROOT}/src/main/font_and_player_anim.c ${RS64_ZLIB_SOURCES}
        ${RS64_ROOT}/port/src/hand_asm.c ${RS64_ROOT}/port/src/os/rom.c ${RS64_ROOT}/port/src/os/sha1.c)
    rs64_add_game_test(test_game_hud_top ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/bottom/placement.c ${RS64_ROOT}/port/src/bottom/snapshot.c ${RS64_ROOT}/port/tests/bottom_page_stubs.c
        ${RS64_ROOT}/port/src/settings.c ${RS64_ROOT}/port/src/profiles.c ${RS64_ROOT}/port/src/controls.c
        ${RS64_BOTTOM_ART_TEST_SOURCES})
    target_link_libraries(test_game_hud_top PRIVATE Threads::Threads)
    rs64_add_game_test(test_bottom_snapshot ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/bottom/placement.c ${RS64_ROOT}/port/src/bottom/snapshot.c
        ${RS64_ROOT}/port/src/bottom/page.c ${RS64_ROOT}/port/src/settings.c ${RS64_ROOT}/port/src/profiles.c ${RS64_ROOT}/port/src/controls.c
        ${RS64_BOTTOM_ART_TEST_SOURCES})
    target_link_libraries(test_bottom_snapshot PRIVATE Threads::Threads)
    rs64_add_game_test(test_game_exit_fade ${RS64_ROOT}/src/mission_overlay/mission_flow.c ${RS64_ROOT}/port/src/widescreen.c
        ${RS64_ROOT}/port/src/settings.c ${RS64_ROOT}/port/src/profiles.c ${RS64_ROOT}/port/src/controls.c
        ${RS64_ROOT}/port/src/bottom/placement.c ${RS64_ROOT}/port/src/bottom/snapshot.c ${RS64_ROOT}/port/tests/bottom_page_stubs.c
        ${RS64_BOTTOM_ART_TEST_SOURCES})
    target_link_libraries(test_game_exit_fade PRIVATE Threads::Threads)
    rs64_add_game_test(test_bottom_art ${RS64_BOTTOM_ART_TEST_SOURCES})
    target_link_libraries(test_bottom_art PRIVATE Threads::Threads)
    target_compile_options(test_bottom_art_objects PRIVATE -fsanitize=thread)
    target_link_options(test_bottom_art PRIVATE -fsanitize=thread)
    add_test(NAME test_bottom_art_rom COMMAND test_bottom_art rom ${RS64_ROOT}/rogue_squadron.z64)
    set_tests_properties(test_bottom_art_rom PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS boot)
    set(RS64_LEVEL_SCRIPT_SOURCES ${RS64_GAME_SOURCES})
    list(FILTER RS64_LEVEL_SCRIPT_SOURCES INCLUDE REGEX "/src/mission_overlay/level_objective_handling/")
    rs64_add_game_test(test_bottom_medals ${RS64_ROOT}/port/src/bottom/medals.c ${RS64_ROOT}/port/src/assets/medal_info.c
        ${RS64_ROOT}/src/menu_overlay/medals_and_rank.c ${RS64_ROOT}/src/mission_overlay/objective_tracking.c
        ${RS64_LEVEL_SCRIPT_SOURCES} ${RS64_BOTTOM_ART_TEST_SOURCES})
    target_link_libraries(test_bottom_medals PRIVATE Threads::Threads)
    add_test(NAME test_bottom_medals_rom COMMAND test_bottom_medals rom ${RS64_ROOT}/rogue_squadron.z64)
    set_tests_properties(test_bottom_medals_rom PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS unit)
    rs64_add_game_test(test_game_water_craft)
    rs64_add_game_test(test_game_wake ${RS64_ROOT}/port/src/smoke_ramps.c ${RS64_ROOT}/port/src/rdram.c ${RS64_HOST_MEMORY})
    set_target_properties(test_game_wake test_game_wake_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_options(test_game_wake PRIVATE -pie)
    rs64_add_game_test(test_game_ground_transport)
    rs64_add_game_test(test_game_turret)
    rs64_add_game_test(test_game_tank_droid)
    rs64_add_game_test(test_game_shield)
    rs64_add_game_test(test_game_camera_los ${RS64_ROOT}/src/main/math_vec_trig.c)
    rs64_add_game_test(test_game_player_render ${RS64_ROOT}/port/tests/game_player_ywing_view.c ${RS64_ROOT}/port/tests/game_player_awing_view.c
        ${RS64_ROOT}/port/tests/game_player_vwing_view.c ${RS64_ROOT}/port/tests/game_player_naboo_starfighter_view.c
        ${RS64_ROOT}/port/tests/game_player_snow_speeder_view.c ${RS64_ROOT}/port/tests/game_player_falcon_view.c
        ${RS64_ROOT}/port/tests/game_player_tie_interceptor_view.c
        ${RS64_ROOT}/port/tests/game_player_xwing_view.c)
    target_compile_options(test_game_camera_los_objects PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(test_game_camera_los PRIVATE -fsanitize=address)
    target_compile_options(test_game_player_render_objects PRIVATE -fsanitize=address -fno-omit-frame-pointer)
    target_link_options(test_game_player_render PRIVATE -fsanitize=address)
    rs64_add_game_test(test_game_camera ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/src/screen_area.c ${RS64_ROOT}/port/tests/game_camera_sky_view.c ${RS64_ROOT}/port/tests/game_camera_cutscene_view.c
        ${RS64_ROOT}/port/tests/game_camera_subtitle_view.c ${RS64_ROOT}/port/tests/game_camera_mesh_view.c
        ${RS64_ROOT}/port/tests/game_camera_mission_view.c
        ${RS64_ROOT}/port/tests/game_env_map_view.c ${RS64_ROOT}/port/tests/game_camera_terrain_stubs.c
        ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/src/main/matrix_frame_math.c
        ${RS64_ROOT}/port/src/hand_asm.c)
    rs64_add_game_test(test_game_mission_cutscene ${RS64_ROOT}/port/src/widescreen.c)
    rs64_add_game_test(test_game_grid ${RS64_ROOT}/port/src/widescreen.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/tests/game_grid_mesh_view.c ${RS64_ROOT}/port/tests/game_grid_layer_view.c
        ${RS64_ROOT}/port/tests/game_grid_raster_view.c ${RS64_ROOT}/port/tests/game_grid_dl_view.c)
    rs64_add_game_test(test_game_levels ${RS64_ROOT}/port/tests/game_levels_heavy_view.c ${RS64_ROOT}/port/tests/game_levels_stubs.c
        ${RS64_ROOT}/port/tests/game_levels_effect_view.c ${RS64_ROOT}/port/tests/game_levels_train_view.c
        ${RS64_ROOT}/port/tests/game_levels_tow_view.c
        ${RS64_ROOT}/src/main/math_vec_trig.c ${RS64_ROOT}/port/src/hand_asm.c)
endif()

file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/rs64_game_objects.txt
    CONTENT "$<JOIN:$<TARGET_OBJECTS:rs64_game>,\n>\n")

add_library(rs64_port OBJECT ${RS64_ROOT}/port/src/main.c ${RS64_ROOT}/port/src/controls_actions.c ${RS64_ROOT}/port/src/app_start.c ${RS64_ROOT}/port/src/exit_at.c ${RS64_ROOT}/port/src/first_demo.c ${RS64_ROOT}/port/src/mission_hooks.c ${RS64_ROOT}/port/src/frame_rate.c ${RS64_ROOT}/port/src/draw_distance.c ${RS64_ROOT}/port/src/draw_room.c ${RS64_ROOT}/port/src/object_reserve.c ${RS64_ROOT}/port/src/far_props.c ${RS64_ROOT}/port/src/rom_symbols.c
    ${RS64_ROOT}/port/src/rdram.c ${RS64_HOST_MEMORY} ${RS64_ROOT}/port/src/byteswap.c ${RS64_ROOT}/port/src/smoke_ramps.c
    ${RS64_ROOT}/port/src/hand_asm.c ${RS64_ROOT}/port/src/n64_libm.c ${RS64_ROOT}/port/src/data_templates.c ${RS64_ROOT}/port/src/fn_handle.c ${RS64_ROOT}/port/src/collider.c
    ${RS64_ROOT}/port/src/assets/convert.c ${RS64_ROOT}/port/src/assets/images.c
    ${RS64_ROOT}/port/src/assets/hmt.c ${RS64_ROOT}/port/src/assets/hob.c ${RS64_ROOT}/port/src/assets/hmp.c ${RS64_ROOT}/port/src/assets/dat.c ${RS64_ROOT}/port/src/assets/cuts.c ${RS64_ROOT}/port/src/assets/anim.c ${RS64_ROOT}/port/src/assets/snd.c ${RS64_ROOT}/port/src/assets/demo.c ${RS64_ROOT}/port/src/assets/weapon_info.c ${RS64_ROOT}/port/src/assets/medal_info.c
    ${RS64_ROOT}/port/src/png.c ${RS64_ROOT}/port/src/overlay_state.c ${RS64_ROOT}/port/src/lifecycle.c ${RS64_ROOT}/port/src/app_pause.c ${RS64_ROOT}/port/src/run_log.c ${RS64_ROOT}/port/src/perf_scene.c ${RS64_ROOT}/port/src/screen_area.c
    ${RS64_ROOT}/port/src/bottom/snapshot.c ${RS64_ROOT}/port/src/bottom/art.c ${RS64_ROOT}/port/src/bottom/layout.c ${RS64_ROOT}/port/src/bottom/logo.c ${RS64_ROOT}/port/src/bottom/build.c
    ${RS64_ROOT}/port/src/bottom/medals.c ${RS64_ROOT}/port/src/bottom/medal_live.c ${RS64_ROOT}/port/src/bottom/medal_page.c ${RS64_ROOT}/port/src/bottom/performance_page.c ${RS64_ROOT}/port/src/bottom/page_hints.c ${RS64_ROOT}/port/src/bottom/draw.c)
if(NOT ANDROID)
    target_sources(rs64_port PRIVATE ${RS64_ROOT}/port/src/input/script.c ${RS64_MILESTONES})
    add_dependencies(rs64_port rs64_milestones)
endif()
target_compile_options(rs64_port PRIVATE ${RS64_HOST_FLAGS})
target_include_directories(rs64_port PRIVATE ${RS64_NATIVE_INCLUDES})
target_sources(rs64_port PRIVATE ${RS64_ROOT}/port/src/spline.c ${RS64_ROOT}/port/src/lit_faces.c ${RS64_ROOT}/port/src/mesh_cover.c ${RS64_ROOT}/port/src/model_lights.c
    ${RS64_ROOT}/port/src/new_buildings.c ${RS64_ROOT}/port/src/new_ships.c ${RS64_ROOT}/port/src/new_people.c ${RS64_ROOT}/port/src/model_book.c)

function(rs64_add_io name with_sdl)
    add_library(${name} OBJECT ${RS64_ROOT}/port/src/present.c ${RS64_ROOT}/port/src/water.c ${RS64_ROOT}/port/src/sun.c ${RS64_ROOT}/port/src/level_light.c ${RS64_ROOT}/port/src/lamps.c ${RS64_ROOT}/port/src/buildings_switch.c ${RS64_ROOT}/port/src/viewport.c ${RS64_ROOT}/port/src/widescreen.c
        ${RS64_ROOT}/port/src/text_entry.c ${RS64_ROOT}/port/src/input/input.c ${RS64_ROOT}/port/src/controls.c ${RS64_ROOT}/port/src/audio/sink.c
        ${RS64_ROOT}/port/src/overlay.c ${RS64_ROOT}/port/src/window_text.c ${RS64_ROOT}/port/src/look_toggle.c ${RS64_ROOT}/port/src/quads.c ${RS64_ROOT}/port/src/frame_stats.c ${RS64_ROOT}/port/src/perf_log.c ${RS64_ROOT}/port/src/device_stats.c ${RS64_ROOT}/port/src/performance.c ${RS64_ROOT}/port/src/settings.c ${RS64_ROOT}/port/src/profiles.c
        ${RS64_ROOT}/port/src/font.c ${RS64_ROOT}/port/src/panel.c ${RS64_ROOT}/port/src/panel_rows.c ${RS64_ROOT}/port/src/drawer.c ${RS64_ROOT}/port/src/ui_font.c ${RS64_ROOT}/port/src/bottom/placement.c ${RS64_ROOT}/port/src/bottom/page.c)
    target_compile_options(${name} PRIVATE ${RS64_HOST_FLAGS})
    target_include_directories(${name} PRIVATE ${RS64_NATIVE_INCLUDES})
    if(with_sdl)
        target_compile_definitions(${name} PRIVATE RS64_HAVE_SDL2)
        target_link_libraries(${name} PRIVATE SDL2::SDL2)
    endif()
endfunction()
if(SDL2_FOUND)
    rs64_add_io(rs64_io ON)
else()
    rs64_add_io(rs64_io OFF)
endif()

file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/rs64_port_objects.txt
    CONTENT "$<JOIN:$<TARGET_OBJECTS:rs64_port>;$<TARGET_OBJECTS:rs64_io>;$<TARGET_OBJECTS:rs64_os>;$<TARGET_OBJECTS:rs64_gfx>;$<TARGET_OBJECTS:rs64_gles>;$<TARGET_OBJECTS:rs64_audio>,\n>\n")

set(RS64_CC_COMMAND ${CMAKE_C_COMPILER})
if(CMAKE_C_COMPILER_TARGET)
    string(APPEND RS64_CC_COMMAND " --target=${CMAKE_C_COMPILER_TARGET}")
endif()
if(CMAKE_SYSROOT)
    string(APPEND RS64_CC_COMMAND " --sysroot=${CMAKE_SYSROOT}")
endif()

set(RS64_STUBS ${CMAKE_CURRENT_BINARY_DIR}/generated/stubs.c)
if(WIN32)
    add_custom_command(OUTPUT ${RS64_STUBS}
        COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/gen_stubs.py --data-only ${RS64_STUBS}
        DEPENDS ${RS64_ROOT}/tools/port/gen_stubs.py ${RS64_ROOT}/port/src/data_symbols.tsv
        COMMENT "Generating the data symbols"
        VERBATIM)
else()
add_custom_command(OUTPUT ${RS64_STUBS}
    COMMAND ${CMAKE_COMMAND} -E env "RS64_CC=${RS64_CC_COMMAND}" "RS64_NM=${CMAKE_NM}" "RS64_READELF=${CMAKE_READELF}"
        ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/gen_stubs.py ${CMAKE_CURRENT_BINARY_DIR} ${RS64_STUBS}
    DEPENDS $<TARGET_OBJECTS:rs64_game> $<TARGET_OBJECTS:rs64_port> $<TARGET_OBJECTS:rs64_io> $<TARGET_OBJECTS:rs64_os> $<TARGET_OBJECTS:rs64_gfx> $<TARGET_OBJECTS:rs64_audio>
        ${RS64_ROOT}/tools/port/gen_stubs.py ${RS64_ROOT}/port/src/data_symbols.tsv
    COMMENT "Generating stubs for missing functions"
    VERBATIM)
endif()

add_executable(rs64 $<TARGET_OBJECTS:rs64_game> $<TARGET_OBJECTS:rs64_buildings> $<TARGET_OBJECTS:rs64_ships> $<TARGET_OBJECTS:rs64_people> $<TARGET_OBJECTS:rs64_ui_font> $<TARGET_OBJECTS:rs64_port> $<TARGET_OBJECTS:rs64_io> $<TARGET_OBJECTS:rs64_gfx> $<TARGET_OBJECTS:rs64_gles> $<TARGET_OBJECTS:rs64_audio> ${RS64_STUBS} ${RS64_ROOT}/port/src/main_exe.c)
target_include_directories(rs64 PRIVATE ${RS64_ROOT}/port/src)
target_link_libraries(rs64 PRIVATE rs64_debug rs64_os ${RS64_GLES_LIBS} m)
if(SDL2_FOUND)
    target_link_libraries(rs64 PRIVATE SDL2::SDL2)
endif()
if(WIN32)
    include(tests/windows.cmake)
    return()
endif()
target_link_options(rs64 PRIVATE -Wl,--version-script=${RS64_ROOT}/port/rs64.map)
set_property(TARGET rs64 APPEND PROPERTY LINK_DEPENDS ${RS64_ROOT}/port/rs64.map)
if(ANDROID)
    set(RS64_SDL2_ANDROID_DIR ${RS64_ROOT}/build/sdl2/SDL2-2.30.12 CACHE PATH "SDL2 source tree that librs64.so is built against")
    if(EXISTS ${RS64_SDL2_ANDROID_DIR}/CMakeLists.txt)
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
        set(SDL_TEST OFF CACHE BOOL "" FORCE)
        add_subdirectory(${RS64_SDL2_ANDROID_DIR} sdl2 EXCLUDE_FROM_ALL)
        target_compile_options(SDL2 PRIVATE -O2)
        rs64_add_io(rs64_io_app ON)
        add_library(rs64_lib SHARED $<TARGET_OBJECTS:rs64_game> $<TARGET_OBJECTS:rs64_buildings> $<TARGET_OBJECTS:rs64_ships> $<TARGET_OBJECTS:rs64_people> $<TARGET_OBJECTS:rs64_ui_font> $<TARGET_OBJECTS:rs64_port> $<TARGET_OBJECTS:rs64_io_app> $<TARGET_OBJECTS:rs64_gfx>
            $<TARGET_OBJECTS:rs64_gles> $<TARGET_OBJECTS:rs64_audio> ${RS64_STUBS}
            ${RS64_ROOT}/port/src/android/sdl_main.c ${RS64_ROOT}/port/src/android/jni_bridge.c ${RS64_ROOT}/port/src/android/bottom_surface.c)
        set_target_properties(rs64_lib PROPERTIES OUTPUT_NAME rs64)
        set_source_files_properties(${RS64_ROOT}/port/src/android/sdl_main.c ${RS64_ROOT}/port/src/android/jni_bridge.c ${RS64_ROOT}/port/src/android/bottom_surface.c
            PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Werror;-Wno-unused-parameter")
        target_include_directories(rs64_lib PRIVATE ${RS64_ROOT}/port/src ${RS64_NATIVE_INCLUDES})
        target_link_libraries(rs64_lib PRIVATE rs64_os SDL2::SDL2 ${RS64_GLES_LIBS} android log m)
        target_link_options(rs64_lib PRIVATE -Wl,--no-undefined -Wl,-z,start-stop-visibility=hidden -Wl,--version-script=${RS64_ROOT}/port/librs64.map)
        set_property(TARGET rs64_lib APPEND PROPERTY LINK_DEPENDS ${RS64_ROOT}/port/librs64.map)
        add_test(NAME librs64_exports_only_entry_points
            COMMAND ${CMAKE_COMMAND} -DLIB=$<TARGET_FILE:rs64_lib> -DREADELF=${CMAKE_READELF}
            -P ${RS64_ROOT}/port/tests/check_lib_exports.cmake)
        set_tests_properties(librs64_exports_only_entry_points PROPERTIES LABELS unit)
        add_test(NAME android_flags
            COMMAND ${CMAKE_COMMAND} -DTOOL=$<TARGET_FILE:rs64> -DAPP=$<TARGET_FILE:rs64_lib> -P ${RS64_ROOT}/port/tests/check_android_flags.cmake)
        set_tests_properties(android_flags PROPERTIES LABELS unit)
        if(RS64_PACING_LOG)
            target_compile_definitions(rs64_lib PRIVATE RS64_PACING_LOG)
            target_link_libraries(rs64_lib PRIVATE rs64_debug)
        else()
            add_test(NAME librs64_no_debug_code
                COMMAND ${CMAKE_COMMAND} -DLIB=$<TARGET_FILE:rs64_lib> -DDEBUG_LIB=$<TARGET_FILE:rs64_debug> -DREADELF=${CMAKE_READELF}
                -P ${RS64_ROOT}/port/tests/check_no_debug_code.cmake)
            set_tests_properties(librs64_no_debug_code PROPERTIES LABELS unit)
        endif()
    else()
        message(STATUS "No SDL2 source at ${RS64_SDL2_ANDROID_DIR}, so librs64.so is not built; run tools/port/fetch_sdl2.sh")
    endif()
endif()
add_test(NAME shipped_objects_no_debug_code
    COMMAND ${CMAKE_COMMAND} -DLIST=${CMAKE_CURRENT_BINARY_DIR}/rs64_port_objects.txt -DDEBUG_LIB=$<TARGET_FILE:rs64_debug> -DREADELF=${CMAKE_READELF}
    -P ${RS64_ROOT}/port/tests/check_no_debug_code.cmake)
set_tests_properties(shipped_objects_no_debug_code PROPERTIES LABELS unit)
add_test(NAME rs64_exports_nothing
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DNM=${CMAKE_NM}
    -P ${RS64_ROOT}/port/tests/check_exports.cmake)

add_test(NAME native_object_count
    COMMAND ${CMAKE_COMMAND} -DRS64_ROOT=${RS64_ROOT} -DOBJECT_LIST=${CMAKE_CURRENT_BINARY_DIR}/rs64_game_objects.txt
    -P ${RS64_ROOT}/port/tests/check_object_count.cmake)
add_test(NAME game_prelude_only
    COMMAND ${CMAKE_COMMAND} -DRS64_ROOT=${RS64_ROOT} -P ${RS64_ROOT}/port/tests/check_game_prelude.cmake)
set_tests_properties(game_prelude_only PROPERTIES LABELS unit)

add_test(NAME undefined_symbols_current
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/undefined_symbols.py --check ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME undefined_symbols_no_hand_asm
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/undefined_symbols.py --require-empty hand_written_asm ${CMAKE_CURRENT_BINARY_DIR})
add_test(NAME undefined_symbols_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_undefined_symbols.py)
add_test(NAME gen_data_symbols_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_gen_data_symbols.py)
add_test(NAME compare_png_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_compare_png.py)
add_test(NAME gen_milestones_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_gen_milestones.py)
add_test(NAME gen_stubs_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_gen_stubs.py)
add_test(NAME sky_tuner_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/sky_tuner/test_shader_text.py)
add_test(NAME sky_tuner_page
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/sky_tuner/test_gather.py)
add_test(NAME model_viewer_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/model_viewer/test_model_viewer.py)
add_test(NAME model_viewer_in_game
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/model_viewer/test_in_game.py)
set_tests_properties(model_viewer_in_game PROPERTIES LABELS boot SKIP_RETURN_CODE 77 TIMEOUT 60)
foreach(part 1 2 3 4)
    add_test(NAME model_viewer_every_model_${part}
        COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/model_viewer/test_every_model.py ${part} 4)
    set_tests_properties(model_viewer_every_model_${part} PROPERTIES LABELS boot SKIP_RETURN_CODE 77 TIMEOUT 300)
endforeach()
add_test(NAME test_recomp_funcs
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_recomp_funcs.py)
add_test(NAME compare_wav_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_compare_wav.py)
add_test(NAME test_rsp_replay
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_rsp_replay.py)
set_tests_properties(test_rsp_replay PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
set_tests_properties(test_rsp_replay PROPERTIES RESOURCE_LOCK rsp_replay)
add_test(NAME rs64_rejects_bad_rom
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/port/tests/run_bad_rom.py $<TARGET_FILE:rs64>)
if(NOT ANDROID)
    add_test(NAME rom_store_java
        COMMAND ${CMAKE_COMMAND} -DROOT=${RS64_ROOT} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/java/rom_store -DCLASS=RomStoreTest
        "-DSOURCES=src/rs64/app/RomStore.java,test/RomStoreTest.java" -P ${RS64_ROOT}/port/tests/rom_store_java.cmake)
    add_test(NAME relaunch_rule_java
        COMMAND ${CMAKE_COMMAND} -DROOT=${RS64_ROOT} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/java/relaunch_rule -DCLASS=RelaunchRuleTest
        "-DSOURCES=src/rs64/app/RelaunchRule.java,test/RelaunchRuleTest.java" -P ${RS64_ROOT}/port/tests/rom_store_java.cmake)
    set_tests_properties(rom_store_java relaunch_rule_java PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no JDK" LABELS unit)
    add_test(NAME apk_contents
        COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_apk.py ${RS64_ROOT}/build/rs64_app/rs64.apk
        ${RS64_ROOT}/rogue_squadron.z64)
    set_tests_properties(apk_contents PROPERTIES SKIP_RETURN_CODE 77 LABELS unit)
endif()
add_test(NAME golden_title
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DPYTHON=${Python3_EXECUTABLE} -DGOLDEN=${RS64_ROOT}/tools/port/golden.py -DNAME=title_screen -DTIMEOUT=120
    -P ${RS64_ROOT}/port/tests/golden.cmake)
set_tests_properties(golden_title PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM;SKIP: no reference;SKIP: no EGL display")
add_test(NAME golden_demo
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DPYTHON=${Python3_EXECUTABLE} -DGOLDEN=${RS64_ROOT}/tools/port/golden.py -DNAME=demo -DTIMEOUT=900
    -P ${RS64_ROOT}/port/tests/golden.cmake)
set_tests_properties(golden_demo PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM;SKIP: no reference;SKIP: no EGL display" TIMEOUT 1200
    LABELS boot)
add_test(NAME build_flags
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_build_flags.py ${CMAKE_BINARY_DIR} $<IF:$<BOOL:${RS64_OPTIMIZE}>,ON,OFF>)
set_tests_properties(build_flags PROPERTIES SKIP_RETURN_CODE 77 LABELS unit)
add_test(NAME golden_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_golden.py)
add_test(NAME performance_table_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_performance_table.py)
add_test(NAME perf_report_tool
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/test_perf_report.py)
add_test(NAME boot_title
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/boot_title.cmake)
set_tests_properties(boot_title PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 180)
add_test(NAME settings_startup
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/settings_startup.cmake)
set_tests_properties(settings_startup PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 300 LABELS boot)
add_test(NAME title_rate
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/title_rate.cmake)
set_tests_properties(title_rate PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 200)
if(NOT ANDROID)
    add_test(NAME boot_pause
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/boot_pause.cmake)
    set_tests_properties(boot_pause PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 450 LABELS boot)
    add_test(NAME boot_run_log
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/boot_run_log.cmake)
    set_tests_properties(boot_run_log PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no (ROM|EGL)" TIMEOUT 180 LABELS boot)
    add_test(NAME mission_perf_log
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DPYTHON=${Python3_EXECUTABLE} -DTOOL=${RS64_ROOT}/tools/port/performance_table.py
        -P ${RS64_ROOT}/port/tests/mission_perf_log.cmake)
    set_tests_properties(mission_perf_log PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no (ROM|EGL)" TIMEOUT 460 LABELS boot)
endif()
add_test(NAME boot_audio
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DPYTHON=${Python3_EXECUTABLE} -DCOMPARE_WAV=${RS64_ROOT}/tools/port/compare_wav.py
    -P ${RS64_ROOT}/port/tests/boot_audio.cmake)
set_tests_properties(boot_audio PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 240)
add_test(NAME boot_audio_capture
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/boot_audio_capture.cmake)
set_tests_properties(boot_audio_capture PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 180 LABELS boot)
add_test(NAME boot_demo_repeat
    COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/boot_demo_repeat -DFRAMES=300 -DREPEAT=1 -DDEMO=0
    -P ${RS64_ROOT}/port/tests/boot_demo.cmake)
set_tests_properties(boot_demo_repeat PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 900 LABELS boot)
function(rs64_add_menus_test name script milestone)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=${name} -DSCRIPT=${RS64_ROOT}/port/tests/scripts/${script}
        -DMILESTONE=${milestone} -P ${RS64_ROOT}/port/tests/menus.cmake)
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 360 LABELS menus)
endfunction()
if(NOT ANDROID)
    rs64_add_menus_test(menus_bridge to_bridge.txt bridge)
    set_tests_properties(menus_bridge PROPERTIES FIXTURES_SETUP menus_save)
    rs64_add_menus_test(menus_back back_to_menu.txt bridge_craft)
    rs64_add_menus_test(menus_passcode_letter passcode_letter.txt title_screen+30)
    rs64_add_menus_test(menus_enhancements options_enhancements.txt enhancements)
    rs64_add_menus_test(menus_controller_settings controller_settings.txt controller_settings+16)
    rs64_add_menus_test(menus_options_pages options_pages.txt sound_settings+10)
endif()
function(rs64_add_mission_test name script milestone)
    cmake_parse_arguments(ARG "" "TIMEOUT" "ARGS;EXPECT" ${ARGN})
    if(NOT ARG_TIMEOUT)
        set(ARG_TIMEOUT 900)
    endif()
    string(REPLACE ";" "@@" args "${ARG_ARGS}")
    string(REPLACE ";" "@@" expect "${ARG_EXPECT}")
    set(script_path "")
    if(NOT "${script}" STREQUAL "")
        set(script_path ${RS64_ROOT}/port/tests/scripts/${script})
    endif()
    math(EXPR ctest_timeout "${ARG_TIMEOUT} + 60")
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=${name} "-DSCRIPT=${script_path}"
        -DMILESTONE=${milestone} -DTIMEOUT=${ARG_TIMEOUT} "-DARGS=${args}" "-DEXPECT=${expect}"
        -P ${RS64_ROOT}/port/tests/mission.cmake)
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT ${ctest_timeout} LABELS menus)
endfunction()
if(NOT ANDROID)
    rs64_add_mission_test(menus_mission_start to_mission.txt "mission_frame#1" EXPECT "milestone: level_cutscene")
    rs64_add_mission_test(mission_demo_complete demo_complete.txt results_screen ARGS --demo 0 --complete-mission 120
        EXPECT "mission result 1" "milestone: mission_end" "milestone: extro_cutscene")
    rs64_add_mission_test(mission_fly fly_level0.txt "mission_frame#60" ARGS --fixed-step TIMEOUT 1800 EXPECT "milestone: mission_start")
    rs64_add_mission_test(mission_roundtrip pause_quit.txt "bridge#2" EXPECT "mission result 0")
    set_tests_properties(mission_roundtrip PROPERTIES FIXTURES_SETUP mission_roundtrip_save)
    rs64_add_mission_test(mission_enhancements pause_enhancements.txt enhancements ARGS --mission 0
        EXPECT "milestone: pause_menu")
    rs64_add_mission_test(mission_game_over game_over.txt "bridge#2" EXPECT "mission result 3")
    rs64_add_mission_test(mission_results complete_level0.txt "mission_start#2+30" ARGS --complete-mission 600 TIMEOUT 1800
        EXPECT "mission result 1" "milestone: extro_cutscene" "milestone: results_screen"
        "milestone: mission_start.*milestone: mission_start.*frame [0-9]+ pos")
    set_tests_properties(mission_results PROPERTIES FIXTURES_SETUP mission_results_save)
    add_test(NAME mission_fixed_repeat
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=mission_fixed_repeat -DSCRIPT=${RS64_ROOT}/port/tests/scripts/to_mission.txt
        "-DMILESTONE=mission_frame#5" -DTIMEOUT=900 -DARGS=--fixed-step -P ${RS64_ROOT}/port/tests/mission_repeat.cmake)
    set_tests_properties(mission_fixed_repeat PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 1900 LABELS boot)
    foreach(name film save_input)
        add_test(NAME ${name}
            COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
            -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/${name}.cmake)
        set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no (ROM|EGL)" TIMEOUT 320 LABELS boot)
    endforeach()
    add_test(NAME mission_same_picture
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/same_picture.cmake)
    set_tests_properties(mission_same_picture PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no (ROM|EGL)" TIMEOUT 700 LABELS boot)
    add_test(NAME mission_slow_same
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/mission_slow.cmake)
    set_tests_properties(mission_slow_same PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 700 LABELS boot)
    foreach(run mission demo hoth)
        rs64_add_rom_test(mission_draw_distance_${run} SCRIPT mission_draw_distance.cmake TIMEOUT 1000 ARGS -DRUN=${run})
    endforeach()
    add_test(NAME mission_draw_limits
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${RS64_ROOT}/port/tests/mission_draw_limits.cmake)
    set_tests_properties(mission_draw_limits PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 1000 LABELS boot)
    add_test(NAME golden_mission
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DPYTHON=${Python3_EXECUTABLE} -DGOLDEN=${RS64_ROOT}/tools/port/golden.py -DNAME=mission -DTIMEOUT=900
        -P ${RS64_ROOT}/port/tests/golden.cmake)
    add_test(NAME golden_results
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DPYTHON=${Python3_EXECUTABLE} -DGOLDEN=${RS64_ROOT}/tools/port/golden.py -DNAME=results -DTIMEOUT=1200
        -P ${RS64_ROOT}/port/tests/golden.cmake)
    add_test(NAME golden_bottom
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DPYTHON=${Python3_EXECUTABLE} -DGOLDEN=${RS64_ROOT}/tools/port/golden.py -DGOLDEN_DIR=${RS64_ROOT}/build/golden
        -DTIMEOUT=900 -P ${RS64_ROOT}/port/tests/boot_bottom.cmake)
    set_tests_properties(golden_mission golden_results golden_bottom PROPERTIES
        SKIP_REGULAR_EXPRESSION "SKIP: no ROM;SKIP: no reference;SKIP: no EGL display" TIMEOUT 1500 LABELS boot)
    add_test(NAME frame_rate_parity
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DTIMEOUT=900 -P ${RS64_ROOT}/port/tests/frame_rate_parity.cmake)
    set_tests_properties(frame_rate_parity PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 1900 LABELS slow)
endif()
function(rs64_add_level_test name level)
    cmake_parse_arguments(ARG "" "TIMEOUT;CRAFT" "ARGS;EXPECT" ${ARGN})
    if(NOT ARG_TIMEOUT)
        set(ARG_TIMEOUT 300)
    endif()
    set(args --mission ${level} ${ARG_ARGS})
    if(NOT "${ARG_CRAFT}" STREQUAL "")
        list(APPEND args --craft ${ARG_CRAFT})
    endif()
    string(REPLACE ";" "@@" args "${args}")
    set(expect "milestone: mission_start" "rs64: mission level ${level} craft " ${ARG_EXPECT})
    string(REPLACE ";" "@@" expect "${expect}")
    math(EXPR ctest_timeout "${ARG_TIMEOUT} + 60")
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=${name} "-DMILESTONE=mission_frame#1" -DTIMEOUT=${ARG_TIMEOUT}
        -DSTRICT=1 -DSCREENSHOT=${RS64_ROOT}/build/golden/m3d_${name}.png "-DARGS=${args}"
        "-DEXPECT=${expect}"
        -P ${RS64_ROOT}/port/tests/mission.cmake)
    set_tests_properties(${name} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT ${ctest_timeout} LABELS boot)
endfunction()
if(NOT ANDROID)
    rs64_add_level_test(level_load_00 0)
    foreach(level RANGE 1 20)
        if(NOT level EQUAL 19)
            math(EXPR hex "${level}" OUTPUT_FORMAT HEXADECIMAL)
            string(SUBSTRING "${hex}" 2 -1 hex)
            string(LENGTH "${hex}" len)
            if(len EQUAL 1)
                set(hex "0${hex}")
            endif()
            string(TOLOWER "${hex}" hex)
            rs64_add_level_test(level_load_${hex} ${level} ARGS --cutscene)
        endif()
    endforeach()
    add_test(NAME mission_app_pause
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
        -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=mission_app_pause "-DMILESTONE=pause_menu" -DTIMEOUT=300
        "-DARGS=--mission@@0@@--fixed-step@@--pause-at@@mission_frame#2@@--resume-after@@1"
        "-DEXPECT=milestone: mission_frame[^_].*paused.*resumed.*milestone: pause_menu"
        -P ${RS64_ROOT}/port/tests/mission.cmake)
    set_tests_properties(mission_app_pause PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 360 LABELS boot)
    rs64_add_level_test(level_load_falcon 0 CRAFT 5)
    rs64_add_level_test(level_load_tie 0 CRAFT 6)
    rs64_add_level_test(level_load_naboo 0 CRAFT 8 ARGS --cheat HALIFAX? --cheat !YNGWIE!
        EXPECT "rs64: mission level 0 craft 8" "rs64: Naboo Starfighter key set"
        "rs64: Naboo Starfighter HMT loaded with [0-9]+ textures")
    foreach(case "nokey@@--mission@@0@@--craft@@8" "wrongkey@@--mission@@0@@--craft@@8@@--cheat@@HALIFAX?@@--cheat@@AAAAAAAA")
        string(REGEX REPLACE "@@.*" "" kind "${case}")
        string(REGEX REPLACE "^[a-z]+@@" "" args "${case}")
        add_test(NAME level_load_naboo_${kind}
            COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DDEFAULT_ROM=${RS64_ROOT}/rogue_squadron.z64
            -DWORK=${CMAKE_CURRENT_BINARY_DIR} -DNAME=level_load_naboo_${kind} "-DMILESTONE=mission_frame#1" -DTIMEOUT=300
            -DEXIT=1 "-DARGS=${args}" "-DEXPECT=rs64: --craft 8 needs the Naboo Starfighter cheat"
            -P ${RS64_ROOT}/port/tests/mission.cmake)
        set_tests_properties(level_load_naboo_${kind} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP: no ROM" TIMEOUT 360 LABELS boot)
    endforeach()
    rs64_add_mission_test(menus_hangar_naboo to_mission.txt hangar_launch ARGS --cheat HALIFAX? --cheat !YNGWIE!
        EXPECT "rs64: Naboo Starfighter key set" "rs64: Naboo Starfighter HMT loaded with [0-9]+ textures")
    rs64_add_mission_test(level_load_then_menu "" title_screen ARGS --mission 1 --complete-mission 30
        EXPECT "rs64: mission level 1 craft " "mission result 1" "milestone: mission_end")
    set_tests_properties(level_load_then_menu PROPERTIES LABELS boot)
    rs64_add_rom_test(look_n64_same_picture SCRIPT look_n64_same_picture.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)")
    foreach(screen crawl cutscene logo_end)
        rs64_add_rom_test(held_${screen} SCRIPT held_screen.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)" ARGS -DSCREEN=${screen})
    endforeach()
    foreach(scene mos_eisley:flight:0 hoth:flight:18 corellia:flight:3 barkhesh:flight:1 nonnah:flight:2 gerrard:flight:4
            jade_moon:night:5 yards:flight:6 kile:flight:7 kessel:flight:8 kessel_prison:flight:9 taloraan:flight:10
            fest:flight:11 chandrila:flight:12 sullust:flight:13 thyferra:flight:14 calamari:flight:15
            beggars_canyon:flight:16 trench:flight:17 at_st:differ:20 title:same cutscene:differ pause:pause)
        string(REPLACE ":" ";" scene "${scene}")
        list(POP_FRONT scene name check level)
        set(level_arg)
        if(NOT "${level}" STREQUAL "")
            set(level_arg -DLEVEL=${level})
        endif()
        rs64_add_rom_test(look_grading_${name} SCRIPT look_grading.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)"
            ARGS -DPYTHON=${Python3_EXECUTABLE} -DSCENE=${name} -DCHECK=${check} ${level_arg})
    endforeach()
    rs64_add_rom_test(look_glow SCRIPT look_glow.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(look_land SCRIPT look_land.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(look_sun SCRIPT look_sun.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE})
    foreach(level 0 1 2 3 8 9)
        rs64_add_rom_test(look_sky_${level} SCRIPT look_sky.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
            ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=${level})
    endforeach()
    rs64_add_rom_test(look_sky_clock SCRIPT look_sky.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)")
    rs64_add_rom_test(look_ships SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=0 -DKIND=buildings -DSETTING=look_ships)
    rs64_add_rom_test(look_ships_wingmen SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=12 -DKIND=buildings -DSETTING=look_ships)
    rs64_add_rom_test(look_ships_lava SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=13 -DKIND=buildings -DSETTING=look_ships)
    rs64_add_rom_test(look_ships_walkers SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=20 -DKIND=buildings -DSETTING=look_ships)
    rs64_add_rom_test(look_lamps SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=5 -DKIND=buildings -DSETTING=look_lamps)
    rs64_add_rom_test(look_hills SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=1 -DKIND=hills -DSETTING=look_hills)
    rs64_add_rom_test(look_trench SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=17 -DKIND=trench -DSETTING=look_trench)
    rs64_add_rom_test(look_buildings SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=16 -DKIND=buildings)
    rs64_add_rom_test(look_buildings_night SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=3 -DKIND=buildings)
    rs64_add_rom_test(look_buildings_sky SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=10 -DKIND=platforms)
    rs64_add_rom_test(look_buildings_dusk SCRIPT look_buildings.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DPYTHON=${Python3_EXECUTABLE} -DLEVEL=4 -DKIND=platforms)
    foreach(sea 2 3 4 15)
        rs64_add_rom_test(look_water_${sea} SCRIPT look_water.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
            ARGS -DPYTHON=${Python3_EXECUTABLE} -DSEA=${sea})
    endforeach()
    rs64_add_rom_test(texture_filter SCRIPT texture_filter.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)")
    rs64_add_rom_test(supersampling SCRIPT supersampling.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)")
    rs64_add_rom_test(debug_logs SCRIPT debug_logs.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)")
    rs64_add_rom_test(extra_triangles SCRIPT extra_triangles.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)")
    foreach(scene level destroyed no_normals)
        rs64_add_rom_test(static_models_${scene} SCRIPT static_models.cmake TIMEOUT 1500 SKIP "SKIP: no (ROM|EGL)"
            ARGS -DPYTHON=${Python3_EXECUTABLE} -DCOMPARE=${RS64_ROOT}/tools/port/compare_png.py -DSCENE=${scene})
    endforeach()
    rs64_add_rom_test(shaders_warm SCRIPT shaders_warm.cmake TIMEOUT 200 SKIP "SKIP: no (ROM|EGL)")
    set(wide_views 16:9=854x480@@fill=1200x540)
    rs64_add_rom_test(wide_swipe SCRIPT wide_screen.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=wide_swipe -DCHECK=swipe -DVIEWS=off=640x480@@${wide_views} -DPYTHON=${Python3_EXECUTABLE}
            -DARGS=--mission@@1@@--complete-mission@@30@@--exit-at@@swipe_half)
    rs64_add_rom_test(wide_flight SCRIPT wide_screen.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=wide_flight -DCHECK=flight -DVIEWS=off=640x480@@${wide_views} -DPYTHON=${Python3_EXECUTABLE}
            "-DARGS=--mission@@0@@--exit-at@@mission_frame#5")
    rs64_add_rom_test(wide_pause SCRIPT wide_screen.cmake TIMEOUT 300 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=wide_pause -DCHECK=dim -DVIEWS=${wide_views} -DPYTHON=${Python3_EXECUTABLE}
            -DARGS=--mission@@0@@--input@@${RS64_ROOT}/port/tests/scripts/pause.txt@@--exit-at@@pause_menu
            "-DPLAIN_ARGS=--mission@@0@@--exit-at@@mission_frame#1")
    rs64_add_rom_test(bottom_logo SCRIPT bottom_logo.cmake TIMEOUT 700 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=bottom_logo -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(bottom_placement SCRIPT bottom_placement.cmake TIMEOUT 400 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=bottom_placement -DPYTHON=${Python3_EXECUTABLE})
    rs64_add_rom_test(bottom_medals SCRIPT bottom_medals.cmake TIMEOUT 700 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=bottom_medals -DPYTHON=${Python3_EXECUTABLE})
    foreach(group flight race pause)
        rs64_add_rom_test(bottom_page_state_${group} SCRIPT bottom_page_state.cmake TIMEOUT 900 SKIP "SKIP: no (ROM|EGL)"
            ARGS -DNAME=bottom_page_state_${group} -DGROUP=${group} -DPYTHON=${Python3_EXECUTABLE})
    endforeach()
    rs64_add_rom_test(bottom_exit SCRIPT bottom_exit.cmake TIMEOUT 500 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=bottom_exit -DPYTHON=${Python3_EXECUTABLE} -DMISSION_AT=mission_complete
            -DARGS=--mission@@1@@--complete-mission@@30)
    rs64_add_rom_test(bottom_exit_quit SCRIPT bottom_exit.cmake TIMEOUT 500 SKIP "SKIP: no (ROM|EGL)"
        ARGS -DNAME=bottom_exit_quit -DPYTHON=${Python3_EXECUTABLE} -DMISSION_AT=pause_menu
            -DARGS=--mission@@0@@--input@@${RS64_ROOT}/port/tests/scripts/pause_abort.txt)
    add_test(NAME rs64_rejects_mission_demo
        COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/port/tests/run_flag_conflict.py $<TARGET_FILE:rs64>)
    set_tests_properties(rs64_rejects_mission_demo PROPERTIES LABELS unit)
endif()
set_tests_properties(rs64_exports_nothing native_object_count
    undefined_symbols_current undefined_symbols_no_hand_asm undefined_symbols_tool gen_data_symbols_tool compare_png_tool gen_stubs_tool gen_milestones_tool
    test_recomp_funcs sky_tuner_tool sky_tuner_page model_viewer_tool compare_wav_tool rs64_rejects_bad_rom golden_tool perf_report_tool performance_table_tool
    PROPERTIES LABELS unit)
set_tests_properties(test_rsp_replay PROPERTIES LABELS slow)
set_tests_properties(golden_title boot_title title_rate boot_audio
    PROPERTIES LABELS boot)
if(NOT ANDROID)
    set_tests_properties(test_game_save_readback test_game_pause_save test_game_results_save PROPERTIES LABELS menus)
endif()
add_test(NAME test_labels
    COMMAND ${Python3_EXECUTABLE} -B ${RS64_ROOT}/port/tests/check_labels.py ${CMAKE_CTEST_COMMAND} ${CMAKE_BINARY_DIR})
set_tests_properties(test_labels PROPERTIES LABELS unit)
if(NOT ANDROID)
    get_property(every_frame DIRECTORY PROPERTY TESTS)
    list(FILTER every_frame INCLUDE REGEX "^(level_load|look_sky|static_models|golden|model_viewer)_(.*)$")
    list(FILTER every_frame EXCLUDE REGEX "^(golden|model_viewer)_tool$")
    rs64_speed_up_game_tests(8 DRAW_EVERY 10
        EVERY_FRAME ${every_frame} film shaders_warm boot_run_log mission_perf_log extra_triangles debug_logs
        FASTEST mission_fly mission_fixed_repeat mission_slow_same mission_draw_distance_mission mission_draw_distance_demo mission_draw_distance_hoth bottom_logo
        REAL_TIME title_rate boot_pause boot_audio mission_app_pause
        bottom_medals bottom_page_state_flight bottom_page_state_race bottom_page_state_pause golden_bottom)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(ENV{EGL_PLATFORM} surfaceless)
unset(ENV{DISPLAY})
unset(ENV{WAYLAND_DISPLAY})

function(shoot mode size width)
    string(REPLACE ":" "_" tag "${mode}_${width}")
    set(save "${WORK}/${NAME}_${tag}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}/texture_packs")
    file(WRITE "${save}/settings.ini" "widescreen=${mode}\nhd_textures=on\n")
    execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/backdrop_pack.py" write
        "${save}/texture_packs/test.zip" ${width} COMMAND_ERROR_IS_FATAL ANY)
    execute_process(
        COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --screen title --exit-at screen_shown --render-size ${size}
            --timeout 120 --screenshot "${save}/shot.png"
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message(FATAL_ERROR "SKIP: no EGL display")
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 at ${size} exited with ${result}\n${out}${err}")
    endif()
    if(NOT "${err}" MATCHES "hd_pack: mounted 1 entries")
        message(FATAL_ERROR "the test pack was not loaded\n${err}")
    endif()
    execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/backdrop_pack.py" check "${save}/shot.png"
        ${width} ${mode} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "the title at ${mode} does not show the pack's ${width} wide picture")
    endif()
endfunction()

shoot(off 640x480 800)
shoot(16:9 854x480 800)
shoot(16:9 854x480 576)
shoot(fill 1200x540 800)

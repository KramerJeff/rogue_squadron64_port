include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
unset(ENV{DISPLAY})
unset(ENV{WAYLAND_DISPLAY})
set(ENV{EGL_PLATFORM} surfaceless)

function(watch name out_err out_hash)
    set(work "${WORK}/debug_logs_${name}")
    file(REMOVE_RECURSE "${work}")
    file(MAKE_DIRECTORY "${work}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env ${ARGN} "${RS64}" --rom "${rom}" --save-dir "${work}" --screen cutscene
            --exit-at screen_shown --render-size 640x480 --screenshot "${work}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        set(${out_err} skip PARENT_SCOPE)
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "the ${name} run exited with ${result}\n${out}${err}")
    endif()
    file(SHA256 "${work}/shot.png" hash)
    set(${out_err} "${err}" PARENT_SCOPE)
    set(${out_hash} ${hash} PARENT_SCOPE)
endfunction()

watch(plain plain plain_hash --unset=RS64_DRAW_SURVEY --unset=RS64_PACING_LOG --unset=RS64_SHARP_TEXTURES)
if(plain STREQUAL "skip")
    message("SKIP: no EGL display")
    return()
endif()
if("${plain}" MATCHES "(survey|pacing)[^\n]*:")
    message(FATAL_ERROR "a run that asked for no log printed ${CMAKE_MATCH_0}")
endif()
watch(logged logged logged_hash --unset=RS64_SHARP_TEXTURES RS64_DRAW_SURVEY=1 RS64_PACING_LOG=1)
foreach(want
        "survey: frame [0-9]+ top, draws/triangles/textures:[^\n]* world [0-9]+/[0-9]+/[0-9]+"
        "survey total: world draws [0-9]+ triangles [0-9]+ textures [0-9]+ sharp yes additive [0-9]+\n"
        "survey total: ground draws [0-9]+ triangles [0-9]+ textures [0-9]+ sharp yes additive [0-9]+\n"
        "survey mips: [1-9][0-9]* textures, [1-9][0-9]* bytes more, [0-9]+ also drawn without; last picture [1-9][0-9]*, [1-9][0-9]* bytes\n"
        "survey texture: world [a-z]+ unit 0 [0-9]+x[0-9]+ [a-z]+/[a-z]+ key [0-9a-f]+ draws [0-9]+"
        "pacing total: [1-9][0-9]* frames, panel unknown, callbacks unknown, counted as 60 Hz, refreshes per frame [0-9]+\\+?:[^\n]*, even [0-9.]+%, hold changes [0-9]+, worst [0-9.]+ ms, late [0-9]+, delay [0-9.]+ ms worst [0-9.]+ ms[^\n]* \\(draw times\\)\n")
    if(NOT "${logged}" MATCHES "${want}")
        message(FATAL_ERROR "the logged run did not print: ${want}")
    endif()
endforeach()
if(NOT plain_hash STREQUAL logged_hash)
    message(FATAL_ERROR "the logs changed the picture")
endif()
watch(sharp sharp sharp_hash --unset=RS64_DRAW_SURVEY --unset=RS64_PACING_LOG RS64_SHARP_TEXTURES=1)
if(plain_hash STREQUAL sharp_hash)
    message(FATAL_ERROR "RS64_SHARP_TEXTURES=1 changed nothing")
endif()
message(STATUS "both logs print and keep the picture, and sharp textures change it")

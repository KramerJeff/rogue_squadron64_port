include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
unset(ENV{DISPLAY})
unset(ENV{WAYLAND_DISPLAY})
set(ENV{EGL_PLATFORM} surfaceless)

function(shoot name exit_at out_var)
    set(save "${WORK}/held_screen_${SCREEN}_${name}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    execute_process(
        COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --no-settings --screen ${SCREEN} --exit-at ${exit_at}
            --render-size 640x480 --screenshot "${save}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        set(${out_var} skip PARENT_SCOPE)
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 --screen ${SCREEN} --exit-at ${exit_at} exited with ${result}\n${out}${err}")
    endif()
    file(SHA256 "${save}/shot.png" hash)
    set(${out_var} ${hash} PARENT_SCOPE)
endfunction()

shoot(first screen_shown first)
if(first STREQUAL "skip")
    message("SKIP: no EGL display")
    return()
endif()
shoot(later screen_shown+1 later)
if(NOT first STREQUAL later)
    message(FATAL_ERROR "the held ${SCREEN} scene changed within a second")
endif()

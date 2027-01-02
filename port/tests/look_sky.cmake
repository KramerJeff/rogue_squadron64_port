include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

function(fly level sky out)
    set(save "${WORK}/look_sky_${level}_${sky}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "look=custom\nlook_grading=off\nlook_glow=off\nlook_sky=${sky}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 320x240 --fixed-step --mission ${level}
            --exit-at "mission_frame#2" --screenshot "${save}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE printed
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        set(${out} skip PARENT_SCOPE)
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "level ${level} with sky ${sky} exited with ${result}\n${printed}${err}")
    endif()
    if("${err}" MATCHES "(no new sky|does not compile|falls back)")
        message(FATAL_ERROR "level ${level} with sky ${sky}: ${CMAKE_MATCH_1}")
    endif()
    set(${out} "${save}/shot.png" PARENT_SCOPE)
endfunction()

if(DEFINED LEVEL)
    set(level ${LEVEL})
    fly(${level} n64 n64)
    if(n64 STREQUAL "skip")
        message("SKIP: no EGL display")
        return()
    endif()
    fly(${level} real real)
    execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_look.py" sky_${level} "${n64}" "${real}"
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "look_sky: the check failed on level ${level}")
    endif()
    return()
endif()

set(save "${WORK}/look_sky_clock")
file(REMOVE_RECURSE "${save}")
file(MAKE_DIRECTORY "${save}")
file(WRITE "${save}/settings.ini" "look=custom\nlook_sky=real\n")
execute_process(
    COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless "RS64_SKY_SHOTS=${save}"
        RS64_SKY_PARTS=1 RS64_SKY_FROM=60 "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 320x240 --fixed-step
        --mission 1 --exit-at "mission_frame#5" --screenshot "${save}/shot.png" --timeout 120
    RESULT_VARIABLE result
    OUTPUT_QUIET
    ERROR_VARIABLE err)
if(result EQUAL 77)
    message("SKIP: no EGL display")
    return()
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "the clock run exited with ${result}\n${err}")
endif()
file(READ "${save}/facts_0000.json" facts)
string(JSON clock GET "${facts}" time)
if(clock LESS 1.5 OR clock GREATER 2.5)
    message(FATAL_ERROR "after 60 frames of 1/30 s the clouds' clock is at ${clock}, want about 2")
endif()

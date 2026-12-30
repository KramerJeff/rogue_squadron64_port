include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

set(until_2 --cutscene --exit-at level_cutscene+6)
set(until_3 --exit-at "mission_frame#8")
set(until_4 --input "${CMAKE_CURRENT_LIST_DIR}/scripts/speed.txt" --exit-at "mission_frame#12")
set(until_15 --exit-at "mission_frame#2")

foreach(water n64 smooth real)
    set(save "${WORK}/look_water_${SEA}_${water}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "look=custom\nlook_grading=on\nlook_water=${water}\nlook_shine=high\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 640x480 --fixed-step --mission ${SEA} ${until_${SEA}}
            --screenshot "${save}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 for sea ${SEA} at ${water} exited with ${result}\n${out}${err}")
    endif()
    if("${err}" MATCHES "(chunk end without|does not compile|falls back|gfx: [^\n]*)")
        message(FATAL_ERROR "sea ${SEA} at ${water}: ${CMAKE_MATCH_1}")
    endif()
    list(APPEND shots "${save}/shot.png")
endforeach()

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_look.py" water ${shots} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "look_water: the check failed for sea ${SEA}")
endif()

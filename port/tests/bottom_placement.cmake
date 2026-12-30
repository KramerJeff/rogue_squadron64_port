include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/${NAME}")
file(REMOVE_RECURSE "${dir}")

macro(take_shot place)
    file(MAKE_DIRECTORY "${dir}/save_${place}")
    file(WRITE "${dir}/save_${place}/settings.ini" "hud_radar=${place}\nhud_shields=${place}\nhud_weapon=${place}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/save_${place}" --headless --fixed-step --mission 0
            --screenshot-bottom "${dir}/${place}.png" --exit-at mission_frame\#5 --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 for ${place} exited with ${result}\n${out}${err}")
    endif()
endmacro()

unset(ENV{RS64_MISSION_EVENT})
unset(ENV{RS64_HD_PACK})
take_shot(bottom)
take_shot(top)
take_shot(both)
execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_bottom_placement.py"
    "${dir}/bottom.png" "${dir}/top.png" "${dir}/both.png"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the bottom screen does not follow the HUD settings")
endif()

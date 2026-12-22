include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
string(REPLACE "@@" ";" ARGS "${ARGS}")
set(dir "${WORK}/${NAME}")
file(REMOVE_RECURSE "${dir}")
foreach(shot mission half after menu)
    file(MAKE_DIRECTORY "${dir}/save_${shot}")
endforeach()

macro(take_shot name milestone)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/save_${name}" --headless --fixed-step
            --screenshot-bottom "${dir}/${name}.png" --exit-at ${milestone} --timeout 120 ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 at ${milestone} exited with ${result}\n${out}${err}")
    endif()
endmacro()

take_shot(mission ${MISSION_AT} ${ARGS})
take_shot(half swipe_half ${ARGS})
take_shot(after mission_end ${ARGS})
take_shot(menu title_screen)

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_bottom_exit.py"
    "${dir}/mission.png" "${dir}/half.png" "${dir}/after.png" "${dir}/menu.png"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the bottom screen does not change evenly to its menu picture")
endif()

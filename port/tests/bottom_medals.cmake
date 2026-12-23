include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/${NAME}")
file(REMOVE_RECURSE "${dir}")
set(scripts "${CMAKE_CURRENT_LIST_DIR}/scripts")

macro(take_shot name)
    file(MAKE_DIRECTORY "${dir}/save_${name}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/save_${name}" --headless --fixed-step --mission 0
            --screenshot-bottom "${dir}/${name}.png" --exit-at mission_frame\#2 --timeout 120 ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 for ${name} exited with ${result}\n${out}${err}")
    endif()
endmacro()

unset(ENV{RS64_MISSION_EVENT})
take_shot(flight)
take_shot(back --input "${scripts}/bottom_page_back.txt")
take_shot(open --input "${scripts}/bottom_page.txt")
set(ENV{RS64_MISSION_EVENT} 60:count:2:2)
take_shot(lost --input "${scripts}/bottom_page.txt")
set(ENV{RS64_MISSION_EVENT} 60:count:2:3)
take_shot(failed --input "${scripts}/bottom_page.txt")

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_bottom_medals.py"
    "${dir}/flight.png" "${dir}/back.png" "${dir}/open.png" "${dir}/lost.png" "${dir}/failed.png"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the medal page does not show what it should")
endif()

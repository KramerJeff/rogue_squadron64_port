include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/${NAME}")
file(REMOVE_RECURSE "${dir}")
set(scripts "${CMAKE_CURRENT_LIST_DIR}/scripts")
unset(ENV{RS64_MISSION_EVENT})

macro(fly name level script setting frames performance)
    file(MAKE_DIRECTORY "${dir}/save_${name}")
    file(WRITE "${dir}/save_${name}/settings.ini" "medal_page=${setting}\nperformance_page=${performance}\n")
    set(ENV{RS64_MISSION_STATE} "${dir}/${name}.txt")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/save_${name}" --headless --fixed-step --mission ${level}
            --input "${scripts}/${script}.txt" --screenshot-bottom "${dir}/${name}.png"
            --exit-at mission_frame\#${frames} --timeout 200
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

if(GROUP STREQUAL "flight")
    fly(flight 0 fire on 5 off)
    fly(medals 0 bottom_page_fire on 5 off)
    fly(off 0 bottom_page_fire off 5 off)
    fly(performance 0 bottom_page_fire off 5 on)
elseif(GROUP STREQUAL "race")
    fly(race_flight 16 fire on 3 off)
    fly(race_medals 16 bottom_page_fire on 3 off)
    fly(race_performance 16 bottom_page_fire on 3 on)
elseif(GROUP STREQUAL "pause")
    fly(pause_medals 0 bottom_page_pause on 4 off)
    fly(pause_off 0 bottom_page_pause off 4 off)
endif()

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_bottom_page_state.py" "${dir}" "${GROUP}"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the medal page and the game do not leave each other alone")
endif()

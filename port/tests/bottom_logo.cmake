include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/${NAME}")
file(REMOVE_RECURSE "${dir}")
set(check "${CMAKE_CURRENT_LIST_DIR}/check_bottom_logo.py")

macro(take_shot name)
    file(MAKE_DIRECTORY "${dir}/save_${name}")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/save_${name}" --headless --fixed-step
            --screenshot-bottom "${dir}/${name}.png" --timeout 120 ${ARGN}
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
unset(ENV{RS64_HD_PACK})
take_shot(menu --exit-at title_screen)
file(MAKE_DIRECTORY "${dir}/save_off")
file(WRITE "${dir}/save_off/settings.ini" "bottom_logo=off\n")
take_shot(off --exit-at title_screen)
foreach(kind green broken)
    execute_process(COMMAND "${PYTHON}" -B "${check}" pack "${dir}/${kind}.zip" ${kind} COMMAND_ERROR_IS_FATAL ANY)
    take_shot(${kind} --exit-at title_screen --hd-pack "${dir}/${kind}.zip")
    if(NOT "${err}" MATCHES "hd_pack: mounted 1 entries")
        message(FATAL_ERROR "the ${kind} test pack was not loaded\n${err}")
    endif()
endforeach()
set(ENV{RS64_MISSION_EVENT} 300:count:1:21)
take_shot(cutscene --mission 0 --exit-at mission_frame\#7)
if(NOT "${out}" MATCHES "milestone: mission_cutscene")
    message(FATAL_ERROR "the cutscene never ran\n${out}")
endif()

execute_process(COMMAND "${PYTHON}" -B "${check}" check
    "${dir}/menu.png" "${dir}/cutscene.png" "${dir}/green.png" "${dir}/broken.png" "${dir}/off.png"
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the bottom screen does not show the logo as it should")
endif()

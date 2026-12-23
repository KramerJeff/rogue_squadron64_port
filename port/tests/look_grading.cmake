include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

macro(take_shot name look)
    set(save "${WORK}/look_grading_${name}_${look}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "look=${look}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 640x480 --fixed-step
            --screenshot "${save}/shot.png" --timeout 120 ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 for ${name} at ${look} exited with ${result}\n${out}${err}")
    endif()
    if("${err}" MATCHES "no colour grading")
        message(FATAL_ERROR "the grading pass was not made for ${name}\n${err}")
    endif()
    set(${name}_${look} "${save}/shot.png")
endmacro()

function(compare kind)
    execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_look.py" ${kind} ${ARGN}
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "look_grading: the ${kind} check failed for ${ARGN}")
    endif()
endfunction()

set(pause --mission 0 --input "${CMAKE_CURRENT_LIST_DIR}/scripts/pause.txt")
foreach(look n64 remaster)
    take_shot(mos_eisley ${look} --mission 0 --exit-at "mission_frame#2")
    take_shot(hoth ${look} --mission 18 --exit-at "mission_frame#2")
    take_shot(other ${look} --mission 5 --exit-at "mission_frame#2")
    take_shot(cutscene ${look} --mission 0 --cutscene --exit-at level_cutscene+2)
    take_shot(pause ${look} ${pause} --exit-at pause_menu+1)
endforeach()
take_shot(pause_later remaster ${pause} --exit-at pause_menu+3)

compare(flight "${mos_eisley_n64}" "${mos_eisley_remaster}")
compare(flight "${hoth_n64}" "${hoth_remaster}")
compare(same "${other_n64}" "${other_remaster}")
compare(differ "${cutscene_n64}" "${cutscene_remaster}")
compare(corners "${pause_n64}" "${pause_remaster}" "${pause_later_remaster}")

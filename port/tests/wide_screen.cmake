include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
string(REPLACE "@@" ";" ARGS "${ARGS}")
string(REPLACE "@@" ";" PLAIN_ARGS "${PLAIN_ARGS}")
string(REPLACE "@@" ";" VIEWS "${VIEWS}")
set(shots "")

macro(take_shot name)
    set(shot "${save}/${name}.png")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size ${size} --fixed-step
            --screenshot "${shot}" --timeout 120 ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 at ${mode} exited with ${result}\n${out}${err}")
    endif()
    if(NOT "${err}" MATCHES "settings: loaded ")
        message(FATAL_ERROR "the ${mode} settings file was not loaded")
    endif()
    list(APPEND shots "${shot}")
endmacro()

foreach(view IN LISTS VIEWS)
    string(REPLACE "=" ";" view "${view}")
    list(GET view 0 mode)
    list(GET view 1 size)
    string(REPLACE ":" "_" tag "${mode}")
    set(save "${WORK}/${NAME}_${tag}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "widescreen=${mode}\n")
    take_shot(shot ${ARGS})
    if(PLAIN_ARGS)
        take_shot(plain ${PLAIN_ARGS})
    endif()
endforeach()

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_wide_screen.py" ${CHECK} ${shots}
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME}: the ${CHECK} check failed")
endif()

include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

foreach(sun off craft all)
    set(save "${WORK}/look_sun_${sun}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "look=custom\nlook_grading=on\nlook_sun=${sun}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 640x480 --fixed-step --mission 18
            --exit-at "mission_frame#3" --screenshot "${save}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 with sun shadows ${sun} exited with ${result}\n${out}${err}")
    endif()
    if("${err}" MATCHES "(no sun shadows|does not compile|falls back|gfx: [^\n]*)")
        message(FATAL_ERROR "sun shadows ${sun}: ${CMAKE_MATCH_1}")
    endif()
    list(APPEND shots "${save}/shot.png")
endforeach()

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_look.py" sun ${shots} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "look_sun: the check failed")
endif()

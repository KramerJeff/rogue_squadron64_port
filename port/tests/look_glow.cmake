include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

foreach(glow off soft strong)
    set(save "${WORK}/look_glow_${glow}")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    file(WRITE "${save}/settings.ini" "look=custom\nlook_grading=on\nlook_glow=${glow}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${save}" --render-size 640x480 --fixed-step --mission 5
            --exit-at "mission_frame#8" --screenshot "${save}/shot.png" --timeout 120
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 with the glow ${glow} exited with ${result}\n${out}${err}")
    endif()
    if("${err}" MATCHES "(no glow|does not compile|falls back|gfx: [^\n]*)")
        message(FATAL_ERROR "glow ${glow}: ${CMAKE_MATCH_1}")
    endif()
    list(APPEND shots "${save}/shot.png")
endforeach()

execute_process(COMMAND "${PYTHON}" -B "${CMAKE_CURRENT_LIST_DIR}/check_look.py" glow ${shots} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "look_glow: the check failed")
endif()

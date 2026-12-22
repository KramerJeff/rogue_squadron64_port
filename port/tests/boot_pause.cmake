include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()

function(run_title name result_frames result_time)
    set(save "${WORK}/boot_pause_${name}_save")
    file(REMOVE_RECURSE "${save}")
    file(MAKE_DIRECTORY "${save}")
    execute_process(
        COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --no-settings --headless --timeout 200 ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    message("${name}:\n${out}${err}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${name}: rs64 exited with ${result}")
    endif()
    if(NOT "${out}" MATCHES "frames: ([0-9]+) time: ([0-9]+\\.[0-9]+)")
        message(FATAL_ERROR "${name}: no frames and time line")
    endif()
    set(${result_frames} "${CMAKE_MATCH_1}" PARENT_SCOPE)
    set(${result_time} "${CMAKE_MATCH_2}" PARENT_SCOPE)
    set(boot_pause_out "${out}" PARENT_SCOPE)
endfunction()

run_title(paused frames time --exit-at title_screen+16 --pause-at title_screen+5 --resume-after 6)
if(NOT "${boot_pause_out}" MATCHES "paused\n.*resumed\n.*frames:")
    message(FATAL_ERROR "the run did not pause and resume before it exited")
endif()
run_title(running ref_frames ref_time --exit-at title_screen+10)

math(EXPR low "${ref_frames} * 85 / 100")
math(EXPR high "${ref_frames} * 115 / 100")
message("boot_pause: ${frames} frames and ${time} s of game time paused, ${ref_frames} frames and ${ref_time} s running")
if(frames LESS low OR frames GREATER high)
    message(FATAL_ERROR "${frames} frames in 10 s of running with a pause; the run without one drew ${ref_frames}")
endif()
if(time GREATER_EQUAL 11 OR time LESS 9)
    message(FATAL_ERROR "the game clock moved ${time} s in 10 s of running and 6 s paused; want 9 to 11")
endif()

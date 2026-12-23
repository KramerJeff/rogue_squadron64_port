include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(ENV{RS64_AUDIO_SLOW} 12)
set(ENV{RS64_AUDIO_STATS} 1)
set(save "${WORK}/boot_audio_slow_save")
file(REMOVE_RECURSE "${save}")
file(MAKE_DIRECTORY "${save}")
execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --no-settings --exit-at title_screen --headless --timeout 120
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
message("${out}${err}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 with slow audio tasks exited with ${result}")
endif()
if(NOT "${err}" MATCHES "audio: [^\n]* [1-9][0-9]* audible buffers")
    message(FATAL_ERROR "the audio buffers are silent")
endif()

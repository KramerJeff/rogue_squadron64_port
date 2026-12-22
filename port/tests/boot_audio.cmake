include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(save "${WORK}/boot_audio_save")
set(wav "${WORK}/boot_audio.wav")
file(REMOVE_RECURSE "${save}")
file(MAKE_DIRECTORY "${save}")
file(REMOVE "${wav}")
execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --no-settings --exit-at title_screen --headless --timeout 150 --audio-dump "${wav}"
    RESULT_VARIABLE result
    OUTPUT_QUIET
    ERROR_QUIET)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 exited with ${result}")
endif()
execute_process(
    COMMAND "${PYTHON}" -B "${COMPARE_WAV}" "${wav}" --min-audible 2
    RESULT_VARIABLE check
    OUTPUT_VARIABLE out)
message("${out}")
if(NOT check EQUAL 0)
    message(FATAL_ERROR "less than 2 s of audible sound before the title")
endif()

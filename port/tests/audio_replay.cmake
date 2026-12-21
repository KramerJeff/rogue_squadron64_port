include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
execute_process(
    COMMAND "${PYTHON}" -B "${SCRIPT}" --replay "${REPLAY}" --driver "${DRIVER}" --rom "${rom}"
        --captures "${CAPTURES}" --work "${WORK}/audio_replay"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
message("${out}${err}")
if(result EQUAL 77)
    return()
endif()
if(out MATCHES "captures, [1-9][0-9]* differ")
    message(FATAL_ERROR "the C mixer differs from the original microcode (${result})")
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "audio_replay.py failed (${result})")
endif()

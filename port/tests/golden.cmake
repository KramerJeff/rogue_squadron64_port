include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
execute_process(
    COMMAND "${PYTHON}" -B "${GOLDEN}" check "${RS64}" "${rom}" "${NAME}" --timeout "${TIMEOUT}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
message("${out}${err}")
if(result EQUAL 77)
    return()
endif()
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${NAME} does not match its golden image")
endif()

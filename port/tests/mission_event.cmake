include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
file(REMOVE_RECURSE "${WORK}/${NAME}")
file(MAKE_DIRECTORY "${WORK}/${NAME}")
string(REPLACE "|" ";" event "${EVENT}")
set(ENV{RS64_MISSION_EVENT} "${event}")
set(input)
if(INPUT)
    set(input --input ${CMAKE_CURRENT_LIST_DIR}/scripts/${INPUT})
endif()
execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${WORK}/${NAME}" --headless --no-settings --mission ${LEVEL}
        --craft ${CRAFT} --fixed-step --exit-at ${EXIT} --timeout 200 ${input}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 exited with ${result}\n${out}${err}")
endif()
if(NOT out MATCHES "${EXPECT}")
    message(FATAL_ERROR "no line matches ${EXPECT}\n${out}")
endif()
message(STATUS "${CMAKE_MATCH_0}")

include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
file(REMOVE_RECURSE "${WORK}/${NAME}")
file(MAKE_DIRECTORY "${WORK}/${NAME}")
set(ENV{RS64_MISSION_EVENT} "${EVENT}")
execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${WORK}/${NAME}" --headless --mission ${LEVEL} --fixed-step
        --exit-at mission_frame\#${EXIT} --timeout 200
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 exited with ${result}\n${out}${err}")
endif()
string(REGEX MATCHALL "cutscene camera ${CAMERA} at frame [0-9]+ is [0-9]+ degrees off its target" notes "${out}")
list(LENGTH notes count)
if(count LESS 1)
    message(FATAL_ERROR "the cutscene camera ${CAMERA} never ran\n${out}")
endif()
foreach(note IN LISTS notes)
    string(REGEX REPLACE ".* is ([0-9]+) degrees.*" "\\1" degrees "${note}")
    if(degrees GREATER ${LIMIT})
        message(FATAL_ERROR "${note}")
    endif()
endforeach()
message(STATUS "${CAMERA} looked at its target in ${count} notes")

include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/film_run")
file(REMOVE_RECURSE "${dir}")
file(MAKE_DIRECTORY "${dir}/save")
set(frames 12)
file(WRITE "${dir}/film.txt" "video cat > {size}.rgba
bottom cat > bottom_{size}.rgba
log film.log
start mission 10
frames ${frames}
fast 8
each
quiet
camera player 0.6 -5 91 -22 -12 ${frames} 0
")
execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir save --no-settings --mission 0 --craft 0 --fixed-step --film film.txt
        --screenshot unused.png --screenshot-bottom unused_bottom.png --render-size 320x240 --audio-dump sound.wav --timeout 100
    WORKING_DIRECTORY "${dir}" RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(result EQUAL 77)
    message("SKIP: no EGL")
    return()
endif()
if(NOT result EQUAL 0 OR NOT "${out}" MATCHES "film: ${frames} frames")
    message(FATAL_ERROR "the film run exited with ${result}\n${out}${err}")
endif()
foreach(size 320x240 bottom_1240x1080)
    string(REGEX MATCH "([0-9]+)x([0-9]+)" unused "${size}")
    math(EXPR want "${CMAKE_MATCH_1} * ${CMAKE_MATCH_2} * 4 * ${frames}")
    file(SIZE "${dir}/${size}.rgba" got)
    if(NOT got EQUAL want)
        message(FATAL_ERROR "${size}.rgba is ${got} bytes, not ${want}")
    endif()
endforeach()
file(STRINGS "${dir}/film.log" rows)
list(LENGTH rows count)
if(NOT count EQUAL frames)
    message(FATAL_ERROR "the log has ${count} lines, not ${frames}")
endif()
set(at 0)
set(bytes_before 0)
foreach(row IN LISTS rows)
    if(NOT row MATCHES "^${at} ([0-9]+) ([0-9]+) ([0-9]+)$" OR CMAKE_MATCH_1 LESS 10 OR CMAKE_MATCH_3 LESS bytes_before)
        message(FATAL_ERROR "bad log line ${at}: ${row}")
    endif()
    set(bytes_before ${CMAKE_MATCH_3})
    math(EXPR at "${at} + 1")
endforeach()
file(READ "${dir}/320x240.rgba" first LIMIT 307200 HEX)
string(REGEX REPLACE "(........)" "\\1;" pixels "${first}")
list(REMOVE_DUPLICATES pixels)
list(LENGTH pixels colours)
if(colours LESS 50)
    message(FATAL_ERROR "the first picture has only ${colours} colours")
endif()
file(REMOVE_RECURSE "${dir}")

include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(dir "${WORK}/mission_perf_log")
file(REMOVE_RECURSE "${dir}")

macro(fly name setting)
    file(MAKE_DIRECTORY "${dir}/${name}")
    file(WRITE "${dir}/${name}/settings.ini" "performance_log=${setting}\nanti_aliasing=2x\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env --unset=DISPLAY --unset=WAYLAND_DISPLAY EGL_PLATFORM=surfaceless
            "${RS64}" --rom "${rom}" --save-dir "${dir}/${name}" --fixed-step --mission 0
            --screenshot "${dir}/${name}.png" --exit-at mission_frame\#4 --timeout 200
        RESULT_VARIABLE result
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(result EQUAL 77)
        message("SKIP: no EGL display")
        return()
    endif()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "rs64 with the log ${setting} exited with ${result}\n${out}${err}")
    endif()
endmacro()

fly(off off)
if(EXISTS "${dir}/off/logs")
    message(FATAL_ERROR "the log is OFF but a logs folder was made")
endif()
fly(on on)
set(log "${dir}/on/logs/performance.log")
if(NOT EXISTS "${log}")
    message(FATAL_ERROR "no ${log}")
endif()
file(STRINGS "${log}" frames REGEX "^f ")
list(LENGTH frames count)
if(count LESS 100)
    message(FATAL_ERROR "only ${count} frame lines")
endif()
file(STRINGS "${log}" scenes REGEX "^v level=0 activity=(flying|cutscene)$")
if(NOT scenes)
    message(FATAL_ERROR "the log does not say level 0")
endif()
file(STRINGS "${log}" settings REGEX "^s .*anti_aliasing=2x.*performance_log=on")
if(NOT settings)
    message(FATAL_ERROR "the log does not name the settings")
endif()
execute_process(
    COMMAND "${PYTHON}" -B "${TOOL}" --activity any --min-seconds 0 "${log}"
    RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err)
message("${out}${err}")
if(NOT result EQUAL 0 OR NOT "${out}" MATCHES "Frames per second")
    message(FATAL_ERROR "the table tool cannot read the log")
endif()

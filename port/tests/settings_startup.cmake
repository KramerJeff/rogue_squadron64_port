include(${CMAKE_CURRENT_LIST_DIR}/rom.cmake)
rs64_require_rom()
set(save "${WORK}/settings_startup_save")
file(REMOVE_RECURSE "${save}")
file(MAKE_DIRECTORY "${save}")
file(WRITE "${save}/settings.ini" "frame_times=on\nlook=remaster\nlook_glow=soft\n")

execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --exit-at title_screen --headless --timeout 120
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 exited with ${result}")
endif()
if(NOT "${err}" MATCHES "settings: loaded ")
    message(FATAL_ERROR "the settings file was not loaded")
endif()
if(NOT "${err}" MATCHES "settings: look REMASTER\n")
    message(FATAL_ERROR "look=remaster was not loaded")
endif()

execute_process(
    COMMAND "${RS64}" --rom "${rom}" --save-dir "${save}" --no-settings --exit-at title_screen --headless --timeout 120
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "rs64 --no-settings exited with ${result}")
endif()
if(NOT "${err}" MATCHES "settings: defaults")
    message(FATAL_ERROR "--no-settings did not give the defaults")
endif()
if(NOT "${err}" MATCHES "settings: look N64\n")
    message(FATAL_ERROR "--no-settings did not give the N64 look")
endif()
if("${err}" MATCHES "settings: loaded ")
    message(FATAL_ERROR "--no-settings still loaded the settings file")
endif()

target_link_options(rs64 PRIVATE -static -Wl,--disable-dynamicbase -Wl,--stack,8388608)

function(rs64_add_windows_test name)
    add_executable(${name} ${RS64_ROOT}/port/tests/${name}.c ${ARGN})
    target_compile_options(${name} PRIVATE ${RS64_HOST_FLAGS})
    target_include_directories(${name} PRIVATE ${RS64_NATIVE_INCLUDES})
    target_link_libraries(${name} PRIVATE rs64_os)
    target_link_options(${name} PRIVATE -static -Wl,--disable-dynamicbase -Wl,--stack,8388608)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES LABELS unit TIMEOUT 60)
endfunction()

set(PORT ${RS64_ROOT}/port/src)
rs64_add_windows_test(test_windows_posix)
rs64_add_windows_test(test_windows_memory ${PORT}/rdram.c ${RS64_HOST_MEMORY})
rs64_add_windows_test(test_overlay_state ${PORT}/overlay_state.c ${RS64_ROOT}/port/tests/overlay_state_menu_view.c ${RS64_ROOT}/port/tests/overlay_state_mission_view.c)
target_compile_options(test_overlay_state PRIVATE -fno-common -fms-extensions)
rs64_add_windows_test(test_host_clock)

function(rs64_add_windows_boot name milestone)
    add_test(NAME ${name}
        COMMAND ${CMAKE_COMMAND} -DRS64=$<TARGET_FILE:rs64> -DROM=${RS64_ROOT}/rogue_squadron.z64 "-DMILESTONE=${milestone}"
            -DWORK=${CMAKE_CURRENT_BINARY_DIR}/${name} "-DARGS=${ARGN}" -P ${RS64_ROOT}/port/tests/windows_boot.cmake)
    set_tests_properties(${name} PROPERTIES LABELS boot TIMEOUT 150 SKIP_REGULAR_EXPRESSION "SKIP: ")
endfunction()

rs64_add_windows_boot(windows_boot_title title_screen)
rs64_add_windows_boot(windows_boot_mission "mission_frame#5" "--mission 0 --craft 0 --fixed-step")

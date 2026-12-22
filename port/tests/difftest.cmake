set(RS64_N64RECOMP "$ENV{HOME}/ppl-tools/N64Recomp-build/N64Recomp" CACHE FILEPATH "N64Recomp program for local difftests")
set(RS64_N64RECOMP_INCLUDE "" CACHE PATH "N64Recomp include directory (recomp.h)")
if(NOT RS64_N64RECOMP_INCLUDE AND EXISTS ${RS64_N64RECOMP})
    get_filename_component(rs64_recomp_dir ${RS64_N64RECOMP} DIRECTORY)
    if(EXISTS ${rs64_recomp_dir}/CMakeCache.txt)
        file(STRINGS ${rs64_recomp_dir}/CMakeCache.txt rs64_recomp_home REGEX "^CMAKE_HOME_DIRECTORY:")
        string(REGEX REPLACE "^[^=]*=" "" rs64_recomp_home "${rs64_recomp_home}")
        set(RS64_N64RECOMP_INCLUDE ${rs64_recomp_home}/include)
    endif()
endif()
find_program(RS64_MIPS_NM mips-linux-gnu-nm)
find_program(RS64_MIPS_OBJDUMP mips-linux-gnu-objdump)
set(RS64_TYLER_ELF ${RS64_ROOT}/build/tyler.elf)
set(RS64_TYLER_ROM ${RS64_ROOT}/build/tyler.z64)

set(RS64_DIFFTEST_OK FALSE)
if(NOT CMAKE_CROSSCOMPILING AND EXISTS ${RS64_N64RECOMP} AND EXISTS ${RS64_N64RECOMP_INCLUDE}/recomp.h
        AND RS64_MIPS_NM AND RS64_MIPS_OBJDUMP AND EXISTS ${RS64_TYLER_ELF} AND EXISTS ${RS64_TYLER_ROM})
    set(RS64_DIFFTEST_OK TRUE)
endif()

function(rs64_add_difftest name)
    cmake_parse_arguments(ARG "" "LABEL" "FUNCS;STUBS" ${ARGN})
    rs64_check_arguments("LABEL" "FUNCS")
    if(NOT ARG_LABEL)
        set(ARG_LABEL unit)
    endif()
    rs64_port_sources(sources ${ARG_UNPARSED_ARGUMENTS})
    foreach(source IN LISTS sources)
        if(NOT EXISTS ${source})
            message(FATAL_ERROR "${name}: no source file ${source}")
        endif()
    endforeach()
    if(NOT RS64_DIFFTEST_OK)
        rs64_add_run(${name} LABEL ${ARG_LABEL}
            COMMAND ${Python3_EXECUTABLE} -c
                "import sys; print('SKIP: needs N64Recomp, MIPS binutils and the matching build (build/tyler.elf)'); sys.exit(77)"
            PROPERTIES SKIP_RETURN_CODE 77)
        return()
    endif()
    set(out ${CMAKE_CURRENT_BINARY_DIR}/recomp/${name})
    set(generated)
    set(stub_args)
    foreach(f ${ARG_FUNCS} ${ARG_STUBS})
        list(APPEND generated ${out}/recomp_${f}.c)
    endforeach()
    foreach(f ${ARG_STUBS})
        list(APPEND stub_args --stub ${f})
    endforeach()
    add_custom_command(OUTPUT ${generated} ${out}/funcs.h
        COMMAND ${CMAKE_COMMAND} -E env RS64_N64RECOMP=${RS64_N64RECOMP} RS64_MIPS_NM=${RS64_MIPS_NM} RS64_MIPS_OBJDUMP=${RS64_MIPS_OBJDUMP}
            ${Python3_EXECUTABLE} -B ${RS64_ROOT}/tools/port/recomp_funcs.py --elf ${RS64_TYLER_ELF} --rom ${RS64_TYLER_ROM} --out ${out} ${stub_args} ${ARG_FUNCS}
        COMMAND ${CMAKE_COMMAND} -E copy ${out}/funcs.h ${out}/recomp_funcs.h
        DEPENDS ${RS64_TYLER_ELF} ${RS64_ROOT}/tools/port/recomp_funcs.py
        COMMENT "Recompiling ${ARG_FUNCS} from the matching build"
        VERBATIM)
    set_source_files_properties(${generated} PROPERTIES COMPILE_OPTIONS "-w;-std=gnu11")
    add_executable(${name} ${name}.c ${sources} ${generated} ${RS64_ROOT}/port/tests/recomp_runtime.c)
    target_compile_options(${name} PRIVATE ${RS64_HOST_FLAGS})
    target_compile_definitions(${name} PRIVATE RS64_TYLER_ROM="${RS64_TYLER_ROM}")
    target_include_directories(${name} PRIVATE ${RS64_NATIVE_INCLUDES} ${RS64_ROOT}/port/tests ${out} ${RS64_N64RECOMP_INCLUDE})
    target_link_libraries(${name} PRIVATE m)
    rs64_add_run(${name} LABEL ${ARG_LABEL} COMMAND ${name} PROPERTIES SKIP_RETURN_CODE 77)
endfunction()

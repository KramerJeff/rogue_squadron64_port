set(root ${WORK}/wide_bars_fixture)
file(REMOVE_RECURSE ${root})
file(MAKE_DIRECTORY ${root})
file(WRITE ${root}/rom.z64 "")
file(WRITE ${root}/rs64 "#!/bin/sh
route=none
while [ $# -gt 0 ]; do
    case $1 in
        --screen|--mission) route=\"$1 $2\"; shift ;;
        --fixed-step) route=\"$route fixed\" ;;
        --screenshot) shot=$2; shift ;;
        --save-dir) grep -q '^widescreen=fill$' \"$2/settings.ini\" || exit 9; shift ;;
    esac
    shift
done
[ \"$route$RS64_MISSION_EVENT\" = \"$ROUTE\" ] || exit 8
[ \"$PICTURE\" = noegl ] && exit 77
[ \"$PICTURE\" = crash ] && exit 1
echo 'settings: loaded x' >&2
[ -n \"$CAMERA_AT\" ] && echo cutscene camera Camera_01 at frame $CAMERA_AT is 0 degrees off its target
exec \"${PYTHON}\" -B \"${MAKE_PNG}\" \"$shot\" $PICTURE
")
file(CHMOD ${root}/rs64 PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
unset(ENV{RS64_ROM})
set(problems "")

function(run_case picture state columns rows want)
    set(ENV{PICTURE} ${picture})
    set(ENV{ROUTE} "--screen t")
    set(route ${ARGN})
    list(POP_FRONT route mission event)
    if(ARGC GREATER 5)
        set(ENV{ROUTE} "--mission ${mission} fixed${event}")
    endif()
    execute_process(COMMAND ${CMAKE_COMMAND} -DRS64=${root}/rs64 -DDEFAULT_ROM=${root}/rom.z64 -DWORK=${root} -DNAME=t
        -DSHAPE=fill -DSCREEN=t "-DMILESTONE=mission_frame#7" -DSTATE=${state} -DCOLUMNS=${columns} -DROWS=${rows} -DMISSION=${mission} -DEVENT=${event} -DMIN_LIT=0.01 -DPYTHON=${PYTHON}
        -DCHECK=${CHECK} -P ${BARS_SCRIPT}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 0)
        set(got pass)
    else()
        set(got fail)
    endif()
    if("${out}${err}" MATCHES "SKIP: no EGL display")
        set(got skip)
    endif()
    if(NOT got STREQUAL want)
        set(problems "${problems}${picture} ${state} columns=${columns} rows=${rows}: ${got}, not ${want}\n${out}${err}\n" PARENT_SCOPE)
    endif()
endfunction()

run_case(painted bars 2 2 pass)
run_case(painted bars 2 0 pass)
run_case(boxed bars 2 2 fail)
run_case(boxed bars 2 5 fail)
run_case(boxed bars 2 6 pass)
run_case(banded bars 2 6 fail)
run_case(banded bands 2 6 pass)
run_case(banded bands 2 5 fail)
run_case(boxed bands 2 6 fail)
run_case(painted bands 2 6 fail)
run_case(none bands 2 6 fail)
run_case(none bars 2 2 fail)
run_case(black bars 2 2 fail)
run_case(none full 2 2 pass)
run_case(none full 0 0 pass)
run_case(none full 2 2 pass 0)
set(ENV{CAMERA_AT} 420)
run_case(none full 2 2 pass 0 300:count:1:21)
set(ENV{CAMERA_AT} 360)
run_case(none full 2 2 fail 0 300:count:1:21)
unset(ENV{CAMERA_AT})
run_case(none full 2 2 fail 0 300:count:1:21)
run_case(painted full 2 2 fail 0)
run_case(painted full 2 2 fail)
run_case(painted full ANY ANY fail)
run_case(strip full ANY ANY fail)
run_case(tinted full ANY ANY fail)
run_case(black full 2 2 fail)
run_case(black full 5 ANY fail)
run_case(black full 6 2 pass)
run_case(black full ANY 2 pass)
run_case(rows full ANY 5 fail)
run_case(rows full 2 6 pass)
run_case(rows full 2 ANY pass)
run_case(noegl full 2 2 skip)
run_case(crash bars 2 2 fail)
if(problems)
    message(FATAL_ERROR "${problems}")
endif()

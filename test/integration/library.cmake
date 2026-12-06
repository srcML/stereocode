# SPDX-License-Identifier: GPL-3.0-only
# @file library.cmake
#
# @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
#
# This file is part of the Stereocode application.
#
# The installed library libstereocode in a program outside the build of Stereocode
#
# The check also takes -DBUILD_DIR=<build folder of Stereocode> -DCONSUMER_DIR=<folder of the C program> -DGENERATOR=<CMake generator>
# -DCONFIG=<build type> -DC_COMPILER=<C compiler> -DCXX_COMPILER=<C++ compiler> -DSHARED_LIBRARY=<ON for a shared libstereocode>

include("${CMAKE_CURRENT_LIST_DIR}/run_and_check.cmake")

# Runs a command and fails with its output unless the command succeeds
function(run_step)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE exitCode OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT exitCode EQUAL 0)
        list(JOIN ARGN " " command)
        message(FATAL_ERROR "The command '${command}' failed with ${exitCode}:\n${output}")
    endif()
endfunction()

# Runs the C program in the work folder with the given arguments and sets RUN_EXIT, RUN_OUTPUT, and RUN_ERROR
function(run_list_stereotypes)
    execute_process(
        COMMAND "${WORK_DIR}/bin/list_stereotypes" ${ARGN}
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE exitCode
        OUTPUT_VARIABLE standardOutput
        ERROR_VARIABLE standardError
        TIMEOUT 30
    )
    set(RUN_EXIT "${exitCode}" PARENT_SCOPE)
    set(RUN_OUTPUT "${standardOutput}" PARENT_SCOPE)
    set(RUN_ERROR "${standardError}" PARENT_SCOPE)
endfunction()

# The installed package gives a C program the header stereocode.h, the library, and the libraries that the library needs
# The program reads the records of the sample archive and writes the same output archive as stereocode
function(check_installed_package)
    set(configuration "")
    if(CONFIG)
        set(configuration --config ${CONFIG})
    endif()

    run_step(${CMAKE_COMMAND} --install "${BUILD_DIR}" --prefix "${WORK_DIR}/prefix" ${configuration})
    run_step(${CMAKE_COMMAND} -S "${CONSUMER_DIR}" -B "${WORK_DIR}/build" -G "${GENERATOR}" "-DCMAKE_PREFIX_PATH=${WORK_DIR}/prefix"
             "-DCMAKE_C_COMPILER=${C_COMPILER}" "-DCMAKE_CXX_COMPILER=${CXX_COMPILER}" "-DCMAKE_BUILD_TYPE=${CONFIG}"
             "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=${WORK_DIR}/bin" "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY_${CONFIG}=${WORK_DIR}/bin")
    run_step(${CMAKE_COMMAND} --build "${WORK_DIR}/build" ${configuration})

    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")
    run_list_stereotypes(input.xml output.xml)
    expect_exit(0)
    set(expected "A: data-provider data-class small-class (unit 1, /*/*[1])\n  getX: get (unit 1, /*/*[1]/*[2]/*[2]/*[1])\ntwice: property (unit 1, /*/*[2])\n")
    if(NOT RUN_OUTPUT STREQUAL expected)
        message(FATAL_ERROR "Unexpected records:\n${RUN_OUTPUT}\nExpected:\n${expected}")
    endif()
    expect_file_content("${WORK_DIR}/output.xml" "${SAMPLE_OUTPUT}")

    # A missing archive gives the reason of the library
    run_list_stereotypes(missing.xml output.xml)
    expect_error()
    if(NOT RUN_ERROR MATCHES "missing\\.xml")
        message(FATAL_ERROR "The error does not name the archive: ${RUN_ERROR}")
    endif()

    # A project of C alone links the shared library, while the package of the static library asks for C++ at once
    set(configureCOnly ${CMAKE_COMMAND} -S "${CONSUMER_DIR}" -B "${WORK_DIR}/build_c_only" -G "${GENERATOR}" -DC_ONLY=ON
                       "-DCMAKE_PREFIX_PATH=${WORK_DIR}/prefix" "-DCMAKE_C_COMPILER=${C_COMPILER}" "-DCMAKE_BUILD_TYPE=${CONFIG}")
    if(SHARED_LIBRARY)
        run_step(${configureCOnly})
        run_step(${CMAKE_COMMAND} --build "${WORK_DIR}/build_c_only" ${configuration})
    else()
        execute_process(COMMAND ${configureCOnly} RESULT_VARIABLE exitCode OUTPUT_VARIABLE output ERROR_VARIABLE output)
        if(exitCode EQUAL 0 OR NOT output MATCHES "LANGUAGES C CXX")
            message(FATAL_ERROR "The package does not ask a project of C alone for C++ (exit ${exitCode}):\n${output}")
        endif()
    endif()
endfunction()

run_check()

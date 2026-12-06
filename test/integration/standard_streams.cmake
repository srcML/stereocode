# SPDX-License-Identifier: GPL-3.0-only
# @file standard_streams.cmake
#
# @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
#
# This file is part of the Stereocode application.
#
# Integration checks of the archive on standard input and standard output, as in a pipeline of srcML tools
# test/CMakeLists.txt registers each function check_<name> as the test integration/standard_streams/<name>

include(${CMAKE_CURRENT_LIST_DIR}/run_and_check.cmake)

# Fails unless the last run wrote exactly the expected text to standard output
function(expect_output expected)
    if(NOT "${RUN_OUTPUT}" STREQUAL "${expected}")
        message(FATAL_ERROR "Unexpected standard output:\n${RUN_OUTPUT}\nExpected:\n${expected}\nstderr: ${RUN_ERROR}")
    endif()
endfunction()

# Fails unless the work folder holds exactly the given files
function(expect_files)
    file(GLOB files RELATIVE "${WORK_DIR}" "${WORK_DIR}/*")
    set(expected ${ARGN})
    list(SORT files)
    list(SORT expected)
    if(NOT files STREQUAL expected)
        message(FATAL_ERROR "The work folder holds '${files}', expected '${expected}'")
    endif()
endfunction()

# An archive on standard input, named by - or by no input archive, goes annotated to standard output, or to the file of -o
function(check_standard_input)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(STANDARD_INPUT input.xml -f)
    expect_exit(0)
    expect_output("${SAMPLE_OUTPUT}")

    run_stereocode(STANDARD_INPUT input.xml - -f)
    expect_exit(0)
    expect_output("${SAMPLE_OUTPUT}")
    expect_files(input.xml)

    run_stereocode(STANDARD_INPUT input.xml -f -o output.xml)
    expect_exit(0)
    expect_output("")
    expect_file_content("${WORK_DIR}/output.xml" "${SAMPLE_OUTPUT}")
endfunction()

# -o - sends the annotated archive of an input file to standard output and writes no file
function(check_standard_output)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(input.xml -f -o -)
    expect_exit(0)
    expect_output("${SAMPLE_OUTPUT}")
    expect_files(input.xml)
endfunction()

# Beside standard output, the reports take their names from the input file
# The reports of standard input take their names from the file of -o, also with -d, and a run without that file stops with an error
function(check_report_names)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_stereocode(input.xml -f -r -o -)
    expect_exit(0)
    expect_output("${SAMPLE_OUTPUT}")
    expect_file_content("${WORK_DIR}/input.stereotypes.csv" "${SAMPLE_CSV}")
    expect_file_content("${WORK_DIR}/input.free_functions.stereotypes.csv" "${SAMPLE_FREE_FUNCTIONS_CSV}")
    expect_files(input.xml input.stereotypes.csv input.free_functions.stereotypes.csv)

    foreach(arguments "-r" "-r;-o;-" "-x" "-b" "-d;-r")
        run_stereocode(STANDARD_INPUT input.xml ${arguments})
        expect_error()
        if(NOT RUN_ERROR MATCHES "The reports take their names from the output archive" OR NOT RUN_OUTPUT STREQUAL "")
            message(FATAL_ERROR "Unexpected result of ${arguments} on standard input\nstdout: ${RUN_OUTPUT}\nstderr: ${RUN_ERROR}")
        endif()
    endforeach()

    run_stereocode(STANDARD_INPUT input.xml -d -r -o piped.xml)
    expect_exit(0)
    expect_output("")
    expect_file_content("${WORK_DIR}/piped.stereotypes.csv" "${SAMPLE_CSV}")
    expect_missing("${WORK_DIR}/piped.xml")
endfunction()

# Standard input that is empty, holds no srcML, or ends inside a unit stops the run with an error that names it, and standard output stays empty
function(check_invalid_standard_input)
    file(WRITE "${WORK_DIR}/empty.xml" "")
    file(WRITE "${WORK_DIR}/other.xml" "<project/>\n")
    string(SUBSTRING "${SAMPLE_INPUT}" 0 400 cutInput)
    file(WRITE "${WORK_DIR}/cut.xml" "${cutInput}")

    foreach(case "empty.xml;standard input is empty, not a srcML archive"
                 "other.xml;standard input is not a srcML archive"
                 "cut.xml;standard input is not well-formed XML")
        list(GET case 0 inputFile)
        list(GET case 1 expectedMessage)
        run_stereocode(STANDARD_INPUT ${inputFile})
        if(NOT RUN_EXIT STREQUAL "1" OR NOT RUN_ERROR MATCHES "Error: ${expectedMessage}" OR NOT RUN_OUTPUT STREQUAL "")
            message(FATAL_ERROR "Expected ${inputFile} to fail with '${expectedMessage}'\nexit: ${RUN_EXIT}\nstdout: ${RUN_OUTPUT}\nstderr: ${RUN_ERROR}")
        endif()
    endforeach()
endfunction()

# A run without a standard error stream, or with one that takes no byte, writes its outputs, and no message of -b enters an output
function(check_closed_standard_error)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_shell("<stereocode> input.xml -f -b -o closed.xml 2>&-")
    expect_exit(0)
    expect_file_content("${WORK_DIR}/closed.xml" "${SAMPLE_OUTPUT}")

    if(EXISTS "/dev/full")
        run_shell("<stereocode> input.xml -f -b -o full.xml 2>/dev/full")
        expect_exit(0)
        expect_file_content("${WORK_DIR}/full.xml" "${SAMPLE_OUTPUT}")
    endif()
endfunction()

# A named pipe gives its bytes only once, as the output of another program does
function(check_named_pipe_input)
    file(WRITE "${WORK_DIR}/input.xml" "${SAMPLE_INPUT}")

    run_shell("mkfifo pipe.xml && { cat input.xml > pipe.xml & <stereocode> pipe.xml -f -o piped.xml; }")
    expect_exit(0)
    expect_file_content("${WORK_DIR}/piped.xml" "${SAMPLE_OUTPUT}")
endfunction()

run_check()

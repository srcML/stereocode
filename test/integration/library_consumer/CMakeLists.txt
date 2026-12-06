# SPDX-License-Identifier: GPL-3.0-only
# @file CMakeLists.txt
#
# @copyright Copyright (C) 2021-2026 srcML, LLC. (www.srcML.org)
#
# This file is part of the Stereocode application.
#
# A C program outside the build of Stereocode, which finds the installed library through its CMake package

cmake_minimum_required(VERSION 3.20...3.28)

# The program is C, and the link of the static library needs the C++ runtime, which CMake adds only in a project with C++
# -DC_ONLY=ON leaves C++ out, which only the shared library allows
if(C_ONLY)
    project(ListStereotypes LANGUAGES C)
else()
    project(ListStereotypes LANGUAGES C CXX)
endif()

find_package(Stereocode REQUIRED)

add_executable(list_stereotypes list_stereotypes.c)
target_link_libraries(list_stereotypes PRIVATE Stereocode::LibStereocode)

# The library also links into a shared library, as the extension module of another language needs
add_library(stereotype_module MODULE list_stereotypes.c)
target_link_libraries(stereotype_module PRIVATE Stereocode::LibStereocode)

# stereocode.h is valid C99 without compiler extensions
set_target_properties(list_stereotypes PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
    target_compile_options(list_stereotypes PRIVATE -Wall -Wextra -pedantic-errors)
endif()

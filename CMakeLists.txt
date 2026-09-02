# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.24)

project(mxl-nmos-c-example VERSION 0.1.0 LANGUAGES CXX)

option(MXL_NMOS_WARNINGS_AS_ERRORS "Treat this project's compiler warnings as errors" OFF)

find_package(mxl CONFIG QUIET)
find_package(nvnmos CONFIG QUIET)

if(NOT mxl_FOUND OR NOT nvnmos_FOUND)
    set(missing_packages "")
    if(NOT mxl_FOUND)
        list(APPEND missing_packages "mxl (the MXL SDK)")
    endif()
    if(NOT nvnmos_FOUND)
        list(APPEND missing_packages "nvnmos (libnvnmos)")
    endif()
    list(JOIN missing_packages " and " missing_packages)
    message(FATAL_ERROR
        "Could not find ${missing_packages}.\n"
        "Install the pinned dependencies, then point CMake at them:\n"
        "  ./scripts/bootstrap.sh\n"
        "  cmake -S . -B build -DCMAKE_PREFIX_PATH=${CMAKE_SOURCE_DIR}/.prefix\n"
        "Existing installations work too, by adding their prefixes to "
        "CMAKE_PREFIX_PATH.")
endif()

add_library(project_warnings INTERFACE)
target_compile_features(project_warnings INTERFACE cxx_std_17)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(MXL_NMOS_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE -Werror)
    endif()
elseif(MSVC)
    target_compile_options(project_warnings INTERFACE /W4)
    if(MXL_NMOS_WARNINGS_AS_ERRORS)
        target_compile_options(project_warnings INTERFACE /WX)
    endif()
endif()

add_executable(mxl-nmos-producer src/producer/main.cpp)
target_link_libraries(mxl-nmos-producer
    PRIVATE
        project_warnings
        mxl::mxl
        nvnmos::nvnmos
)

add_executable(mxl-nmos-consumer src/consumer/main.cpp)
target_link_libraries(mxl-nmos-consumer
    PRIVATE
        project_warnings
        mxl::mxl
        nvnmos::nvnmos
)

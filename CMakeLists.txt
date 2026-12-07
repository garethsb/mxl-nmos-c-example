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
        "  cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=${CMAKE_SOURCE_DIR}/.prefix\n"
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

add_library(example_common STATIC
    src/common/domain.cpp
    src/common/flow_def.cpp
    src/common/options.cpp
    src/common/pattern.cpp
)
target_include_directories(example_common
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    SYSTEM PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/vendor/picojson
)
target_link_libraries(example_common PUBLIC project_warnings)

find_package(Threads REQUIRED)

add_executable(mxl-nmos-producer
    src/producer/main.cpp
    src/producer/producer.cpp
    src/producer/flow_writer.cpp
    src/common/app.cpp
    src/common/nmos_node.cpp
    src/common/shutdown.cpp
)
target_link_libraries(mxl-nmos-producer
    PRIVATE
        example_common
        mxl::mxl
        nvnmos::nvnmos
        Threads::Threads
)

add_executable(mxl-nmos-consumer
    src/consumer/main.cpp
    src/consumer/consumer.cpp
    src/consumer/flow_reader.cpp
    src/common/app.cpp
    src/common/nmos_node.cpp
    src/common/shutdown.cpp
)
target_link_libraries(mxl-nmos-consumer
    PRIVATE
        example_common
        mxl::mxl
        nvnmos::nvnmos
        Threads::Threads
)

enable_testing()
add_executable(test_domain_and_flow_defs tests/test_domain_and_flow_defs.cpp)
target_link_libraries(test_domain_and_flow_defs PRIVATE example_common)
add_test(NAME domain_and_flow_defs COMMAND test_domain_and_flow_defs)

add_executable(test_patterns tests/test_patterns.cpp)
target_link_libraries(test_patterns PRIVATE example_common)
add_test(NAME patterns COMMAND test_patterns)

add_executable(test_producer_integration tests/test_producer_integration.cpp)
target_link_libraries(test_producer_integration
    PRIVATE
        example_common
        mxl::mxl
        nvnmos::nvnmos
        Threads::Threads
)
target_compile_definitions(test_producer_integration
    PRIVATE
        PRODUCER_PATH="$<TARGET_FILE:mxl-nmos-producer>"
)
add_dependencies(test_producer_integration mxl-nmos-producer)
add_test(NAME producer_integration COMMAND test_producer_integration)
set_tests_properties(producer_integration PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)

add_executable(test_consumer_integration tests/test_consumer_integration.cpp)
target_link_libraries(test_consumer_integration
    PRIVATE
        example_common
        mxl::mxl
        nvnmos::nvnmos
        Threads::Threads
)
target_compile_definitions(test_consumer_integration
    PRIVATE
        PRODUCER_PATH="$<TARGET_FILE:mxl-nmos-producer>"
        CONSUMER_PATH="$<TARGET_FILE:mxl-nmos-consumer>"
)
add_dependencies(test_consumer_integration mxl-nmos-producer mxl-nmos-consumer)
add_test(NAME consumer_integration COMMAND test_consumer_integration)
set_tests_properties(consumer_integration PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)

cmake_minimum_required(VERSION 3.25)

project(DescriptorDirtySetPortableBench
    VERSION 1.0.0
    DESCRIPTION "Portable CPU-only DescriptorDirtySet comparison benchmark"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

get_filename_component(SIXERA_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

add_executable(DescriptorDirtySetBench
    "${SIXERA_ROOT}/tests/DescriptorDirtySetBench.cpp"
    "${SIXERA_ROOT}/src/Graphics/DescriptorDirtySet.cpp")

target_include_directories(DescriptorDirtySetBench PRIVATE
    "${SIXERA_ROOT}/tests"
    "${SIXERA_ROOT}/src")

target_link_libraries(DescriptorDirtySetBench PRIVATE Threads::Threads)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    # The shared source contains narrowly-scoped MSVC /analyze pragmas.
    target_compile_options(DescriptorDirtySetBench PRIVATE
        -Wall -Wextra -Wpedantic -Wno-unknown-pragmas)
endif()

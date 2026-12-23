cmake_minimum_required(VERSION 3.12.0)
project(ATCOS)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Tracy profiler: only collects data while a profiler is connected
set(TRACY_ON_DEMAND ON)

# clang-tidy is opt-in (slow); applies to project sources only, not tests or dependencies
option(ENABLE_CLANG_TIDY "Run clang-tidy while compiling project sources" OFF)
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy)
    if(NOT CLANG_TIDY_EXE)
        message(FATAL_ERROR "ENABLE_CLANG_TIDY is ON but clang-tidy was not found")
    endif()
    set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE})
endif()
add_subdirectory(src)
unset(CMAKE_CXX_CLANG_TIDY)

enable_testing()
add_subdirectory(${CMAKE_SOURCE_DIR}/tests)

add_subdirectory(${CMAKE_SOURCE_DIR}/third-party)

configure_file(${CMAKE_SOURCE_DIR}/GameConfiguration.toml ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/GameConfiguration.toml COPYONLY)


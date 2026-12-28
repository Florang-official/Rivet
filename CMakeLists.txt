cmake_minimum_required(VERSION 3.20)

project(rivet LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(rivet
    src/main.cpp
)

if (MSVC)
    target_compile_options(rivet PRIVATE /W4)
else()
    target_compile_options(rivet PRIVATE -Wall -Wextra -Wpedantic)
endif()

enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(
    NAME rivet_targets
    COMMAND
        "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_targets.py"
        "$<TARGET_FILE:rivet>"
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/hello.rv"
)

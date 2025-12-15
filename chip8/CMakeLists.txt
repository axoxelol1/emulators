cmake_minimum_required(VERSION 3.16)
project(chip8)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CHIP8_SOURCES
    src/main.cpp
    src/Chip8.cpp
)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIGURATION>")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIGURATION>")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# This assumes the SDL source is available in vendored/SDL
add_subdirectory(vendored/SDL EXCLUDE_FROM_ALL)

add_executable(chip8 ${CHIP8_SOURCES})

target_link_libraries(chip8 PRIVATE SDL3::SDL3)

target_include_directories(chip8 PRIVATE src)

target_compile_options(chip8 PRIVATE
    "-pedantic-errors"
    "-ggdb"
    "-Wall"
    "-Wextra"
    "-Weffc++"
    "-Wconversion"
    "-Wsign-conversion"
    "-Werror"
    "-std=c++23"
)

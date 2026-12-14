cmake_minimum_required(VERSION 3.13.0)
project(sokobox)

add_definitions(-DSETTINGS_FILE="sokobox.ini")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# raylib is provided as a prebuilt static library with its public headers.
set(RAYLIB_DIR ${CMAKE_SOURCE_DIR}/lib/raylib)

include_directories(${RAYLIB_DIR}/include)
add_subdirectory(${CMAKE_SOURCE_DIR}/src)

add_compile_options(-Wall -Wextra -Wpedantic)

target_link_libraries(sokobox PRIVATE
    ${RAYLIB_DIR}/lib/libraylib.a
    X11 zstd dl m pthread
)

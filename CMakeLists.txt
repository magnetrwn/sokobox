cmake_minimum_required(VERSION 3.22)
project(sokobox LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

string(TOLOWER "${CMAKE_SYSTEM_NAME}" platform)
set(TARGET_PLATFORM "${platform}" CACHE STRING "Target platform (linux or windows)")
if(NOT TARGET_PLATFORM STREQUAL platform OR NOT platform MATCHES "^(linux|windows)$"
   OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR "Use ./build.sh linux or ./build.sh windows with the matching amd64 toolchain")
endif()

add_subdirectory(src)
set(libs "${CMAKE_CURRENT_SOURCE_DIR}/extern/lib")
target_compile_definitions(sokobox PRIVATE SETTINGS_FILE="sokobox.ini")
target_include_directories(sokobox PRIVATE "${libs}/include")
target_link_libraries(sokobox PRIVATE
    "${libs}/${platform}/libraylib.a"
    "${libs}/${platform}/libzstd.a")
if(WIN32)
    target_link_libraries(sokobox PRIVATE winmm)
    target_link_options(sokobox PRIVATE -static -mwindows)
else()
    target_link_libraries(sokobox PRIVATE X11 dl m pthread)
endif()

# Package only the shipped defaults, never the developer's runtime saves.
install(TARGETS sokobox RUNTIME DESTINATION .)
install(DIRECTORY static/ DESTINATION .)
install(FILES "${libs}/LICENSE.raylib" "${libs}/LICENSE.zstd" DESTINATION licenses)
foreach(dep bxzstr cereal imgui inipp)
    install(DIRECTORY "src/extern/${dep}/" DESTINATION "licenses/${dep}"
            FILES_MATCHING PATTERN "LICENSE*")
endforeach()

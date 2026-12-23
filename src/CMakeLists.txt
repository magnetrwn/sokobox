file(GLOB_RECURSE PROJECT_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*.*pp")
if(EMSCRIPTEN)
    list(FILTER PROJECT_SOURCES EXCLUDE REGEX "/audio/(bytebeat|synthworker)\\.cpp$")
endif()
add_executable(${PROJECT_NAME} ${PROJECT_SOURCES})
set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

add_custom_target(build_label
    COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/build_label.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/build_label.hpp"
    VERBATIM)
add_dependencies(sokobox build_label)

target_include_directories(sokobox PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/view
    ${CMAKE_CURRENT_SOURCE_DIR}/util
    ${CMAKE_CURRENT_SOURCE_DIR}/extern
    ${CMAKE_CURRENT_SOURCE_DIR}/extern/imgui
)

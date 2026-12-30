target_sources(sokobox PRIVATE web/audio.cpp)
# The editor grid can exceed 64K vertices in one ImGui draw list. WebGL 2
# supports 32-bit indices but lacks desktop OpenGL's base-vertex draw calls.
target_compile_definitions(sokobox PRIVATE SETTINGS_FILE="/sokobox/sokobox.ini"
    PLATFORM_WEB GRAPHICS_API_OPENGL_ES3 IMGUI_IMPL_OPENGL_ES3 "ImDrawIdx=unsigned int")
target_compile_options(sokobox PRIVATE -fexceptions)
target_link_options(sokobox PRIVATE
    -fexceptions -sUSE_GLFW=3 -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 -sSTACK_SIZE=4194304
    -lidbfs.js -sEXPORTED_RUNTIME_METHODS=FS,IDBFS,addRunDependency,removeRunDependency,UTF8ToString
    "SHELL:--preload-file '${CMAKE_SOURCE_DIR}/static@/'")
file(GLOB_RECURSE assets CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/static/*")
set_property(TARGET sokobox APPEND PROPERTY LINK_DEPENDS "${assets}")
install(FILES "${CMAKE_BINARY_DIR}/sokobox.js" "${CMAKE_BINARY_DIR}/sokobox.wasm"
              "${CMAKE_BINARY_DIR}/sokobox.data" web/index.html web/style.css web/browser.js web/audio.js web/synth.js DESTINATION .)
install(DIRECTORY web/vendor DESTINATION .)
install(FILES static/res/LICENSE DESTINATION licenses RENAME LICENSE.art)
install(FILES static/res/fonts/OFL.txt DESTINATION licenses RENAME LICENSE.roboto)

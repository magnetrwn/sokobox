# build.sh supplies a shared timestamp. Direct CMake builds stamp themselves.
set(timestamp "$ENV{SOKOBOX_BUILD_TIMESTAMP}")
if(timestamp STREQUAL "")
    unset(ENV{SOURCE_DATE_EPOCH})
    string(TIMESTAMP timestamp "%s" UTC)
endif()
if(NOT timestamp MATCHES "^[0-9]+$")
    message(FATAL_ERROR "SOKOBOX_BUILD_TIMESTAMP must be Unix seconds")
endif()

set(label "Build: ${timestamp}")
set(tag "$ENV{SOKOBOX_BUILD_TAG}")
if(NOT tag STREQUAL "")
    if(NOT tag MATCHES "^[A-Za-z0-9][A-Za-z0-9._+-]*$")
        message(FATAL_ERROR "Use a simple release tag such as v0.2.1 for SOKOBOX_BUILD_TAG")
    endif()
    string(APPEND label " (${tag})")
endif()

# Leave the header timestamp alone if the label hasn't changed.
file(CONFIGURE OUTPUT build_label.hpp CONTENT
    "inline constexpr char build_label[] = \"@label@\";\n" @ONLY)

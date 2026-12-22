#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

usage() {
    echo "Usage: $0 [debug|linux|windows|web|all]" >&2
    exit 2
}
(( $# <= 1 )) || usage

# Capture one Unix timestamp before package() sets the reproducible linker timestamp.
SOKOBOX_BUILD_TIMESTAMP=$(date +%s)
export SOKOBOX_BUILD_TIMESTAMP

configure_build() {
    local target=$1 dir=$2
    local flags=() configure=(cmake)
    if [[ $target == windows ]]; then
        flags+=("-DCMAKE_TOOLCHAIN_FILE=$PWD/extern/mingw-w64.cmake")
    elif [[ $target == web ]]; then
        if ! command -v emcmake >/dev/null; then
            echo "Activate the Emscripten SDK before building for web (see README.md)." >&2
            exit 1
        fi
        configure=(emcmake cmake)
    fi
    if [[ ! -e $dir/CMakeCache.txt ]] && command -v ninja >/dev/null 2>&1; then
        flags+=(-G Ninja)
    fi
    "${configure[@]}" -S . -B "$dir" -DTARGET_PLATFORM="$target" -DCMAKE_BUILD_TYPE=Release "${flags[@]}"
}

analyze() {
    local dir=build/cppcheck
    if ! command -v cppcheck >/dev/null; then
        echo "Install cppcheck to run ./build.sh debug or ./build.sh all." >&2
        exit 1
    fi
    # Use the native compilation database, including generated headers, without
    # compiling the game or touching the local and release build directories.
    configure_build linux "$dir"
    cmake --build "$dir" --target build_label
    mkdir -p "$dir/cache"
    cppcheck --project="$dir/compile_commands.json" \
        --cppcheck-build-dir="$dir/cache" --std=c++17 \
        --enable=warning,performance,portability --inline-suppr \
        -isrc/extern -iextern/quickjs --suppress='*:src/extern/*' --suppress='*:extern/*' \
        -j "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
}

build() {
    local target=$1 dir=$2
    configure_build "$target" "$dir"
    cmake --build "$dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
    if [[ $target == linux || ! -e compile_commands.json ]]; then
        cp "$dir/compile_commands.json" .
    fi
}

package() (
    local target=$1 dir=build/$1 archive=sokobox-amd64-$1.zip
    if [[ $target == web ]]; then
        archive=sokobox-web.zip
    fi
    # Fix the PE timestamp written by MinGW when linking and stripping.
    export SOURCE_DATE_EPOCH=946684800
    build "$target" "$dir"
    mkdir -p dist
    local stage
    stage=$(mktemp -d "$dir/package.XXXXXXXX")
    trap 'rm -rf -- "$stage"' EXIT
    cmake --install "$dir" --prefix "$PWD/$stage/game" --strip --config Release
    # Store a fingerprint of build inputs as the ZIP comment for release checks.
    local inputs
    inputs=$(find CMakeLists.txt build.sh src extern static web -type f -print0 |
        LC_ALL=C sort -z | xargs -0 sha256sum | sha256sum | cut -d' ' -f1)
    (
        cd "$stage/game"
        # Stable metadata keeps unchanged assets from churning in Git.
        export TZ=UTC LC_ALL=C
        find . -type f -exec touch -d "@$SOURCE_DATE_EPOCH" {} +
        find . -type f | sort | zip -q -9 -X "../$archive" -@
        printf 'build-timestamp=%s\nbuild-tag=%s\ninputs-sha256=%s\n' \
            "$SOKOBOX_BUILD_TIMESTAMP" "${SOKOBOX_BUILD_TAG:-}" "$inputs" | zip -q -z "../$archive"
    )
    mv "$stage/$archive" "dist/$archive"
    echo "Created dist/$archive"
)

case ${1-run} in
    run)
        # Keep the no-argument build-and-play workflow and existing saves.
        build linux build
        rsync -a --no-times --exclude=/sokobox.ini static/ build/
        if [[ ! -e build/sokobox.ini ]]; then
            cp static/sokobox.ini build/
        fi
        exec ./build/sokobox
        ;;
    debug) analyze ;;
    linux|windows|web) package "$1" ;;
    all) analyze; package linux; package windows; package web ;;
    *) usage ;;
esac

#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

usage() {
    echo "Usage: $0 [linux|windows|all]" >&2
    exit 2
}
(( $# <= 1 )) || usage

build() {
    local target=$1 dir=$2
    local flags=()
    if [[ $target == windows ]]; then
        flags+=("-DCMAKE_TOOLCHAIN_FILE=$PWD/extern/mingw-w64.cmake")
    fi
    if [[ ! -e $dir/CMakeCache.txt ]] && command -v ninja >/dev/null 2>&1; then
        flags+=(-G Ninja)
    fi
    cmake -S . -B "$dir" -DTARGET_PLATFORM="$target" -DCMAKE_BUILD_TYPE=Release "${flags[@]}"
    cmake --build "$dir" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
    if [[ $target == linux || ! -e compile_commands.json ]]; then
        cp "$dir/compile_commands.json" .
    fi
}

package() (
    local target=$1 dir=build/$1 archive=sokobox-amd64-$1.zip
    build "$target" "$dir"
    mkdir -p dist
    local stage
    stage=$(mktemp -d "$dir/package.XXXXXXXX")
    trap 'rm -rf -- "$stage"' EXIT
    cmake --install "$dir" --prefix "$PWD/$stage/game" --strip --config Release
    (cd "$stage/game" && zip -q -9 -D -r "../$archive" .)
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
    linux|windows) package "$1" ;;
    all) package linux; package windows ;;
    *) usage ;;
esac

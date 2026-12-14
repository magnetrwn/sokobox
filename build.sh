#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"

mkdir -p build
# Preserve the player's settings across builds.
rsync -a --no-times --exclude=/sokobox.ini static/ build/
if [[ ! -e build/sokobox.ini ]]; then
    cp static/sokobox.ini build/
fi

if [[ ! -e build/CMakeCache.txt ]] && command -v ninja >/dev/null 2>&1; then
    cmake -S . -B build -G Ninja
else
    cmake -S . -B build
fi
cmake --build build --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
cp build/compile_commands.json .
cd build
exec ./sokobox

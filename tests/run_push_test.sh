#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
binary="$work/test"
trap 'rm -rf -- "$work"' EXIT
"${CXX:-g++}" -std=c++17 -DSETTINGS_FILE='"sokobox.ini"' \
    -Iextern/lib/include -Isrc/{view,util,extern} tests/push_test.cpp \
    src/view/{world,staticcache,actionmgr,movement,puzzle,editor}.cpp src/util/{util,levelset,replay,targetfield}.cpp \
    extern/lib/linux/{libraylib,libzstd}.a -Wl,--wrap=IsKeyDown,--wrap=IsKeyPressed -lX11 -ldl -lm -pthread -o "$binary"
cd static
"$binary" "$work/levels"

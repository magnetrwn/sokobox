#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
binary=$(mktemp)
trap 'rm -f "$binary"' EXIT
"${CXX:-g++}" -std=c++11 -DSETTINGS_FILE='"sokobox.ini"' \
    -Ilib/raylib/include -Isrc/{view,util,extern} tests/push_test.cpp \
    src/view/{world,staticcache,actionmgr,puzzle}.cpp src/util/{util,levelset}.cpp \
    lib/raylib/lib/libraylib.a -Wl,--wrap=IsKeyDown -lX11 -lzstd -ldl -lm -pthread -o "$binary"
cd static
"$binary"

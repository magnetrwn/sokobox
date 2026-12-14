#!/usr/bin/env bash
# Check the actual distributables, including all shipped levels and sprites.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
for platform in linux windows; do
    package="$work/$platform"
    unzip -q "dist/sokobox-amd64-$platform.zip" -d "$package"
    diff -r static/res "$package/res"
    diff -r static/levels "$package/levels"
    cmp static/sokobox.ini "$package/sokobox.ini"
done
test -x "$work/linux/sokobox"
objdump -f "$work/linux/sokobox" | grep 'file format elf64-x86-64'
exe="$work/windows/sokobox.exe"
x86_64-w64-mingw32-objdump -f "$exe" | grep 'file format pei-x86-64'
imports=$(x86_64-w64-mingw32-objdump -p "$exe")
if grep -Ei 'DLL Name: (lib|zstd|raylib)' <<<"$imports"; then
    echo "Unexpected Windows runtime dependency" >&2
    exit 1
fi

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

unzip -q dist/sokobox-web.zip -d "$work/web"
for file in index.html style.css browser.js audio.js synth.js vendor/fflate-0.8.2.js sokobox.js sokobox.data sokobox.wasm; do
    test -s "$work/web/$file"
done
for file in index.html style.css browser.js audio.js synth.js; do
    cmp "web/$file" "$work/web/$file"
done
printf '\0asm\1\0\0\0' | cmp -n 8 - "$work/web/sokobox.wasm"

# Validate the actual menu string in all three executables against the same stamp.
metadata=$(unzip -z dist/sokobox-amd64-linux.zip)
timestamp=$(sed -n 's/^build-timestamp=//p' <<<"$metadata")
tag=$(sed -n 's/^build-tag=//p' <<<"$metadata")
[[ "$timestamp" =~ ^[0-9]{10,}$ ]]
label="Build: $timestamp${tag:+ ($tag)}"
for binary in "$work/linux/sokobox" "$exe" "$work/web/sokobox.wasm"; do
    grep -aFq "$label" "$binary" || { echo "Missing '$label' in $binary" >&2; exit 1; }
done

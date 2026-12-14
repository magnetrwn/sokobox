#!/usr/bin/env bash
# Maintainer helper. Regular builds use the checked-in wasm32 archives.
set -euo pipefail
cd "$(dirname "$0")/.."
dest=$PWD/extern/lib/web
mkdir -p "$dest" build/deps/web
cd build/deps
raylib_commit=02566453880e06bec97f5b8160fa6fe1e98397ca
raylib=${RAYLIB_SOURCE:-$PWD/raylib}
if [[ ! -d $raylib ]]; then
    git init "$raylib"
    git -C "$raylib" fetch --depth 1 https://github.com/raysan5/raylib.git "$raylib_commit"
    git -C "$raylib" checkout --detach FETCH_HEAD
fi
[[ $(git -C "$raylib" rev-parse HEAD) == "$raylib_commit" ]]
archive=zstd-1.5.7.tar.gz
if [[ ! -f $archive ]]; then
    curl -fL "https://github.com/facebook/zstd/releases/download/v1.5.7/$archive" -o "$archive"
fi
echo "eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3  $archive" | sha256sum -c -
tar -xzf "$archive"
cd web
emcc -O2 -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES3 -DFBO_READ_TEXTURE_AS_RGBA -DSUPPORT_MODULE_RAUDIO=0 \
    -DSUPPORT_MODULE_RMODELS=0 -c "$raylib/src/"{rcore,rshapes,rtext,rtextures}.c
emar rcs "$dest/libraylib.a" rcore.o rshapes.o rtext.o rtextures.o
mkdir -p zstd
cd zstd
emcc -O2 -DZSTD_DISABLE_ASM -DZSTD_LEGACY_SUPPORT=0 -c ../../zstd-1.5.7/lib/{common,compress,decompress}/*.c
emar rcs "$dest/libzstd.a" ./*.o

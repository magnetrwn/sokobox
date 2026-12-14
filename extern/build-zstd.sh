#!/usr/bin/env bash
# Maintainer helper for rebuilding the checked-in amd64 archives.
set -euo pipefail
cd "$(dirname "$0")/.."
version=1.5.7
archive=zstd-$version.tar.gz
mkdir -p build/deps
cd build/deps
if [[ ! -f $archive ]]; then
    curl -fL "https://github.com/facebook/zstd/releases/download/v$version/$archive" -o "$archive"
fi
echo "eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3  $archive" | sha256sum -c -
tar -xzf "$archive"
src=zstd-$version
dest=../../extern/lib
cp "$src/lib/"{zstd,zstd_errors}.h "$dest/include/"
cp "$src/LICENSE" "$dest/LICENSE.zstd"
for target in linux windows; do
    flags=()
    if [[ $target == windows ]]; then
        flags+=("-DCMAKE_TOOLCHAIN_FILE=$PWD/../../extern/mingw-w64.cmake")
    fi
    cmake -S "$src/build/cmake" -B "$target" "${flags[@]}" -DCMAKE_BUILD_TYPE=Release \
        -DZSTD_BUILD_SHARED=OFF -DZSTD_BUILD_PROGRAMS=OFF -DZSTD_BUILD_TESTS=OFF \
        -DZSTD_MULTITHREAD_SUPPORT=OFF -DZSTD_LEGACY_SUPPORT=OFF
    cmake --build "$target" --target libzstd_static --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
    cp "$target/lib/libzstd.a" "$dest/$target/"
done

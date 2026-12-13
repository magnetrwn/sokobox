#!/usr/bin/bash

set -e

mkdir -p build
rsync -a --no-times static/ build/

if command -v ninja >/dev/null 2>&1; then
    GENERATOR="Ninja"
    BUILD_CMD="ninja -j$(nproc)"
else
    GENERATOR="Unix Makefiles"
    BUILD_CMD="make -j$(nproc)"
fi

cd build
cmake -G "${GENERATOR}" ..
${BUILD_CMD}

mv compile_commands.json ../

rm sokobox.zip || true
# zip -r9 sokobox.zip sokobox sokobox.ini res

./sokobox
cd ..

#!/usr/bin/bash

set -e

mkdir -p build
# Keep the player's settings across rebuilds.
rsync -a --no-times --exclude=/sokobox.ini static/ build/
if [[ ! -e build/sokobox.ini ]]; then
    cp static/sokobox.ini build/
fi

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

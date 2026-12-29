#!/bin/bash
# Builds odds.wasm and reader.wasm into web/site/engine. Needed only after a change in the C++ sources: the built modules
# are in the repository.
#
#   web/tools/build-engine.sh <folder for OpenCV and the build>
#
# Emscripten 4.0.9 has to be on the path. The first run builds OpenCV as well.
set -euo pipefail
work=$(mkdir -p "$1" && cd "$1" && pwd)
web=$(cd "$(dirname "$0")/.." && pwd)
[ -d "$work/cv/lib/cmake/opencv4" ] || "$web/engine/opencv.sh" "$work/cv"
emcmake cmake -S "$web/engine" -B "$work/engine-build" -G Ninja -DOpenCV_DIR="$work/cv/lib/cmake/opencv4"
cmake --build "$work/engine-build"
node "$web/tools/digest.mjs" --write

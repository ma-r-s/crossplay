#!/bin/sh
# Sketchpad core tests: canvas drawing, undo/redo history, 1-bit BMP codec,
# thumbnail downsampling, filenames/config, and multi-board layout geometry.
# Header-only and freestanding C++17.
#
#   host-tests/sketch/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-sketch-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 test_sketch.cpp -o "$BUILD_DIR/test_sketch"
"$BUILD_DIR/test_sketch"

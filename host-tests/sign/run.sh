#!/bin/sh
# Sign logic: text normalising, recents, the save file, BACK AT, clock text and word wrapping.
# Header-only and freestanding C++17.
#
#   host-tests/sign/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-sign-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 test_sign.cpp -o "$BUILD_DIR/test_sign"
"$BUILD_DIR/test_sign"

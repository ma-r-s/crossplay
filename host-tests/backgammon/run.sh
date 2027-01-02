#!/bin/sh
# Builds and runs the Backgammon rules tests.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-backgammon-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/backgammon
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_backgammon.cpp -o "$BUILD_DIR/test_backgammon"
"$BUILD_DIR/test_backgammon"
LINK=../../src/apps_local/link
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  "$LINK/LinkProtocol.cpp" "$LINK/LinkSession.cpp" "$LINK/LinkRadio.cpp" "$LINK/LinkPlay.cpp" \
  test_link.cpp -o "$BUILD_DIR/test_link"
"$BUILD_DIR/test_link"

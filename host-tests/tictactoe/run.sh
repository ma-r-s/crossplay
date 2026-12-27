#!/bin/sh
# Builds and runs the Tic-Tac-Toe rules, AI, save, and flow tests.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-tictactoe-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/tictactoe
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_tictactoe.cpp -o "$BUILD_DIR/test_tictactoe"
"$BUILD_DIR/test_tictactoe"

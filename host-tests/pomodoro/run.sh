#!/bin/sh
# Pomodoro logic: custom time entry, countdown, display rounding, alarm tones.
# Header-only and freestanding C++17.
#
#   host-tests/pomodoro/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-pomodoro-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 test_pomodoro.cpp -o "$BUILD_DIR/test_pomodoro"
"$BUILD_DIR/test_pomodoro"

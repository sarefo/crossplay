#!/bin/sh
# Builds and runs the 2048 rules, merge, win/endless, undo ring, and save tests.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-2048-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/game2048
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC "$SRC/Game2048Core.cpp" \
  test_2048.cpp -o "$BUILD_DIR/test_2048"
"$BUILD_DIR/test_2048"

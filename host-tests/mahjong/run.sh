#!/bin/sh
# Builds and runs the Mahjong Solitaire rules, layouts, deal, undo, shuffle, and save tests.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-mahjong-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/mahjong
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC "$SRC/MahjongCore.cpp" \
  test_mahjong.cpp -o "$BUILD_DIR/test_mahjong"
"$BUILD_DIR/test_mahjong"

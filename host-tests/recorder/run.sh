#!/bin/sh
# Builds and runs the Recorder ABC parser, fingering table, transposition, and layout tests.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-recorder-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/recorder
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -UNDEBUG -O2 -I$SRC \
  "$SRC/RecorderAbc.cpp" "$SRC/RecorderLayout.cpp" \
  test_recorder.cpp -o "$BUILD_DIR/test_recorder"
"$BUILD_DIR/test_recorder"

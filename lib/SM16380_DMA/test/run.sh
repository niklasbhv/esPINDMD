#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Host tests for the encoder: ./test/run.sh (any C++17 compiler).
# encoder_test.cpp is the upstream suite, scan64_test.cpp covers the
# esPINDMD changes.
set -e
cd "$(dirname "$0")"
OUT=${TMPDIR:-/tmp}
for TEST in encoder_test scan64_test; do
  ${CXX:-c++} -std=c++17 -O2 -Wall -Wno-unused-variable -o "$OUT/sm16380_$TEST" $TEST.cpp
  "$OUT/sm16380_$TEST"
done

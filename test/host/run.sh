#!/bin/sh
# Host tests for the pure logic of the extra cards (no Arduino needed).
set -e
cd "$(dirname "$0")/../.."
out="${TMPDIR:-/tmp}/opendeck_host_tests"
c++ -std=c++17 -Wall -Wextra -I src test/host/test_extras.cpp src/extras_logic.cpp -o "$out"
"$out"

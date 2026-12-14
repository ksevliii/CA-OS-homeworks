#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
make sanitize
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1:quarantine_size_mb=16 UBSAN_OPTIONS=halt_on_error=1 ./port_tests
make clean
make

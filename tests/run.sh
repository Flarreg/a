#!/bin/bash
# Offline tests. Needs g++-14 and the JSON library's sources (JSON_DEPS = folder with json, result and fmt).
set -e
cd "$(dirname "$0")/.."
D=${JSON_DEPS:?folder with json, result, fmt, fast_float and ordered_map}; B=${TMPDIR:-/tmp}/physics-lab-tests; mkdir -p "$B"
INC="-I$D/ordered_map/include -I$D/fast_float/include -I$D/json/src/external -isystem $D/json/include -I$D/json/src -isystem $D/result/include -isystem $D/fmt/include -Isrc"
[ -f "$B/libjson.a" ] || { for f in dump impl iterator parser value external/zmij; do g++-14 -std=c++23 -O2 -DFMT_HEADER_ONLY $INC -x c++ -c "$D/json/src/$f."c* -o "$B/$(basename $f).o"; done; ar rcs "$B/libjson.a" "$B"/{dump,impl,iterator,parser,value,zmij}.o; }
g++-14 -std=c++23 -O2 -g -Wall -Wextra -DFMT_HEADER_ONLY $INC tests/core_test.cpp src/core/Tests.cpp src/core/Runner.cpp src/core/CodeScan.cpp "$B/libjson.a" -o "$B/core_test"
"$B/core_test" resources/tests.json
python3 tests/reader_test.py

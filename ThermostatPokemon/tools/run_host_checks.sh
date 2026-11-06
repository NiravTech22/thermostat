#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "$0")/.." && pwd)"
test_dir="$(mktemp -d)"
trap 'rm -rf "$test_dir"' EXIT
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I"$project_dir/tools/host_stubs" "$project_dir/tools/host_test.cpp" -o "$test_dir/test"
cd "$test_dir"
ASAN_OPTIONS=detect_leaks=0 ./test

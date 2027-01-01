#!/usr/bin/env bash
set -euo pipefail

test_binary=tests/.wall-panel-shell-tests
trap 'rm -f "$test_binary"' EXIT

g++ -std=c++17 -Wall -Wextra -Werror \
    -Iapp -Isrc \
    tests/WallPanelShellTests.cpp \
    src/ui/WallPanelShell.cpp \
    -o "$test_binary"

"$test_binary"

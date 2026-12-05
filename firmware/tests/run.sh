#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -Imain tests/test_ownership.cpp -o "$tmp/ownership"
"$tmp/ownership"
python3 tests/test_recovery_scenarios.py

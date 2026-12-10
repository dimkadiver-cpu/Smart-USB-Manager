#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
git clone --depth 1 --branch libsmb2-6.2 https://github.com/sahlberg/libsmb2.git "$tmp/libsmb2"
test "$(git -C "$tmp/libsmb2" rev-parse HEAD)" = d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1
cp tools/libsmb2-probe.cmake "$tmp/libsmb2/CMakeLists.txt"
idf.py -B build-smb-probe -D SDKCONFIG=sdkconfig.smb-probe -D SMARTUSB_SMB_TEST=ON -D EXTRA_COMPONENT_DIRS="$tmp/libsmb2" -D 'COMPONENTS=main;libsmb2' build
test -s build-smb-probe/esp-idf/libsmb2/liblibsmb2.a
sha256sum build-smb-probe/esp-idf/libsmb2/liblibsmb2.a
# Adapter is linked for compile evidence; no connection or distribution.

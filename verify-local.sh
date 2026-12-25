#!/bin/bash
# Build a local macOS candidate without replacing the distributed files.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p _local/build
output=$(mktemp -d "$PWD/_local/build/mac-check.XXXXXXXX")

for suite in parser comment engine; do
    unit=sas_outline_parser
    if [[ "$suite" == engine ]]; then unit=sas_engine; fi
    xcrun clang -std=c11 -Wall -Werror "tests/${suite}_test.c" "src/$unit.c" -o "$output/${suite}_test"
    "$output/${suite}_test"
done

SAS_MAC_OUTPUT="$output" ./build-macos.sh
app="$output/SAS Editor.app"
xcrun lipo "$app/Contents/MacOS/SASEditor" -verify_arch arm64 x86_64
archive="$output/SASEditor-macOS.zip"
ditto -c -k --keepParent "$app" "$archive"
unzip -tq "$archive"
shasum -a 256 "$archive"

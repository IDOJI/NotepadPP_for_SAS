#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
root="$PWD"
build="$root/_local/build/macos"
app="${SAS_MAC_OUTPUT:-$root/release}/SAS Editor.app"
contents="$app/Contents"
mkdir -p "$build" "$contents/MacOS" "$contents/Resources"
export CLANG_MODULE_CACHE_PATH="$build/module-cache"
binaries=()
for arch in arm64 x86_64; do
    target="$arch-apple-macos13.0"
    for unit in sas_engine sas_outline_parser; do
        xcrun clang -target "$target" -std=c11 -O2 -c "src/$unit.c" -o "$build/$unit-$arch.o"
    done
    binary="$build/SASEditor-$arch"
    xcrun swiftc -O -target "$target" -module-name SASEditor -module-cache-path "$build/module-cache" \
        -import-objc-header macos/SASCore.h macos/*.swift "$build/sas_engine-$arch.o" "$build/sas_outline_parser-$arch.o" \
        -o "$binary"
    binaries+=("$binary")
done
xcrun lipo -create "${binaries[@]}" -output "$contents/MacOS/SASEditor"
cp macos/Info.plist "$contents/Info.plist"
cp themes/SASThemes.json "$contents/Resources/SASThemes.json"
cp macos/Example.sas "$contents/Resources/macOS Example.sas"
sips -s format png portable/SASOutline.ico --out "$build/icon.png" >/dev/null
sips -s format icns "$build/icon.png" --out "$contents/Resources/SASOutline.icns" >/dev/null
codesign --force --sign - "$app"
codesign --verify --strict "$app"
"$contents/MacOS/SASEditor" --self-test
printf 'Built %s\n' "$app"

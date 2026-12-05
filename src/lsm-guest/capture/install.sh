#!/bin/sh
set -eu

identity=${1:--}
base="$HOME/Library/Application Support/LSM"
app="$base/LSMCapture.app"
stage="$PWD/LSMCapture.app"

if pgrep -u "$(id -u)" -x LSMCapture >/dev/null; then
    echo 'Quit LSMCapture in macOS Activity Monitor before rebuilding it.'
    exit 1
fi

mkdir -p "$stage/Contents/MacOS" "$base"
cp Info.plist "$stage/Contents/Info.plist"
xcrun swiftc -swift-version 6 -O *.swift -o "$stage/Contents/MacOS/LSMCapture"
codesign --force --sign "$identity" --identifier org.lsm.capture "$stage"
codesign --verify "$stage"
/usr/bin/ditto "$stage" "$app"
open -g "$app" --args --request
echo 'In macOS System Settings, allow LSMCapture in Screen & System Audio Recording and Accessibility.'
echo 'Quit LSMCapture after granting access. Then start lsm run --independent on Linux.'

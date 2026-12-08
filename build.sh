#!/bin/sh
# Builds "Pattern Suppressor.acplugin" and installs it into Acorn's Plug-Ins folder.
# Needs Apple's command line tools (xcode-select --install). Usage: sh build.sh
set -e
cd "$(dirname "$0")"
B="Pattern Suppressor.acplugin"
rm -rf "$B"
mkdir -p "$B/Contents/MacOS"
cp Info.plist "$B/Contents/"
clang -fobjc-arc -O2 -bundle -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 \
    -framework Cocoa -framework CoreImage \
    PatternSuppressor.m -o "$B/Contents/MacOS/PatternSuppressor"
codesign --force -s - "$B"
D="$HOME/Library/Application Support/Acorn/Plug-Ins"
mkdir -p "$D"
rm -rf "$D/$B"
cp -R "$B" "$D/"
echo "Installed to $D. Restart Acorn, then look under Filter > Pattern Suppressor."

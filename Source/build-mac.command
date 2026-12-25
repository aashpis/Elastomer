#!/bin/bash
# Builds Elastomer on a Mac and installs it for the current user. Needs Xcode Command Line Tools and CMake.
set -e; cd "$(dirname "$0")"
xcode-select -p >/dev/null 2>&1 || { echo "Installing Apple's command line tools. Run this script again when that finishes."; xcode-select --install; exit 1; }
CMAKE=$(command -v cmake || echo /Applications/CMake.app/Contents/bin/cmake)
[ -x "$CMAKE" ] || { echo "CMake is missing. Get it from https://cmake.org/download or run: brew install cmake"; exit 1; }
"$CMAKE" -S . -B build-mac -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
for t in vst3 clap au jack; do "$CMAKE" --build build-mac --target Elastomer-$t -j 4 || echo "!! $t did not build"; done
P="$HOME/Library/Audio/Plug-Ins"; mkdir -p "$P/VST3" "$P/CLAP" "$P/Components"
install_one() { [ -e "$1" ] || return 0; rm -rf "$2/$(basename "$1")"; cp -R "$1" "$2/"; codesign --force --deep -s - "$2/$(basename "$1")" 2>/dev/null || true; echo "Installed $2/$(basename "$1")"; }
install_one build-mac/bin/Elastomer.vst3 "$P/VST3"; install_one build-mac/bin/Elastomer.clap "$P/CLAP"; install_one build-mac/bin/Elastomer.component "$P/Components"
echo "Done. Rescan plugins in your DAW."

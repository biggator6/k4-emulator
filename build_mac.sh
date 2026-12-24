#!/bin/bash
# Builds the AU, VST3 and standalone versions and installs the plugins for the current user.
set -e
cd "$(dirname "$0")"
xcode-select -p >/dev/null 2>&1 || { echo "Install Apple's tools first: xcode-select --install"; exit 1; }
command -v cmake >/dev/null || { echo "CMake is missing. Install it with: brew install cmake"; exit 1; }
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel "$(sysctl -n hw.ncpu)"
killall -9 AudioComponentRegistrar 2>/dev/null || true      # makes macOS notice the new AU
echo; echo "Done. Checking the AU with Apple's validator:"
auval -v aumu K4s1 K4em | tail -5

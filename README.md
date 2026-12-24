# K4 Emulation plugin (0.1)

An AU, VST3 and standalone instrument that plays Kawai K4 single patches with a new sound engine.

![The plugin window](docs/window.png)

## Build on a Mac

You need Xcode (or its Command Line Tools: `xcode-select --install`) and CMake (`brew install cmake`, or cmake.org).
In Terminal, in this folder:

    ./build_mac.sh

The first build downloads the JUCE framework and takes several minutes. The plugins are installed in
`~/Library/Audio/Plug-Ins/Components` (AU) and `~/Library/Audio/Plug-Ins/VST3`. Restart your music app and rescan if it does not show up.

## First use

1. Click **ROM folder...** and pick the folder with your K4 files. The plugin recognises firmware 1.3 or 1.4 and wave ROMs
   202, 203 and 204 by content, so names do not matter. It also looks inside .zip files (also a zip within a zip), but not .rar.
2. Click **Load patches...** and pick a K4 bank (.syx, or a .mid file that contains the SysEx).

Changes to a patch are kept with your project. **Store** keeps them in the bank slot, **Revert** discards them, and
**Save bank...** writes all 64 patches as SysEx.

MIDI: notes, velocity, pitch bend, channel pressure, mod wheel (CC 1), volume (CC 7), hold pedal (CC 64), program change 1-64,
and K4 single-patch SysEx where the music app passes it on.

## Not there yet

Effects, stereo and separate outputs, multi patches, drum mode. The filter response, envelope speeds and AM are estimates
until they are compared with recordings of a real K4.

## Licence and ROM contents

No ROM data is included. JUCE is used under the AGPLv3, so if you distribute the plugin its source must be offered under
compatible terms (or a commercial JUCE licence is needed).

## Tests

`cmake -B build -DK4_TESTS=ON && cmake --build build --target k4_selftest`, then `k4_selftest ROM_FOLDER BANK.syx`.

## Layout

- `Source/`: the plugin (patch fields, patch and ROM loading, processor, window)
- `engine/`: the sound engine, header only, with no JUCE dependency
- `tests/`: the self test
- `build_mac.sh`: builds and installs on a Mac

ROMs, patch banks and audio are listed in `.gitignore`. Keep them outside this folder.

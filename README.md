# K4 Emulation plugin (0.4.1)

An AU, VST3 and standalone instrument that plays Kawai K4 single patches, multis and drums with a new sound engine.

![The plugin window](docs/window.png)

## Build on a Mac

You need Xcode (or its Command Line Tools: `xcode-select --install`) and CMake (`brew install cmake`, or cmake.org).
In Terminal, in this folder:

    ./build_mac.sh

The first build downloads the JUCE framework and takes several minutes. The plugins are installed in
`~/Library/Audio/Plug-Ins/Components` (AU) and `~/Library/Audio/Plug-Ins/VST3`. Restart your music app and rescan if it does not show up.

## First use

1. Click **Choose the ROM folder...** (later: **Menu > ROM folder...**) and pick the folder with your K4 files. The plugin recognises firmware 1.3 or 1.4 and wave ROMs
   202, 203 and 204 by content, so names do not matter. It also looks inside .zip files (also a zip within a zip), but not .rar.
2. Put the K4's factory bank (.syx, or a .mid file that contains the SysEx, also in a .zip) in the same folder and every new
   instance starts with it. It is recognised by its patch names. Otherwise a bank with "factory" in its file name is used, or the
   only bank in the folder. **Menu > Load factory sounds** brings it back later.
3. **Menu > Load patches...** opens any other K4 bank. A project keeps the bank it was saved with.

Changes to a patch are kept with your project. **Store** keeps the patch and its effect in the bank, **Revert** discards the
changes, and **Menu > Save bank...** writes all patches and effects as SysEx. Patches share the 32 effects, as on the K4, so storing a
changed effect changes it for every patch that uses it.

The tabs above the list switch between singles, multis and drums. A multi plays up to eight singles with their own MIDI channel,
key zone, velocity range, submix, level and tuning. Storing a single changes it in every multi that uses it.

![The multi page](docs/multis.png)

Projects saved with version 0.1 open without effects, multis and drums; load the bank again in them.

## The window

- Drag a knob up or down, or click its number to type a value. Double-click resets it. Right-click gives a menu.
- Click a source card to edit that source below it. Drag the points of the envelopes, the filter curve, and the key zones of a multi.
- Click a wave picture to choose from all 256 waves.
- On the drum page, click a pad to hear and edit that key.
- Settings that the current source mode or effect does not use are greyed out.
- Drag the corner, or use **Menu > Window size**, to resize.

## MIDI learn

Turn on **MIDI learn**, click a control, then move a knob or slider on your controller. Repeat for more controls, and turn it off when done.

![MIDI learn](docs/learn.png)

- Every setting can be linked, also those of multis, effects and drum keys. One controller can move several settings; a setting has one controller.
- Links work on any MIDI channel and cover the setting's whole range. Links of single settings rest while a multi plays, and the other way round.
- A linked controller does only its new job, so linking CC 1, 7 or 64 replaces mod wheel, volume or hold pedal.
- Links are saved with your project. **Menu > MIDI controllers** lists and removes them, and can keep them for new projects.

## Drums

The drum section plays keys C2 to C7 (MIDI notes 36-96) on its own MIDI channel, 10 in the factory bank, together with the selected
single or multi. It is there once a bank with drums is loaded or a drum setting is changed. Drum changes are kept without **Store**.

## Effects

The firmware image holds a small signal processing program for each of the 16 effect types. `engine/k4effects.h` runs those
programs, read from your firmware file, with the K4's own settings. The names of the types are descriptive; the K4 shows numbers.

## MIDI

Notes, velocity, pitch bend, channel pressure, mod wheel (CC 1), volume (CC 7), hold pedal (CC 64), program change, and K4
single-patch SysEx where the music app passes it on.

- A single listens on all channels except the drum channel. In a multi, each section listens on its own channel.
- Program change 1-64 selects a single, 65-128 a multi. While a multi is selected, 1-64 changes the single of the sections on that
  channel, as on the K4; use the window to go back to singles.
- "Played by" decides whether a section answers to MIDI, to the keys in the window (the K4's own keyboard), or both.

## Not there yet

Separate outputs. Multi and drum settings cannot be automated by the music app. The filter response, envelope speeds, AM, the level of the effects against the dry
sound, how hard overdrive is driven, the pan curve and which side is left are estimates until they are compared with a real K4.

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

# K4 Emulator

A software version of the Kawai K4 synthesizer (1989) for Mac and Windows, by Gato Gordo Labs. It runs as an AU (Mac) or VST3 plugin, or
by itself, and plays the K4's single patches, multis, drums and effects from your own K4 ROM files and patch banks. In your music app
it is listed as **K4 Emulation**.

![The plugin window](docs/window.png)

## You need your own ROM files

The plugin makes no sound without four files from a K4 or K4r:

| File | Size | What it holds |
| --- | --- | --- |
| Firmware, version 1.3 or 1.4 | 64 KB | The K4's response curves, wave list and effect programs |
| Wave ROMs 202, 203 and 204 | 512 KB each | The sampled and single-cycle waves |

These files are Kawai's copyrighted work, so they are not in this repository and I can't supply them. The same goes for Kawai's
factory patches, which are optional: with them the plugin starts with the K4's original sounds.

### Optional: XD-5 waves

The Kawai XD-5 is a drum module that stores its samples in the same way as the K4. If its wave ROM **KP021** (512 KB) is in your ROM
folder, the plugin adds a second set of 83 waves for singles and drums: 38 single cycles and 45 samples.

This is not an XD-5 emulation. The XD-5's own list of 256 waves is in its firmware, which this project does not have, so the order,
loops and tuning are ours. The known image of the second chip, KP020, is a faulty read, so many of the XD-5's sounds are missing and
most of the others play in 8 bits. If KP020 is there too, the first sample plays in 16 bits. Only these known images are recognised.

## What it does

- All four sources, both filters, and the vibrato, auto bend, LFO and velocity settings of a K4 single
- Multis with eight sections, and the drum section with 61 keys
- The K4's 16 effect types, run from the effect programs in your firmware file
- Loads and saves K4 SysEx banks (.syx, or SysEx inside a .mid file)
- An editor with draggable envelopes, filter and key zones, and pictures of all 256 waves
- MIDI learn for every setting

## How close is it to a real K4?

The sound engine is new code. It reads the K4's own tables and samples from your ROM files. During development it was compared
with the original firmware running in an emulator: for the factory singles, multis and drums it sends nearly the same values to
the sound chips. The small differences are in the timing of vibrato and random pitch, and in a few drum filter settings.

It has not yet been compared with recordings of a real K4. These parts are estimates: the filter's response, envelope speeds,
amplitude modulation, the level of the effects against the dry sound, how hard the overdrive is driven, the pan curve, and which
side is left.

## Build on a Mac

There is no ready-made download for the Mac yet. You need macOS 11 or later, Xcode or its Command Line Tools (`xcode-select --install`), and
CMake (`brew install cmake`, or from cmake.org). In Terminal, in this folder:

    ./build_mac.sh

The first build downloads the JUCE framework and takes several minutes. The plugins are installed in
`~/Library/Audio/Plug-Ins/Components` (AU) and `~/Library/Audio/Plug-Ins/VST3`. Restart your music app, and rescan if the plugin
does not show up.

## Windows

**The Windows version has not been tried in a music app yet.** GitHub builds it from this source and checks that the plugin loads
and runs, but not how it sounds.

To get it, open the [Windows build](../../actions/workflows/windows.yml) page while signed in to GitHub, click the latest
successful run, and download **K4-Emulation-Windows** at the bottom. Unzip it and copy `K4 Emulation.vst3` to
`C:\Program Files\Common Files\VST3`. The files are not signed, so Windows may show a warning.

To build it yourself, you need Visual Studio with the C++ tools, and CMake:

    cmake -B build
    cmake --build build --config Release

The VST3 and the standalone app also build on Linux in the same way, but they are only used for testing there.

## First use

1. Click **Choose the ROM folder...** and pick the folder with the four [ROM files](#you-need-your-own-rom-files). The plugin
   recognises them by content, so file names do not matter. It also looks in subfolders and in .zip files, but not in .rar files.
2. Put the K4's factory bank (.syx or .mid, also in a .zip) in the same folder, and every new instance starts with it. If the
   factory bank is not there, the plugin uses a bank with "factory" in its file name, or the only bank in the folder.
3. **Menu > Load patches...** opens any other K4 bank. A project keeps the bank it was saved with.

## Singles and multis

The tabs above the list switch between singles, multis and drums. Changes to a patch are kept with your project. **Store** keeps
them in the bank, **Revert** discards them, and **Menu > Save bank...** writes the whole bank as SysEx.

Patches and drum keys that use XD-5 waves are saved in the same banks, marked by a bit that the K4 leaves unused. A real K4 can't play
those waves.

As on the K4, patches share 32 effects, so storing a changed effect changes it for every patch that uses it. In the same way,
storing a single changes it in every multi that uses it.

A multi plays up to eight singles, each with its own MIDI channel, key zone, velocity range, submix, level and tuning.

![The multi page](docs/multis.png)

## The window

- Drag a knob up or down, or click its number to type a value. Double-click resets it. Right-click opens a menu.
- Click a source card to edit that source below it.
- Drag the points of the envelopes, the filter curve, and the key zones of a multi.
- Click a wave picture to choose from all 256 waves. With the XD-5 file, the buttons below the pictures switch between the two sets.
- On the drum page, click a pad to hear and edit that key.
- Settings that the current source mode or effect does not use are greyed out.
- Drag the corner, or use **Menu > Window size**, to resize.

## MIDI learn

Turn on **MIDI learn**, click a control, then move a knob or slider on your controller. Repeat for more controls, and turn it off
when you are done.

![MIDI learn](docs/learn.png)

- One controller can move several settings. Each setting follows one controller, on any MIDI channel, over its whole range.
- A linked controller does only its new job. If you link CC 1, 7 or 64, it no longer works as mod wheel, volume or hold pedal.
- Links to single settings do nothing while a multi plays, and links to multi settings do nothing while a single plays.
- Links are saved with your project. **Menu > MIDI controllers** lists and removes them, and can keep them for new projects.

## MIDI

The plugin responds to notes, velocity, pitch bend, channel pressure, mod wheel (CC 1), volume (CC 7), hold pedal (CC 64), program
change, and K4 single-patch SysEx if your music app passes it on.

- A single listens on every channel except the drum channel. In a multi, each section listens on its own channel.
- Drums play on keys C2 to C7 (notes 36-96) on their own channel, 10 in the factory bank, next to the selected single or multi.
  Drum changes are kept without **Store**.
- Program change 1-64 selects a single and 65-128 a multi. While a multi is selected, 1-64 changes the single of the sections on
  that channel, as on the K4.
- "Played by" decides whether a section answers to MIDI, to the keys in the window (which stand for the K4's own keyboard), or both.

## Not there yet

- Separate outputs
- Automation of multi and drum settings by the music app (single settings can be automated)
- Tuning of the estimated parts against a real K4

## For developers

- `Source/`: the plugin, made with [JUCE](https://juce.com) 9
- `engine/`: the sound engine, header only, without JUCE
- `tests/`: the self test

To build and run the self test:

    cmake -B build-tests -DK4_TESTS=ON
    cmake --build build-tests --target k4_selftest

Then start `k4_selftest` with your ROM folder and a K4 bank file as its two arguments.

`.gitignore` leaves out ROMs, patch banks and audio. Please keep them out of commits and pull requests.

## Licence

Copyright 2026 Gato Gordo Labs. Licensed under the [GNU Affero General Public License, version 3](LICENSE) (AGPLv3), the same
licence under which this project uses JUCE. You may use, change and share it, but if you distribute it or a changed version, you
have to offer the source under the same licence. It comes without any warranty.

This is an independent project. It is not made, endorsed or supported by Kawai. "Kawai" and "K4" are used only to say which
instrument it recreates.

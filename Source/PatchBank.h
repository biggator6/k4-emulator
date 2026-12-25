// The K4's memory: single, multi, effect and drum patches, read from and written to K4 SysEx (.syx, or SysEx inside a .mid file).
#pragma once
#include "Fields.h"

namespace k4plug {
struct PatchBank {
  std::array<Patch, 64> patches;
  std::array<EffectPatch, 32> effects;
  std::array<MultiPatch, 64> multis;
  DrumPatch drums = initDrums();
  bool haveMultis = false, haveDrums = false;                           // loaded or edited; otherwise they are left out of a saved bank
  PatchBank() { patches.fill(initPatch()); effects.fill(initEffect()); multis.fill(initMulti()); }
  struct Found { int singles = 0, effects = 0, multis = 0, drums = 0; int total() const { return singles + effects + multis + drums; } };
  Found load(const juce::File&);
  Found loadBytes(const juce::MemoryBlock&);
  // Looks in a folder (and the .zip files in it) for the K4's factory bank, which is recognised by its patch names. Failing that
  // it takes a bank with "factory" in its file name, or the only bank there is. Returns an empty string if there is none.
  juce::String loadFactory(const juce::File& folder);
  bool empty() const;                                                   // nothing has been loaded or stored
  juce::MemoryBlock toSysEx() const;                                    // a full K4 dump if everything is known, else separate block dumps
  static bool parseSingle(const uint8_t* data, int size, Patch& out);   // one complete F0..F7 single dump
 private:
  void message(const uint8_t* d, int n, Found&);
};
}  // namespace k4plug

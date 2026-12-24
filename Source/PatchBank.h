// The K4's single and effect patches, read from and written to K4 SysEx (.syx, or SysEx inside a .mid file).
#pragma once
#include "Fields.h"

namespace k4plug {
struct PatchBank {
  std::array<Patch, 64> patches;
  std::array<EffectPatch, 32> effects;
  std::vector<uint8_t> multisAndDrums;                                  // kept as loaded, so that saving does not lose them
  PatchBank() { patches.fill(initPatch()); effects.fill(initEffect()); }
  struct Found { int singles = 0, effects = 0; };
  Found load(const juce::File&);
  Found loadBytes(const juce::MemoryBlock&);
  juce::MemoryBlock toSysEx() const;                                    // a full K4 dump if multis and drums are known, else two block dumps
  static bool parseSingle(const uint8_t* data, int size, Patch& out);   // one complete F0..F7 single dump
 private:
  void message(const uint8_t* d, int n, Found&);
};
}  // namespace k4plug

// 64 single patches, read from and written to K4 SysEx (.syx, or SysEx inside a .mid file).
#pragma once
#include "Fields.h"

namespace k4plug {
struct PatchBank {
  std::array<Patch, 64> patches;
  PatchBank() { patches.fill(initPatch()); }
  // Returns how many single patches were loaded; the file's other data (multis, drums, effects) is ignored.
  int load(const juce::File&);
  int loadBytes(const juce::MemoryBlock&);
  juce::MemoryBlock toSysEx() const;                                    // all 64 singles as one K4 block dump
  static bool parseSingle(const uint8_t* data, int size, Patch& out);    // one complete F0..F7 single dump
 private:
  int message(const uint8_t* d, int n);
};
}  // namespace k4plug

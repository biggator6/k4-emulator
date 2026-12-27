// The four ROM images the engine needs, and the wave ROMs of an XD-5, which are optional. They are the user's own files and are recognised by content, not by name.
#pragma once
#include <juce_core/juce_core.h>
#include "k4chips.h"

namespace k4plug {
struct RomSet {
  std::vector<uint8_t> firmware;
  k4::WaveRoms waves;                          // waves.xd5 is empty if there are no XD-5 files
  bool xd5Low = false;                         // KP020 was there too
  bool hasXd5() const { return !waves.xd5.empty(); }
  // Looks through a folder (and any .zip in it). Returns null and says what is missing if the set is incomplete.
  static std::shared_ptr<const RomSet> find(const juce::File& folder, juce::String& message);
};
}  // namespace k4plug

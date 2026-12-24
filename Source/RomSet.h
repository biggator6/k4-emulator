// The four ROM images the engine needs. They are the user's own files and are recognised by content, not by name.
#pragma once
#include <juce_core/juce_core.h>
#include "k4chips.h"

namespace k4plug {
struct RomSet {
  std::vector<uint8_t> firmware;
  k4::WaveRoms waves;
  // Looks through a folder (and any .zip in it). Returns null and says what is missing if the set is incomplete.
  static std::shared_ptr<const RomSet> find(const juce::File& folder, juce::String& message);
};
}  // namespace k4plug

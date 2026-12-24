// Every editable setting of a K4 single patch, and where it lives in the 131 patch bytes.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace k4plug {
constexpr int kPatchBytes = 131;
using Patch = std::array<uint8_t, kPatchBytes>;

struct Field {
  juce::String id, label, group;       // group: "common", "s1".."s4", "f1", "f2"
  int byte, shift, bits, low, high;    // stored range
  int offset = 0;                      // shown value = stored value + offset
  juce::StringArray choices;           // names for the stored values, if any
  int highBitByte = -1;                // the wave number keeps its top bit in another byte

  int get(const Patch& p) const;
  void set(Patch& p, int stored) const;
  juce::String text(int stored) const;
  int parse(const juce::String& s) const;
  juce::String fullName() const;
};

const std::vector<Field>& fields();
juce::String patchName(const Patch&);
void setPatchName(Patch&, const juce::String&);
void updateChecksum(Patch&);
Patch initPatch();
juce::String slotName(int program);    // "A-1" to "D-16"
}  // namespace k4plug

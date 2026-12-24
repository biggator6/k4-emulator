// Every editable setting of a K4 single patch, and where it lives in the 131 patch bytes.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace k4plug {
constexpr int kPatchBytes = 131;
using Patch = std::array<uint8_t, kPatchBytes>;

constexpr int kEffectBytes = 35;
using EffectPatch = std::array<uint8_t, kEffectBytes>;   // type, three settings, then pan and two sends for each of 8 submixes

struct Field {
  juce::String id, label, group;       // group: "common", "s1".."s4", "f1", "f2", "fx" (part of the effect patch)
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
template <size_t N> void updateChecksum(std::array<uint8_t, N>& p) {
  int c = 0xa5;
  for (size_t i = 0; i + 1 < N; ++i) c += p[i];
  p.back() = (uint8_t) (c & 127);
}
Patch initPatch();

// The effect controls show one submix channel of an effect patch: the one the current single is routed to.
struct EffectControls { int type = 0, p1 = 0, p2 = 0, p3 = 0, pan = 7, send1 = 0, send2 = 0; bool operator==(const EffectControls&) const = default; };
EffectControls readEffect(const EffectPatch&, int submix);
void writeEffect(EffectPatch&, int submix, const EffectControls&);
EffectPatch initEffect();                 // dry
const juce::StringArray& effectNames();
juce::String effectLabel(int type, int setting);   // name of setting 0-2, as on the K4's display; may be empty
inline int effectNumber(const Patch& p) { return p[11] & 31; }
inline int submixOf(const Patch& p) { return p[12] & 7; }
juce::String slotName(int program);    // "A-1" to "D-16"
}  // namespace k4plug

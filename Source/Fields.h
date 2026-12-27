// Every editable setting of a K4 single patch, and where it lives in the 131 patch bytes.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "k4multi.h"

namespace k4plug {
constexpr int kPatchBytes = 131;
using Patch = std::array<uint8_t, kPatchBytes>;

constexpr int kEffectBytes = 35;
using EffectPatch = std::array<uint8_t, kEffectBytes>;   // type, three settings, then pan and two sends for each of 8 submixes
using MultiPatch = std::array<uint8_t, k4::kMultiBytes>; // name, volume, effect number, then 8 bytes for each of 8 sections
constexpr int kDrumBytes = k4::Engine::kDrumBytes;
using DrumPatch = std::array<uint8_t, kDrumBytes>;       // 11 common bytes, then 11 for each key from C2 to C7

struct Field {
  juce::String id, label, group;       // group: "common", "s1".."s4", "f1", "f2", "fx" (part of the effect patch)
  int byte, shift, bits, low, high;    // stored range
  int offset = 0;                      // shown value = stored value + offset
  juce::StringArray choices;           // names for the stored values, if any
  int highBitByte = -1;                // the wave number keeps its top bit in another byte
  bool isNote = false;                 // shown as a key name

  int get(const uint8_t* p) const;
  void set(uint8_t* p, int stored) const;
  int get(const Patch& p) const { return get(p.data()); }
  void set(Patch& p, int stored) const { set(p.data(), stored); }
  juce::String text(int stored) const;
  int parse(const juce::String& s) const;
  juce::String fullName() const;
};

const std::vector<Field>& fields();
// Settings outside the single patches. These are edited in the window only and are not host parameters.
const std::vector<Field>& multiFields();      // bytes count from the start of the multi
const std::vector<Field>& sectionFields();    // bytes count from the start of the section
const std::vector<Field>& drumFields();       // bytes count from the start of the drum data
const std::vector<Field>& drumKeyFields();    // bytes count from the start of the key; groups "key", "1", "2"
const std::vector<Field>& effectFields();     // type and the three settings
const std::vector<Field>& laneFields();       // pan and sends; bytes count from the start of the submix
inline size_t sectionStart(int section) { return (size_t) (12 + 8 * section); }
inline size_t drumKeyStart(int key) { return (size_t) (11 + 11 * key); }   // key 0 is C2 (MIDI note 36)
inline size_t laneStart(int submix) { return (size_t) (10 + 3 * submix); }
juce::String noteName(int note);
juce::String waveText(int wave);              // "1" to "256", then "XD 1" and so on
int parseWave(const juce::String&);
juce::String patchName(const uint8_t*);       // singles and multis start with a name of ten characters
void setPatchName(uint8_t*, const juce::String&);
inline juce::String patchName(const Patch& p) { return patchName(p.data()); }
inline void setPatchName(Patch& p, const juce::String& n) { setPatchName(p.data(), n); }
template <size_t N> void updateChecksum(std::array<uint8_t, N>& p) {
  int c = 0xa5;
  for (size_t i = 0; i + 1 < N; ++i) c += p[i];
  p.back() = (uint8_t) (c & 127);
}
Patch initPatch();
MultiPatch initMulti();
DrumPatch initDrums();
void updateDrumChecksums(DrumPatch&);         // each group of 11 bytes has its own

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

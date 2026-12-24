// The 77 bytes of a K4 multi: name, volume, effect number, then eight sections of eight bytes and a checksum.
#pragma once
#include "k4engine.h"
namespace k4 {
constexpr int kMultiBytes = 77, kSections = 8;
struct Section {
  enum Velocity { soft, loud, all };
  enum Source { keyboard, midi, both };
  int single, low, high, channel, velocity, source, submix, level, transpose, tune;
  bool muted;
  Section(const uint8_t* multi, int index) {
    const uint8_t* s = multi + 12 + 8 * index;
    single = s[0] & 63; low = s[1] & 127; high = s[2] & 127;
    channel = s[3] & 15; velocity = std::min(s[3] >> 4 & 3, 2); muted = s[3] & 64;
    submix = s[4] & 7; source = std::min(s[4] >> 3 & 3, 2);
    level = std::min<int>(s[5], 100); transpose = std::min(s[6] & 63, 48) - 24; tune = std::min<int>(s[7], 100);
  }
  bool hears(int ch, bool local) const { return local ? source != midi : source != keyboard && ch == channel; }
  bool plays(int note, int vel) const {                                    // a zone with its ends swapped plays outside them
    const bool above = note >= low, below = note <= high;
    return !muted && (low <= high ? above && below : above || below) && (velocity == all || (velocity == loud) == (vel >> 1 >= 32));
  }
  PartSetup setup(const uint8_t* multi) const { return {!muted, true, transpose, tune, level, std::min<int>(multi[10], 100), submix}; }
};
inline int multiEffect(const uint8_t* multi) { return multi[11] & 31; }
}  // namespace k4

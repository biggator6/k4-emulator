#include "PatchBank.h"

namespace k4plug {
// SysEx layout: F0 40 channel function 00 04 kind number data F7
constexpr int kHeader = 8, kSingles = 64 * kPatchBytes, kEffects = 32 * kEffectBytes, kMultisAndDrums = 64 * 77 + 682;
enum { oneBlock = 0x20, manyBlocks = 0x21, everything = 0x22 };

static bool isK4(const uint8_t* d, int n) { return n > kHeader && d[0] == 0xf0 && d[1] == 0x40 && d[4] == 0 && d[5] == 4; }
static bool isEffectKind(const uint8_t* d) { return d[6] & 1; }          // 0 and 2: tones, 1 and 3: effects and drums

bool PatchBank::parseSingle(const uint8_t* d, int n, Patch& out) {
  if (!isK4(d, n) || d[3] != oneBlock || isEffectKind(d) || d[7] >= 64 || n < kHeader + kPatchBytes + 1) return false;
  std::copy_n(d + kHeader, kPatchBytes, out.begin());
  return true;
}
void PatchBank::message(const uint8_t* d, int n, Found& found) {
  if (!isK4(d, n)) return;
  const auto* data = d + kHeader;
  auto takeSingles = [&](const uint8_t* p) { for (auto& x : patches) { std::copy_n(p, kPatchBytes, x.begin()); p += kPatchBytes; } found.singles += 64; };
  auto takeEffects = [&](const uint8_t* p) { for (auto& x : effects) { std::copy_n(p, kEffectBytes, x.begin()); p += kEffectBytes; } found.effects += 32; };
  Patch p;
  if (parseSingle(d, n, p)) { patches[d[7]] = p; ++found.singles; }
  else if (d[3] == oneBlock && isEffectKind(d) && d[7] < 32 && n >= kHeader + kEffectBytes) { std::copy_n(data, kEffectBytes, effects[d[7]].begin()); ++found.effects; }
  else if (d[3] == manyBlocks && !isEffectKind(d) && d[7] == 0 && n >= kHeader + kSingles) takeSingles(data);
  else if (d[3] == manyBlocks && isEffectKind(d) && d[7] == 0 && n >= kHeader + kEffects) takeEffects(data);
  else if (d[3] == everything && n >= kHeader + kSingles) {
    takeSingles(data);
    // An incomplete dump can cut the last effect short; its checksum tells.
    if (n >= kHeader + kSingles + kMultisAndDrums) multisAndDrums.assign(data + kSingles, data + kSingles + kMultisAndDrums);
    for (size_t i = 0; i < 32; ++i) {
      const int from = kHeader + kSingles + kMultisAndDrums + (int) i * kEffectBytes;
      if (n < from + kEffectBytes) break;
      EffectPatch e, good;
      std::copy_n(d + from, kEffectBytes, e.begin());
      good = e; updateChecksum(good);
      if (e == good) { effects[i] = e; ++found.effects; }
    }
  }
}
PatchBank::Found PatchBank::loadBytes(const juce::MemoryBlock& mb) {
  auto* d = static_cast<const uint8_t*>(mb.getData());
  const int n = (int) mb.getSize();
  Found found;
  if (n > 14 && std::memcmp(d, "MThd", 4) == 0) {
    juce::MemoryInputStream in(mb, false);
    juce::MidiFile mf;
    if (!mf.readFrom(in)) return {};
    for (int t = 0; t < mf.getNumTracks(); ++t)
      for (auto* e : *mf.getTrack(t)) if (e->message.isSysEx()) message(e->message.getRawData(), e->message.getRawDataSize(), found);
    return found;
  }
  for (int i = 0; i < n; ++i)
    if (d[i] == 0xf0) { int e = i + 1; while (e < n && d[e] < 0x80) ++e; message(d + i, juce::jmin(n, e + 1) - i, found); i = e - (e < n && d[e] == 0xf7 ? 0 : 1); }
  return found;
}
PatchBank::Found PatchBank::load(const juce::File& f) {
  juce::MemoryBlock mb;
  if (f.getSize() > 16 * 1024 * 1024 || !f.loadFileAsData(mb)) return {};
  return loadBytes(mb);
}
juce::MemoryBlock PatchBank::toSysEx() const {
  juce::MemoryBlock mb;
  auto begin = [&](uint8_t function, uint8_t kind) { const uint8_t head[] = {0xf0, 0x40, 0x00, function, 0x00, 0x04, kind, 0x00}; mb.append(head, sizeof head); };
  auto end = [&] { const uint8_t f7 = 0xf7; mb.append(&f7, 1); };
  auto put = [&](auto list) { for (auto& p : list) { updateChecksum(p); mb.append(p.data(), p.size()); } };
  const bool full = (int) multisAndDrums.size() == kMultisAndDrums;
  begin(full ? everything : manyBlocks, 0);
  put(patches);
  if (full) mb.append(multisAndDrums.data(), multisAndDrums.size());
  else { end(); begin(manyBlocks, 1); }
  put(effects);
  end();
  return mb;
}
}  // namespace k4plug

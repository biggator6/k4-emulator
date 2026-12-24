#include "PatchBank.h"

namespace k4plug {
constexpr int kHeader = 8, kSingles = 64 * kPatchBytes;

static bool isK4(const uint8_t* d, int n) { return n > kHeader && d[0] == 0xf0 && d[1] == 0x40 && d[4] == 0 && d[5] == 4; }

bool PatchBank::parseSingle(const uint8_t* d, int n, Patch& out) {
  if (!isK4(d, n) || d[3] != 0x20 || d[7] >= 64 || n < kHeader + kPatchBytes + 1) return false;
  std::copy_n(d + kHeader, kPatchBytes, out.begin());
  return true;
}
int PatchBank::message(const uint8_t* d, int n) {
  if (!isK4(d, n)) return 0;
  Patch p;
  if (parseSingle(d, n, p)) { patches[d[7]] = p; return 1; }
  const bool all = d[3] == 0x22, singles = d[3] == 0x21 && d[7] == 0;
  if (!(all || singles) || n < kHeader + kSingles) return 0;
  for (size_t i = 0; i < 64; ++i) std::copy_n(d + kHeader + i * kPatchBytes, kPatchBytes, patches[i].begin());
  return 64;
}
int PatchBank::loadBytes(const juce::MemoryBlock& mb) {
  auto* d = static_cast<const uint8_t*>(mb.getData());
  const int n = (int) mb.getSize();
  int found = 0;
  if (n > 14 && std::memcmp(d, "MThd", 4) == 0) {
    juce::MemoryInputStream in(mb, false);
    juce::MidiFile mf;
    if (!mf.readFrom(in)) return 0;
    for (int t = 0; t < mf.getNumTracks(); ++t)
      for (auto* e : *mf.getTrack(t)) if (e->message.isSysEx()) found += message(e->message.getRawData(), e->message.getRawDataSize());
    return found;
  }
  for (int i = 0; i < n; ++i)
    if (d[i] == 0xf0) { int e = i + 1; while (e < n && d[e] < 0x80) ++e; found += message(d + i, juce::jmin(n, e + 1) - i); i = e - (e < n && d[e] == 0xf7 ? 0 : 1); }
  return found;
}
int PatchBank::load(const juce::File& f) {
  juce::MemoryBlock mb;
  if (f.getSize() > 16 * 1024 * 1024 || !f.loadFileAsData(mb)) return 0;
  return loadBytes(mb);
}
juce::MemoryBlock PatchBank::toSysEx() const {
  const uint8_t head[] = {0xf0, 0x40, 0x00, 0x21, 0x00, 0x04, 0x00, 0x00}, end = 0xf7;
  juce::MemoryBlock mb(head, sizeof head);
  for (auto p : patches) { updateChecksum(p); mb.append(p.data(), p.size()); }
  mb.append(&end, 1);
  return mb;
}
}  // namespace k4plug

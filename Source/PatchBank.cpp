#include "PatchBank.h"
#include <juce_cryptography/juce_cryptography.h>

namespace k4plug {
// SysEx layout: F0 40 channel function 00 04 kind number data F7
constexpr int kHeader = 8;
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
  const int size = n - kHeader - (d[n - 1] == 0xf7 ? 1 : 0), number = d[7];
  const bool effectSide = isEffectKind(d);
  // Takes consecutive patches and returns how many bytes that used, or 0 if there are not enough.
  auto take = [size](auto& list, const uint8_t* p, int offset, int& count) {
    const int each = (int) list[0].size(), all = each * (int) list.size();
    if (size < offset + all) return 0;
    for (auto& x : list) { std::copy_n(p + offset, each, x.begin()); offset += each; }
    count += (int) list.size();
    return all;
  };
  auto takeDrums = [&](int offset) {
    if (size < offset + kDrumBytes) return;
    std::copy_n(data + offset, kDrumBytes, drums.begin()); haveDrums = true; found.drums = 1;
  };
  Patch p;
  if (d[3] == oneBlock) {
    if (parseSingle(d, n, p)) { patches[(size_t) number] = p; ++found.singles; }
    else if (!effectSide && number >= 64 && number < 128 && size >= k4::kMultiBytes) { std::copy_n(data, k4::kMultiBytes, multis[(size_t) number - 64].begin()); haveMultis = true; ++found.multis; }
    else if (effectSide && number < 32 && size >= kEffectBytes) { std::copy_n(data, kEffectBytes, effects[(size_t) number].begin()); ++found.effects; }
    else if (effectSide && number == 32) takeDrums(0);
  } else if (d[3] == manyBlocks) {
    if (!effectSide && number == 0) take(patches, data, 0, found.singles);
    else if (!effectSide && number == 64) haveMultis |= take(multis, data, 0, found.multis) > 0;
    else if (effectSide && number == 0) take(effects, data, 0, found.effects);
  } else if (d[3] == everything) {
    int at = take(patches, data, 0, found.singles);
    if (at == 0) return;
    const int m = take(multis, data, at, found.multis);
    if (m == 0) return;
    haveMultis = true; at += m;
    takeDrums(at); at += kDrumBytes;
    // An incomplete dump can cut the last effect short; its checksum tells.
    for (size_t i = 0; i < 32 && size >= at + kEffectBytes; ++i, at += kEffectBytes) {
      EffectPatch e, good;
      std::copy_n(data + at, kEffectBytes, e.begin());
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
bool PatchBank::empty() const {
  const auto init = initPatch(); const auto dry = initEffect();
  return !haveMultis && !haveDrums && std::all_of(patches.begin(), patches.end(), [&](auto& p) { return p == init; })
      && std::all_of(effects.begin(), effects.end(), [&](auto& e) { return e == dry; });
}
static bool hasFactoryNames(const PatchBank& b) {
  juce::MemoryBlock names;
  for (auto& p : b.patches) names.append(p.data(), 10);
  return juce::SHA256(names).toHexString() == "fa603c407fd8ee36ed9ce1e11b724d2c81a0c32b20bfca2e26b6e7c67b40d934";
}
juce::String PatchBank::loadFactory(const juce::File& folder) {
  constexpr juce::int64 largest = 1024 * 1024;               // banks are about 15 KB
  constexpr const char* types = ".syx;.mid;.midi";
  if (!folder.isDirectory()) return {};
  for (const bool deeper : {false, true}) {                  // subfolders only if the folder itself has no bank
    PatchBank best;
    juce::String bestName;
    int bestRank = -1, plain = 0, looked = 0;
    auto consider = [&](const juce::MemoryBlock& mb, const juce::String& name) {
      PatchBank b;
      const auto found = b.loadBytes(mb);
      if (found.singles != 64) return;                       // part of a bank, or several in one file
      const int kind = hasFactoryNames(b) ? 2 : name.containsIgnoreCase("factory") ? 1 : 0;
      plain += kind == 0;
      if (const int rank = kind * 1000 + found.total(); rank > bestRank) { bestRank = rank; best = b; bestName = name; }   // the most complete copy
    };
    for (const auto& entry : juce::RangedDirectoryIterator(folder, deeper, "*", juce::File::findFiles)) {
      if (++looked > 5000) break;
      const auto f = entry.getFile();
      juce::MemoryBlock mb;
      if (f.hasFileExtension(types)) { if (entry.getFileSize() <= largest && f.loadFileAsData(mb)) consider(mb, f.getFileName()); }
      else if (f.hasFileExtension("zip")) {
        juce::ZipFile zip(f);
        for (int i = 0; i < zip.getNumEntries(); ++i) {
          const auto* e = zip.getEntry(i);
          const juce::String name = e->filename.fromLastOccurrenceOf("/", false, false);
          if (e->uncompressedSize > largest || !(name.endsWithIgnoreCase(".syx") || name.endsWithIgnoreCase(".mid") || name.endsWithIgnoreCase(".midi"))) continue;
          if (std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(i)); in) { mb.reset(); in->readIntoMemoryBlock(mb, (juce::pointer_sized_int) largest); consider(mb, name); }
        }
      }
    }
    if (bestRank >= 1000 || plain == 1) { *this = best; return bestName; }
    if (plain > 1) return {};                                // several banks, and no telling which is meant
  }
  return {};
}
juce::MemoryBlock PatchBank::toSysEx() const {
  juce::MemoryBlock mb;
  auto begin = [&](uint8_t function, uint8_t kind, uint8_t number) { const uint8_t head[] = {0xf0, 0x40, 0x00, function, 0x00, 0x04, kind, number}; mb.append(head, sizeof head); };
  auto end = [&] { const uint8_t f7 = 0xf7; mb.append(&f7, 1); };
  auto put = [&](auto list) { for (auto& p : list) { updateChecksum(p); mb.append(p.data(), p.size()); } };
  auto putDrums = [&] { auto d = drums; updateDrumChecksums(d); mb.append(d.data(), d.size()); };
  const bool full = haveMultis && haveDrums;
  begin(full ? everything : manyBlocks, 0, 0); put(patches);
  if (full) { put(multis); putDrums(); }
  else {
    end();
    if (haveMultis) { begin(manyBlocks, 0, 64); put(multis); end(); }
    if (haveDrums) { begin(oneBlock, 1, 32); putDrums(); end(); }
    begin(manyBlocks, 1, 0);
  }
  put(effects);
  end();
  return mb;
}
}  // namespace k4plug

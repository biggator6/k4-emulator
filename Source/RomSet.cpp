#include "RomSet.h"
#include <juce_cryptography/juce_cryptography.h>
#include "k4xd5.h"

namespace k4plug {
namespace {
constexpr int kFirmwareSize = 0x10000, kWaveSize = 0x80000;
enum { program, wave8, waveHigh, waveLow, needed, kp021 = needed, kp020, kinds };   // the XD-5 files are optional
struct Known { const char* sha; int kind; };
const Known known[] = {
    {"976f015f0cf8ebe67fe8f7cc5b43deb5813e805e4676ef978d72fe19e9474e41", program},   // version 1.4
    {"e068ce19d4adfa625cba346d9584ae8ce75a233cde176f0e3ae737ea638977fe", program},   // version 1.3, same sound tables
    {"da8316997ebab7e012fbbfb8870cf09c868f6530276a69f299fdc1704918a532", wave8},
    {"83fb6b4a0c0a2f7e1f565d1dab5ca5811d76cd98cc5f4d78f5141f95c1b7d664", waveHigh},
    {"dfba651ac720f603c63759c7786c1b736117f2cd4e142d00553b3902007e4bf1", waveLow},
    {"d3aef59ce783ada55ef4da46eaa399ac3cff7681181382aaffd13a42e9555598", kp021},   // KP021
    {"1a63dc10efbb088107a94b532019034a595e4d756723aeb717f99b8c0e498662", kp020}};   // KP020, the known faulty read
const char* const names[] = {"firmware 1.3 or 1.4 (64 KB)", "wave ROM 202 (512 KB)", "wave ROM 203 (512 KB)", "wave ROM 204 (512 KB)"};
bool rightSize(juce::int64 n) { return n == kFirmwareSize || n == kWaveSize; }

void searchZip(juce::ZipFile& zip, const std::function<void(const juce::MemoryBlock&)>& consider, int nestedLevels) {
  constexpr juce::int64 largestNestedZip = 32 * 1024 * 1024;
  for (int i = 0; i < zip.getNumEntries(); ++i) {
    const auto* entry = zip.getEntry(i);
    const auto size = entry->uncompressedSize;
    const bool nested = nestedLevels > 0 && entry->filename.endsWithIgnoreCase(".zip") && size <= largestNestedZip;
    if (!nested && !rightSize(size)) continue;
    std::unique_ptr<juce::InputStream> in(zip.createStreamForEntry(i));
    if (!in) continue;
    juce::MemoryBlock mb;
    in->readIntoMemoryBlock(mb, (juce::pointer_sized_int) size);
    if (nested) { juce::MemoryInputStream inner(mb, false); juce::ZipFile innerZip(inner); searchZip(innerZip, consider, nestedLevels - 1); }
    else consider(mb);
  }
}
}  // namespace

std::shared_ptr<const RomSet> RomSet::find(const juce::File& folder, juce::String& message) {
  static std::mutex lock;
  static std::weak_ptr<const RomSet> shared;                 // instances in one host share the 2 MB of samples
  const std::lock_guard<std::mutex> guard(lock);
  if (!folder.isDirectory()) { message = "Choose the folder that holds your K4 ROM files"; return {}; }

  juce::MemoryBlock part[kinds];
  auto consider = [&](const juce::MemoryBlock& mb) {
    if (!rightSize((juce::int64) mb.getSize())) return;
    const auto sha = juce::SHA256(mb).toHexString();
    for (auto& k : known) if (sha == k.sha && part[k.kind].isEmpty()) part[k.kind] = mb;
  };
  int looked = 0;
  for (const auto& entry : juce::RangedDirectoryIterator(folder, true, "*", juce::File::findFiles)) {
    if (++looked > 5000) break;
    const auto f = entry.getFile();
    juce::MemoryBlock mb;
    if (rightSize(entry.getFileSize())) { if (f.loadFileAsData(mb)) consider(mb); }
    else if (f.hasFileExtension("zip")) { juce::ZipFile zip(f); searchZip(zip, consider, 2); }
  }
  juce::StringArray missing;
  for (int i = 0; i < needed; ++i) if (part[i].isEmpty()) missing.add(names[i]);
  if (!missing.isEmpty()) { message = "Not found in that folder: " + missing.joinIntoString(", "); return {}; }
  const bool xd5 = !part[kp021].isEmpty(), low = xd5 && !part[kp020].isEmpty();
  message = xd5 ? "ROMs loaded, with the XD-5 waves" : "ROMs loaded";
  if (auto s = shared.lock(); s && s->hasXd5() == xd5 && s->xd5Low == low) return s;

  auto set = std::make_shared<RomSet>();
  auto bytes = [&](int k) { return static_cast<const uint8_t*>(part[k].getData()); };
  set->firmware.assign(bytes(program), bytes(program) + kFirmwareSize);
  set->waves.r8.resize(kWaveSize); set->waves.r16.resize(kWaveSize);
  for (size_t i = 0; i < kWaveSize; ++i) {
    set->waves.r8[i] = (int8_t) bytes(wave8)[i];
    set->waves.r16[i] = (int16_t) (bytes(waveHigh)[i] << 8 | bytes(waveLow)[i]);
  }
  if (xd5) set->waves.xd5 = k4::xd5::join(bytes(kp021), low ? bytes(kp020) : nullptr, kWaveSize);
  set->xd5Low = low;
  shared = set;
  return set;
}
}  // namespace k4plug

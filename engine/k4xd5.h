// The extra "XD-5" wave set: 83 waves from the wave ROMs of the Kawai XD-5, a drum module that stores its samples as the K4 does.
// The XD-5's own wave list is in its firmware, which this project does not have. The list below was made by examining the samples,
// so the order, loops and tuning are not Kawai's.
#pragma once
#include <array>
#include <cstdint>
#include <vector>
namespace k4::xd5 {
// Single cycles, as a 256-sample page. Pages with kInK4 added are waves that the XD-5 shares with the K4; they are read from the
// K4's own 16-bit ROMs.
constexpr int kInK4 = 0x1000;
constexpr std::array<int, 38> kCycles{
    kInK4 + 0x610, 0x1b5, 0x1b6, 0x1b7, 0x1b8, 0x1b9, 0x1ba, 0x1bb, 0x1bc, 0x1bd,
    0x352, 0x353, 0x354, 0x355, 0x356, 0x357, 0x358, 0x359, 0x35a, 0x35b,
    0x7ec, 0x7ed, 0x7ee, 0x7ef, 0x7f0, 0x7f1, 0x7f2, 0x7f3, 0x7f4, 0x7f5,
    kInK4 + 0x038, kInK4 + 0x088, kInK4 + 0x090, kInK4 + 0x0b8, kInK4 + 0x172, kInK4 + 0x18a, kInK4 + 0x192, kInK4 + 0x1f0};
// Samples. As on the K4, the end sample repeats the one at the loop start. Sounds that die away loop in 16 samples of silence.
struct Sample { int start, loop, end, tune; };                              // tune in 1/64 semitone
constexpr int kSilentLoop = 16;
constexpr std::array<Sample, 45> kSamples{{
    {0x00020, 0x03bf8, 0x03c08, 0}, {0x03e60, 0x06130, 0x06140, 0}, {0x062c0, 0x07f8a, 0x07f9a, 0}, {0x08000, 0x0e968, 0x0e978, 0},
    {0x0ea00, 0x0f304, 0x0f314, 0}, {0x0f380, 0x0f42f, 0x0f4c7, 13}, {0x0f500, 0x0f51a, 0x0f71a, 15}, {0x0f740, 0x0fd7a, 0x0fd8a, 0},
    {0x10020, 0x13308, 0x13318, 0}, {0x13800, 0x13996, 0x139a6, 0}, {0x13a00, 0x13f57, 0x14278, 0}, {0x14800, 0x165d3, 0x165e3, 0},
    {0x17500, 0x17f18, 0x17fc0, -4}, {0x18000, 0x1a445, 0x1a455, 0}, {0x1c000, 0x1e8ab, 0x1e8bb, 0}, {0x20020, 0x24230, 0x24240, 0},
    {0x25800, 0x27792, 0x277a2, 0}, {0x28000, 0x2b19f, 0x2b1af, 0}, {0x2c800, 0x2f08d, 0x2f09d, 0}, {0x2f900, 0x2fe45, 0x2fe55, 0},
    {0x30020, 0x33a36, 0x33a46, 0}, {0x35d00, 0x37334, 0x37344, 0}, {0x38000, 0x3ba6d, 0x3ba7d, 0}, {0x3bb00, 0x3ead8, 0x3eae8, 0},
    {0x3f000, 0x3fe1e, 0x3fe2e, 0}, {0x40020, 0x45019, 0x45029, 0}, {0x45400, 0x47512, 0x47522, 0}, {0x48000, 0x4de51, 0x4de61, 0},
    {0x4e000, 0x4f6da, 0x4f6ea, 0}, {0x4f800, 0x4fbaa, 0x4fbba, 0}, {0x50020, 0x548d7, 0x548e7, 0}, {0x55000, 0x57a33, 0x57a43, 0},
    {0x57c00, 0x57e66, 0x57e76, 0}, {0x58000, 0x5bf44, 0x5bf54, 0}, {0x5c000, 0x5c51c, 0x5c7b5, 0}, {0x5c800, 0x5efd9, 0x5efe9, 0},
    {0x5f300, 0x5fb79, 0x5ff7e, 0}, {0x60020, 0x64b4b, 0x64b5b, 0}, {0x64c00, 0x677a2, 0x677b2, 0}, {0x67900, 0x6cf09, 0x6cf19, 0},
    {0x6e100, 0x6f989, 0x6f999, 0}, {0x70020, 0x75342, 0x75352, 0}, {0x75400, 0x77084, 0x77284, 15}, {0x78000, 0x7bae8, 0x7baf8, 0},
    {0x7c000, 0x7e958, 0x7e968, 0}}};
constexpr int kCount = int(kCycles.size() + kSamples.size());
constexpr int kKeyShift = 376;                                               // in 1/64 semitone: C4 plays at 44.1 kHz, the XD-5's rate

// Joins the two chips. KP021 has the high bytes. The known image of KP020, the low bytes, is a faulty read: it only fits KP021 up to
// kGoodLowBytes. Without it, and after that point, the middle of the range is used, which leaves 8-bit samples.
constexpr size_t kGoodLowBytes = 0x4e00;
inline std::vector<int16_t> join(const uint8_t* high, const uint8_t* low, size_t size) {
  std::vector<int16_t> out(size);
  for (size_t i = 0; i < size; i++) out[i] = int16_t(high[i] << 8 | (low && i < kGoodLowBytes ? low[i] : 0x80));
  for (auto& s : kSamples) if (s.end - s.loop == kSilentLoop) for (int i = s.loop - 7; i <= s.end; i++) out[size_t(i)] = 0;
  return out;
}
}  // namespace k4::xd5

// The K4's effects processor. The firmware image holds a small program for each of the 16 effect types; this file
// interprets those programs, so the reverbs, delays and choruses keep their original structure and settings.
// The instruction set was worked out from the programs themselves. No program or table is included here.
//
// One instruction takes two words of memory A and two of memory B:
//   A[k]   address in delay memory (moves on by one each pass)    A[k+1] a value left there by an earlier instruction
//   B[k]   operation: [15] store, [12] store into B, [11:8] operand kind, [7:4] destination, [3:0] source register
//   B[k+1] coefficient (1.15 fixed point), or for stores the cell of A or B that also receives the value
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace k4 {
struct EffectSettings {                       // as stored in a K4 effect patch
  int type = 0, p1 = 0, p2 = 0, p3 = 0;        // 0-15, 0-7, 0-7, 0-31
  bool operator==(const EffectSettings&) const = default;
};

class EffectChip {
 public:
  static constexpr double kRate = 12e6 / 256;  // 46875 Hz, the rate implied by the tone chip's pitch table
  uint16_t A[256]{}, B[256]{};
  explicit EffectChip(const std::vector<uint8_t>& firmware) : rom(&firmware) { load({}); }

  void load(const EffectSettings& s) {
    const bool sameType = loaded && s.type == now.type;
    now = s; loaded = true;
    const int t = s.type & 15;
    flags = byte(0x8000 + t); size = flags & 4 ? 128 : 256;
    const int prog = word(0x8011 + 4 * t);
    for (int k = 0; k < 256; k++) { A[k] = k < size ? word(prog + 2 * k) : 0; B[k] = k < size ? word(prog + 2 * (size + k)) : 0; }
    for (int q = word(0x8013 + 4 * t); byte(q) != 0xff; q += 4) cell(byte(q), byte(q + 1)) = word(q + 2);
    const int value[3] = {std::clamp(s.p1, 0, 7), std::clamp(s.p2, 0, 7), std::clamp(s.p3, 0, 31)};
    for (int p = 0; p < 3; p++) {
      int list = word(0x8055 + 6 * t + 2 * p);
      const int count = byte(list++), row = word(0x80bb + 6 * t + 2 * p) + 2 * count * value[p];
      for (int j = 0; byte(list) != 0xff; j++, list += 2) cell(byte(list), byte(list + 1)) = word(row + 2 * j);
    }
    openReturns(t);
    if (!sameType) {
      std::fill(std::begin(isHeld), std::end(isHeld), false); std::fill(std::begin(isWeight), std::end(isWeight), false);
      mem.fill(0); std::fill(std::begin(reg), std::end(reg), 0.0); base = 0; half = 0; outL = outR = 0;
    }
  }
  bool twoSends() const { return flags & 0x80; }
  // Send level 0-100 as a gain, from the firmware's table.
  double sendGain(int level) const { const int g = byte(0x8151 + std::clamp(level, 0, 100)); return g ? (g << 8 | 255) / 32768.0 : 0; }

  // One output sample. Programs of full length spread each pass over two samples.
  void process(double send1, double send2, double& left, double& right) {
    if (twoSends()) { reg[14] = send1; reg[15] = send2; } else reg[15] = send1;
    const int from = half * 128;
    for (int k = from; k < from + 128; k += 2) step(k);
    if (size == 128 || half) base = (base + 1) & 0x7fff;
    half = size == 256 ? half ^ 1 : 0;
    left = outL; right = outR;
  }

 private:
  const std::vector<uint8_t>* rom;
  EffectSettings now; bool loaded = false;
  int flags = 0, size = 256, half = 0, base = 0;
  double reg[16]{}, outL = 0, outR = 0;
  std::array<float, 0x8000> mem{};

  int byte(int a) const { return (*rom)[(size_t) ((a + 0x4000) & 0xffff)]; }   // the CPU sees this part of the image at 8000h
  uint16_t word(int a) const { return (uint16_t) (byte(a) | byte(a + 1) << 8); }
  uint16_t& cell(int which, int index) { return (which & 1 ? B : A)[index]; }
  void openReturns(int type);
  static double sat(double x) { return std::clamp(x, -1.0, 32767 / 32768.0); }
  static double q15(uint16_t v) { return (int16_t) v / 32768.0; }

  void step(int k) {
    const int op = B[k], kind = op >> 8 & 15, d = op >> 4 & 15, s = op & 15;
    if (op == 0x0300) return;                                              // no operation
    if (op & 0x8000) {
      const int to = B[k + 1] & 255;
      if (kind == 3) {                                                     // whole numbers: LFO position to delay address
        const double v = reg[s] * 32768, whole = std::floor(v), frac = v - whole;
        if (op & 0x1000) weight(to, d ? frac : 1 - frac);
        else A[to] = (uint16_t) (int) (whole + (d == 8 ? 1 : 0));
        return;
      }
      double v = sat(reg[s]);
      if (d == 10) v = std::fabs(v);                                       // folds the LFO ramp into a triangle
      if (kind == 13) mem[(size_t) ((A[k] + base) & 0x7fff)] = (float) v;
      else if (kind == 10) { if (A[k] == 0x11) outL = v; else if (A[k] == 0x13) outR = v; }
      held[to] = v; isHeld[to] = true;
      return;
    }
    if (kind == 10) return;                                                // reads the inputs, set by process()
    const double coef = isWeight[k + 1] ? weights[k + 1] : q15(B[k + 1]);
    const double x = kind == 13 ? mem[(size_t) ((A[k] + base) & 0x7fff)] : isHeld[k + 1] ? held[k + 1] : q15(A[k + 1]);
    double v = (s ? reg[s] : 0) + x * coef;
    if (kind == 3) v -= 2 * std::floor((v + 1) / 2);                       // LFO arithmetic wraps round
    reg[d] = std::clamp(v, -256.0, 256.0);
  }
  void weight(int to, double v) { weights[to] = v; isWeight[to] = true; }
  double held[256]{}, weights[256]{};
  bool isHeld[256]{}, isWeight[256]{};
};
// The firmware fades these return levels up to full after loading a program.
inline void EffectChip::openReturns(int type) {
  if (type < 4) B[0xf1] = 0x7fff;
  else if (size == 256) B[0xf9] = B[0xfb] = 0x7fff;
  else B[0x79] = B[0x7b] = 0x7fff;
}
}  // namespace k4
namespace k4 {
// Streaming sample rate converter for two signals (windowed sinc, 32 points).
class Resampler {
 public:
  void setup(double ratioInPerOut, double startLag = 0) {
    ratio = ratioInPerOut; pos = -startLag; at = 0; for (auto& h : hist) h.fill(0);
    const double cut = 0.92 * std::min(1.0, 1 / ratio), pi = 3.14159265358979;
    for (int p = 0; p <= kPhases; p++) {
      double sum = 0;
      for (int i = 0; i < kTaps; i++) {
        const double x = i - (kTaps / 2 - 1) - double(p) / kPhases, w = std::fabs(x) < kTaps / 2 ? 0.5 + 0.5 * std::cos(2 * pi * x / kTaps) : 0;
        const double s = x == 0 ? cut : std::sin(pi * cut * x) / (pi * x);
        sum += table[(size_t) p][(size_t) i] = (float) (s * w);
      }
      for (auto& t : table[(size_t) p]) t = (float) (t / sum);
    }
  }
  void push(double a, double b) { at = (at + 1) & (kHistory - 1); hist[0][(size_t) at] = (float) a; hist[1][(size_t) at] = (float) b; pos -= 1; }
  bool ready() const { return pos < 0; }                                   // an output falls before the newest input
  void pull(double& a, double& b) {
    const int lag = std::clamp(int(std::floor(pos)) + 1, 1 + kTaps - kHistory, 0);   // whole inputs behind the newest
    const auto& t = table[(size_t) std::clamp(int((pos + 1 - lag) * kPhases + 0.5), 0, kPhases)];
    double x = 0, y = 0;
    for (int i = 0; i < kTaps; i++) { const auto j = (size_t) ((at + lag - kTaps + 1 + i) & (kHistory - 1)); x += t[(size_t) i] * hist[0][j]; y += t[(size_t) i] * hist[1][j]; }
    a = x; b = y; pos += ratio;
  }
 private:
  static constexpr int kTaps = 32, kHistory = 64, kPhases = 512;
  std::array<std::array<float, kTaps>, kPhases + 1> table{};
  std::array<std::array<float, kHistory>, 2> hist{};
  double ratio = 1, pos = 0; int at = 0;
};

// Submix pan, sends, the effects chip and its return, at the host's sample rate.
class EffectUnit {
 public:
  double chipHeadroom = 0.25;                  // engine level to chip full scale; an estimate, it sets how hard overdrive is hit
  double returnLevel = 1;                      // effect return against the dry sound; an estimate
  EffectUnit(const std::vector<uint8_t>& firmware, double hostRate) : chip(firmware) {
    in.setup(hostRate / EffectChip::kRate); out.setup(EffectChip::kRate / hostRate, 2);
    glide = 1 / (0.01 * hostRate); fadeStep = 1 / (0.08 * hostRate);
  }
  // lanes: pan (0-14, 7 in the middle), send 1 and send 2 (0-100) for each of the eight submixes
  void set(const EffectSettings& s, const uint8_t* lanes) {
    if (!(s == current) || !started) { if (s.type != current.type || !started) fade = 0; chip.load(s); current = s; }
    for (int i = 0; i < 8; i++) {
      auto& g = goal[i];
      const double angle = std::min<int>(lanes[3 * i], 14) / 14.0 * 1.5707963267949;
      g[0] = std::cos(angle) * 1.4142135623731; g[1] = std::sin(angle) * 1.4142135623731;
      g[2] = chip.sendGain(std::min<int>(lanes[3 * i + 1], 100)); g[3] = chip.sendGain(std::min<int>(lanes[3 * i + 2], 100));
      if (!started) std::copy(std::begin(g), std::end(g), std::begin(gain[i]));
    }
    started = true;
  }
  void process(const double* bus, double& left, double& right) {           // one sample of each submix
    double sum[4]{};
    for (int i = 0; i < 8; i++) for (int j = 0; j < 4; j++) { gain[i][j] += (goal[i][j] - gain[i][j]) * glide; sum[j] += bus[i] * gain[i][j]; }
    in.push(sum[2] * chipHeadroom, sum[3] * chipHeadroom);
    while (in.ready()) { double a, b, l, r; in.pull(a, b); chip.process(a, b, l, r); out.push(l, r); }
    double l = 0, r = 0;
    out.pull(l, r);
    fade = std::min(1.0, fade + fadeStep);
    const double wet = fade * returnLevel / chipHeadroom;
    left = sum[0] + l * wet; right = sum[1] + r * wet;
  }
 private:
  EffectChip chip;
  Resampler in, out;

  EffectSettings current; bool started = false;
  double gain[8][4]{}, goal[8][4]{}, glide = 0.01, fadeStep = 0.001, fade = 0;
};
}  // namespace k4

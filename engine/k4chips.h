// Model of the K4 sound chips: 32 wave channels with envelopes, 16 filters.
// Register layout was worked out by watching the original firmware. The filter response and the
// envelope speeds are estimates until they are compared with recordings of a real K4.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace k4 {
struct WaveRoms { std::vector<int8_t> r8; std::vector<int16_t> r16, xd5; };   // 512K samples each; xd5 may be empty

struct ChipTuning {               // everything here is a guess that recordings should replace
  double attackMin = 0.002;       // seconds, fastest attack
  double decayMin = 0.03;         // seconds for a 96 dB fall at the fastest rate
  double rateStep = 20;           // rate codes per doubling of speed
  double cutoffTop = 18000;       // Hz at the highest cutoff word
  double cutoffPerOct = 1248;     // cutoff words per octave
  double q[4] = {0.71, 1.6, 3.5, 8};
};

class Chips {
 public:
  uint16_t osc[32][12]{};         // registers 0..6 and 8, 10, 11 of each wave channel
  uint16_t flt[16][8]{};          // registers of each filter
  double bus[8]{};                // what the last render() sent to each submix
  ChipTuning tune;
  static constexpr int kXd5 = 0x100;   // in register 0: play from the XD-5 set; not a bit of the real chip
  Chips(const WaveRoms& w, double sampleRate) : rom(&w), fs(sampleRate) { retune(); }
  void retune() {
    for (int i = 1; i < 256; i++) rate[i] = std::pow(2, (i - 255) / tune.rateStep);
    rate[0] = 0;
  }
  void gateOsc(int c, bool on) {
    Osc& o = o_[c];
    if (on) { o.pos = 0; o.start = true; o.env = 0; o.stage = 1; } else if (o.stage) o.stage = 3;
    o.gate = on;
  }
  void gateFilter(int f, bool on) { if (on) { f_[f].env = 0; f_[f].stage = 1; } else f_[f].stage = 3; }
  bool active(int c) const { return o_[c].stage != 0; }

  double render() {
    double in[16]{}, prev = 0;
    for (int c = 0; c < 32; c++) {
      double s = o_[c].stage ? runOsc(c) : 0;
      const uint16_t* r = osc[c];
      if (r[2] & 4 && !(c & 1)) { prev = s; continue; }                  // modulator: heard only through its partner
      if ((c & 1) && (osc[c - 1][2] & 4)) s *= 1 + prev;                 // AM depth law is an estimate
      in[(c >> 4) * 8 + (r[0] >> 12 & 7)] += s;
    }
    double out[16], mix = 0;
    std::fill(std::begin(bus), std::end(bus), 0.0);
    for (int f = 0; f < 16; f++) {
      uint16_t m = flt[f][4];
      double x = in[f];
      if (m & 0x100) x += out[(f & 8) | (m >> 4 & 7)];                   // second filter in series
      if (x == 0 && f_[f].quiet()) { out[f] = 0; if (f_[f].stage) filterEnv(f); f_[f].sleep(); continue; }  // nothing sounding: save the work
      out[f] = runFlt(f, x);
      if (!(m & 8)) { mix += out[f]; bus[m & 7] += out[f]; }
    }
    return mix;
  }

 private:
  struct Osc { double pos = 0, env = 0; int stage = 0; bool gate = false, start = false; } o_[32];
  struct Flt { double env = 0, cut = 0, a = 0, b = 0, c = 0, d = 0; int stage = 0;
    double lastCut = -1, g = 0;
    bool quiet() const { return std::fabs(a) + std::fabs(b) + std::fabs(c) + std::fabs(d) < 1e-7; }
    void sleep() { a = b = c = d = 0; asleep = true; } bool asleep = true; } f_[16];
  const WaveRoms* rom;
  double fs, rate[256];

  static double level(int v) { return std::ldexp((v & 0xfff) / 4096.0, (v >> 12) - 15); }
  double fall(int code) const { return std::exp(-11.05 * rate[code] / (tune.decayMin * fs)); }

  double runOsc(int c) {
    Osc& o = o_[c];
    const uint16_t* r = osc[c];
    double peak = level(r[4]), sus = peak > 0 ? std::min(1.0, level(r[5]) / peak) : 0;
    if (o.stage == 1) { if ((o.env += rate[r[2] >> 8] / (tune.attackMin * fs)) >= 1) { o.env = 1; o.stage = 2; } }
    else if (o.stage == 2) { if (o.env > sus) o.env = std::max(sus, o.env * fall(r[3] >> 8)); }
    else if ((o.env *= fall(r[3] & 255)) < 2e-5) { o.stage = 0; return 0; }
    const double step = std::ldexp((r[1] & 0xfff) / 4096.0, (r[1] >> 12) - 9) * 187500 / fs;
    const long bank = (r[0] & 7L) << 16;
    const bool eight = r[0] & 0x800, xd = r[0] & kXd5;
    if (xd && rom->xd5.empty()) return 0;
    auto smp = [&](long a) { a = (a | 0) & 0x7ffff; return xd ? rom->xd5[a] / 32768.0 : eight ? rom->r8[a] / 128.0 : rom->r16[a] / 32768.0; };
    double s;
    if (r[2] & 2) {                                                       // cyclic: half a cycle, then its mirror image
      if (o.start) { o.pos = 0; o.start = false; }
      long b = bank + r[8];
      auto at = [&](int j) { j &= 511; return j < 256 ? smp(b + j) : j == 256 ? 0.0 : -smp(b + 512 - j); };
      int i = int(o.pos); double f = o.pos - i;
      s = at(i) * (1 - f) + at(i + 1) * f;
      for (o.pos += step; o.pos >= 512;) o.pos -= 512;
    } else {                                                              // sampled: the end sample repeats the loop start
      const int d = r[2] & 16 ? -1 : 1;
      const double lp = r[10], en = r[11], len = std::max(1.0, std::fabs(en - lp));
      if (o.start) { o.pos = r[8]; o.start = false; }
      long i = d < 0 ? long(std::ceil(o.pos)) : long(std::floor(o.pos)), n = i + d;
      double f = std::fabs(o.pos - i);
      if ((n - en) * d >= 0) n -= d * long(len);
      s = smp(bank + i) * (1 - f) + smp(bank + n) * f;
      for (o.pos += d * step; (o.pos - en) * d >= 0;) o.pos -= d * len;
    }
    return s * o.env * peak * level(r[6]);
  }
  void filterEnv(int n) {
    Flt& f = f_[n];
    const uint16_t* r = flt[n];
    if (f.stage == 1) { if ((f.env += rate[r[0] >> 7 & 255] / (tune.attackMin * fs)) >= 1) { f.env = 1; f.stage = 2; } }
    else if (f.stage) { double t = f.stage == 2 ? int16_t(r[3]) / 8128.0 : 0; f.env = t + (f.env - t) * fall(r[1] >> 7 & 255); }
  }
  double runFlt(int n, double x) {
    filterEnv(n);
    Flt& f = f_[n];
    const uint16_t* r = flt[n];
    double c = std::clamp(r[7] + f.env * int16_t(r[6]) / 32640.0 * 8128, 0.0, 8191.0);
    if (f.asleep) { f.asleep = false; f.cut = c; } else f.cut += (c - f.cut) * 0.02;
    if (std::fabs(f.cut - f.lastCut) > 0.05) {                            // under a thousandth of a semitone
      f.lastCut = f.cut;
      const double hz = std::min(0.45 * fs, tune.cutoffTop * std::pow(2, (f.cut - 8128) / tune.cutoffPerOct));
      f.g = std::tan(3.14159265358979 * hz / fs);
    }
    const double g = f.g;
    auto lp = [&](double in, double& a, double& b, double k) {
      double h = (in - (k + g) * a - b) / (1 + k * g + g * g), bp = g * h + a; a = g * h + bp;
      double lo = g * bp + b; b = g * bp + lo; return lo; };
    return lp(lp(x, f.a, f.b, 1.41), f.c, f.d, 1 / tune.q[r[4] >> 10 & 3]);
  }
};
}  // namespace k4

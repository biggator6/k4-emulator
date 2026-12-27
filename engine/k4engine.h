// Kawai K4 sound engine. It turns patches, multis, drum settings and MIDI events into sound-chip settings by itself.
// The response curves are read at run time from a K4 firmware image that the user supplies; none are in this file.
#pragma once
#include <array>
#include <cstring>
#include "k4chips.h"
#include "k4xd5.h"
namespace k4 {
constexpr int kPatchBytes = 131;

// Wave numbers: 0-255 are the K4's (96 single cycles, 160 samples), then come those of the XD-5 set. In patches and drums a second
// bit next to the wave's top bit selects the XD-5 set; a K4 always leaves it 0.
constexpr int kK4Cycles = 96, kK4Waves = 256, kAllWaves = kK4Waves + xd5::kCount;
constexpr bool isXd5(int wave) { return wave >= kK4Waves; }
constexpr bool isCycle(int wave) { return isXd5(wave) ? wave - kK4Waves < int(xd5::kCycles.size()) : wave < kK4Cycles; }
constexpr int waveNumber(int high, int low) { const int w = (high & 1) << 7 | (low & 127); return high & 2 ? kK4Waves + std::min(w, xd5::kCount - 1) : w; }
constexpr const xd5::Sample& xd5Sample(int wave) { return xd5::kSamples[size_t(wave - kK4Waves) - xd5::kCycles.size()]; }
constexpr int xd5Page(int wave) { return xd5::kCycles[size_t(wave - kK4Waves)]; }

// Read access to the firmware's tables, and the arithmetic that goes with them.
struct Curves {
  const std::vector<uint8_t>* rom = nullptr;
  int T(int a) const { return (*rom)[a & 0xffff]; }
  int W(int a) const { return T(a) | T(a + 1) << 8; }
  static int hi(int a, int b) { return 2 * a * b >> 8 & 255; }
  static int sg(int p) { return p - 50; }                                  // -50..+50 patch values
  int curve(int table, int p) const { int x = sg(p), m = T(table + std::abs(x)); return x < 0 ? -m : m; }
  static int full(int v) { return v >= 127 ? 128 : v; }
  static int shr(int v, int n) { return v < 0 ? -((-v) >> n) : v >> n; }
  static int scaleLevel(int amount, int v) {                               // 127 = no change
    int m = std::abs(amount), x = amount < 0 ? v : 127 - v; return 127 - (2 * m * x >> 8 & 255); }
  static int timeMod(int amount, int v) { int m = std::abs(amount) * v >> 8; return amount < 0 ? m : -m; }
  int levelWord(int v) const { return W(0xa9e4 + 2 * std::clamp(v, 0, 127)); }
  // Which sample zone a sampled wave uses at a pitch: the numbers the chip needs, and the zone's key.
  struct Zone { int type, bank, start, loop, end, key; };
  Zone zone(int pcm, int p) const {
    int a = W(0xbbda + 2 * pcm), type = T(a++), key = p >> 6, z = 0, k = T(a++), hit = k;
    if (key >= k) for (;;) { k = T(a++); if (key < k) break; hit = k; z++; }
    while (k != 0xff) k = T(a++);
    a += 6 * z;
    int st = W(a); return {type, st >> 12, st << 4 & 0xffff, W(a + 2), W(a + 4), hit | (type & 64 ? 128 : 0)};
  }
};

// A picture of wave 0-255: the lowest and highest value in each of `points` steps, one cycle or the whole sample.
inline std::vector<std::pair<float, float>> waveShape(const std::vector<uint8_t>& firmware, const WaveRoms& w, int wave, int points) {
  Curves t; t.rom = &firmware;
  std::vector<std::pair<float, float>> out((size_t) points);
  const bool fromXd5 = isXd5(wave) && !(isCycle(wave) && xd5Page(wave) & xd5::kInK4);
  auto sample = [&w, fromXd5](long a, bool eight) { a &= 0x7ffff; return fromXd5 ? w.xd5[(size_t) a] / 32768.0f : eight ? w.r8[(size_t) a] / 128.0f : w.r16[(size_t) a] / 32768.0f; };
  float peak = 0.01f;
  const bool xd = isXd5(wave), shared = xd && isCycle(wave) && xd5Page(wave) & xd5::kInK4;
  if (xd && !shared && w.xd5.empty()) return {};
  if (isCycle(wave)) {
    const int a = 0xb9ba + 3 * (xd ? 0 : wave);
    const long base = xd ? (xd5Page(wave) & 0x7ffL) << 8 : (t.T(a + 1) & 7L) << 16 | long(t.T(a + 2) + 1) << 8;
    const bool eight = !xd && t.T(a) & 8;
    for (int i = 0; i < points; i++) {
      const int j = i * 512 / points;
      const float x = j < 256 ? sample(base + j, eight) : j == 256 ? 0 : -sample(base + 512 - j, eight);
      out[(size_t) i] = {x, x}; peak = std::max(peak, std::fabs(x));
    }
  } else {
    const auto z = xd ? Curves::Zone{0, 0, xd5Sample(wave).start, xd5Sample(wave).loop, xd5Sample(wave).end, 0} : t.zone(wave - kK4Cycles, 0xf00);
    const long bank = (z.bank & 7L) << 16, length = std::max(1, std::abs(z.end - z.start)), dir = z.end < z.start ? -1 : 1;
    for (int i = 0; i < points; i++) {
      float lo = 1, hi = -1;
      const long from = length * i / points, to = std::max(from + 1, length * (i + 1) / points);
      for (long j = from; j < to; j += std::max(1L, (to - from) / 64)) { const float x = sample(bank + z.start + dir * j, z.type & 8); lo = std::min(lo, x); hi = std::max(hi, x); }
      out[(size_t) i] = {lo, hi}; peak = std::max({peak, -lo, hi});
    }
  }
  for (auto& p : out) { p.first /= peak; p.second /= peak; }
  return out;
}

// How a part is used: the settings of one multi section. The defaults play a single patch by itself.
struct PartSetup {
  bool on = true, inMulti = false;
  int transpose = 0, tune = 50;                                            // semitones; 0-100 with 50 in the middle
  int level = 100, volume = 100, submix = -1;                              // section level, multi volume; submix -1 takes the patch's own
};

// One patch being played: its settings in the engine's units, its controllers and its LFOs.
struct Part : Curves {
  struct Src { int wave, coarse, track, fixed, fine, press, vib, velCurve, ksCurve, level, attack, decay, sustain, release,
      velLevel, prsLevel, ksLevel, attVel, relVel, ks, delay, pressLevel; };
  struct Fil { int cutoff, res, lfo, velCut, prsCut, ksCut, depth, depthVel, attack, decay, sustain, release, attVel, relVel, ks; };
  struct Lfo { int phase = 0, inc = 0, ramp = 0, rampInc = 0, out = 0x80, seed = 0xACE1; bool delayOn = false, full = true, wrapped = false; };
  std::array<uint8_t, kPatchBytes> patch{};
  PartSetup setup;
  Src src[4]{}; Fil fil[2]{};
  int bendRaw = 0x80, wheelRaw = 0, pressRaw = 0, volRaw = 127, volPatch = 0, section = 0;
  Lfo vibLfo, filLfo; int bendPhase = 0, bendInc = 0, bendDepth = 0; bool bending = false;

  bool twinMode() const { return patch[13] & 1; }
  bool doubleMode() const { return patch[13] & 2; }
  bool pairs() const { return patch[13] & 3; }
  bool soloMode() const { return (patch[13] >> 2 & 3) >= 2; }
  int shapeVib() const { return patch[14] >> 4 & 3; }
  int shapeFil() const { return patch[24] & 3; }
  int submix() const { return setup.submix < 0 ? patch[12] & 7 : setup.submix; }
  int level(int source) const { const int l = hi(T(0xac30 + source), volPatch); return std::min(127, setup.inMulti ? hi(section, l) : l); }

  void buildPart() {
    const auto& p = patch;
    volPatch = T(0xabcb + (p[10] & 127)); section = hi(T(0xac30 + setup.level), T(0xabcb + setup.volume));
    for (int i = 0; i < 4; i++) {
      Src& s = src[i];
      s.wave = waveNumber(p[34 + i], p[38 + i]);
      s.ksCurve = p[34 + i] >> 4 & 7; s.velCurve = p[54 + i] >> 2 & 7; s.press = p[54 + i] & 1; s.vib = p[54 + i] >> 1 & 1;
      s.track = p[42 + i] >> 6 & 1; s.coarse = ((p[42 + i] & 63) << 6) - 0x600 + (setup.transpose << 6); s.fixed = ((p[46 + i] + 12) & 127) << 6;
      s.fine = curve(0xadf9, p[50 + i]) + setup.tune - 50;
      s.level = p[14] >> i & 1 ? 0 : p[58 + i];
      s.attack = p[62 + i]; s.decay = p[66 + i]; s.sustain = T(0xacc8 + p[70 + i]); s.release = p[74 + i];
      s.velLevel = curve(0xac95, p[78 + i]); s.prsLevel = curve(0xac95, p[82 + i]); s.ksLevel = curve(0xac95, p[86 + i]);
      s.attVel = curve(0xad2d, p[90 + i]); s.relVel = curve(0xad2d, p[94 + i]); s.ks = curve(0xad2d, p[98 + i]);
      s.delay = W(0x9c10 + 2 * p[30 + i]); s.pressLevel = 0;
    }
    for (int j = 0; j < 2; j++) {
      Fil& f = fil[j];
      const int k = twinMode() ? j : 0;                                    // only twin patches use the second filter's settings
      auto P = [&](int base) { return p[base + k]; };
      const int r = P(104) & 7;
      if (doubleMode() && !twinMode()) f.res = j ? r / 2 : (r + 1) / 2;    // resonance is split over two filters in series
      else f.res = r >> 1;
      f.lfo = P(104) >> 3 & 1;
      f.cutoff = T(0xafc4 + P(102)) << 6;
      f.velCut = curve(0xb029, P(106)); f.prsCut = curve(0xb029, P(108)); f.ksCut = curve(0xb029, P(110));
      int d = (P(112) >> 1) * 5 - 125; f.depth = d ? int8_t(d - 2) : 0; f.depthVel = sg(P(114));
      f.attack = P(116); f.decay = P(118); f.sustain = sg(P(120)); f.release = P(122);
      f.attVel = curve(0xad2d, P(124)); f.relVel = curve(0xad2d, P(126)); f.ks = curve(0xad2d, P(128));
    }
    vibLfo.inc = W(0x9a7c + 2 * p[16]) << 2 & 0xffff;
    filLfo.inc = W(0x9b46 + 2 * p[25]) << 1 & 0xffff;
    controls();
  }

  // ---- modulation shared by the voices of a part --------------------------------------------------------------------------------
  void controls() {
    const int pr = pressRaw;
    for (auto& s : src) {
      int v = scaleLevel(s.prsLevel, pr) + 2;
      s.pressLevel = 2 * v * volRaw >> 8 & 255;
    }
  }
  int wheelMode() const { return patch[15] >> 4 & 3; }
  int bendWords() const { int b = bendRaw - 128, m = full(std::abs(b)) * ((patch[15] & 15) << 3) >> 4; return b < 0 ? -m : m; }
  int pressBend() const { int d = curve(0xad60, patch[29]), m = std::abs(d) * full(pressRaw) >> 4; return d < 0 ? -m : m; }
  int vibratoWords() const {
    if (bending) return shr((bendDepth < 0 ? -1 : 1) * (std::abs(bendDepth) * ((255 - (bendPhase >> 8)) >> 1)), 4);
    int d = sg(patch[23]), pd = sg(patch[22]);
    int pv = 2 * std::abs(pd) * full(pressRaw) >> 8; if (pd < 0) pv = -pv;
    int wv = 0;
    if (!(wheelMode() & 3)) { int w = sg(patch[17]); wv = 2 * std::abs(w) * full(wheelRaw) >> 8; if (w < 0) wv = -wv; }
    int depth = std::clamp(std::abs(d) + pv + wv, 0, 50), x = vibLfo.out - 128;
    int m = full(std::abs(x)) * W(0xad93 + 2 * depth) >> 8;
    return x < 0 ? -m : m;
  }
  int filterLfo() const {
    int pd = curve(0xb029, patch[28]), pv = 2 * std::abs(pd) * full(pressRaw) >> 8; if (pd < 0) pv = -pv;
    int wv = 0;
    if (wheelMode() == 1) { int w = curve(0xb029, patch[17]); wv = 2 * std::abs(w) * full(wheelRaw) >> 8; if (w < 0) wv = -wv; }
    int depth = std::clamp(std::clamp(pv + wv, -96, 96) + std::abs(curve(0xb029, patch[27])), 0, 96), x = filLfo.out - 128;
    int m = std::min(127, std::abs(x)) * depth >> 3;
    return x < 0 ? -m : m;
  }
  int wheelCutoff() const {
    if (!(wheelMode() & 2)) return 0;
    int w = curve(0xb029, patch[17]), m = std::abs(w) * full(wheelRaw) >> 2; return w < 0 ? -m : m;
  }

  void startLfos(int curveVel, int ks0) {
    int a = 64 - ks0, k = sg(patch[20]);
    int adj = (2 * std::abs(a) << 8) * (std::abs(k) * 5) >> 16;
    int mul = (a < 0) != (k < 0) ? 256 + adj : 256 - adj;
    int t = int((int64_t(W(0x9cda + 2 * patch[18])) * mul >> 8 & 0xffff) >> 2);
    bendInc = t ? 0xffff / t : 0; vibLfo.rampInc = bendInc >> 1;
    bending = vibLfo.rampInc != 0; bendPhase = 0;
    if (bending) { vibLfo.phase = vibLfo.ramp = 0; vibLfo.full = false; vibLfo.out = 0x80; } else vibLfo.full = true;
    int dv = curve(0xad60, patch[21]), v = full(curveVel & 127); if (dv < 0) v = 128 - v;
    int dep = curve(0xad60, patch[19]), m = std::min(96, std::abs(dep) + (2 * std::abs(dv) * v >> 8));
    bendDepth = dep < 0 ? -m : m;
    int fd = W(0x9c10 + 2 * patch[26]) >> 2;
    filLfo.rampInc = fd ? 0xffff / fd : 0; filLfo.delayOn = filLfo.rampInc != 0;
    if (filLfo.delayOn) { filLfo.phase = filLfo.ramp = 0; filLfo.full = false; filLfo.out = 0x80; } else filLfo.full = true;
    filLfo.wrapped = vibLfo.wrapped = false; filDelay = 0;
  }
  int filDelay = 0;
  void shape(Lfo& l, int kind, bool neg) {
    int x = l.phase >> 8, w;
    if (kind == 0) { w = T(0xbada + x); if (neg) w ^= 255; }
    else if (kind == 1) w = ((neg ? x ^ 255 : x) + 128) & 255;
    else if (kind == 2) w = neg ? (x & 128 ? 0 : 128) : (x & 128 ? 255 : 128);
    else { if (!l.wrapped) return; l.wrapped = false;
      int bit = (l.seed >> 2 ^ l.seed) & 1; l.seed = l.seed >> 1 | bit << 15; w = l.seed & 255; if (neg) w = ((w ^ 255) + 128) & 255; }
    if (!l.full) { int r = l.ramp >> 8; w = std::min(255, (r * w >> 8) + ((255 - r) >> 1)); }
    l.out = w;
  }
  static void advance(Lfo& l) {
    if ((l.phase += l.inc) > 0xffff) { l.phase &= 0xffff; l.wrapped = true; }
    if (!l.full && (l.ramp += l.rampInc) > 0xffff) { l.ramp = 0xffff; l.full = true; }
  }
  void tick() {
    if (bending) { if ((bendPhase += bendInc) > 0xffff) { bending = false; bendPhase = 0; } } else advance(vibLfo);
    if (filLfo.delayOn) { if ((filDelay += filLfo.rampInc * 2) > 0xffff) filLfo.delayOn = false; } else advance(filLfo);
    if (!bending) shape(vibLfo, shapeVib(), patch[23] < 50);
    if (!filLfo.delayOn) shape(filLfo, shapeFil(), patch[27] < 50);
  }
};

class Engine : private Curves {
 public:
  static constexpr int kPatchBytes = k4::kPatchBytes, kParts = 8, kDrumBytes = 682, kFirstDrum = 36, kDrums = 61;
  Chips chips;
  double tick = 0.003;             // seconds between envelope/LFO ticks (from the firmware's timer setting)
  Engine(const std::vector<uint8_t>& firmware, const WaveRoms& w, double sampleRate) : chips(w, sampleRate), fs(sampleRate) {
    rom = &firmware;
    static const uint8_t init[kPatchBytes]{};
    for (auto& P : part) { P.rom = rom; P.setup.on = &P == part; std::memcpy(P.patch.data(), init, kPatchBytes); P.buildPart(); }
  }
  // The part number is 0 for a single patch and the section number, 0-7, in a multi.
  void setPatch(const uint8_t* p, int k = 0) { allOff(k); editPatch(p, k); }
  // Changes the patch while notes sound, as when a control is moved. Filter settings follow at once,
  // most other settings from the next note.
  void editPatch(const uint8_t* p, int k = 0) { std::memcpy(part[k].patch.data(), p, kPatchBytes); part[k].buildPart(); update(k); }
  void setSetup(const PartSetup& s, int k) { if (!s.on) allOff(k); part[k].setup = s; part[k].buildPart(); update(k); }
  void setDrums(const uint8_t* d) { std::memcpy(drums.data(), d, kDrumBytes); drumVolume = std::min<int>(drums[1], 100); }
  void bend(int msb, int lsb, int k = 0) { part[k].bendRaw = std::clamp(msb * 2 + (lsb >> 6), 0, 255); update(k); }
  void wheel(int v, int k = 0) { part[k].wheelRaw = v & 127; update(k); }
  void pressure(int v, int k = 0) { part[k].pressRaw = v & 127; update(k); }
  void volume(int v, int k = 0) { part[k].volRaw = v & 127; update(k); }
  void setDrumVolume(int v) { drumVolume = std::clamp(v, 0, 127); }        // volume messages replace the stored drum volume until it is set again

  void noteOn(int note, int vel, int k = 0) {
    if (!vel) return noteOff(note, k);
    const Part& P = part[k];
    note = std::clamp(note, 0, 127);
    const bool first = !anyHeld(k);
    if (P.soloMode() && !first) allOff(k);
    const int n = P.pairs() ? 2 : 1, slot = allocate(n);
    for (int j = 0; j < n; j++) {
      Voice& v = voice[slot + j];
      v = Voice{}; v.part = k; v.pair = j; v.paired = n == 2; v.note = note; v.held = true; v.age = ++clock;
      for (int s = 0; s < 2; s++) {
        const Part::Src& q = P.src[2 * j + s];
        v.vel[s] = T(0x987c + q.velCurve * 64 + (vel >> 1)) & 127;
        v.ks[s] = T(0x9fe4 + q.ksCurve * 128 + note);
        v.delay[s] = q.delay; v.on[s] = !q.delay;
      }
      v.fvel = v.vel[0]; v.fks = v.ks[0];
    }
    if (n == 2 && P.doubleMode()) { voice[slot + 1].fvel = voice[slot].fvel; voice[slot + 1].fks = voice[slot].fks; }
    if (first) part[k].startLfos(vel, voice[slot].ks[0]);
    startVoice(slot);
    if (n == 2) { voice[slot + 1].lag = std::max(1, int(kLayerLag * fs)); lagging = true; }  // the CPU reaches the second layer slightly later
  }
  void noteOff(int note, int k = 0) { for (int v = 0; v < 16; v++) if (mine(v, k) && voice[v].note == note) release(v); }
  void allOff(int k) { for (int v = 0; v < 16; v++) if (mine(v, k)) release(v); }
  void allOff() { for (int v = 0; v < 16; v++) if (voice[v].held) release(v); }

  void drumOn(int note, int vel) {
    if (note < kFirstDrum || note >= kFirstDrum + kDrums) return;
    if (!vel) return drumOff(note);
    const uint8_t* d = &drums[size_t(11 + 11 * (note - kFirstDrum))];
    const int v = allocate(1);
    Voice& q = voice[v];
    q = Voice{}; q.drum = true; q.note = note; q.held = true; q.age = ++clock; q.on[0] = q.on[1] = true;
    const int depth = curve(0xac95, std::min<int>(drums[2], 100)), curved = T(0x987c + (vel >> 1)) & 127;
    const int byVel = 127 - hi(std::abs(depth), depth < 0 ? curved : 127 - curved);
    for (int s = 0; s < 2; s++) {
      const int wave = waveNumber(d[s], d[2 + s]), t = int(d[6 + s]) - 50;
      int p = 0xf00 + 16 * t + (t < 0 ? 15 : 0);
      while (p < 0) p += 768;
      uint16_t* r = chips.osc[2 * v + s];
      const int type = startWave(v, s, wave, p), decay = T(0xaae6 + std::min<int>(d[4 + s], 100));
      r[0] = v % 8 << 12 | (type & 8) << 8 | r[0];
      r[2] = 0xff00 | (type & 0x12); r[3] = decay << 8 | decay;
      r[4] = 0xff00; r[5] = 0;
      r[6] = levelWord(hi(byVel, hi(T(0xabcb + drumVolume), T(0xac30 + (d[8 + s] & 127)))));
      chips.gateOsc(2 * v + s, true);
    }
    uint16_t* f = chips.flt[v];                                            // drums leave the filter open
    f[0] = 0x7f80; f[1] = 0x3f00; f[3] = f[6] = 0; f[7] = 0x1fff; q.cut = q.target = 0x1fff;
    f[4] = uint16_t(0x2000 | (v & 7) << 5 | (v >> 3) << 4 | (d[0] >> 4 & 7));
    chips.gateFilter(v, true);
  }
  void drumOff(int note) { for (int v = 0; v < 16; v++) if (voice[v].held && voice[v].drum && voice[v].note == note) release(v); }

  // Returns the sum of the eight submixes; chips.bus holds each of them.
  double render() {
    if ((tickPos += 1 / (tick * fs)) >= 1) { tickPos -= 1; onTick(); }
    if (lagging) { lagging = false; for (int v = 0; v < 16; v++) if (voice[v].lag) { if (--voice[v].lag == 0) startVoice(v); else lagging = true; } }
    return chips.render();
  }

 private:
  using Src = Part::Src; using Fil = Part::Fil;
  struct Voice { bool held = false, drum = false, paired = false; int part = 0, pair = 0, note = 0, vel[2]{}, ks[2]{}, fvel = 0, fks = 0, delay[2]{}, lag = 0; bool on[2]{};
      int cut = 0, target = 0, step = 0; int64_t age = 0; };
  double fs, tickPos = 0;
  int64_t clock = 0;
  int tickNo = 0, drumVolume = 0;
  Part part[kParts];
  std::array<uint8_t, kDrumBytes> drums{};
  Voice voice[16];
  static constexpr double kLayerLag = 0.0005;  // measured in the emulator, whose instruction timing is approximate
  bool lagging = false;

  bool mine(int v, int k) const { return voice[v].held && !voice[v].drum && voice[v].part == k; }
  bool anyHeld(int k) const { for (int v = 0; v < 16; v++) if (mine(v, k)) return true; return false; }
  void update(int k) {
    part[k].controls();
    for (int v = 0; v < 16; v++) if (mine(v, k)) for (int s = 0; s < 2; s++) if (voice[v].on[s]) sendLevels(v, s);
  }

  void onTick() {
    for (int v = 0; v < 16; v++) {
      Voice& q = voice[v];
      for (int s = 0; s < 2; s++) if (q.held && !q.lag && q.delay[s] && --q.delay[s] == 0) { q.on[s] = true; startSource(v, s); if (s == 0) startFilter(v); }
      if (q.step) { q.cut += q.step; if ((q.step > 0) == (q.cut >= q.target)) { q.cut = q.target; q.step = 0; } chips.flt[v][7] = q.cut; }
    }
    if (++tickNo & 3) return;
    for (auto& P : part) if (P.setup.on) P.tick();
    for (int v = 0; v < 16; v++) {
      Voice& q = voice[v];
      if (q.drum) continue;
      for (int s = 0; s < 2; s++) if (chips.active(2 * v + s)) chips.osc[2 * v + s][1] = pitchWord(v, s);
      q.target = cutoffWord(v);
      int d = q.target - q.cut, m = std::abs(d), n = m > 255 ? 5 : T(0xbd32 + (m >> 3));
      q.step = d < 0 ? -(m >> n) : m >> n;
    }
  }

  // ---- voices -------------------------------------------------------------------------------------------
  int allocate(int n) {
    int best = 0; int64_t score = -1;
    for (int v = 0; v + n <= 16; v += n) {
      bool held = false, ringing = false; int64_t age = 0;
      for (int k = 0; k < n; k++) { held |= voice[v + k].held; ringing |= chips.active(2 * (v + k)) || chips.active(2 * (v + k) + 1); age = std::max(age, voice[v + k].age); }
      int64_t sc = (held ? 0 : ringing ? int64_t(1) << 40 : int64_t(2) << 40) + (int64_t(1) << 39) - age;
      if (sc > score) { score = sc; best = v; }
    }
    if (n == 1) {                                                          // taking one voice of a two-voice note ends that note
      const int other = best ^ 1;
      if (voice[best].paired && voice[other].paired && voice[other].held && voice[best].note == voice[other].note) release(other);
    }
    return best;
  }
  int pitchIndex(int v, int s) const {
    const Voice& q = voice[v]; const Part& P = part[q.part]; const Src& c = P.src[2 * q.pair + s];
    int p = (c.track ? c.coarse + (q.note << 6) : c.fixed) + c.fine + P.bendWords();
    if (c.vib) p += P.vibratoWords();
    if (c.press) p += P.pressBend();
    p += 1;                                                                // the firmware adds 9001h, not 9000h
    while (p >= 0x25c0) p -= 768;
    while (p < 0) p += 768;
    return p;
  }
  int pitchWord(int v, int s) const { return waveWord(part[voice[v].part].src[2 * voice[v].pair + s].wave, pitchIndex(v, s), zones[v][s]); }
  int waveWord(int wave, int p, int key) const {
    if (!isCycle(wave)) return pcmPitch(isXd5(wave) ? std::max(0, p + xd5::kKeyShift + xd5Sample(wave).tune) : p, key);
    int o = p / 768, i = p % 768 + 0x4c; if (i >= 768) i -= 768;
    int w = W(0xa3e4 + 2 * i) - 0x2000; if (i < 0x4c) w += 0x1000;
    return (w + (o << 12)) & 0xffff;
  }
  int pcmPitch(int p, int key) const {
    int o = key >> 7, k = key & 127;
    p += int16_t(W(0xbd1a + 2 * (k % 12))); if (p < 0) p += 768;
    for (k <<= 6; p < k; o--) p += 768;
    p -= k;
    return (W(0xa3e4 + 2 * (p % 768)) + ((o + p / 768) << 12)) & 0xffff;
  }
  int zones[16][2]{};

  void startVoice(int v) {
    Voice& q = voice[v];
    for (int s = 0; s < 2; s++) { chips.osc[2 * v + s][4] = chips.osc[2 * v + s][5] = 0; if (q.on[s]) startSource(v, s); }
    startFilter(v);  // always at note-on, even if both sources are delayed
  }
  void sendLevels(int v, int s) {
    const Voice& q = voice[v]; const Part& P = part[q.part]; const Src& c = P.src[2 * q.pair + s];
    int a = scaleLevel(c.velLevel, q.vel[s]), b = scaleLevel(c.ksLevel, q.ks[s]);
    int l = 2 * ((2 * a * b >> 8) & 255) * c.pressLevel >> 8 & 255;
    uint16_t* r = chips.osc[2 * v + s];
    r[4] = levelWord(l); r[5] = levelWord(2 * c.sustain * l >> 8);
    r[6] = levelWord(P.level(c.level));
  }
  // Sets pitch, start, loop and end, leaves the ROM bank in register 0 and returns the wave's type.
  int startWave(int v, int s, int wave, int p) {
    uint16_t* r = chips.osc[2 * v + s];
    int type;
    if (isXd5(wave) && isCycle(wave)) {                                    // one table for all octaves
      const int page = xd5Page(wave);
      type = 2; r[0] = uint16_t((page >> 8 & 7) | (page & xd5::kInK4 ? 0 : Chips::kXd5)); r[8] = r[10] = uint16_t((page & 255) << 8); r[11] = r[8] + 256;
    } else if (isXd5(wave)) {
      const auto& x = xd5Sample(wave);
      type = 0; r[0] = uint16_t(x.start >> 16 | Chips::kXd5); r[8] = uint16_t(x.start); r[10] = uint16_t(x.loop); r[11] = uint16_t(x.end); zones[v][s] = 60 | 128;
    } else if (wave < kK4Cycles) {
      const int a = 0xb9ba + 3 * wave, o = std::clamp(p / 768 - 1, 0, 7);
      type = T(a); r[0] = T(a + 1); r[8] = r[10] = (T(a + 2) + o) << 8; r[11] = r[8] + 256;
    } else {
      const Zone z = zone(wave - kK4Cycles, p);
      type = z.type; r[0] = z.bank; r[8] = z.start; r[10] = z.loop; r[11] = z.end; zones[v][s] = z.key;
    }
    r[1] = waveWord(wave, p, zones[v][s]);
    return type;
  }
  void startSource(int v, int s) {
    Voice& q = voice[v]; const Part& P = part[q.part]; const Src& c = P.src[2 * q.pair + s];
    uint16_t* r = chips.osc[2 * v + s];
    const int type = startWave(v, s, c.wave, pitchIndex(v, s));
    const bool am = !s && P.patch[13] >> (4 + q.pair) & 1;
    const int home = q.pair && P.doubleMode() ? v - 1 : v;                    // double patches feed all four sources to the first filter
    r[0] = (am ? 0x8000 : 0) | (home & 7) << 12 | (type & 8) << 8 | r[0];
    const int att = std::clamp(c.attack + timeMod(c.attVel, q.vel[s]) + timeMod(c.ks, q.ks[s]), 0, 100);
    const int dec = std::clamp(c.decay + timeMod(c.ks, q.ks[s]), 0, 100);
    r[2] = T(0xaae6 + att) << 8 | (type & 0x12) | (am ? 4 : 0);
    r[3] = T(0xaae6 + dec) << 8 | 0xdd;
    sendLevels(v, s);
    chips.gateOsc(2 * v + s, true);
  }
  int cutoffWord(int v) const {
    const Voice& q = voice[v]; const Part& P = part[q.part]; const Fil& f = P.fil[q.pair];
    auto m = [](int a, int x) { int r = std::abs(a) * x >> 1; return a < 0 ? -r : r; };
    int c = f.cutoff + m(f.velCut, q.fvel) + m(f.ksCut, q.fks) + P.wheelCutoff();
    int pc = std::abs(f.prsCut) * full(P.pressRaw) >> 2; c += f.prsCut < 0 ? -pc : pc;
    if (f.lfo) c += P.filterLfo();
    return std::clamp(c, 0, 0x1fff);
  }
  void startFilter(int v) {
    Voice& q = voice[v]; const Part& P = part[q.part]; const Fil& f = P.fil[q.pair];
    uint16_t* r = chips.flt[v];
    r[0] = T(0xae2c + std::clamp(f.attack + timeMod(f.attVel, q.fvel) + timeMod(f.ks, q.fks), 0, 100)) << 7;
    r[1] = T(0xae2c + std::clamp(f.decay + timeMod(f.ks, q.fks), 0, 100)) << 7;
    int su = W(0xae91 + 4 * std::abs(f.sustain)); r[3] = f.sustain < 0 ? -su : su;
    int m = 2 * std::abs(f.depthVel) * (f.depthVel < 0 ? 127 - q.fvel : q.fvel) >> 8;
    int d = std::clamp(f.depth + m, -128, 127), t = T(0xab4b + std::abs(d)), w = t << 8;
    if (d < 0) { t ^= 15; int lo = (t & 15) + 1; if (lo & 16) lo = 0; w = ((t & 0xf0) | lo) << 8 | 255; }
    r[6] = w >> 1 | (d < 0 ? 0x8000 : 0);
    q.cut = q.target = cutoffWord(v); q.step = 0; r[7] = q.cut;
    const bool series = P.doubleMode() && !P.twinMode();
    const int slot = v & 7, out = P.submix();
    r[4] = 0x2000 | f.res << 10 | (series && q.pair ? 0x100 | ((slot - 1) << 4) | out : (slot << 5 & 0xe0) | (v >> 3) << 4 | (series ? 8 : out));
    chips.gateFilter(v, true);
  }
  // The K4 ignores real release velocity: it runs a fixed 64 through the keyboard curve, then the source curve.
  int releaseVel(int curve) const { return T(0x987c + curve * 64 + (T(0x983c + 32) >> 1)) & 127; }
  void release(int v) {
    Voice& q = voice[v];
    if (q.drum) { q.held = false; q.age = ++clock; for (int s = 0; s < 2; s++) chips.gateOsc(2 * v + s, false); chips.flt[v][4] &= 0xdfff; chips.gateFilter(v, false); return; }
    const Part& P = part[q.part]; const Fil& f = P.fil[q.pair];
    q.held = false; q.lag = 0; q.age = ++clock;
    for (int s = 0; s < 2; s++) {
      const Src& c = P.src[2 * q.pair + s];
      uint16_t* r = chips.osc[2 * v + s];
      r[3] = (r[3] & 0xff00) | T(0xaae6 + std::clamp(c.release + timeMod(c.relVel, releaseVel(c.velCurve)), 0, 100));
      chips.gateOsc(2 * v + s, false); q.delay[s] = 0;
    }
    chips.flt[v][1] = T(0xae2c + std::clamp(f.release + timeMod(f.relVel, releaseVel(P.src[2 * q.pair].velCurve)), 0, 100)) << 7;
    chips.flt[v][4] &= 0xdfff;
    chips.gateFilter(v, false);
  }
};
}  // namespace k4

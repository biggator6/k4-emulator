#include "Fields.h"

namespace k4plug {
int Field::get(const uint8_t* p) const {
  int v = p[(size_t) byte] >> shift & ((1 << bits) - 1);
  if (highBitByte >= 0) v |= (p[(size_t) highBitByte] & 1) << bits;
  return juce::jlimit(low, high, v);
}
void Field::set(uint8_t* p, int v) const {
  v = juce::jlimit(low, high, v);
  const int mask = ((1 << bits) - 1) << shift;
  auto& b = p[(size_t) byte];
  b = (uint8_t) ((b & ~mask) | (v << shift & mask));
  if (highBitByte >= 0) { auto& h = p[(size_t) highBitByte]; h = (uint8_t) ((h & ~1) | (v >> bits & 1)); }
}
juce::String noteName(int n) {
  static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return names[n % 12] + juce::String(n / 12 - 1);
}
juce::String waveText(int w) { return k4::isXd5(w) ? "XD " + juce::String(w - k4::kK4Waves + 1) : juce::String(w + 1); }
int parseWave(const juce::String& s) {
  const auto t = s.trim();
  if (t.startsWithIgnoreCase("XD")) return k4::kK4Waves + juce::jlimit(1, k4::xd5::kCount, t.substring(2).getIntValue()) - 1;
  return juce::jlimit(1, k4::kK4Waves, t.getIntValue()) - 1;
}
juce::String Field::text(int v) const {
  if (choices.size() > 0) return choices[juce::jlimit(0, choices.size() - 1, v - low)];
  if (isNote) return noteName(v);            // C-1 to G8, as the K4 shows it
  const int shown = v + offset;
  return (offset < 0 && shown > 0 ? "+" : "") + juce::String(shown);
}
int Field::parse(const juce::String& s) const {
  const auto t = s.trim();
  for (int i = low; i <= high; ++i) if (text(i).equalsIgnoreCase(t)) return i;
  return juce::jlimit(low, high, t.getIntValue() - offset);
}
juce::String Field::fullName() const {
  if (group.startsWith("s")) return "Source " + group.substring(1) + " " + label;
  if (group == "fx") return "Effect " + label;
  if (group.startsWith("f")) return "Filter " + group.substring(1) + " " + label;
  return label;
}

static std::vector<Field> build() {
  std::vector<Field> f;
  const juce::StringArray onOff{"Off", "On"}, shapes{"Triangle", "Saw", "Square", "Random"};
  auto num = [&](juce::String g, juce::String id, juce::String label, int byte, int lo = 0, int hi = 100, int offset = 0) {
    f.push_back({id, label, g, byte, 0, 7, lo, hi, offset, {}, -1}); };
  auto pm = [&](juce::String g, juce::String id, juce::String label, int byte) { num(g, id, label, byte, 0, 100, -50); };
  auto pick = [&](juce::String g, juce::String id, juce::String label, int byte, int shift, int bits, juce::StringArray c) {
    f.push_back({id, label, g, byte, shift, bits, 0, c.size() - 1, 0, c, -1}); };

  num("common", "volume", "Volume", 10);
  f.push_back({"effect", "Effect", "common", 11, 0, 5, 0, 31, 1, {}, -1});
  pick("common", "submix", "Submix", 12, 0, 3, {"A", "B", "C", "D", "E", "F", "G", "H"});
  pick("common", "sourceMode", "Source mode", 13, 0, 2, {"Normal", "Twin", "Double"});
  pick("common", "playMode", "Play mode", 13, 2, 2, {"Poly 1", "Poly 2", "Solo 1", "Solo 2"});
  pick("common", "am12", "AM 1 > 2", 13, 4, 1, onOff);
  pick("common", "am34", "AM 3 > 4", 13, 5, 1, onOff);
  f.push_back({"bendRange", "Bend range", "common", 15, 0, 4, 0, 12, 0, {}, -1});
  pick("common", "wheelAssign", "Wheel to", 15, 4, 2, {"Vibrato", "Filter LFO", "Cutoff"});
  pm("common", "wheelDepth", "Wheel depth", 17);
  pick("common", "vibShape", "Vibrato shape", 14, 4, 2, shapes);
  num("common", "vibSpeed", "Vibrato speed", 16);
  pm("common", "vibDepth", "Vibrato depth", 23);
  pm("common", "vibPress", "Vib pressure", 22);
  num("common", "abTime", "Auto bend time", 18);
  pm("common", "abDepth", "Auto bend depth", 19);
  pm("common", "abKey", "Auto bend key", 20);
  pm("common", "abVel", "Auto bend vel", 21);
  pick("common", "lfoShape", "Filter LFO shape", 24, 0, 2, shapes);
  num("common", "lfoSpeed", "Filter LFO speed", 25);
  num("common", "lfoDelay", "Filter LFO delay", 26);
  pm("common", "lfoDepth", "Filter LFO depth", 27);
  pm("common", "lfoPress", "Filter LFO press", 28);
  pm("common", "pressFreq", "Pressure pitch", 29);

  for (int i = 0; i < 4; ++i) {
    const auto g = "s" + juce::String(i + 1);
    auto id = [&](const char* n) { return g + n; };
    pick(g, id("Mute"), "Mute", 14, i, 1, onOff);
    f.push_back({id("Wave"), "Wave", g, 38 + i, 0, 7, 0, 255, 1, {}, 34 + i});
    num(g, id("Level"), "Level", 58 + i);
    num(g, id("Coarse"), "Coarse", 42 + i, 0, 48, -24); f.back().bits = 6;
    pm(g, id("Fine"), "Fine", 50 + i);
    pick(g, id("Track"), "Key track", 42 + i, 6, 1, onOff);
    num(g, id("Fixed"), "Fixed key", 46 + i, 0, 127); f.back().isNote = true;
    num(g, id("Delay"), "Delay", 30 + i);
    num(g, id("Attack"), "Attack", 62 + i);
    num(g, id("Decay"), "Decay", 66 + i);
    num(g, id("Sustain"), "Sustain", 70 + i);
    num(g, id("Release"), "Release", 74 + i);
    f.push_back({id("VelCurve"), "Velocity curve", g, 54 + i, 2, 3, 0, 7, 1, {}, -1});
    f.push_back({id("KsCurve"), "Key curve", g, 34 + i, 4, 3, 0, 7, 1, {}, -1});
    pm(g, id("LevVel"), "Level < velocity", 78 + i);
    pm(g, id("LevPress"), "Level < pressure", 82 + i);
    pm(g, id("LevKey"), "Level < key", 86 + i);
    pm(g, id("OnVel"), "Attack < velocity", 90 + i);
    pm(g, id("OffVel"), "Release < vel", 94 + i);
    pm(g, id("TimeKey"), "Times < key", 98 + i);
    pick(g, id("Vib"), "Vibrato", 54 + i, 1, 1, onOff);
    pick(g, id("Press"), "Pressure pitch", 54 + i, 0, 1, onOff);
    pick(g, id("Set"), "Wave set", 34 + i, 1, 1, {"K4", "XD-5"});
  }
  for (int i = 0; i < 2; ++i) {
    const auto g = "f" + juce::String(i + 1);
    auto id = [&](const char* n) { return g + n; };
    num(g, id("Cutoff"), "Cutoff", 102 + i);
    f.push_back({id("Res"), "Resonance", g, 104 + i, 0, 3, 0, 7, 0, {}, -1});
    pick(g, id("Lfo"), "LFO", 104 + i, 3, 1, onOff);
    pm(g, id("CutVel"), "Cutoff < velocity", 106 + i);
    pm(g, id("CutPress"), "Cutoff < pressure", 108 + i);
    pm(g, id("CutKey"), "Cutoff < key", 110 + i);
    pm(g, id("Depth"), "Env depth", 112 + i);
    pm(g, id("DepthVel"), "Depth < velocity", 114 + i);
    num(g, id("Attack"), "Attack", 116 + i);
    num(g, id("Decay"), "Decay", 118 + i);
    pm(g, id("Sustain"), "Sustain", 120 + i);
    num(g, id("Release"), "Release", 122 + i);
    pm(g, id("OnVel"), "Attack < velocity", 124 + i);
    pm(g, id("OffVel"), "Release < vel", 126 + i);
    pm(g, id("TimeKey"), "Times < key", 128 + i);
  }
  auto fx = [&](juce::String id, juce::String label, int byte, int hi, int offset, juce::StringArray c = {}) {
    f.push_back({id, label, "fx", byte, 0, 7, 0, hi, offset, c, -1}); };
  fx("fxType", "Type", 0, 15, 1, effectNames());
  fx("fx1", "Setting 1", 1, 7, 0);
  fx("fx2", "Setting 2", 2, 7, 0);
  fx("fx3", "Setting 3", 3, 31, 0);
  fx("fxPan", "Pan", 10, 14, -7);
  fx("fxSend1", "Send 1", 11, 100, 0);
  fx("fxSend2", "Send 2", 12, 100, 0);
  return f;
}
const std::vector<Field>& fields() { static const auto f = build(); return f; }

juce::String patchName(const uint8_t* p) {
  juce::String s;
  for (size_t i = 0; i < 10; ++i) s += (juce::juce_wchar) (p[i] >= 32 && p[i] < 127 ? p[i] : ' ');
  return s.trimEnd();
}
void setPatchName(uint8_t* p, const juce::String& n) {
  for (int i = 0; i < 10; ++i) { const auto c = i < n.length() ? n[i] : ' '; p[(size_t) i] = (uint8_t) (c >= 32 && c < 127 ? c : ' '); }
}
const std::vector<Field>& multiFields() {
  static const std::vector<Field> f{{"volume", "Volume", "multi", 10, 0, 7, 0, 100, 0, {}}, {"effect", "Effect", "multi", 11, 0, 5, 0, 31, 1, {}}};
  return f;
}
const std::vector<Field>& sectionFields() {
  static const std::vector<Field> f{
      {"single", "Single", "section", 0, 0, 6, 0, 63, 0, {}},
      {"mute", "Mute", "section", 3, 6, 1, 0, 1, 0, {"Off", "On"}},
      {"level", "Level", "section", 5, 0, 7, 0, 100, 0, {}},
      {"submix", "Submix", "section", 4, 0, 3, 0, 7, 0, {"A", "B", "C", "D", "E", "F", "G", "H"}},
      {"channel", "MIDI channel", "section", 3, 0, 4, 0, 15, 1, {}},
      {"source", "Played by", "section", 4, 3, 2, 0, 2, 0, {"Window keys", "MIDI", "Both"}},
      {"low", "Zone low", "section", 1, 0, 7, 0, 127, 0, {}, -1, true},
      {"high", "Zone high", "section", 2, 0, 7, 0, 127, 0, {}, -1, true},
      {"velocity", "Velocity", "section", 3, 4, 2, 0, 2, 0, {"Soft", "Loud", "All"}},
      {"transpose", "Transpose", "section", 6, 0, 6, 0, 48, -24, {}},
      {"tune", "Tune", "section", 7, 0, 7, 0, 100, -50, {}}};
  return f;
}
const std::vector<Field>& drumFields() {
  static const std::vector<Field> f{{"channel", "MIDI channel", "drums", 0, 0, 4, 0, 15, 1, {}}, {"volume", "Volume", "drums", 1, 0, 7, 0, 100, 0, {}},
                                    {"velocity", "Level < velocity", "drums", 2, 0, 7, 0, 100, -50, {}}};
  return f;
}
const std::vector<Field>& drumKeyFields() {
  static const auto f = [] {
    std::vector<Field> v{{"submix", "Submix", "key", 0, 4, 3, 0, 7, 0, {"A", "B", "C", "D", "E", "F", "G", "H"}}};
    for (int s = 0; s < 2; ++s) {
      const auto g = juce::String(s + 1);
      v.push_back({"wave" + g, "Wave", g, 2 + s, 0, 7, 0, 255, 1, {}, s});
      v.push_back({"level" + g, "Level", g, 8 + s, 0, 7, 0, 100, 0, {}});
      v.push_back({"tune" + g, "Tune", g, 6 + s, 0, 7, 0, 100, -50, {}});
      v.push_back({"decay" + g, "Decay", g, 4 + s, 0, 7, 0, 100, 0, {}});
    }
    for (int s = 0; s < 2; ++s) v.push_back({"set" + juce::String(s + 1), "Wave set", juce::String(s + 1), s, 1, 1, 0, 1, 0, {"K4", "XD-5"}});
    return v;
  }();
  return f;
}
static std::vector<Field> effectPart(size_t from, size_t count, int shift) {
  std::vector<Field> v;
  for (size_t i = 0; i < count; ++i) { v.push_back(fields()[fields().size() - 7 + from + i]); v.back().byte -= shift; }
  return v;
}
const std::vector<Field>& effectFields() { static const auto f = effectPart(0, 4, 0); return f; }
const std::vector<Field>& laneFields() { static const auto f = effectPart(4, 3, 10); return f; }

MultiPatch initMulti() {
  MultiPatch m{};
  setPatchName(m.data(), "Init"); m[10] = 100;
  for (int i = 0; i < k4::kSections; ++i) {
    const uint8_t s[8] = {0, 0, 127, (uint8_t) (0x20 | i | (i ? 0x40 : 0)), 0x10, 100, 24, 50};   // section 1 on channel 1, the rest muted on 2-8
    std::copy_n(s, 8, m.begin() + sectionStart(i));
  }
  updateChecksum(m);
  return m;
}
DrumPatch initDrums() {
  DrumPatch d{};
  d[0] = 9; d[1] = 100; d[2] = 80;
  for (int k = 0; k < k4::Engine::kDrums; ++k) { const uint8_t s[10] = {0x70, 0, 0, 0, 40, 40, 50, 50, 0, 0}; std::copy_n(s, 10, d.begin() + drumKeyStart(k)); }
  updateDrumChecksums(d);
  return d;
}
void updateDrumChecksums(DrumPatch& d) {
  for (size_t i = 0; i < d.size(); i += 11) { int c = 0xa5; for (size_t j = 0; j < 10; ++j) c += d[i + j]; d[i + 10] = (uint8_t) (c & 127); }
}
Patch initPatch() {
  Patch p{};
  for (auto& f : fields()) if (f.group != "fx") f.set(p, f.offset == -50 ? 50 : f.offset == -24 ? 24 : 0);
  auto put = [&](const char* id, int v) { for (auto& f : fields()) if (f.id == id) f.set(p, v); };
  put("volume", 100); put("bendRange", 2); put("vibSpeed", 50); put("lfoSpeed", 50); put("wheelDepth", 60);
  for (auto s : {"s1", "s2", "s3", "s4"}) {
    auto k = [&](const char* n) { return juce::String(s) + n; };
    put(k("Track").toRawUTF8(), 1); put(k("Vib").toRawUTF8(), 1); put(k("Sustain").toRawUTF8(), 100);
    put(k("Level").toRawUTF8(), juce::String(s) == "s1" ? 100 : 0);
  }
  for (auto s : {"f1", "f2"}) { put((juce::String(s) + "Cutoff").toRawUTF8(), 100); put((juce::String(s) + "Sustain").toRawUTF8(), 50); }
  setPatchName(p, "Init"); updateChecksum(p);
  return p;
}
EffectControls readEffect(const EffectPatch& e, int submix) {
  const auto s = (size_t) (10 + 3 * submix);
  return {juce::jmin<int>(e[0], 15), juce::jmin<int>(e[1], 7), juce::jmin<int>(e[2], 7), juce::jmin<int>(e[3], 31),
          juce::jmin<int>(e[s], 14), juce::jmin<int>(e[s + 1], 100), juce::jmin<int>(e[s + 2], 100)};
}
void writeEffect(EffectPatch& e, int submix, const EffectControls& c) {
  const auto s = (size_t) (10 + 3 * submix);
  e[0] = (uint8_t) c.type; e[1] = (uint8_t) c.p1; e[2] = (uint8_t) c.p2; e[3] = (uint8_t) c.p3;
  e[s] = (uint8_t) c.pan; e[s + 1] = (uint8_t) c.send1; e[s + 2] = (uint8_t) c.send2;
}
EffectPatch initEffect() {
  EffectPatch e{};
  for (int i = 0; i < 8; ++i) writeEffect(e, i, {});
  updateChecksum(e);
  return e;
}
const juce::StringArray& effectNames() {
  static const juce::StringArray n{"Reverb 1", "Reverb 2", "Reverb 3", "Reverb 4", "Gate reverb 1", "Gate reverb 2", "Delay", "Panpot delay", "Chorus",
      "Drive + flanger", "Drive + delay", "Drive + reverb", "Delay + delay", "Delay + panpot", "Chorus + delay", "Chorus + panpot"};
  return n;
}
juce::String effectLabel(int type, int setting) {
  static const char* const labels[16][3] = {
      {"Pre-delay", "Reverb time", "Tone"}, {"Pre-delay", "Reverb time", "Tone"}, {"Pre-delay", "Reverb time", "Tone"}, {"Pre-delay", "Reverb time", "Tone"},
      {"Pre-delay", "Gate time", "Tone"}, {"Pre-delay", "Gate time", "Tone"}, {"Feedback", "Tone", "Delay"}, {"Feedback", "L/R delay", "Delay"},
      {"Width", "Feedback", "Rate"}, {"Drive", "Flanger type", "1/2 balance"}, {"Drive", "Delay", "1/2 balance"}, {"Drive", "Reverb time", "1/2 balance"},
      {"Delay 1", "Delay 2", "1/2 balance"}, {"Delay 1", "Delay 2", "1/2 balance"}, {"Chorus", "Delay", "1/2 balance"}, {"Chorus", "Delay", "1/2 balance"}};
  return labels[juce::jlimit(0, 15, type)][juce::jlimit(0, 2, setting)];
}
juce::String slotName(int n) { return juce::String::charToString((juce::juce_wchar) ('A' + n / 16)) + "-" + juce::String(n % 16 + 1); }
}  // namespace k4plug

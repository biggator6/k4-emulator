#include "Fields.h"

namespace k4plug {
int Field::get(const Patch& p) const {
  int v = p[(size_t) byte] >> shift & ((1 << bits) - 1);
  if (highBitByte >= 0) v |= (p[(size_t) highBitByte] & 1) << bits;
  return juce::jlimit(low, high, v);
}
void Field::set(Patch& p, int v) const {
  v = juce::jlimit(low, high, v);
  const int mask = ((1 << bits) - 1) << shift;
  auto& b = p[(size_t) byte];
  b = (uint8_t) ((b & ~mask) | (v << shift & mask));
  if (highBitByte >= 0) { auto& h = p[(size_t) highBitByte]; h = (uint8_t) ((h & ~1) | (v >> bits & 1)); }
}
static juce::String noteName(int n) {
  static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return names[n % 12] + juce::String(n / 12 - 1);
}
juce::String Field::text(int v) const {
  if (choices.size() > 0) return choices[juce::jlimit(0, choices.size() - 1, v - low)];
  if (label == "Fixed key") return noteName(v);            // C-1 to G8, as the K4 shows it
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
    num(g, id("Fixed"), "Fixed key", 46 + i, 0, 127);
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
  return f;
}
const std::vector<Field>& fields() { static const auto f = build(); return f; }

juce::String patchName(const Patch& p) {
  juce::String s;
  for (size_t i = 0; i < 10; ++i) s += (juce::juce_wchar) (p[i] >= 32 && p[i] < 127 ? p[i] : ' ');
  return s.trimEnd();
}
void setPatchName(Patch& p, const juce::String& n) {
  for (int i = 0; i < 10; ++i) { const auto c = i < n.length() ? n[i] : ' '; p[(size_t) i] = (uint8_t) (c >= 32 && c < 127 ? c : ' '); }
}
void updateChecksum(Patch& p) {
  int c = 0xa5;
  for (size_t i = 0; i + 1 < p.size(); ++i) c += p[i];
  p.back() = (uint8_t) (c & 127);
}
Patch initPatch() {
  Patch p{};
  for (auto& f : fields()) f.set(p, f.offset == -50 ? 50 : f.offset == -24 ? 24 : 0);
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
juce::String slotName(int n) { return juce::String::charToString((juce::juce_wchar) ('A' + n / 16)) + "-" + juce::String(n % 16 + 1); }
}  // namespace k4plug

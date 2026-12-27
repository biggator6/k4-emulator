#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace k4plug {
static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
  juce::AudioProcessorValueTreeState::ParameterLayout l;
  l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"output", 1}, "Output level", juce::NormalisableRange<float>(-40, 12, 0.1f), 0.0f,
                                                    juce::AudioParameterFloatAttributes().withLabel("dB")));
  const auto start = initPatch();
  const auto add = [&](const Field& f, int version) {
    const Field* p = &f;
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{f.id, version}, f.fullName(), f.low, f.high, f.group == "fx" ? (f.id == "fxPan" ? 7 : 0) : f.get(start),
        juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) { return p->text(v); })
                                           .withValueFromStringFunction([p](const juce::String& s) { return p->parse(s); })));
  };
  // Parameters that came later go last, with a higher version, so that automation in existing projects keeps its place.
  const auto isNew = [](const Field& f) { return f.id.endsWith("Set"); };
  for (auto& f : fields()) if (!isNew(f)) add(f, 1);
  for (auto& f : fields()) if (isNew(f)) add(f, 2);
  return l;
}

Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), state(*this, nullptr, "K4", layout()), ccMoved(fields().size() + 1) {
  for (auto& m : ccMoved) m = -1;
  for (auto& f : fields()) raw.push_back(state.getRawParameterValue(f.id));
  gain = state.getRawParameterValue("output");
  juce::PropertiesFile settings(settingsOptions());
  roms = RomSet::find(romFolder(), romText);
  linksFromText(settings.getValue("ccLinks"));
  if (roms) loadFactorySounds();               // a saved project replaces them with its own bank
  startTimerHz(30);
}
Processor::~Processor() { stopTimer(); }

juce::PropertiesFile::Options Processor::settingsOptions() {
  juce::PropertiesFile::Options o;
  o.applicationName = "settings"; o.folderName = "K4Emulation"; o.filenameSuffix = ".xml"; o.osxLibrarySubFolder = "Application Support";
  return o;
}
juce::File Processor::romFolder() const {
  return juce::File(juce::PropertiesFile(settingsOptions()).getValue("romFolder", settingsOptions().getDefaultFile().getSiblingFile("ROMs").getFullPathName()));
}
juce::String Processor::loadFactorySounds() {
  PatchBank fresh;
  const auto file = fresh.loadFactory(romFolder());
  if (file.isEmpty()) return {};
  { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; stale = true; }
  if (multiMode()) loadMulti(0); else loadProgram(0);
  return file;
}
void Processor::setRomFolder(const juce::File& folder) {
  juce::String text;
  auto found = RomSet::find(folder, text);
  romText = text;
  if (found) {
    juce::PropertiesFile settings(settingsOptions());
    settings.setValue("romFolder", folder.getFullPathName()); settings.save();
    std::unique_ptr<k4::Engine> oldEngine;     // these point into the ROM set, so they have to go first
    std::unique_ptr<k4::EffectUnit> oldEffects;
    { const juce::SpinLock::ScopedLockType sl(lock); std::swap(oldEngine, engine); std::swap(oldEffects, effects); }
    oldEngine.reset(); oldEffects.reset();
    roms = found;
    if (bank.empty() && !edited()) if (const auto file = loadFactorySounds(); file.isNotEmpty()) romText = "ROMs and factory sounds loaded (" + file + ")";
    if (getSampleRate() > 0) makeEngine();
  }
  ++revision;
}
static void setEffect(k4::EffectUnit& unit, const EffectPatch& e) {
  const auto c = readEffect(e, 0);
  unit.set({c.type, c.p1, c.p2, c.p3}, e.data() + laneStart(0));
}
void Processor::makeEngine() {
  if (!roms) return;
  auto e = std::make_unique<k4::Engine>(roms->firmware, roms->waves, getSampleRate());
  const auto p = editedPatch();
  e->setPatch(p.data());
  auto fx = std::make_unique<k4::EffectUnit>(roms->firmware, getSampleRate());
  const auto fxNow = multiMode() ? multiEffect : editedEffect();
  setEffect(*fx, fxNow);
  const juce::SpinLock::ScopedLockType sl(lock);
  std::swap(engine, e); std::swap(effects, fx); playingEffect = fxNow;
  playing = p; playingMulti = false; stale = true; std::fill(std::begin(dc), std::end(dc), 0.0); releasePedals();
}
void Processor::prepareToPlay(double, int) { makeEngine(); lastGain = juce::Decibels::decibelsToGain(gain->load()); }
bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
  return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

// ---- MIDI learn ----
static int ccValue(const Field& f, int cc) { return f.low + (cc * (f.high - f.low) + 63) / 127; }
juce::String Target::id() const {
  if (kind == parameter) return field ? field->id : "output";
  static const char* const names[] = {"", "multi", "multifx", "drums"};
  return juce::String(names[kind]) + "/" + juce::String((int) offset) + "/" + field->id;
}
std::optional<Target> Target::parse(const juce::String& id) {
  if (id == "output") return Target{parameter, nullptr, 0, (int) fields().size()};
  if (!id.containsChar('/')) {
    for (size_t i = 0; i < fields().size(); ++i) if (fields()[i].id == id) return Target{parameter, &fields()[i], 0, (int) i};
    return {};
  }
  const auto part = juce::StringArray::fromTokens(id, "/", {});
  if (part.size() != 3) return {};
  const auto offset = (size_t) juce::jmax(0, part[1].getIntValue());
  auto pick = [&](Kind k, const std::vector<Field>& list) -> std::optional<Target> {
    for (auto& f : list) if (f.id == part[2]) return Target{k, &f, offset, 0};
    return {};
  };
  if (part[0] == "multi" && offset == 0) return pick(multi, multiFields());
  if (part[0] == "multi" && offset >= 12 && offset <= sectionStart(7)) return pick(multi, sectionFields());
  if (part[0] == "multifx" && offset == 0) return pick(multiEffect, effectFields());
  if (part[0] == "multifx" && offset >= 10 && offset <= laneStart(7)) return pick(multiEffect, laneFields());
  if (part[0] == "drums" && offset == 0) return pick(drums, drumFields());
  if (part[0] == "drums" && offset >= 11 && offset <= drumKeyStart(60)) return pick(drums, drumKeyFields());
  return {};
}
void Processor::learn(const juce::String& id) { waitingCc = -1; waiting = id; if (id.isNotEmpty()) waitingCc = -2; }
int Processor::linkedCc(const juce::String& id) const { for (auto& l : links) if (l.target.id() == id) return l.cc; return -1; }
void Processor::changeLinks(std::vector<CcLink> l) {
  { const juce::SpinLock::ScopedLockType sl(lock); std::swap(links, l); }
  updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}
void Processor::forget(const juce::String& id) {
  auto l = links;
  l.erase(std::remove_if(l.begin(), l.end(), [&](const CcLink& x) { return x.target.id() == id; }), l.end());
  changeLinks(std::move(l));
}
void Processor::forgetAll() { changeLinks({}); }
juce::String Processor::linksToText() const {
  juce::StringArray a;
  for (auto& l : links) a.add(juce::String(l.cc) + "=" + l.target.id());
  return a.joinIntoString(";");
}
void Processor::linksFromText(const juce::String& s) {
  std::vector<CcLink> l;
  for (auto& item : juce::StringArray::fromTokens(s, ";", {})) {
    const int cc = item.upToFirstOccurrenceOf("=", false, false).getIntValue();
    if (const auto t = Target::parse(item.fromFirstOccurrenceOf("=", false, false)); t && cc >= 0 && cc < 120) l.push_back({cc, *t});
  }
  const juce::SpinLock::ScopedLockType sl(lock);
  std::swap(links, l);
}
void Processor::keepLinksForNewProjects() const { juce::PropertiesFile p(settingsOptions()); p.setValue("ccLinks", linksToText()); p.save(); }
int Processor::drumWave(int key, int source) const {
  const auto* k = bank.drums.data() + drumKeyStart(key);
  return k4::waveNumber(k[source], k[2 + source]);
}
bool Processor::missesXd5(int drumKey) const {
  if (!roms || roms->hasXd5()) return false;
  const auto silent = [](int wave) { return k4::isXd5(wave) && !(k4::isCycle(wave) && k4::xd5Page(wave) & k4::xd5::kInK4); };
  if (drumKey >= 0) return silent(drumWave(drumKey, 0)) || silent(drumWave(drumKey, 1));
  const auto p = editedPatch();
  for (size_t i = 0; i < 4; ++i) if (silent(k4::waveNumber(p[34 + i], p[38 + i]))) return true;
  return false;
}
bool Processor::moveLinked(int cc, int v) {
  bool used = false;
  for (auto& l : links) {
    if (l.cc != cc) continue;
    const auto& t = l.target;
    // Links to the page that is not playing rest, so that a controller can have one job in singles and another in multis.
    if (t.kind == Target::parameter ? t.field && inMulti : t.kind != Target::drums && !inMulti) continue;
    used = true;
    if (t.kind == Target::parameter) {
      if (t.field) raw[(size_t) t.index]->store((float) ccValue(*t.field, v)); else gain->store(-40.0f + 52.0f * (float) v / 127.0f);
      ccMoved[(size_t) t.index] = v;
      continue;
    }
    const int before = k4::multiEffect(multi.data());
    auto* data = t.kind == Target::multi ? multi.data() : t.kind == Target::multiEffect ? multiEffect.data() : bank.drums.data();
    t.field->set(data + t.offset, ccValue(*t.field, v));
    if (t.kind == Target::drums) bank.haveDrums = true;
    if (const int now = k4::multiEffect(multi.data()); now != before) multiEffect = bank.effects[(size_t) now];
    stale = true;
  }
  if (used) applySetup();
  return used;
}

// ---- patches (message thread) ----
bool Processor::edited() const {
  if (multiMode()) {
    const auto& m = bank.multis[(size_t) currentMulti];
    return !std::equal(m.begin(), m.end() - 1, multi.begin()) || !std::equal(multiEffect.begin(), multiEffect.end() - 1, bank.effects[(size_t) k4::multiEffect(multi.data())].begin());
  }
  const auto p = editedPatch(); const auto e = editedEffect();
  const auto& q = bank.patches[(size_t) current]; const auto& f = bank.effects[(size_t) shownEffect.load()];
  return !std::equal(p.begin(), p.end() - 1, q.begin()) || !std::equal(e.begin(), e.end() - 1, f.begin());
}
Patch Processor::editedPatch() const {
  Patch p = base;
  for (size_t i = 0; i < fxFirst; ++i) fields()[i].set(p, fieldValue(i));
  updateChecksum(p);
  return p;
}
EffectControls Processor::effectControls() const {
  auto v = [this](size_t i) { return fieldValue(fxFirst + i); };
  return {v(0), v(1), v(2), v(3), v(4), v(5), v(6)};
}
EffectPatch Processor::editedEffect() const {
  auto e = effectBase;
  writeEffect(e, shownSubmix, effectControls());
  updateChecksum(e);
  return e;
}
void Processor::setControl(size_t i, int value) {
  auto* param = state.getParameter(fields()[i].id);
  const float v = param->convertTo0to1((float) value);
  if (! juce::approximatelyEqual(v, param->getValue())) param->setValueNotifyingHost(v);
}
void Processor::showEffect(const EffectPatch& e, int number, int submix) {
  { const juce::SpinLock::ScopedLockType sl(lock); effectBase = e; }
  const auto c = readEffect(e, submix);
  size_t i = fxFirst;
  for (int v : {c.type, c.p1, c.p2, c.p3, c.pan, c.send1, c.send2}) setControl(i++, v);
  shownSubmix = submix; shownEffect = number;
}
void Processor::showPatch(const Patch& p, const EffectPatch* effect) {
  { const juce::SpinLock::ScopedLockType sl(lock); base = p; incoming = p; }
  if (pending.load() < 0) pending = 64;        // the audio thread keeps to `incoming` while the controls move
  for (size_t i = 0; i < fxFirst; ++i) setControl(i, fields()[i].get(p));
  showEffect(effect ? *effect : bank.effects[(size_t) effectNumber(p)], effectNumber(p), submixOf(p));
  pending = -1;
  ++revision;
}
void Processor::loadProgram(int i) {
  current = juce::jlimit(0, 63, i);
  { const juce::SpinLock::ScopedLockType sl(lock); inMulti = false; stale = true; }
  showPatch(bank.patches[(size_t) current]);
}
void Processor::loadMulti(int i) {
  { const juce::SpinLock::ScopedLockType sl(lock);
    currentMulti = juce::jlimit(0, 63, i);
    multi = bank.multis[(size_t) currentMulti]; multiEffect = bank.effects[(size_t) k4::multiEffect(multi.data())];
    inMulti = true; stale = true; }
  ++revision;
}
void Processor::storeProgram() {
  if (multiMode()) {
    const juce::SpinLock::ScopedLockType sl(lock);
    updateChecksum(multi); updateChecksum(multiEffect);
    bank.multis[(size_t) currentMulti] = multi; bank.effects[(size_t) k4::multiEffect(multi.data())] = multiEffect; bank.haveMultis = true;
  } else {
    const auto p = editedPatch();
    const auto e = editedEffect();
    const juce::SpinLock::ScopedLockType sl(lock);
    bank.patches[(size_t) current] = p; bank.effects[(size_t) shownEffect.load()] = e; stale = true;
  }
  ++revision;
}
void Processor::setName(const juce::String& n) {
  { const juce::SpinLock::ScopedLockType sl(lock); setPatchName(multiMode() ? multi.data() : base.data(), n); }
  ++revision;
}
template <size_t N> void Processor::edit(std::array<uint8_t, N>& data, const Field& f, size_t offset, int value) {
  { const juce::SpinLock::ScopedLockType sl(lock); f.set(data.data() + offset, value); stale = true; }
  updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}
void Processor::setMultiValue(const Field& f, size_t offset, int value) {
  const int before = k4::multiEffect(multi.data());
  edit(multi, f, offset, value);
  const int now = k4::multiEffect(multi.data());
  if (now != before) { const juce::SpinLock::ScopedLockType sl(lock); multiEffect = bank.effects[(size_t) now]; }
}
void Processor::setMultiEffectValue(const Field& f, size_t offset, int value) { edit(multiEffect, f, offset, value); }
void Processor::setDrumValue(const Field& f, size_t offset, int value) { bank.haveDrums = true; edit(bank.drums, f, offset, value); }
PatchBank::Found Processor::loadPatches(const juce::File& f) {
  auto fresh = bank;
  const auto n = fresh.load(f);
  if (n.total() == 0) return n;
  { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; stale = true; }
  if (multiMode()) loadMulti(n.multis >= 64 ? 0 : currentMulti);
  else loadProgram(n.singles >= 64 ? 0 : current);
  return n;
}
bool Processor::savePatches(const juce::File& f) const {
  const auto mb = bank.toSysEx();
  return f.replaceWithData(mb.getData(), mb.getSize());
}
void Processor::timerCallback() {
  for (size_t i = 0; i < ccMoved.size(); ++i) {              // tell the host about parameters moved by MIDI controllers
    const int v = ccMoved[i].exchange(-1);
    if (v < 0) continue;
    if (i < fields().size()) setControl(i, ccValue(fields()[i], v));
    else state.getParameter("output")->setValueNotifyingHost((float) v / 127.0f);
  }
  if (const int cc = waitingCc.load(); cc >= 0 && waiting.isNotEmpty()) {
    auto l = links;
    if (const auto t = Target::parse(waiting)) {
      l.erase(std::remove_if(l.begin(), l.end(), [&](const CcLink& x) { return x.target.id() == waiting; }), l.end());
      l.push_back({cc, *t});
    }
    changeLinks(std::move(l));
    learn({});
  }
  if (const int m = pendingMulti.exchange(-1); m >= 0) { currentMulti = m; ++revision; }
  const int p = pending.load();
  if (p < 0) {                                 // let the effect controls follow a new effect number or submix
    const auto now = editedPatch();
    const int number = effectNumber(now), submix = submixOf(now);
    if (number != shownEffect) showEffect(bank.effects[(size_t) number], number, submix);
    else if (submix != shownSubmix) showEffect(editedEffect(), number, submix);
    return;
  }
  // Let the controls follow a patch chosen by MIDI.
  if (p < 64) current = p;
  Patch in;
  { const juce::SpinLock::ScopedLockType sl(lock); in = incoming; }
  showPatch(in);
}

// ---- audio thread ----
void Processor::releasePedals() {
  std::fill(std::begin(pedal), std::end(pedal), false);
  for (auto& part : sustained) std::fill(std::begin(part), std::end(part), false);
}
void Processor::startPatch(const Patch& p) {
  playing = p;
  for (auto& m : ccMoved) m = -1;              // the new patch wins over a controller moved just before
  if (!playingMulti) { engine->setPatch(p.data()); releasePedals(); }
}
void Processor::applySetup() {
  if (!stale) return;
  stale = false;
  engine->setDrums(bank.drums.data());
  const bool m = inMulti, changed = m != playingMulti;
  if (changed) { engine->allOff(); releasePedals(); playingMulti = m; }
  if (m) for (int i = 0; i < k4::kSections; ++i) {
    const k4::Section s(multi.data(), i);
    const auto& p = bank.patches[(size_t) s.single];
    auto& now = sectionPatch[(size_t) i];
    if (changed || now != p) { now = p; engine->setPatch(p.data(), i); }
    engine->setSetup(s.setup(multi.data()), i);
  }
  else if (changed) {
    for (int i = 1; i < k4::kSections; ++i) { k4::PartSetup off; off.on = false; engine->setSetup(off, i); }
    engine->setSetup({}, 0); engine->setPatch(playing.data());
  }
}
void Processor::updateEffects(const Patch& p) {
  EffectPatch e;
  if (inMulti) e = multiEffect;
  else {
    const int number = effectNumber(p), submix = submixOf(p);
    if (pending.load() < 0 && number == shownEffect && submix == shownSubmix) { e = effectBase; writeEffect(e, submix, effectControls()); }
    else e = bank.effects[(size_t) number];
  }
  if (std::equal(e.begin(), e.end() - 1, playingEffect.begin())) return;
  playingEffect = e;
  setEffect(*effects, e);
}
// A single patch takes every channel but the drums' own. In a multi each section has its channel.
bool Processor::hears(int part, int channel, bool fromWindow) const {
  if (playingMulti) return k4::Section(multi.data(), part).hears(channel, fromWindow);
  return part == 0 && (fromWindow || !bank.haveDrums || channel != (bank.drums[0] & 15));
}
void Processor::noteOff(int part, int n) { if (pedal[part]) sustained[part][n] = true; else engine->noteOff(n, part); }
void Processor::handleMidi(const juce::MidiMessage& m, bool fromWindow) {
  if (m.isSysEx()) {
    Patch p;
    if (!inMulti && PatchBank::parseSingle(m.getRawData(), m.getRawDataSize(), p)) { incoming = p; startPatch(p); pending = 64; }
    return;
  }
  if (m.isController() && m.getControllerNumber() < 120 && !fromWindow) {
    if (waitingCc.load() != -1) { waitingCc = m.getControllerNumber(); return; }
    if (moveLinked(m.getControllerNumber(), m.getControllerValue())) return;
  }
  const int channel = m.getChannel() - 1, drumChannel = bank.drums[0] & 15;
  const bool drums = fromWindow ? keysPlayDrums.load() : bank.haveDrums && channel == drumChannel;
  if (m.isProgramChange()) {
    const int n = m.getProgramChangeNumber();
    if (n >= 64 && bank.haveMultis) {
      multi = bank.multis[(size_t) n - 64]; multiEffect = bank.effects[(size_t) k4::multiEffect(multi.data())];
      inMulti = true; stale = true; applySetup(); pendingMulti = n - 64;
    } else if (inMulti) {                      // like the K4: a new single for the sections on this channel
      for (int i = 0; i < k4::kSections; ++i) if (hears(i, channel, fromWindow)) { auto& b = multi[sectionStart(i)]; b = (uint8_t) (n & 63); stale = true; }
      applySetup(); ++revision;
    } else if (hears(0, channel, fromWindow)) { incoming = bank.patches[(size_t) (n & 63)]; startPatch(incoming); pending = n & 63; }
    return;
  }
  if (drums) {
    if (m.isNoteOn()) engine->drumOn(m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff()) engine->drumOff(m.getNoteNumber());
    else if (m.isController() && m.getControllerNumber() == 7) engine->setDrumVolume(m.getControllerValue());
    if (fromWindow) return;
  }
  for (int part = 0; part < k4::kSections; ++part) {
    if (!hears(part, channel, fromWindow)) continue;
    const int n = m.isNoteOnOrOff() ? m.getNoteNumber() : 0;
    if (m.isNoteOn()) {
      if (playingMulti && !k4::Section(multi.data(), part).plays(n, m.getVelocity())) continue;
      sustained[part][n] = false; engine->noteOn(n, m.getVelocity(), part);
    }
    else if (m.isNoteOff()) noteOff(part, n);
    else if (m.isPitchWheel()) engine->bend(m.getPitchWheelValue() >> 7, m.getPitchWheelValue() & 127, part);
    else if (m.isChannelPressure()) engine->pressure(m.getChannelPressureValue(), part);
    else if (m.isController()) {
      const int v = m.getControllerValue();
      switch (m.getControllerNumber()) {
        case 1: engine->wheel(v, part); break;
        case 7: engine->volume(v, part); break;
        case 64:
          pedal[part] = v >= 64;
          if (!pedal[part]) for (int k = 0; k < 128; ++k) if (sustained[part][k]) { sustained[part][k] = false; engine->noteOff(k, part); }
          break;
        case 120: case 123: pedal[part] = false; std::fill(std::begin(sustained[part]), std::end(sustained[part]), false); engine->allOff(part); break;
        default: break;
      }
    }
  }
}
void Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
  const juce::ScopedNoDenormals noDenormals;
  const int n = audio.getNumSamples();
  audio.clear();
  juce::MidiBuffer window;                     // notes from the window's keys stay apart: multis can treat them differently
  keyboard.processNextMidiBuffer(window, 0, n, true);
  for (const auto e : midi) keyboard.processNextMidiEvent(e.getMessage());
  const juce::SpinLock::ScopedTryLockType sl(lock);
  if (!sl.isLocked() || !engine || n == 0) return;

  if (pending.load() < 0) {                    // follow the controls
    Patch p = base;
    for (size_t i = 0; i < fxFirst; ++i) fields()[i].set(p, fieldValue(i));
    if (!std::equal(p.begin() + 10, p.end() - 1, playing.begin() + 10)) { playing = p; if (!playingMulti) engine->editPatch(p.data()); }
  } else if (incoming != playing) startPatch(incoming);
  applySetup();
  updateEffects(playing);

  const float target = juce::Decibels::decibelsToGain(gain->load(), -40.0f), step = (target - lastGain) / (float) n;
  auto* left = audio.getWritePointer(0);
  auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
  const double dcRate = 34 / getSampleRate();  // removes the offset that one-sided waves leave
  int pos = 0;
  auto renderTo = [&](int end) {
    for (; pos < end; ++pos) {
      engine->render();
      double bus[8];
      for (int i = 0; i < 8; ++i) { const double x = engine->chips.bus[i]; dc[i] += (x - dc[i]) * dcRate; bus[i] = x - dc[i]; }
      lastGain += step;
      double l, r;
      effects->process(bus, l, r);
      const double g = 0.35 * lastGain;
      if (right) { left[pos] = (float) (l * g); right[pos] = (float) (r * g); }
      else left[pos] = (float) ((l + r) * 0.5 * g);
    }
  };
  for (const auto e : window) handleMidi(e.getMessage(), true);
  for (const auto e : midi) { renderTo(juce::jlimit(0, n, e.samplePosition)); handleMidi(e.getMessage(), false); updateEffects(playing); }
  renderTo(n);
  lastGain = target;
}

// ---- project state ----
void Processor::getStateInformation(juce::MemoryBlock& out) {
  auto xml = std::make_unique<juce::XmlElement>("K4State");
  const auto all = editedPatch();
  const auto effect = editedEffect();
  xml->setAttribute("version", 1);
  xml->setAttribute("ccLinks", linksToText());
  xml->setAttribute("program", current);
  xml->setAttribute("multiMode", multiMode());
  xml->setAttribute("multiProgram", currentMulti);
  xml->setAttribute("multi", juce::Base64::toBase64(multi.data(), multi.size()));
  xml->setAttribute("multiEffect", juce::Base64::toBase64(multiEffect.data(), multiEffect.size()));
  xml->setAttribute("output", (double) gain->load());
  xml->setAttribute("patch", juce::Base64::toBase64(all.data(), all.size()));
  xml->setAttribute("effect", juce::Base64::toBase64(effect.data(), effect.size()));
  const auto mb = bank.toSysEx();
  xml->setAttribute("bank", juce::Base64::toBase64(mb.getData(), mb.getSize()));
  copyXmlToBinary(*xml, out);
}
void Processor::setStateInformation(const void* data, int size) {
  const auto xml = getXmlFromBinary(data, size);
  if (!xml || !xml->hasTagName("K4State")) return;
  auto decode = [&](const char* key) { juce::MemoryOutputStream o; juce::Base64::convertFromBase64(o, xml->getStringAttribute(key)); return o.getMemoryBlock(); };
  if (xml->hasAttribute("ccLinks")) linksFromText(xml->getStringAttribute("ccLinks"));
  PatchBank fresh;                             // not on top of the factory sounds, so that what the project lacks stays empty
  const bool complete = fresh.loadBytes(decode("bank")).singles == 64;
  if (complete && fresh.empty() && !bank.empty()) {          // saved before any sounds were loaded: keep the factory sounds, unless a patch was edited
    Patch saved = initPatch();
    if (const auto mb = decode("patch"); mb.getSize() == saved.size()) std::memcpy(saved.data(), mb.getData(), saved.size());
    if (saved == initPatch() && !xml->getBoolAttribute("multiMode")) {
      auto* level = state.getParameter("output");
      level->setValueNotifyingHost(level->convertTo0to1((float) xml->getDoubleAttribute("output")));
      return;
    }
  }
  if (complete) { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; }
  current = juce::jlimit(0, 63, xml->getIntAttribute("program"));
  auto* o = state.getParameter("output");
  o->setValueNotifyingHost(o->convertTo0to1((float) xml->getDoubleAttribute("output")));
  const auto mb = decode("patch");
  Patch p = bank.patches[(size_t) current];
  if (mb.getSize() == p.size()) std::memcpy(p.data(), mb.getData(), p.size());
  const auto fx = decode("effect");             // missing in projects saved by version 0.1
  EffectPatch e = bank.effects[(size_t) effectNumber(p)];
  if (fx.getSize() == e.size()) std::memcpy(e.data(), fx.getData(), e.size());
  showPatch(p, &e);
  const auto m = decode("multi"), me = decode("multiEffect");      // missing in projects saved before version 0.3
  { const juce::SpinLock::ScopedLockType sl(lock);
    currentMulti = juce::jlimit(0, 63, xml->getIntAttribute("multiProgram"));
    multi = bank.multis[(size_t) currentMulti];
    if (m.getSize() == multi.size()) std::memcpy(multi.data(), m.getData(), multi.size());
    multiEffect = bank.effects[(size_t) k4::multiEffect(multi.data())];
    if (me.getSize() == multiEffect.size()) std::memcpy(multiEffect.data(), me.getData(), multiEffect.size());
    inMulti = xml->getBoolAttribute("multiMode"); stale = true; }
  ++revision;
}
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}  // namespace k4plug

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new k4plug::Processor(); }

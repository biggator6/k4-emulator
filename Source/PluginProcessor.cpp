#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace k4plug {
static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
  juce::AudioProcessorValueTreeState::ParameterLayout l;
  l.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"output", 1}, "Output level", juce::NormalisableRange<float>(-40, 12, 0.1f), 0.0f,
                                                    juce::AudioParameterFloatAttributes().withLabel("dB")));
  const auto start = initPatch();
  for (auto& f : fields()) {
    const Field* p = &f;
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{f.id, 1}, f.fullName(), f.low, f.high, f.group == "fx" ? (f.id == "fxPan" ? 7 : 0) : f.get(start),
        juce::AudioParameterIntAttributes().withStringFromValueFunction([p](int v, int) { return p->text(v); })
                                           .withValueFromStringFunction([p](const juce::String& s) { return p->parse(s); })));
  }
  return l;
}

Processor::Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), state(*this, nullptr, "K4", layout()) {
  for (auto& f : fields()) raw.push_back(state.getRawParameterValue(f.id));
  gain = state.getRawParameterValue("output");
  juce::PropertiesFile settings(settingsOptions());
  juce::File folder(settings.getValue("romFolder", settingsOptions().getDefaultFile().getSiblingFile("ROMs").getFullPathName()));
  roms = RomSet::find(folder, romText);
  startTimerHz(30);
}
Processor::~Processor() { stopTimer(); }

juce::PropertiesFile::Options Processor::settingsOptions() {
  juce::PropertiesFile::Options o;
  o.applicationName = "settings"; o.folderName = "K4Emulation"; o.filenameSuffix = ".xml"; o.osxLibrarySubFolder = "Application Support";
  return o;
}
juce::File Processor::romFolder() const { return juce::PropertiesFile(settingsOptions()).getValue("romFolder"); }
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
    if (getSampleRate() > 0) makeEngine();
  }
  ++revision;
}
void Processor::makeEngine() {
  if (!roms) return;
  auto e = std::make_unique<k4::Engine>(roms->firmware, roms->waves, getSampleRate());
  const auto p = editedPatch();
  e->setPatch(p.data());
  auto fx = std::make_unique<k4::EffectUnit>(roms->firmware, getSampleRate());
  const auto c = readEffect(editedEffect(), submixOf(p));
  fx->set({c.type, c.p1, c.p2, c.p3}, c.pan, c.send1, c.send2);
  const juce::SpinLock::ScopedLockType sl(lock);
  std::swap(engine, e); std::swap(effects, fx); playingEffect = c;
  playing = p; dc = 0; pedal = false; std::fill(std::begin(sustained), std::end(sustained), false);
}
void Processor::prepareToPlay(double, int) { makeEngine(); lastGain = juce::Decibels::decibelsToGain(gain->load()); }
bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
  return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

// ---- patches (message thread) ----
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
  effectBase = e;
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
  showPatch(bank.patches[(size_t) current]);
}
void Processor::storeProgram() {
  const auto p = editedPatch();
  const auto e = editedEffect();
  { const juce::SpinLock::ScopedLockType sl(lock); bank.patches[(size_t) current] = p; bank.effects[(size_t) shownEffect.load()] = e; }
  ++revision;
}
void Processor::setName(const juce::String& n) {
  { const juce::SpinLock::ScopedLockType sl(lock); setPatchName(base, n); }
  ++revision;
}
PatchBank::Found Processor::loadPatches(const juce::File& f) {
  auto fresh = bank;
  const auto n = fresh.load(f);
  if (n.singles + n.effects == 0) return n;
  { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; }
  loadProgram(n.singles >= 64 ? 0 : current);
  return n;
}
bool Processor::savePatches(const juce::File& f) const {
  const auto mb = bank.toSysEx();
  return f.replaceWithData(mb.getData(), mb.getSize());
}
void Processor::timerCallback() {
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
void Processor::startPatch(const Patch& p) {
  playing = p; engine->setPatch(p.data());
  std::fill(std::begin(sustained), std::end(sustained), false);
}
void Processor::updateEffects(const Patch& p) {
  const int number = effectNumber(p), submix = submixOf(p);
  const bool shown = pending.load() < 0 && number == shownEffect && submix == shownSubmix;
  const auto c = shown ? effectControls() : readEffect(bank.effects[(size_t) number], submix);
  if (c == playingEffect) return;
  playingEffect = c;
  effects->set({c.type, c.p1, c.p2, c.p3}, c.pan, c.send1, c.send2);
}
void Processor::noteOff(int n) { if (pedal) sustained[n] = true; else engine->noteOff(n); }
void Processor::handleMidi(const juce::MidiMessage& m) {
  if (m.isNoteOn()) { sustained[m.getNoteNumber()] = false; engine->noteOn(m.getNoteNumber(), m.getVelocity()); }
  else if (m.isNoteOff()) noteOff(m.getNoteNumber());
  else if (m.isPitchWheel()) engine->bend(m.getPitchWheelValue() >> 7, m.getPitchWheelValue() & 127);
  else if (m.isChannelPressure()) engine->pressure(m.getChannelPressureValue());
  else if (m.isProgramChange()) { const int n = m.getProgramChangeNumber() & 63; incoming = bank.patches[(size_t) n]; startPatch(incoming); pending = n; }
  else if (m.isSysEx()) { Patch p; if (PatchBank::parseSingle(m.getRawData(), m.getRawDataSize(), p)) { incoming = p; startPatch(p); pending = 64; } }
  else if (m.isController()) {
    const int v = m.getControllerValue();
    switch (m.getControllerNumber()) {
      case 1: engine->wheel(v); break;
      case 7: engine->volume(v); break;
      case 64:
        pedal = v >= 64;
        if (!pedal) for (int n = 0; n < 128; ++n) if (sustained[n]) { sustained[n] = false; engine->noteOff(n); }
        break;
      case 120: case 123: pedal = false; std::fill(std::begin(sustained), std::end(sustained), false); engine->allOff(); break;
      default: break;
    }
  }
}
void Processor::processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) {
  const juce::ScopedNoDenormals noDenormals;
  const int n = audio.getNumSamples();
  audio.clear();
  keyboard.processNextMidiBuffer(midi, 0, n, true);
  const juce::SpinLock::ScopedTryLockType sl(lock);
  if (!sl.isLocked() || !engine || n == 0) return;

  if (pending.load() < 0) {                    // follow the controls
    Patch p = base;
    for (size_t i = 0; i < fxFirst; ++i) fields()[i].set(p, fieldValue(i));
    if (!std::equal(p.begin() + 10, p.end() - 1, playing.begin() + 10)) { playing = p; engine->editPatch(p.data()); }
  } else if (incoming != playing) startPatch(incoming);
  updateEffects(playing);

  const float target = juce::Decibels::decibelsToGain(gain->load(), -40.0f), step = (target - lastGain) / (float) n;
  auto* left = audio.getWritePointer(0);
  auto* right = audio.getNumChannels() > 1 ? audio.getWritePointer(1) : nullptr;
  const double dcRate = 34 / getSampleRate();  // removes the offset that one-sided waves leave
  int pos = 0;
  auto renderTo = [&](int end) {
    for (; pos < end; ++pos) {
      const double x = engine->render();
      dc += (x - dc) * dcRate;
      lastGain += step;
      double l, r;
      effects->process(x - dc, l, r);
      const double g = 0.35 * lastGain;
      if (right) { left[pos] = (float) (l * g); right[pos] = (float) (r * g); }
      else left[pos] = (float) ((l + r) * 0.5 * g);
    }
  };
  for (const auto e : midi) { renderTo(juce::jlimit(0, n, e.samplePosition)); handleMidi(e.getMessage()); updateEffects(playing); }
  renderTo(n);
  lastGain = target;
}

// ---- project state ----
void Processor::getStateInformation(juce::MemoryBlock& out) {
  auto xml = std::make_unique<juce::XmlElement>("K4State");
  const auto all = editedPatch();
  const auto effect = editedEffect();
  xml->setAttribute("version", 1);
  xml->setAttribute("program", current);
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
  auto fresh = bank;
  if (fresh.loadBytes(decode("bank")).singles == 64) { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; }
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
}
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}  // namespace k4plug

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new k4plug::Processor(); }

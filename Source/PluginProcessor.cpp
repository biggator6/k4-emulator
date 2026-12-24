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
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{f.id, 1}, f.fullName(), f.low, f.high, f.get(start),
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
    const bool first = !engine;
    std::unique_ptr<k4::Engine> old;
    { const juce::SpinLock::ScopedLockType sl(lock); old = std::move(engine); }
    old.reset();                               // the engine points into the ROM set, so it has to go first
    roms = found;
    juce::ignoreUnused(first);
    if (getSampleRate() > 0) makeEngine();
  }
  ++revision;
}
void Processor::makeEngine() {
  if (!roms) return;
  auto e = std::make_unique<k4::Engine>(roms->firmware, roms->waves, getSampleRate());
  const auto p = editedPatch();
  e->setPatch(p.data());
  const juce::SpinLock::ScopedLockType sl(lock);
  std::swap(engine, e);
  playing = p; dc = 0; pedal = false; std::fill(std::begin(sustained), std::end(sustained), false);
}
void Processor::prepareToPlay(double, int) { makeEngine(); lastGain = juce::Decibels::decibelsToGain(gain->load()); }
bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
  return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

// ---- patches (message thread) ----
Patch Processor::editedPatch() const {
  Patch p = base;
  for (size_t i = 0; i < raw.size(); ++i) fields()[i].set(p, fieldValue(i));
  updateChecksum(p);
  return p;
}
void Processor::showPatch(const Patch& p) {
  { const juce::SpinLock::ScopedLockType sl(lock); base = p; incoming = p; }
  if (pending.load() < 0) pending = 64;        // the audio thread keeps to `incoming` while the controls move
  for (auto& f : fields()) {
    auto* param = state.getParameter(f.id);
    const float v = param->convertTo0to1((float) f.get(p));
    if (! juce::approximatelyEqual(v, param->getValue())) param->setValueNotifyingHost(v);
  }
  pending = -1;
  ++revision;
}
void Processor::loadProgram(int i) {
  current = juce::jlimit(0, 63, i);
  showPatch(bank.patches[(size_t) current]);
}
void Processor::storeProgram() {
  const auto p = editedPatch();
  { const juce::SpinLock::ScopedLockType sl(lock); bank.patches[(size_t) current] = p; }
  ++revision;
}
void Processor::setName(const juce::String& n) {
  { const juce::SpinLock::ScopedLockType sl(lock); setPatchName(base, n); }
  ++revision;
}
int Processor::loadPatches(const juce::File& f) {
  auto fresh = bank;
  const int n = fresh.load(f);
  if (n == 0) return 0;
  { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; }
  loadProgram(n >= 64 ? 0 : current);
  return n;
}
bool Processor::savePatches(const juce::File& f) const {
  const auto mb = bank.toSysEx();
  return f.replaceWithData(mb.getData(), mb.getSize());
}
void Processor::timerCallback() {              // let the controls follow a patch chosen by MIDI
  const int p = pending.load();
  if (p < 0) return;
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
    for (size_t i = 0; i < raw.size(); ++i) fields()[i].set(p, fieldValue(i));
    if (!std::equal(p.begin() + 10, p.end() - 1, playing.begin() + 10)) { playing = p; engine->editPatch(p.data()); }
  } else if (incoming != playing) startPatch(incoming);

  const float target = juce::Decibels::decibelsToGain(gain->load(), -40.0f), step = (target - lastGain) / (float) n;
  auto* out = audio.getWritePointer(0);
  const double dcRate = 34 / getSampleRate();  // removes the offset that one-sided waves leave
  int pos = 0;
  auto renderTo = [&](int end) {
    for (; pos < end; ++pos) {
      const double x = engine->render();
      dc += (x - dc) * dcRate;
      lastGain += step;
      out[pos] = (float) ((x - dc) * 0.35) * lastGain;
    }
  };
  for (const auto e : midi) { renderTo(juce::jlimit(0, n, e.samplePosition)); handleMidi(e.getMessage()); }
  renderTo(n);
  lastGain = target;
  for (int c = 1; c < audio.getNumChannels(); ++c) audio.copyFrom(c, 0, audio, 0, 0, n);
}

// ---- project state ----
void Processor::getStateInformation(juce::MemoryBlock& out) {
  auto xml = std::make_unique<juce::XmlElement>("K4State");
  const auto edited = editedPatch(), all = edited;
  xml->setAttribute("version", 1);
  xml->setAttribute("program", current);
  xml->setAttribute("output", (double) gain->load());
  xml->setAttribute("patch", juce::Base64::toBase64(all.data(), all.size()));
  const auto mb = bank.toSysEx();
  xml->setAttribute("bank", juce::Base64::toBase64(mb.getData(), mb.getSize()));
  copyXmlToBinary(*xml, out);
}
void Processor::setStateInformation(const void* data, int size) {
  const auto xml = getXmlFromBinary(data, size);
  if (!xml || !xml->hasTagName("K4State")) return;
  auto decode = [&](const char* key) { juce::MemoryOutputStream o; juce::Base64::convertFromBase64(o, xml->getStringAttribute(key)); return o.getMemoryBlock(); };
  auto fresh = bank;
  if (fresh.loadBytes(decode("bank")) == 64) { const juce::SpinLock::ScopedLockType sl(lock); bank = fresh; }
  current = juce::jlimit(0, 63, xml->getIntAttribute("program"));
  auto* o = state.getParameter("output");
  o->setValueNotifyingHost(o->convertTo0to1((float) xml->getDoubleAttribute("output")));
  const auto mb = decode("patch");
  Patch p = bank.patches[(size_t) current];
  if (mb.getSize() == p.size()) std::memcpy(p.data(), mb.getData(), p.size());
  showPatch(p);
}
juce::AudioProcessorEditor* Processor::createEditor() { return new Editor(*this); }
}  // namespace k4plug

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new k4plug::Processor(); }

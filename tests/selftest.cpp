// Self test. Arguments: ROM_FOLDER BANK.syx [EVENTS.txt PROGRAM OUT.raw [SCREENSHOT.png]], or ROM_FOLDER BANK.syx SCREENSHOT.png for pictures only.
#include "PluginEditor.h"
#include <fstream>
#include <iostream>
using namespace k4plug;
static int failures = 0;
static void check(bool ok, const juce::String& what) { std::cout << (ok ? "ok    " : "FAIL  ") << what << std::endl; failures += !ok; }
static float play(Processor& p, juce::MidiBuffer m, int blocks) {
  juce::AudioBuffer<float> b(2, 256); float peak = 0;
  for (int i = 0; i < blocks; ++i) { p.processBlock(b, m); m.clear(); peak = juce::jmax(peak, b.getMagnitude(0, 256)); }
  return peak;
}
static juce::MidiBuffer one(const juce::MidiMessage& m) { juce::MidiBuffer b; b.addEvent(m, 0); return b; }
static const Field& find(const std::vector<Field>& list, const juce::String& id) { for (auto& f : list) if (f.id == id) return f; std::abort(); }
static void multisAndDrums(Processor& p, const PatchBank& expected, const juce::File& bankFile) {
  using M = juce::MidiMessage;
  p.loadPatches(bankFile);
  auto quiet = [&] { for (int c = 1; c <= 16; ++c) play(p, one(M::allNotesOff(c)), 1); return play(p, {}, 1500); };
  int sounding = 0, same = 0;
  for (int i = 0; i < 64; ++i) {
    p.loadMulti(i); same += p.name() == patchName(expected.multis[(size_t) i].data());
    float peak = 0;
    for (int note : {48, 72}) { peak = juce::jmax(peak, play(p, one(M::noteOn(1, note, 0.9f)), 150)); play(p, one(M::allNotesOff(1)), 60); }
    sounding += peak > 0.003f;
  }
  check(same == 64 && sounding == 64, "multis that sound: " + juce::String(sounding) + "/64");

  // One section, on channel 3, upper half of the keyboard, loud notes only.
  auto set = [&](int section, const char* id, int v) { p.setMultiValue(find(sectionFields(), id), sectionStart(section), v); };
  p.loadMulti(0);
  for (int s = 0; s < 8; ++s) set(s, "mute", 1);
  set(2, "mute", 0); set(2, "channel", 2); set(2, "source", 1); set(2, "low", 60); set(2, "high", 127); set(2, "velocity", 1); set(2, "single", 1); set(2, "level", 100);
  quiet();
  auto level = [&](const M& m) { const float v = play(p, one(m), 60); quiet(); return v; };
  const float yes = level(M::noteOn(3, 64, (juce::uint8) 100));
  const float wrongChannel = level(M::noteOn(1, 64, (juce::uint8) 100)), below = level(M::noteOn(3, 59, (juce::uint8) 100)), soft = level(M::noteOn(3, 64, (juce::uint8) 40));
  p.keyboard.noteOn(1, 64, 0.9f); const float window = play(p, {}, 60); p.keyboard.noteOff(1, 64, 0); quiet();
  set(2, "source", 2); p.keyboard.noteOn(1, 64, 0.9f); const float both = play(p, {}, 60); p.keyboard.noteOff(1, 64, 0); quiet();
  const float limit = yes * 0.02f;
  check(yes > 0.01f && both > 0.01f && juce::jmax(wrongChannel, below, soft, window) < limit, "sections follow channel, zone, velocity and key source");
  set(2, "level", 40); const float less = level(M::noteOn(3, 64, (juce::uint8) 100)); set(2, "level", 100);
  check(less < 0.7f * yes && less > 0.0f, "section level works");

  p.setName("Mine"); p.storeProgram();
  juce::MemoryBlock st; p.getStateInformation(st);
  { Processor q; q.setStateInformation(st.getData(), (int) st.getSize());
    check(q.multiMode() && q.multiProgram() == 0 && q.name() == "Mine" && q.multiValue(find(sectionFields(), "channel"), sectionStart(2)) == 2
          && q.memory().multis == p.memory().multis && q.memory().drums == p.memory().drums, "multis and drums survive save and reload"); }

  play(p, one(M::programChange(1, 64 + 9)), 1); juce::MessageManager::getInstance()->runDispatchLoopUntil(150);
  check(p.multiMode() && p.multiProgram() == 9 && p.name() == patchName(expected.multis[9].data()), "program change 65-128 selects a multi");

  int drums = 0;
  p.loadProgram(0); quiet();
  for (int k = 0; k < 61; ++k) { drums += play(p, one(M::noteOn(10, 36 + k, 0.95f)), 60) > 0.003f; play(p, one(M::noteOff(10, 36 + k)), 40); }
  check(drums >= 60, "drum keys that sound: " + juce::String(drums) + "/61");
  auto& level1 = find(drumKeyFields(), "level1"); auto& level2 = find(drumKeyFields(), "level2");
  quiet(); p.setDrumValue(level1, drumKeyStart(0), 0); p.setDrumValue(level2, drumKeyStart(0), 0);
  check(level(M::noteOn(10, 36, 0.95f)) < 0.002f, "drum key settings work");

  { PatchBank q; auto n = PatchBank().loadBytes(q.toSysEx()); check(n.singles == 64 && n.effects == 32 && n.multis == 0 && n.drums == 0, "a bank without multis stays without");
    level1.set(q.drums.data() + drumKeyStart(3), 77); q.haveDrums = true; PatchBank c; n = c.loadBytes(q.toSysEx());
    check(n.drums == 1 && level1.get(c.drums.data() + drumKeyStart(3)) == 77 && n.effects == 32, "drums can be saved by themselves"); }
  p.loadPatches(bankFile); p.loadProgram(0); quiet();
}
// The XD-5 set, with or without its files in the ROM folder.
static void xd5Waves(Processor& p) {
  using M = juce::MidiMessage;
  const bool have = p.romSet()->hasXd5();
  const auto before = p.memory();
  auto set = [&](const char* id, int v) { auto* q = p.state.getParameter(id); q->setValueNotifyingHost(q->convertTo0to1((float) v)); };
  auto quiet = [&] { for (int c : {1, 10}) play(p, one(M::allNotesOff(c)), 1); play(p, {}, 700); };
  p.loadProgram(0); quiet();
  { const auto init = initPatch(); p.setName("XD"); for (auto& f : fields()) if (f.group != "fx" && f.id != "effect") set(f.id.toRawUTF8(), f.get(init)); }
  const auto wave = bindWave(p, bindParameter(p, "s1Wave"), bindParameter(p, "s1Set"));
  wave.change(255); check(wave.get() == 255 && wave.show(255) == "256" && !p.missesXd5(-1), "the last K4 wave can be chosen");
  wave.change(256); check(wave.get() == (have ? 256 : 255), have ? "the XD-5 waves follow it" : "without XD-5 files the list ends there");
  int sounding = 0, shared = 0, drumsSounding = 0;
  auto& w1 = find(drumKeyFields(), "wave1"); auto& s1 = find(drumKeyFields(), "set1"); auto& l1 = find(drumKeyFields(), "level1"); auto& l2 = find(drumKeyFields(), "level2");
  const int gap = have ? 60 : 250;             // long enough that the tail of an effect is not taken for a silent wave
  set("s1Set", 1); set("s1Release", 0); p.setDrumValue(l1, drumKeyStart(0), 100); p.setDrumValue(l2, drumKeyStart(0), 0); p.setDrumValue(s1, drumKeyStart(0), 1);
  const int drumChannel = (p.memory().drums[0] & 15) + 1;
  for (int i = 0; i < k4::xd5::kCount; ++i) {
    set("s1Wave", i); shared += !p.missesXd5(-1);
    sounding += play(p, one(M::noteOn(1, 60, 1.0f)), 12) > 0.01f; play(p, one(M::noteOff(1, 60)), gap);
    p.setDrumValue(w1, drumKeyStart(0), i);
    drumsSounding += play(p, one(M::noteOn(drumChannel, 36, 1.0f)), 12) > 0.01f; play(p, one(M::noteOff(drumChannel, 36)), gap);
  }
  const int expected = have ? k4::xd5::kCount : 9;             // nine waves are in the K4's ROMs too
  check(sounding == expected && drumsSounding == expected && shared == expected, "XD-5 waves that sound: " + juce::String(sounding) + " in singles, " + juce::String(drumsSounding) + " in drums, of " + juce::String(expected));
  set("s1Wave", 40); p.storeProgram();
  juce::MemoryBlock st; p.getStateInformation(st);
  { Processor q; q.setStateInformation(st.getData(), (int) st.getSize());
    check(q.editedPatch() == p.editedPatch() && q.drumWave(0, 0) == 256 + 82 && q.fieldValue((size_t) Target::parse("s1Set")->index) == 1, "XD-5 waves survive save and reload"); }
  auto tmp = juce::File::createTempFile("syx"); p.savePatches(tmp);
  { PatchBank b; b.load(tmp); check(k4::waveNumber(b.patches[0][34], b.patches[0][38]) == 296 && k4::waveNumber(b.drums[drumKeyStart(0)], b.drums[drumKeyStart(0) + 2]) == 256 + 82, "and in a saved bank"); }
  const auto mb = before.toSysEx(); tmp.replaceWithData(mb.getData(), mb.getSize()); p.loadPatches(tmp); tmp.deleteFile(); quiet();
  check(p.editedPatch() == before.patches[0] && p.memory().drums == before.drums, "K4 sounds come back unchanged");
}
static void factorySounds(const juce::File& roms, const juce::File& bankFile) {
  const auto dir = juce::File::createTempFile("k4"); dir.createDirectory();
  const juce::String first = [&] { PatchBank b; b.load(bankFile); return patchName(b.patches[0]); }();
  juce::MemoryBlock empty;
  { PatchBank b; check(b.loadFactory(dir).isEmpty() && b.empty(), "an empty folder has no factory sounds"); }
  PatchBank other; for (auto& p : other.patches) setPatchName(p, "Other");
  const auto write = [&](const char* name, const PatchBank& b) { const auto mb = b.toSysEx(); dir.getChildFile(name).replaceWithData(mb.getData(), mb.getSize()); };
  write("a.syx", other);
  { PatchBank b; check(b.loadFactory(dir) == "a.syx", "the only bank in the folder is used"); }
  write("b.syx", other);
  { PatchBank b; check(b.loadFactory(dir).isEmpty() && b.empty(), "with several unknown banks none is picked"); }
  write("My factory set.syx", other);
  { PatchBank b; check(b.loadFactory(dir) == "My factory set.syx", "a bank named factory is used"); }
  { juce::ZipFile::Builder z; z.addFile(bankFile, 9, "x/sounds.syx"); juce::FileOutputStream os(dir.getChildFile("k4.zip")); z.writeToStream(os, nullptr); }
  { PatchBank b; check(b.loadFactory(dir) == "sounds.syx" && patchName(b.patches[0]) == first && b.haveMultis && b.haveDrums, "the K4 factory bank is recognised, also in a zip"); }

  // As in a music app: with ROMs and bank in one folder, a new instance starts with the factory sounds.
  for (const auto& f : roms.findChildFiles(juce::File::findFiles, false, "*.bin;*.zip")) f.copyFileTo(dir.getChildFile(f.getFileName()));
  Processor q; const auto before = q.romFolder(); q.setRomFolder(dir);
  { Processor n; check(n.romsLoaded() && n.slotPatchName(0) == first && n.name() == first && !n.edited() && n.memory().haveMultis, "a new instance starts with the factory sounds");
    n.setPlayConfigDetails(0, 2, 48000, 256); n.prepareToPlay(48000, 256); check(play(n, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 150) > 0.003f, "and plays them");
    // A project with its own bank keeps it.
    const auto syx = dir.getChildFile("a.syx"); n.loadPatches(syx); n.loadProgram(3); juce::MemoryBlock st; n.getStateInformation(st);
    Processor r; r.setStateInformation(st.getData(), (int) st.getSize()); check(r.slotPatchName(0) == "Other" && r.program() == 3, "a saved project keeps its own bank"); }
  dir.getChildFile("k4.zip").deleteFile();
  for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.syx")) f.deleteFile();
  { Processor e; const bool none = e.memory().empty(); e.getStateInformation(empty); check(none, "without a bank file it starts empty"); }
  bankFile.copyFileTo(dir.getChildFile("factory.syx"));
  { Processor e; e.setStateInformation(empty.getData(), (int) empty.getSize()); check(e.name() == first && e.program() == 0, "a project saved while empty gets the factory sounds"); }
  q.setRomFolder(before);
  dir.deleteRecursively();
}
static void midiLearn(Processor& p) {
  using M = juce::MidiMessage;
  auto cc = [&](int n, int v) { play(p, one(M::controllerEvent(5, n, v)), 1); juce::MessageManager::getInstance()->runDispatchLoopUntil(120); };
  auto value = [&](const char* id) { return p.fieldValue((size_t) Target::parse(id)->index); };
  auto sectionLevel = [&] { return p.multiValue(find(sectionFields(), "level"), sectionStart(2)); };
  const auto level3 = Target{Target::multi, &find(sectionFields(), "level"), sectionStart(2), 0}.id();
  const auto drum = Target{Target::drums, &find(drumKeyFields(), "tune2"), drumKeyStart(5), 0}.id();
  const auto send = Target{Target::multiEffect, &find(laneFields(), "fxSend1"), laneStart(7), 0}.id();
  int known = 0, count = 0;
  auto round = [&](const Target& t) { ++count; const auto r = Target::parse(t.id()); known += r && r->id() == t.id() && r->field == t.field && r->offset == t.offset && r->kind == t.kind; };
  for (auto& f : fields()) round({Target::parameter, &f, 0, 0});
  for (int s = 0; s < 8; ++s) { for (auto& f : sectionFields()) round({Target::multi, &f, sectionStart(s), 0}); for (auto& f : laneFields()) round({Target::multiEffect, &f, laneStart(s), 0}); }
  for (int k = 0; k < 61; ++k) for (auto& f : drumKeyFields()) round({Target::drums, &f, drumKeyStart(k), 0});
  check(known == count && !Target::parse("nothing") && !Target::parse("multi/3/level"), "MIDI learn names are unique and stable: " + juce::String(known));

  p.loadProgram(0);
  for (auto& [id, n] : std::vector<std::pair<juce::String, int>>{{"f1Cutoff", 20}, {"s1Mute", 21}, {level3, 20}, {drum, 22}, {send, 23}, {"output", 7}, {"fxPan", 1}}) { p.learn(id); cc(n, 64); }
  check(p.ccLinks().size() == 7 && p.learning().isEmpty() && p.linkedCc("f1Cutoff") == 20, "controllers are learned");
  cc(20, 0); const int low = value("f1Cutoff"); cc(20, 127); const int high = value("f1Cutoff");
  cc(21, 127); const bool muted = value("s1Mute") == 1; cc(21, 0);
  check(low == 0 && high == 100 && muted && value("s1Mute") == 0, "a controller covers the whole range");
  play(p, one(M::controllerEvent(1, 20, 0)), 1);
  check(value("f1Cutoff") == 0, "a controller works at once, before the window follows");
  cc(1, 127); cc(7, 0);
  check(value("fxPan") == 14 && p.state.getRawParameterValue("output")->load() < -39.0f, "a learned controller replaces its usual job"); cc(7, 98); cc(1, 64);
  p.loadMulti(0); const int cutoff = value("f1Cutoff");
  cc(20, 127); const int full = sectionLevel(); cc(20, 0);
  cc(22, 0); cc(23, 127);
  check(full == 100 && sectionLevel() == 0 && value("f1Cutoff") == cutoff && p.drumValue(find(drumKeyFields(), "tune2"), drumKeyStart(5)) == 0
        && p.multiEffectValue(find(laneFields(), "fxSend1"), laneStart(7)) == 100, "multi, effect and drum settings follow controllers");
  juce::MemoryBlock st; p.getStateInformation(st);
  { Processor q; q.setStateInformation(st.getData(), (int) st.getSize()); check(q.ccLinks().size() == 7 && q.linkedCc(drum) == 22, "MIDI links are saved with the project"); }
  p.learn("f1Cutoff"); cc(30, 5); check(p.linkedCc("f1Cutoff") == 30 && p.ccLinks().size() == 7, "learning again moves the link");
  p.learn("f1Res"); p.learn({}); cc(31, 5); check(p.linkedCc("f1Res") == -1, "learning can be cancelled");
  p.forget("f1Cutoff"); check(p.linkedCc("f1Cutoff") == -1, "a link can be removed");
  p.forgetAll();
}
static void snapshot(juce::Component& c, const juce::File& f) {
  juce::PNGImageFormat png; juce::FileOutputStream os{f}; os.setPosition(0); os.truncate();
  png.writeImageToStream(c.createComponentSnapshot(c.getLocalBounds(), true, 1.0f), os);
}
static void click(juce::Component& c, const juce::String& text) {
  if (auto* b = dynamic_cast<juce::TextButton*>(&c); b && b->getButtonText() == text) { if (b->getClickingTogglesState()) b->setToggleState(!b->getToggleState(), juce::dontSendNotification); b->onClick(); }
  for (auto* child : c.getChildren()) click(*child, text);
}
static bool openWaves(juce::Component& c) {
  if (auto* w = dynamic_cast<WaveView*>(&c); w && w->isVisible()) { w->browse(); return true; }
  for (auto* child : c.getChildren()) if (openWaves(*child)) return true;
  return false;
}
static void closeBoxes(juce::Component& c) {
  if (auto* b = dynamic_cast<juce::CallOutBox*>(&c)) { b->dismiss(); juce::MessageManager::getInstance()->runDispatchLoopUntil(200); return; }
  for (int i = c.getNumChildComponents(); --i >= 0;) closeBoxes(*c.getChildComponent(i));
}
template <class T> static T* findChild(juce::Component& c, const std::function<bool(T&)>& ok) {
  if (auto* t = dynamic_cast<T*>(&c); t && t->isVisible() && ok(*t)) return t;
  for (auto* child : c.getChildren()) if (child->isVisible()) if (auto* t = findChild<T>(*child, ok)) return t;
  return nullptr;
}
static void drag(juce::Component& c, juce::Point<float> from, juce::Point<float> to) {
  const auto now = juce::Time::getCurrentTime();
  const auto event = [&](juce::Point<float> at) {
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                            juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, from, now, 1, at != from); };
  c.mouseDown(event(from)); c.mouseDrag(event(to)); c.mouseUp(event(to));
}
static void window(Processor& p) {
  p.loadProgram(17);
  std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
  auto wait = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(200); };
  auto knob = [&](const char* id) { return findChild<Knob>(*ed, [id](Knob& k) { return k.binding.id == id; }); };
  auto value = [&](const char* id) { return p.fieldValue((size_t) Target::parse(id)->index); };
  auto same = [&] { return p.editedPatch() == p.memory().patches[17]; };
  wait(); check(same() && !p.edited(), "opening the window changes nothing");
  knob("f1Cutoff")->setValue(33, juce::sendNotificationSync); check(value("f1Cutoff") == 33 && p.edited(), "a knob moves its setting");
  { auto* v = findChild<EnvelopeView>(*ed, [](EnvelopeView& e) { return e.getTitle() == "Source 1 envelope" && e.getWidth() > 200; });
    const int d = value("s1Decay"), r = value("s1Release"); drag(*v, {80, 85}, {130, 40});
    check(value("s1Decay") > d && value("s1Sustain") > 30 && value("s1Release") == r, "the envelope can be dragged"); }
  { auto* v = findChild<FilterView>(*ed, [](FilterView&) { return true; }); drag(*v, {50, 50}, {90, 20}); check(value("f1Cutoff") > 33 && value("f1Res") > 0, "the filter picture can be dragged"); }
  auto& panel = *ed->getChildComponent(0);
  auto middle = [&](juce::Component& c) { return panel.getLocalArea(&c, c.getLocalBounds()).getCentre(); };
  auto* attack = knob("s1Attack"); click(*ed, "MIDI learn"); wait();
  auto* overlay = dynamic_cast<LearnOverlay*>(panel.getComponentAt(middle(*attack)));
  check(overlay && !dynamic_cast<LearnOverlay*>(panel.getComponentAt(100, 70)), "MIDI learn catches controls and leaves the rest usable");
  if (overlay) drag(*overlay, middle(*attack).toFloat(), middle(*attack).toFloat());
  check(p.learning() == "s1Attack", "clicking a control waits for a controller");
  play(p, one(juce::MidiMessage::controllerEvent(1, 74, 9)), 1); wait(); play(p, one(juce::MidiMessage::controllerEvent(1, 74, 127)), 1); wait();
  check(p.linkedCc("s1Attack") == 74 && value("s1Attack") == 100 && juce::roundToInt(attack->getValue()) == 100, "the knob follows the learned controller");
  click(*ed, "MIDI learn"); p.forgetAll();
  click(*ed, "Multis"); wait(); check(p.multiMode(), "the multi tab starts the multi");
  { auto& low = find(sectionFields(), "low"); auto& high = find(sectionFields(), "high");
    auto* v = findChild<ZoneView>(*ed, [](ZoneView&) { return true; }); p.setMultiValue(low, sectionStart(0), 0); p.setMultiValue(high, sectionStart(0), 127);
    drag(*v, {1, 5}, {(float) v->getWidth() / 2, 5}); check(p.multiValue(low, sectionStart(0)) > 55 && p.multiValue(high, sectionStart(0)) == 127, "key zones can be dragged"); }
  for (const char* page : {"Drums", "Singles", "Multis", "Drums", "Singles"}) { click(*ed, page); wait(); }
  p.loadProgram(17);
}
static void pictures(Processor& p, const juce::File& png) {
  p.loadProgram(17);
  std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
  juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
  ed->addToDesktop(0); ed->setVisible(true); ed->toFront(true);
  play(p, one(juce::MidiMessage::allNotesOff(1)), 1);
  auto wait = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(200); };
  auto save = [&](const char* name) { wait(); snapshot(*ed, png.getSiblingFile(png.getFileNameWithoutExtension() + name + ".png")); };
  save("");
  p.learn("f1Cutoff"); play(p, one(juce::MidiMessage::controllerEvent(1, 74, 64)), 1); wait();
  p.learn("f1Res"); play(p, one(juce::MidiMessage::controllerEvent(1, 71, 32)), 1); wait();
  p.loadProgram(17); click(*ed, "MIDI learn"); p.learn("s1Attack"); save("_learn"); p.learn({}); click(*ed, "MIDI learn");
  openWaves(*ed); save("_waves"); click(*ed, "XD-5"); save("_xd5"); closeBoxes(*ed);
  click(*ed, "Multis"); save("_multis"); click(*ed, "Drums"); save("_drums");
}
int main(int argc, char** argv) {
  juce::ScopedJuceInitialiser_GUI gui;
  if (argc < 3) return 2;
  juce::MessageManager::getInstance();
  const juce::File roms(argv[1]), bankFile(argv[2]);
  Processor p;
  const auto usersFolder = p.romFolder();
  p.setPlayConfigDetails(0, 2, 48000, 256);
  if (!p.romsLoaded()) { p.prepareToPlay(48000, 256); check(play(p, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 20) == 0.0f, "silent without ROMs"); }
  p.setRomFolder(roms); check(p.romsLoaded(), "ROMs found: " + p.romMessage());
  p.prepareToPlay(48000, 256);
  check(play(p, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 100) > 0.01f, "Init patch sounds");
  play(p, one(juce::MidiMessage::allNotesOff(1)), 400);
  { const auto n = p.loadPatches(bankFile); check(n.singles == 64 && n.effects >= 31 && n.multis == 64 && n.drums == 1, "patches loaded: " + juce::String(n.singles) + ", effects: " + juce::String(n.effects)); }

  if (argc == 4) { pictures(p, juce::File(argv[3])); return 0; }   // only the screenshots

  PatchBank expected; expected.load(bankFile);
  int same = 0, sameFx = 0, sounding = 0;
  for (int i = 0; i < 64; ++i) {
    p.loadProgram(i);
    const auto e = p.editedPatch();
    same += e == expected.patches[(size_t) i];
    sameFx += p.editedEffect() == expected.effects[(size_t) effectNumber(e)];
    sounding += play(p, one(juce::MidiMessage::noteOn(1, 60, 0.8f)), 180) > 0.003f;
    play(p, one(juce::MidiMessage::allNotesOff(1)), 100);
  }
  check(same == 64, "patch -> controls -> patch is identical: " + juce::String(same) + "/64");
  check(sameFx == 64, "effect -> controls -> effect is identical: " + juce::String(sameFx) + "/64");
  check(sounding >= 63, "patches that sound: " + juce::String(sounding) + "/64");

  p.loadProgram(5);
  auto* cut = p.state.getParameter("s1Level"); cut->setValueNotifyingHost(0.25f); p.setName("Edited");
  const auto edited = p.editedPatch();
  juce::MemoryBlock st; p.getStateInformation(st);
  { Processor q; q.setPlayConfigDetails(0, 2, 44100, 512); q.setStateInformation(st.getData(), (int) st.getSize());
    check(q.editedPatch() == edited && q.name() == "Edited" && q.program() == 5 && q.slotPatchName(63) == p.slotPatchName(63), "project state survives save and reload"); }
  p.loadProgram(5); check(p.editedPatch() != edited, "Revert discards edits");
  auto tmp = juce::File::createTempFile("syx"); p.savePatches(tmp);
  { Processor q; const auto n = q.loadPatches(tmp); bool fx = true;
    for (int i = 0; i < 64; ++i) { p.loadProgram(i); q.loadProgram(i); fx = fx && p.editedEffect() == q.editedEffect(); }
    check(n.singles == 64 && n.effects == 32 && fx && q.slotPatchName(17) == p.slotPatchName(17), "saved bank loads again, with its effects");
    juce::MemoryBlock a, b; bankFile.loadFileAsData(a); tmp.loadFileAsData(b);
    if (bankFile.hasFileExtension("syx")) check(a.getSize() == b.getSize(), "saved bank is a full K4 dump"); }
  tmp.deleteFile();

  juce::MidiBuffer m; m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0); m.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 1); m.addEvent(juce::MidiMessage::noteOff(1, 60), 2);
  p.loadProgram(12); play(p, m, 300);
  const float held = play(p, {}, 40); play(p, one(juce::MidiMessage::controllerEvent(1, 64, 0)), 900);
  check(held > 0.01f && play(p, {}, 40) < held * 0.05f, "hold pedal holds and releases");
  play(p, one(juce::MidiMessage::programChange(1, 17)), 1);
  juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
  check(p.program() == 17 && p.name() == p.slotPatchName(17), "program change moves the controls");

  // Effects: a delay is heard after the note has gone, panning moves the sound, and every type stays in range.
  auto set = [&](const char* id, int v) { auto* q = p.state.getParameter(id); q->setValueNotifyingHost(q->convertTo0to1((float) v)); };
  p.loadProgram(62); play(p, one(juce::MidiMessage::allNotesOff(1)), 900);
  auto sides = [&] { juce::AudioBuffer<float> b(2, 256); auto m = one(juce::MidiMessage::noteOn(1, 60, 1.0f)); float l = 0, r = 0;
    for (int i = 0; i < 100; ++i) { p.processBlock(b, m); m.clear(); l = juce::jmax(l, b.getMagnitude(0, 0, 256)); r = juce::jmax(r, b.getMagnitude(1, 0, 256)); }
    play(p, one(juce::MidiMessage::allNotesOff(1)), 900); return std::pair(l, r); };
  set("fxSend1", 0); set("fxSend2", 0); set("fxPan", 0); play(p, {}, 60); const auto a = sides(); set("fxPan", 14); play(p, {}, 60); const auto b = sides(); set("fxPan", 7);
  check(a.first > 20 * a.second && b.second > 20 * b.first, "pan moves the sound from left to right");
  bool fine = true, heard = true;
  for (int t = 0; t < 16; ++t) for (int v : {0, 1}) {
    set("fxType", t); set("fx1", v ? 7 : 3); set("fx2", v ? 7 : 4); set("fx3", v ? 31 : 12); set("fxSend1", 100); set("fxSend2", 100);
    play(p, {}, 60); play(p, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 4); 
    const float tail = play(p, one(juce::MidiMessage::allNotesOff(1)), 300);
    fine = fine && tail < 4.0f; heard = heard && tail > 0.001f;
  }
  check(fine && heard, "all 16 effects sound and stay in range");
  multisAndDrums(p, expected, bankFile);
  xd5Waves(p);
  midiLearn(p); window(p); factorySounds(roms, bankFile);
  p.loadPatches(bankFile);

  if (argc > 5) {
    p.loadProgram(juce::String(argv[4]).getIntValue()); p.prepareToPlay(48000, 256);
    juce::MidiBuffer all; std::ifstream f(argv[3]); double t, last = 0; std::string x;
    while (f >> t >> x) if (x.size() == 6) { juce::MemoryBlock b; b.loadFromHexString(x); all.addEvent(b.getData(), 3, juce::roundToInt(t / 1e6 * 48000)); last = t / 1e6; }
    const int len = (int) ((last + 3) * 48000);
    juce::AudioBuffer<float> out(2, len), b(2, 256);
    for (int s = 0; s + 256 <= len; s += 256) { juce::MidiBuffer part; part.addEvents(all, s, 256, -s); p.processBlock(b, part); out.copyFrom(0, s, b, 0, 0, 256); out.copyFrom(1, s, b, 1, 0, 256); }
    std::ofstream o(argv[5], std::ios::binary);   // interleaved stereo, 32-bit float
    for (int i = 0; i < len; ++i) for (int c = 0; c < 2; ++c) { const float x = out.getSample(c, i); o.write((const char*) &x, 4); }
  }
  if (argc > 6) pictures(p, juce::File(argv[6]));
  if (usersFolder.isDirectory()) p.setRomFolder(usersFolder);   // the test must not change the plugin's settings
  std::cout << (failures ? "FAILED" : "all passed") << std::endl;
  return failures != 0;
}

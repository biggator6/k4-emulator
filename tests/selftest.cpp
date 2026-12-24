// Self test. Arguments: ROM_FOLDER BANK.syx [EVENTS.txt PROGRAM OUT.wav] [SCREENSHOT.png]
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
int main(int argc, char** argv) {
  juce::ScopedJuceInitialiser_GUI gui;
  if (argc < 3) return 2;
  juce::MessageManager::getInstance();
  const juce::File roms(argv[1]), bankFile(argv[2]);
  Processor p;
  p.setPlayConfigDetails(0, 2, 48000, 256);
  if (!p.romsLoaded()) { p.prepareToPlay(48000, 256); check(play(p, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 20) == 0.0f, "silent without ROMs"); }
  p.setRomFolder(roms); check(p.romsLoaded(), "ROMs found: " + p.romMessage());
  p.prepareToPlay(48000, 256);
  check(play(p, one(juce::MidiMessage::noteOn(1, 60, 1.0f)), 100) > 0.01f, "Init patch sounds");
  play(p, one(juce::MidiMessage::allNotesOff(1)), 400);
  check(p.loadPatches(bankFile) == 64, "64 patches loaded");

  PatchBank expected; expected.load(bankFile);
  int same = 0, sounding = 0;
  for (int i = 0; i < 64; ++i) {
    p.loadProgram(i);
    const auto e = p.editedPatch();
    same += e == expected.patches[(size_t) i];
    sounding += play(p, one(juce::MidiMessage::noteOn(1, 60, 0.8f)), 180) > 0.003f;
    play(p, one(juce::MidiMessage::allNotesOff(1)), 100);
  }
  check(same == 64, "patch -> controls -> patch is identical: " + juce::String(same) + "/64");
  check(sounding >= 63, "patches that sound: " + juce::String(sounding) + "/64");

  p.loadProgram(5);
  auto* cut = p.state.getParameter("s1Level"); cut->setValueNotifyingHost(0.25f); p.setName("Edited");
  const auto edited = p.editedPatch();
  juce::MemoryBlock st; p.getStateInformation(st);
  { Processor q; q.setPlayConfigDetails(0, 2, 44100, 512); q.setStateInformation(st.getData(), (int) st.getSize());
    check(q.editedPatch() == edited && q.name() == "Edited" && q.program() == 5 && q.slotPatchName(63) == p.slotPatchName(63), "project state survives save and reload"); }
  p.loadProgram(5); check(p.editedPatch() != edited, "Revert discards edits");
  auto tmp = juce::File::createTempFile("syx"); p.savePatches(tmp);
  { Processor q; check(q.loadPatches(tmp) == 64 && q.slotPatchName(17) == p.slotPatchName(17), "saved bank loads again"); }
  tmp.deleteFile();

  juce::MidiBuffer m; m.addEvent(juce::MidiMessage::controllerEvent(1, 64, 127), 0); m.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 1); m.addEvent(juce::MidiMessage::noteOff(1, 60), 2);
  p.loadProgram(12); play(p, m, 300);
  const float held = play(p, {}, 40); play(p, one(juce::MidiMessage::controllerEvent(1, 64, 0)), 900);
  check(held > 0.01f && play(p, {}, 40) < held * 0.05f, "hold pedal holds and releases");
  play(p, one(juce::MidiMessage::programChange(1, 17)), 1);
  juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
  check(p.program() == 17 && p.name() == p.slotPatchName(17), "program change moves the controls");

  if (argc > 5) {
    p.loadProgram(juce::String(argv[4]).getIntValue()); p.prepareToPlay(48000, 256);
    juce::MidiBuffer all; std::ifstream f(argv[3]); double t, last = 0; std::string x;
    while (f >> t >> x) if (x.size() == 6) { juce::MemoryBlock b; b.loadFromHexString(x); all.addEvent(b.getData(), 3, juce::roundToInt(t / 1e6 * 48000)); last = t / 1e6; }
    const int len = (int) ((last + 3) * 48000);
    juce::AudioBuffer<float> out(2, len), b(2, 256);
    for (int s = 0; s + 256 <= len; s += 256) { juce::MidiBuffer part; part.addEvents(all, s, 256, -s); p.processBlock(b, part); out.copyFrom(0, s, b, 0, 0, 256); out.copyFrom(1, s, b, 1, 0, 256); }
    std::ofstream o(argv[5], std::ios::binary); o.write((const char*) out.getReadPointer(0), len * 4);
  }
  if (argc > 6) {
    p.loadProgram(17);
    std::unique_ptr<juce::AudioProcessorEditor> ed(p.createEditor());
    juce::MessageManager::getInstance()->runDispatchLoopUntil(200);
    juce::PNGImageFormat png; juce::FileOutputStream os{juce::File(argv[6])}; os.setPosition(0); os.truncate();
    png.writeImageToStream(ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f), os);
  }
  std::cout << (failures ? "FAILED" : "all passed") << std::endl;
  return failures != 0;
}

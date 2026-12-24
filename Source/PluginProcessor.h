#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PatchBank.h"
#include "RomSet.h"
#include "k4engine.h"

namespace k4plug {
class Processor : public juce::AudioProcessor, private juce::Timer {
 public:
  Processor();
  ~Processor() override;

  // ---- used by the editor (message thread) ----
  bool romsLoaded() const { return roms != nullptr; }
  juce::String romMessage() const { return romText; }
  void setRomFolder(const juce::File&);
  juce::File romFolder() const;
  int program() const { return current; }
  void loadProgram(int);                       // also discards unsaved edits
  void storeProgram();                         // writes the edits into the current slot
  juce::String name() const { return patchName(base); }
  void setName(const juce::String&);
  juce::String slotPatchName(int i) const { return patchName(bank.patches[(size_t) i]); }
  int loadPatches(const juce::File&);
  bool savePatches(const juce::File&) const;
  Patch editedPatch() const;
  int fieldValue(size_t i) const { return juce::roundToInt(raw[i]->load()); }
  juce::AudioProcessorValueTreeState state;
  juce::MidiKeyboardState keyboard;
  std::atomic<int> revision{0};                // changes when the bank, program or name does

  // ---- AudioProcessor ----
  void prepareToPlay(double, int) override;
  void releaseResources() override {}
  bool isBusesLayoutSupported(const BusesLayout&) const override;
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
  using AudioProcessor::processBlock;
  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }
  const juce::String getName() const override { return "K4 Emulation"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return 5; }
  int getNumPrograms() override { return 1; }  // K4 patches are chosen in the window or by MIDI program change
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}
  void getStateInformation(juce::MemoryBlock&) override;
  void setStateInformation(const void*, int) override;

 private:
  void timerCallback() override;
  void makeEngine();
  void showPatch(const Patch&);                // moves every control to match
  void handleMidi(const juce::MidiMessage&);
  void noteOff(int note);
  void startPatch(const Patch&);
  static juce::PropertiesFile::Options settingsOptions();

  std::vector<std::atomic<float>*> raw;
  std::atomic<float>* gain = nullptr;
  PatchBank bank;
  Patch base = initPatch();                    // name and unused bits of the patch being edited
  int current = 0;
  std::shared_ptr<const RomSet> roms;
  juce::String romText;

  juce::SpinLock lock;                         // guards everything below, plus bank and base, against the audio thread
  std::unique_ptr<k4::Engine> engine;
  Patch playing{}, incoming{};                 // incoming: a patch chosen by MIDI, waiting for the controls to follow
  std::atomic<int> pending{-1};                // its slot, or 64 for a patch received as SysEx
  bool pedal = false, sustained[128]{};
  double dc = 0;
  float lastGain = 0;
};
}  // namespace k4plug

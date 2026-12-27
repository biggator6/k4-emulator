#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <optional>
#include "PatchBank.h"
#include "RomSet.h"
#include "k4effects.h"
#include "k4engine.h"

namespace k4plug {
// Anything a MIDI controller can be linked to: a host parameter, or a byte field of the multi, its effect or the drums.
struct Target {
  enum Kind { parameter, multi, multiEffect, drums };
  Kind kind = parameter;
  const Field* field = nullptr;                // null for the output level
  size_t offset = 0;                           // where the section, submix or drum key starts
  int index = 0;                               // position among the parameters; the output level comes last
  juce::String id() const;                     // stable name, used in projects
  static std::optional<Target> parse(const juce::String& id);
};
struct CcLink { int cc; Target target; };

class Processor : public juce::AudioProcessor, private juce::Timer {
 public:
  Processor();
  ~Processor() override;

  // ---- used by the editor (message thread) ----
  bool romsLoaded() const { return roms != nullptr; }
  juce::String romMessage() const { return romText; }
  void setRomFolder(const juce::File&);
  juce::File romFolder() const;
  bool multiMode() const { return inMulti.load(); }
  int program() const { return current; }      // the selected single, 0-63
  int multiProgram() const { return currentMulti; }
  void loadProgram(int);                       // also discards unsaved edits
  void loadMulti(int);                         // the same for multis
  void storeProgram();                         // writes the patch or multi, and its effect, into the bank
  juce::String name() const { return multiMode() ? patchName(multi.data()) : patchName(base); }
  void setName(const juce::String&);
  juce::String slotPatchName(int i) const { return patchName(bank.patches[(size_t) i]); }
  juce::String slotMultiName(int i) const { return patchName(bank.multis[(size_t) i].data()); }
  PatchBank::Found loadPatches(const juce::File&);
  bool savePatches(const juce::File&) const;
  juce::String loadFactorySounds();            // from the ROM folder; returns the file's name, empty if there is none
  Patch editedPatch() const;
  EffectPatch editedEffect() const;
  int fieldValue(size_t i) const { return juce::roundToInt(raw[i]->load()); }
  // The multi being edited, its effect, and the drums. Offsets are byte positions, fields come from the lists in Fields.h.
  int multiValue(const Field& f, size_t offset) const { return f.get(multi.data() + offset); }
  int multiEffectValue(const Field& f, size_t offset) const { return f.get(multiEffect.data() + offset); }
  int drumValue(const Field& f, size_t offset) const { return f.get(bank.drums.data() + offset); }
  void setMultiValue(const Field&, size_t offset, int value);
  void setMultiEffectValue(const Field&, size_t offset, int value);
  void setDrumValue(const Field&, size_t offset, int value);
  const PatchBank& memory() const { return bank; }
  int drumWave(int key, int source) const;     // 0-255, or higher for the XD-5 set
  bool missesXd5(int drumKey) const;           // the single, or this drum key, uses XD-5 waves and their files are not there; -1 for the single
  juce::AudioProcessorValueTreeState state;
  juce::MidiKeyboardState keyboard;            // the keys in the window
  std::atomic<bool> keysPlayDrums{false};
  std::shared_ptr<const RomSet> romSet() const { return roms; }
  bool edited() const;                         // the current patch or multi differs from the stored one

  // MIDI learn. While a target is waiting, the next controller that moves is linked to it.
  void learn(const juce::String& targetId);    // an empty id stops waiting
  juce::String learning() const { return waiting; }
  int linkedCc(const juce::String& targetId) const;   // -1 if none
  void forget(const juce::String& targetId);
  void forgetAll();
  const std::vector<CcLink>& ccLinks() const { return links; }
  void keepLinksForNewProjects() const;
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
  double getTailLengthSeconds() const override { return 8; }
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
  void showPatch(const Patch&, const EffectPatch* = nullptr);   // moves every control to match; the effect comes from the bank if not given
  void setControl(size_t field, int value);
  void showEffect(const EffectPatch&, int number, int submix);
  EffectControls effectControls() const;
  void updateEffects(const Patch&);            // audio thread
  template <size_t N> void edit(std::array<uint8_t, N>& data, const Field&, size_t offset, int value);
  void handleMidi(const juce::MidiMessage&, bool fromWindow);
  bool hears(int part, int channel, bool fromWindow) const;
  void noteOff(int part, int note);
  void releasePedals();
  void startPatch(const Patch&);
  void applySetup();                           // brings the engine in line with the mode, multi and drums
  static juce::PropertiesFile::Options settingsOptions();

  bool moveLinked(int cc, int value);          // audio thread; false if nothing in use is linked to this controller
  juce::String linksToText() const;
  void linksFromText(const juce::String&);
  void changeLinks(std::vector<CcLink>);

  std::vector<CcLink> links;                   // changed on the message thread under the lock
  juce::String waiting;
  std::atomic<int> waitingCc{-1};              // -1 not waiting, -2 waiting, else the controller that moved
  std::vector<std::atomic<int>> ccMoved;       // per parameter: a controller value the host has not been told about, or -1
  std::vector<std::atomic<float>*> raw;
  std::atomic<float>* gain = nullptr;
  PatchBank bank;
  Patch base = initPatch();                    // name and unused bits of the patch being edited
  EffectPatch effectBase = initEffect();       // the effect being edited
  MultiPatch multi = initMulti();              // the multi being edited, and its effect
  EffectPatch multiEffect = initEffect();
  std::atomic<bool> inMulti{false};
  std::atomic<int> shownEffect{0}, shownSubmix{0};
  int current = 0, currentMulti = 0;
  const size_t fxFirst = fields().size() - 7;  // the effect controls come last in the list
  std::shared_ptr<const RomSet> roms;
  juce::String romText;

  juce::SpinLock lock;                         // guards everything below, plus bank and base, against the audio thread
  std::unique_ptr<k4::Engine> engine;
  std::unique_ptr<k4::EffectUnit> effects;
  EffectPatch playingEffect{};
  bool playingMulti = false, stale = true;     // stale: applySetup() has work to do
  std::array<Patch, k4::kSections> sectionPatch{};
  Patch playing{}, incoming{};                 // incoming: a patch chosen by MIDI, waiting for the controls to follow
  std::atomic<int> pending{-1};                // its slot, or 64 for a patch received as SysEx
  std::atomic<int> pendingMulti{-1};           // a multi chosen by MIDI, waiting for the window to follow
  bool pedal[k4::kSections]{}, sustained[k4::kSections][128]{};
  double dc[8]{};
  float lastGain = 0;
};
}  // namespace k4plug

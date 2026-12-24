// The plugin window: header, patch browser, one of the pages, and the keyboard.
#pragma once
#include "Pages.h"

namespace k4plug {
// Shown while MIDI learn is on. It marks every control that can be linked and catches clicks on them; everything else stays usable.
class LearnOverlay : public juce::Component {
 public:
  LearnOverlay(Processor& p, std::function<void(std::function<void(Control&)>)> each) : proc(p), forEach(std::move(each)) {}
  bool hitTest(int x, int y) override { return at({x, y}) != nullptr; }
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
 private:
  Control* at(juce::Point<int>);
  Processor& proc;
  std::function<void(std::function<void(Control&)>)> forEach;   // every control that can be seen now
};

class Panel : public juce::Component, private juce::ListBoxModel, private juce::Timer {
 public:
  explicit Panel(Processor&);
  ~Panel() override;
  void paint(juce::Graphics&) override;
  void resized() override;
  static constexpr int width = 1280, height = 800;

 private:
  enum PageKind { singles, multis, drums };
  void showPage(PageKind);
  void setLearning(bool);
  int getNumRows() override { return (int) rows.size(); }
  void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
  void selectedRowsChanged(int) override;
  void timerCallback() override;
  void refresh();
  void filterRows();
  juce::String rowName(int) const;
  int currentRow() const;
  void step(int);
  void say(const juce::String&);
  void showMenu();
  void controlMenu(Control&);
  void updateTips();
  void eachControl(const std::function<void(Control&)>&, bool visibleOnly);
  void chooseRoms(); void loadPatches(); void savePatches();
  void choose(const juce::String& title, const juce::String& pattern, int flags, std::function<void(const juce::File&)>);

  Processor& proc;
  Look look;
  Waves waves;
  juce::ListBox list{"Patches", this};
  juce::TextEditor search;
  std::vector<int> rows;                       // the patches that match the search
  SinglesPage singlesPage;
  MultiPage multiPage;
  DrumPage drumPage;
  PageKind page = singles;
  juce::TextButton singleTab{"Singles"}, multiTab{"Multis"}, drumTab{"Drums"};
  juce::TextButton previous{"<"}, next{">"}, storeButton{"Store"}, revertButton{"Revert"}, learnButton{"MIDI learn"}, menuButton{"Menu"}, romButton{"Choose the ROM folder..."};
  juce::Label nameLabel, status, slot;
  Knob output;
  juce::MidiKeyboardComponent keys;
  LearnOverlay overlay;
  std::unique_ptr<juce::FileChooser> chooser;
  juce::TooltipWindow tips{this, 600};
  int seen = -1, sayTicks = 0;
  size_t linksSeen = 0;
  juce::String waiting;
};

class Editor : public juce::AudioProcessorEditor {
 public:
  explicit Editor(Processor&);
  void resized() override;
  void paint(juce::Graphics& g) override { g.fillAll(colours::back); }
 private:
  Panel panel;
};
}  // namespace k4plug

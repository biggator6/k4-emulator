#pragma once
#include "PluginProcessor.h"

namespace k4plug {
class Look : public juce::LookAndFeel_V4 {
 public:
  Look();
  void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
  juce::Label* createSliderTextBox(juce::Slider&) override;
};

// One setting: a bar that fills with the value. Drag to change, double-click to reset, right-click or type for exact values.
class Cell : public juce::Slider {
 public:
  Cell(Processor&, const Field&);
  const Field& field;
 private:
  juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

// The same kind of bar for settings that are not host parameters.
class Bar : public juce::Slider {
 public:
  Bar(const Field&, std::function<int()> read, std::function<void(int)> write, std::function<juce::String(int)> show = {});
  void refresh();
  const Field& field;
 private:
  std::function<int()> read;
};

// The eight sections of a multi, and its effect with all eight submixes.
class MultiPage : public juce::Component {
 public:
  explicit MultiPage(Processor&);
  void resized() override;
  void paint(juce::Graphics&) override;
  void refresh();
 private:
  Processor& proc;
  std::vector<std::unique_ptr<Bar>> common, sections, effect, lanes;
  int effectType = -1, effectShown = -1;
};

// The drum section: common settings and the two sources of the selected key.
class DrumPage : public juce::Component {
 public:
  explicit DrumPage(Processor&);
  void resized() override;
  void paint(juce::Graphics&) override;
  void refresh();
  void setKey(int);
  int key() const { return selected; }
 private:
  Processor& proc;
  std::vector<std::unique_ptr<Bar>> common, keyBars;
  int selected = 0;
};

class Panel : public juce::Component, private juce::ListBoxModel, private juce::Timer {
 public:
  explicit Panel(Processor&);
  ~Panel() override;
  void paint(juce::Graphics&) override;
  void resized() override;
  static constexpr int width = 1220, height = 720;

 private:
  enum Page { singles, multis, drums };
  void showPage(Page);
  int getNumRows() override { return page == drums ? k4::Engine::kDrums : 64; }
  void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
  void selectedRowsChanged(int) override;
  void timerCallback() override;
  void refresh();
  void say(const juce::String&);
  void choose(const juce::String& title, const juce::String& pattern, int flags, std::function<void(const juce::File&)>);

  Processor& proc;
  Look look;
  juce::ListBox list{"Patches", this};
  std::vector<std::unique_ptr<Cell>> cells;
  MultiPage multiPage;
  DrumPage drumPage;
  Page page = singles;
  juce::TextButton singleTab{"Singles"}, multiTab{"Multis"}, drumTab{"Drums"};
  juce::TextButton romButton{"ROM folder..."}, loadButton{"Load patches..."}, saveButton{"Save bank..."}, storeButton{"Store"}, revertButton{"Revert"};
  juce::Label nameLabel, status, slot;
  juce::Slider output;
  juce::AudioProcessorValueTreeState::SliderAttachment outputAttachment;
  juce::MidiKeyboardComponent keys;
  std::unique_ptr<juce::FileChooser> chooser;
  int seen = -1, sayTicks = 0, effectType = 0, effectShown = 0;
};

class Editor : public juce::AudioProcessorEditor {
 public:
  explicit Editor(Processor&);
  void resized() override;
  void paint(juce::Graphics& g) override { g.fillAll(juce::Colours::black); }
 private:
  Panel panel;
};
}  // namespace k4plug

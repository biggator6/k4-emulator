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

class Panel : public juce::Component, private juce::ListBoxModel, private juce::Timer {
 public:
  explicit Panel(Processor&);
  ~Panel() override;
  void paint(juce::Graphics&) override;
  void resized() override;
  static constexpr int width = 1220, height = 720;

 private:
  int getNumRows() override { return 64; }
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

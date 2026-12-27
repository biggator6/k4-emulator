// The window's building blocks: colours, a link between a control and a setting, and the controls themselves.
#pragma once
#include "PluginProcessor.h"

namespace k4plug {
namespace colours {
const juce::Colour back{0xff12151a}, card{0xff1c2128}, line{0xff2c333d}, well{0xff12161b}, text{0xffe9edf2}, dim{0xff93a0b0}, accent{0xff5cc8f5},
    filter{0xffffb454}, lfo{0xff8ed081}, effect{0xffd58cff}, warn{0xffffb454}, learn{0xffff7a59};
juce::Colour source(int i);                    // 0-3
}  // namespace colours

// What a control shows and changes. Any setting can be bound: a host parameter, or a field of the multi, its effect or the drums.
struct Binding {
  juce::String id, title, label;               // id: the MIDI learn target; label: the short text next to the control
  int low = 0, high = 100, normal = 0, middle = -1;   // normal: what a double-click goes back to; middle: zero point of settings with a sign
  std::function<int()> get;
  std::function<void(int)> set;
  std::function<void()> begin = [] {}, end = [] {};
  std::function<juce::String(int)> show;
  std::function<int(const juce::String&)> parse;
  void change(int v) const { begin(); set(juce::jlimit(low, high, v)); end(); }
};
Binding bindParameter(Processor&, const juce::String& fieldId);
Binding bindWave(Processor&, Binding wave, Binding set);   // both wave sets as one list; the id stays that of the wave
Binding bindOutput(Processor&);
juce::String targetTitle(const Target&);        // "Section 2 Level"
Binding bindData(Processor&, Target::Kind, const Field&, size_t offset);

class Control {
 public:
  explicit Control(Binding x) : binding(std::move(x)) {}
  virtual ~Control() = default;
  virtual void refresh() = 0;                  // takes over the current value; called by the window's timer
  virtual juce::Component& component() = 0;
  virtual void setTip(const juce::String&) = 0;
  const Binding binding;
  std::function<void(Control&)> onMenu;        // right-click
 protected:
  bool menu(const juce::MouseEvent& e) { if (!e.mods.isPopupMenu() || !onMenu) return false; onMenu(*this); return true; }
};

class Look : public juce::LookAndFeel_V4 {
 public:
  Look();
  void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
  void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
  juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
  juce::Label* createSliderTextBox(juce::Slider&) override;
  void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
  void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
  juce::Font getTextButtonFont(juce::TextButton&, int) override { return juce::FontOptions(13.0f); }
  void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
  void drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
  void drawComboBox(juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
  juce::Font getComboBoxFont(juce::ComboBox&) override { return juce::FontOptions(13.0f); }
  void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
  juce::Font getPopupMenuFont() override { return juce::FontOptions(14.0f); }
};

class Knob : public juce::Slider, public Control {
 public:
  Knob(Binding, juce::Colour, bool fader = false);
  void refresh() override;
  juce::Component& component() override { return *this; }
  double getValueFromText(const juce::String& s) override { return binding.parse(s); }
  juce::String getTextFromValue(double v) override { return binding.show(juce::roundToInt(v)); }
  void setTip(const juce::String& s) override { setTooltip(s); }
  void mouseDown(const juce::MouseEvent& e) override { ignore = menu(e); if (!ignore) Slider::mouseDown(e); }
  void mouseDrag(const juce::MouseEvent& e) override { if (!ignore) Slider::mouseDrag(e); }
  void mouseUp(const juce::MouseEvent& e) override { if (!ignore) Slider::mouseUp(e); }
  void setLabel(const juce::String& s) { if (s != label) { label = s; repaint(); } }
  juce::String label;
 private:
  bool ignore = false;
};
class Choice : public juce::ComboBox, public Control {
 public:
  explicit Choice(Binding);
  void refresh() override;
  void setTip(const juce::String& s) override { setTooltip(s); }
  void mouseDown(const juce::MouseEvent& e) override { if (!menu(e)) ComboBox::mouseDown(e); }
  juce::Component& component() override { return *this; }
};
class Toggle : public juce::ToggleButton, public Control {
 public:
  Toggle(Binding, juce::Colour, const juce::String& text, bool inverted = false);
  void refresh() override;
  void setTip(const juce::String& s) override { setTooltip(s); }
  void mouseDown(const juce::MouseEvent& e) override { if (!menu(e)) ToggleButton::mouseDown(e); }
  juce::Component& component() override { return *this; }
 private:
  bool inverted;
};
// A button inside a larger control; a right-click goes to that control.
class Part : public juce::TextButton {
 public:
  Part(const juce::String& text, std::function<bool(const juce::MouseEvent&)> m) : TextButton(text), menu(std::move(m)) {}
  void mouseDown(const juce::MouseEvent& e) override { if (!menu(e)) TextButton::mouseDown(e); }
 private:
  std::function<bool(const juce::MouseEvent&)> menu;
};
// A few exclusive buttons side by side.
class Segments : public juce::Component, public Control {
 public:
  explicit Segments(Binding);
  void setTip(const juce::String& s) override { for (auto* b : buttons) b->setTooltip(s); }
  void refresh() override;
  void resized() override;
  juce::Component& component() override { return *this; }
 private:
  juce::OwnedArray<Part> buttons;
};
// A value with step arrows; a click on the middle opens something larger to choose from.
class Picker : public juce::Component, public Control {
 public:
  Picker(Binding, std::function<void(Picker&)> open);
  void setTip(const juce::String& s) override { for (auto* b : {&back, &middle, &forward}) b->setTooltip(s); }
  void refresh() override;
  void resized() override;
  juce::Component& component() override { return *this; }
 private:
  std::function<bool(const juce::MouseEvent&)> forMenu = [this](const juce::MouseEvent& e) { return menu(e); };
  Part back{"<", forMenu}, middle{"", forMenu}, forward{">", forMenu};
};
void openList(Picker&, int columns);           // a menu with every value

void drawCard(juce::Graphics&, juce::Rectangle<int>, const juce::String& title, juce::Colour);
}  // namespace k4plug

// The three pages of the window: singles, multis and drums.
#pragma once
#include "Views.h"

namespace k4plug {
class Page : public juce::Component {
 public:
  Page(Processor& p, Waves& w) : proc(p), waves(w) {}
  virtual void refresh();
  const std::vector<std::unique_ptr<Control>>& controls() const { return all; }
  static constexpr int width = 1044, height = 652;

 protected:
  template <class T, class... A> T* add(A&&... a) {
    auto* c = new T(std::forward<A>(a)...);
    all.emplace_back(c); addAndMakeVisible(c);
    return c;
  }
  Knob* knob(Binding b, juce::Colour c, const juce::String& label = {}) { auto* k = add<Knob>(std::move(b), c); if (label.isNotEmpty()) k->label = label; return k; }
  void place(juce::Component* c, juce::Rectangle<int> r, const juce::String& label = {});   // a label goes above, inside r
  void paintLabels(juce::Graphics&) const;

  Processor& proc;
  Waves& waves;
 private:
  struct Label { juce::Component* of; juce::Rectangle<int> at; juce::String text; };
  std::vector<Label> labels;
  std::vector<std::unique_ptr<Control>> all;
};

class SinglesPage : public Page {
 public:
  SinglesPage(Processor&, Waves&);
  void refresh() override;
  void resized() override;
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
  void select(int source);
  void showFilter(int);
 private:
  static juce::Rectangle<int> sourceCard(int i) { return {i * 263, 0, 255, 178}; }
  struct Source {
    Toggle* on; WaveView* wave; Picker* number; Knob *level, *coarse, *fine; EnvelopeView* mini;
    EnvelopeView* envelope; std::vector<Control*> times, response, switches; Picker *fixed, *velCurve, *keyCurve;
  };
  struct Filter { FilterView* view; EnvelopeView* envelope; Toggle* lfo; std::vector<Control*> top, bottom; };
  std::array<Source, 4> sources;
  std::array<Filter, 2> filters;
  juce::OwnedArray<juce::Component> views;
  std::vector<Control*> voice, vibrato, lfo, effect;
  Control *sourceMode, *playMode, *submix, *wheel, *am12, *am34, *vibShape, *lfoShape, *effectNumber, *effectType;
  juce::TextButton filterTab[2];
  int selected = 0, filter = 0, mode = -1, type = -1, number = -1;
};

class MultiPage : public Page {
 public:
  MultiPage(Processor&, Waves&);
  void refresh() override;
  void resized() override;
  void paint(juce::Graphics&) override;
 private:
  static juce::Rectangle<int> strip(int i) { return {i * 131, 0, 127, 380}; }
  struct Section { Toggle* on; Picker* single; Knob *level, *tune, *transpose, *low, *high; ZoneView* zone; Choice *channel, *velocity, *source, *submix; };
  std::array<Section, 8> sections;
  std::array<std::array<Knob*, 3>, 8> lanes;
  juce::OwnedArray<juce::Component> views;
  Knob* volume; Picker* effect; Choice* effectType; std::array<Knob*, 3> settings;
  int type = -1, number = -1;
};

class DrumPage : public Page {
 public:
  DrumPage(Processor&, Waves&);
  ~DrumPage() override { stop(); }
  void refresh() override;
  void resized() override;
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
  void mouseUp(const juce::MouseEvent&) override { stop(); }
  void setKey(int);
  int key() const { return selected; }
  std::function<void(int)> onSelect;
 private:
  static juce::Rectangle<int> pad(int key);
  void stop();
  struct Source { WaveView* view; Picker* wave; Knob *level, *tune, *decay; };
  std::vector<std::array<Source, 2>> keys;     // every key has its own controls; only the selected key's are visible
  std::vector<Choice*> submixes;
  juce::OwnedArray<juce::Component> views;
  Choice* channel; Knob *volume, *velocity;
  std::vector<int> seen;
  int selected = 0, sounding = -1;
};
}  // namespace k4plug

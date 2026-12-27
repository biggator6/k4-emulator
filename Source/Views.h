// Pictures of settings: waves, envelopes, the filter and key zones. Most can be dragged.
#pragma once
#include "Controls.h"

namespace k4plug {
// Pictures of the K4's 256 waves and the XD-5 set, drawn from the ROMs when first needed.
class Waves {
 public:
  explicit Waves(const Processor& p) : proc(p) {}
  juce::Path path(int wave, juce::Rectangle<float> area);
  bool hasXd5() const { const auto r = proc.romSet(); return r && r->hasXd5(); }
 private:
  const Processor& proc;
  std::shared_ptr<const RomSet> seen;
  std::array<std::vector<std::pair<float, float>>, (size_t) k4::kAllWaves> shapes;
};

class WaveView : public juce::Component, public juce::SettableTooltipClient {
 public:
  WaveView(Waves&, Binding wave, juce::Colour);
  void refresh();
  void paint(juce::Graphics&) override;
  void mouseUp(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu() && e.mouseWasClicked()) browse(); }
  void browse();                               // opens all waves to choose from
 private:
  Waves& waves;
  Binding wave;
  juce::Colour colour;
  int shown = -1;
  bool hadRoms = false;
};

// Delay, attack, decay, sustain and release. The points can be dragged.
class EnvelopeView : public juce::Component {
 public:
  struct Bindings { std::optional<Binding> delay; Binding attack, decay, sustain, release; };
  EnvelopeView(Bindings, juce::Colour, bool small);
  void refresh();
  void paint(juce::Graphics&) override;
  void mouseMove(const juce::MouseEvent&) override;
  void mouseExit(const juce::MouseEvent&) override { hover = -1; repaint(); }
  void mouseDown(const juce::MouseEvent&) override;
  void mouseDrag(const juce::MouseEvent&) override;
  void mouseUp(const juce::MouseEvent&) override;
 private:
  struct Shape { juce::Point<float> start, peak, sustain, off, end; float zero; };
  Shape shape() const;
  int nearest(juce::Point<float>) const;
  std::vector<const Binding*> moved(int point) const;
  float segment() const { return ((float) getWidth() - 16) / (b.delay ? 4.6f : 3.6f); }
  Bindings b;
  juce::Colour colour;
  bool small;
  int hover = -1, held = -1;
  std::array<int, 5> seen{}, from{};
};

// A sketch of the filter's response. Drag sideways for the cutoff, up and down for the resonance.
class FilterView : public juce::Component {
 public:
  FilterView(Binding cutoff, Binding resonance, juce::Colour);
  void refresh();
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
  void mouseDrag(const juce::MouseEvent&) override;
  void mouseUp(const juce::MouseEvent&) override;
 private:
  Binding cutoff, resonance;
  juce::Colour colour;
  int c = -1, r = -1, fromC = 0, fromR = 0;
};

// The key zone of a multi section on a small keyboard. Drag either end, or the middle to move both.
class ZoneView : public juce::Component {
 public:
  ZoneView(Binding low, Binding high, juce::Colour);
  void refresh();
  void paint(juce::Graphics&) override;
  void mouseDown(const juce::MouseEvent&) override;
  void mouseDrag(const juce::MouseEvent&) override;
  void mouseUp(const juce::MouseEvent&) override;
 private:
  Binding low, high;
  juce::Colour colour;
  int lo = -1, hi = -1, fromLo = 0, fromHi = 0;
  bool moveLow = false, moveHigh = false;
};
}  // namespace k4plug

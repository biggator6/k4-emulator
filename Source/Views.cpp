#include "Views.h"

namespace k4plug {
using namespace colours;
static void drawWell(juce::Graphics& g, juce::Component& c) {
  const auto r = c.getLocalBounds().toFloat().reduced(0.5f);
  g.setColour(well); g.fillRoundedRectangle(r, 5);
  g.setColour(line); g.drawRoundedRectangle(r, 5, 1);
}

// ---- waves ----
juce::Path Waves::path(int wave, juce::Rectangle<float> r) {
  const auto roms = proc.romSet();
  if (roms != seen) { seen = roms; for (auto& s : shapes) s.clear(); }
  juce::Path p;
  if (!roms) return p;
  auto& s = shapes[(size_t) juce::jlimit(0, k4::kAllWaves - 1, wave)];
  if (s.empty()) s = k4::waveShape(roms->firmware, roms->waves, wave, 160);
  if (s.empty()) return p;                     // an XD-5 wave without its ROM
  const auto x = [&](size_t i) { return r.getX() + r.getWidth() * (float) i / (float) (s.size() - 1); };
  const auto y = [&](float v) { return r.getCentreY() - v * r.getHeight() / 2; };
  if (k4::isCycle(wave)) { for (size_t i = 0; i < s.size(); ++i) { if (i) p.lineTo(x(i), y(s[i].first)); else p.startNewSubPath(x(i), y(s[i].first)); } return p; }
  for (size_t i = 0; i < s.size(); ++i) { if (i) p.lineTo(x(i), y(s[i].second)); else p.startNewSubPath(x(i), y(s[i].second)); }   // a sample: its outline
  for (size_t i = s.size(); i-- > 0;) p.lineTo(x(i), y(s[i].first));
  p.closeSubPath();
  return p;
}
static void drawWave(juce::Graphics& g, Waves& waves, int wave, juce::Rectangle<float> r, juce::Colour c, float width) {
  const auto p = waves.path(wave, r);
  g.setColour(c);
  if (!k4::isCycle(wave)) { g.setColour(c.withMultipliedAlpha(0.75f)); g.fillPath(p); g.setColour(c); g.strokePath(p, juce::PathStrokeType(0.6f)); }
  else g.strokePath(p, juce::PathStrokeType(width, juce::PathStrokeType::curved));
}

class WaveBrowser : public juce::Component {
 public:
  WaveBrowser(Waves& w, Binding b, juce::Colour c) : waves(w), wave(std::move(b)), colour(c) {
    const bool xd = waves.hasXd5();
    for (auto* t : {&k4Tab, &xdTab}) { t->setClickingTogglesState(false); t->setColour(juce::TextButton::buttonOnColourId, colour); if (xd) addAndMakeVisible(t); }
    k4Tab.setConnectedEdges(juce::Button::ConnectedOnRight); xdTab.setConnectedEdges(juce::Button::ConnectedOnLeft);
    k4Tab.onClick = [this] { show(0); }; xdTab.onClick = [this] { show(k4::kK4Waves); };
    setSize(16 * cw + 12, 16 * ch + 58);
    k4Tab.setBounds(getWidth() - 146, getHeight() - 26, 70, 21); xdTab.setBounds(getWidth() - 76, getHeight() - 26, 70, 21);
    show(xd && k4::isXd5(wave.get()) ? k4::kK4Waves : 0);
  }
  void paint(juce::Graphics& g) override {
    g.setFont(juce::FontOptions(14.0f, juce::Font::bold)); g.setColour(text);
    const int now = wave.get(), at = over >= 0 ? over : now;
    g.drawText(wave.title + " " + waveText(at), 8, 4, 260, 22, juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
    g.drawText(k4::isCycle(at) ? "Single-cycle wave" : "Sample", 268, 4, 160, 22, juce::Justification::centredLeft);
    g.drawText("Click to try, click outside to close", getWidth() - 288, 4, 280, 22, juce::Justification::centredRight);
    for (int i = first; i < first + count(); ++i) {
      const auto r = cell(i - first).reduced(1.5f);
      g.setColour(i == now ? colour : i == over ? line : well); g.fillRoundedRectangle(r, 3);
      drawWave(g, waves, i, r.reduced(4, 5).withTrimmedTop(6), i == now ? back : i == over ? text : colour.withMultipliedAlpha(0.85f), 1.2f);
      g.setColour(i == now ? back : dim); g.setFont(juce::FontOptions(9.5f)); g.drawText(juce::String(i - first + 1), r.withHeight(11).withTrimmedLeft(3), juce::Justification::centredLeft);
    }
    const int cycles = first ? (int) k4::xd5::kCycles.size() : k4::kK4Cycles;
    g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
    g.drawText("1-" + juce::String(cycles) + " are single cycles, " + juce::String(cycles + 1) + "-" + juce::String(count()) + " are samples", 8, getHeight() - 25, 400, 20, juce::Justification::centredLeft);
  }
  void mouseMove(const juce::MouseEvent& e) override { const int i = at(e.position); if (i != over) { over = i; repaint(); } }
  void mouseExit(const juce::MouseEvent&) override { over = -1; repaint(); }
  void mouseDown(const juce::MouseEvent& e) override { if (const int i = at(e.position); i >= 0) { wave.change(i); repaint(); } }
 private:
  static constexpr int cw = 48, ch = 31;
  static juce::Rectangle<float> cell(int i) { return {6.0f + (float) (i % 16 * cw), 30.0f + (float) (i / 16 * ch), (float) cw, (float) ch}; }
  int count() const { return first ? k4::xd5::kCount : k4::kK4Waves; }
  int at(juce::Point<float> p) const {
    const int x = (int) std::floor((p.x - 6) / cw), y = (int) std::floor((p.y - 30) / ch), i = y * 16 + x;
    return x < 0 || y < 0 || x > 15 || i >= count() ? -1 : first + i;
  }
  void show(int firstWave) {
    first = firstWave; over = -1;
    k4Tab.setToggleState(!first, juce::dontSendNotification); xdTab.setToggleState(first > 0, juce::dontSendNotification);
    repaint();
  }
  Waves& waves;
  Binding wave;
  juce::Colour colour;
  juce::TextButton k4Tab{"K4"}, xdTab{"XD-5"};
  int over = -1, first = 0;                    // first: the first wave of the set that is shown
};

WaveView::WaveView(Waves& w, Binding b, juce::Colour c) : waves(w), wave(std::move(b)), colour(c) {
  setTitle(wave.title + " picture"); setTooltip("Show all waves"); setMouseCursor(juce::MouseCursor::PointingHandCursor);
}
void WaveView::refresh() {
  const bool roms = !waves.path(0, {0, 0, 1, 1}).isEmpty();
  if (const int v = wave.get(); v != shown || roms != hadRoms) { shown = v; hadRoms = roms; repaint(); }
}
void WaveView::paint(juce::Graphics& g) {
  drawWell(g, *this);
  const auto r = getLocalBounds().toFloat().reduced(8, 7);
  g.setColour(line); g.drawHorizontalLine((int) r.getCentreY(), r.getX(), r.getRight());
  drawWave(g, waves, wave.get(), r, colour, 1.8f);
}
void WaveView::browse() {
  auto* top = findParentComponentOfClass<juce::AudioProcessorEditor>();
  if (!top || top->getNumChildComponents() == 0) return;
  auto* panel = top->getChildComponent(0);     // the box shares the window's scale and colours
  juce::CallOutBox::launchAsynchronously(std::make_unique<WaveBrowser>(waves, wave, colour), panel->getLocalArea(this, getLocalBounds()), panel);
}

// ---- envelope ----
EnvelopeView::EnvelopeView(Bindings x, juce::Colour c, bool s) : b(std::move(x)), colour(c), small(s) {
  if (small) setInterceptsMouseClicks(false, false);
  setTitle(b.attack.title.upToLastOccurrenceOf(" ", false, false) + " envelope");
}
EnvelopeView::Shape EnvelopeView::shape() const {
  const float x0 = 8, w = segment(), top = 9, bottom = (float) getHeight() - 9, h = bottom - top;
  const bool sign = b.sustain.middle >= 0;
  const auto at = [](const Binding& v) { return 0.02f + 0.98f * (float) v.get() / 100.0f; };
  Shape s;
  s.zero = sign ? top + h / 2 : bottom;
  s.start = {x0 + (b.delay ? w * (float) b.delay->get() / 100.0f : 0), s.zero};
  s.peak = {s.start.x + w * at(b.attack), top};
  s.sustain = {s.peak.x + w * at(b.decay), bottom - h * (float) b.sustain.get() / 100.0f};
  s.off = {s.sustain.x + w * 0.55f, s.sustain.y};
  s.end = {s.off.x + w * at(b.release), s.zero};
  return s;
}
void EnvelopeView::refresh() {
  const std::array<int, 5> v{b.delay ? b.delay->get() : 0, b.attack.get(), b.decay.get(), b.sustain.get(), b.release.get()};
  if (v != seen) { seen = v; repaint(); }
}
void EnvelopeView::paint(juce::Graphics& g) {
  drawWell(g, *this);
  const auto s = shape();
  if (b.sustain.middle >= 0) { g.setColour(line); g.drawHorizontalLine((int) s.zero, 6, (float) getWidth() - 6); }
  if (!small) {
    const float dash[] = {3, 4};
    g.setColour(dim.withAlpha(0.5f));
    g.drawDashedLine({s.off.x, 8, s.off.x, (float) getHeight() - 8}, dash, 2);
    g.setFont(juce::FontOptions(11.0f)); g.drawText("key up", (int) s.off.x + 5, 5, 50, 14, juce::Justification::centredLeft);
  }
  juce::Path p; p.startNewSubPath(8, s.zero); p.lineTo(s.start); p.lineTo(s.peak);
  p.quadraticTo({s.peak.x + (s.sustain.x - s.peak.x) * 0.35f, s.sustain.y + (s.peak.y - s.sustain.y) * 0.15f}, s.sustain);
  p.lineTo(s.off); p.quadraticTo({s.off.x + (s.end.x - s.off.x) * 0.35f, s.end.y + (s.off.y - s.end.y) * 0.15f}, s.end);
  auto area = p; area.lineTo(8, s.zero); area.closeSubPath();
  g.setColour(colour.withMultipliedAlpha(0.16f)); g.fillPath(area);
  g.setColour(colour); g.strokePath(p, juce::PathStrokeType(small ? 1.5f : 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  if (small) return;
  const juce::Point<float> points[] = {s.start, s.peak, s.sustain, s.end};
  for (int i = b.delay ? 0 : 1; i < 4; ++i) {
    const float r = i == held || i == hover ? 6.5f : 4.5f;
    g.setColour(well); g.fillEllipse(points[i].x - r, points[i].y - r, 2 * r, 2 * r);
    g.setColour(i == held || i == hover ? text : colour); g.drawEllipse(points[i].x - r, points[i].y - r, 2 * r, 2 * r, 2);
  }
}
int EnvelopeView::nearest(juce::Point<float> p) const {
  const auto s = shape();
  const juce::Point<float> points[] = {s.start, s.peak, s.sustain, s.end};
  int best = -1; float d = 26;
  for (int i = b.delay ? 0 : 1; i < 4; ++i) if (const float x = p.getDistanceFrom(points[i]); x < d) { d = x; best = i; }
  return best;
}
std::vector<const Binding*> EnvelopeView::moved(int i) const {
  if (i == 0) return {&*b.delay};
  if (i == 1) return {&b.attack};
  if (i == 2) return {&b.decay, &b.sustain};
  if (i == 3) return {&b.release};
  return {};
}
void EnvelopeView::mouseMove(const juce::MouseEvent& e) {
  const int i = nearest(e.position);
  if (i != hover) { hover = i; setMouseCursor(i >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}
void EnvelopeView::mouseDown(const juce::MouseEvent& e) { if (held >= 0) return; held = nearest(e.position); from = {0, b.attack.get(), b.decay.get(), b.sustain.get(), b.release.get()}; if (b.delay) from[0] = b.delay->get(); for (auto* x : moved(held)) x->begin(); }
void EnvelopeView::mouseDrag(const juce::MouseEvent& e) {
  if (held < 0) return;
  const int dx = juce::roundToInt((float) e.getDistanceFromDragStartX() * 100 / segment()), dy = juce::roundToInt((float) -e.getDistanceFromDragStartY() * 100 / ((float) getHeight() - 18));
  const auto put = [](const Binding& x, int v) { v = juce::jlimit(x.low, x.high, v); if (v != x.get()) x.set(v); };
  if (held == 0) put(*b.delay, from[0] + dx);
  if (held == 1) put(b.attack, from[1] + dx);
  if (held == 2) { put(b.decay, from[2] + dx); put(b.sustain, from[3] + dy); }
  if (held == 3) put(b.release, from[4] + dx);
  refresh();
}
void EnvelopeView::mouseUp(const juce::MouseEvent&) { for (auto* x : moved(held)) x->end(); held = -1; repaint(); }

// ---- filter ----
FilterView::FilterView(Binding a, Binding q, juce::Colour x) : cutoff(std::move(a)), resonance(std::move(q)), colour(x) {
  setTitle(cutoff.title + " and resonance"); setMouseCursor(juce::MouseCursor::DraggingHandCursor);
}
void FilterView::refresh() { if (const int a = cutoff.get(), q = resonance.get(); a != c || q != r) { c = a; r = q; repaint(); } }
void FilterView::paint(juce::Graphics& g) {
  drawWell(g, *this);
  const auto area = getLocalBounds().toFloat().reduced(4, 6);
  const float octaves = 11, at = (0.06f + 0.86f * (float) c / 100.0f) * octaves, q = 0.7f * std::pow(1.42f, (float) r);
  const auto y = [&](float db) { return juce::jmap(juce::jlimit(-48.0f, 22.0f, db), -48.0f, 22.0f, area.getBottom(), area.getY()); };
  juce::Path p;
  for (int i = 0; i <= 120; ++i) {
    const float o = octaves * (float) i / 120, f = std::exp2(o - at), re = 1 - f * f, im = f / q;
    const float db = -10 * std::log10(re * re + im * im) - 10 * std::log10(1 + f * f * f * f);
    const juce::Point<float> pt(area.getX() + area.getWidth() * (float) i / 120, y(db));
    if (i) p.lineTo(pt); else p.startNewSubPath(pt);
  }
  auto fill = p; fill.lineTo(area.getBottomRight()); fill.lineTo(area.getBottomLeft()); fill.closeSubPath();
  g.setColour(colour.withMultipliedAlpha(0.16f)); g.fillPath(fill);
  g.setColour(colour); g.strokePath(p, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved));
}
void FilterView::mouseDown(const juce::MouseEvent&) { fromC = cutoff.get(); fromR = resonance.get(); cutoff.begin(); resonance.begin(); }
void FilterView::mouseDrag(const juce::MouseEvent& e) {
  const int a = juce::jlimit(0, 100, fromC + juce::roundToInt((float) e.getDistanceFromDragStartX() * 116 / (float) getWidth()));
  const int q = juce::jlimit(0, 7, fromR + juce::roundToInt((float) -e.getDistanceFromDragStartY() * 7 / (float) getHeight()));
  if (a != cutoff.get()) cutoff.set(a);
  if (q != resonance.get()) resonance.set(q);
  refresh();
}
void FilterView::mouseUp(const juce::MouseEvent&) { cutoff.end(); resonance.end(); }

// ---- key zone ----
ZoneView::ZoneView(Binding a, Binding b, juce::Colour c) : low(std::move(a)), high(std::move(b)), colour(c) {
  setTitle(low.title.upToLastOccurrenceOf(" ", false, false)); setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
}
void ZoneView::refresh() { if (const int a = low.get(), b = high.get(); a != lo || b != hi) { lo = a; hi = b; repaint(); } }
void ZoneView::paint(juce::Graphics& g) {
  const auto r = getLocalBounds().toFloat();
  const float w = r.getWidth() / 128;
  g.setColour(well); g.fillRoundedRectangle(r, 3);
  const auto on = [this](int n) { return lo <= hi ? n >= lo && n <= hi : n >= lo || n <= hi; };   // a reversed zone plays outside its limits
  for (int n = 0; n < 128; ++n) if (on(n)) { g.setColour(colour); g.fillRect((float) n * w, 3.0f, w + 0.4f, r.getHeight() - 6); }
  g.setColour(back.withAlpha(0.75f));
  for (int n = 12; n < 128; n += 12) g.fillRect((float) n * w, 3.0f, 1.0f, r.getHeight() - 6);
}
void ZoneView::mouseDown(const juce::MouseEvent& e) {
  const float n = e.position.x * 128 / (float) getWidth(), toLow = std::abs(n - (float) low.get()), toHigh = std::abs(n - (float) high.get());
  const bool inside = n > (float) low.get() + 8 && n < (float) high.get() - 8;
  moveLow = inside || toLow < toHigh; moveHigh = inside || !moveLow;
  fromLo = low.get(); fromHi = high.get();
  if (moveLow) low.begin();
  if (moveHigh) high.begin();
}
void ZoneView::mouseDrag(const juce::MouseEvent& e) {
  int d = juce::roundToInt((float) e.getDistanceFromDragStartX() * 128 / (float) getWidth());
  if (moveLow && moveHigh) d = juce::jlimit(-fromLo, 127 - fromHi, d);
  if (moveLow) low.set(juce::jlimit(0, moveHigh ? 127 : juce::jmax(fromLo, high.get()), fromLo + d));
  if (moveHigh) high.set(juce::jlimit(moveLow ? 0 : juce::jmin(fromHi, low.get()), 127, fromHi + d));
  refresh();
}
void ZoneView::mouseUp(const juce::MouseEvent&) { if (moveLow) low.end(); if (moveHigh) high.end(); }
}  // namespace k4plug

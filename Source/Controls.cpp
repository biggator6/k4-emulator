#include "Controls.h"

namespace k4plug {
using namespace colours;
juce::Colour colours::source(int i) {
  static const juce::Colour c[] = {juce::Colour(0xff4fd1c5), juce::Colour(0xff6ea8ff), juce::Colour(0xffb796ff), juce::Colour(0xffff8fb1)};
  return c[i & 3];
}

// ---- bindings ----
static void describe(Binding& b, const Field& f) {
  b.label = f.label; b.low = f.low; b.high = f.high;
  if (f.offset < -1) b.middle = -f.offset;
  b.show = [&f](int v) { return f.text(v); };
  b.parse = [&f](const juce::String& s) { return f.parse(s); };
}
Binding bindParameter(Processor& p, const juce::String& id) {
  const auto t = Target::parse(id);
  jassert(t && t->field);
  const auto& f = *t->field;
  Binding b;
  describe(b, f);
  b.id = id; b.title = f.fullName();
  auto* param = p.state.getParameter(id);
  b.normal = juce::roundToInt(param->convertFrom0to1(param->getDefaultValue()));
  b.get = [&p, i = (size_t) t->index] { return p.fieldValue(i); };
  b.set = [param](int v) { param->setValueNotifyingHost(param->convertTo0to1((float) v)); };
  b.begin = [param] { param->beginChangeGesture(); };
  b.end = [param] { param->endChangeGesture(); };
  return b;
}
Binding bindWave(Processor& p, Binding wave, Binding set) {
  Binding b = wave;
  b.high = k4::kAllWaves - 1;
  b.get = [wave, set] { return set.get() ? k4::kK4Waves + juce::jmin(wave.get(), k4::xd5::kCount - 1) : wave.get(); };
  b.set = [&p, wave, set](int v) {
    if (const auto roms = p.romSet(); k4::isXd5(v) && !(roms && roms->hasXd5()) && !set.get()) v = k4::kK4Waves - 1;   // nothing to choose there
    const int s = k4::isXd5(v) ? 1 : 0, w = s ? v - k4::kK4Waves : v;
    if (w != wave.get()) { wave.begin(); wave.set(w); wave.end(); }
    if (s != set.get()) { set.begin(); set.set(s); set.end(); }
  };
  b.begin = b.end = [] {};
  b.show = [](int v) { return waveText(v); };
  b.parse = [](const juce::String& s) { return parseWave(s); };
  return b;
}
Binding bindOutput(Processor& p) {
  Binding b;
  b.id = b.title = b.label = "output"; b.title = "Output level"; b.label = "Output"; b.low = -400; b.high = 120; b.middle = -1;
  auto* param = p.state.getParameter("output");
  auto* raw = p.state.getRawParameterValue("output");
  b.get = [raw] { return juce::roundToInt(raw->load() * 10); };
  b.set = [param](int v) { param->setValueNotifyingHost(param->convertTo0to1((float) v / 10)); };
  b.begin = [param] { param->beginChangeGesture(); };
  b.end = [param] { param->endChangeGesture(); };
  b.show = [](int v) { return juce::String(v / 10.0, 1) + " dB"; };
  b.parse = [](const juce::String& s) { return juce::roundToInt(s.getDoubleValue() * 10); };
  return b;
}
juce::String targetTitle(const Target& t) {
  if (!t.field) return "Output level";
  const auto letter = [](size_t i) { return juce::String::charToString((juce::juce_wchar) ('A' + i)); };
  switch (t.kind) {
    case Target::parameter: return t.field->fullName();
    case Target::multi: return (t.offset ? "Section " + juce::String((int) (t.offset - sectionStart(0)) / 8 + 1) : juce::String("Multi")) + " " + t.field->label;
    case Target::multiEffect: return (t.offset ? "Submix " + letter((t.offset - laneStart(0)) / 3) : juce::String("Multi effect")) + " " + t.field->label;
    case Target::drums: break;
  }
  if (!t.offset) return "Drums " + t.field->label;
  const auto key = "Drum " + noteName(k4::Engine::kFirstDrum + (int) (t.offset - drumKeyStart(0)) / 11);
  return key + (t.field->group == "key" ? " " : " source " + t.field->group + " ") + t.field->label;
}
Binding bindData(Processor& p, Target::Kind kind, const Field& f, size_t offset) {
  Binding b;
  describe(b, f);
  b.id = Target{kind, &f, offset, 0}.id(); b.title = targetTitle({kind, &f, offset, 0});
  const auto def = kind == Target::multi ? (offset ? f.get(initMulti().data() + sectionStart(0)) : f.get(initMulti().data()))
                 : kind == Target::drums ? f.get(initDrums().data() + offset) : f.get(initEffect().data() + offset);
  b.normal = def;
  if (kind == Target::multi) { b.get = [&p, &f, offset] { return p.multiValue(f, offset); }; b.set = [&p, &f, offset](int v) { p.setMultiValue(f, offset, v); }; }
  else if (kind == Target::multiEffect) { b.get = [&p, &f, offset] { return p.multiEffectValue(f, offset); }; b.set = [&p, &f, offset](int v) { p.setMultiEffectValue(f, offset, v); }; }
  else { b.get = [&p, &f, offset] { return p.drumValue(f, offset); }; b.set = [&p, &f, offset](int v) { p.setDrumValue(f, offset, v); }; }
  return b;
}

// ---- look ----
Look::Look() {
  setColour(juce::Slider::textBoxTextColourId, text);
  setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
  setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
  setColour(juce::Slider::textBoxHighlightColourId, accent.withAlpha(0.4f));
  setColour(juce::Slider::rotarySliderFillColourId, accent);
  setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
  setColour(juce::TextButton::buttonColourId, line);
  setColour(juce::TextButton::buttonOnColourId, accent);
  setColour(juce::TextButton::textColourOffId, text);
  setColour(juce::TextButton::textColourOnId, back);
  setColour(juce::ToggleButton::textColourId, text);
  setColour(juce::ComboBox::backgroundColourId, well);
  setColour(juce::ComboBox::outlineColourId, line);
  setColour(juce::ComboBox::textColourId, text);
  setColour(juce::ComboBox::arrowColourId, dim);
  setColour(juce::Label::textColourId, text);
  setColour(juce::Label::textWhenEditingColourId, text);
  setColour(juce::TextEditor::backgroundColourId, well);
  setColour(juce::TextEditor::textColourId, text);
  setColour(juce::TextEditor::outlineColourId, line);
  setColour(juce::TextEditor::focusedOutlineColourId, accent);
  setColour(juce::TextEditor::highlightColourId, accent.withAlpha(0.35f));
  setColour(juce::ScrollBar::thumbColourId, juce::Colour(0xff465160));
  setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff20262e));
  setColour(juce::PopupMenu::textColourId, text);
  setColour(juce::PopupMenu::headerTextColourId, dim);
  setColour(juce::PopupMenu::highlightedBackgroundColourId, accent);
  setColour(juce::PopupMenu::highlightedTextColourId, back);
  setColour(juce::TooltipWindow::backgroundColourId, juce::Colour(0xff2a313b));
  setColour(juce::TooltipWindow::textColourId, text);
  setColour(juce::TooltipWindow::outlineColourId, line);
}
juce::Slider::SliderLayout Look::getSliderLayout(juce::Slider& s) {
  juce::Slider::SliderLayout l;
  auto r = s.getLocalBounds();
  if (s.isRotary()) { r.removeFromTop(15); l.textBoxBounds = r.removeFromBottom(16); l.sliderBounds = r; }
  else { l.textBoxBounds = r.removeFromRight(58); l.sliderBounds = r; }
  return l;
}
juce::Label* Look::createSliderTextBox(juce::Slider& s) {
  auto* l = LookAndFeel_V4::createSliderTextBox(s);
  l->setFont(juce::FontOptions(12.5f)); l->setMinimumHorizontalScale(0.7f); l->setBorderSize({0, 0, 0, 0});
  l->setJustificationType(juce::Justification::centred);
  return l;
}
void Look::drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) {
  auto* k = dynamic_cast<Knob*>(&s);
  const auto colour = s.findColour(juce::Slider::rotarySliderFillColourId);
  const float size = (float) juce::jmin(w, h) - 4, radius = size / 2;
  const juce::Point<float> c((float) x + (float) w / 2, (float) y + (float) h / 2 + 1);
  if (k) {
    g.setColour(dim); g.setFont(juce::FontOptions(12.0f));
    g.drawFittedText(k->label, 0, 0, s.getWidth(), 15, juce::Justification::centred, 1, 0.7f);
  }
  const float at = a0 + pos * (a1 - a0);
  const float zero = k && k->binding.middle >= 0 ? a0 + (float) s.valueToProportionOfLength(k->binding.middle) * (a1 - a0) : a0;
  const juce::PathStrokeType stroke(3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
  juce::Path track, fill;
  track.addCentredArc(c.x, c.y, radius, radius, 0, a0, a1, true);
  g.setColour(line); g.strokePath(track, stroke);
  if (std::abs(at - zero) > 0.02f) {
    fill.addCentredArc(c.x, c.y, radius, radius, 0, juce::jmin(zero, at), juce::jmax(zero, at), true);
    g.setColour(s.isMouseOverOrDragging() ? colour.brighter(0.25f) : colour); g.strokePath(fill, stroke);
  }
  const float inner = radius - 5;
  g.setColour(juce::Colour(s.isMouseOverOrDragging() ? 0xff3a4350 : 0xff313944)); g.fillEllipse(c.x - inner, c.y - inner, 2 * inner, 2 * inner);
  g.setColour(text); g.drawLine({c.getPointOnCircumference(inner * 0.35f, at), c.getPointOnCircumference(inner * 0.9f, at)}, 2.2f);
}
void Look::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) {
  const auto track = juce::Rectangle<float>((float) x, (float) y + (float) h / 2 - 2, (float) w, 4);
  g.setColour(line); g.fillRoundedRectangle(track, 2);
  g.setColour(s.findColour(juce::Slider::rotarySliderFillColourId)); g.fillRoundedRectangle(track.withRight(pos), 2);
  g.setColour(text); g.fillEllipse(pos - 6, (float) y + (float) h / 2 - 6, 12, 12);
}
void Look::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) {
  const float h = 16, w = 28, y = ((float) b.getHeight() - h) / 2;
  const auto on = b.findColour(juce::ToggleButton::tickColourId);
  g.setColour(b.getToggleState() ? on : over ? line.brighter(0.15f) : line); g.fillRoundedRectangle(1, y, w, h, h / 2);
  g.setColour(b.getToggleState() ? back : dim); g.fillEllipse(b.getToggleState() ? w - h + 4 : 4, y + 3, h - 6, h - 6);
  g.setColour(b.getToggleState() ? text : dim); g.setFont(juce::FontOptions(13.0f));
  g.drawFittedText(b.getButtonText(), b.getLocalBounds().withTrimmedLeft((int) w + 8), juce::Justification::centredLeft, 1, 0.75f);
}
void Look::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool over, bool down) {
  auto c = colour;
  if (down) c = c.darker(0.2f); else if (over) c = c.brighter(0.12f);
  juce::Path p;
  const auto r = b.getLocalBounds().toFloat();
  p.addRoundedRectangle(r.getX(), r.getY(), r.getWidth(), r.getHeight(), 5, 5, !b.isConnectedOnLeft(), !b.isConnectedOnRight(), !b.isConnectedOnLeft(), !b.isConnectedOnRight());
  g.setColour(c); g.fillPath(p);
}
void Look::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
  g.setFont(getTextButtonFont(b, b.getHeight()));
  g.setColour(b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId));
  g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(2, 0), juce::Justification::centred, 1, 0.72f);
}
void Look::drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics& g, const juce::Path& p, juce::Image&) {
  g.setColour(juce::Colour(0xff20262e)); g.fillPath(p);
  g.setColour(juce::Colour(0xff4a5564)); g.strokePath(p, juce::PathStrokeType(1.5f));
}
void Look::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) {
  g.setColour(b.isMouseOver(true) ? well.brighter(0.08f) : well); g.fillRoundedRectangle(0, 0, (float) w, (float) h, 5);
  g.setColour(line); g.drawRoundedRectangle(0.5f, 0.5f, (float) w - 1, (float) h - 1, 5, 1);
  if (w < 60 && b.getText().length() > 3) return;   // no room for the arrow
  juce::Path p; const float x = (float) w - 13, y = (float) h / 2;
  p.addTriangle(x - 4, y - 2, x + 4, y - 2, x, y + 3); g.setColour(dim); g.fillPath(p);
}
void Look::positionComboBoxText(juce::ComboBox& b, juce::Label& l) {
  l.setBorderSize({0, 0, 0, 0}); l.setBounds(b.getWidth() < 60 ? 5 : 8, 0, b.getWidth() - (b.getWidth() < 60 ? 8 : 28), b.getHeight()); l.setFont(getComboBoxFont(b)); l.setMinimumHorizontalScale(0.7f);
}
void drawCard(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour c) {
  g.setColour(card); g.fillRoundedRectangle(r.toFloat(), 8);
  if (title.isEmpty()) return;
  g.setColour(c); g.fillRoundedRectangle((float) r.getX() + 12, (float) r.getY() + 9, 4, 13, 2);
  g.setColour(text); g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
  g.drawText(title, r.getX() + 22, r.getY() + 5, r.getWidth() - 30, 21, juce::Justification::centredLeft);
}

// ---- controls ----
Knob::Knob(Binding x, juce::Colour c, bool fader) : Control(std::move(x)), label(binding.label) {
  setSliderStyle(fader ? LinearHorizontal : RotaryHorizontalVerticalDrag);
  setTextBoxStyle(fader ? TextBoxRight : TextBoxBelow, false, 58, 16);
  setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
  setColour(rotarySliderFillColourId, c);
  setMouseDragSensitivity(juce::jlimit(110, 260, 2 * (binding.high - binding.low)));
  setRange(binding.low, binding.high, 1);
  setDoubleClickReturnValue(true, binding.normal);
  setTitle(binding.title); setTooltip(binding.title);
  refresh(); updateText();
  onDragStart = [this] { binding.begin(); };
  onDragEnd = [this] { binding.end(); };
  onValueChange = [this] { binding.set(juce::roundToInt(getValue())); };
}
void Knob::refresh() { if (!isMouseButtonDown()) { setValue(binding.get(), juce::dontSendNotification); } }
Choice::Choice(Binding x) : Control(std::move(x)) {
  for (int i = binding.low; i <= binding.high; ++i) addItem(binding.show(i), i + 1);
  setTitle(binding.title); setTooltip(binding.title);
  onChange = [this] { if (getSelectedId() > 0) binding.change(getSelectedId() - 1); };
  refresh();
}
void Choice::refresh() { if (!isPopupActive()) setSelectedId(binding.get() + 1, juce::dontSendNotification); }
Toggle::Toggle(Binding x, juce::Colour c, const juce::String& t, bool inv) : Control(std::move(x)), inverted(inv) {
  setButtonText(t); setTitle(binding.title); setTooltip(binding.title);
  setColour(juce::ToggleButton::tickColourId, c);
  onClick = [this] { binding.change((getToggleState() != inverted) ? 1 : 0); };
  refresh();
}
void Toggle::refresh() { setToggleState((binding.get() != 0) != inverted, juce::dontSendNotification); }
Segments::Segments(Binding x) : Control(std::move(x)) {
  setTitle(binding.title);
  for (int i = binding.low; i <= binding.high; ++i) {
    auto* b = buttons.add(new Part(binding.show(i), [this](const juce::MouseEvent& e) { return menu(e); }));
    b->setConnectedEdges((i > binding.low ? juce::Button::ConnectedOnLeft : 0) | (i < binding.high ? juce::Button::ConnectedOnRight : 0));
    b->setTooltip(binding.title);
    b->onClick = [this, i] { binding.change(i); refresh(); };
    addAndMakeVisible(b);
  }
  refresh();
}
void Segments::refresh() { for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState(binding.get() == binding.low + i, juce::dontSendNotification); }
void Segments::resized() { for (int i = 0; i < buttons.size(); ++i) { const int x = getWidth() * i / buttons.size(); buttons[i]->setBounds(x, 0, getWidth() * (i + 1) / buttons.size() - x - 1, getHeight()); } }
Picker::Picker(Binding x, std::function<void(Picker&)> open) : Control(std::move(x)) {
  setTitle(binding.title);
  for (auto* b : {&back, &middle, &forward}) { addAndMakeVisible(b); b->setTooltip(binding.title); b->setColour(juce::TextButton::buttonColourId, well); }
  back.setTitle("Previous " + binding.title); forward.setTitle("Next " + binding.title);
  back.setColour(juce::TextButton::textColourOffId, dim); forward.setColour(juce::TextButton::textColourOffId, dim);
  back.setConnectedEdges(juce::Button::ConnectedOnRight); middle.setConnectedEdges(juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight); forward.setConnectedEdges(juce::Button::ConnectedOnLeft);
  back.setRepeatSpeed(400, 80); forward.setRepeatSpeed(400, 80);
  back.onClick = [this] { binding.change(binding.get() - 1); refresh(); };
  forward.onClick = [this] { binding.change(binding.get() + 1); refresh(); };
  middle.onClick = [this, open] { open(*this); };
  refresh();
}
void Picker::refresh() { middle.setButtonText(binding.show(binding.get())); }
void Picker::resized() { auto r = getLocalBounds(); const int w = getWidth() < 115 && binding.high < 64 ? 16 : 20; back.setBounds(r.removeFromLeft(w)); forward.setBounds(r.removeFromRight(w)); middle.setBounds(r); }
void openList(Picker& p, int columns) {
  juce::PopupMenu m;
  const auto& b = p.binding;
  const int count = b.high - b.low + 1, each = (count + columns - 1) / columns;
  for (int i = 0; i < count; ++i) {
    if (i && i % each == 0) m.addColumnBreak();
    m.addItem(i + 1, b.show(b.low + i), true, b.get() == b.low + i);
  }
  m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(p), [safe = juce::Component::SafePointer<Picker>(&p)](int r) {
    if (r > 0 && safe) { safe->binding.change(safe->binding.low + r - 1); safe->refresh(); }
  });
}
}  // namespace k4plug

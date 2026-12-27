#include "Pages.h"

namespace k4plug {
using namespace colours;
static const Field& find(const std::vector<Field>& list, const char* id) { for (auto& f : list) if (f.id == id) return f; jassertfalse; return list[0]; }

void Page::refresh() { for (auto& c : all) if (c->component().isVisible()) c->refresh(); }
void Page::place(juce::Component* c, juce::Rectangle<int> r, const juce::String& label) {
  if (label.isNotEmpty()) labels.push_back({c, r.removeFromTop(15), label});
  c->setBounds(r);
}
void Page::paintLabels(juce::Graphics& g) const {
  g.setFont(juce::FontOptions(12.0f));
  for (auto& l : labels) if (l.of->isVisible()) { g.setColour(dim.withMultipliedAlpha(l.of->getAlpha())); g.drawFittedText(l.text, l.at, juce::Justification::centred, 1, 0.75f); }
}
template <class T> static void row(const std::vector<T*>& list, juce::Rectangle<int> r, int columns) {
  for (size_t i = 0; i < list.size(); ++i) {
    const int x = r.getX() + r.getWidth() * (int) i / columns;
    if (auto* c = dynamic_cast<Control*>(list[i])) c->component().setBounds(x, r.getY(), r.getWidth() / columns, r.getHeight());
  }
}
static constexpr int knobH = 68;

// ---- singles ----
static const juce::Rectangle<int> detailCard{0, 186, 610, 284}, filterCard{618, 186, 426, 284}, voiceCard{0, 478, 330, 174}, vibratoCard{338, 478, 254, 174}, lfoCard{600, 478, 188, 174}, effectCard{796, 478, 248, 174};

SinglesPage::SinglesPage(Processor& p, Waves& w) : Page(p, w) {
  const auto bind = [&p](const juce::String& id) { return bindParameter(p, id); };
  const auto view = [this](auto* v) { views.add(v); addAndMakeVisible(v); return v; };
  for (int i = 0; i < 4; ++i) {
    auto& s = sources[(size_t) i];
    const auto g = "s" + juce::String(i + 1);
    const auto c = source(i);
    s.on = add<Toggle>(bind(g + "Mute"), c, "Source " + juce::String(i + 1), true);
    s.wave = view(new WaveView(w, bindWave(p, bind(g + "Wave"), bind(g + "Set")), c));
    s.number = add<Picker>(bindWave(p, bind(g + "Wave"), bind(g + "Set")), [v = s.wave](Picker&) { v->browse(); });
    s.level = knob(bind(g + "Level"), c); s.coarse = knob(bind(g + "Coarse"), c); s.fine = knob(bind(g + "Fine"), c);
    const auto envelope = [&] { return EnvelopeView::Bindings{bind(g + "Delay"), bind(g + "Attack"), bind(g + "Decay"), bind(g + "Sustain"), bind(g + "Release")}; };
    s.mini = view(new EnvelopeView(envelope(), c, true));
    s.envelope = view(new EnvelopeView(envelope(), c, false));
    for (auto* n : {"Delay", "Attack", "Decay", "Sustain", "Release"}) s.times.push_back(knob(bind(g + n), c));
    s.response = {knob(bind(g + "LevVel"), c, "Velocity"), knob(bind(g + "LevPress"), c, "Pressure"), knob(bind(g + "LevKey"), c, "Key"),
                  knob(bind(g + "OnVel"), c, "Vel > attack"), knob(bind(g + "OffVel"), c, "Vel > release"), knob(bind(g + "TimeKey"), c, "Key > times")};
    s.switches = {add<Toggle>(bind(g + "Track"), c, "Key tracking"), add<Toggle>(bind(g + "Vib"), c, "Vibrato"), add<Toggle>(bind(g + "Press"), c, "Pressure pitch")};
    s.fixed = add<Picker>(bind(g + "Fixed"), [](Picker& x) { openList(x, 8); });
    s.velCurve = add<Picker>(bind(g + "VelCurve"), [](Picker& x) { openList(x, 1); });
    s.keyCurve = add<Picker>(bind(g + "KsCurve"), [](Picker& x) { openList(x, 1); });
  }
  for (int i = 0; i < 2; ++i) {
    auto& f = filters[(size_t) i];
    const auto g = "f" + juce::String(i + 1);
    const auto c = colours::filter;
    f.view = view(new FilterView(bind(g + "Cutoff"), bind(g + "Res"), c));
    f.envelope = view(new EnvelopeView({{}, bind(g + "Attack"), bind(g + "Decay"), bind(g + "Sustain"), bind(g + "Release")}, c, false));
    f.lfo = add<Toggle>(bind(g + "Lfo"), colours::lfo, "LFO");
    for (auto* n : {"Cutoff", "Res", "Depth", "Attack", "Decay", "Sustain", "Release"}) f.top.push_back(knob(bind(g + n), c));
    f.bottom = {knob(bind(g + "CutVel"), c, "Velocity"), knob(bind(g + "CutPress"), c, "Pressure"), knob(bind(g + "CutKey"), c, "Key"), knob(bind(g + "DepthVel"), c, "Vel > env"),
                knob(bind(g + "OnVel"), c, "Vel > atk"), knob(bind(g + "OffVel"), c, "Vel > rel"), knob(bind(g + "TimeKey"), c, "Key > times")};
    filterTab[i].setButtonText("Filter " + juce::String(i + 1));
    filterTab[i].setColour(juce::TextButton::buttonOnColourId, c);
    filterTab[i].setConnectedEdges(i ? juce::Button::ConnectedOnLeft : juce::Button::ConnectedOnRight);
    filterTab[i].onClick = [this, i] { showFilter(i); };
    addAndMakeVisible(filterTab[i]);
  }
  voice = {knob(bind("volume"), accent), knob(bind("bendRange"), accent), knob(bind("wheelDepth"), accent), knob(bind("pressFreq"), accent, "Press. pitch")};
  sourceMode = add<Segments>(bind("sourceMode")); playMode = add<Choice>(bind("playMode")); submix = add<Choice>(bind("submix")); wheel = add<Choice>(bind("wheelAssign"));
  am12 = add<Toggle>(bind("am12"), accent, "AM 1 > 2"); am34 = add<Toggle>(bind("am34"), accent, "AM 3 > 4");
  vibShape = add<Choice>(bind("vibShape"));
  vibrato = {knob(bind("vibSpeed"), colours::lfo, "Speed"), knob(bind("vibDepth"), colours::lfo, "Depth"), knob(bind("vibPress"), colours::lfo, "Pressure"),
             knob(bind("abTime"), colours::lfo, "Bend time"), knob(bind("abDepth"), colours::lfo, "Bend depth"), knob(bind("abKey"), colours::lfo, "Bend key"), knob(bind("abVel"), colours::lfo, "Bend vel.")};
  lfoShape = add<Choice>(bind("lfoShape"));
  lfo = {knob(bind("lfoSpeed"), colours::lfo, "Speed"), knob(bind("lfoDelay"), colours::lfo, "Delay"), knob(bind("lfoDepth"), colours::lfo, "Depth"), knob(bind("lfoPress"), colours::lfo, "Pressure")};
  effectNumber = add<Picker>(bind("effect"), [](Picker& x) { openList(x, 2); });
  effectType = add<Choice>(bind("fxType"));
  for (auto* n : {"fx1", "fx2", "fx3", "fxPan", "fxSend1", "fxSend2"}) effect.push_back(knob(bind(n), colours::effect));
  for (auto* c : getChildren()) c->addMouseListener(this, false);
  setSize(width, height);
  select(0); showFilter(0);
}
void SinglesPage::resized() {
  for (int i = 0; i < 4; ++i) {
    auto& s = sources[(size_t) i];
    auto r = sourceCard(i).reduced(10, 0);
    s.on->setBounds(r.withHeight(30).withWidth(110));
    s.wave->setBounds(r.getX(), 32, r.getWidth(), 48);
    s.number->setBounds(r.getRight() - 96, 4, 96, 22);
    row(std::vector<Knob*>{s.level, s.coarse, s.fine}, {r.getX() - 4, 92, 168, 78}, 3);
    s.mini->setBounds(r.getX() + 168, 92, r.getWidth() - 168, 74);
    auto d = detailCard.reduced(10, 0).withTrimmedTop(30);
    s.envelope->setBounds(d.removeFromTop(94)); d.removeFromTop(6);
    auto a = d.removeFromTop(knobH);
    row(s.times, a.removeFromLeft(330), 5); a.removeFromLeft(14);
    auto left = a.removeFromLeft(126);
    for (auto* t : s.switches) t->component().setBounds(left.removeFromTop(22));
    place(s.fixed, a.withHeight(37).withTrimmedLeft(4), "Fixed key");
    d.removeFromTop(18);                       // room for the row's captions
    auto b = d.removeFromTop(knobH);
    row(s.response, b.removeFromLeft(396), 6); b.removeFromLeft(12);
    place(s.velCurve, b.removeFromLeft(84).withHeight(39), "Velocity curve"); b.removeFromLeft(8);
    place(s.keyCurve, b.withHeight(39), "Key curve");
  }
  for (int i = 0; i < 2; ++i) {
    auto& f = filters[(size_t) i];
    auto r = filterCard.reduced(10, 0);
    filterTab[i].setBounds(r.getX() + 2 + i * 74, r.getY() + 5, 74, 21);
    f.lfo->setBounds(r.getRight() - 66, r.getY() + 5, 66, 21);
    r.removeFromTop(30);
    auto pictures = r.removeFromTop(94); r.removeFromTop(6);
    f.view->setBounds(pictures.removeFromLeft(178)); pictures.removeFromLeft(6); f.envelope->setBounds(pictures);
    row(f.top, r.removeFromTop(knobH), 7); r.removeFromTop(18);
    row(f.bottom, r.removeFromTop(knobH), 7);
  }
  auto v = voiceCard.reduced(10, 0).withTrimmedTop(26);
  row(voice, v.removeFromTop(knobH), 4); v.removeFromTop(1);
  auto one = v.removeFromTop(37);
  place(&sourceMode->component(), one.removeFromLeft(166), "Source mode"); one.removeFromLeft(6);
  place(&playMode->component(), one.removeFromLeft(80), "Play mode"); one.removeFromLeft(6);
  place(&submix->component(), one, "Submix"); v.removeFromTop(1);
  auto two = v.removeFromTop(37);
  place(&wheel->component(), two.removeFromLeft(96), "Mod wheel to"); two.removeFromLeft(12); two.removeFromTop(15);
  am12->component().setBounds(two.removeFromLeft(100)); am34->component().setBounds(two);
  const auto grid = [this](juce::Rectangle<int> card, const std::vector<Control*>& list, int columns, int skip) {
    auto r = card.reduced(8, 0).withTrimmedTop(28);
    for (size_t i = 0; i < list.size(); ++i) {
      const int k = (int) i + skip;
      list[i]->component().setBounds(r.getX() + r.getWidth() * (k % columns) / columns, r.getY() + k / columns * 72, r.getWidth() / columns, knobH);
    }
    return juce::Rectangle<int>(r.getX() + 1, r.getY(), r.getWidth() * skip / columns - 5, knobH);
  };
  place(&vibShape->component(), grid(vibratoCard, vibrato, 4, 1).withHeight(39).translated(0, 8), "Shape");
  place(&lfoShape->component(), grid(lfoCard, lfo, 3, 1).withHeight(39).translated(0, 8), "Shape");
  auto e = grid(effectCard, effect, 4, 2);
  effectNumber->component().setBounds(e.removeFromTop(24).translated(0, 4)); e.removeFromTop(8); effectType->component().setBounds(e.removeFromTop(24).translated(0, 2));
}
void SinglesPage::select(int n) {
  selected = n;
  for (int i = 0; i < 4; ++i) {
    auto& s = sources[(size_t) i];
    const bool on = i == n;
    s.envelope->setVisible(on);
    for (auto* list : {&s.times, &s.response, &s.switches}) for (auto* c : *list) c->component().setVisible(on);
    for (auto* c : {s.fixed, s.velCurve, s.keyCurve}) c->setVisible(on);
  }
  refresh(); repaint();
}
void SinglesPage::showFilter(int n) {
  filter = n;
  for (int i = 0; i < 2; ++i) {
    auto& f = filters[(size_t) i];
    filterTab[i].setToggleState(i == n, juce::dontSendNotification);
    f.view->setVisible(i == n); f.envelope->setVisible(i == n); f.lfo->setVisible(i == n);
    for (auto* list : {&f.top, &f.bottom}) for (auto* c : *list) c->component().setVisible(i == n);
  }
  refresh(); repaint();
}
void SinglesPage::mouseDown(const juce::MouseEvent& e) {
  const auto p = e.getEventRelativeTo(this).getPosition();
  for (int i = 0; i < 4; ++i) if (sourceCard(i).contains(p) && i != selected) select(i);
}
void SinglesPage::refresh() {
  Page::refresh();
  for (auto* v : views) {
    if (auto* x = dynamic_cast<WaveView*>(v)) x->refresh();
    if (auto* x = dynamic_cast<EnvelopeView*>(v)) x->refresh();
    if (auto* x = dynamic_cast<FilterView*>(v)) x->refresh();
  }
  const int m = sourceMode->binding.get(), t = effectType->binding.get(), n = effectNumber->binding.get();
  if (t != type) { for (size_t i = 0; i < 3; ++i) dynamic_cast<Knob*>(effect[i])->setLabel(effectLabel(t, (int) i)); effect[5]->component().setAlpha(t >= 9 ? 1.0f : 0.35f); }
  if (m != mode) {                             // grey out what the source mode does not use
    for (int i = 0; i < 4; ++i) {
      auto& s = sources[(size_t) i];
      const float a = m == 0 && i > 1 ? 0.35f : 1.0f;
      for (auto* c : std::initializer_list<juce::Component*>{s.on, s.wave, s.number, s.level, s.coarse, s.fine, s.mini, s.envelope, s.fixed, s.velCurve, s.keyCurve}) c->setAlpha(a);
      for (auto* list : {&s.times, &s.response, &s.switches}) for (auto* c : *list) c->component().setAlpha(a);
    }
    const float a = m == 1 ? 1.0f : 0.35f;
    auto& f = filters[1];
    f.view->setAlpha(a); f.envelope->setAlpha(a); f.lfo->setAlpha(a); filterTab[1].setAlpha(m == 1 ? 1.0f : 0.5f);
    for (auto* list : {&f.top, &f.bottom}) for (auto* c : *list) c->component().setAlpha(a);
  }
  if (t != type || m != mode || n != number) { type = t; mode = m; number = n; repaint(); }
}
void SinglesPage::paint(juce::Graphics& g) {
  for (int i = 0; i < 4; ++i) {
    const auto r = sourceCard(i);
    drawCard(g, r, {}, {});
    if (i == selected) { g.setColour(source(i)); g.drawRoundedRectangle(r.toFloat().reduced(0.75f), 8, 1.5f); }
  }
  const bool unused = mode == 0 && selected > 1;
  drawCard(g, detailCard, "Source " + juce::String(selected + 1) + (unused ? " (not used in Normal mode)" : ""), source(selected));
  drawCard(g, filterCard, {}, {});
  drawCard(g, voiceCard, "Voice", accent); drawCard(g, vibratoCard, "Vibrato and auto bend", colours::lfo); drawCard(g, lfoCard, "Filter LFO", colours::lfo);
  drawCard(g, effectCard, "Effect " + juce::String(number + 1), colours::effect);
  const auto caption = [&g](const juce::String& s, int x, int y, int w) {
    g.setFont(juce::FontOptions(11.5f, juce::Font::bold)); g.setColour(dim.withAlpha(0.8f)); g.drawText(s, x, y, w, 14, juce::Justification::centredLeft);
    const int tw = juce::GlyphArrangement::getStringWidthInt(g.getCurrentFont(), s); g.setColour(line); g.drawHorizontalLine(y + 7, (float) (x + tw + 6), (float) (x + w));
  };
  const int y = detailCard.getY() + 30 + 94 + 6 + knobH + 2;
  caption("LEVEL FROM", detailCard.getX() + 12, y, 186); caption("ENVELOPE FROM", detailCard.getX() + 210, y, 192); caption("CURVES", detailCard.getX() + 418, y, 180);
  caption("CUTOFF FROM", filterCard.getX() + 12, y, 164); caption("ENVELOPE FROM", filterCard.getX() + 186, y, 230);
  g.setFont(juce::FontOptions(12.0f)); g.setColour(dim);
  g.drawText(mode == 1 ? (filter == 0 ? "for sources 1 and 2" : "for sources 3 and 4") : filter == 0 ? (mode == 2 ? "both filters in series" : "for sources 1 and 2") : "used in Twin mode only",
             filterCard.getX() + 168, filterCard.getY() + 5, 170, 21, juce::Justification::centredLeft);
  paintLabels(g);
}

// ---- multis ----
static const juce::Rectangle<int> multiCard{0, 388, 330, 264}, lanesCard{338, 388, 706, 264};
MultiPage::MultiPage(Processor& p, Waves& w) : Page(p, w) {
  for (int i = 0; i < 8; ++i) {
    auto& s = sections[(size_t) i];
    const auto c = source(i / 2);
    const auto bind = [&p, i](const char* id) { return bindData(p, Target::multi, find(sectionFields(), id), sectionStart(i)); };
    s.on = add<Toggle>(bind("mute"), c, "Section " + juce::String(i + 1), true);
    auto single = bind("single"); single.show = [&p](int v) { return slotName(v) + " " + p.slotPatchName(v); };
    s.single = add<Picker>(std::move(single), [](Picker& x) { openList(x, 4); });
    s.level = knob(bind("level"), c); s.tune = knob(bind("tune"), c); s.transpose = knob(bind("transpose"), c);
    s.low = knob(bind("low"), c, "Low key"); s.high = knob(bind("high"), c, "High key");
    s.zone = new ZoneView(bind("low"), bind("high"), c); views.add(s.zone); addAndMakeVisible(s.zone);
    s.channel = add<Choice>(bind("channel")); s.velocity = add<Choice>(bind("velocity")); s.source = add<Choice>(bind("source")); s.submix = add<Choice>(bind("submix"));
    const char* const names[] = {"fxPan", "fxSend1", "fxSend2"};
    for (size_t k = 0; k < 3; ++k) lanes[(size_t) i][k] = knob(bindData(p, Target::multiEffect, find(laneFields(), names[k]), laneStart(i)), colours::effect);
  }
  volume = knob(bindData(p, Target::multi, multiFields()[0], 0), accent);
  effect = add<Picker>(bindData(p, Target::multi, multiFields()[1], 0), [](Picker& x) { openList(x, 2); });
  effectType = add<Choice>(bindData(p, Target::multiEffect, effectFields()[0], 0));
  for (size_t k = 0; k < 3; ++k) settings[k] = knob(bindData(p, Target::multiEffect, effectFields()[k + 1], 0), colours::effect);
  setSize(width, height);
}
void MultiPage::resized() {
  for (int i = 0; i < 8; ++i) {
    auto& s = sections[(size_t) i];
    auto r = strip(i).reduced(8, 0);
    const auto pair = [&r](int h, int gap) { auto a = r.removeFromTop(h); r.removeFromTop(gap); return std::pair(a.withTrimmedRight(a.getWidth() / 2 + 2), a.withTrimmedLeft(a.getWidth() / 2 + 2)); };
    s.on->setBounds(r.removeFromTop(30)); s.single->setBounds(r.removeFromTop(24)); r.removeFromTop(6);
    { const auto [a, b] = pair(knobH, 3); s.level->setBounds(a); s.tune->setBounds(b); }
    { const auto [a, b] = pair(knobH, 3); s.transpose->setBounds(a); place(s.channel, b.withHeight(39).translated(0, 8), "Channel"); }
    s.zone->setBounds(r.removeFromTop(16)); r.removeFromTop(3);
    { const auto [a, b] = pair(knobH, 3); s.low->setBounds(a); s.high->setBounds(b); }
    { const auto [a, b] = pair(38, 3); place(s.velocity, a, "Velocity"); place(s.submix, b, "Submix"); }
    place(s.source, r.removeFromTop(38), "Played by");
    for (int k = 0; k < 3; ++k) lanes[(size_t) i][(size_t) k]->setBounds(lanesCard.getX() + 8 + i * 86, lanesCard.getY() + 44 + k * 72, 84, knobH);
  }
  auto r = multiCard.reduced(12, 0).withTrimmedTop(38);
  auto a = r.removeFromTop(knobH);
  volume->setBounds(a.removeFromLeft(90)); a.removeFromLeft(10);
  place(effect, a.removeFromLeft(80).withHeight(39).translated(0, 8), "Effect"); a.removeFromLeft(8);
  place(effectType, a.withHeight(39).translated(0, 8), "Type");
  r.removeFromTop(20); a = r.removeFromTop(knobH + 6);
  for (int k = 0; k < 3; ++k) settings[(size_t) k]->setBounds(a.getX() + k * 102, a.getY(), 100, a.getHeight());
}
void MultiPage::refresh() {
  Page::refresh();
  for (auto& s : sections) {
    s.zone->refresh();
    const float a = s.on->getToggleState() ? 1.0f : 0.35f;
    if (a != s.level->getAlpha()) {
      for (auto* c : std::initializer_list<juce::Component*>{s.single, s.level, s.tune, s.transpose, s.low, s.high, s.zone, s.channel, s.velocity, s.source, s.submix}) c->setAlpha(a);
      repaint();
    }
  }
  const int t = effectType->binding.get(), n = effect->binding.get();
  if (t != type || n != number) {
    type = t; number = n;
    for (size_t k = 0; k < 3; ++k) settings[k]->setLabel(effectLabel(t, (int) k));
    for (auto& l : lanes) l[2]->setAlpha(t >= 9 ? 1.0f : 0.35f);
    repaint();
  }
}
void MultiPage::paint(juce::Graphics& g) {
  for (int i = 0; i < 8; ++i) drawCard(g, strip(i), {}, {});
  drawCard(g, multiCard, "Multi", accent); drawCard(g, lanesCard, "Effect " + juce::String(number + 1) + ": submixes", colours::effect);
  g.setFont(juce::FontOptions(13.0f, juce::Font::bold)); g.setColour(text);
  for (int i = 0; i < 8; ++i) g.drawText(juce::String::charToString((juce::juce_wchar) ('A' + i)), lanesCard.getX() + 8 + i * 86, lanesCard.getY() + 27, 84, 16, juce::Justification::centred);
  g.setFont(juce::FontOptions(12.0f)); g.setColour(dim);
  g.drawFittedText("Effects are shared: storing this multi also changes effect " + juce::String(number + 1) + " for others that use it.", multiCard.reduced(14, 8).removeFromBottom(34), juce::Justification::centredLeft, 2);
  paintLabels(g);
}

// ---- drums ----
static const juce::Rectangle<int> commonCard{772, 424, 272, 228};
static juce::Rectangle<int> drumSource(int s) { return {s * 386, 424, 378, 228}; }
juce::Rectangle<int> DrumPage::pad(int k) { return k == 60 ? juce::Rectangle<int>(966, 0, 78, 78) : juce::Rectangle<int>(k % 12 * 80 + (k % 12 > 11 ? 6 : 0), (4 - k / 12) * 83, 77, 78); }
DrumPage::DrumPage(Processor& p, Waves& w) : Page(p, w), seen((size_t) k4::Engine::kDrums * 2, -1) {
  for (int k = 0; k < k4::Engine::kDrums; ++k) {
    std::array<Source, 2> pairOf{};
    const auto bind = [&p, k](const juce::String& id) { return bindData(p, Target::drums, find(drumKeyFields(), id.toRawUTF8()), drumKeyStart(k)); };
    for (int i = 0; i < 2; ++i) {
      auto& s = pairOf[(size_t) i];
      const auto n = juce::String(i + 1);
      s.view = new WaveView(w, bindWave(p, bind("wave" + n), bind("set" + n)), source(i)); views.add(s.view); addChildComponent(s.view);
      s.wave = add<Picker>(bindWave(p, bind("wave" + n), bind("set" + n)), [v = s.view](Picker&) { v->browse(); });
      s.level = knob(bind("level" + n), source(i)); s.tune = knob(bind("tune" + n), source(i)); s.decay = knob(bind("decay" + n), source(i));
      for (auto* c : std::initializer_list<juce::Component*>{s.wave, s.level, s.tune, s.decay}) c->setVisible(false);
    }
    keys.push_back(pairOf);
    submixes.push_back(add<Choice>(bind("submix"))); submixes.back()->setVisible(false);
  }
  channel = add<Choice>(bindData(p, Target::drums, drumFields()[0], 0));
  volume = knob(bindData(p, Target::drums, drumFields()[1], 0), accent); velocity = knob(bindData(p, Target::drums, drumFields()[2], 0), accent, "Velocity");
  setSize(width, height);
  setKey(0);
}
void DrumPage::resized() {
  for (size_t k = 0; k < keys.size(); ++k) {
    for (int i = 0; i < 2; ++i) {
      auto& s = keys[k][(size_t) i];
      auto r = drumSource(i).reduced(12, 0);
      s.wave->setBounds(r.getRight() - 100, r.getY() + 5, 100, 22);
      r.removeFromTop(34); s.view->setBounds(r.removeFromTop(92)); r.removeFromTop(10);
      row(std::vector<Knob*>{s.level, s.tune, s.decay}, r.withHeight(82), 3);
    }
    if (k < submixes.size()) submixes[k]->setBounds(commonCard.getX() + 12, commonCard.getY() + 49, 76, 23);
  }
  auto r = commonCard.reduced(12, 0).withTrimmedTop(136);
  place(channel, r.removeFromLeft(76).withHeight(39).translated(0, 14), "Channel"); r.removeFromLeft(12);
  volume->setBounds(r.removeFromLeft(80).withHeight(80)); velocity->setBounds(r.withHeight(80));
}
void DrumPage::setKey(int n) {
  n = juce::jlimit(0, k4::Engine::kDrums - 1, n);
  for (int k : {selected, n}) {
    const bool on = k == n;
    for (auto& s : keys[(size_t) k]) for (auto* c : std::initializer_list<juce::Component*>{s.view, s.wave, s.level, s.tune, s.decay}) c->setVisible(on);
    submixes[(size_t) k]->setVisible(on);
  }
  selected = n;
  refresh(); repaint();
}
void DrumPage::refresh() {
  Page::refresh();
  for (auto& s : keys[(size_t) selected]) s.view->refresh();
  bool changed = false;
  for (size_t k = 0; k < keys.size(); ++k) for (size_t i = 0; i < 2; ++i) if (const int v = keys[k][i].wave->binding.get(); v != seen[2 * k + i]) { seen[2 * k + i] = v; changed = true; }
  if (changed) repaint(0, 0, width, 420);
}
void DrumPage::mouseDown(const juce::MouseEvent& e) {
  for (int k = 0; k < k4::Engine::kDrums; ++k) if (pad(k).contains(e.getPosition())) {
    if (onSelect) onSelect(k); else setKey(k);
    stop(); sounding = k4::Engine::kFirstDrum + k;
    proc.keyboard.noteOn(1, sounding, 0.8f);
    return;
  }
}
void DrumPage::stop() { if (sounding >= 0) proc.keyboard.noteOff(1, sounding, 0); sounding = -1; }
void DrumPage::paint(juce::Graphics& g) {
  for (int k = 0; k < k4::Engine::kDrums; ++k) {
    const auto r = pad(k);
    const bool black = juce::MidiMessage::isMidiNoteBlack(k4::Engine::kFirstDrum + k), on = k == selected;
    g.setColour(on ? line.brighter(0.1f) : black ? well : card); g.fillRoundedRectangle(r.toFloat(), 7);
    g.setColour(on ? accent : line); g.drawRoundedRectangle(r.toFloat().reduced(0.75f), 7, on ? 1.5f : 1);
    g.setFont(juce::FontOptions(12.5f, juce::Font::bold)); g.setColour(on ? text : dim); g.drawText(noteName(k4::Engine::kFirstDrum + k), r.getX() + 7, r.getY() + 4, 40, 16, juce::Justification::centredLeft);
    for (int i = 0; i < 2; ++i) {
      const auto& s = keys[(size_t) k][(size_t) i];
      const float loud = (float) s.level->binding.get() / 100.0f;
      const auto a = juce::Rectangle<float>((float) r.getX() + 7, (float) r.getY() + 22 + (float) i * 26, (float) r.getWidth() - 14, 23);
      const auto p = waves.path(s.wave->binding.get(), a);
      g.setColour(source(i).withAlpha(0.2f + 0.75f * loud));
      if (k4::isCycle(s.wave->binding.get())) g.strokePath(p, juce::PathStrokeType(1.2f)); else g.fillPath(p);
    }
  }
  const auto key = noteName(k4::Engine::kFirstDrum + selected);
  for (int i = 0; i < 2; ++i) drawCard(g, drumSource(i), key + " source " + juce::String(i + 1), source(i));
  drawCard(g, commonCard, "Key " + key, accent);
  g.setFont(juce::FontOptions(12.0f)); g.setColour(dim);
  g.drawText("Submix", commonCard.getX() + 12, commonCard.getY() + 34, 76, 14, juce::Justification::centred);
  g.drawFittedText("Drums also play next to the selected single or multi, on their own channel, and use its effect.", commonCard.getX() + 102, commonCard.getY() + 28, 158, 62, juce::Justification::centredLeft, 4);
  g.setColour(line); g.drawHorizontalLine(commonCard.getY() + 100, (float) commonCard.getX() + 12, (float) commonCard.getRight() - 12);
  g.setColour(text); g.setFont(juce::FontOptions(14.0f, juce::Font::bold)); g.drawText("All drums", commonCard.getX() + 14, commonCard.getY() + 108, 120, 20, juce::Justification::centredLeft);
  paintLabels(g);
}
}  // namespace k4plug

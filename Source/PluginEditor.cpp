#include "PluginEditor.h"

namespace k4plug {
namespace {
const juce::Colour back{0xff1d2023}, panelBack{0xff282c30}, cellBack{0xff181a1d}, bar{0xff2f6f8f}, text{0xffe6e8ea}, dim{0xffa3abb2}, accent{0xff6cc3e8};
constexpr int rowH = 23, top = 56, listW = 176, keysH = 64, gap = 10;
struct Column { int x, w; };
int groupColumn(const juce::String& g) { return g == "common" ? 0 : g == "fx" ? 7 : g[0] == 's' ? g[1] - '0' : g[1] - '0' + 4; }
// Label column and value column positions for the three blocks.
constexpr int commonX = listW + 2 * gap, commonLabel = 112, commonW = 206;
constexpr int sourceX = commonX + commonW + gap, sourceLabel = 112, sourceCell = 88, sourceW = sourceLabel + 4 * sourceCell + 6;
constexpr int filterX = sourceX + sourceW + gap, filterLabel = 122;
constexpr int filterW = Panel::width - gap - filterX, filterCell = (filterW - filterLabel - 6) / 2;
constexpr int effectTop = 16;                   // the effect block starts this many rows down, under the filters
juce::Rectangle<int> cellArea(int column, int row) {
  if (column == 7) row += effectTop + 1;
  const int y = top + 24 + row * rowH;
  if (column == 0) return {commonX + commonLabel, y, commonW - commonLabel - 6, rowH - 2};
  if (column <= 4) return {sourceX + sourceLabel + (column - 1) * sourceCell, y, sourceCell - 3, rowH - 2};
  if (column == 7) return {filterX + filterLabel, y, 2 * filterCell - 3, rowH - 2};
  return {filterX + filterLabel + (column - 5) * filterCell, y, filterCell - 3, rowH - 2};
}
}  // namespace

Look::Look() {
  setColour(juce::Slider::textBoxTextColourId, text);
  setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
  setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
  setColour(juce::ListBox::backgroundColourId, panelBack);
  setColour(juce::TextButton::buttonColourId, juce::Colour(0xff3a4046));
  setColour(juce::TextButton::textColourOffId, text);
  setColour(juce::Label::textColourId, text);
  setColour(juce::ScrollBar::thumbColourId, juce::Colour(0xff59626a));
}
void Look::drawLinearSlider(juce::Graphics& g, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) {
  const auto r = s.getLocalBounds().toFloat();
  g.setColour(cellBack); g.fillRoundedRectangle(r, 3);
  const auto inner = r.reduced(1);
  const float lo = (float) s.valueToProportionOfLength(s.getValue()), zero = s.getMinimum() < 0 ? (float) s.valueToProportionOfLength(0) : 0.0f;
  float from = zero, to = lo;
  if (auto* c = dynamic_cast<Cell*>(&s)) {
    if (c->field.offset < -1) from = (float) s.valueToProportionOfLength(-c->field.offset);   // centre-zero settings fill from the middle
    if (c->field.choices.size() > 2) return;
  }
  if (auto* b = dynamic_cast<Bar*>(&s)) {
    if (b->field.offset < -1) from = (float) s.valueToProportionOfLength(-b->field.offset);
    if (b->field.choices.size() > 2) return;
  }
  if (from > to) std::swap(from, to);
  g.setColour(bar); g.fillRoundedRectangle(inner.getX() + from * inner.getWidth(), inner.getY(), juce::jmax(2.0f, (to - from) * inner.getWidth()), inner.getHeight(), 2);
}
juce::Label* Look::createSliderTextBox(juce::Slider& s) {
  auto* l = LookAndFeel_V4::createSliderTextBox(s);
  l->setFont(juce::FontOptions(13.0f)); l->setMinimumHorizontalScale(0.75f);
  return l;
}

Cell::Cell(Processor& p, const Field& f) : field(f), attachment(p.state, f.id, *this) {
  setSliderStyle(juce::Slider::LinearBar);
  setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 20);
  setTitle(f.fullName()); setTooltip(f.fullName());
  setScrollWheelEnabled(true);
}

Bar::Bar(const Field& f, std::function<int()> readValue, std::function<void(int)> write, std::function<juce::String(int)> show) : field(f), read(std::move(readValue)) {
  setSliderStyle(juce::Slider::LinearBar);
  setTextBoxStyle(juce::Slider::TextBoxLeft, false, 80, 20);
  if (!show) show = [&f](int v) { return f.text(v); };
  textFromValueFunction = [show](double v) { return show(juce::roundToInt(v)); };
  valueFromTextFunction = [show, &f](const juce::String& s) {
    for (int i = f.low; i <= f.high; ++i) if (show(i).equalsIgnoreCase(s.trim())) return (double) i;
    return (double) f.parse(s);
  };
  setRange(f.low, f.high, 1);
  setValue(read(), juce::dontSendNotification); updateText();
  setTitle(f.label); setTooltip(f.label);
  onValueChange = [this, write = std::move(write)] { write(juce::roundToInt(getValue())); };
}
void Bar::refresh() {
  if (isMouseButtonDown()) return;
  setValue(read(), juce::dontSendNotification);
  updateText();                                // the text can change without the value, as when a single is renamed
}

namespace {
constexpr int pageLabel = 104, sectionW = 112, multiTop = 24 + rowH + 14;     // page positions count from the page's own corner
juce::Rectangle<int> pageCell(int column, int y, int columns = 1) { return {pageLabel + column * sectionW, y, columns * sectionW - 3, rowH - 2}; }
int sectionY(int row) { return multiTop + 24 + row * rowH; }
int effectY(int row) { return sectionY((int) sectionFields().size()) + 16 + row * rowH; }
void panelTitle(juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Justification j = juce::Justification::centredLeft) {
  g.setFont(juce::FontOptions(14.0f, juce::Font::bold)); g.setColour(accent); g.drawText(s, r, j);
}
void panelLabel(juce::Graphics& g, const juce::String& s, int x, int y, int w) {
  g.setFont(juce::FontOptions(13.0f)); g.setColour(text); g.drawText(s, x, y, w, rowH - 2, juce::Justification::centredLeft);
}
}  // namespace

MultiPage::MultiPage(Processor& p) : proc(p) {
  auto add = [this](auto& list, Bar* b, const juce::String& title) { list.emplace_back(b); b->setTitle(title); b->setTooltip(title); addAndMakeVisible(b); };
  for (auto& f : multiFields()) add(common, new Bar(f, [this, &f] { return proc.multiValue(f, 0); }, [this, &f](int v) { proc.setMultiValue(f, 0, v); }), "Multi " + f.label);
  for (auto& f : sectionFields()) for (int s = 0; s < k4::kSections; ++s) {
    const auto at = sectionStart(s);
    std::function<juce::String(int)> show;
    if (f.id == "single") show = [this](int v) { return slotName(v) + " " + proc.slotPatchName(v); };
    add(sections, new Bar(f, [this, &f, at] { return proc.multiValue(f, at); }, [this, &f, at](int v) { proc.setMultiValue(f, at, v); }, show), "Section " + juce::String(s + 1) + " " + f.label);
  }
  for (auto& f : effectFields()) add(effect, new Bar(f, [this, &f] { return proc.multiEffectValue(f, 0); }, [this, &f](int v) { proc.setMultiEffectValue(f, 0, v); }), "Effect " + f.label);
  for (auto& f : laneFields()) for (int s = 0; s < 8; ++s) {
    const auto at = laneStart(s);
    add(lanes, new Bar(f, [this, &f, at] { return proc.multiEffectValue(f, at); }, [this, &f, at](int v) { proc.setMultiEffectValue(f, at, v); }),
        "Submix " + juce::String::charToString((juce::juce_wchar) ('A' + s)) + " " + f.label);
  }
}
void MultiPage::resized() {
  for (size_t i = 0; i < common.size(); ++i) common[i]->setBounds(pageCell((int) i * 2, 24));
  for (size_t i = 0; i < sections.size(); ++i) sections[i]->setBounds(pageCell((int) i % 8, sectionY((int) i / 8)));
  for (size_t i = 0; i < effect.size(); ++i) effect[i]->setBounds(pageCell((int) i * 2, effectY(2), 2));
  for (size_t i = 0; i < lanes.size(); ++i) lanes[i]->setBounds(pageCell((int) i % 8, effectY(4 + (int) i / 8) + 6));
}
void MultiPage::refresh() {
  for (auto* list : {&common, &sections, &effect, &lanes}) for (auto& b : *list) b->refresh();
  static const auto isMute = [](const Field& f) { return f.id == "mute"; };
  bool muted[8]{};
  for (size_t i = 0; i < sections.size(); ++i) if (isMute(sections[i]->field)) muted[i % 8] = sections[i]->getValue() > 0;
  for (size_t i = 0; i < sections.size(); ++i) sections[i]->setAlpha(muted[i % 8] && !isMute(sections[i]->field) ? 0.35f : 1.0f);
  const int type = proc.multiEffectValue(effectFields()[0], 0), number = proc.multiValue(multiFields()[1], 0);
  for (size_t i = 16; i < lanes.size(); ++i) lanes[i]->setAlpha(type >= 9 ? 1.0f : 0.35f);
  if (type != effectType || number != effectShown) { effectType = type; effectShown = number; repaint(); }
}
void MultiPage::paint(juce::Graphics& g) {
  g.setColour(panelBack); g.fillRoundedRectangle(getLocalBounds().toFloat(), 4);
  panelTitle(g, "Multi", {8, 2, 100, 20});
  panelLabel(g, "Volume", 8, 24, pageLabel - 10); panelLabel(g, "Effect", pageCell(2, 0).getX() - 48, 24, 46);
  for (int s = 0; s < 8; ++s) panelTitle(g, "Section " + juce::String(s + 1), pageCell(s, multiTop + 2), juce::Justification::centred);
  for (size_t i = 0; i < sectionFields().size(); ++i) panelLabel(g, sectionFields()[i].label, 8, sectionY((int) i), pageLabel - 10);
  panelTitle(g, "Effect " + juce::String(effectShown + 1), {8, effectY(0), 100, 20});
  for (int i = 0; i < 4; ++i) {
    const auto r = pageCell(i * 2, effectY(1), 2);
    g.setFont(juce::FontOptions(13.0f)); g.setColour(dim); g.drawText(i == 0 ? "Type" : effectLabel(effectType, i - 1), r, juce::Justification::centred);
  }
  for (int s = 0; s < 8; ++s) panelTitle(g, "Submix " + juce::String::charToString((juce::juce_wchar) ('A' + s)), pageCell(s, effectY(3) + 6), juce::Justification::centred);
  for (size_t i = 0; i < laneFields().size(); ++i) panelLabel(g, laneFields()[i].label, 8, effectY(4 + (int) i) + 6, pageLabel - 10);
}

DrumPage::DrumPage(Processor& p) : proc(p) {
  auto add = [this](auto& list, Bar* b, const juce::String& title) { list.emplace_back(b); b->setTitle(title); b->setTooltip(title); addAndMakeVisible(b); };
  for (auto& f : drumFields()) add(common, new Bar(f, [this, &f] { return proc.drumValue(f, 0); }, [this, &f](int v) { proc.setDrumValue(f, 0, v); }), "Drum " + f.label);
  for (auto& f : drumKeyFields())
    add(keyBars, new Bar(f, [this, &f] { return proc.drumValue(f, drumKeyStart(selected)); }, [this, &f](int v) { proc.setDrumValue(f, drumKeyStart(selected), v); }),
        f.group == "key" ? "Key " + f.label : "Source " + f.group + " " + f.label);
}
void DrumPage::resized() {
  for (size_t i = 0; i < common.size(); ++i) common[i]->setBounds(120, 24 + (int) i * rowH, sectionW - 3, rowH - 2);
  const int y = 24 + 3 * rowH + 38;
  int rows[3]{};
  for (auto& b : keyBars) {
    const int c = b->field.group == "key" ? 0 : b->field.group.getIntValue();
    b->setBounds(120 + (c == 2 ? sectionW : 0), c == 0 ? y : y + rowH + 28 + rowH * rows[c]++, sectionW - 3, rowH - 2);
  }
}
void DrumPage::refresh() { for (auto* list : {&common, &keyBars}) for (auto& b : *list) b->refresh(); }
void DrumPage::setKey(int k) { selected = juce::jlimit(0, k4::Engine::kDrums - 1, k); refresh(); repaint(); }
void DrumPage::paint(juce::Graphics& g) {
  g.setColour(panelBack); g.fillRoundedRectangle(getLocalBounds().toFloat(), 4);
  panelTitle(g, "Drums", {8, 2, 100, 20});
  for (size_t i = 0; i < drumFields().size(); ++i) panelLabel(g, drumFields()[i].label, 8, 24 + (int) i * rowH, 110);
  const int y = 24 + 3 * rowH + 38;
  panelTitle(g, "Key " + noteName(k4::Engine::kFirstDrum + selected), {8, y - 24, 100, 20});
  panelLabel(g, "Submix", 8, y, 110);
  for (int s = 0; s < 2; ++s) panelTitle(g, "Source " + juce::String(s + 1), {120 + s * sectionW, y + rowH + 6, sectionW - 3, 20}, juce::Justification::centred);
  int row = 0;
  for (auto& f : drumKeyFields()) if (f.group == "1") panelLabel(g, f.label, 8, y + rowH + 28 + rowH * row++, 110);
  g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
  g.drawFittedText("Drums play from MIDI on the channel above, next to the single or multi that is selected, and use its effect. "
                   "While this page is open, the keys below play the drums. Changes are kept with your project at once.",
                   {400, 24, 420, 80}, juce::Justification::topLeft, 5);
}

Panel::Panel(Processor& p) : proc(p), multiPage(p), drumPage(p), outputAttachment(p.state, "output", output), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard) {
  setLookAndFeel(&look);
  addAndMakeVisible(list); list.setRowHeight(20);
  for (auto& f : fields()) { cells.push_back(std::make_unique<Cell>(p, f)); addAndMakeVisible(*cells.back()); }
  for (auto* b : {&romButton, &loadButton, &saveButton, &storeButton, &revertButton}) addAndMakeVisible(b);
  storeButton.setTooltip("Keep the changes to this patch and its effect. Other patches that use the same effect change too."); revertButton.setTooltip("Go back to the stored patch");
  addChildComponent(multiPage); addChildComponent(drumPage);
  for (auto* b : {&singleTab, &multiTab, &drumTab}) { addAndMakeVisible(b); b->setColour(juce::TextButton::buttonOnColourId, bar); }
  singleTab.setConnectedEdges(juce::Button::ConnectedOnRight); multiTab.setConnectedEdges(juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight); drumTab.setConnectedEdges(juce::Button::ConnectedOnLeft);
  singleTab.onClick = [this] { if (proc.multiMode()) proc.loadProgram(proc.program()); showPage(singles); };
  multiTab.onClick = [this] { if (!proc.multiMode()) proc.loadMulti(proc.multiProgram()); showPage(multis); };
  drumTab.onClick = [this] { showPage(drums); };
  addAndMakeVisible(slot); slot.setFont(juce::FontOptions(20.0f)); slot.setColour(juce::Label::textColourId, accent);
  addAndMakeVisible(nameLabel); nameLabel.setFont(juce::FontOptions(20.0f)); nameLabel.setEditable(true); nameLabel.setTooltip("Click to rename");
  nameLabel.onTextChange = [this] { proc.setName(nameLabel.getText()); };
  addAndMakeVisible(status); status.setFont(juce::FontOptions(13.0f)); status.setMinimumHorizontalScale(0.7f);
  addAndMakeVisible(output); output.setSliderStyle(juce::Slider::LinearBar); output.setTextValueSuffix(" dB"); output.setTitle("Output level"); output.setTooltip("Output level");
  addAndMakeVisible(keys); keys.setAvailableRange(24, 108); keys.setKeyWidth(24.4f);

  romButton.onClick = [this] {
    choose("Choose the folder that holds your K4 ROM files", {}, juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
           [this](const juce::File& f) { proc.setRomFolder(f); say(proc.romMessage()); });
  };
  loadButton.onClick = [this] {
    choose("Load K4 patches", "*.syx;*.mid;*.midi", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::File& f) {
      const auto n = proc.loadPatches(f);
      juce::StringArray parts;
      auto count = [&parts](int k, const char* what) { if (k) parts.add(juce::String(k) + " " + what + (k == 1 ? "" : "s")); };
      count(n.singles, "single"); count(n.multis, "multi"); count(n.effects, "effect"); if (n.drums) parts.add("drums");
      say(parts.isEmpty() ? "No K4 patches found in that file" : "Loaded " + parts.joinIntoString(", "));
    });
  };
  saveButton.onClick = [this] {
    choose("Save all patches and effects as SysEx", "*.syx", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
           [this](const juce::File& f) { const auto file = f.withFileExtension("syx"); say(proc.savePatches(file) ? "Saved " + file.getFileName() : "Could not write that file"); });
  };
  storeButton.onClick = [this] { proc.storeProgram(); say(proc.multiMode() ? "Stored in multi " + slotName(proc.multiProgram()) : "Stored in " + slotName(proc.program())); };
  revertButton.onClick = [this] { if (proc.multiMode()) proc.loadMulti(proc.multiProgram()); else proc.loadProgram(proc.program()); };
  setSize(width, height);
  showPage(proc.multiMode() ? multis : singles);
  startTimerHz(15);
}
Panel::~Panel() { proc.keysPlayDrums = false; setLookAndFeel(nullptr); }

void Panel::choose(const juce::String& title, const juce::String& pattern, int flags, std::function<void(const juce::File&)> done) {
  chooser = std::make_unique<juce::FileChooser>(title, juce::File{}, pattern);
  chooser->launchAsync(flags, [done](const juce::FileChooser& c) { if (c.getResult() != juce::File{}) done(c.getResult()); });
}
void Panel::say(const juce::String& s) { status.setText(s, juce::dontSendNotification); sayTicks = 75; }

void Panel::paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) {
  if (selected) { g.setColour(bar); g.fillRect(0, 0, w, h); }
  g.setFont(juce::FontOptions(14.0f));
  juce::String name;
  if (page == drums) {
    const auto wave = [&](size_t source) { return drumKeyFields()[1 + 4 * source].text(proc.drumValue(drumKeyFields()[1 + 4 * source], drumKeyStart(row))); };
    name = "Wave " + wave(0) + " + " + wave(1);
  } else name = page == multis ? proc.slotMultiName(row) : proc.slotPatchName(row);
  g.setColour(selected ? text : dim); g.drawText(page == drums ? noteName(k4::Engine::kFirstDrum + row) : slotName(row), 8, 0, 40, h, juce::Justification::centredLeft);
  g.setColour(text); g.drawText(name, 52, 0, w - 54, h, juce::Justification::centredLeft);
}
void Panel::selectedRowsChanged(int row) {
  if (row < 0) return;
  if (page == drums) drumPage.setKey(row);
  else if (page == multis) { if (!proc.multiMode() || row != proc.multiProgram()) proc.loadMulti(row); }
  else if (proc.multiMode() || row != proc.program()) proc.loadProgram(row);
}
void Panel::showPage(Page p) {
  page = p;
  proc.keysPlayDrums = p == drums;
  singleTab.setToggleState(p == singles, juce::dontSendNotification); multiTab.setToggleState(p == multis, juce::dontSendNotification); drumTab.setToggleState(p == drums, juce::dontSendNotification);
  for (auto& c : cells) c->setVisible(p == singles);
  multiPage.setVisible(p == multis); drumPage.setVisible(p == drums);
  seen = -1;
  refresh(); repaint();
}

void Panel::timerCallback() {
  if (sayTicks > 0) --sayTicks;
  refresh();
}
void Panel::refresh() {
  if (seen != proc.revision.load()) {
    seen = proc.revision.load();
    if (page != drums && proc.multiMode() != (page == multis)) { showPage(proc.multiMode() ? multis : singles); return; }   // MIDI or a project changed the mode
    const int row = page == drums ? drumPage.key() : proc.multiMode() ? proc.multiProgram() : proc.program();
    list.updateContent(); list.repaint();
    if (list.getSelectedRow() != row) list.selectRow(row, false, true);
    slot.setText(slotName(proc.multiMode() ? proc.multiProgram() : proc.program()), juce::dontSendNotification);
    if (!nameLabel.isBeingEdited()) nameLabel.setText(proc.name(), juce::dontSendNotification);
  }
  if (page == multis) multiPage.refresh();
  if (page == drums) drumPage.refresh();
  if (sayTicks == 0) status.setText(proc.romMessage(), juce::dontSendNotification);
  status.setColour(juce::Label::textColourId, proc.romsLoaded() ? dim : juce::Colour(0xffffb454));
  // Grey out what the current source mode does not use.
  int mode = 0, type = 0, number = 0;
  for (auto& c : cells) {
    if (c->field.id == "sourceMode") mode = (int) c->getValue();
    if (c->field.id == "fxType") type = (int) c->getValue();
    if (c->field.id == "effect") number = (int) c->getValue();
  }
  if (type != effectType || number != effectShown) { effectType = type; effectShown = number; repaint(); }
  for (auto& c : cells) {
    const auto& g = c->field.group;
    const bool twoSends = effectType >= 9;
    const bool used = !(c->field.id == "fxSend2" && !twoSends) && !(mode == 0 && (g == "s3" || g == "s4")) && !(mode != 1 && g == "f2");
    c->setAlpha(used ? 1.0f : 0.35f);
  }
}
void Panel::resized() {
  auto bar1 = juce::Rectangle<int>(0, 0, width, top).reduced(gap, 13);
  slot.setBounds(bar1.removeFromLeft(62)); nameLabel.setBounds(bar1.removeFromLeft(150));
  storeButton.setBounds(bar1.removeFromLeft(66)); bar1.removeFromLeft(6); revertButton.setBounds(bar1.removeFromLeft(66)); bar1.removeFromLeft(18);
  output.setBounds(bar1.removeFromRight(96)); bar1.removeFromRight(64);
  romButton.setBounds(bar1.removeFromRight(104)); bar1.removeFromRight(6); saveButton.setBounds(bar1.removeFromRight(98)); bar1.removeFromRight(6);
  loadButton.setBounds(bar1.removeFromRight(116)); bar1.removeFromRight(12);
  status.setBounds(bar1);
  auto tabs = juce::Rectangle<int>(gap, top, listW, 26);
  singleTab.setBounds(tabs.removeFromLeft(listW / 3)); multiTab.setBounds(tabs.removeFromLeft(listW / 3)); drumTab.setBounds(tabs);
  list.setBounds(gap, top + 32, listW, height - top - 32 - keysH - 2 * gap);
  for (auto* page2 : {(juce::Component*) &multiPage, (juce::Component*) &drumPage}) page2->setBounds(commonX, top, width - gap - commonX, height - top - keysH - 2 * gap);
  keys.setBounds(gap, height - keysH - gap, width - 2 * gap, keysH);
  int rows[8]{};
  for (auto& c : cells) { const int k = groupColumn(c->field.group); c->setBounds(cellArea(k, rows[k]++)); }
}
void Panel::paint(juce::Graphics& g) {
  g.fillAll(back);
  g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
  g.drawText("Output", width - gap - 96 - 58, 13, 52, 30, juce::Justification::centredRight);
  if (page != singles) return;
  g.setColour(panelBack);
  const int h = height - top - keysH - 2 * gap;
  for (auto r : {juce::Rectangle<int>(commonX, top, commonW, h), {sourceX, top, sourceW, h}, {filterX, top, filterW, h}}) g.fillRoundedRectangle(r.toFloat(), 4);
  g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
  g.setFont(juce::FontOptions(14.0f, juce::Font::bold)); g.setColour(accent);
  g.drawText("Patch", commonX + 8, top + 2, 100, 20, juce::Justification::centredLeft);
  for (int c = 1; c <= 6; ++c) {
    const auto a = cellArea(c, 0);
    g.drawText((c <= 4 ? "Source " : "Filter ") + juce::String(c <= 4 ? c : c - 4), a.getX(), top + 2, a.getWidth(), 20, juce::Justification::centred);
  }
  g.drawText("Effect " + juce::String(effectShown + 1), filterX + 8, cellArea(7, -1).getY(), filterW - 16, 20, juce::Justification::centredLeft);
  g.setFont(juce::FontOptions(13.0f)); g.setColour(text);
  int rows[8]{};
  for (auto& f : fields()) {
    const int k = groupColumn(f.group), row = rows[k]++;
    if (k != 0 && k != 1 && k != 5 && k != 7) continue;
    const int x = k == 0 ? commonX : k == 1 ? sourceX : filterX, w = k == 0 ? commonLabel : k == 1 ? sourceLabel : filterLabel;
    const auto label = f.id == "fx1" || f.id == "fx2" || f.id == "fx3" ? effectLabel(effectType, f.id.getLastCharacter() - '1') : f.label;
    g.drawText(label, x + 8, cellArea(k, row).getY(), w - 10, rowH - 2, juce::Justification::centredLeft);
  }
}

Editor::Editor(Processor& p) : AudioProcessorEditor(p), panel(p) {
  addAndMakeVisible(panel);
  setResizable(true, true);
  getConstrainer()->setFixedAspectRatio((double) Panel::width / Panel::height);
  setResizeLimits(Panel::width * 6 / 10, Panel::height * 6 / 10, Panel::width * 2, Panel::height * 2);
  setSize(Panel::width, Panel::height);
}
void Editor::resized() { panel.setTransform(juce::AffineTransform::scale((float) getWidth() / Panel::width)); }
}  // namespace k4plug

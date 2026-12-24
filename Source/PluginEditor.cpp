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

Panel::Panel(Processor& p) : proc(p), outputAttachment(p.state, "output", output), keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard) {
  setLookAndFeel(&look);
  addAndMakeVisible(list); list.setRowHeight(20);
  for (auto& f : fields()) { cells.push_back(std::make_unique<Cell>(p, f)); addAndMakeVisible(*cells.back()); }
  for (auto* b : {&romButton, &loadButton, &saveButton, &storeButton, &revertButton}) addAndMakeVisible(b);
  storeButton.setTooltip("Keep the changes to this patch and its effect. Other patches that use the same effect change too."); revertButton.setTooltip("Go back to the stored patch");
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
      say(n.singles + n.effects ? "Loaded " + juce::String(n.singles) + (n.singles == 1 ? " patch, " : " patches, ") + juce::String(n.effects) + (n.effects == 1 ? " effect" : " effects")
                                : "No K4 patches found in that file");
    });
  };
  saveButton.onClick = [this] {
    choose("Save all patches and effects as SysEx", "*.syx", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
           [this](const juce::File& f) { const auto file = f.withFileExtension("syx"); say(proc.savePatches(file) ? "Saved " + file.getFileName() : "Could not write that file"); });
  };
  storeButton.onClick = [this] { proc.storeProgram(); say("Stored in " + slotName(proc.program())); };
  revertButton.onClick = [this] { proc.loadProgram(proc.program()); };
  setSize(width, height);
  refresh();
  startTimerHz(15);
}
Panel::~Panel() { setLookAndFeel(nullptr); }

void Panel::choose(const juce::String& title, const juce::String& pattern, int flags, std::function<void(const juce::File&)> done) {
  chooser = std::make_unique<juce::FileChooser>(title, juce::File{}, pattern);
  chooser->launchAsync(flags, [done](const juce::FileChooser& c) { if (c.getResult() != juce::File{}) done(c.getResult()); });
}
void Panel::say(const juce::String& s) { status.setText(s, juce::dontSendNotification); sayTicks = 75; }

void Panel::paintListBoxItem(int row, juce::Graphics& g, int w, int h, bool selected) {
  if (selected) { g.setColour(bar); g.fillRect(0, 0, w, h); }
  g.setFont(juce::FontOptions(14.0f));
  g.setColour(selected ? text : dim); g.drawText(slotName(row), 8, 0, 40, h, juce::Justification::centredLeft);
  g.setColour(text); g.drawText(proc.slotPatchName(row), 52, 0, w - 54, h, juce::Justification::centredLeft);
}
void Panel::selectedRowsChanged(int row) { if (row >= 0 && row != proc.program()) proc.loadProgram(row); }

void Panel::timerCallback() {
  if (sayTicks > 0) --sayTicks;
  refresh();
}
void Panel::refresh() {
  if (seen != proc.revision.load()) {
    seen = proc.revision.load();
    list.updateContent(); list.repaint();
    list.selectRow(proc.program(), false, true);
    slot.setText(slotName(proc.program()), juce::dontSendNotification);
    if (!nameLabel.isBeingEdited()) nameLabel.setText(proc.name(), juce::dontSendNotification);
  }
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
  list.setBounds(gap, top, listW, height - top - keysH - 2 * gap);
  keys.setBounds(gap, height - keysH - gap, width - 2 * gap, keysH);
  int rows[8]{};
  for (auto& c : cells) { const int k = groupColumn(c->field.group); c->setBounds(cellArea(k, rows[k]++)); }
}
void Panel::paint(juce::Graphics& g) {
  g.fillAll(back);
  g.setColour(panelBack);
  const int h = height - top - keysH - 2 * gap;
  for (auto r : {juce::Rectangle<int>(commonX, top, commonW, h), {sourceX, top, sourceW, h}, {filterX, top, filterW, h}}) g.fillRoundedRectangle(r.toFloat(), 4);
  g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
  g.drawText("Output", width - gap - 96 - 58, 13, 52, 30, juce::Justification::centredRight);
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

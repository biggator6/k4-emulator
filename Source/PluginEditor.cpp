#include "PluginEditor.h"

namespace k4plug {
using namespace colours;
namespace {
constexpr int top = 58, gap = 10, listW = 206, keysH = 64, pageX = listW + 2 * gap;
}

// ---- MIDI learn overlay ----
Control* LearnOverlay::at(juce::Point<int> p) {
  Control* found = nullptr;
  forEach([&](Control& c) { if (getLocalArea(&c.component(), c.component().getLocalBounds()).contains(p)) found = &c; });
  return found;
}
void LearnOverlay::paint(juce::Graphics& g) {
  g.setColour(back.withAlpha(0.35f)); g.fillRect(getLocalBounds().withTrimmedTop(top));
  forEach([&](Control& c) {
    const auto r = getLocalArea(&c.component(), c.component().getLocalBounds()).toFloat().reduced(1);
    const bool wait = c.binding.id == proc.learning();
    const int cc = proc.linkedCc(c.binding.id);
    g.setColour(colours::learn.withAlpha(wait ? 0.45f : cc >= 0 ? 0.22f : 0.08f)); g.fillRoundedRectangle(r, 5);
    g.setColour(colours::learn.withAlpha(wait ? 1.0f : cc >= 0 ? 0.9f : 0.4f)); g.drawRoundedRectangle(r, 5, wait ? 2.0f : 1.0f);
    if (cc < 0 && !wait) return;
    const auto badge = juce::Rectangle<float>(juce::jmin(46.0f, r.getWidth()), 15).withCentre(r.getCentre());
    g.setColour(colours::learn); g.fillRoundedRectangle(badge, 4);
    g.setColour(back); g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
    g.drawText(wait ? "move..." : "CC " + juce::String(cc), badge, juce::Justification::centred);
  });
}
void LearnOverlay::mouseDown(const juce::MouseEvent& e) {
  if (auto* c = at(e.getPosition())) {
    if (e.mods.isPopupMenu()) proc.forget(c->binding.id);
    else proc.learn(proc.learning() == c->binding.id ? juce::String() : c->binding.id);
  }
  repaint();
}

// ---- panel ----
Panel::Panel(Processor& p) : proc(p), waves(p), singlesPage(p, waves), multiPage(p, waves), drumPage(p, waves), output(bindOutput(p), accent, true),
                             keys(p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard),
                             overlay(p, [this](std::function<void(Control&)> f) { eachControl(f, true); }) {
  setLookAndFeel(&look);
  addAndMakeVisible(list); list.setRowHeight(23);
  addAndMakeVisible(search); search.setTextToShowWhenEmpty("Search", dim); search.setTitle("Search patches"); search.setFont(juce::FontOptions(14.0f)); search.setIndents(8, 5);
  search.onTextChange = [this] { filterRows(); };
  search.onEscapeKey = [this] { search.clear(); filterRows(); };
  addChildComponent(singlesPage); addChildComponent(multiPage); addChildComponent(drumPage);
  drumPage.onSelect = [this](int k) { drumPage.setKey(k); ++proc.revision; };
  for (auto* b : {&singleTab, &multiTab, &drumTab, &previous, &next, &storeButton, &revertButton, &learnButton, &menuButton}) addAndMakeVisible(b);
  singleTab.setConnectedEdges(juce::Button::ConnectedOnRight); multiTab.setConnectedEdges(juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight); drumTab.setConnectedEdges(juce::Button::ConnectedOnLeft);
  singleTab.onClick = [this] { if (proc.multiMode()) proc.loadProgram(proc.program()); showPage(singles); };
  multiTab.onClick = [this] { if (!proc.multiMode()) proc.loadMulti(proc.multiProgram()); showPage(multis); };
  drumTab.onClick = [this] { showPage(drums); };
  previous.setTitle("Previous patch"); previous.setTooltip("Previous"); next.setTitle("Next patch"); next.setTooltip("Next");
  previous.onClick = [this] { step(-1); }; next.onClick = [this] { step(1); };
  storeButton.setTooltip("Keep the changes to this patch and its effect. Other patches that use the same effect change too.");
  revertButton.setTooltip("Go back to the stored patch");
  storeButton.onClick = [this] { proc.storeProgram(); say(proc.multiMode() ? "Stored in multi " + slotName(proc.multiProgram()) : "Stored in " + slotName(proc.program())); };
  revertButton.onClick = [this] { if (proc.multiMode()) proc.loadMulti(proc.multiProgram()); else proc.loadProgram(proc.program()); };
  learnButton.setClickingTogglesState(true); learnButton.setColour(juce::TextButton::buttonOnColourId, colours::learn);
  learnButton.setTooltip("Link controls to the knobs and sliders of your MIDI controller");
  learnButton.onClick = [this] { setLearning(learnButton.getToggleState()); };
  menuButton.onClick = [this] { showMenu(); };
  addAndMakeVisible(slot); slot.setFont(juce::FontOptions(21.0f, juce::Font::bold)); slot.setColour(juce::Label::textColourId, accent);
  addAndMakeVisible(nameLabel); nameLabel.setFont(juce::FontOptions(21.0f)); nameLabel.setEditable(true); nameLabel.setTooltip("Click to rename");
  nameLabel.onTextChange = [this] { proc.setName(nameLabel.getText()); };
  addAndMakeVisible(status); status.setFont(juce::FontOptions(13.5f)); status.setMinimumHorizontalScale(0.7f);
  addAndMakeVisible(output);
  addAndMakeVisible(keys); keys.setKeyWidth(25.2f); keys.setAvailableRange(24, 108); keys.setScrollButtonsVisible(false); keys.setOctaveForMiddleC(4);
  keys.setColour(juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour(0xffd9dee5)); keys.setColour(juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour(0xff20252c));
  keys.setColour(juce::MidiKeyboardComponent::keyDownOverlayColourId, accent); keys.setColour(juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha(0.35f));
  keys.setColour(juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack); keys.setColour(juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour(0xff8b94a0));
  addChildComponent(romButton); romButton.setColour(juce::TextButton::buttonColourId, warn); romButton.setColour(juce::TextButton::textColourOffId, back);
  romButton.onClick = [this] { chooseRoms(); };
  addChildComponent(overlay);
  eachControl([this](Control& c) { c.onMenu = [this](Control& x) { controlMenu(x); }; }, false);
  sendLookAndFeelChange();                     // the controls were made before they had this look
  setSize(width, height);
  updateTips();
  showPage(proc.multiMode() ? multis : singles);
  startTimerHz(20);
}
Panel::~Panel() { proc.learn({}); proc.keysPlayDrums = false; setLookAndFeel(nullptr); }

void Panel::eachControl(const std::function<void(Control&)>& f, bool visibleOnly) {
  for (auto* p : std::initializer_list<Page*>{&singlesPage, &multiPage, &drumPage}) {
    if (visibleOnly && !p->isVisible()) continue;
    for (auto& c : p->controls()) if (!visibleOnly || c->component().isVisible()) f(*c);
  }
  f(output);
}
void Panel::updateTips() {
  eachControl([this](Control& c) { const int cc = proc.linkedCc(c.binding.id); c.setTip(c.binding.title + (cc >= 0 ? " (CC " + juce::String(cc) + ")" : "")); }, false);
  linksSeen = proc.ccLinks().size();
}
void Panel::setLearning(bool on) {
  if (!on) proc.learn({});
  learnButton.setToggleState(on, juce::dontSendNotification);
  overlay.setVisible(on); overlay.toFront(false);
  sayTicks = 0;
  updateTips(); refresh();
}

// ---- files and menus ----
void Panel::choose(const juce::String& title, const juce::String& pattern, int flags, std::function<void(const juce::File&)> done) {
  chooser = std::make_unique<juce::FileChooser>(title, juce::File{}, pattern);
  chooser->launchAsync(flags, [done](const juce::FileChooser& c) { if (c.getResult() != juce::File{}) done(c.getResult()); });
}
void Panel::chooseRoms() {
  choose("Choose the folder that holds your K4 ROM files", {}, juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
         [this](const juce::File& f) { proc.setRomFolder(f); say(proc.romMessage()); });
}
void Panel::loadPatches() {
  choose("Load K4 patches", "*.syx;*.mid;*.midi", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::File& f) {
    const auto n = proc.loadPatches(f);
    juce::StringArray parts;
    auto count = [&parts](int k, const char* what) { if (k) parts.add(juce::String(k) + " " + what + (k == 1 ? "" : "s")); };
    count(n.singles, "single"); count(n.multis, "multi"); count(n.effects, "effect"); if (n.drums) parts.add("drums");
    say(parts.isEmpty() ? "No K4 patches found in that file" : "Loaded " + parts.joinIntoString(", "));
  });
}
void Panel::savePatches() {
  choose("Save all patches and effects as SysEx", "*.syx", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
         [this](const juce::File& f) { const auto file = f.withFileExtension("syx"); say(proc.savePatches(file) ? "Saved " + file.getFileName() : "Could not write that file"); });
}
void Panel::say(const juce::String& s) { status.setText(s, juce::dontSendNotification); status.setColour(juce::Label::textColourId, dim); sayTicks = 100; }
void Panel::showMenu() {
  const auto safe = juce::Component::SafePointer<Panel>(this);
  juce::PopupMenu m, ccs, size;
  m.addItem("Load patches...", [safe] { if (safe) safe->loadPatches(); });
  m.addItem("Load factory sounds", proc.romsLoaded(), false, [safe] {
    if (!safe) return;
    const auto file = safe->proc.loadFactorySounds();
    safe->say(file.isEmpty() ? "No factory bank (.syx or .mid) in the ROM folder" : "Loaded " + file);
  });
  m.addItem("Save bank...", [safe] { if (safe) safe->savePatches(); });
  m.addItem("ROM folder...", [safe] { if (safe) safe->chooseRoms(); });
  m.addSeparator();
  auto links = proc.ccLinks();
  std::stable_sort(links.begin(), links.end(), [](const CcLink& a, const CcLink& b) { return a.cc < b.cc; });
  ccs.addSectionHeader(links.empty() ? "Nothing linked yet. Turn on MIDI learn to start." : "Click a link to remove it");
  for (auto& l : links) ccs.addItem("CC " + juce::String(l.cc) + "   " + targetTitle(l.target), [safe, id = l.target.id()] { if (safe) safe->proc.forget(id); });
  ccs.addSeparator();
  ccs.addItem("Use these links in new projects", [safe] { if (safe) { safe->proc.keepLinksForNewProjects(); safe->say("New projects will start with these MIDI links"); } });
  ccs.addItem("Remove all links", !links.empty(), false, [safe] { if (safe) safe->proc.forgetAll(); });
  m.addSubMenu("MIDI controllers", ccs);
  for (int percent : {70, 85, 100, 125, 150}) size.addItem(juce::String(percent) + "%", [safe, percent] {
    if (safe) if (auto* e = safe->findParentComponentOfClass<juce::AudioProcessorEditor>()) e->setSize(width * percent / 100, height * percent / 100);
  });
  m.addSubMenu("Window size", size);
  m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(menuButton));
}
void Panel::controlMenu(Control& c) {
  const auto safe = juce::Component::SafePointer<Panel>(this);
  const auto b = c.binding;
  const int cc = proc.linkedCc(b.id);
  juce::PopupMenu m;
  m.addSectionHeader(b.title + ": " + b.show(b.get()));
  m.addItem("Reset to " + b.show(b.normal), [safe, b] { if (safe) b.change(b.normal); });
  if (auto* k = dynamic_cast<Knob*>(&c)) m.addItem("Type a value", [k = juce::Component::SafePointer<Knob>(k)] { if (k) k->showTextBox(); });
  m.addSeparator();
  m.addItem(cc >= 0 ? "Learn another MIDI controller" : "Learn MIDI controller", [safe, b] { if (safe) { safe->setLearning(true); safe->proc.learn(b.id); } });
  if (cc >= 0) m.addItem("Remove link to CC " + juce::String(cc), [safe, b] { if (safe) safe->proc.forget(b.id); });
  m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(c.component()).withParentComponent(nullptr));
}

// ---- browser ----
juce::String Panel::rowName(int row) const {
  if (page != drums) return page == multis ? proc.slotMultiName(row) : proc.slotPatchName(row);
  const auto wave = [&](int source) { return waveText(proc.drumWave(row, source)); };
  return "Waves " + wave(0) + " + " + wave(1);
}
int Panel::currentRow() const { return page == drums ? drumPage.key() : proc.multiMode() ? proc.multiProgram() : proc.program(); }
void Panel::filterRows() {
  rows.clear();
  const auto s = search.getText().trim();
  for (int i = 0; i < (page == drums ? k4::Engine::kDrums : 64); ++i) {
    const auto place = page == drums ? noteName(k4::Engine::kFirstDrum + i) : slotName(i);
    if (s.isEmpty() || rowName(i).containsIgnoreCase(s) || place.startsWithIgnoreCase(s)) rows.push_back(i);
  }
  list.updateContent(); list.repaint();
  const auto it = std::find(rows.begin(), rows.end(), currentRow());
  if (it == rows.end()) list.deselectAllRows(); else if (const int r = (int) (it - rows.begin()); list.getSelectedRow() != r) list.selectRow(r, false, true);
}
void Panel::paintListBoxItem(int r, juce::Graphics& g, int w, int h, bool selected) {
  if (r < 0 || r >= (int) rows.size()) return;
  const int row = rows[(size_t) r];
  if (selected) { g.setColour(accent.withAlpha(0.22f)); g.fillRoundedRectangle(2, 1, (float) w - 4, (float) h - 2, 5); }
  g.setFont(juce::FontOptions(14.0f));
  g.setColour(selected ? accent : dim); g.drawText(page == drums ? noteName(k4::Engine::kFirstDrum + row) : slotName(row), 10, 0, 40, h, juce::Justification::centredLeft);
  g.setColour(text); g.drawText(rowName(row), 54, 0, w - 58, h, juce::Justification::centredLeft);
}
void Panel::selectedRowsChanged(int r) {
  if (r < 0 || r >= (int) rows.size()) return;
  const int row = rows[(size_t) r];
  if (page == drums) drumPage.setKey(row);
  else if (page == multis) { if (!proc.multiMode() || row != proc.multiProgram()) proc.loadMulti(row); }
  else if (proc.multiMode() || row != proc.program()) proc.loadProgram(row);
}
void Panel::step(int by) {
  if (proc.multiMode()) proc.loadMulti((proc.multiProgram() + by + 64) % 64); else proc.loadProgram((proc.program() + by + 64) % 64);
}
void Panel::showPage(PageKind p) {
  if (p != page) search.clear();
  page = p;
  proc.keysPlayDrums = p == drums;
  singleTab.setToggleState(p == singles, juce::dontSendNotification); multiTab.setToggleState(p == multis, juce::dontSendNotification); drumTab.setToggleState(p == drums, juce::dontSendNotification);
  singlesPage.setVisible(p == singles); multiPage.setVisible(p == multis); drumPage.setVisible(p == drums);
  proc.learn({});                              // a control on the old page can no longer be seen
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
    filterRows();
    slot.setText(slotName(proc.multiMode() ? proc.multiProgram() : proc.program()), juce::dontSendNotification);
    if (!nameLabel.isBeingEdited()) nameLabel.setText(proc.name(), juce::dontSendNotification);
  }
  if (page == singles) singlesPage.refresh();
  if (page == multis) multiPage.refresh();
  if (page == drums) drumPage.refresh();
  output.refresh();
  const bool changed = proc.edited();
  storeButton.setEnabled(changed); revertButton.setEnabled(changed);
  storeButton.setAlpha(changed ? 1.0f : 0.45f); revertButton.setAlpha(changed ? 1.0f : 0.45f);
  if (romButton.isVisible() == proc.romsLoaded()) { romButton.setVisible(!proc.romsLoaded()); }

  const bool learning = overlay.isVisible();
  if (waiting != proc.learning()) {            // a control was picked, or has just been linked
    if (waiting.isNotEmpty()) if (const int cc = proc.linkedCc(waiting); cc >= 0) if (const auto t = Target::parse(waiting)) say("CC " + juce::String(cc) + " now moves " + targetTitle(*t));
    waiting = proc.learning(); updateTips();
  }
  if (linksSeen != proc.ccLinks().size()) updateTips();
  if (learning) overlay.repaint();
  juce::String s;
  if (learning) {
    const auto t = Target::parse(waiting);
    s = t ? "Move a knob or slider on your controller for " + targetTitle(*t) : juce::String("Click a control, then move your MIDI controller. Right-click removes a link.");
  } else if (!proc.romsLoaded()) s = proc.romMessage();
  else if (page != multis && proc.missesXd5(page == drums ? drumPage.key() : -1)) s = "This sound uses XD-5 waves. Put the XD-5 wave ROM KP021 in the ROM folder to hear them.";
  if (sayTicks == 0 || waiting.isNotEmpty()) {
    status.setText(s, juce::dontSendNotification);
    status.setColour(juce::Label::textColourId, learning ? colours::learn : warn);
  }
}
void Panel::resized() {
  auto h = juce::Rectangle<int>(0, 0, width, top).reduced(gap, 13);
  previous.setBounds(h.removeFromLeft(28)); h.removeFromLeft(4); next.setBounds(h.removeFromLeft(28)); h.removeFromLeft(8);
  slot.setBounds(h.removeFromLeft(64)); nameLabel.setBounds(h.removeFromLeft(168)); h.removeFromLeft(6);
  storeButton.setBounds(h.removeFromLeft(66)); h.removeFromLeft(6); revertButton.setBounds(h.removeFromLeft(66)); h.removeFromLeft(14);
  output.setBounds(h.removeFromRight(190)); h.removeFromRight(62);
  menuButton.setBounds(h.removeFromRight(70)); h.removeFromRight(6); learnButton.setBounds(h.removeFromRight(96)); h.removeFromRight(12);
  status.setBounds(h);
  auto l = juce::Rectangle<int>(gap, top, listW, Page::height).reduced(8, 8);
  auto tabs = l.removeFromTop(26);
  singleTab.setBounds(tabs.removeFromLeft(63)); multiTab.setBounds(tabs.removeFromLeft(63)); drumTab.setBounds(tabs);
  l.removeFromTop(8); search.setBounds(l.removeFromTop(27)); l.removeFromTop(6);
  list.setBounds(l);
  for (auto* p : std::initializer_list<Page*>{&singlesPage, &multiPage, &drumPage}) p->setBounds(pageX, top, Page::width, Page::height);
  keys.setBounds(gap, height - keysH - gap - 1, width - 2 * gap, keysH);
  romButton.setBounds(juce::Rectangle<int>(230, 34).withCentre({pageX + Page::width / 2, top + Page::height / 2}));
  overlay.setBounds(getLocalBounds());
}
void Panel::paint(juce::Graphics& g) {
  g.fillAll(back);
  drawCard(g, {gap, top, listW, Page::height}, {}, {});
  g.setFont(juce::FontOptions(13.0f)); g.setColour(dim);
  g.drawText("Output", output.getX() - 58, 13, 52, 32, juce::Justification::centredRight);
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

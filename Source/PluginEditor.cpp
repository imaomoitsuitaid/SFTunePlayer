#include "PluginEditor.h"
#include <cmath>

namespace Colours
{
    const juce::Colour bg       { 0xff17191d };
    const juce::Colour panel    { 0xff23272e };
    const juce::Colour panelHi  { 0xff2c313a };
    const juce::Colour accent   { 0xff5fb3a1 };
    const juce::Colour accent2  { 0xffd9a25f };
    const juce::Colour text     { 0xffe4e6ea };
    const juce::Colour dim      { 0xff8d939e };
    const juce::Colour error    { 0xffe07a6a };
}

static void drawPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    if (r.isEmpty()) return;
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (r.toFloat(), 7.0f);
    g.setColour (Colours::dim);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText (title, r.reduced (12, 6).removeFromTop (16), juce::Justification::left);
}

// width of the clickable icons at the right end of a list row
static constexpr int starZone = 30, fileIconZone = 66;

static void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool filled)
{
    juce::Path star;
    star.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f, 0.0f);
    if (filled) { g.setColour (Colours::accent2); g.fillPath (star); }
    else        { g.setColour (Colours::dim.withAlpha (0.55f)); g.strokePath (star, juce::PathStrokeType (1.2f)); }
}

// ============================================================================
void SFTunePlayerEditor::LibraryModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! ed.isValidRow (row)) return;
    const auto& files = ed.proc.getLibraryFiles();
    const auto item = ed.filtered[(size_t) row];
    const auto f = files.getReference (item.file);
    const auto label = item.preset >= 0 ? ed.proc.getLibraryPresets()[(size_t) item.preset].label : juce::String();

    const bool current = ed.isCurrentSound (item);
    const bool loading = current && ed.proc.isLoading();
    const bool loaded  = current && ! loading;

    if (selected)        g.fillAll (Colours::accent.withAlpha (0.28f));
    else if (row % 2)    g.fillAll (juce::Colours::white.withAlpha (0.025f));
    if (loaded || loading)
    {
        g.setColour (loading ? Colours::accent2 : Colours::accent);
        g.fillRect (0, 2, 3, h - 4);
    }

    // badge
    const bool isSfz = f.hasFileExtension ("sfz");
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (8, 0);
    drawStar (g, r.removeFromRight (18).withSizeKeepingCentre (16, 16).toFloat(), item.preset >= 0 ? ed.proc.settings->isFavouritePreset (f, label)
                                                                                                    : ed.proc.settings->isFavourite (f));
    r.removeFromRight (6);
    const bool excluded = item.preset < 0 && ed.proc.settings->isExcludedFromRandom (f);
    if (item.preset < 0)
    {
        // Random on / off for this file
        auto pill = r.removeFromRight (30).withSizeKeepingCentre (30, 16);
        g.setColour (excluded ? Colours::dim.withAlpha (0.35f) : Colours::accent.withAlpha (0.6f));
        g.drawRoundedRectangle (pill.toFloat().reduced (0.5f), 3.0f, 1.0f);
        g.setColour (excluded ? Colours::dim.withAlpha (0.6f) : Colours::accent);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText ("RND", pill, juce::Justification::centred);
        if (excluded) { g.setColour (Colours::error); g.drawLine ((float) pill.getX() + 3, (float) pill.getBottom() - 3, (float) pill.getRight() - 3, (float) pill.getY() + 3, 1.5f); }
        r.removeFromRight (6);
    }
    if (item.preset >= 0)
    {
        // a preset inside an SF2: bank:program badge, preset name, file name underneath
        auto num = r.removeFromLeft (50).withSizeKeepingCentre (50, 16);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRoundedRectangle (num.toFloat(), 3.0f);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
        g.drawText (label.upToFirstOccurrenceOf ("  ", false, false), num, juce::Justification::centred);
        r.removeFromLeft (8);
        g.setColour (Colours::text);
        g.setFont (juce::FontOptions (14.0f, loaded ? juce::Font::bold : juce::Font::plain));
        g.drawText (label.fromFirstOccurrenceOf ("  ", false, false), r.withTrimmedBottom (h / 2 - 2), juce::Justification::bottomLeft, true);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (f.getRelativePathFrom (ed.proc.getBrowseFolder()), r.withTrimmedTop (h / 2 + 1), juce::Justification::topLeft, true);
        return;
    }
    auto badge = r.removeFromLeft (30).withSizeKeepingCentre (30, 16);
    g.setColour ((isSfz ? Colours::accent2 : Colours::accent).withAlpha (0.22f));
    g.fillRoundedRectangle (badge.toFloat(), 3.0f);
    g.setColour (isSfz ? Colours::accent2 : Colours::accent);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
    g.drawText (isSfz ? "SFZ" : "SF2", badge, juce::Justification::centred);
    r.removeFromLeft (8);

    // name + sub-folder
    const auto rel = f.getParentDirectory().getRelativePathFrom (ed.proc.getBrowseFolder());
    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (14.0f, loaded ? juce::Font::bold : juce::Font::plain));
    if (rel.isNotEmpty() && rel != ".")
    {
        g.drawText (f.getFileNameWithoutExtension(), r.withTrimmedBottom (h / 2 - 2), juce::Justification::bottomLeft, true);
        g.setColour (Colours::dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (rel, r.withTrimmedTop (h / 2 + 1), juce::Justification::topLeft, true);
    }
    else
        g.drawText (f.getFileNameWithoutExtension(), r, juce::Justification::centredLeft, true);
}

void SFTunePlayerEditor::LibraryModel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! ed.isValidRow (row)) return;
    const auto item = ed.filtered[(size_t) row];
    const auto f = ed.proc.getLibraryFiles()[item.file];
    const int fromRight = ed.libraryList.getVisibleRowWidth() - e.x;
    if (item.preset < 0 && fromRight >= starZone && fromRight < fileIconZone)
    {
        ed.proc.changeSettings ([&] { ed.proc.settings->toggleExcludedFromRandom (f); });
        ed.libraryList.repaintRow (row);
    }
    else if (fromRight < starZone)
    {
        ed.proc.changeSettings ([&]
        {
            if (item.preset >= 0) ed.proc.settings->toggleFavouritePreset (f, ed.proc.getLibraryPresets()[(size_t) item.preset].label);
            else                  ed.proc.settings->toggleFavourite (f);
        });
        ed.libraryList.repaintRow (row);
    }
    else ed.previewIfClickedAgain();
}

juce::String SFTunePlayerEditor::LibraryModel::getTooltipForRow (int row)
{
    if (! ed.isValidRow (row)) return {};
    return ed.proc.getLibraryFiles()[ed.filtered[(size_t) row].file].getFullPathName();
}

void SFTunePlayerEditor::PresetModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) ed.filteredPresets.size())) return;
    if (selected)     g.fillAll (Colours::accent.withAlpha (0.28f));
    else if (row % 2) g.fillAll (juce::Colours::white.withAlpha (0.025f));
    const auto full = ed.presetNames[ed.filteredPresets[(size_t) row]];
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (8, 0);
    drawStar (g, r.removeFromRight (18).withSizeKeepingCentre (16, 16).toFloat(),
              ed.proc.settings->isFavouritePreset (ed.proc.getSoundFile(), full));
    r.removeFromRight (6);
    g.setFont (juce::FontOptions (11.0f));
    g.setColour (Colours::dim);
    g.drawText (full.upToFirstOccurrenceOf ("  ", false, false), r.removeFromLeft (58), juce::Justification::centredLeft);
    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (13.5f));
    g.drawText (full.fromFirstOccurrenceOf ("  ", false, false), r, juce::Justification::centredLeft, true);
}

void SFTunePlayerEditor::PresetModel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) ed.filteredPresets.size())) return;
    if (ed.presetList.getVisibleRowWidth() - e.x < starZone)
    {
        ed.proc.changeSettings ([&] { ed.proc.settings->toggleFavouritePreset (ed.proc.getSoundFile(), ed.presetNames[ed.filteredPresets[(size_t) row]]); });
        ed.presetList.repaintRow (row);
    }
    else ed.previewIfClickedAgain();
}

// ============================================================================
SFTunePlayerEditor::SFTunePlayerEditor (SFTunePlayerProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    auto& lf = getLookAndFeel();
    lf.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent);
    lf.setColour (juce::Slider::thumbColourId, Colours::accent);
    lf.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    lf.setColour (juce::ComboBox::backgroundColourId, Colours::panelHi);
    lf.setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    lf.setColour (juce::TextButton::buttonColourId, Colours::panelHi);
    lf.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    lf.setColour (juce::TextEditor::backgroundColourId, Colours::bg);
    lf.setColour (juce::TextEditor::outlineColourId, Colours::panelHi);
    lf.setColour (juce::TextEditor::focusedOutlineColourId, Colours::accent);
    lf.setColour (juce::ScrollBar::thumbColourId, Colours::dim.withAlpha (0.5f));
    lf.setColour (juce::PopupMenu::backgroundColourId, Colours::panel);

    // ---- library panel ----
    for (auto* b : { &folderButton, &rescanButton, &openFileButton, &prevButton, &nextButton, &randomFileButton, &randomPresetButton }) addAndMakeVisible (*b);
    folderButton.setColour (juce::TextButton::buttonColourId, Colours::accent.darker (0.45f));
    folderButton.onClick   = [this] { chooseFolder(); };
    rescanButton.onClick   = [this] { proc.rescanBrowseFolder(); };
    openFileButton.onClick = [this] { chooseFile (true); };
    prevButton.onClick     = [this] { stepFile (-1); };
    nextButton.onClick     = [this] { stepFile (+1); };
    randomFileButton.onClick   = [this] { selectRandomSound(); };
    randomPresetButton.onClick = [this] { selectRandomPreset(); };
    randomFileButton.setTooltip ("Pick a random sound from all presets of all files. Click RND on a file to leave it out. Search and Favorites only narrow the choice.");
    randomPresetButton.setTooltip ("Pick a random preset from the list below");

    for (auto* l : { &folderLabel, &countLabel, &presetHeader }) { addAndMakeVisible (*l); l->setColour (juce::Label::textColourId, Colours::dim); }
    folderLabel.setMinimumHorizontalScale (0.5f);
    countLabel.setJustificationType (juce::Justification::centred);
    presetHeader.setText ("PRESETS", juce::dontSendNotification);
    presetHeader.setFont (juce::FontOptions (11.5f, juce::Font::bold));

    addAndMakeVisible (searchBox);
    searchBox.setTextToShowWhenEmpty ("Search files and presets  (Up / Down, Enter)", Colours::dim);
    searchBox.setFont (juce::FontOptions (14.0f));
    searchBox.setJustification (juce::Justification::centredLeft);
    searchBox.setIndents (8, 0);
    searchBox.setSelectAllWhenFocused (true);
    searchBox.setColour (juce::TextEditor::textColourId, Colours::text);
    searchBox.onTextChange = [this] { rebuildFilter(); };
    searchBox.onNavKey = [this] (const juce::KeyPress& k)
    {
        if (k == juce::KeyPress::downKey) { stepFile (+1); return true; }
        if (k == juce::KeyPress::upKey)   { stepFile (-1); return true; }
        if (k == juce::KeyPress::returnKey)
        {
            if (libraryList.getSelectedRow() < 0 && ! filtered.empty()) libraryList.selectRow (0);
            else librarySelectionChanged (libraryList.getSelectedRow());
            return true;
        }
        if (searchBox.isEmpty() && keyPressed (k)) return true;      // Ctrl+Z edits the search text only if there is some
        if (k == juce::KeyPress::escapeKey) { searchBox.clear(); rebuildFilter(); return true; }
        return false;
    };

    for (auto* lb : { &libraryList, &presetList })
    {
        addAndMakeVisible (*lb);
        lb->setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        lb->setWantsKeyboardFocus (true);
    }
    libraryList.setRowHeight (34);
    presetList.setRowHeight (24);

    for (auto* t : { &favOnlyToggle, &presetFavOnlyToggle, &previewToggle })
    {
        addAndMakeVisible (*t);
        t->setColour (juce::ToggleButton::textColourId, Colours::text);
        t->setColour (juce::ToggleButton::tickColourId, Colours::accent2);
    }
    favOnlyToggle.onClick = [this] { rebuildFilter(); };
    presetFavOnlyToggle.onClick = [this] { rebuildPresetFilter(); };
    previewToggle.setToggleState (proc.settings->previewEnabled(), juce::dontSendNotification);
    previewToggle.onClick = [this] { proc.settings->setPreviewEnabled (previewToggle.getToggleState()); };

    // ---- quick presets ----
    slotHeader.setText ("SINGLE PRESETS   the selected sound only   (tap = recall  /  empty slot = save  /  right-click = menu)", juce::dontSendNotification);
    layerSlotHeader.setText ("LAYER PRESETS   all layers together", juce::dontSendNotification);
    for (auto* l : { &slotHeader, &layerSlotHeader })
    {
        addAndMakeVisible (*l);
        l->setFont (juce::FontOptions (11.5f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, Colours::dim);
        l->setMinimumHorizontalScale (0.5f);
    }
    for (int i = 0; i < GlobalSettings::totalSlots; ++i)
    {
        auto* b = slotButtons.add (new SlotButton());
        addAndMakeVisible (b);
        b->onClick = [this, i] { slotClicked (i); };
        b->onRightClick = [this, i] { slotMenu (i); };
    }
    proc.settings->addChangeListener (this);

    // ---- layers ----
    for (int i = 0; i < SFTunePlayerProcessor::maxLayers; ++i)
    {
        auto* c = layerChips.add (new LayerChip());
        addChildComponent (c);
        c->number = i + 1;
        c->onSelect = [this, i] { proc.setActiveLayer (i); };
        c->onMute   = [this, i] { proc.addUndoStep(); proc.setLayerMuted (i, ! proc.isLayerMuted (i)); };
        c->onRemove = [this, i] { proc.addUndoStep(); proc.removeLayer (i); };
    }
    addAndMakeVisible (addLayerButton);
    addLayerButton.setTooltip ("Play another sound at the same time. The library and the knobs then work on the new layer.");
    addLayerButton.onClick = [this] { proc.addUndoStep(); proc.addLayer(); };

    for (auto* b : { &undoButton, &redoButton }) addAndMakeVisible (*b);
    undoButton.setTooltip ("Ctrl+Z");
    redoButton.setTooltip ("Ctrl+Y or Ctrl+Shift+Z");
    undoButton.onClick = [this] { proc.undo(); };
    redoButton.onClick = [this] { proc.redo(); };

    // ---- sound / tuning ----
    for (auto* b : { &loadTuningButton, &resetTuningButton }) addAndMakeVisible (*b);
    loadTuningButton.onClick  = [this] { chooseFile (false); };
    resetTuningButton.onClick = [this] { proc.addUndoStep(); proc.resetTuning(); showMessage ("Tuning reset to 12-TET", false); };

    // ---- octave: one tap per setting ----
    addAndMakeVisible (octaveLabel);
    octaveLabel.setText ("Octave", juce::dontSendNotification);
    octaveLabel.setJustificationType (juce::Justification::centredRight);
    octaveLabel.setColour (juce::Label::textColourId, Colours::dim);
    for (int oct = -2; oct <= 2; ++oct)
    {
        auto* b = octaveButtons.add (new juce::TextButton ((oct > 0 ? "+" : "") + juce::String (oct)));
        addAndMakeVisible (b);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accent.darker (0.35f));
        b->setConnectedEdges ((oct > -2 ? juce::Button::ConnectedOnLeft : 0) | (oct < 2 ? juce::Button::ConnectedOnRight : 0));
        b->onClick = [this, oct] { octaveAttachment->setValueAsCompleteGesture ((float) oct); };
    }
    octaveAttachment = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("octave"), [this] (float v)
    {
        for (int i = 0; i < octaveButtons.size(); ++i)
            octaveButtons[i]->setToggleState (i - 2 == juce::roundToInt (v), juce::dontSendNotification);
    });
    octaveAttachment->sendInitialUpdate();

    for (auto* l : { &soundLabel, &tuningLabel, &statusLabel, &noteInfoLabel })
    {
        addAndMakeVisible (*l);
        l->setColour (juce::Label::textColourId, Colours::text);
        l->setMinimumHorizontalScale (0.6f);
    }
    soundLabel.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    statusLabel.setColour (juce::Label::textColourId, Colours::dim);
    noteInfoLabel.setJustificationType (juce::Justification::centredRight);
    noteInfoLabel.setColour (juce::Label::textColourId, Colours::dim);

    setupKnob (attack,  "attack",  "Attack");
    setupKnob (decay,   "decay",   "Decay");
    setupKnob (sustain, "sustain", "Sustain");
    setupKnob (release, "release", "Release");
    setupKnob (gain,    "gain",    "Gain");
    setupKnob (bend,    "bendRange", "Bend Range");
    setupKnob (baseNote, "baseNote", "Scale Base Key");
    setupKnob (baseFreq, "baseFreq", "Base Freq (Hz)");
    setupKnob (voices,  "voices",  "Max Voices");
    setupKnob (glide,   "glideTime", "Glide");
    glide.slider.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent2);
    voices.slider.setColour (juce::Slider::rotarySliderFillColourId, Colours::accent2);

    for (auto* cb : { &glideModeBox, &glideCurveBox }) addAndMakeVisible (*cb);
    glideModeBox.addItemList ({ "Legato (keys overlap)", "Always" }, 1);
    glideCurveBox.addItemList ({ "Smooth (S-curve)", "Linear", "Exponential" }, 1);
    glideModeAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "glideMode", glideModeBox);
    glideCurveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "glideCurve", glideCurveBox);
    for (auto* l : { &glideModeLabel, &glideCurveLabel })
    {
        addAndMakeVisible (*l);
        l->setColour (juce::Label::textColourId, Colours::dim);
        l->setFont (juce::FontOptions (12.0f));
    }
    glideModeLabel.setText ("Glide when", juce::dontSendNotification);
    glideCurveLabel.setText ("Curve", juce::dontSendNotification);

    for (auto* t : { &fileEnvToggle, &perOctaveToggle })
    {
        addAndMakeVisible (*t);
        t->setColour (juce::ToggleButton::textColourId, Colours::text);
        t->setColour (juce::ToggleButton::tickColourId, Colours::accent);
    }
    fileEnvAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "useFileEnv", fileEnvToggle);
    perOctaveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "glidePerOctave", perOctaveToggle);
    fileEnvToggle.onStateChange = [this]
    {
        const bool manual = ! fileEnvToggle.getToggleState();
        for (auto* k : { &attack, &decay, &sustain, &release }) k->slider.setAlpha (manual ? 1.0f : 0.4f);
    };

    // ---- arpeggiator ----
    setupKnob (arpLength, "arpLength", "Note length");
    arpLength.slider.setTooltip ("100 % = notes touch, less = gaps between them, more = they overlap. With Max Voices 1 and Glide, overlapping notes slide.");
    addAndMakeVisible (arpToggle);
    arpToggle.setColour (juce::ToggleButton::textColourId, Colours::text);
    arpToggle.setColour (juce::ToggleButton::tickColourId, Colours::accent);
    addAndMakeVisible (arpView);
    arpView.setInterceptsMouseClicks (false, false);
    juce::StringArray rateNames;
    for (auto& r : ArpParams::rates()) rateNames.add (r.name);
    arpModeBox.addItemList (ArpParams::modeNames(), 1);
    arpRateBox.addItemList (rateNames, 1);
    arpOctavesBox.addItemList ({ "1", "2", "3", "4" }, 1);
    for (auto* cb : { &arpModeBox, &arpRateBox, &arpOctavesBox }) addAndMakeVisible (*cb);
    for (auto [l, text] : { std::pair<juce::Label*, const char*> { &arpModeLabel, "Pattern" }, { &arpRateLabel, "Rate" }, { &arpOctavesLabel, "Octaves" } })
    {
        addAndMakeVisible (*l);
        l->setText (text, juce::dontSendNotification);
        l->setColour (juce::Label::textColourId, Colours::dim);
        l->setFont (juce::FontOptions (12.0f));
    }
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    arpToggleAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "arpOn", arpToggle);
    arpModeAttachment    = std::make_unique<ComboAttachment> (proc.apvts, "arpMode", arpModeBox);
    arpRateAttachment    = std::make_unique<ComboAttachment> (proc.apvts, "arpRate", arpRateBox);
    arpOctavesAttachment = std::make_unique<ComboAttachment> (proc.apvts, "arpOctaves", arpOctavesBox);

    // ---- update checker ----
    addAndMakeVisible (updateButton);
    addAndMakeVisible (versionLabel);
    versionLabel.setJustificationType (juce::Justification::centredRight);
    versionLabel.setColour (juce::Label::textColourId, Colours::dim);
    versionLabel.setMinimumHorizontalScale (0.5f);
    updateButton.onClick = [this]
    {
        if (updater->getState() == UpdateChecker::State::updateAvailable) updater->downloadAndInstall();
        else updater->checkNow();
    };
    updater->broadcaster.addChangeListener (this);
    if (updater->getState() == UpdateChecker::State::idle) updater->checkNow();
    refreshUpdateUi();

    addAndMakeVisible (keyboard);
    keyboard.setAvailableRange (0, 127);
    keyboard.setLowestVisibleKey (36);
    keyboard.setKeyWidth (17.0f);
    proc.keyboardState.addListener (this);

    setWantsKeyboardFocus (true);       // a click anywhere makes Ctrl+Z work
    setResizable (true, true);
    setResizeLimits (980, 740, 1900, 1200);
    setSize (1120, 840);

    refreshFromProcessor();
    refreshSlots();
    startTimerHz (15);
}

SFTunePlayerEditor::~SFTunePlayerEditor()
{
    updater->broadcaster.removeChangeListener (this);
    proc.settings->removeChangeListener (this);
    proc.keyboardState.removeListener (this);
}

void SFTunePlayerEditor::setupKnob (Knob& k, const juce::String& paramID, const juce::String& text)
{
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 18);
    k.slider.setColour (juce::Slider::textBoxTextColourId, Colours::text);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setColour (juce::Label::textColourId, Colours::dim);
    k.label.setFont (juce::FontOptions (12.5f));
    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramID, k.slider);
}

// ============================================================================
//  Library browsing
// ============================================================================
void SFTunePlayerEditor::chooseFolder()
{
    auto start = proc.getBrowseFolder().isDirectory() ? proc.getBrowseFolder()
                                                      : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    chooser = std::make_unique<juce::FileChooser> ("Choose a folder with SF2 / SFZ files", start);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
    {
        const auto d = fc.getResult();
        if (d.isDirectory()) { proc.setBrowseFolder (d); searchBox.clear(); searchBox.grabKeyboardFocus(); }
    });
}

void SFTunePlayerEditor::rebuildFilter()
{
    const auto& files = proc.getLibraryFiles();
    juce::StringArray words;
    words.addTokens (searchBox.getText().toLowerCase(), " ", "");
    words.removeEmptyStrings();

    filtered.clear();
    for (int i = 0; i < files.size(); ++i)
    {
        const auto hay = files.getReference (i).getRelativePathFrom (proc.getBrowseFolder()).toLowerCase();
        bool ok = ! favOnlyToggle.getToggleState() || proc.settings->isFavourite (files.getReference (i));
        for (auto& w : words) if (ok && ! hay.contains (w)) { ok = false; break; }
        if (ok) filtered.push_back ({ i, -1 });
    }

    // while searching, also list matching presets inside all SF2 files, after the matching files.
    // Words may also match the file path ("msgs flute"), but at least one must be in the preset name.
    if (! words.isEmpty())
    {
        const auto& presets = proc.getLibraryPresets();
        juce::String path;
        int pathOf = -1;
        for (int i = 0; i < (int) presets.size(); ++i)
        {
            const auto& p = presets[(size_t) i];
            bool inName = false, ok = true;
            for (auto& w : words) inName = inName || p.searchText.contains (w);
            if (! inName) continue;
            if (pathOf != p.file) { path = files.getReference (p.file).getRelativePathFrom (proc.getBrowseFolder()).toLowerCase(); pathOf = p.file; }
            for (auto& w : words) ok = ok && (p.searchText.contains (w) || path.contains (w));
            if (ok && favOnlyToggle.getToggleState()) ok = proc.settings->isFavouritePreset (files.getReference (p.file), p.label);
            if (ok) filtered.push_back ({ p.file, i });
        }
    }
    libraryList.updateContent();
    syncLibrarySelection();
    libraryList.repaint();

    if (proc.isScanning())
        countLabel.setText ("Scanning...", juce::dontSendNotification);
    else if (! words.isEmpty())
        countLabel.setText (juce::String ((int) filtered.size()) + " found" + (proc.isIndexingPresets() ? "..." : ""), juce::dontSendNotification);
    else if (favOnlyToggle.getToggleState() && filtered.empty())
        countLabel.setText ("No favorites yet", juce::dontSendNotification);
    else if (files.isEmpty())
        countLabel.setText (proc.getBrowseFolder().isDirectory() ? "No SF2 / SFZ here" : "", juce::dontSendNotification);
    else
        countLabel.setText (! favOnlyToggle.getToggleState() ? juce::String (files.size()) + " files"
                                            : juce::String ((int) filtered.size()) + " / " + juce::String (files.size()),
                            juce::dontSendNotification);
}

void SFTunePlayerEditor::rebuildPresetFilter()
{
    const bool favOnly = presetFavOnlyToggle.getToggleState();
    const auto file = proc.getSoundFile();
    int currentRow = -1;

    filteredPresets.clear();
    for (int i = 0; i < presetNames.size(); ++i)
    {
        if (favOnly && ! proc.settings->isFavouritePreset (file, presetNames[i])) continue;
        if (i == proc.getPresetIndex()) currentRow = (int) filteredPresets.size();
        filteredPresets.push_back (i);
    }

    {
        // the row <-> preset mapping changed: move the highlight without loading anything
        const juce::ScopedValueSetter<bool> svs (syncingSelection, true);
        presetList.updateContent();
        if (currentRow >= 0) { if (presetList.getSelectedRow() != currentRow) presetList.selectRow (currentRow); }
        else presetList.deselectAllRows();
    }
    presetList.repaint();

    juce::String title ("PRESETS");
    if (! presetNames.isEmpty())
        title << "  (" << (favOnly ? juce::String ((int) filteredPresets.size()) + " / " : juce::String()) << presetNames.size() << ")";
    presetHeader.setText (title, juce::dontSendNotification);
}

juce::String SFTunePlayerEditor::currentPresetLabel() const
{
    return proc.isLoading() ? proc.getLoadingPresetLabel() : proc.getPresetNames()[proc.getPresetIndex()];
}

bool SFTunePlayerEditor::isValidRow (int row) const
{
    if (! juce::isPositiveAndBelow (row, (int) filtered.size())) return false;
    const auto item = filtered[(size_t) row];
    return item.file < proc.getLibraryFiles().size() && item.preset < (int) proc.getLibraryPresets().size();
}

bool SFTunePlayerEditor::isCurrentSound (const LibraryRow& item) const
{
    if (proc.getLibraryFiles()[item.file] != (proc.isLoading() ? proc.getLoadingFile() : proc.getSoundFile())) return false;
    return item.preset < 0 || proc.getLibraryPresets()[(size_t) item.preset].label == currentPresetLabel();
}

void SFTunePlayerEditor::syncLibrarySelection()
{
    // a file and one of its presets can both be listed: stay on the row the user picked if it still fits
    int row = libraryList.getSelectedRow();
    if (! isValidRow (row) || ! isCurrentSound (filtered[(size_t) row]))
    {
        row = -1;
        const auto target = proc.isLoading() ? proc.getLoadingFile() : proc.getSoundFile();
        const auto label = currentPresetLabel();
        const auto& files = proc.getLibraryFiles();
        for (int r = 0; r < (int) filtered.size(); ++r)
        {
            const auto item = filtered[(size_t) r];
            if (files.getReference (item.file) != target) continue;
            if (item.preset < 0) row = r;
            else if (proc.getLibraryPresets()[(size_t) item.preset].label == label) { row = r; break; }
        }
    }

    const juce::ScopedValueSetter<bool> svs (syncingSelection, true);
    if (row >= 0) { if (libraryList.getSelectedRow() != row) libraryList.selectRow (row); }
    else libraryList.deselectAllRows();
}

void SFTunePlayerEditor::librarySelectionChanged (int row)
{
    if (syncingSelection || ! isValidRow (row)) return;
    const auto item = filtered[(size_t) row];
    if (isMouseDownOnIcons (libraryList, item.preset < 0 ? fileIconZone : starZone)) return;    // listBoxItemClicked handles it
    if (isCurrentSound (item)) return;
    loadSound (proc.getLibraryFiles()[item.file],
               item.preset >= 0 ? proc.getLibraryPresets()[(size_t) item.preset].label : juce::String());
}

// True while the user is pressing a star / RND icon: that must not also load the row's sound.
bool SFTunePlayerEditor::isMouseDownOnIcons (juce::ListBox& list, int iconWidth)
{
    if (! juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown()) return false;
    const auto pos = list.getMouseXYRelative();
    return list.getLocalBounds().contains (pos) && pos.x < list.getVisibleRowWidth() && list.getVisibleRowWidth() - pos.x < iconWidth;
}

bool SFTunePlayerEditor::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier;
    if (k == juce::KeyPress ('z', cmd, 0)) { proc.undo(); return true; }
    if (k == juce::KeyPress ('y', cmd, 0) || k == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0)) { proc.redo(); return true; }
    return false;
}

// Clicking the row that is already selected changes nothing, but should still be heard.
void SFTunePlayerEditor::previewIfClickedAgain()
{
    if (! clickHandled && ! proc.isLoading()) proc.previewSound();
    clickHandled = false;
}

void SFTunePlayerEditor::loadSound (const juce::File& f, const juce::String& label)
{
    clickHandled = juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown();
    proc.addUndoStep();
    const int loadedIndex = label.isNotEmpty() && ! proc.isLoading() && f == proc.getSoundFile() ? proc.getPresetNames().indexOf (label) : -1;
    if (loadedIndex >= 0) { proc.selectPreset (loadedIndex); proc.previewSound(); }   // same file: no need to load it again
    else                  proc.loadSoundFileAsync (f, 0, true, label);
    libraryList.repaint();
}

void SFTunePlayerEditor::stepFile (int delta)
{
    if (filtered.empty()) return;
    int row = libraryList.getSelectedRow();
    row = row < 0 ? (delta > 0 ? 0 : (int) filtered.size() - 1)
                  : juce::jlimit (0, (int) filtered.size() - 1, row + delta);
    libraryList.selectRow (row);           // triggers loading via selectedRowsChanged
    libraryList.scrollToEnsureRowIsOnscreen (row);
}

void SFTunePlayerEditor::selectRandomSound()
{
    const auto& files = proc.getLibraryFiles();
    const auto& presets = proc.getLibraryPresets();
    const auto currentFile = proc.isLoading() ? proc.getLoadingFile() : proc.getSoundFile();
    const auto currentLabel = currentPresetLabel();
    const bool favOnly = favOnlyToggle.getToggleState();
    const bool narrowed = favOnly || searchBox.getText().trim().isNotEmpty();

    // with a search or Favorites only, the listed files (all their presets) and the listed presets take part
    std::vector<char> fileOn ((size_t) files.size(), narrowed ? 0 : 1), presetOn (presets.size(), 0), allowed ((size_t) files.size(), 1);
    if (narrowed)
        for (int row = 0; row < (int) filtered.size(); ++row)
            if (isValidRow (row))
            {
                const auto item = filtered[(size_t) row];
                if (item.preset >= 0) presetOn[(size_t) item.preset] = 1;
                else                  fileOn[(size_t) item.file] = 1;
            }
    for (int i = 0; i < files.size(); ++i) allowed[(size_t) i] = proc.settings->isExcludedFromRandom (files.getReference (i)) ? 0 : 1;

    struct Sound { int file; juce::String label; };
    std::vector<Sound> pool;
    for (size_t i = 0; i < presets.size(); ++i)
    {
        const auto& p = presets[i];
        if (! allowed[(size_t) p.file]) continue;
        const auto& f = files.getReference (p.file);
        const bool starred = favOnly && searchBox.getText().trim().isEmpty() && proc.settings->isFavouritePreset (f, p.label);
        if (! fileOn[(size_t) p.file] && ! presetOn[i] && ! starred) continue;
        if (f == currentFile && p.label == currentLabel) continue;                     // always something new
        pool.push_back ({ p.file, p.label });
    }
    for (int i = 0; i < files.size(); ++i)                                             // an SFZ is a single sound
        if (allowed[(size_t) i] && fileOn[(size_t) i] && files.getReference (i).hasFileExtension ("sfz") && files.getReference (i) != currentFile)
            pool.push_back ({ i, {} });

    if (pool.empty())
    {
        if (! files.isEmpty()) showMessage (proc.isIndexingPresets() ? "Still reading the preset names - try again in a moment"
                                                                     : "Random: nothing else to pick from (check the RND buttons, search and Favorites only)", false);
        return;
    }
    const auto pick = pool[(size_t) juce::Random::getSystemRandom().nextInt ((int) pool.size())];
    loadSound (files[pick.file], pick.label);
    syncLibrarySelection();
    if (libraryList.getSelectedRow() >= 0) libraryList.scrollToEnsureRowIsOnscreen (libraryList.getSelectedRow());
    libraryList.repaint();
}

// Picks any preset currently shown in the PRESETS panel, never the one already selected.
void SFTunePlayerEditor::selectRandomPreset()
{
    auto& list = presetList;
    const int total = (int) filteredPresets.size();
    const int current = list.getSelectedRow();
    const int choices = current >= 0 ? total - 1 : total;
    if (choices <= 0) return;
    int row = juce::Random::getSystemRandom().nextInt (choices);
    if (current >= 0 && row >= current) ++row;
    list.selectRow (row);                  // triggers loading + preview via selectedRowsChanged
    list.scrollToEnsureRowIsOnscreen (row);
}

void SFTunePlayerEditor::presetSelectionChanged (int row)
{
    if (syncingSelection || ! juce::isPositiveAndBelow (row, (int) filteredPresets.size())) return;
    if (isMouseDownOnIcons (presetList, starZone)) return;
    const int preset = filteredPresets[(size_t) row];
    if (preset == proc.getPresetIndex()) return;
    clickHandled = juce::ModifierKeys::getCurrentModifiers().isAnyMouseButtonDown();
    proc.addUndoStep();
    proc.selectPreset (preset);
    proc.previewSound();
}

// ============================================================================
void SFTunePlayerEditor::chooseFile (bool soundfont)
{
    auto start = proc.getBrowseFolder().isDirectory() ? proc.getBrowseFolder()
                                                      : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    chooser = std::make_unique<juce::FileChooser> (soundfont ? "Open SoundFont" : "Load Tuning", start,
                                                   soundfont ? "*.sf2;*.sfz" : "*.scl;*.kbm;*.tun");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, soundfont] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f == juce::File()) return;
        proc.addUndoStep();
        if (soundfont) { proc.loadSoundFileAsync (f); return; }
        juce::String msg;
        const bool ok = proc.loadTuningFile (f, msg);
        showMessage (msg, ! ok);
        refreshFromProcessor();
    });
}

bool SFTunePlayerEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& path : files)
    {
        const juce::File f (path);
        if (f.isDirectory() || f.hasFileExtension ("sf2;sfz;scl;kbm;tun")) return true;
    }
    return false;
}

void SFTunePlayerEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    repaint();
    for (auto& path : files)
    {
        const juce::File f (path);
        if (f.isDirectory())                     { proc.setBrowseFolder (f); return; }
        if (f.hasFileExtension ("sf2;sfz"))      { proc.addUndoStep(); proc.loadSoundFileAsync (f); return; }
        if (f.hasFileExtension ("scl;kbm;tun"))
        {
            proc.addUndoStep();
            juce::String msg;
            const bool ok = proc.loadTuningFile (f, msg);
            showMessage (msg, ! ok);
            return;
        }
    }
}

void SFTunePlayerEditor::SlotButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    juce::Colour fill = active ? Colours::accent.darker (0.35f) : used ? Colours::panelHi : Colours::bg;
    if (over) fill = fill.brighter (0.12f);
    if (down) fill = fill.brighter (0.25f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 5.0f);
    if (! used)
    {
        g.setColour (Colours::dim.withAlpha (0.4f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
    }
    auto inner = getLocalBounds().reduced (7, 3);
    g.setColour (active ? Colours::text : Colours::accent2);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (juce::String (number), inner.removeFromTop (13), juce::Justification::topLeft);
    g.setColour (used ? Colours::text : Colours::dim);
    g.setFont (juce::FontOptions (12.5f, used ? juce::Font::bold : juce::Font::plain));
    g.drawFittedText (used ? name : juce::String ("+ save"), inner, juce::Justification::centredLeft, 2, 0.8f);
}

void SFTunePlayerEditor::LayerChip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (active ? Colours::accent.darker (0.45f) : Colours::panelHi);
    g.fillRoundedRectangle (r, 5.0f);
    if (active) { g.setColour (Colours::accent); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.5f); }

    auto text = getLocalBounds().withRight (muteArea().getX()).reduced (8, 0);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.setColour (Colours::accent2);
    g.drawText (juce::String (number), text.removeFromLeft (14), juce::Justification::centredLeft);
    g.setColour (name.isEmpty() || muted ? Colours::dim : Colours::text);
    g.setFont (juce::FontOptions (13.0f, active ? juce::Font::bold : juce::Font::plain));
    g.drawText (name.isEmpty() ? juce::String ("pick a sound") : name, text, juce::Justification::centredLeft, true);

    auto m = muteArea().withSizeKeepingCentre (20, 18);
    g.setColour (muted ? Colours::error : juce::Colours::white.withAlpha (0.08f));
    g.fillRoundedRectangle (m.toFloat(), 3.0f);
    g.setColour (muted ? Colours::bg : Colours::dim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText ("M", m, juce::Justification::centred);

    if (removable)
    {
        const auto x = removeArea().toFloat().withSizeKeepingCentre (8.0f, 8.0f);
        g.setColour (Colours::dim);
        g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.6f);
        g.drawLine ({ x.getBottomLeft(), x.getTopRight() }, 1.6f);
    }
}

void SFTunePlayerEditor::LayerChip::mouseUp (const juce::MouseEvent& e)
{
    const auto pos = e.getPosition();
    if (! getLocalBounds().contains (pos)) return;
    if (removable && removeArea().contains (pos)) { if (onRemove) onRemove(); }
    else if (muteArea().contains (pos))           { if (onMute)   onMute(); }
    else if (onSelect)                            onSelect();
}

void SFTunePlayerEditor::refreshLayers()
{
    const int n = proc.getNumLayers();
    for (int i = 0; i < layerChips.size(); ++i)
    {
        auto* c = layerChips[i];
        c->setVisible (i < n);
        if (i >= n) continue;
        c->name = proc.describeLayer (i);
        c->active = i == proc.getActiveLayer();
        c->muted = proc.isLayerMuted (i);
        c->removable = n > 1;
        c->setTooltip ("Layer " + juce::String (i + 1) + ": click to select, M = mute" + (n > 1 ? ", x = remove" : ""));
        c->repaint();
    }
    repaint (envPanel.getUnion (playPanel));        // the titles depend on the number of layers
    addLayerButton.setVisible (n < layerChips.size());
    if (n < layerChips.size()) addLayerButton.setBounds (layerChips[n]->getBounds());
}

void SFTunePlayerEditor::refreshSlots()
{
    for (int i = 0; i < slotButtons.size(); ++i)
    {
        auto* b = slotButtons[i];
        b->number = i % GlobalSettings::numSlots + 1;
        b->used = proc.settings->slotUsed (i);
        b->name = proc.settings->getSlotName (i);
        b->active = i == activeSlot;
        b->setTooltip (b->used ? b->name + "  (right-click: overwrite / rename / clear)" : juce::String (i < GlobalSettings::firstLayerSlot ? "Tap to save the selected sound here" : "Tap to save all layers here"));
        b->repaint();
    }
}

void SFTunePlayerEditor::slotClicked (int slot)
{
    if (proc.settings->slotUsed (slot)) { proc.addUndoStep(); proc.recallQuickPreset (slot); }
    else                                proc.changeSettings ([&] { proc.saveQuickPreset (slot); });
    activeSlot = slot;
    refreshSlots();
}

void SFTunePlayerEditor::slotMenu (int slot)
{
    juce::PopupMenu m;
    const bool used = proc.settings->slotUsed (slot);
    const bool layered = slot >= GlobalSettings::firstLayerSlot;
    m.addSectionHeader ((layered ? "Layer preset " : "Single preset ") + juce::String (slot % GlobalSettings::numSlots + 1));
    m.addItem (1, juce::String (used ? "Overwrite with " : "Save ") + (layered ? "all layers" : "the selected sound") + (used ? "" : " here"));
    m.addItem (2, "Rename...", used);
    m.addItem (3, "Clear", used);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slotButtons[slot]),
                     [this, slot] (int r)
    {
        if (r == 1) { proc.changeSettings ([&] { proc.saveQuickPreset (slot); }); activeSlot = slot; refreshSlots(); }
        if (r == 2) renameSlot (slot);
        if (r == 3) { proc.changeSettings ([&] { proc.settings->clearSlot (slot); }); if (activeSlot == slot) activeSlot = -1; refreshSlots(); }
    });
}

void SFTunePlayerEditor::renameSlot (int slot)
{
    auto* w = new juce::AlertWindow ("Rename preset " + juce::String (slot % GlobalSettings::numSlots + 1), {}, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.settings->getSlotName (slot));
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([this, slot, w] (int r)
    {
        if (r == 1) proc.changeSettings ([&] { proc.settings->renameSlot (slot, w->getTextEditorContents ("name").trim()); });
        refreshSlots();
    }), true);
}

void SFTunePlayerEditor::showMessage (const juce::String& m, bool error)
{
    statusLabel.setText (m, juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, error ? Colours::error : Colours::dim);
}

void SFTunePlayerEditor::refreshFromProcessor()
{
    lastUiCounter = proc.uiChangeCounter.load();
    refreshLayers();
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());

    // library
    const auto folder = proc.getBrowseFolder();
    folderLabel.setText (folder.isDirectory() ? folder.getFullPathName() : "No folder chosen - click \"Choose Folder...\" or drop a folder here",
                         juce::dontSendNotification);
    rebuildFilter();

    // presets
    presetNames = proc.getPresetNames();
    rebuildPresetFilter();
    if (presetList.getSelectedRow() >= 0) presetList.scrollToEnsureRowIsOnscreen (presetList.getSelectedRow());

    const auto sf = proc.getSoundFile();
    juce::String title = sf.existsAsFile() ? sf.getFileNameWithoutExtension() : juce::String ("No sound loaded");
    if (! presetNames.isEmpty() && presetNames.size() > 1)
        title << "  -  " << presetNames[proc.getPresetIndex()].fromFirstOccurrenceOf ("  ", false, false);
    if (proc.getNumLayers() > 1) title = "Layer " + juce::String (proc.getActiveLayer() + 1) + ":  " + title;
    soundLabel.setText (title, juce::dontSendNotification);
    tuningLabel.setText ("Tuning: " + proc.getTuningName(), juce::dontSendNotification);
    showMessage (proc.getStatus(), proc.statusIsError());

    const bool scl = proc.tuningUsesBaseNote();
    for (auto* k : { &baseNote, &baseFreq }) { k->slider.setEnabled (scl); k->slider.setAlpha (scl ? 1.0f : 0.4f); }
    shownNote = -2;
    fileEnvToggle.onStateChange();
}

void SFTunePlayerEditor::refreshUpdateUi()
{
    using S = UpdateChecker::State;
    const auto st = updater->getState();
    versionLabel.setText (updater->getStatusText().isNotEmpty() ? updater->getStatusText() : "v" + UpdateChecker::currentVersion(),
                          juce::dontSendNotification);
    const bool available = st == S::updateAvailable;
    updateButton.setButtonText (available ? "Update now" : "Check updates");
    updateButton.setColour (juce::TextButton::buttonColourId, available ? Colours::accent.darker (0.3f) : Colours::panelHi);
    updateButton.setEnabled (st != S::checking && st != S::downloading && st != S::disabled);
    updateButton.setVisible (st != S::disabled);
    versionLabel.setColour (juce::Label::textColourId, available ? Colours::accent : Colours::dim);
}

void SFTunePlayerEditor::ArpView::set (const ArpParams& p)
{
    if (p.on == params.on && p.mode == params.mode && p.octaves == params.octaves && std::abs (p.length - params.length) < 1.0e-6) return;
    params = p;
    repaint();
}

void SFTunePlayerEditor::ArpView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colours::bg);
    g.fillRoundedRectangle (r, 4.0f);
    r.reduce (6.0f, 5.0f);
    if (r.getHeight() < 12.0f) return;

    auto p = params;
    p.keysPerOctave = 12;
    std::vector<Arpeggiator::Key> sorted, sequence;
    Arpeggiator::buildSequence (p.mode == ArpParams::asPlayed ? std::vector<Arpeggiator::Key> { { 0, 1, 1 }, { 7, 1, 1 }, { 4, 1, 1 } }
                                                              : std::vector<Arpeggiator::Key> { { 0, 1, 1 }, { 4, 1, 1 }, { 7, 1, 1 } }, p, sorted, sequence);
    const int steps = p.octaves > 2 ? 16 : 10, size = (int) sequence.size();
    const float w = r.getWidth() / (float) (steps + 1), range = (float) (12 * (p.octaves - 1) + 7);
    const float h = juce::jlimit (3.0f, 6.0f, r.getHeight() / (range * 0.5f));
    g.setColour (Colours::dim.withAlpha (0.2f));
    for (int i = 0; i <= steps; ++i) g.fillRect (r.getX() + (float) i * w, r.getY(), 1.0f, r.getHeight());
    juce::Random fixed (5);
    int last = -1;
    for (int i = 0; i < steps; ++i)
    {
        int n = i % size;
        if (p.mode == ArpParams::random) { n = fixed.nextInt (size); if (n == last) n = (n + 1) % size; last = n; }
        const float y = r.getBottom() - h - (float) sequence[(size_t) n].note / range * (r.getHeight() - h);
        const juce::Rectangle<float> note (r.getX() + (float) i * w, y, juce::jmax (2.0f, w * (float) p.length - 1.0f), h);
        g.setColour (Colours::accent.withAlpha (p.on ? 0.9f : 0.35f));
        g.fillRoundedRectangle (note.getIntersection (r), 1.5f);
    }
}

void SFTunePlayerEditor::timerCallback()
{
    arpView.set (proc.readArpParams());
    if (proc.uiChangeCounter.load() != lastUiCounter) refreshFromProcessor();
    if (proc.libraryIndexCounter.load() != libraryIndexSeen) { libraryIndexSeen = proc.libraryIndexCounter.load(); rebuildFilter(); }

    const int n = lastNote.load();
    const int oct = proc.getOctave();
    if (n != shownNote || oct != shownOctave)
    {
        shownNote = n;
        shownOctave = oct;
        if (n >= 0)
        {
            const double f = proc.getKeyFrequency (n);
            juce::String s = juce::MidiMessage::getMidiNoteName (n, true, true, 4) + " (" + juce::String (n) + ")  ";
            if (f > 0.0)
            {
                const double cents = 1200.0 * std::log2 (f / (440.0 * std::pow (2.0, (n - 69) / 12.0)));
                if (oct != 0) s << "oct " << (oct > 0 ? "+" : "") << oct << "  ";
                s << juce::String (f * std::pow (2.0, oct), 2) << " Hz  (" << (cents >= 0 ? "+" : "") << juce::String (cents, 1) << " c)";
            }
            else s << "unmapped";
            noteInfoLabel.setText (s, juce::dontSendNotification);
        }
    }
}

// ============================================================================
void SFTunePlayerEditor::paint (juce::Graphics& g)
{
    g.fillAll (Colours::bg);

    g.setColour (Colours::accent);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("SF Tune Player", getLocalBounds().reduced (12, 8).removeFromTop (28), juce::Justification::centredLeft);

    drawPanel (g, libPanel, "LIBRARY");
    drawPanel (g, slotPanel, "");
    drawPanel (g, envPanel, proc.getNumLayers() > 1 ? "AMP ENVELOPE  (all layers)" : "AMP ENVELOPE");
    drawPanel (g, playPanel, proc.getNumLayers() > 1 ? "PLAY MODE / PORTAMENTO  (all layers)" : "PLAY MODE / PORTAMENTO");
    drawPanel (g, arpPanel, "ARPEGGIATOR");
    drawPanel (g, outPanel, "OUTPUT / TUNING");

    if (libPanel.getHeight() > 0)
    {
        // separator above presets
        g.setColour (Colours::bg);
        g.fillRect (libPanel.getX() + 10, presetHeader.getY() - 5, libPanel.getWidth() - 20, 1);
    }

    if (dragHover)
    {
        g.setColour (Colours::accent.withAlpha (0.15f));
        g.fillRect (getLocalBounds());
        g.setColour (Colours::accent);
        g.drawRect (getLocalBounds(), 3);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("Drop a folder, SF2 / SFZ, or SCL / KBM / TUN", getLocalBounds(), juce::Justification::centred);
    }
}

void SFTunePlayerEditor::resized()
{
    auto area = getLocalBounds().reduced (12, 8);

    // title row
    auto titleRow = area.removeFromTop (28);
    titleRow.removeFromLeft (160);
    undoButton.setBounds (titleRow.removeFromLeft (56).reduced (0, 2));
    titleRow.removeFromLeft (4);
    redoButton.setBounds (titleRow.removeFromLeft (56).reduced (0, 2));
    titleRow.removeFromLeft (8);
    updateButton.setBounds (titleRow.removeFromRight (110).reduced (0, 2));
    titleRow.removeFromRight (6);
    versionLabel.setBounds (titleRow.removeFromRight (250));
    noteInfoLabel.setBounds (titleRow);
    area.removeFromTop (8);

    keyboard.setBounds (area.removeFromBottom (92));
    area.removeFromBottom (8);

    // ---- left: library ----
    libPanel = area.removeFromLeft (juce::jlimit (300, 460, getWidth() * 34 / 100));
    {
        auto r = libPanel.reduced (10, 8);
        r.removeFromTop (22);
        auto row = r.removeFromTop (28);
        folderButton.setBounds (row.removeFromLeft (row.getWidth() * 45 / 100));
        row.removeFromLeft (6);
        rescanButton.setBounds (row.removeFromLeft (row.getWidth() * 40 / 100));
        row.removeFromLeft (6);
        openFileButton.setBounds (row);
        r.removeFromTop (4);
        folderLabel.setBounds (r.removeFromTop (20));
        r.removeFromTop (2);
        searchBox.setBounds (r.removeFromTop (28));
        r.removeFromTop (2);
        auto toggles = r.removeFromTop (24);
        favOnlyToggle.setBounds (toggles.removeFromLeft (toggles.getWidth() * 42 / 100));
        previewToggle.setBounds (toggles);
        r.removeFromTop (4);

        auto presetArea = r.removeFromBottom (juce::jlimit (120, 240, r.getHeight() * 35 / 100));
        auto nav = r.removeFromBottom (28);
        r.removeFromBottom (4);
        libraryList.setBounds (r);
        prevButton.setBounds (nav.removeFromLeft (64));
        nav.removeFromLeft (4);
        nextButton.setBounds (nav.removeFromLeft (64));
        randomFileButton.setBounds (nav.removeFromRight (76));
        countLabel.setBounds (nav);

        presetArea.removeFromTop (10);
        auto presetRow = presetArea.removeFromTop (22);
        presetFavOnlyToggle.setBounds (presetRow.removeFromRight (130));
        presetRow.removeFromRight (4);
        randomPresetButton.setBounds (presetRow.removeFromRight (72));
        presetHeader.setBounds (presetRow);
        presetArea.removeFromTop (2);
        presetList.setBounds (presetArea);
    }
    area.removeFromLeft (10);

    // ---- right ----
    auto right = area;
    soundLabel.setBounds (right.removeFromTop (26));
    right.removeFromTop (4);
    auto tunRow = right.removeFromTop (28);
    loadTuningButton.setBounds (tunRow.removeFromLeft (180));
    tunRow.removeFromLeft (6);
    resetTuningButton.setBounds (tunRow.removeFromLeft (64));
    for (int i = octaveButtons.size(); --i >= 0;) octaveButtons[i]->setBounds (tunRow.removeFromRight (36));
    octaveLabel.setBounds (tunRow.removeFromRight (58));
    tunRow.removeFromLeft (10);
    tuningLabel.setBounds (tunRow);
    right.removeFromTop (8);

    {
        auto r = right.removeFromTop (34);
        const int w = r.getWidth() / layerChips.size();
        for (auto* c : layerChips) c->setBounds (r.removeFromLeft (w).withTrimmedRight (6));
        right.removeFromTop (8);
        refreshLayers();
    }

    slotPanel = right.removeFromTop (138);
    {
        auto r = slotPanel.reduced (10, 6);
        const int rowH = (r.getHeight() - 4) / 2;
        auto single = r.removeFromTop (rowH);
        r.removeFromTop (4);
        auto layered = r;
        slotHeader.setBounds (single.removeFromTop (18));
        layerSlotHeader.setBounds (layered.removeFromTop (18));
        const int w = r.getWidth() / GlobalSettings::numSlots;
        for (int i = 0; i < slotButtons.size(); ++i)
            slotButtons[i]->setBounds ((i < GlobalSettings::firstLayerSlot ? single : layered).removeFromLeft (w).reduced (2, 1));
    }
    right.removeFromTop (8);

    statusLabel.setBounds (right.removeFromBottom (22));
    right.removeFromBottom (6);

    const int panelH = (right.getHeight() - 8) * 53 / 100;
    auto top = right.removeFromTop (panelH);
    right.removeFromTop (8);
    auto bottom = right;

    envPanel  = top.removeFromLeft (top.getWidth() / 2 - 4);
    top.removeFromLeft (8);
    playPanel = top;
    arpPanel  = bottom.removeFromLeft (bottom.getWidth() / 2 - 4);
    bottom.removeFromLeft (8);
    outPanel  = bottom;

    auto place = [] (juce::Rectangle<int> r, std::initializer_list<Knob*> ks)
    {
        const int w = r.getWidth() / (int) ks.size();
        for (auto* k : ks)
        {
            auto cell = r.removeFromLeft (w);
            k->label.setBounds (cell.removeFromTop (18));
            k->slider.setBounds (cell);
        }
    };

    {
        auto r = envPanel.reduced (10, 8);
        r.removeFromTop (20);
        fileEnvToggle.setBounds (r.removeFromBottom (24));
        place (r, { &attack, &decay, &sustain, &release });
    }
    {
        auto r = playPanel.reduced (10, 8);
        r.removeFromTop (20);
        auto knobs = r.removeFromLeft (r.getWidth() * 48 / 100);
        place (knobs, { &voices, &glide });
        r.removeFromLeft (8);
        r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 140));
        glideModeLabel.setBounds (r.removeFromTop (18));
        glideModeBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        glideCurveLabel.setBounds (r.removeFromTop (18));
        glideCurveBox.setBounds (r.removeFromTop (26));
        r.removeFromTop (8);
        perOctaveToggle.setBounds (r.removeFromTop (24));
    }
    {
        auto r = arpPanel.reduced (10, 8);
        arpToggle.setBounds (r.removeFromTop (22).removeFromRight (56));
        place (r.removeFromRight (juce::jmin (110, r.getWidth() / 3)), { &arpLength });
        r.removeFromRight (8);
        const int rowH = juce::jmin (28, r.getHeight() / 3);
        for (auto [l, cb] : { std::pair<juce::Label*, juce::ComboBox*> { &arpModeLabel, &arpModeBox }, { &arpRateLabel, &arpRateBox }, { &arpOctavesLabel, &arpOctavesBox } })
        {
            auto row = r.removeFromTop (rowH).withTrimmedBottom (4);
            l->setBounds (row.removeFromLeft (58));
            cb->setBounds (row);
        }
        r.removeFromTop (4);
        arpView.setVisible (r.getHeight() >= 30);
        arpView.setBounds (r);
    }
    {
        auto r = outPanel.reduced (10, 8);
        r.removeFromTop (20);
        place (r, { &gain, &bend, &baseNote, &baseFreq });
    }
}

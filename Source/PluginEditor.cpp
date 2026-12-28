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
    const juce::Colour layers   { 0xffa98ee6 };     // everything about presets of all layers together
}

static juce::Colour kindColour (bool layered) { return layered ? Colours::layers : Colours::accent; }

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
    slotHeader.setText ("SINGLE PRESETS   -   one sound   (drag onto a folder  /  right-click = more)", juce::dontSendNotification);
    layerSlotHeader.setText ("LAYER PRESETS   -   all layers together", juce::dontSendNotification);
    for (auto* l : { &slotHeader, &layerSlotHeader })
    {
        const auto headerColour = kindColour (l == &layerSlotHeader);
        addAndMakeVisible (*l);
        l->setFont (juce::FontOptions (11.5f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, headerColour);
        l->setMinimumHorizontalScale (0.5f);
    }
    for (int i = 0; i < 2 * slotsPerRow; ++i)
    {
        auto* b = slotButtons.add (new SlotButton());
        const bool layered = i >= slotsPerRow;
        addAndMakeVisible (b);
        wireSlotButton (*b);
        b->onClick = [this, b, layered]
        {
            if (b->dragged) return;
            if (b->slot >= 0) slotClicked (b->slot); else saveNewSlot (layered, folderTabs.selected);
        };
        b->onWheel = [this, layered] (int d) { turnPage (layered, d); return true; };
    }
    for (int kind = 0; kind < 2; ++kind)
    {
        for (int next = 0; next < 2; ++next)
        {
            auto& b = pageButtons[kind][next];
            b.setButtonText (next == 1 ? ">" : "<");
            b.onClick = [this, kind, next] { turnPage (kind == 1, next == 1 ? 1 : -1); };
            addChildComponent (b);
        }
        addChildComponent (pageLabels[kind]);
        pageLabels[kind].setJustificationType (juce::Justification::centred);
        pageLabels[kind].setFont (juce::FontOptions (11.5f));
        pageLabels[kind].setColour (juce::Label::textColourId, Colours::dim);
    }
    addAndMakeVisible (folderTabs);
    folderTabs.setTooltip ("Folders for your presets. New presets go into the folder shown here. Right-click: rename / delete.");
    folderTabs.onSelect = [this] (const juce::String& name) { showFolder (name); };
    folderTabs.onMenu   = [this] (const juce::String& name) { folderMenu (name); };
    folderTabs.onDrop   = [this] (const juce::String& name, int slot) { moveToFolder (slot, name); };
    folderTabs.selected = proc.settings->getShownFolder();
    addAndMakeVisible (newFolderButton);
    newFolderButton.onClick = [this] { newFolder(); };
    addAndMakeVisible (organizeButton);
    organizeButton.setTooltip ("Sort your presets into folders by dragging them");
    organizeButton.onClick = [this] { organizer.setVisible (true); organizer.toFront (false); refreshOrganizer(); };
    addChildComponent (organizer);
    organizer.close.onClick = [this] { organizer.setVisible (false); };
    auto openFolder = [this] { const int i = organizer.grid.selected - FolderGrid::firstFolder; return i >= 0 ? organizer.grid.folders[i] : juce::String(); };
    organizer.saveSingle.onClick = [this, openFolder] { saveNewSlot (false, openFolder()); };
    organizer.saveLayers.onClick = [this, openFolder] { saveNewSlot (true, openFolder()); };
    organizer.grid.onMenu = [this] (const juce::String& name) { folderMenu (name); };
    organizer.grid.onSelect = [this] (int tile)
    {
        if (tile == organizer.grid.numTiles() - 1) { newFolder(); return; }
        organizer.grid.selected = tile;
        organizer.cardView.setViewPosition (0, 0);
        refreshOrganizer();
    };
    organizer.grid.onDrop = [this] (int tile, int slot)
    {
        if (tile == organizer.grid.numTiles() - 1) newFolder (slot);
        else if (tile != FolderGrid::all) moveToFolder (slot, tile == FolderGrid::unsorted ? juce::String() : organizer.grid.folders[tile - FolderGrid::firstFolder]);
    };
    addAndMakeVisible (slotFavOnlyToggle);
    slotFavOnlyToggle.setColour (juce::ToggleButton::textColourId, Colours::text);
    slotFavOnlyToggle.setColour (juce::ToggleButton::tickColourId, Colours::accent2);
    slotFavOnlyToggle.onClick = [this] { slotPage[0] = slotPage[1] = 0; refreshSlots(); };
    addAndMakeVisible (slotSearch);
    slotSearch.setTextToShowWhenEmpty ("Search presets", Colours::dim);
    slotSearch.setTooltip ("Looks in all folders");
    slotSearch.onTextChange = [this] { slotPage[0] = slotPage[1] = 0; refreshSlots(); };
    slotSearch.onNavKey = [this] (const juce::KeyPress& k)
    {
        if (slotSearch.isEmpty() && keyPressed (k)) return true;
        if (k == juce::KeyPress::escapeKey) { slotSearch.clear(); refreshSlots(); return true; }
        return false;
    };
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

    for (auto* b : { &undoButton, &redoButton, &stopButton }) addAndMakeVisible (*b);
    stopButton.setTooltip ("Silences every note at once, should one ever hang");
    stopButton.onClick = [this] { proc.stopAllNotes(); };
    undoButton.setTooltip ("Ctrl+Z");
    redoButton.setTooltip ("Ctrl+Y or Ctrl+Shift+Z");
    undoButton.onClick = [this] { proc.undo(); };
    redoButton.onClick = [this] { proc.redo(); };

    // ---- sound / tuning ----
    for (auto* b : { &loadTuningButton, &resetTuningButton }) addAndMakeVisible (*b);
    loadTuningButton.setTooltip ("Load .scl, .tun or .kbm files; several at once if you like. They stay in the list on the left.");
    addAndMakeVisible (tuningBox);
    tuningBox.setTooltip ("Tuning. Every file loaded once stays in this list, in all projects.");
    tuningBox.setWantsKeyboardFocus (false);        // the arrow keys would step through "Load file..." and "Remove from this list"
    tuningBox.onChange = [this] { tuningChosen (tuningBox.getSelectedId()); };
    addAndMakeVisible (tuningLinkToggle);
    tuningLinkToggle.setColour (juce::ToggleButton::textColourId, Colours::text);
    tuningLinkToggle.setColour (juce::ToggleButton::tickColourId, Colours::accent2);
    tuningLinkToggle.setTooltip ("Gives all SF Tune Players in this project the same tuning: changing one changes all, and presets leave it alone. Switching it off frees only this player.");
    tuningLinkToggle.setClickingTogglesState (false);
    tuningLinkToggle.onClick = [this] { proc.setTuningLink (! proc.isTuningLinked()); refreshFromProcessor(); };
    loadTuningButton.onClick  = [this] { chooseFile (false); };
    resetTuningButton.onClick = [this] { proc.addTuningStep(); proc.resetTuning(); showMessage ("Tuning reset to 12-TET", false); };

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

    for (auto* l : { &soundLabel, &statusLabel, &noteInfoLabel })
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
    setupKnob (baseNote, "baseNote", "Base Key");
    setupKnob (baseFreq, "baseFreq", "Base Hz");
    setupKnob (a4,      "a4",      "A4 (Hz)");
    setupKnob (transpose, "transpose", "Transpose");
    setupKnob (detune,  "detune",  "Detune");
    transpose.slider.setTooltip ("In semitones, for this player only. Presets do not change it.");
    a4.slider.setTooltip ("Reference pitch: A = 440 Hz in the middle, 50 cents lower / higher at the ends. Double-click = 440. Presets do not change it.");
    detune.slider.setTooltip ("In cents, for this player only. Presets do not change it.");
    addAndMakeVisible (a4LinkToggle);
    a4LinkToggle.setColour (juce::ToggleButton::textColourId, Colours::text);
    a4LinkToggle.setColour (juce::ToggleButton::tickColourId, Colours::accent2);
    a4LinkToggle.setTooltip ("Locks A4 of all SF Tune Players in this project together: moving one moves all. Switching it off frees only this player.");
    a4LinkToggle.setClickingTogglesState (false);
    a4LinkToggle.onClick = [this] { proc.setA4Link (! proc.isA4Linked()); };
    a4LinkAttachment = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter ("a4Link"), [this] (float v)
                                                                    { a4LinkToggle.setToggleState (v > 0.5f, juce::dontSendNotification); });
    a4LinkAttachment->sendInitialUpdate();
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

    for (auto* t : { &fileEnvToggle, &perOctaveToggle, &envLockToggle, &arpLockToggle, &voicesLockToggle, &octaveLockToggle })
    {
        addAndMakeVisible (*t);
        t->setColour (juce::ToggleButton::textColourId, Colours::text);
        t->setColour (juce::ToggleButton::tickColourId, Colours::accent);
    }
    fileEnvAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "useFileEnv", fileEnvToggle);
    envLockAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "envLock", envLockToggle);
    arpLockAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "arpLock", arpLockToggle);
    for (auto* t : { &envLockToggle, &arpLockToggle, &voicesLockToggle, &octaveLockToggle }) t->setColour (juce::ToggleButton::tickColourId, Colours::accent2);
    arpLockToggle.setTooltip ("While on, choosing a preset leaves the arpeggiator as it is. Everything in this panel still works.");
    voicesLockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "voicesLock", voicesLockToggle);
    octaveLockAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "octaveLock", octaveLockToggle);
    octaveLockToggle.setTooltip ("While on, choosing a single or layer preset leaves the octave as it is. The buttons still work.");
    voicesLockToggle.setTooltip ("While on, choosing a single or layer preset leaves Max Voices as it is. The knob still works.");
    envLockToggle.setTooltip ("While on, choosing a single or layer preset leaves the envelope as it is. The knobs still work.");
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
    keyboard.focusLost (juce::Component::focusChangedDirectly);     // releases keys that are down on it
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
    k.label.setBorderSize ({ 1, 1, 1, 1 });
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
        if (d.isDirectory()) { proc.chooseBrowseFolder (d); searchBox.clear(); searchBox.grabKeyboardFocus(); }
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
    const auto lastTuning = proc.settings->getTuningBrowseFolder();
    auto start = ! soundfont && lastTuning.isDirectory()  ? lastTuning
               : proc.getBrowseFolder().isDirectory()        ? proc.getBrowseFolder()
                                                             : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    chooser = std::make_unique<juce::FileChooser> (soundfont ? "Open SoundFont" : "Load Tuning", start,
                                                   soundfont ? "*.sf2;*.sfz" : "*.scl;*.kbm;*.tun");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | (soundfont ? 0 : (int) juce::FileBrowserComponent::canSelectMultipleItems),
                          [this, soundfont] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResults()[0];
        if (f == juce::File()) return;
        if (soundfont) { proc.addUndoStep(); proc.loadSoundFileAsync (f); return; }
        proc.settings->setTuningBrowseFolder (f.getParentDirectory());
        loadTunings (fc.getResults());
    });
}

// All of them go into the list, the last one is used (a .kbm together with its .scl).
void SFTunePlayerEditor::loadTunings (const juce::Array<juce::File>& files)
{
    proc.addTuningStep();
    juce::String msg, failed;
    for (const bool mappings : { false, true })
        for (auto& f : files)
            if (f.hasFileExtension ("kbm") == mappings && ! proc.loadTuningFile (f, msg)) failed = f.getFileName() + ": " + msg;
    showMessage (failed.isNotEmpty() ? failed : msg, failed.isNotEmpty());
    refreshFromProcessor();
}

namespace TuningMenu { enum { equal = 1, load = 2, first = 100, forget = 100000 }; }

void SFTunePlayerEditor::refreshTuningBox()
{
    const auto& files = proc.settings->getTunings();
    const auto current = proc.getTuningFile();
    tuningBox.clear (juce::dontSendNotification);
    tuningBox.addItem ("12-TET", TuningMenu::equal);
    if (! files.isEmpty()) tuningBox.addSeparator();
    int selected = current == juce::File() ? (int) TuningMenu::equal : 0;
    juce::PopupMenu forget;
    for (int i = 0; i < files.size(); ++i)
    {
        const juce::File f (files[i]);
        tuningBox.addItem (f.getFileName(), TuningMenu::first + i);
        forget.addItem (TuningMenu::forget + i, f.getFileName());
        if (f == current) selected = TuningMenu::first + i;
        else if (selected == 0 && f.getFileName() == current.getFileName()) selected = TuningMenu::first + i;
    }
    tuningBox.addSeparator();
    tuningBox.addItem ("Load file...", TuningMenu::load);
    if (! files.isEmpty()) tuningBox.getRootMenu()->addSubMenu ("Remove from this list", forget);
    tuningBox.setTextWhenNothingSelected (proc.getTuningName());
    tuningBox.setSelectedId (selected, juce::dontSendNotification);
}

void SFTunePlayerEditor::tuningChosen (int id)
{
    const auto files = proc.settings->getTunings();
    if (id == TuningMenu::equal) resetTuningButton.onClick();
    else if (id == TuningMenu::load) chooseFile (false);
    else if (id >= TuningMenu::forget) proc.settings->forgetTuning (files[id - TuningMenu::forget]);
    else if (id >= TuningMenu::first) { loadTunings ({ juce::File (files[id - TuningMenu::first]) }); return; }
    refreshTuningBox();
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
        if (f.isDirectory())                     { proc.chooseBrowseFolder (f); return; }
        if (f.hasFileExtension ("sf2;sfz"))      { proc.addUndoStep(); proc.loadSoundFileAsync (f); return; }
        if (f.hasFileExtension ("scl;kbm;tun"))
        {
            juce::Array<juce::File> tunings;
            for (auto& p : files) if (juce::File (p).hasFileExtension ("scl;kbm;tun")) tunings.add (juce::File (p));
            loadTunings (tunings);
            return;
        }
    }
}

void SFTunePlayerEditor::SlotButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const bool used = slot >= 0;
    const auto colour = kindColour (layered);
    auto r = getLocalBounds().toFloat().reduced (0.5f);

    // layer presets look like a stack of cards
    if (layered)
    {
        for (int i = 2; i > 0; --i)
        {
            g.setColour (colour.withMultipliedBrightness (i == 2 ? 0.4f : 0.6f).withMultipliedAlpha (used ? 1.0f : 0.5f));
            g.fillRoundedRectangle (r.withTrimmedLeft (3.0f * (float) i).withTrimmedRight (3.0f * (float) i).withTrimmedBottom (2.5f * (float) (2 - i)), 4.0f);
        }
        r = r.withTrimmedBottom (5.0f);
    }

    juce::Colour fill = used ? Colours::panelHi.interpolatedWith (colour, active ? 0.55f : layered ? 0.24f : 0.06f) : Colours::bg;
    if (over) fill = fill.brighter (0.12f);
    if (down) fill = fill.brighter (0.25f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 5.0f);
    auto inner = r.toNearestInt().reduced (7, layered ? 2 : 3);
    if (! used)
    {
        g.setColour (colour.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (colour);
        g.setFont (juce::FontOptions (12.5f));
        g.drawFittedText (layered ? "+ save layers" : "+ save sound", inner, juce::Justification::centred, 2, 0.8f);
        return;
    }
    if (active)
    {
        g.setColour (colour.brighter (0.4f));
        g.drawRoundedRectangle (r.reduced (0.75f), 5.0f, 1.5f);
    }
    auto top = inner.removeFromTop (13);
    drawStar (g, starArea().withSizeKeepingCentre (13, 13).toFloat(), starred);
    top.removeFromRight (16);
    g.setColour (active ? Colours::text : colour);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawText (juce::String (number), top.removeFromLeft (number > 9 ? 17 : 11), juce::Justification::topLeft);
    g.setColour (active ? Colours::text.withAlpha (0.7f) : Colours::dim);
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (folder, top, juce::Justification::topLeft, true);
    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawFittedText (name, inner, juce::Justification::centredLeft, 2, 0.8f);
}

// ============================================================================
std::vector<juce::Rectangle<float>> SFTunePlayerEditor::FolderTabs::layout() const
{
    std::vector<juce::Rectangle<float>> tabs;
    const juce::Font font (juce::FontOptions (12.5f, juce::Font::bold));
    float x = 0.0f;
    for (int i = 0; i <= folders.size(); ++i)
    {
        const auto text = (i == 0 ? juce::String ("All") : folders[i - 1]) + "  " + juce::String (counts[i]);
        const float w = juce::jlimit (40.0f, 180.0f, juce::GlyphArrangement::getStringWidth (font, text) + 20.0f);
        tabs.push_back ({ x, 0.0f, w, (float) getHeight() });
        x += w + 4.0f;
    }
    return tabs;
}

void SFTunePlayerEditor::FolderTabs::scrollTo (float to)
{
    scroll = juce::jlimit (0.0f, juce::jmax (0.0f, layout().back().getRight() - (float) getWidth()), to);
    repaint();
}

void SFTunePlayerEditor::FolderTabs::showSelected()
{
    const auto tab = layout()[(size_t) (selected.isEmpty() ? 0 : folders.indexOf (selected) + 1)];
    float to = scroll;
    if (tab.getRight() - to > (float) getWidth()) to = tab.getRight() - (float) getWidth();
    if (tab.getX() < to) to = tab.getX();
    scrollTo (to);
}

void SFTunePlayerEditor::FolderTabs::paint (juce::Graphics& g)
{
    const auto tabs = layout();
    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        const auto r = tabs[(size_t) i].translated (-scroll, 0.0f);
        const auto name = i == 0 ? juce::String() : folders[i - 1];
        const bool on = name == selected;
        g.setColour (on ? Colours::accent.darker (0.35f) : Colours::panelHi);
        g.fillRoundedRectangle (r, 4.0f);
        if (i == dropTab) { g.setColour (Colours::accent2); g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f); }
        auto text = r.reduced (9.0f, 0.0f);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (on ? Colours::text.withAlpha (0.7f) : Colours::dim);
        const juce::String count (counts[i]);
        g.drawText (count, text.removeFromRight ((float) count.length() * 7.0f + 1.0f), juce::Justification::centredRight, false);
        g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.setColour (Colours::text);
        g.drawText (i == 0 ? juce::String ("All") : name, text, juce::Justification::centredLeft, true);
    }
    // more tabs to this side
    const float hidden = tabs.back().getRight() - (float) getWidth() - scroll;
    auto shade = [&] (juce::Rectangle<float> r, bool left)
    {
        g.setGradientFill (juce::ColourGradient::horizontal (left ? Colours::panel : Colours::panel.withAlpha (0.0f), r.getX(), left ? Colours::panel.withAlpha (0.0f) : Colours::panel, r.getRight()));
        g.fillRect (r);
    };
    if (scroll > 0.5f) shade (getLocalBounds().toFloat().removeFromLeft (28.0f), true);
    if (hidden > 0.5f) shade (getLocalBounds().toFloat().removeFromRight (28.0f), false);
}

int SFTunePlayerEditor::FolderTabs::tabAt (juce::Point<float> p) const
{
    const auto tabs = layout();
    for (int i = 0; i < (int) tabs.size(); ++i)
        if (tabs[(size_t) i].contains (p.translated (scroll, 0.0f))) return i;
    return -1;
}

void SFTunePlayerEditor::FolderTabs::mouseDown (const juce::MouseEvent& e)
{
    const int i = tabAt (e.position);
    if (i < 0) return;
    if (! e.mods.isPopupMenu()) onSelect (i == 0 ? juce::String() : folders[i - 1]);
    else if (i > 0) onMenu (folders[i - 1]);
}

void SFTunePlayerEditor::FolderTabs::itemDragMove (const SourceDetails& d)
{
    if (d.localPosition.x < 20) scrollTo (scroll - 12.0f);
    if (d.localPosition.x > getWidth() - 20) scrollTo (scroll + 12.0f);
    const int i = tabAt (d.localPosition.toFloat());
    dropTab = i > 0 ? i : -1;               // "All" is not a folder
    repaint();
}

void SFTunePlayerEditor::FolderTabs::itemDropped (const SourceDetails& d)
{
    dropTab = -1;
    repaint();
    if (const int i = tabAt (d.localPosition.toFloat()); i > 0) onDrop (folders[i - 1], draggedSlot (d.description));
}

void SFTunePlayerEditor::FolderTabs::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    scrollTo (scroll - (std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * 250.0f);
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

// ============================================================================
//  Organizer
// ============================================================================
static constexpr int folderTileHeight = 44, cardHeight = 50, minCardWidth = 116;

juce::Rectangle<int> SFTunePlayerEditor::FolderGrid::tile (int index) const
{
    const int columns = juce::jmax (1, getWidth() / 140), w = getWidth() / columns;
    return juce::Rectangle<int> ((index % columns) * w, (index / columns) * folderTileHeight, w, folderTileHeight).reduced (3);
}

int SFTunePlayerEditor::FolderGrid::heightFor (int width) const
{
    const int columns = juce::jmax (1, width / 140);
    return ((numTiles() + columns - 1) / columns) * folderTileHeight;
}

int SFTunePlayerEditor::FolderGrid::tileAt (juce::Point<int> p) const
{
    for (int i = 0; i < numTiles(); ++i) if (tile (i).contains (p)) return i;
    return -1;
}

void SFTunePlayerEditor::FolderGrid::paint (juce::Graphics& g)
{
    for (int i = 0; i < numTiles(); ++i)
    {
        const auto r = tile (i).toFloat();
        const bool adds = i == numTiles() - 1;
        if (adds)
        {
            g.setColour (Colours::dim.withAlpha (0.5f));
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        }
        else
        {
            g.setColour (i == selected ? Colours::accent.darker (0.35f) : Colours::panelHi);
            g.fillRoundedRectangle (r, 5.0f);
        }
        if (i == hover)
        {
            g.setColour (Colours::accent2.withAlpha (0.18f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (Colours::accent2);
            g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f);
        }
        auto text = r.reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (12.0f));
        if (! adds)
        {
            g.setColour (i == selected ? Colours::text.withAlpha (0.7f) : Colours::dim);
            g.drawText (juce::String (counts[i]), text.removeFromRight (26.0f), juce::Justification::centredRight, false);
        }
        g.setColour (adds ? Colours::dim : Colours::text);
        g.setFont (juce::FontOptions (13.5f, i >= firstFolder && ! adds ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (adds ? "+ New folder" : i == all ? "All" : i == unsorted ? "Unsorted" : folders[i - firstFolder],
                          text.toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
    }
}

void SFTunePlayerEditor::FolderGrid::mouseDown (const juce::MouseEvent& e)
{
    const int i = tileAt (e.getPosition());
    if (i < 0) return;
    if (! e.mods.isPopupMenu()) onSelect (i);
    else if (i >= firstFolder && i < numTiles() - 1) onMenu (folders[i - firstFolder]);
}

void SFTunePlayerEditor::FolderGrid::itemDragMove (const SourceDetails& d)
{
    const int i = tileAt (d.localPosition);
    hover = i == all ? -1 : i;
    repaint();
    if (auto* view = findParentComponentOfClass<juce::Viewport>())
    {
        const auto p = view->getLocalPoint (this, d.localPosition);
        view->autoScroll (p.x, p.y, 24, 8);
    }
}

void SFTunePlayerEditor::FolderGrid::itemDropped (const SourceDetails& d)
{
    hover = -1;
    repaint();
    if (const int i = tileAt (d.localPosition); i >= 0) onDrop (i, draggedSlot (d.description));
}

SFTunePlayerEditor::Organizer::Organizer()
{
    for (auto* b : { &saveSingle, &saveLayers, &close }) addAndMakeVisible (*b);
    saveSingle.setColour (juce::TextButton::textColourOffId, kindColour (false));
    saveLayers.setColour (juce::TextButton::textColourOffId, kindColour (true));
    saveSingle.setTooltip ("One tap: the selected sound goes into the folder that is open here");
    saveLayers.setTooltip ("One tap: all layers together go into the folder that is open here");
    gridView.setViewedComponent (&grid, false);
    cardView.setViewedComponent (&cards, false);
    for (auto* v : { &gridView, &cardView })
    {
        addAndMakeVisible (*v);
        v->setScrollBarsShown (true, false);
        v->setScrollBarThickness (8);
    }
}

void SFTunePlayerEditor::Organizer::layoutCards()
{
    const int gridW = gridView.getMaximumVisibleWidth();
    grid.setSize (gridW, juce::jmax (grid.heightFor (gridW), gridView.getMaximumVisibleHeight()));
    const int w = cardView.getWidth() - 10, columns = juce::jmax (1, w / minCardWidth), cardW = w / columns;
    cards.setSize (w, juce::jmax (1, (numCards + columns - 1) / columns * cardHeight));
    for (int i = 0; i < cardButtons.size(); ++i)
    {
        cardButtons[i]->setVisible (i < numCards);
        cardButtons[i]->setBounds (juce::Rectangle<int> ((i % columns) * cardW, (i / columns) * cardHeight, cardW, cardHeight).reduced (2));
    }
}

void SFTunePlayerEditor::Organizer::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (26);
    close.setBounds (top.removeFromRight (64));
    top.removeFromRight (6);
    saveLayers.setBounds (top.removeFromRight (128));
    top.removeFromRight (6);
    saveSingle.setBounds (top.removeFromRight (136));
    r.removeFromTop (28);
    gridView.setBounds (r.removeFromLeft (r.getWidth() * 44 / 100));
    r.removeFromLeft (12);
    cardView.setBounds (r);
    layoutCards();
}

void SFTunePlayerEditor::Organizer::paint (juce::Graphics& g)
{
    g.setColour (Colours::bg);
    g.fillAll();
    g.setColour (Colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
    g.setColour (Colours::accent);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 7.0f, 1.0f);
    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("Organize presets", 14, 8, 200, 26, juce::Justification::centredLeft);
    g.setColour (Colours::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("FOLDERS", gridView.getX() + 4, gridView.getY() - 22, gridView.getWidth(), 18, juce::Justification::centredLeft);
    g.drawText (numCards > 0 ? "Drag a preset onto a folder" : "Nothing in here yet", cardView.getX() + 4, cardView.getY() - 22, cardView.getWidth(), 18, juce::Justification::centredLeft);
}

void SFTunePlayerEditor::wireSlotButton (SlotButton& b)
{
    b.onRightClick = [this, &b] { slotMenu (b.slot); };
    b.onStar = [this, &b] { proc.changeSettings ([&] { proc.settings->toggleSlotFavourite (b.slot); }); refreshSlots(); };
}

void SFTunePlayerEditor::refreshOrganizer()
{
    if (! organizer.isVisible()) return;
    auto& st = *proc.settings;
    auto& grid = organizer.grid;
    const auto open = grid.selected >= FolderGrid::firstFolder ? grid.folders[grid.selected - FolderGrid::firstFolder] : juce::String();
    grid.folders = st.getPresetFolders();
    if (grid.selected >= FolderGrid::firstFolder)               // the list may have changed around the open folder
        grid.selected = grid.folders.contains (open) ? FolderGrid::firstFolder + grid.folders.indexOf (open) : (int) FolderGrid::unsorted;

    grid.counts.clearQuick();
    grid.counts.insertMultiple (0, 0, FolderGrid::firstFolder + grid.folders.size());
    int n = 0;
    for (int slot : st.usedSlots())
    {
        const auto folder = st.getSlotFolder (slot);
        const int tile = folder.isEmpty() ? (int) FolderGrid::unsorted : FolderGrid::firstFolder + grid.folders.indexOf (folder);
        ++grid.counts.getReference (FolderGrid::all);
        ++grid.counts.getReference (tile);
        if (grid.selected != FolderGrid::all && grid.selected != tile) continue;

        if (n == organizer.cardButtons.size())
        {
            auto* added = organizer.cardButtons.add (new SlotButton());
            organizer.cards.addChildComponent (added);
            wireSlotButton (*added);
            added->onClick = [this, added] { if (! added->dragged) slotClicked (added->slot); };
        }
        auto* b = organizer.cardButtons[n++];
        b->slot = slot;
        b->number = n;
        b->name = st.getSlotName (slot);
        b->starred = st.isSlotFavourite (slot);
        b->active = slot == activeSlot;
        b->layered = GlobalSettings::isLayerSlot (slot);
        b->folder = b->layered ? "layers" : "";
        if (grid.selected == FolderGrid::all && folder.isNotEmpty()) b->folder = folder;
        b->setTooltip (b->name + "  (drag onto a folder / right-click for more)");
        b->repaint();
    }
    organizer.numCards = n;
    organizer.layoutCards();
    grid.repaint();
    organizer.repaint();
}

void SFTunePlayerEditor::moveToFolder (int slot, const juce::String& folder)
{
    if (! proc.settings->slotUsed (slot)) return;
    proc.changeSettings ([&] { proc.settings->setSlotFolder (slot, folder); });
    showMessage (proc.settings->getSlotName (slot) + (folder.isEmpty() ? juce::String (" is no longer in a folder") : " moved to \"" + folder + "\""), false);
    refreshSlots();
}

void SFTunePlayerEditor::refreshSlots()
{
    auto& st = *proc.settings;
    folderTabs.folders = st.getPresetFolders();
    if (! folderTabs.folders.contains (folderTabs.selected)) folderTabs.selected = {};
    const auto shown = folderTabs.selected;

    juce::StringArray words;
    words.addTokens (slotSearch.getText().toLowerCase(), " ", "");
    words.removeEmptyStrings();
    const bool favouritesOnly = slotFavOnlyToggle.getToggleState(), filtering = favouritesOnly || ! words.isEmpty();

    folderTabs.counts.clearQuick();
    folderTabs.counts.insertMultiple (0, 0, folderTabs.folders.size() + 1);
    std::vector<int> visible[2];
    for (int slot : st.usedSlots())
    {
        const auto folder = st.getSlotFolder (slot);
        ++folderTabs.counts.getReference (0);
        if (const int f = folderTabs.folders.indexOf (folder); f >= 0) ++folderTabs.counts.getReference (f + 1);

        if (favouritesOnly && ! st.isSlotFavourite (slot)) continue;
        if (words.isEmpty() && shown.isNotEmpty() && folder != shown) continue;     // a search looks in all folders
        const auto text = (st.getSlotName (slot) + " " + folder).toLowerCase();
        bool match = true;
        for (auto& word : words) match = match && text.contains (word);
        if (match) visible[GlobalSettings::isLayerSlot (slot) ? 1 : 0].push_back (slot);
    }
    folderTabs.scrollTo (folderTabs.scroll);

    for (int kind = 0; kind < 2; ++kind)
    {
        const int count = (int) visible[kind].size();
        slotPages[kind] = juce::jmax (1, (count + (filtering ? 0 : 1) + slotsPerRow - 1) / slotsPerRow);    // + 1: the save button
        slotPage[kind] = juce::jlimit (0, slotPages[kind] - 1, slotPage[kind]);
        for (int i = 0; i < slotsPerRow; ++i)
        {
            auto* b = slotButtons[kind * slotsPerRow + i];
            const int index = slotPage[kind] * slotsPerRow + i;
            b->setVisible (index < count || (index == count && ! filtering));
            b->slot = index < count ? visible[kind][(size_t) index] : -1;
            b->layered = kind == 1;
            b->number = index + 1;
            b->active = b->slot >= 0 && b->slot == activeSlot;
            if (b->slot >= 0)
            {
                b->name = st.getSlotName (b->slot);
                b->starred = st.isSlotFavourite (b->slot);
                const auto folder = st.getSlotFolder (b->slot);
                b->folder = folder == shown && words.isEmpty() ? juce::String() : folder;
                b->setTooltip (b->name + "  (right-click: move to a folder / rename / overwrite / delete)");
            }
            else b->setTooltip (juce::String (kind == 0 ? "Save the selected sound" : "Save all layers together") + (shown.isNotEmpty() ? " in \"" + shown + "\"" : juce::String()));
            b->repaint();
        }
        const bool paged = slotPages[kind] > 1;
        for (int next = 0; next < 2; ++next)
        {
            pageButtons[kind][next].setVisible (paged);
            pageButtons[kind][next].setEnabled (next == 1 ? slotPage[kind] < slotPages[kind] - 1 : slotPage[kind] > 0);
        }
        pageLabels[kind].setVisible (paged);
        pageLabels[kind].setText (juce::String (slotPage[kind] + 1) + " / " + juce::String (slotPages[kind]), juce::dontSendNotification);
    }
    refreshOrganizer();
}

void SFTunePlayerEditor::turnPage (bool layered, int delta)
{
    slotPage[layered ? 1 : 0] += delta;         // refreshSlots() keeps it in range
    refreshSlots();
}

void SFTunePlayerEditor::slotClicked (int slot)
{
    proc.addUndoStep();
    proc.recallQuickPreset (slot);
    activeSlot = slot;
    refreshSlots();
}

void SFTunePlayerEditor::saveNewSlot (bool layered, const juce::String& folder)
{
    bool anySound = false;
    for (int i = 0; i < proc.getNumLayers(); ++i)
        anySound = anySound || (proc.getLayerFile (i) != juce::File() && (layered || i == proc.getActiveLayer()));
    if (! anySound) { showMessage ("Pick a sound first, then save it", true); return; }

    const int slot = proc.settings->newSlot (layered);
    proc.changeSettings ([&]
    {
        proc.saveQuickPreset (slot);
        proc.settings->setSlotFolder (slot, folder);
    });
    activeSlot = slot;
    refreshSlots();
}

void SFTunePlayerEditor::slotMenu (int slot)
{
    auto& st = *proc.settings;
    const bool layered = GlobalSettings::isLayerSlot (slot);
    const auto folders = st.getPresetFolders();
    const auto current = st.getSlotFolder (slot);

    juce::PopupMenu move;
    move.addItem (100, "No folder", true, current.isEmpty());
    for (int i = 0; i < folders.size(); ++i) move.addItem (101 + i, folders[i], true, folders[i] == current);
    move.addSeparator();
    move.addItem (5, "New folder...");

    juce::PopupMenu m;
    m.addSectionHeader (st.getSlotName (slot));
    m.addItem (4, "Favorite", true, st.isSlotFavourite (slot));
    m.addSubMenu ("Move to folder", move);
    m.addSeparator();
    m.addItem (2, "Rename...");
    m.addItem (1, juce::String ("Overwrite with ") + (layered ? "all layers" : "the selected sound"));
    m.addItem (3, "Delete");
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(),
                     [safe = juce::Component::SafePointer<SFTunePlayerEditor> (this), slot, folders] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        if (! p.settings->slotUsed (slot)) return;          // deleted meanwhile in another window
        if (r == 1) { p.changeSettings ([&] { p.saveQuickPreset (slot); }); safe->activeSlot = slot; }
        if (r == 2) safe->askForText ("Rename preset", p.settings->getSlotName (slot), [&p, slot] (const juce::String& name)
                                      { if (name.isNotEmpty()) p.changeSettings ([&] { p.settings->renameSlot (slot, name); }); });
        if (r == 3) { p.changeSettings ([&] { p.settings->clearSlot (slot); }); if (safe->activeSlot == slot) safe->activeSlot = -1; }
        if (r == 4) p.changeSettings ([&] { p.settings->toggleSlotFavourite (slot); });
        if (r == 5) safe->newFolder (slot);
        if (r >= 100) p.changeSettings ([&] { p.settings->setSlotFolder (slot, r == 100 ? juce::String() : folders[r - 101]); });
        safe->refreshSlots();
    });
}

void SFTunePlayerEditor::showFolder (const juce::String& name)
{
    folderTabs.selected = name;
    proc.settings->setShownFolder (name);
    slotSearch.setText ({}, juce::dontSendNotification);
    slotPage[0] = slotPage[1] = 0;
    refreshSlots();
    folderTabs.showSelected();
}

void SFTunePlayerEditor::newFolder (int slotToMove)
{
    askForText ("New preset folder", {}, [this, slotToMove] (const juce::String& text)
    {
        const auto name = GlobalSettings::cleanFolderName (text);
        if (name.isEmpty()) return;
        proc.changeSettings ([&]
        {
            proc.settings->addPresetFolder (name);          // an existing folder of that name is used as it is
            if (slotToMove >= 0) proc.settings->setSlotFolder (slotToMove, name);
        });
        if (slotToMove < 0 && ! organizer.isVisible()) showFolder (name);      // while sorting, stay where the presets are
    });
}

void SFTunePlayerEditor::folderMenu (const juce::String& name)
{
    juce::PopupMenu m;
    m.addSectionHeader (name);
    m.addItem (1, "Rename...");
    m.addItem (2, "Delete folder (its presets stay under \"All\")");
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<SFTunePlayerEditor> (this), name] (int r)
    {
        if (safe == nullptr) return;
        auto& p = safe->proc;
        if (r == 1) safe->askForText ("Rename folder", name, [ed = safe.getComponent(), name] (const juce::String& text)
        {
            bool done = false;
            ed->proc.changeSettings ([&] { done = ed->proc.settings->renamePresetFolder (name, text); });
            const auto clean = GlobalSettings::cleanFolderName (text);
            auto& grid = ed->organizer.grid;
            if (done && ed->organizer.isVisible())
            {
                const int i = grid.folders.indexOf (name);
                const bool wasOpen = i >= 0 && grid.selected == FolderGrid::firstFolder + i;
                grid.folders = ed->proc.settings->getPresetFolders();
                if (wasOpen) grid.selected = FolderGrid::firstFolder + grid.folders.indexOf (clean);
                if (ed->folderTabs.selected == name) ed->folderTabs.selected = clean;
            }
            else if (done) ed->showFolder (clean);
            else if (text != name) ed->showMessage ("There is already a folder with that name", true);
        });
        if (r == 2) { p.changeSettings ([&] { p.settings->removePresetFolder (name); }); safe->refreshSlots(); }
    });
}

void SFTunePlayerEditor::askForText (const juce::String& title, const juce::String& initial, std::function<void (const juce::String&)> onOk)
{
    auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial);
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<SFTunePlayerEditor> (this), w, onOk] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) onOk (w->getTextEditorContents ("name").trim());
        safe->refreshSlots();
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
    if (! tuningBox.isPopupActive()) refreshTuningBox();
    tuningLinkToggle.setToggleState (proc.isTuningLinked(), juce::dontSendNotification);
    showMessage (proc.getStatus(), proc.statusIsError());

    const bool scl = proc.tuningUsesBaseNote();
    if (scl != baseNote.slider.isVisible())         // these two only mean something for a .scl
    {
        for (auto* k : { &baseNote, &baseFreq }) { k->slider.setVisible (scl); k->label.setVisible (scl); }
        resized();
        repaint();
    }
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
    const int oct = proc.getOctave(), semis = proc.getTranspose();
    const double offset = proc.getPitchOffset();
    if (n != shownNote || oct != shownOctave || semis != shownTranspose || std::abs (offset - shownOffset) > 1.0e-6)
    {
        shownNote = n;
        shownOctave = oct;
        shownTranspose = semis;
        shownOffset = offset;
        if (n >= 0)
        {
            const double f = proc.getKeyFrequency (n) * std::exp2 (offset / 12.0);
            juce::String s = juce::MidiMessage::getMidiNoteName (n, true, true, 4) + " (" + juce::String (n) + ")  ";
            if (f > 0.0)
            {
                const double cents = 1200.0 * std::log2 (f / (440.0 * std::pow (2.0, (n - 69) / 12.0)));
                if (oct != 0) s << "oct " << (oct > 0 ? "+" : "") << oct << "  ";
                if (semis != 0) s << "transpose " << (semis > 0 ? "+" : "") << semis << "  ";
                s << juce::String (f * std::exp2 (oct + semis / 12.0), 2) << " Hz  (" << (cents >= 0 ? "+" : "") << juce::String (cents, 1) << " c)";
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
    for (int kind = 0; kind < 2; ++kind)            // one band per kind of preset
    {
        const auto band = slotRows[kind].toFloat();
        g.setColour (kindColour (kind == 1).withAlpha (kind == 1 ? 0.13f : 0.07f));
        g.fillRoundedRectangle (band, 5.0f);
        g.setColour (kindColour (kind == 1));
        g.fillRoundedRectangle (band.withWidth (3.0f), 1.5f);
    }
    drawPanel (g, envPanel, proc.getNumLayers() > 1 ? "AMP ENVELOPE  (all layers)" : "AMP ENVELOPE");
    drawPanel (g, playPanel, proc.getNumLayers() > 1 ? "PLAY MODE  (all layers)" : "PLAY MODE");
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
    titleRow.removeFromLeft (4);
    stopButton.setBounds (titleRow.removeFromLeft (84).reduced (0, 2));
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
    auto soundRow = right.removeFromTop (26);
    octaveLockToggle.setBounds (soundRow.removeFromRight (110));
    tuningLinkToggle.setBounds (soundRow.removeFromRight (184));
    soundLabel.setBounds (soundRow);
    right.removeFromTop (4);
    auto tunRow = right.removeFromTop (28);
    for (int i = octaveButtons.size(); --i >= 0;) octaveButtons[i]->setBounds (tunRow.removeFromRight (36));
    octaveLabel.setBounds (tunRow.removeFromRight (58));
    tunRow.removeFromRight (4);
    resetTuningButton.setBounds (tunRow.removeFromRight (64));
    tunRow.removeFromRight (6);
    loadTuningButton.setBounds (tunRow.removeFromRight (64));
    tunRow.removeFromRight (6);
    tuningBox.setBounds (tunRow);
    right.removeFromTop (8);

    {
        auto r = right.removeFromTop (34);
        const int w = r.getWidth() / layerChips.size();
        for (auto* c : layerChips) c->setBounds (r.removeFromLeft (w).withTrimmedRight (6));
        right.removeFromTop (8);
        refreshLayers();
    }

    slotPanel = right.removeFromTop (178);
    {
        auto r = slotPanel.reduced (10, 6);
        auto bar = r.removeFromTop (24);
        r.removeFromTop (4);
        organizeButton.setBounds (bar.removeFromRight (78));
        bar.removeFromRight (6);
        slotSearch.setBounds (bar.removeFromRight (104));
        bar.removeFromRight (6);
        slotFavOnlyToggle.setBounds (bar.removeFromRight (122));
        bar.removeFromRight (4);
        newFolderButton.setBounds (bar.removeFromRight (68));
        bar.removeFromRight (6);
        folderTabs.setBounds (bar);
        folderTabs.scrollTo (folderTabs.scroll);
        const int singleH = (r.getHeight() - 7 - 5) / 2;
        auto single = r.removeFromTop (singleH);
        r.removeFromTop (7);
        auto layered = r;                       // 5 px taller: room for the stack under each card
        slotRows[0] = single;
        slotRows[1] = layered;
        for (auto* row : { &single, &layered }) *row = row->withTrimmedLeft (6).withTrimmedRight (2).withTrimmedBottom (3);
        for (int kind = 0; kind < 2; ++kind)
        {
            auto header = (kind == 0 ? single : layered).removeFromTop (18);
            pageButtons[kind][1].setBounds (header.removeFromRight (26).reduced (0, 1));
            pageLabels[kind].setBounds (header.removeFromRight (44));
            pageButtons[kind][0].setBounds (header.removeFromRight (26).reduced (0, 1));
            (kind == 0 ? slotHeader : layerSlotHeader).setBounds (header);
        }
        const int w = single.getWidth() / slotsPerRow;
        for (int i = 0; i < slotButtons.size(); ++i)
            slotButtons[i]->setBounds ((i < slotsPerRow ? single : layered).removeFromLeft (w).reduced (2, 1));
    }
    right.removeFromTop (8);

    statusLabel.setBounds (right.removeFromBottom (22));
    right.removeFromBottom (6);
    organizer.setBounds (right.withTop (slotPanel.getY()));

    const int panelH = (right.getHeight() - 8) * 53 / 100;
    auto top = right.removeFromTop (panelH);
    right.removeFromTop (8);
    auto bottom = right;

    envPanel  = top.removeFromLeft (top.getWidth() / 2 - 4);
    top.removeFromLeft (8);
    playPanel = top;
    arpPanel  = bottom.removeFromLeft (bottom.getWidth() * (baseNote.slider.isVisible() ? 42 : 50) / 100 - 4);      // a .scl adds two knobs on the right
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
        envLockToggle.setBounds (r.removeFromTop (20).removeFromRight (66));
        fileEnvToggle.setBounds (r.removeFromBottom (24));
        place (r, { &attack, &decay, &sustain, &release });
    }
    {
        auto r = playPanel.reduced (10, 8);
        voicesLockToggle.setBounds (r.removeFromTop (20).removeFromRight (106));
        auto knobs = r.removeFromLeft (r.getWidth() * 48 / 100);
        place (knobs, { &voices, &glide });
        r.removeFromLeft (8);
        r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 140));
        const bool tight = r.getHeight() < 128;             // small window
        const int labelH = tight ? 14 : 18, boxH = tight ? 22 : 26, gap = tight ? 3 : 8;
        glideModeLabel.setBounds (r.removeFromTop (labelH));
        glideModeBox.setBounds (r.removeFromTop (boxH));
        r.removeFromTop (gap);
        glideCurveLabel.setBounds (r.removeFromTop (labelH));
        glideCurveBox.setBounds (r.removeFromTop (boxH));
        r.removeFromTop (gap);
        perOctaveToggle.setBounds (r.removeFromTop (tight ? 22 : 24));
    }
    {
        auto r = arpPanel.reduced (10, 8);
        auto header = r.removeFromTop (22);
        arpLockToggle.setBounds (header.removeFromRight (66));
        header.removeFromRight (4);
        arpToggle.setBounds (header.removeFromRight (52));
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
        a4LinkToggle.setBounds (r.removeFromTop (20).removeFromRight (160));
        if (baseNote.slider.isVisible()) place (r, { &gain, &bend, &a4, &transpose, &detune, &baseNote, &baseFreq });
        else                             place (r, { &gain, &bend, &a4, &transpose, &detune });
    }
}

#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "UpdateChecker.h"

class SFTunePlayerEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
                           public juce::DragAndDropContainer,
                           private juce::Timer,
                           private juce::MidiKeyboardState::Listener,
                           private juce::ChangeListener
{
public:
    explicit SFTunePlayerEditor (SFTunePlayerProcessor&);
    ~SFTunePlayerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }

private:
    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    // ---- library list (files found in the chosen folder, filtered by the search box) ----
    struct LibraryModel : public juce::ListBoxModel
    {
        explicit LibraryModel (SFTunePlayerEditor& e) : ed (e) {}
        int getNumRows() override { return (int) ed.filtered.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override { ed.librarySelectionChanged (row); }
        void returnKeyPressed (int row) override { ed.librarySelectionChanged (row); }
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override;
        juce::String getTooltipForRow (int row) override;
        SFTunePlayerEditor& ed;
    };

    struct PresetModel : public juce::ListBoxModel
    {
        explicit PresetModel (SFTunePlayerEditor& e) : ed (e) {}
        int getNumRows() override { return (int) ed.filteredPresets.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override { ed.presetSelectionChanged (row); }
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override;
        SFTunePlayerEditor& ed;
    };

    // search field that lets Up / Down / Return drive the file list
    struct SearchBox : public juce::TextEditor
    {
        std::function<bool (const juce::KeyPress&)> onNavKey;
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (onNavKey && onNavKey (k)) return true;
            return juce::TextEditor::keyPressed (k);
        }
    };

    // dragging one of the user's presets: what is dragged, and back
    static juce::String dragName (int slot) { return "SF Tune preset " + juce::String (slot); }
    static int draggedSlot (const juce::var& v)
    {
        const auto t = v.toString();
        return t.startsWith ("SF Tune preset ") ? t.getTrailingIntValue() : -1;
    }

    // one of the user's presets: tap = recall, star = favourite, right-click = menu. slot -1 = the "+ save" button.
    struct SlotButton : public juce::TextButton
    {
        std::function<void()> onRightClick, onStar;
        std::function<bool (int)> onWheel;                      // false: let the surrounding list scroll
        bool dragged = false;                                   // this press became a drag: not a click
        int slot = -1, number = 1; juce::String name, folder; bool active = false, starred = false, layered = false;
        juce::Rectangle<int> starArea() const { return getLocalBounds().removeFromRight (22).removeFromTop (20); }
        void paintButton (juce::Graphics&, bool over, bool down) override;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick && slot >= 0) onRightClick(); return; }
            if (slot >= 0 && starArea().contains (e.getPosition())) { if (onStar) onStar(); return; }
            dragged = false;
            juce::TextButton::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (slot >= 0 && isDown() && ! dragged && e.getDistanceFromDragStart() > 6)
                if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
                {
                    dragged = true;
                    container->startDragging (dragName (slot), this);
                }
            juce::TextButton::mouseDrag (e);
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : w.deltaY;
            if (d != 0.0f && ! (onWheel && onWheel (d > 0.0f ? -1 : 1))) juce::Component::mouseWheelMove (e, w);
        }
    };

    // "All", then one tab per preset folder; the mouse wheel scrolls when they do not fit
    struct FolderTabs : public juce::Component, public juce::SettableTooltipClient, public juce::DragAndDropTarget
    {
        std::function<void (const juce::String&, int)> onDrop;
        int dropTab = -1;
        int tabAt (juce::Point<float>) const;
        bool isInterestedInDragSource (const SourceDetails& d) override { return draggedSlot (d.description) >= 0; }
        void itemDragMove (const SourceDetails&) override;
        void itemDragExit (const SourceDetails&) override { dropTab = -1; repaint(); }
        void itemDropped (const SourceDetails&) override;
        std::function<void (const juce::String&)> onSelect, onMenu;     // empty = "All"
        juce::StringArray folders;
        juce::Array<int> counts;                                        // first one: all presets
        juce::String selected;
        float scroll = 0.0f;
        std::vector<juce::Rectangle<float>> layout() const;
        void showSelected();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void scrollTo (float);
    };

    // Organizer: all folders as tiles. Tiles: All, Unsorted, the folders, "+ New folder".
    struct FolderGrid : public juce::Component, public juce::DragAndDropTarget
    {
        enum { all = 0, unsorted = 1, firstFolder = 2 };
        std::function<void (int)> onSelect;
        std::function<void (int, int)> onDrop;                          // tile, slot
        std::function<void (const juce::String&)> onMenu;
        juce::StringArray folders;
        juce::Array<int> counts;                                        // for all, unsorted, the folders
        int selected = unsorted, hover = -1;
        int numTiles() const { return firstFolder + folders.size() + 1; }
        juce::Rectangle<int> tile (int index) const;
        int tileAt (juce::Point<int>) const;
        int heightFor (int width) const;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        bool isInterestedInDragSource (const SourceDetails& d) override { return draggedSlot (d.description) >= 0; }
        void itemDragMove (const SourceDetails&) override;
        void itemDragExit (const SourceDetails&) override { hover = -1; repaint(); }
        void itemDropped (const SourceDetails&) override;
    };

    // covers the lower right part of the window while presets are being sorted
    struct Organizer : public juce::Component
    {
        FolderGrid grid;
        juce::Component cards;
        juce::OwnedArray<SlotButton> cardButtons;                       // only ever grows; unused ones are hidden
        int numCards = 0;
        juce::Viewport gridView, cardView;
        juce::TextButton saveSingle { "+ Save this sound" }, saveLayers { "+ Save all layers" }, close { "Close" };
        Organizer();
        void layoutCards();
        void resized() override;
        void paint (juce::Graphics&) override;
    };

    // one layer: click = select, M = mute, x = remove
    struct LayerChip : public juce::Component, public juce::SettableTooltipClient
    {
        std::function<void()> onSelect, onMute, onRemove;
        int number = 1; juce::String name; bool active = false, muted = false, removable = false;
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent& e) override;
        juce::Rectangle<int> removeArea() const { return getLocalBounds().removeFromRight (26); }
        juce::Rectangle<int> muteArea() const { return getLocalBounds().withTrimmedRight (removable ? 26 : 4).removeFromRight (26); }
    };

    // how the arpeggio will look in a piano roll (for the chord C E G)
    struct ArpView : public juce::Component
    {
        ArpParams params;
        void set (const ArpParams&);
        void paint (juce::Graphics&) override;
    };

    void timerCallback() override;
    void refreshLayers();
    void refreshSlots();
    void slotClicked (int slot);
    void slotMenu (int slot);
    void saveNewSlot (bool layered, const juce::String& folder);
    void showFolder (const juce::String& name);
    void folderMenu (const juce::String& name);
    void newFolder (int slotToMove = -1);
    void moveToFolder (int slot, const juce::String& folder);
    void wireSlotButton (SlotButton&);
    void refreshOrganizer();
    void turnPage (bool layered, int delta);
    void askForText (const juce::String& title, const juce::String& initial, std::function<void (const juce::String&)> onOk);
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float) override { lastNote = note; }
    void handleNoteOff (juce::MidiKeyboardState*, int, int, float) override {}
    void changeListenerCallback (juce::ChangeBroadcaster* b) override
    {
        if (b == &updater->broadcaster) refreshUpdateUi();
        else { refreshTuningBox(); refreshSlots(); rebuildFilter(); rebuildPresetFilter(); }
    }

    void refreshFromProcessor();
    void refreshUpdateUi();
    void rebuildFilter();
    void rebuildPresetFilter();
    void syncLibrarySelection();
    void librarySelectionChanged (int row);
    void presetSelectionChanged (int row);
    void stepFile (int delta);
    void selectRandomPreset();                  // PRESETS panel: one of the presets shown there
    void selectRandomSound();                   // library: any preset of any file
    void loadSound (const juce::File& f, const juce::String& presetLabel);   // empty label = the file's first preset
    void previewIfClickedAgain();
    static bool isMouseDownOnIcons (juce::ListBox& list, int iconWidth);
    void setupKnob (Knob& k, const juce::String& paramID, const juce::String& text);
    void chooseFolder();
    void chooseFile (bool soundfont);
    void showMessage (const juce::String& m, bool error);

    SFTunePlayerProcessor& proc;

    // library panel
    juce::TextButton folderButton { "Choose Folder..." }, rescanButton { "Rescan" }, openFileButton { "Open File..." };
    juce::TextButton prevButton { "< Prev" }, nextButton { "Next >" };
    juce::TextButton randomFileButton { "Random" }, randomPresetButton { "Random" };
    juce::ToggleButton favOnlyToggle { "Favorites only" }, presetFavOnlyToggle { "Favorites only" }, previewToggle { "Preview sound on click" };
    static constexpr int slotsPerRow = 8;
    juce::OwnedArray<SlotButton> slotButtons;       // the visible page: first the single presets, then the layer presets
    int slotPage[2] { 0, 0 }, slotPages[2] { 1, 1 };
    juce::TextButton pageButtons[2][2];             // [kind][previous / next]
    juce::Label pageLabels[2];
    FolderTabs folderTabs;
    juce::TextButton newFolderButton { "+ Folder" };
    juce::ToggleButton slotFavOnlyToggle { "Favorites only" };
    SearchBox slotSearch;
    juce::TextButton organizeButton { "Organize..." };
    Organizer organizer;
    juce::Label slotHeader, layerSlotHeader;
    int activeSlot = -1;
    juce::OwnedArray<LayerChip> layerChips;
    juce::TextButton addLayerButton { "+ Add layer" }, undoButton { "Undo" }, redoButton { "Redo" }, stopButton { "Stop sound" };
    juce::Label folderLabel, countLabel, presetHeader;
    SearchBox searchBox;
    LibraryModel libraryModel { *this };
    PresetModel presetModel { *this };
    juce::ListBox libraryList { "Library", &libraryModel }, presetList { "Presets", &presetModel };
    struct LibraryRow { int file; int preset; };   // preset: index into proc.getLibraryPresets(), or -1 for the file itself
    std::vector<LibraryRow> filtered;
    bool isValidRow (int row) const;                // false also while the library is being rescanned and the list is stale
    bool isCurrentSound (const LibraryRow&) const;  // is this row what is loaded (or being loaded)?
    juce::String currentPresetLabel() const;
    int libraryIndexSeen = 0;
    juce::StringArray presetNames;
    std::vector<int> filteredPresets;       // indices into presetNames
    int librarySizeSeen = -1;
    bool syncingSelection = false;
    bool clickHandled = false;              // this mouse press already picked a new sound (which previews itself)

    // sound / tuning
    juce::TextButton loadTuningButton { "Load..." }, resetTuningButton { "12-TET" };
    juce::ComboBox tuningBox;                   // every tuning file loaded so far
    juce::ToggleButton tuningLinkToggle { "Lock tuning (all players)" };
    void refreshTuningBox();
    void tuningChosen (int id);
    void loadTunings (const juce::Array<juce::File>&);
    juce::OwnedArray<juce::TextButton> octaveButtons;     // -2 .. +2
    juce::Label octaveLabel;
    std::unique_ptr<juce::ParameterAttachment> octaveAttachment;
    juce::Label soundLabel, statusLabel, noteInfoLabel;

    Knob attack, decay, sustain, release, gain, bend, baseNote, baseFreq, a4, transpose, detune;
    juce::ToggleButton a4LinkToggle { "Lock A4 (all players)" };
    std::unique_ptr<juce::ParameterAttachment> a4LinkAttachment;
    Knob voices, glide;
    juce::ComboBox glideModeBox, glideCurveBox;
    juce::Label glideModeLabel, glideCurveLabel;
    juce::ToggleButton fileEnvToggle { "Use envelope from file" };
    juce::ToggleButton perOctaveToggle { "Time per octave" }, envLockToggle { "Lock" }, arpLockToggle { "Lock" }, voicesLockToggle { "Lock voices" }, octaveLockToggle { "Lock octave" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fileEnvAttachment, perOctaveAttachment, envLockAttachment, arpLockAttachment, voicesLockAttachment, octaveLockAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> glideModeAttachment, glideCurveAttachment;

    // arpeggiator
    Knob arpLength;
    juce::ToggleButton arpToggle { "On" };
    juce::ComboBox arpModeBox, arpRateBox, arpOctavesBox;
    juce::Label arpModeLabel, arpRateLabel, arpOctavesLabel;
    ArpView arpView;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> arpToggleAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> arpModeAttachment, arpRateAttachment, arpOctavesAttachment;

    juce::SharedResourcePointer<UpdateChecker> updater;
    juce::TextButton updateButton;
    juce::Label versionLabel;

    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> libPanel, envPanel, playPanel, arpPanel, outPanel, slotPanel;
    juce::Rectangle<int> slotRows[2];               // single presets, layer presets
    int lastUiCounter = -1;
    std::atomic<int> lastNote { -1 };
    int shownNote = -2, shownOctave = 0, shownTranspose = 0; double shownOffset = 0.0;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SFTunePlayerEditor)
};

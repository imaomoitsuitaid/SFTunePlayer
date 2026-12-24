#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "UpdateChecker.h"

class SFTunePlayerEditor : public juce::AudioProcessorEditor,
                           public juce::FileDragAndDropTarget,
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

    // one-tap quick preset slot: tap = recall (or save if empty), right-click = menu
    struct SlotButton : public juce::TextButton
    {
        std::function<void()> onRightClick;
        int number = 1; juce::String name; bool used = false, active = false;
        void paintButton (juce::Graphics&, bool over, bool down) override;
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
            juce::TextButton::mouseDown (e);
        }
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
    void renameSlot (int slot);
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float) override { lastNote = note; }
    void handleNoteOff (juce::MidiKeyboardState*, int, int, float) override {}
    void changeListenerCallback (juce::ChangeBroadcaster* b) override
    {
        if (b == &updater->broadcaster) refreshUpdateUi();
        else { refreshSlots(); rebuildFilter(); rebuildPresetFilter(); }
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
    juce::OwnedArray<SlotButton> slotButtons;
    juce::Label slotHeader, layerSlotHeader;
    int activeSlot = -1;
    juce::OwnedArray<LayerChip> layerChips;
    juce::TextButton addLayerButton { "+ Add layer" }, undoButton { "Undo" }, redoButton { "Redo" };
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
    juce::TextButton loadTuningButton { "Load SCL / KBM / TUN..." }, resetTuningButton { "12-TET" };
    juce::OwnedArray<juce::TextButton> octaveButtons;     // -2 .. +2
    juce::Label octaveLabel;
    std::unique_ptr<juce::ParameterAttachment> octaveAttachment;
    juce::Label soundLabel, tuningLabel, statusLabel, noteInfoLabel;

    Knob attack, decay, sustain, release, gain, bend, baseNote, baseFreq;
    Knob voices, glide;
    juce::ComboBox glideModeBox, glideCurveBox;
    juce::Label glideModeLabel, glideCurveLabel;
    juce::ToggleButton fileEnvToggle { "Use envelope from file" };
    juce::ToggleButton perOctaveToggle { "Time per octave" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fileEnvAttachment, perOctaveAttachment;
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
    int lastUiCounter = -1;
    std::atomic<int> lastNote { -1 };
    int shownNote = -2, shownOctave = 0;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SFTunePlayerEditor)
};

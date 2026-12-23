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
        juce::String getTooltipForRow (int row) override;
        SFTunePlayerEditor& ed;
    };

    struct PresetModel : public juce::ListBoxModel
    {
        explicit PresetModel (SFTunePlayerEditor& e) : ed (e) {}
        int getNumRows() override { return ed.presetNames.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override { ed.presetSelectionChanged (row); }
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

    void timerCallback() override;
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float) override { lastNote = note; }
    void handleNoteOff (juce::MidiKeyboardState*, int, int, float) override {}
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshUpdateUi(); }

    void refreshFromProcessor();
    void refreshUpdateUi();
    void rebuildFilter();
    void syncLibrarySelection();
    void librarySelectionChanged (int row);
    void presetSelectionChanged (int row);
    void stepFile (int delta);
    void setupKnob (Knob& k, const juce::String& paramID, const juce::String& text);
    void chooseFolder();
    void chooseFile (bool soundfont);
    void showMessage (const juce::String& m, bool error);

    SFTunePlayerProcessor& proc;

    // library panel
    juce::TextButton folderButton { "Choose Folder..." }, rescanButton { "Rescan" }, openFileButton { "Open File..." };
    juce::TextButton prevButton { "< Prev" }, nextButton { "Next >" };
    juce::Label folderLabel, countLabel, presetHeader;
    SearchBox searchBox;
    LibraryModel libraryModel { *this };
    PresetModel presetModel { *this };
    juce::ListBox libraryList { "Library", &libraryModel }, presetList { "Presets", &presetModel };
    std::vector<int> filtered;              // indices into proc.getLibraryFiles()
    juce::StringArray presetNames;
    int librarySizeSeen = -1;
    bool syncingSelection = false;

    // sound / tuning
    juce::TextButton loadTuningButton { "Load SCL / KBM / TUN..." }, resetTuningButton { "12-TET" };
    juce::Label soundLabel, tuningLabel, statusLabel, noteInfoLabel;

    Knob attack, decay, sustain, release, gain, bend, baseNote, baseFreq;
    Knob voices, glide;
    juce::ComboBox glideModeBox, glideCurveBox;
    juce::Label glideModeLabel, glideCurveLabel;
    juce::ToggleButton fileEnvToggle { "Use envelope from file" };
    juce::ToggleButton perOctaveToggle { "Time per octave" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fileEnvAttachment, perOctaveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> glideModeAttachment, glideCurveAttachment;

    juce::SharedResourcePointer<UpdateChecker> updater;
    juce::TextButton updateButton;
    juce::Label versionLabel;

    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> libPanel, envPanel, playPanel, outPanel;
    int lastUiCounter = -1;
    std::atomic<int> lastNote { -1 };
    int shownNote = -2;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SFTunePlayerEditor)
};

#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <vector>

// ============================================================================
//  Settings shared by every instance of the plug-in and kept between projects:
//  favourite sound files and presets inside them, the quick-preset slots and the preview option.
//  Use through juce::SharedResourcePointer<GlobalSettings>.
// ============================================================================
class GlobalSettings : public juce::ChangeBroadcaster
{
public:
    static constexpr int numSlots = 8;                      // per kind
    // slots 0..7: presets of a single sound; slots 8..15: presets of all layers together
    static constexpr int firstLayerSlot = numSlots, totalSlots = 2 * numSlots;

    GlobalSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "SFTunePlayer";
        o.filenameSuffix = ".settings";
        o.folderName = "SFTunePlayer";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = 500;
        props.setStorageParameters (o);
        readLists();
    }

    // ---- favourites (full paths) ----
    bool isFavourite (const juce::File& f) const { return favourites.contains (f.getFullPathName()); }
    void toggleFavourite (const juce::File& f)
    {
        const auto p = f.getFullPathName();
        if (favourites.contains (p)) favourites.removeString (p); else favourites.add (p);
        file().setValue ("favourites", favourites.joinIntoString ("\n"));
        sendChangeMessage();
    }
    int numFavourites() const { return favourites.size(); }

    // ---- favourite presets inside a sound file ----
    // presetName is the text from getPresetNames(), i.e. "bank:program  name"
    bool isFavouritePreset (const juce::File& f, const juce::String& presetName) const
    {
        return favouritePresets.contains (presetKey (f, presetName));
    }
    void toggleFavouritePreset (const juce::File& f, const juce::String& presetName)
    {
        const auto k = presetKey (f, presetName);
        if (favouritePresets.contains (k)) favouritePresets.removeString (k); else favouritePresets.add (k);
        file().setValue ("favouritePresets", favouritePresets.joinIntoString ("\n"));
        sendChangeMessage();
    }

    // ---- files the library's Random button never picks from (full paths) ----
    bool isExcludedFromRandom (const juce::File& f) const { return randomExcluded.contains (f.getFullPathName()); }
    void toggleExcludedFromRandom (const juce::File& f)
    {
        const auto p = f.getFullPathName();
        if (randomExcluded.contains (p)) randomExcluded.removeString (p); else randomExcluded.add (p);
        file().setValue ("randomExcluded", randomExcluded.joinIntoString ("\n"));
        sendChangeMessage();
    }

    // ---- quick presets ----
    bool slotUsed (int i) const          { return getSlotXml (i).isNotEmpty(); }
    juce::String getSlotName (int i) const { return file().getValue ("slotName" + juce::String (i)); }
    juce::String getSlotXml (int i) const  { return file().getValue ("slot" + juce::String (i)); }
    void setSlot (int i, const juce::String& name, const juce::String& xml)
    {
        file().setValue ("slotName" + juce::String (i), name);
        file().setValue ("slot" + juce::String (i), xml);
        sendChangeMessage();
    }
    void renameSlot (int i, const juce::String& name) { file().setValue ("slotName" + juce::String (i), name); sendChangeMessage(); }
    void clearSlot (int i)
    {
        file().removeValue ("slotName" + juce::String (i));
        file().removeValue ("slot" + juce::String (i));
        sendChangeMessage();
    }

    // ---- undo: everything a click can change here ----
    juce::StringPairArray getUndoValues() const
    {
        juce::StringPairArray v (false);
        for (auto* key : { "favourites", "favouritePresets", "randomExcluded" }) v.set (key, file().getValue (key));
        for (int i = 0; i < totalSlots; ++i) { v.set ("slot" + juce::String (i), getSlotXml (i)); v.set ("slotName" + juce::String (i), getSlotName (i)); }
        return v;
    }
    // Other instances of the plug-in write here as well: a value they have changed since is left alone.
    struct Change { juce::String key, expected, value; };
    void apply (const std::vector<Change>& changes)
    {
        bool changed = false;
        for (auto& c : changes)
            if (file().getValue (c.key) == c.expected)
            {
                if (c.value.isEmpty()) file().removeValue (c.key); else file().setValue (c.key, c.value);
                changed = true;
            }
        if (changed) { readLists(); sendChangeMessage(); }
    }

    // ---- preview ----
    bool previewEnabled() const { return file().getBoolValue ("preview", true); }
    void setPreviewEnabled (bool b) { file().setValue ("preview", b); sendChangeMessage(); }

private:
    void readLists()
    {
        auto read = [this] (juce::StringArray& list, const char* key) { list.clear(); list.addLines (file().getValue (key)); list.removeEmptyStrings(); };
        read (favourites, "favourites");
        read (favouritePresets, "favouritePresets");
        read (randomExcluded, "randomExcluded");
    }
    juce::PropertiesFile& file() const { return *const_cast<juce::ApplicationProperties&> (props).getUserSettings(); }
    juce::ApplicationProperties props;
    // one line per favourite; '|' cannot occur in Windows file names
    static juce::String presetKey (const juce::File& f, const juce::String& presetName)
    {
        return f.getFullPathName() + "|" + presetName.replaceCharacters ("\r\n", "  ");
    }
    juce::StringArray favourites, favouritePresets, randomExcluded;
};

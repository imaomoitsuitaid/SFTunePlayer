#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>
#include <algorithm>
#include <map>
#include <vector>

// ============================================================================
//  Settings shared by every instance of the plug-in and kept between projects:
//  favourite sound files and presets inside them, the user's own presets with their folders and the preview option.
//  Use through juce::SharedResourcePointer<GlobalSettings>.
// ============================================================================
class GlobalSettings : public juce::ChangeBroadcaster
{
public:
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

    // ---- the user's own presets ----
    // Every preset has a number that never changes; the numbers give the order. There is no limit.
    static bool isLayerSlot (int i) { return i < 16 ? i >= 8 : i % 2 == 1; }     // 0-7 and 8-15 are all there was before v1.10.0
    const std::vector<int>& usedSlots() const { return slots; }
    int newSlot (bool layered) const                        // comes after all others of its kind
    {
        int n = layered ? 8 : 0;
        for (int i : slots) if (isLayerSlot (i) == layered) n = juce::jmax (n, i + 1);
        while (isLayerSlot (n) != layered) ++n;
        return n;
    }

    bool slotUsed (int i) const            { return getSlotXml (i).isNotEmpty(); }
    juce::String getSlotName (int i) const { return file().getValue ("slotName" + juce::String (i)); }
    juce::String getSlotXml (int i) const  { return file().getValue ("slot" + juce::String (i)); }
    juce::String getSlotFolder (int i) const { return file().getValue ("slotFolder" + juce::String (i)); }    // empty = in no folder
    bool isSlotFavourite (int i) const     { return file().getBoolValue ("slotStar" + juce::String (i)); }
    void setSlot (int i, const juce::String& name, const juce::String& xml)     // keeps the folder and the star
    {
        set ("slotName" + juce::String (i), name);
        set ("slot" + juce::String (i), xml);
        changed();
    }
    void renameSlot (int i, const juce::String& name)        { set ("slotName" + juce::String (i), name); changed(); }
    void setSlotFolder (int i, const juce::String& folder)   { set ("slotFolder" + juce::String (i), folder); changed(); }
    void toggleSlotFavourite (int i)                         { set ("slotStar" + juce::String (i), isSlotFavourite (i) ? "" : "1"); changed(); }
    void clearSlot (int i)
    {
        for (auto* key : slotKeys) set (key + juce::String (i), {});
        changed();
    }

    // ---- folders for them ----
    const juce::StringArray& getPresetFolders() const { return presetFolders; }
    static juce::String cleanFolderName (const juce::String& name) { return name.replaceCharacters ("\r\n\t", "   ").trim().substring (0, 60).trim(); }
    bool addPresetFolder (const juce::String& nameIn)
    {
        const auto name = cleanFolderName (nameIn);
        if (name.isEmpty() || presetFolders.contains (name)) return false;
        storeFolders (presetFolders, name);
        return true;
    }
    bool renamePresetFolder (const juce::String& from, const juce::String& toIn)
    {
        const auto to = cleanFolderName (toIn);
        if (to.isEmpty() || presetFolders.contains (to) || ! presetFolders.contains (from)) return false;
        for (int i : slots) if (getSlotFolder (i) == from) set ("slotFolder" + juce::String (i), to);
        auto list = presetFolders;
        list.set (list.indexOf (from), to);
        storeFolders (list);
        return true;
    }
    void removePresetFolder (const juce::String& name)       // the presets in it stay
    {
        for (int i : slots) if (getSlotFolder (i) == name) set ("slotFolder" + juce::String (i), {});
        auto list = presetFolders;
        list.removeString (name);
        storeFolders (list);
    }
    juce::String getShownFolder() const            { return file().getValue ("shownPresetFolder"); }      // not part of undo
    void setShownFolder (const juce::String& name) { set ("shownPresetFolder", name); }

    // ---- undo: everything a click can change here ----
    std::map<juce::String, juce::String> getUndoValues() const
    {
        std::map<juce::String, juce::String> v;
        for (auto* key : { "favourites", "favouritePresets", "randomExcluded", "presetFolders" }) v[key] = file().getValue (key);
        for (int i : slots) for (auto* key : slotKeys) v[key + juce::String (i)] = file().getValue (key + juce::String (i));
        return v;
    }
    // Other instances of the plug-in write here as well: a value they have changed since is left alone.
    struct Change { juce::String key, expected, value; };
    void apply (const std::vector<Change>& changes)
    {
        bool any = false;
        for (auto& c : changes)
            if (file().getValue (c.key) == c.expected) { set (c.key, c.value); any = true; }
        if (any) changed();
    }

    // ---- the library folder chosen last, for every project and every new instance ----
    juce::File getLibraryFolder() const
    {
        const auto path = file().getValue ("libraryFolder");
        return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
    }
    void setLibraryFolder (const juce::File& f) { file().setValue ("libraryFolder", f.getFullPathName()); }

    // ---- tuning files that were loaded once ----
    // Copies are kept next to the settings, so a tuning stays available when the original is moved or deleted.
    const juce::StringArray& getTunings() const { return tunings; }                  // full paths of the copies, sorted
    juce::File tuningFolder() const { return file().getFile().getSiblingFile ("tunings"); }
    // chosen: by the user; a tuning that merely comes with a project or preset is not put back once removed from the list.
    // kbm: a mapping that was loaded on top of a .scl. The pair is kept as two files of the same name, which load together.
    void rememberTuning (const juce::File& f, bool chosen, const juce::File& kbm = {})
    {
        const auto folder = tuningFolder();
        if (f.isAChildOf (folder) && kbm == juce::File()) return;
        const auto mapping = kbm != juce::File() ? kbm : f.withFileExtension ("kbm");
        const bool hasMapping = f.hasFileExtension ("scl") && mapping.existsAsFile();
        const auto name = f.getFileNameWithoutExtension() + (kbm != juce::File() ? " + " + kbm.getFileNameWithoutExtension() : juce::String());

        auto copy = folder.getChildFile (name + f.getFileExtension());
        for (int n = 2; copy.exists(); ++n)
        {
            const auto other = copy.withFileExtension ("kbm");
            if (copy.hasIdenticalContentTo (f) && other.existsAsFile() == hasMapping && (! hasMapping || other.hasIdenticalContentTo (mapping))) break;
            copy = folder.getChildFile (name + " (" + juce::String (n) + ")" + f.getFileExtension());
        }
        if (copy.exists())
        {
            if (! chosen) return;
        }
        else
        {
            folder.createDirectory();
            if (! f.copyFileTo (copy)) return;
            if (hasMapping) mapping.copyFileTo (copy.withFileExtension ("kbm"));
        }
        if (tunings.contains (copy.getFullPathName())) return;
        storeTunings ([&] (juce::StringArray& list) { list.addIfNotAlreadyThere (copy.getFullPathName()); });
    }
    // Only from the list: projects may still use the copy.
    void forgetTuning (const juce::String& path) { storeTunings ([&] (juce::StringArray& list) { list.removeString (path); }); }
    // For a file that is gone from where it was: the copy with its name
    juce::File findTuning (const juce::File& f) const
    {
        if (f == juce::File() || f.existsAsFile()) return f;
        const auto copy = tuningFolder().getChildFile (f.getFileName());
        return copy.existsAsFile() ? copy : f;
    }
    juce::File findMappedTuning (const juce::File& f, const juce::File& kbm) const
    {
        return tuningFolder().getChildFile (f.getFileNameWithoutExtension() + " + " + kbm.getFileNameWithoutExtension() + ".scl");
    }
    juce::File getTuningBrowseFolder() const { return juce::File (file().getValue ("tuningBrowseFolder")); }
    void setTuningBrowseFolder (const juce::File& f) { file().setValue ("tuningBrowseFolder", f.getFullPathName()); }

    // ---- preview ----
    bool previewEnabled() const { return file().getBoolValue ("preview", true); }
    void setPreviewEnabled (bool b) { file().setValue ("preview", b); sendChangeMessage(); }

    void saveNow() { file().saveIfNeeded(); }

private:
    static constexpr const char* slotKeys[] { "slot", "slotName", "slotFolder", "slotStar" };       // each followed by the number
    void set (const juce::String& key, const juce::String& value) { if (value.isEmpty()) file().removeValue (key); else file().setValue (key, value); }
    void changed() { readLists(); sendChangeMessage(); }
    template <typename Fn> void storeTunings (Fn&& change)
    {
        auto list = tunings;
        change (list);
        list.sortNatural();
        set ("tunings", list.joinIntoString ("\n"));
        changed();
    }
    void storeFolders (juce::StringArray list, const juce::String& added = {})
    {
        list.add (added);
        list.removeEmptyStrings();
        list.sortNatural();
        set ("presetFolders", list.joinIntoString ("\n"));
        changed();
    }
    void readLists()
    {
        auto read = [this] (juce::StringArray& list, const char* key) { list.clear(); list.addLines (file().getValue (key)); list.removeEmptyStrings(); };
        read (favourites, "favourites");
        read (favouritePresets, "favouritePresets");
        read (randomExcluded, "randomExcluded");
        read (presetFolders, "presetFolders");
        read (tunings, "tunings");
        slots.clear();
        for (auto& key : file().getAllProperties().getAllKeys())
        {
            const auto number = key.fromFirstOccurrenceOf ("slot", false, false);
            if (key.startsWith ("slot") && number.isNotEmpty() && number.containsOnly ("0123456789") && slotUsed (number.getIntValue()))
                slots.push_back (number.getIntValue());
        }
        std::sort (slots.begin(), slots.end());
    }
    juce::PropertiesFile& file() const { return *const_cast<juce::ApplicationProperties&> (props).getUserSettings(); }
    juce::ApplicationProperties props;
    // one line per favourite; '|' cannot occur in Windows file names
    static juce::String presetKey (const juce::File& f, const juce::String& presetName)
    {
        return f.getFullPathName() + "|" + presetName.replaceCharacters ("\r\n", "  ");
    }
    juce::StringArray favourites, favouritePresets, randomExcluded, presetFolders, tunings;
    std::vector<int> slots;
};

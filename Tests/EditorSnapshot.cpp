#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <functional>
#include <set>
#include "../Source/PluginProcessor.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (0, 2, 48000, 256);
    p->prepareToPlay (48000, 256);
    auto* proc = p.get();
    // load test files via the same entry point the UI uses
    juce::String msg;
    auto load = [&] (const char* method, const juce::File& f)
    {
        (void) method;
        juce::MemoryBlock st; juce::XmlElement x ("PARAMS");
        x.setAttribute ("soundFile", f.getChildFile ("sine.sf2").getFullPathName());
        x.setAttribute ("tuningFile", f.getChildFile ("19edo.scl").getFullPathName());
        juce::AudioProcessor::copyXmlToBinary (x, st);
        proc->setStateInformation (st.getData(), (int) st.getSize());
    };
    load ("state", juce::File (argv[1]));
    if (auto* sp = dynamic_cast<SFTunePlayerProcessor*> (proc))
        sp->setBrowseFolder (juce::File (argv[1]));
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    for (int i = 0; i < 20; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    if (argc > 3)
    {
        // simulate: type in search + pick glide settings, then snapshot again
        if (auto* prm = p->getParameters()[0]) (void) prm;
        for (auto* prm : p->getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            {
                if (r->getParameterID() == "voices")    r->setValueNotifyingHost (r->convertTo0to1 (1));
                if (r->getParameterID() == "glideTime") r->setValueNotifyingHost (r->convertTo0to1 (0.25f));
            }
        for (int i = 0; i < 10; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    }
    if (auto* sp = dynamic_cast<SFTunePlayerProcessor*> (proc))
    {
        std::printf ("library: %d files\n", sp->getLibraryFiles().size());
        // rapid-fire selections like holding the Down key: only the last one must win
        const auto& files = sp->getLibraryFiles();
        for (int i = 0; i < files.size(); ++i) sp->loadSoundFileAsync (files[i]);
        for (int i = 0; i < 40 && sp->isLoading(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        std::printf ("%s async load: last selection wins -> %s  (%s)\n",
                     sp->getSoundFile() == files.getLast() ? "[OK]  " : "[FAIL]",
                     sp->getSoundFile().getFileName().toRawUTF8(), sp->getStatus().toRawUTF8());
        sp->loadSoundFileAsync (juce::File (argv[1]).getChildFile ("sine.sf2"));
        for (int i = 0; i < 40 && sp->isLoading(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        auto pump = [] (int ms) { for (int t = 0; t < ms; t += 25) juce::MessageManager::getInstance()->runDispatchLoopUntil (25); };
        auto* voicesP = dynamic_cast<juce::RangedAudioParameter*> (sp->apvts.getParameter ("voices"));
        auto ok = [] (bool c, const char* what) { std::printf ("%s %s\n", c ? "[OK]  " : "[FAIL]", what); };

        // Max Voices tops out at 32; projects saved with the old maximum (64) load as 32
        {
            auto old = sp->apvts.copyState();
            old.getChildWithProperty ("id", "voices").setProperty ("value", 64, nullptr);
            sp->apvts.replaceState (old); pump (50);
            ok (juce::roundToInt (voicesP->convertFrom0to1 (1.0f)) == 32 && juce::roundToInt (voicesP->convertFrom0to1 (voicesP->getValue())) == 32,
                "Max Voices maximum is 32, old value 64 becomes 32");
        }

        // octave buttons
        {
            auto* octP = dynamic_cast<juce::RangedAudioParameter*> (sp->apvts.getParameter ("octave"));
            auto press = [&] (const char* t)
            {
                for (auto* c : ed->getChildren())
                    if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText() == t) b->onClick();
                pump (100);
            };
            auto lit = [&] { juce::String s; for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getToggleState()) s << b->getButtonText() << " "; return s.trim(); };
            ok (sp->getOctave() == 0 && lit() == "0", "octave starts at 0");
            press ("+2"); ok (sp->getOctave() == 2 && lit() == "+2", "octave button +2");
            press ("-1"); ok (sp->getOctave() == -1 && lit() == "-1", "octave button -1");
            octP->setValueNotifyingHost (octP->convertTo0to1 (1)); pump (100);
            ok (lit() == "+1", "host automation moves the lit button");
        }

        // favourites (files)
        for (int i = 0; i < 8; ++i) sp->settings->clearSlot (i);
        for (auto& f : files) if (sp->settings->isFavourite (f)) sp->settings->toggleFavourite (f);   // left over from an earlier run
        sp->settings->toggleFavourite (files[3]);
        sp->settings->toggleFavourite (files[5]);
        ok (sp->settings->isFavourite (files[3]) && sp->settings->isFavourite (files[5]) && ! sp->settings->isFavourite (files[4]), "favourites toggle");

        // favourite presets inside an SF2, driven through the real list box
        {
            juce::ListBox* list = nullptr; juce::ToggleButton* favOnly = nullptr;
            for (auto* c : ed->getChildren())
                if (auto* lb = dynamic_cast<juce::ListBox*> (c)) if (lb->getName() == "Presets") list = lb;
            for (auto* c : ed->getChildren())
                if (auto* t = dynamic_cast<juce::ToggleButton*> (c))
                    if (list != nullptr && t->getButtonText() == "Favorites only" && t->getY() > list->getY() - 40) favOnly = t;
            const auto sf = sp->getSoundFile();
            const auto names = sp->getPresetNames();
            for (auto& n : names) if (sp->settings->isFavouritePreset (sf, n)) sp->settings->toggleFavouritePreset (sf, n);
            pump (100);
            auto clickRow = [&] (int row, float x)
            {
                const juce::Point<float> pos (x, 10.0f);
                const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier,
                                          1.0f, 0.0f, 0.0f, 0.0f, 0.0f, list, list, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
                list->getListBoxModel()->listBoxItemClicked (row, e);
                pump (100);
            };
            auto setFavOnly = [&] (bool b) { favOnly->setToggleState (b, juce::dontSendNotification); favOnly->onClick(); pump (100); };
            auto rows = [&] { return list->getListBoxModel()->getNumRows(); };

            ok (list != nullptr && favOnly != nullptr && names.size() >= 2 && rows() == names.size(), "preset list shows every preset");
            sp->selectPreset (0); pump (150);
            clickRow (1, 60.0f);
            ok (! sp->settings->isFavouritePreset (sf, names[1]), "click on the preset name does not star it");
            clickRow (1, (float) list->getVisibleRowWidth() - 12.0f);
            ok (sp->settings->isFavouritePreset (sf, names[1]) && ! sp->settings->isFavouritePreset (sf, names[0]), "click on the star stars that preset only");
            ok (! sp->settings->isFavouritePreset (files[0], names[1]), "same preset name in another file is not starred");
            setFavOnly (true);
            ok (rows() == 1 && sp->getPresetIndex() == 0 && list->getSelectedRow() == -1, "favorites only: 1 row, sound unchanged");
            list->selectRow (0); pump (150);
            ok (sp->getPresetIndex() == 1, "favorites only: row 0 selects the right preset (index 1)");
            clickRow (0, (float) list->getVisibleRowWidth() - 12.0f);
            ok (rows() == 0 && sp->getPresetIndex() == 1, "un-star removes the row, sound unchanged");
            setFavOnly (false);
            ok (rows() == names.size() && list->getSelectedRow() == 1, "filter off: all presets, current one highlighted");
            clickRow (1, (float) list->getVisibleRowWidth() - 12.0f);
            pump (700);     // settings are written after 500 ms
            GlobalSettings reloaded;
            ok (reloaded.isFavouritePreset (sf, names[1]), "favourite preset survives a reload from disk");

            // Random buttons: [0] = files, [1] = presets
            juce::Array<juce::TextButton*> rnd;
            juce::ListBox* lib = nullptr;
            for (auto* c : ed->getChildren())
            {
                if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getButtonText() == "Random") rnd.add (b);
                if (auto* lb = dynamic_cast<juce::ListBox*> (c)) if (lb->getName() == "Library") lib = lb;
            }
            ok (rnd.size() == 2 && lib != nullptr, "two Random buttons");
            bool changed = true;
            for (int i = 0; i < 10; ++i) { const int was = sp->getPresetIndex(); rnd[1]->onClick(); pump (100); changed = changed && sp->getPresetIndex() != was; }
            ok (changed && sp->getSoundFile() == sf, "Random preset: always a different preset of the same file");
            setFavOnly (true);
            rnd[1]->onClick(); pump (100); rnd[1]->onClick(); pump (100);
            ok (sp->getPresetIndex() == 1, "Random preset with favorites only: stays inside the favorites");
            setFavOnly (false);
            for (int k = 0; k < 40 && sp->isIndexingPresets(); ++k) pump (50);
            auto rollFiles = [&] (int n, std::function<bool()> valid)
            {
                bool good = true;
                for (int i = 0; i < n; ++i)
                {
                    const auto was = sp->getSoundFile().getFullPathName() + "|" + juce::String (sp->getPresetIndex());
                    rnd[0]->onClick();
                    for (int k = 0; k < 40 && sp->isLoading(); ++k) pump (25);
                    pump (100);
                    good = good && was != sp->getSoundFile().getFullPathName() + "|" + juce::String (sp->getPresetIndex()) && valid();
                }
                return good;
            };
            std::set<juce::String> seenFiles; std::set<int> seenPresets;
            changed = rollFiles (30, [&] { seenFiles.insert (sp->getSoundFile().getFileName()); seenPresets.insert (sp->getPresetIndex()); return files.contains (sp->getSoundFile()); });
            ok (changed && seenFiles.size() >= 4 && seenPresets.size() == 2, "library Random: new sound every time, from many files and not only their first preset");

            // RND icon: leave out every file but two
            for (auto& f : files) if (sp->settings->isExcludedFromRandom (f)) sp->settings->toggleExcludedFromRandom (f);
            auto clickLib = [&] (int row, float x)
            {
                const juce::Point<float> pos (x, 10.0f);
                const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier,
                                          1.0f, 0.0f, 0.0f, 0.0f, 0.0f, lib, lib, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
                lib->getListBoxModel()->listBoxItemClicked (row, e);
                pump (50);
            };
            const float rndX = (float) lib->getVisibleRowWidth() - 47.0f;
            for (int r = 2; r < files.size(); ++r) clickLib (r, rndX);
            ok (! sp->settings->isExcludedFromRandom (files[0]) && ! sp->settings->isExcludedFromRandom (files[1]) && sp->settings->isExcludedFromRandom (files[2])
                && sp->settings->isExcludedFromRandom (files.getLast()) && ! sp->settings->isFavourite (files[2]), "RND icon excludes the file (and does not star it)");
            ok (rollFiles (15, [&] { return sp->getSoundFile() == files[0] || sp->getSoundFile() == files[1]; }), "Random never picks an excluded file");
            { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File o (juce::String (argv[2]) + ".rnd.png"); o.deleteFile(); juce::FileOutputStream os (o); juce::PNGImageFormat().writeImageToStream (img, os); }
            pump (600);
            { GlobalSettings again; ok (again.isExcludedFromRandom (files[2]) && ! again.isExcludedFromRandom (files[0]), "exclusions survive a reload from disk"); }
            clickLib (0, rndX); clickLib (1, rndX);
            const auto stay = sp->getSoundFile();
            rnd[0]->onClick(); pump (200);
            ok (sp->getSoundFile() == stay && ! sp->isLoading(), "everything excluded: Random does nothing");
            for (int r = 0; r < files.size(); ++r) clickLib (r, rndX);
            ok (! sp->settings->isExcludedFromRandom (files[2]), "RND icon again puts the file back");

            // search covers the presets inside every SF2
            juce::TextEditor* search = nullptr;
            for (auto* c : ed->getChildren()) if (auto* te = dynamic_cast<juce::TextEditor*> (c)) search = te;
            auto type = [&] (const char* t) { search->setText (t, true); pump (150); };
            auto hits = [&] { return lib->getListBoxModel()->getNumRows(); };
            auto settle = [&] { pump (50); for (int k = 0; k < 40 && sp->isLoading(); ++k) pump (25); pump (150); };
            int sf2s = 0; for (auto& f : files) if (f.hasFileExtension ("sf2")) ++sf2s;
            for (int k = 0; k < 40 && sp->isIndexingPresets(); ++k) pump (50);
            ok (! sp->isIndexingPresets() && (int) sp->getLibraryPresets().size() == 2 * sf2s, "every preset of every SF2 indexed");
            ok (hits() == files.size(), "no search: files only");
            type ("OCT");
            ok (hits() == sf2s, "search 'OCT' (preset name only): one hit per SF2");
            sp->loadSoundFileAsync (files[0]); settle();
            lib->selectRow (2); settle();
            ok (sp->getSoundFile() == files[2] && sp->getPresetIndex() == 1 && lib->getSelectedRow() == 2, "clicking a hit loads its file and that preset");
            type ("bank_c oct");
            ok (hits() == 1, "file name + preset name narrows to one hit");
            type ("bank_c");
            ok (hits() == 1, "file name alone lists the file, not all its presets");
            type ("sine");
            ok (hits() == 1 + 2 * sf2s, "search 'sine': matching file first, then presets");
            sp->selectPreset (0); pump (150);
            const auto before = sp->getSoundFile();
            for (int r = 0; r < hits(); ++r)
            {
                const auto tip = lib->getListBoxModel()->getTooltipForRow (r);
                if (r > 0 && tip == before.getFullPathName()) { lib->selectRow (r + 1); break; }
            }
            pump (150);
            ok (sp->getSoundFile() == before && sp->getPresetIndex() == 1 && ! sp->isLoading(), "hit in the loaded file switches preset without reloading");
            { auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f); juce::File o (juce::String (argv[2]) + ".search.png"); o.deleteFile(); juce::FileOutputStream os (o); juce::PNGImageFormat().writeImageToStream (img, os); }
            sp->rescanBrowseFolder();
            ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);      // paints with a stale list: must not crash
            for (int k = 0; k < 40 && (sp->isScanning() || sp->isIndexingPresets()); ++k) pump (50);
            pump (150);
            ok (hits() == 1 + 2 * sf2s, "rescan: search results come back");
            type ("bank_c oct"); sp->loadSoundFileAsync (files[0]); settle();
            rnd[0]->onClick(); settle();
            ok (sp->getSoundFile().getFileName() == "bank_c.sf2" && sp->getPresetIndex() == 1, "Random with a search stays inside the results");
            type ("");
            ok (hits() == files.size(), "search cleared: files only");

            sp->loadSoundFileAsync (sf);
            for (int k = 0; k < 40 && sp->isLoading(); ++k) pump (25);
            sp->selectPreset (0); pump (900);
        }

        // quick presets: slot 1 = sine + Mono ; slot 2 = another file + 8 voices
        voicesP->setValueNotifyingHost (voicesP->convertTo0to1 (1));
        sp->saveQuickPreset (0);       // saved with octave +1
        sp->apvts.getParameter ("octave")->setValueNotifyingHost (0.5f);
        sp->loadSoundFileAsync (files[0]);
        for (int i = 0; i < 40 && sp->isLoading(); ++i) pump (50);
        voicesP->setValueNotifyingHost (voicesP->convertTo0to1 (8));
        sp->saveQuickPreset (1);
        ok (sp->settings->slotUsed (0) && sp->settings->slotUsed (1) && ! sp->settings->slotUsed (2), "quick preset slots saved");
        std::printf ("         slot names: '%s' / '%s'\n", sp->settings->getSlotName (0).toRawUTF8(), sp->settings->getSlotName (1).toRawUTF8());

        sp->recallQuickPreset (0);
        bool previewed = false;
        for (int i = 0; i < 40; ++i) { pump (25); if (sp->keyboardState.isNoteOn (1, 60)) previewed = true; if (previewed && ! sp->isLoading()) break; }
        ok (sp->getSoundFile().getFileName() == "sine.sf2", "recall slot 1 -> sine.sf2");
        ok ((int) voicesP->convertFrom0to1 (voicesP->getValue()) == 1, "recall slot 1 -> Max Voices = Mono");
        ok (sp->getOctave() == 1, "recall slot 1 -> octave +1");
        ok (previewed, "preview note (C4) played after recall");
        pump (900);
        ok (! sp->keyboardState.isNoteOn (1, 60), "preview note released");
        sp->recallQuickPreset (1);
        for (int i = 0; i < 40 && (sp->isLoading() || sp->getSoundFile() != files[0]); ++i) pump (50);
        ok (sp->getSoundFile() == files[0] && (int) voicesP->convertFrom0to1 (voicesP->getValue()) == 8, "recall slot 2 -> other file, 8 voices");
        sp->recallQuickPreset (0);
        for (int i = 0; i < 40 && sp->isLoading(); ++i) pump (50);
        pump (300);
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (argv[2]); out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot %dx%d\n", img.getWidth(), img.getHeight());
    ed.reset();
    return 0;
}

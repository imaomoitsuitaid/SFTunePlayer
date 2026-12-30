#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
#include <functional>
#include <set>
#include <thread>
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
    if (const int until = juce::SystemStats::getEnvironmentVariable ("SFTP_ONSCREEN_MS", "0").getIntValue(); until > 0)
    {
        // on screen for a while instead of the tests, for trying things with a real mouse (use a throw-away HOME)
        auto* sp = dynamic_cast<SFTunePlayerProcessor*> (proc);
        for (auto* n : { "Drums", "Strings", "Organ", "Vocal", "8bit", "Noise", "FX", "Lead", "Pluck", "Piano", "Synth Pad" }) sp->settings->addPresetFolder (n);
        for (int slot : { 0, 1, 2, 3, 4, 8, 9 }) { sp->saveQuickPreset (slot); sp->settings->renameSlot (slot, "Sound " + juce::String (slot)); }
        ed->addToDesktop (0); ed->setTopLeftPosition (0, 0); ed->setVisible (true); ed->toFront (true);
        for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->getButtonText() == "Organize...") b->onClick();
        for (int t = 0; t < until; t += 50) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        for (int i : sp->settings->usedSlots())
            std::printf ("slot %d: %s [%s]\n", i, sp->settings->getSlotName (i).toRawUTF8(), sp->settings->getSlotFolder (i).toRawUTF8());
        ed.reset();
        return 0;
    }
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

        // the chosen folder is there in new instances, and in projects saved with another one
        {
            juce::MemoryBlock project; sp->getStateInformation (project);           // was saved with /tmp/lib
            const auto other = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("sftune other folder");
            other.createDirectory(); files[0].copyFileTo (other.getChildFile ("only.sf2"));
            auto fresh = [&] (bool withProject)
            {
                std::unique_ptr<juce::AudioProcessor> q (createPluginFilter());
                auto* s2 = dynamic_cast<SFTunePlayerProcessor*> (q.get());
                if (withProject) s2->setStateInformation (project.getData(), (int) project.getSize());
                std::unique_ptr<juce::AudioProcessorEditor> e2 (q->createEditor());
                for (int k = 0; k < 40 && (s2->isScanning() || s2->isIndexingPresets()); ++k) pump (25);
                const auto result = s2->getBrowseFolder().getFileName() + ":" + juce::String (s2->getLibraryFiles().size());
                e2.reset();
                return result;
            };
            const auto lib = sp->getBrowseFolder().getFileName() + ":" + juce::String (files.size());
            sp->settings->setLibraryFolder ({});
            ok (fresh (false) == ":0", "no folder chosen yet: empty library");
            ok (fresh (true) == lib && fresh (false) == lib, "folder of an old project becomes the remembered one");
            sp->settings->setLibraryFolder (other);
            ok (fresh (false) == "sftune other folder:1", "new instance opens the folder chosen last");
            ok (fresh (true) == "sftune other folder:1", "so does a project saved with another folder");
            pump (700);
            { GlobalSettings again; ok (again.getLibraryFolder() == other, "folder survives a restart"); }
            other.deleteRecursively();
            ok (fresh (true) == lib && fresh (false) == ":0" && sp->settings->getLibraryFolder() == other, "remembered folder missing (unplugged drive): the project's one, and it is not forgotten");
            sp->chooseBrowseFolder (juce::File (argv[1]));
            for (int k = 0; k < 40 && (sp->isScanning() || sp->isIndexingPresets()); ++k) pump (25);
            ok (fresh (false) == lib, "choosing a folder remembers it");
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
            for (auto* c : ed->getChildren()) if (auto* te = dynamic_cast<juce::TextEditor*> (c)) if (te->getTooltip().isEmpty()) search = te;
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
        for (int i = 0; i < 40; ++i) { pump (25); if (sp->keyboardState.isNoteOn (Arpeggiator::previewChannel, 60)) previewed = true; if (previewed && ! sp->isLoading()) break; }
        ok (sp->getSoundFile().getFileName() == "sine.sf2", "recall slot 1 -> sine.sf2");
        ok ((int) voicesP->convertFrom0to1 (voicesP->getValue()) == 1, "recall slot 1 -> Max Voices = Mono");
        ok (sp->getOctave() == 1, "recall slot 1 -> octave +1");
        ok (previewed, "preview note (C4) played after recall");
        pump (900);
        ok (! sp->keyboardState.isNoteOn (Arpeggiator::previewChannel, 60), "preview note released");
        sp->recallQuickPreset (1);
        for (int i = 0; i < 40 && (sp->isLoading() || sp->getSoundFile() != files[0]); ++i) pump (50);
        ok (sp->getSoundFile() == files[0] && (int) voicesP->convertFrom0to1 (voicesP->getValue()) == 8, "recall slot 2 -> other file, 8 voices");
        sp->recallQuickPreset (0);
        for (int i = 0; i < 40 && sp->isLoading(); ++i) pump (50);
        pump (300);

        // ---- layers ----
        {
            sp->settings->setPreviewEnabled (false);
            auto settle = [&] { pump (50); for (int k = 0; k < 60 && sp->isAnyLayerLoading(); ++k) pump (25); pump (150); };
            auto set = [&] (const char* id, float v) { auto* prm = sp->apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            auto get = [&] (const char* id) { return sp->apvts.getRawParameterValue (id)->load(); };
            // plays key 69 for 0.5 s and returns the level at each asked frequency (Goertzel over the steady part)
            auto levels = [&] (std::vector<double> freqs)
            {
                std::vector<float> x;
                juce::AudioBuffer<float> b (2, 256);
                for (int blk = 0; blk < 140; ++blk)
                {
                    juce::MidiBuffer m;
                    if (blk == 0)  m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127), 0);
                    if (blk == 94) m.addEvent (juce::MidiMessage::noteOff (1, 69), 0);
                    sp->processBlock (b, m);
                    if (blk >= 40 && blk < 90) x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 256);
                }
                std::vector<double> out;
                for (double f : freqs)
                {
                    double re = 0, im = 0;
                    for (size_t n = 0; n < x.size(); ++n)
                    {
                        const double w = 0.5 - 0.5 * std::cos (2 * juce::MathConstants<double>::pi * (double) n / (double) x.size());
                        re += w * x[n] * std::cos (2 * juce::MathConstants<double>::pi * f * (double) n / 48000.0);
                        im += w * x[n] * std::sin (2 * juce::MathConstants<double>::pi * f * (double) n / 48000.0);
                    }
                    out.push_back (4.0 * std::sqrt (re * re + im * im) / (double) x.size());
                }
                return out;
            };
            sp->resetTuning();
            for (int i = 8; i < 16; ++i) sp->settings->clearSlot (i);
            set ("voices", 8); set ("glideTime", 0); set ("octave", 0); set ("gain", 0); set ("sustain", 1); set ("release", 0.01f);
            sp->loadSoundFileAsync (files[0]); settle();                 // Sine: 440 Hz
            const auto one = levels ({ 220, 440, 880 });
            ok (sp->getNumLayers() == 1 && one[1] > 0.1 && one[2] < 0.001, "one layer sounds as before");

            sp->addLayer(); settle();
            ok (sp->getNumLayers() == 2 && sp->getActiveLayer() == 1 && sp->getPresetNames().isEmpty(), "new layer is active and empty");
            ok (std::abs (levels ({ 440 })[0] / one[1] - 1.0) < 0.01, "an empty layer does not change the sound");
            sp->loadSoundFileAsync (files[1], 0, false, "000:001  Sine+Oct"); settle();     // 880 Hz
            set ("gain", -6.0206f); set ("attack", 0.002f);
            const auto two = levels ({ 440, 880 });
            ok (std::abs (two[0] / one[1] - 1.0) < 0.01 && std::abs (two[1] / one[1] - 0.5) < 0.02, "both layers sound; the gain knob only changes the active one");
            sp->setActiveLayer (0); pump (100);
            ok (get ("gain") == 0.0f && sp->getSoundFile() == files[0] && sp->getPresetIndex() == 0, "selecting layer 1 brings back its knobs and sound");
            const auto again = levels ({ 440, 880 });
            ok (std::abs (again[0] / two[0] - 1.0) < 0.01 && std::abs (again[1] / two[1] - 1.0) < 0.01, "switching the active layer does not change the sound");
            set ("octave", -1);
            const auto low = levels ({ 220, 440, 880 });
            ok (low[0] > 0.1 && low[1] < 0.001 && low[2] > 0.05, "octave is per layer");
            set ("octave", 0);

            // play mode / portamento is shared: set on layer 2, both layers slide together
            {
                auto justAfterSecondKey = [&]
                {
                    std::vector<float> x; juce::AudioBuffer<float> b (2, 256);
                    for (int blk = 0; blk < 120; ++blk)
                    {
                        juce::MidiBuffer m;
                        if (blk == 0)   m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 127), 0);
                        if (blk == 40)  m.addEvent (juce::MidiMessage::noteOn (1, 69, (juce::uint8) 127), 0);
                        if (blk == 90)  { m.addEvent (juce::MidiMessage::noteOff (1, 69), 0); m.addEvent (juce::MidiMessage::noteOff (1, 57), 0); }
                        sp->processBlock (b, m);
                        if (blk >= 45 && blk < 60) x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 256);
                    }
                    int crossings = 0; for (size_t n = 1; n < x.size(); ++n) if (x[n - 1] < 0 && x[n] >= 0) ++crossings;
                    return crossings * 48000.0 / (double) x.size();
                };
                sp->setActiveLayer (1); pump (50);
                set ("voices", 1); set ("glideTime", 2.0f); set ("attack", 0.003f);
                sp->setLayerMuted (1, true);
                const double layer1 = justAfterSecondKey();
                sp->setLayerMuted (1, false); sp->setLayerMuted (0, true);
                const double layer2 = justAfterSecondKey();
                sp->setLayerMuted (0, false);
                ok (layer1 > 200 && layer1 < 260 && layer2 > 400 && layer2 < 520, "portamento set on one layer: both layers glide");
                std::printf ("         just after A3 -> A4: %.0f Hz / %.0f Hz\n", layer1, layer2);
                sp->setActiveLayer (0); pump (50);
                ok (juce::roundToInt (get ("voices")) == 1 && std::abs (get ("glideTime") - 2.0f) < 0.01f && std::abs (get ("attack") - 0.003f) < 0.0005f,
                    "switching layers keeps the portamento and envelope knobs");

                // envelope set while layer 1 is active: layer 2 follows
                set ("voices", 8); set ("glideTime", 0); set ("sustain", 0.5f); set ("decay", 0.01f);
                const auto soft = levels ({ 440, 880 });
                ok (std::abs (soft[0] / two[0] - 0.5) < 0.02 && std::abs (soft[1] / two[1] - 0.5) < 0.02, "sustain changes both layers");
                set ("sustain", 1); set ("attack", 0.005f);
                set ("voices", 8); set ("glideTime", 0);
            }

            // presets: single sounds and layered sounds are separate
            sp->saveQuickPreset (2);
            sp->saveQuickPreset (8);
            ok (sp->settings->slotUsed (2) && sp->settings->slotUsed (8) && ! sp->settings->slotUsed (9) && ! sp->settings->getSlotXml (2).contains ("LAYERS"), "single and layer presets are stored separately");
            std::printf ("         names: '%s' / '%s'\n", sp->settings->getSlotName (2).toRawUTF8(), sp->settings->getSlotName (8).toRawUTF8());
            juce::MemoryBlock project; sp->getStateInformation (project);

            sp->setLayerMuted (1, true);
            ok (levels ({ 880 })[0] < 0.001, "muted layer is silent");
            sp->setLayerMuted (1, false);

            sp->setActiveLayer (1); pump (50);
            sp->recallQuickPreset (2); settle();
            ok (sp->getNumLayers() == 2 && sp->getActiveLayer() == 1 && sp->getSoundFile() == files[0] && get ("gain") == 0.0f && sp->getLayerFile (0) == files[0],
                "single preset replaces only the selected layer");
            ok (std::abs (levels ({ 440 })[0] / one[1] - 2.0) < 0.02, "same file in two layers: both sound");

            sp->removeLayer (0); settle();
            ok (sp->getNumLayers() == 1 && sp->getActiveLayer() == 0 && std::abs (levels ({ 440 })[0] / one[1] - 1.0) < 0.01, "removing a layer leaves the other one");
            sp->removeLayer (0);
            ok (sp->getNumLayers() == 1, "last layer cannot be removed");

            set ("gain", -20); sp->loadSoundFileAsync (files[3]); settle();
            sp->recallQuickPreset (8); settle();
            const auto recalled = levels ({ 440, 880 });
            ok (sp->getNumLayers() == 2 && sp->getLayerFile (0) == files[0] && sp->getLayerFile (1) == files[1] && sp->getLayerPresetIndex (1) == 1
                && std::abs (recalled[0] / two[0] - 1.0) < 0.01 && std::abs (recalled[1] / two[1] - 1.0) < 0.01, "layer preset brings back every layer with the same sound");

            // a layer preset the way v1.7.0 saved it: every layer with its own envelope / glide, layer 2 selected
            {
                auto xml = juce::parseXML (sp->settings->getSlotXml (8));
                auto* all = xml->getChildByName ("LAYERS");
                all->setAttribute ("active", 1);
                auto* l1 = all->getChildElement (0); auto* l2 = all->getChildElement (1);
                l1->setAttribute ("sustain", 0.25); l1->setAttribute ("glideTime", 0.4); l1->setAttribute ("voices", 5); l1->setAttribute ("useFileEnv", 0.0);
                l2->setAttribute ("sustain", 0.9);  l2->setAttribute ("glideTime", 0.0); l2->setAttribute ("voices", 9);
                for (auto* prm : xml->getChildWithTagNameIterator ("PARAM"))
                {
                    if (prm->getStringAttribute ("id") == "sustain")   prm->setAttribute ("value", 0.9);
                    if (prm->getStringAttribute ("id") == "glideTime") prm->setAttribute ("value", 0.0);
                    if (prm->getStringAttribute ("id") == "voices")    prm->setAttribute ("value", 9);
                    if (prm->getStringAttribute ("id") == "gain")      prm->setAttribute ("value", (double) l2->getDoubleAttribute ("gain"));
                }
                sp->settings->setSlot (15, "old", xml->toString());
                auto old = [&] { return std::abs (get ("sustain") - 0.25f) < 0.01f && std::abs (get ("glideTime") - 0.4f) < 0.01f && juce::roundToInt (get ("voices")) == 5; };
                sp->recallQuickPreset (15); settle();
                ok (old() && sp->getActiveLayer() == 1 && std::abs (get ("gain") + 6.0f) < 0.1f, "old layer preset: envelope and glide come from layer 1, gain stays per layer");
                sp->setActiveLayer (0); pump (50);
                ok (old(), "... also after selecting layer 1");
                set ("sustain", 0.6f);
                sp->saveQuickPreset (15); sp->recallQuickPreset (8); settle(); sp->recallQuickPreset (15); settle();
                ok (std::abs (get ("sustain") - 0.6f) < 0.01f, "saved again: keeps the new shared value");
                sp->settings->clearSlot (15);
            }

            sp->recallQuickPreset (8); sp->addLayer(); sp->removeLayer (0); settle();     // remove while things are in flight
            ok (sp->getNumLayers() == 2, "add / remove right after a recall");

            sp->addLayer(); sp->addLayer(); sp->addLayer(); sp->addLayer();
            ok (sp->getNumLayers() == 4, "at most 4 layers");
            sp->setStateInformation (project.getData(), (int) project.getSize()); settle();
            const auto reopened = levels ({ 440, 880 });
            ok (sp->getNumLayers() == 2 && std::abs (reopened[0] / two[0] - 1.0) < 0.01 && std::abs (reopened[1] / two[1] - 1.0) < 0.01, "project state restores the layers");

            load ("state", juce::File (argv[1])); settle();               // saved by a version without layers
            ok (sp->getNumLayers() == 1 && sp->getSoundFile().getFileName() == "sine.sf2", "project saved before layers existed opens as one sound");

            sp->recallQuickPreset (8); settle(); sp->addLayer(); sp->setLayerMuted (1, true); pump (200);
            // every press on a saved preset or an already selected row is heard
            {
                sp->settings->setPreviewEnabled (true);
                pump (900);
                auto peak = [&]
                {
                    float top = 0; juce::AudioBuffer<float> b (2, 256);
                    for (int k = 0; k < 60 && sp->isAnyLayerLoading(); ++k) pump (25);
                    for (int blk = 0; blk < 40; ++blk) { juce::MidiBuffer m; sp->processBlock (b, m); top = std::max (top, b.getMagnitude (0, 256)); }
                    return top;
                };
                auto quiet = [&] { pump (900); juce::AudioBuffer<float> b (2, 256); for (int blk = 0; blk < 200; ++blk) { juce::MidiBuffer m; sp->processBlock (b, m); } return b.getMagnitude (0, 256) < 0.001f; };
                juce::Array<juce::TextButton*> slots;
                for (auto* c : ed->getChildren())
                    if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->getTooltip().contains ("(right-click")) slots.add (b);
                bool all = slots.size() == 4;                              // singles 1-3, layer 1
                for (int round = 0; round < 2; ++round)
                    for (auto* b : slots) { all = quiet() && all; b->onClick(); all = peak() > 0.05f && all; }
                ok (all, "every saved single / layer preset button is heard, also when pressed twice");
                sp->recallQuickPreset (0); quiet();
                for (auto* c : ed->getChildren())
                    if (auto* lb = dynamic_cast<juce::ListBox*> (c))
                    {
                        const juce::Point<float> pos (60.0f, 10.0f);
                        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier,
                                                  1.0f, 0.0f, 0.0f, 0.0f, 0.0f, lb, lb, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
                        lb->getListBoxModel()->listBoxItemClicked (std::max (0, lb->getSelectedRow()), e);
                        ok (peak() > 0.05f, "clicking the selected row again is heard");
                        ok (quiet(), "and stops by itself");
                    }
                // a second preview is not cut off by the timer of the first
                sp->previewSound(); pump (450); sp->previewSound(); pump (350);
                ok (sp->keyboardState.isNoteOn (Arpeggiator::previewChannel, 60), "quick second press plays its full length");
                pump (700); ok (! sp->keyboardState.isNoteOn (Arpeggiator::previewChannel, 60), "and is released");
                sp->settings->setPreviewEnabled (false);
                sp->recallQuickPreset (8); settle(); sp->addLayer(); sp->setLayerMuted (1, true); pump (200);
            }

            // ---- undo / redo through the keyboard and the real controls ----
            {
                const auto ctrl = juce::ModifierKeys::commandModifier;
                auto undoKey = [&] { ed->keyPressed (juce::KeyPress ('z', ctrl, 0)); settle(); };
                auto redoKey = [&] { ed->keyPressed (juce::KeyPress ('y', ctrl, 0)); settle(); };
                auto button = [&] (const juce::String& t) -> juce::Button* { for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->getButtonText() == t) return b; return nullptr; };
                auto listNamed = [&] (const char* n) -> juce::ListBox* { for (auto* c : ed->getChildren()) if (auto* lb = dynamic_cast<juce::ListBox*> (c)) if (lb->getName() == n) return lb; return nullptr; };
                auto turn = [&] (const char* id, float v) { auto* prm = sp->apvts.getParameter (id); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); pump (800); };
                sp->recallQuickPreset (0); settle();                        // one layer, sine.sf2
                set ("gain", 0); set ("octave", 0); pump (100);
                while (sp->canUndo()) { sp->undo(); }  settle();             // empty the history
                sp->recallQuickPreset (0); settle(); set ("gain", 0); set ("octave", 0); pump (100);     // the preset has octave +1
                const auto start = sp->getSoundFile();

                listNamed ("Library")->selectRow (0); settle();              // 1: another file
                button ("+1")->onClick(); settle();                          // 2: octave
                turn ("gain", -12);                                          // 3: a knob
                button ("+ Add layer")->onClick(); settle();                 // 4: a layer
                listNamed ("Library")->selectRow (2); settle();              // 5: with a sound
                ok (sp->getNumLayers() == 2 && sp->getSoundFile() == files[2], "undo test: five changes made");
                set ("release", 0.7f); pump (100);                           // host automation: no step of its own
                undoKey(); ok (sp->getNumLayers() == 2 && sp->getSoundFile() == juce::File() && sp->getActiveLayer() == 1, "Ctrl+Z: layer 2 is empty again");
                undoKey(); ok (sp->getNumLayers() == 1 && sp->getSoundFile() == files[0] && std::abs (get ("gain") + 12) < 0.1f, "Ctrl+Z: layer gone");
                undoKey(); ok (std::abs (get ("gain")) < 0.1f && sp->getOctave() == 1, "Ctrl+Z: gain back");
                undoKey(); ok (sp->getOctave() == 0 && sp->getSoundFile() == files[0], "Ctrl+Z: octave back");
                undoKey(); ok (sp->getSoundFile() == start, "Ctrl+Z: first sound back");
                for (int i = 0; i < 5; ++i) redoKey();
                ok (sp->getNumLayers() == 2 && sp->getSoundFile() == files[2] && sp->getLayerFile (0) == files[0], "Ctrl+Y five times: everything again");

                const auto kept = sp->settings->getSlotXml (1);
                button ("Undo")->onClick(); settle();
                ok (sp->getSoundFile() == juce::File(), "Undo button");
                sp->changeSettings ([&] { sp->saveQuickPreset (1); });                  // what 'Overwrite' in the menu does
                ok (sp->settings->getSlotXml (1) != kept && ! sp->canRedo(), "a new change ends redo");
                undoKey(); ok (sp->settings->getSlotXml (1) == kept, "Ctrl+Z brings back an overwritten preset");
                sp->changeSettings ([&] { sp->settings->toggleFavourite (files[0]); });
                const bool starred = sp->settings->isFavourite (files[0]);
                undoKey(); ok (sp->settings->isFavourite (files[0]) != starred, "Ctrl+Z takes back a star");
                redoKey(); ok (sp->settings->isFavourite (files[0]) == starred, "Ctrl+Y puts it back"); undoKey();
                listNamed ("Library")->selectRow (4); settle();
                sp->settings->setSlot (5, "other track", "<x/>");            // saved by another instance of the plug-in
                undoKey(); ok (sp->settings->slotUsed (5) && sp->settings->slotUsed (8), "undo leaves presets saved elsewhere alone");
                sp->settings->clearSlot (5);
                auto* gainP = sp->apvts.getParameter ("gain");
                const float g0 = get ("gain");
                for (int i = 1; i <= 5; ++i) { gainP->beginChangeGesture(); gainP->setValueNotifyingHost (gainP->convertTo0to1 (g0 - (float) i)); gainP->endChangeGesture(); pump (50); }
                undoKey(); ok (std::abs (get ("gain") - g0) < 0.1f, "mouse wheel on a knob is one step");
                for (int i = 0; i < 300 && sp->canUndo(); ++i) sp->undo();
                settle(); undoKey();
                ok (! sp->canUndo(), "undo with an empty history is harmless");
                sp->recallQuickPreset (8); settle(); sp->addLayer(); sp->setLayerMuted (1, true); pump (200);
            }

            // envelope lock
            {
                while (sp->getNumLayers() > 1) sp->removeLayer (1);
                sp->loadSoundFileAsync (files[0]); settle(); sp->addLayer(); sp->loadSoundFileAsync (files[1]); settle();
                auto env = [&] (float a, float d, float s, float r, float file) { set ("attack", a); set ("decay", d); set ("sustain", s); set ("release", r); set ("useFileEnv", file); };
                auto isEnv = [&] (float a, float d, float s, float r, float file)
                { return std::abs (get ("attack") - a) < 0.01f && std::abs (get ("decay") - d) < 0.01f && std::abs (get ("sustain") - s) < 0.01f && std::abs (get ("release") - r) < 0.01f && std::abs (get ("useFileEnv") - file) < 0.1f; };
                env (0.1f, 0.2f, 0.3f, 0.4f, 1); set ("voices", 5);
                sp->saveQuickPreset (101); sp->saveQuickPreset (100);
                {   // the way v1.7.0 saved it
                    auto xml = juce::parseXML (sp->settings->getSlotXml (101));
                    for (auto* l : xml->getChildByName ("LAYERS")->getChildIterator()) { l->setAttribute ("attack", 0.1); l->setAttribute ("sustain", 0.3); l->setAttribute ("release", 0.4); }
                    sp->settings->setSlot (103, "old", xml->toString());
                }
                env (1, 2, 0.9f, 3, 0); set ("voices", 9); set ("envLock", 1);
                bool kept = true;
                for (int slot : { 101, 103 }) { sp->recallQuickPreset (slot); settle(); kept = kept && isEnv (1, 2, 0.9f, 3, 0) && get ("envLock") > 0.5f; }
                ok (kept && juce::roundToInt (get ("voices")) == 5 && sp->getNumLayers() == 2, "envelope lock: a layer preset changes everything but the envelope");
                while (sp->getNumLayers() > 1) sp->removeLayer (1);
                sp->recallQuickPreset (100); settle();
                ok (isEnv (1, 2, 0.9f, 3, 0), "... a single preset, too");
                set ("attack", 0.5f); sp->addUndoStep(); set ("attack", 0.7f); sp->undo(); settle();
                ok (std::abs (get ("attack") - 0.5f) < 0.01f, "... but undo still works on it");
                juce::MemoryBlock locked; sp->getStateInformation (locked);
                set ("envLock", 0); sp->recallQuickPreset (101); settle();
                ok (isEnv (0.1f, 0.2f, 0.3f, 0.4f, 1), "unlocked: presets bring their envelope");
                sp->saveQuickPreset (101);
                sp->setStateInformation (locked.getData(), (int) locked.getSize()); settle();
                ok (get ("envLock") > 0.5f && std::abs (get ("attack") - 0.5f) < 0.01f, "the project keeps the lock and the envelope");
                sp->recallQuickPreset (101); settle();
                ok (get ("envLock") > 0.5f, "a preset saved unlocked does not open the lock");
                set ("envLock", 0); set ("voices", 9); set ("voicesLock", 1); kept = true;
                for (int slot : { 101, 103, 100 }) { if (slot == 100) while (sp->getNumLayers() > 1) sp->removeLayer (1); sp->recallQuickPreset (slot); settle(); kept = kept && juce::roundToInt (get ("voices")) == 9 && std::abs (get ("sustain") - 0.3f) < 0.01f && get ("voicesLock") > 0.5f; }
                ok (kept, "voices lock: presets change everything but Max Voices");
                sp->getStateInformation (locked); set ("voicesLock", 0); sp->recallQuickPreset (100); settle();
                ok (juce::roundToInt (get ("voices")) == 5, "unlocked: presets bring their Max Voices");
                sp->setStateInformation (locked.getData(), (int) locked.getSize()); settle();
                ok (juce::roundToInt (get ("voices")) == 9 && get ("voicesLock") > 0.5f, "the project keeps the voices lock");
                set ("voicesLock", 0); env (0.005f, 0.01f, 1, 0.01f, 0); set ("voices", 8);
                for (int slot : { 100, 101, 103 }) sp->settings->clearSlot (slot);
            }

            // octave lock
            {
                auto oct = [&] { return juce::String (sp->getOctave()); };
                auto both = [&] { sp->setActiveLayer (0); auto a = oct(); sp->setActiveLayer (1); return a + "/" + oct(); };
                while (sp->getNumLayers() > 1) sp->removeLayer (1);
                sp->loadSoundFileAsync (files[0]); settle(); set ("octave", 0); sp->saveQuickPreset (100);
                sp->addLayer(); sp->loadSoundFileAsync (files[1]); settle(); set ("octave", 1); sp->saveQuickPreset (101);
                set ("octave", -2); sp->setActiveLayer (0); set ("octave", 2); set ("octaveLock", 1);
                sp->recallQuickPreset (101); settle();
                ok (both() == "2/-2" && get ("octaveLock") > 0.5f, "octave lock: a layer preset leaves the octave of every layer");
                sp->recallQuickPreset (100); settle(); ok (both() == "2/-2", "... a single preset inside a layered sound, too");
                sp->setActiveLayer (0); sp->removeLayer (1); set ("octave", -1);
                sp->recallQuickPreset (100); settle(); ok (sp->getOctave() == -1, "... and a single preset alone");
                sp->recallQuickPreset (101); settle(); ok (both() == "-1/-1", "layers added by a preset get the locked octave");
                juce::MemoryBlock locked; sp->getStateInformation (locked);
                set ("octaveLock", 0); sp->recallQuickPreset (101); settle(); ok (both() == "0/1", "unlocked: presets bring their octaves");
                sp->setStateInformation (locked.getData(), (int) locked.getSize()); settle();
                ok (both() == "-1/-1" && get ("octaveLock") > 0.5f, "the project keeps the octave lock");
                set ("octaveLock", 0); while (sp->getNumLayers() > 1) sp->removeLayer (1); set ("octave", 0);
                for (int slot : { 100, 101 }) sp->settings->clearSlot (slot);
            }

            // A4 shared by locked instances of one project; detune for each player
            {
                int projectA = 0, projectB = 0;
                sp->findProject = [&] { return (void*) &projectA; };
                auto player = [&] (int& project) { std::unique_ptr<juce::AudioProcessor> q (createPluginFilter()); dynamic_cast<SFTunePlayerProcessor*> (q.get())->findProject = [&project] { return (void*) &project; }; return q; };
                auto P = [] (std::unique_ptr<juce::AudioProcessor>& q) { return dynamic_cast<SFTunePlayerProcessor*> (q.get()); };
                auto val = [] (SFTunePlayerProcessor* q, const char* id) { return q->apvts.getRawParameterValue (id)->load(); };
                auto put = [] (SFTunePlayerProcessor* q, const char* id, float v) { auto* prm = q->apvts.getParameter (id); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); };
                auto is = [] (float a, float b) { return std::abs (a - b) < 0.05f; };
                auto a = player (projectA), b = player (projectA), other = player (projectB);
                pump (250);
                {
                    juce::Slider* knob = nullptr;
                    for (auto* c : ed->getChildren()) if (auto* k = dynamic_cast<juce::Slider*> (c)) if (k->getTooltip().startsWith ("Reference pitch")) knob = k;
                    auto at = [&] (double pos) { knob->setValue (knob->proportionOfLengthToValue (pos), juce::sendNotificationSync); return sp->getPitchOffset() * 100.0; };
                    const double left = at (0), right = at (1), quarter = at (0.25), middle = at (0.5);
                    std::printf ("         A4 knob: %.2f / %.2f / %.2f / %.2f cents\n", left, quarter, middle, right);
                    ok (std::abs (left + 50) < 0.01 && std::abs (right - 50) < 0.01 && std::abs (quarter + 25) < 0.25 && std::abs (middle) < 0.001 && is (get ("a4"), 440),
                        "A4 knob: -50 cents at the left end, 440 Hz in the middle, +50 at the right end");
                }
                put (P (a), "a4", 442);
                ok (is (val (P (a), "a4"), 442) && is (val (P (b), "a4"), 440), "A4 unlocked: each player for itself");
                P (a)->setA4Link (true); pump (50);
                ok (P (b)->isA4Linked() && sp->isA4Linked() && is (val (P (b), "a4"), 442) && is (get ("a4"), 442) && ! P (other)->isA4Linked() && is (val (P (other), "a4"), 440),
                    "A4 locked: every player of the project takes it over, another project does not");
                put (P (b), "a4", 432); pump (50);
                ok (is (val (P (a), "a4"), 432) && is (get ("a4"), 432) && is (val (P (other), "a4"), 440), "moving one moves all");
                std::thread ([&] { auto* prm = P (a)->apvts.getParameter ("a4"); prm->setValueNotifyingHost (prm->convertTo0to1 (435)); }).join();
                pump (300); ok (is (val (P (b), "a4"), 435), "automation moves all, too");
                put (P (a), "detune", 12.4f); put (P (a), "transpose", -5); pump (50);
                ok (is (val (P (a), "detune"), 12.0f) && is (val (P (b), "detune"), 0) && P (a)->getTranspose() == -5 && P (b)->getTranspose() == 0, "detune (whole cents) and transpose stay with their player");

                put (P (b), "gain", -3); pump (800); put (P (a), "a4", 443); pump (50);
                P (b)->undo(); pump (50);
                ok (is (val (P (b), "gain"), 0) && is (val (P (b), "a4"), 443) && is (val (P (a), "a4"), 443), "undo in one player does not pull A4 back");
                P (a)->undo(); pump (50);
                ok (is (val (P (a), "a4"), 435) && is (val (P (b), "a4"), 435), "undo of an A4 move moves all back");
                P (a)->redo(); pump (50); ok (is (val (P (b), "a4"), 443), "... and redo forward");

                P (b)->setA4Link (false); put (P (a), "a4", 441); pump (50);
                ok (is (val (P (b), "a4"), 443) && is (get ("a4"), 441), "unlocking one frees only that one");
                auto fresh = player (projectA); pump (250);
                ok (P (fresh)->isA4Linked() && is (val (P (fresh), "a4"), 441), "a new player joins the locked ones");
                juce::MemoryBlock state; P (a)->getStateInformation (state);
                put (P (a), "a4", 444); pump (50);
                auto copy = player (projectA); P (copy)->setStateInformation (state.getData(), (int) state.getSize()); pump (250);
                ok (is (val (P (copy), "a4"), 444) && is (val (P (a), "a4"), 444) && is (val (P (copy), "detune"), 12.0f), "a pasted copy joins instead of moving the others");
                auto reopened = player (projectB); P (reopened)->setStateInformation (state.getData(), (int) state.getSize()); pump (250);
                ok (P (reopened)->isA4Linked() && is (val (P (reopened), "a4"), 441) && is (val (P (reopened), "detune"), 12.0f) && P (reopened)->getTranspose() == -5 && is (val (P (other), "a4"), 440), "the project keeps A4, lock, detune and transpose");

                set ("detune", -7); set ("transpose", 3); sp->saveQuickPreset (100);
                ok (! sp->settings->getSlotXml (100).contains ("a4") && ! sp->settings->getSlotXml (100).contains ("detune") && ! sp->settings->getSlotXml (100).contains ("transpose"), "presets do not contain A4, detune and transpose");
                set ("a4", 430); set ("detune", 20); set ("transpose", 4); while (sp->getNumLayers() > 1) sp->removeLayer (1);
                for (int slot : { 100, 0, 8 }) { sp->recallQuickPreset (slot); settle(); }
                ok (is (get ("a4"), 430) && is (get ("detune"), 20) && sp->getTranspose() == 4 && sp->isA4Linked() && is (val (P (a), "a4"), 430), "presets do not change them");
                sp->settings->clearSlot (100);
                sp->setA4Link (false); set ("a4", 440); set ("detune", 0); set ("transpose", 0);
            }

            // tuning files stay in a list; the tuning shared by locked instances of one project
            {
                int projectA = 0, projectB = 0;
                const auto assets = juce::File (__FILE__).getSiblingFile ("assets");
                const auto e17 = assets.getChildFile ("17 equal divisions of 2_1.tun"), e19 = assets.getChildFile ("19 equal divisions of 2_1.scl"), e31 = assets.getChildFile ("31 equal divisions of 2_1 (2).scl");
                auto P = [] (std::unique_ptr<juce::AudioProcessor>& q) { return dynamic_cast<SFTunePlayerProcessor*> (q.get()); };
                auto player = [&] (int& project) { std::unique_ptr<juce::AudioProcessor> q (createPluginFilter()); P (q)->findProject = [&project] { return (void*) &project; }; return q; };
                auto put = [] (SFTunePlayerProcessor* q, const char* id, float v) { auto* prm = q->apvts.getParameter (id); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); };
                auto load = [&] (SFTunePlayerProcessor* q, const juce::File& f) { juce::String m; q->addTuningStep(); return q->loadTuningFile (f, m); };
                // divisions of the octave, from the pitches of the keys themselves; 0 if they are not equal steps with middle C on key 60
                auto edo = [] (SFTunePlayerProcessor* q, double key60 = 261.6255653)
                {
                    const double step = std::log2 (q->getKeyFrequency (61) / q->getKeyFrequency (60));
                    for (int k = 20; k < 110; ++k) if (std::abs (q->getKeyFrequency (k) / (key60 * std::exp2 ((k - 60) * step)) - 1) > 1e-5) return 0;
                    return juce::roundToInt (1 / step);
                };
                sp->findProject = [&] { return (void*) &projectA; };
                juce::MemoryBlock before; sp->getStateInformation (before);
                auto a = player (projectA), b = player (projectA), other = player (projectB); pump (250);
                auto& list = *sp->settings;
                auto has = [&] (const char* name) { for (auto& t : list.getTunings()) if (juce::File (t).getFileName() == name) return true; return false; };
                auto remembered = [&] (const char* name) { return list.tuningFolder().getChildFile (name); };

                bool right = load (P (a), e17) && edo (P (a)) == 17;
                right = right && load (P (a), e19) && edo (P (a)) == 19;
                right = right && load (P (a), e31) && edo (P (a)) == 31;
                ok (right, "17, 19 and 31 equal divisions from the user's files, middle C stays");
                ok (edo (P (b)) == 12 && edo (P (other)) == 12, "tuning unlocked: each player for itself");
                const int count = list.getTunings().size();
                load (P (a), e19); load (P (a), e19);
                ok (has ("17 equal divisions of 2_1.tun") && has ("19 equal divisions of 2_1.scl") && has ("31 equal divisions of 2_1 (2).scl") && list.getTunings().size() == count, "loaded files are in the list, once each");
                {
                    juce::ComboBox* box = nullptr;
                    for (auto* c : ed->getChildren()) if (auto* k = dynamic_cast<juce::ComboBox*> (c)) if (k->getTooltip().startsWith ("Tuning.")) box = k;
                    const double start = sp->getKeyFrequency (61);      // from the project opened above
                    pump (200); int id = 0, removeId = 0;      // the second one is in the menu "Remove from this list"
                    for (int i = 0; i < box->getNumItems(); ++i) if (box->getItemText (i).startsWith ("17 equal")) (id == 0 ? id : removeId) = box->getItemId (i);
                    box->setSelectedId (id, juce::sendNotificationSync); pump (200);
                    const bool chosen = id != 0 && edo (sp) == 17 && box->getText().startsWith ("17 equal");
                    box->setSelectedId (1, juce::sendNotificationSync); pump (200);
                    ok (chosen && edo (sp) == 12 && box->getText() == "12-TET", "choosing from the list, and 12-TET");
                    sp->undo(); pump (200); const bool back = edo (sp) == 17; sp->undo(); pump (200);
                    ok (back && std::abs (sp->getKeyFrequency (61) - start) < 1e-6, "undo of both");
                    box->setSelectedId (id, juce::sendNotificationSync); pump (200);
                    box->setSelectedId (removeId, juce::sendNotificationSync); pump (200);
                    const bool removed = ! has ("17 equal divisions of 2_1.tun") && list.getTunings().size() == count - 1 && edo (sp) == 17 && box->getTextWhenNothingSelected().contains ("17");
                    load (sp, e17); pump (200); ok (removed && has ("17 equal divisions of 2_1.tun") && ! box->getWantsKeyboardFocus(), "Remove from this list keeps the current tuning; loading the file again puts it back");
                    sp->resetTuning();
                }
                {
                    // the original is gone, or another file has its name
                    const auto dir = juce::File::createTempFile ("tunings"); dir.createDirectory();
                    const auto f = dir.getChildFile ("mine.scl"); e31.copyFileTo (f);
                    auto t = player (projectB); load (P (t), f);
                    juce::MemoryBlock state; P (t)->getStateInformation (state);
                    e19.copyFileTo (f); load (P (t), f);
                    const bool both = has ("mine.scl") && has ("mine (2).scl") && edo (P (t)) == 19;
                    const auto map = dir.getChildFile ("keys.kbm"); assets.getChildFile ("whitekeys.kbm").copyFileTo (map);
                    load (P (t), assets.getChildFile ("just.scl")); load (P (t), map);
                    const double mapped = P (t)->getKeyFrequency (64);
                    juce::MemoryBlock state2; P (t)->getStateInformation (state2);
                    dir.deleteRecursively();
                    auto r = player (projectB); P (r)->setStateInformation (state.getData(), (int) state.getSize()); pump (250);
                    ok (both && edo (P (r)) == 31, "a project finds its tuning although the file was deleted");
                    P (r)->setStateInformation (state2.getData(), (int) state2.getSize()); pump (100);
                    const bool found = std::abs (P (r)->getKeyFrequency (64) - mapped) < 1e-6 && P (r)->getKeyFrequency (61) <= 0;
                    load (P (r), e19); load (P (r), remembered ("just + keys.scl"));
                    ok (found && std::abs (P (r)->getKeyFrequency (64) - mapped) < 1e-6 && P (r)->getKeyFrequency (61) <= 0, "... also with a keyboard mapping, which stays with its scale in the list");
                    list.forgetTuning (remembered ("mine.scl").getFullPathName());
                    P (r)->setStateInformation (state.getData(), (int) state.getSize()); pump (100);
                    ok (! has ("mine.scl") && edo (P (r)) == 31, "removed from the list: projects still open with it, and it stays off the list");
                    list.saveNow(); GlobalSettings again;
                    ok (again.getTunings() == list.getTunings() && again.getTunings().size() >= 5, "the list survives a restart");
                }

                load (P (a), e17); P (a)->setTuningLink (true); pump (50);
                ok (edo (P (b)) == 17 && edo (sp) == 17 && P (b)->isTuningLinked() && sp->isTuningLinked() && edo (P (other)) == 12 && ! P (other)->isTuningLinked(), "tuning locked: every player of the project takes it over, another project does not");
                load (P (b), e19); ok (edo (P (a)) == 19 && edo (sp) == 19 && edo (P (other)) == 12, "changing one changes all");
                put (P (a), "baseFreq", 270); pump (300);
                ok (edo (P (b), 270) == 19 && edo (sp, 270) == 19, "base frequency, too");
                put (P (a), "baseFreq", 261.6255653f); pump (300);
                P (b)->resetTuning(); const bool equal = edo (P (a)) == 12; load (P (b), e31); ok (equal && edo (P (a)) == 31, "12-TET and back");

                put (P (b), "gain", -3); pump (800); load (P (a), e17); pump (800);
                P (b)->undo(); pump (50); ok (edo (P (b)) == 17 && edo (P (a)) == 17, "undo in one player does not pull the tuning back");
                P (a)->undo(); pump (50); const bool undone = edo (P (a)) == 31 && edo (P (b)) == 31;
                P (a)->redo(); pump (50); ok (undone && edo (P (a)) == 17 && edo (P (b)) == 17, "undo / redo of a tuning change works for all");

                P (other)->saveQuickPreset (100); while (sp->getNumLayers() > 1) sp->removeLayer (1);
                for (int slot : { 100, 0, 8 }) { sp->recallQuickPreset (slot); settle(); }
                ok (edo (sp) == 17 && edo (P (a)) == 17 && sp->isTuningLinked(), "presets leave a locked tuning alone");
                load (P (other), e19); P (other)->saveQuickPreset (100); P (other)->resetTuning(); P (other)->recallQuickPreset (100); settle();
                ok (edo (P (other)) == 19 && edo (sp) == 17, "unlocked: single presets bring their tuning");
                {
                    // slot 101 is a layer preset
                    auto* o = P (other);
                    put (o, "baseFreq", 270); pump (300); o->saveQuickPreset (101);
                    const auto xml = list.getSlotXml (101);
                    ok (xml.isNotEmpty() && ! xml.contains ("19 equal") && ! xml.contains ("tuning") && ! xml.contains ("kbmFile") && ! xml.contains ("baseNote") && ! xml.contains ("baseFreq"), "layer presets do not contain the tuning");
                    put (o, "baseFreq", 261.6255653f); pump (300);
                    // the same preset as earlier versions wrote it
                    auto old = juce::parseXML (xml);
                    old->setAttribute ("tuningFile", e19.getFullPathName()); old->setAttribute ("kbmFile", "");
                    auto* f = old->createNewChildElement ("PARAM"); f->setAttribute ("id", "baseFreq"); f->setAttribute ("value", 270.0);
                    bool same = true;
                    for (const bool earlier : { false, true })
                    {
                        if (earlier) list.setSlot (101, "old", old->toString());
                        load (o, e31); o->recallQuickPreset (101); settle(); pump (300); same = same && edo (o) == 31;
                        load (o, e17); o->recallQuickPreset (101); settle(); pump (300); same = same && edo (o) == 17;
                        o->resetTuning(); o->recallQuickPreset (101); settle(); pump (300); same = same && edo (o) == 12 && o->getTuningFile() == juce::File();
                    }
                    ok (same, "layer presets, also ones saved by earlier versions, leave the tuning alone");
                    list.clearSlot (101);
                }
                list.clearSlot (100);

                juce::MemoryBlock state; P (a)->getStateInformation (state);
                load (P (a), e31);
                auto fresh = player (projectA), copy = player (projectA); P (copy)->setStateInformation (state.getData(), (int) state.getSize()); pump (300);
                ok (P (fresh)->isTuningLinked() && edo (P (fresh)) == 31 && edo (P (copy)) == 31 && edo (P (a)) == 31, "new and pasted players join the locked ones");
                int projectC = 0; auto reopened = player (projectC); P (reopened)->setStateInformation (state.getData(), (int) state.getSize()); pump (250);
                ok (P (reopened)->isTuningLinked() && edo (P (reopened)) == 17 && edo (P (a)) == 31, "the project keeps the tuning and its lock");
                P (b)->setTuningLink (false); load (P (a), e19);
                ok (edo (P (b)) == 31 && edo (sp) == 19 && sp->isTuningLinked(), "unlocking one frees only that one");
                P (b)->undo(); pump (50); ok (P (b)->isTuningLinked() && edo (P (b)) == 19 && edo (P (a)) == 19, "undo of unlocking joins the others again");
                sp->setTuningLink (false); sp->setStateInformation (before.getData(), (int) before.getSize()); settle();
            }

            // folders and stars for the user's own presets
            {
                auto& st = *sp->settings;
                const juce::ModifierKeys ctrl (juce::ModifierKeys::ctrlModifier);
                auto undoKey = [&] { ed->keyPressed (juce::KeyPress ('z', ctrl, 0)); settle(); };
                auto shownSlots = [&] { std::vector<juce::TextButton*> v; for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::TextButton*> (c)) if (b->isVisible() && b->getTooltip().contains ("(right-click")) v.push_back (b); return v; };
                auto saveButton = [&] (const char* tip) -> juce::Button* { for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->isVisible() && b->getTooltip().startsWith (tip)) return b; return nullptr; };
                auto button = [&] (const juce::String& t) -> juce::Button* { for (auto* c : ed->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->isVisible() && b->getButtonText() == t) return b; return nullptr; };
                juce::Component* tabs = nullptr;
                for (auto* c : ed->getChildren()) if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (c)) if (t->getTooltip().startsWith ("Folders for")) tabs = c;
                auto mouse = [&] (juce::Component* c, juce::Point<float> pos)
                {
                    c->mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, c, c,
                                    juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false });
                    pump (100);
                };
                juce::TextEditor* search = nullptr;
                for (auto* c : ed->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (c)) if (t->getTooltip().startsWith ("Looks in all")) search = t;

                sp->recallQuickPreset (8); settle();
                const auto oldSlots = st.usedSlots();
                ok (oldSlots == std::vector<int> { 0, 1, 2, 8 } && shownSlots().size() == 4 && st.getPresetFolders().isEmpty(), "presets from before folders existed are all there");
                sp->changeSettings ([&] { st.addPresetFolder ("Pads"); });
                sp->changeSettings ([&] { st.addPresetFolder ("Bass"); st.setSlotFolder (1, "Bass"); });
                ok (! st.addPresetFolder (" Bass ") && ! st.addPresetFolder ("  ") && st.getPresetFolders() == juce::StringArray { "Bass", "Pads" }, "folders: sorted, no doubles, no empty names");
                pump (100);
                mouse (tabs, { 70.0f, 8.0f });
                ok (st.getShownFolder() == "Bass" && shownSlots().size() == 1, "a click on a folder shows only what is in it");
                for (int i = 0; i < 12; ++i) { if (saveButton ("Save the selected") == nullptr) button (">")->onClick(); saveButton ("Save the selected")->onClick(); pump (30); }
                saveButton ("Save all layers")->onClick(); pump (50);
                int inBass = 0; bool kinds = true;
                for (int i : st.usedSlots()) if (st.getSlotFolder (i) == "Bass") { ++inBass; kinds = kinds && st.getSlotXml (i).contains ("<LAYERS") == GlobalSettings::isLayerSlot (i); }
                ok (inBass == 14 && kinds && st.usedSlots().size() == 17, "more than 8 presets; new ones go into the shown folder");
                button ("<")->onClick();
                ok (shownSlots().size() == 9 && button (">") != nullptr, "first page: 8 singles, 1 layer preset");
                auto* first = shownSlots()[0];
                mouse (first, { (float) first->getWidth() - 10.0f, 9.0f });
                ok (st.isSlotFavourite (1) && sp->canUndo(), "a click on the star makes a preset a favorite");
                undoKey(); ok (! st.isSlotFavourite (1), "Ctrl+Z takes the star back");
                mouse (first, { (float) first->getWidth() - 10.0f, 9.0f });
                sp->changeSettings ([&] { st.toggleSlotFavourite (8); });
                juce::ToggleButton* favs = nullptr;
                for (auto* c : ed->getChildren()) if (auto* t = dynamic_cast<juce::ToggleButton*> (c)) if (t->getButtonText() == "Favorites only" && t->getX() > ed->getWidth() / 2) favs = t;
                favs->setToggleState (true, juce::dontSendNotification); favs->onClick();
                ok (shownSlots().size() == 1 && saveButton ("Save the selected") == nullptr, "favorites only, inside the folder");
                mouse (tabs, { 10.0f, 8.0f });
                ok (shownSlots().size() == 2, "favorites only, in all folders");
                favs->setToggleState (false, juce::dontSendNotification); favs->onClick();
                st.renameSlot (2, "Warm Organ"); pump (100);
                search->setText ("orG WARM", juce::sendNotificationSync); pump (50);
                ok (shownSlots().size() == 1 && shownSlots()[0]->getTooltip().startsWith ("Warm Organ"), "search in the presets");
                search->setText ({}, juce::sendNotificationSync); pump (50);

                bool renamed = false;
                sp->changeSettings ([&] { renamed = st.renamePresetFolder ("Bass", "Low"); });
                int inLow = 0; for (int i : st.usedSlots()) if (st.getSlotFolder (i) == "Low") ++inLow;
                ok (renamed && inLow == 14 && ! st.renamePresetFolder ("Low", "Pads"), "renaming a folder takes its presets along");
                sp->changeSettings ([&] { st.removePresetFolder ("Low"); });
                ok (st.usedSlots().size() == 17 && st.getSlotFolder (1).isEmpty() && st.getPresetFolders().size() == 1, "deleting a folder keeps its presets");
                undoKey(); inLow = 0; for (int i : st.usedSlots()) if (st.getSlotFolder (i) == "Low") ++inLow;
                ok (inLow == 14 && st.getPresetFolders().size() == 2, "Ctrl+Z brings the folder back");
                const int last = st.usedSlots().back();
                sp->changeSettings ([&] { st.clearSlot (last); });
                ok (! st.slotUsed (last), "preset deleted");
                undoKey(); ok (st.slotUsed (last) && st.getSlotFolder (last) == "Low", "Ctrl+Z brings a deleted preset back into its folder");
                {
                    GlobalSettings other;       // as after a restart (the file is written half a second after a change)
                    pump (900);
                    GlobalSettings reread;
                    ok (reread.usedSlots() == st.usedSlots() && reread.getPresetFolders() == st.getPresetFolders() && reread.isSlotFavourite (1) && reread.getSlotFolder (1) == "Low", "folders and stars survive a restart");
                }
                // sorting in the organizer
                {
                    using Details = juce::DragAndDropTarget::SourceDetails;
                    button ("Organize...")->onClick(); pump (50);
                    juce::Component* organizer = nullptr;
                    for (auto* c : ed->getChildren()) for (auto* d : c->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (d)) if (b->getButtonText() == "+ Save this sound") organizer = c;
                    juce::DragAndDropTarget* grid = nullptr; juce::Component* cards = nullptr;
                    for (auto* c : organizer->getChildren()) if (auto* v = dynamic_cast<juce::Viewport*> (c))
                    { if (auto* t = dynamic_cast<juce::DragAndDropTarget*> (v->getViewedComponent())) grid = t; else cards = v->getViewedComponent(); }
                    auto* gridC = dynamic_cast<juce::Component*> (grid);
                    auto numCards = [&] { int n = 0; for (auto* c : cards->getChildren()) if (c->isVisible()) ++n; return n; };
                    const int unsorted = numCards();
                    for (auto* d : organizer->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (d)) if (b->getButtonText() == "+ Save this sound") b->onClick();
                    const int added = [&] { int n = 0; for (int i : st.usedSlots()) if (! GlobalSettings::isLayerSlot (i)) n = i; return n; }();
                    ok (numCards() == unsorted + 1 && st.getSlotFolder (added).isEmpty(), "organizer: one tap saves the sound as unsorted");
                    auto drop = [&] (int column, int row)       // tiles: All, Unsorted / Low, Pads / + New folder
                    {
                        Details d ("SF Tune preset " + juce::String (added), cards->getChildComponent (0), { gridC->getWidth() / 4 * (1 + 2 * column), 22 + 44 * row });
                        if (grid->isInterestedInDragSource (d)) { grid->itemDragMove (d); grid->itemDropped (d); }
                        pump (50);
                    };
                    drop (1, 1); ok (st.getSlotFolder (added) == "Pads" && numCards() == unsorted, "dropped on a folder: moved there");
                    drop (0, 0); ok (st.getSlotFolder (added) == "Pads", "dropped on 'All': nothing happens");
                    drop (1, 0); ok (st.getSlotFolder (added).isEmpty() && numCards() == unsorted + 1, "dropped on 'Unsorted': out of the folder");
                    undoKey(); ok (st.getSlotFolder (added) == "Pads", "Ctrl+Z puts it back");
                    mouse (gridC, { (float) gridC->getWidth() * 0.75f, 66.0f });
                    ok (numCards() == 1, "a click on a folder tile opens it");
                    for (auto* d : organizer->getChildren()) if (auto* b = dynamic_cast<juce::Button*> (d)) if (b->getButtonText() == "Close") b->onClick();
                    ok (! organizer->isVisible(), "organizer closes");
                }
                sp->recallQuickPreset (st.usedSlots()[5]); settle();
                ok (sp->getSoundFile() != juce::File(), "a preset beyond the old 8 can be recalled");
                for (int i : std::vector<int> (st.usedSlots())) if (i > 8 && i % 3 == 0) st.setSlotFolder (i, "Pads");
                st.addPresetFolder (juce::CharPointer_UTF8 ("\xe3\x82\xaa\xe3\x83\xab\xe3\x82\xac\xe3\x83\xb3"));
                pump (200);
            }

            // playing on two channels while switching presets, layers and Max Voices: nothing may hang
            {
                while (sp->getNumLayers() > 1) sp->removeLayer (1);
                sp->resetTuning(); set ("arpOn", 0); set ("glideTime", 0); set ("release", 0.02f); set ("sustain", 1); set ("gain", 0); set ("octave", 0);
                auto layerPreset = [&] (int slot, int first, float voices)      // second layer: always the same sound
                {
                    while (sp->getNumLayers() > 1) sp->removeLayer (1);
                    sp->loadSoundFileAsync (files[first]); settle(); sp->addLayer(); sp->loadSoundFileAsync (files[0]); settle();
                    set ("voices", voices); sp->saveQuickPreset (slot);
                };
                layerPreset (101, 1, 1); layerPreset (103, 2, 32); layerPreset (105, 3, 1);
                juce::AudioBuffer<float> b (2, 256);
                auto run = [&] (juce::MidiBuffer m, int blocks) { for (int k = 0; k < blocks; ++k) { sp->processBlock (b, m); m.clear(); } };
                auto on  = [] (int ch, int n) { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (ch, n, (juce::uint8) 100), 0); return m; };
                auto off = [] (int ch, int n) { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOff (ch, n), 0); return m; };
                auto silentSoon = [&] { for (int t = 0; t < 14; ++t) { pump (50); run ({}, 10); } run ({}, 40); return b.getMagnitude (0, 256) < 0.0005f; };

                sp->recallQuickPreset (101); settle(); run ({}, 4);             // Mono; the preview is sounding
                run (on (9, 65), 10); run (off (9, 65), 10);
                sp->recallQuickPreset (103); settle(); run ({}, 4);             // 32 voices, same second layer
                ok (silentSoon(), "key during the preview in Mono, then another preset: no hanging note");

                juce::Random rng (3);
                int hanging = 0;
                for (int round = 0; round < 15; ++round)
                {
                    std::set<std::pair<int, int>> down;
                    for (int i = 0; i < 25; ++i)
                    {
                        const std::pair<int, int> k (rng.nextBool() ? 9 : 1, 60 + rng.nextInt (6));
                        switch (rng.nextInt (8))
                        {
                            case 0: case 1: case 2: run (on (k.first, k.second), 3); down.insert (k); break;
                            case 3: case 4: run (off (k.first, k.second), 3); down.erase (k); break;
                            case 5: sp->recallQuickPreset (101 + 2 * rng.nextInt (3)); pump (25); run ({}, 3); break;
                            case 6: set ("voices", rng.nextBool() ? 1.0f : 8.0f); break;
                            default: if (sp->getNumLayers() < 3) sp->addLayer(); else sp->removeLayer (rng.nextInt (3)); run ({}, 2); break;
                        }
                    }
                    for (auto& k : down) run (off (k.first, k.second), 1);
                    if (! silentSoon()) { ++hanging; sp->stopAllNotes(); run ({}, 60); }
                }
                ok (hanging == 0, "15 random performances with preset changes: silence once the keys are up");
                for (int slot : { 101, 103, 105 }) sp->settings->clearSlot (slot);
            }

            // arpeggiator inside the plug-in: host tempo and position, presets leave it alone, projects keep it
            {
                struct Head : juce::AudioPlayHead
                {
                    double ppq = 0;
                    juce::Optional<PositionInfo> getPosition() const override
                    { PositionInfo i; i.setBpm (60.0); i.setPpqPosition (ppq); i.setIsPlaying (playing); return i; }
                    bool playing = true;
                } head;
                const auto before = sp->apvts.copyState();
                while (sp->getNumLayers() > 1) sp->removeLayer (1);
                sp->recallQuickPreset (0); settle();
                sp->resetTuning(); set ("voices", 8); set ("glideTime", 0);      // the preset has 19-EDO and Mono
                set ("octave", 0); set ("gain", 0); set ("attack", 0.001f); set ("release", 0.01f); set ("sustain", 1);
                set ("arpOn", 1); set ("arpMode", 2); set ("arpRate", 5); set ("arpLength", 0.4f); pump (50);     // up + down, 1/4 = 1 s at 60 bpm
                sp->setPlayHead (&head);
                std::vector<float> x; juce::AudioBuffer<float> b (2, 480);
                for (int blk = 0; blk < 300; ++blk)
                {
                    juce::MidiBuffer m; head.ppq = blk * 0.01;
                    if (blk == 0) for (int n : { 69, 73, 76 }) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
                    sp->processBlock (b, m);
                    x.insert (x.end(), b.getReadPointer (0), b.getReadPointer (0) + 480);
                }
                // playback stops with keys down, the pedal down and no note-offs from the host
                auto stopsAfter = [&] (bool arpOn, float voices, bool pedal)
                {
                    set ("arpOn", arpOn ? 1.0f : 0.0f); set ("voices", voices);
                    head.playing = true;
                    float during = 0;
                    for (int blk = 0; blk < 50; ++blk)
                    {
                        juce::MidiBuffer m; head.ppq = blk * 0.01;
                        if (blk == 0) { if (pedal) m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0); for (int n : { 69, 73 }) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0); }
                        if (blk == 5 && pedal) for (int n : { 69, 73 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
                        sp->processBlock (b, m);
                        if (blk < 15) during = std::max (during, b.getMagnitude (0, 480));
                    }
                    head.playing = false;
                    for (int blk = 0; blk < 150; ++blk) { juce::MidiBuffer m; sp->processBlock (b, m); }
                    return during > 0.02f && b.getMagnitude (0, 480) < 0.0005f;
                };
                bool stops = true;
                for (bool arpOn : { false, true }) for (float voices : { 1.0f, 8.0f }) for (bool pedal : { false, true }) stops = stopsAfter (arpOn, voices, pedal) && stops;
                ok (stops, "stopping playback ends every note (mono, poly, arpeggiator, pedal)");
                {
                    set ("arpOn", 0);
                    auto hold = [&] { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (9, 69, (juce::uint8) 100), 0); for (int k = 0; k < 20; ++k) { sp->processBlock (b, m); m.clear(); } return b.getMagnitude (0, 480) > 0.02f; };
                    auto silent = [&] { juce::MidiBuffer m; for (int k = 0; k < 60; ++k) sp->processBlock (b, m); return b.getMagnitude (0, 480) < 0.0005f; };
                    for (auto* c : ed->getChildren()) if (auto* t = dynamic_cast<juce::Button*> (c)) if (t->getButtonText() == "Stop sound") { const bool on = hold(); t->onClick(); ok (on && silent(), "Stop sound button"); }
                    const bool on = hold(); { juce::MidiBuffer m; sp->processBlockBypassed (b, m); }
                    ok (on && silent() && hold(), "nothing left sounding after a bypass, and it plays again");
                    sp->stopAllNotes(); silent();
                }
                set ("arpOn", 1); set ("voices", 8);
                sp->setPlayHead (nullptr);
                auto freq = [&] (double t) { int c = 0; const int s0 = (int) (t * 48000); for (int i = s0 + 1; i < s0 + 9600; ++i) if (x[(size_t) i - 1] < 0 && x[(size_t) i] >= 0) ++c; return c * 5.0; };
                auto level = [&] (double t) { float top = 0; for (int i = 0; i < 9600; ++i) top = std::max (top, std::abs (x[(size_t) (t * 48000) + (size_t) i])); return top; };
                ok (std::abs (freq (0.1) - 440) < 8 && std::abs (freq (1.1) - 554) < 8 && std::abs (freq (2.1) - 659) < 8, "arpeggio follows the host's tempo");
                ok (level (0.1) > 0.02f && level (0.6) < 0.002f && level (1.6) < 0.002f, "note length 40 %: silence between the notes");
                { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::allNotesOff (1), 0); sp->processBlock (b, m); }

                auto isArp = [&] (float on, int mode, float length) { return std::abs (get ("arpOn") - on) < 0.1f && juce::roundToInt (get ("arpMode")) == mode && std::abs (get ("arpLength") - length) < 0.01f; };
                sp->saveQuickPreset (101);                                          // with this arpeggio
                {
                    auto xml = juce::parseXML (sp->settings->getSlotXml (101));     // the same without: from before v1.9.0
                    for (auto* e = xml->getFirstChildElement(); e != nullptr;)
                    { auto* next = e->getNextElement(); if (e->getStringAttribute ("id").startsWith ("arp")) xml->removeChildElement (e, true); e = next; }
                    sp->settings->setSlot (103, "old", xml->toString());
                }
                set ("arpOn", 0); set ("arpMode", 1); set ("arpLength", 1.3f); set ("arpLock", 1);
                sp->recallQuickPreset (101); settle();
                ok (isArp (0, 1, 1.3f) && get ("arpLock") > 0.5f, "arpeggiator lock: a preset leaves it as it is");
                set ("arpLock", 0); sp->recallQuickPreset (103); settle();
                ok (isArp (0, 1, 1.3f), "a preset from before there was an arpeggiator leaves it as it is");
                set ("envLock", 1); sp->recallQuickPreset (101); settle();
                ok (isArp (1, 2, 0.4f) && get ("arpLock") < 0.5f, "unlocked: presets bring their arpeggio (the envelope lock is separate)");
                set ("envLock", 0); sp->settings->clearSlot (101); sp->settings->clearSlot (103);
                sp->recallQuickPreset (8); settle();
                set ("arpOn", 1); set ("arpMode", 2); set ("arpLength", 0.4f);
                juce::MemoryBlock saved; sp->getStateInformation (saved);
                set ("arpOn", 0); set ("arpLength", 1);
                sp->setStateInformation (saved.getData(), (int) saved.getSize()); settle();
                ok (get ("arpOn") > 0.5f && std::abs (get ("arpLength") - 0.4f) < 0.01f, "the project keeps the arpeggiator");
                sp->addUndoStep(); set ("arpLength", 1.5f); pump (50); sp->undo(); settle();
                ok (std::abs (get ("arpLength") - 0.4f) < 0.01f, "undo covers the arpeggiator");
                sp->addLayer(); pump (200);
            }

            const juce::Component* chip = nullptr;
            int chips = 0;
            for (auto* c : ed->getChildren()) if (auto* t = dynamic_cast<juce::SettableTooltipClient*> (c)) if (t->getTooltip().startsWith ("Layer ") && c->isVisible()) { ++chips; chip = c; }
            ok (chips == 3 && chip->getWidth() > 80, "editor shows one chip per layer");
        }
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (argv[2]); out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    {
        ed->setSize (980, 740);
        juce::File small (juce::String (argv[2]) + ".small.png"); small.deleteFile();
        juce::FileOutputStream s (small);
        juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), s);

        juce::String msg;                   // with a .scl two more knobs appear
        dynamic_cast<SFTunePlayerProcessor*> (ed->getAudioProcessor())->loadTuningFile (juce::File (__FILE__).getSiblingFile ("assets/31 equal divisions of 2_1 (2).scl"), msg);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        juce::File scala (juce::String (argv[2]) + ".scl.png"); scala.deleteFile();
        juce::FileOutputStream s2 (scala);
        juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f), s2);
    }
    std::printf ("snapshot %dx%d\n", img.getWidth(), img.getHeight());
    ed.reset();
    return 0;
}

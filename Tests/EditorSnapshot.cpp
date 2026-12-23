#include <juce_audio_processors/juce_audio_processors.h>
#include <cstdio>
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

        // favourites
        for (int i = 0; i < 8; ++i) sp->settings->clearSlot (i);
        if (sp->settings->isFavourite (files[3])) sp->settings->toggleFavourite (files[3]);
        sp->settings->toggleFavourite (files[3]);
        sp->settings->toggleFavourite (files[5]);
        ok (sp->settings->isFavourite (files[3]) && sp->settings->isFavourite (files[5]) && ! sp->settings->isFavourite (files[4]), "favourites toggle");

        // quick presets: slot 1 = sine + Mono ; slot 2 = another file + 8 voices
        voicesP->setValueNotifyingHost (voicesP->convertTo0to1 (1));
        sp->saveQuickPreset (0);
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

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
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (argv[2]); out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot %dx%d\n", img.getWidth(), img.getHeight());
    ed.reset();
    return 0;
}

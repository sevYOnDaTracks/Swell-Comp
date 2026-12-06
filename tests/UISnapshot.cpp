// Swell Comp — renders the editor to PNG with real audio running through the processor:
// main screen at 100 % and 75 %, Analyze result, Advanced panel, preset browser.
// Preferences and user presets go to a temporary folder that is deleted at the end.
//
// usage: SwellCompUISnapshot <output folder> <audio file> [more audio files, played one after the other]
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ui/UiPrefs.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace
{
juce::AudioBuffer<float> loadAudio (const juce::File& f, double& sr)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    juce::AudioBuffer<float> b;
    if (r == nullptr) return b;
    sr = r->sampleRate;
    b.setSize (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    return b;
}

void save (juce::Component& c, const juce::File& out)
{
    const auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    juce::PNGImageFormat png;
    out.deleteFile();
    juce::FileOutputStream os (out);
    if (os.openedOk()) png.writeImageToStream (img, os);
    std::printf ("  %s  %d x %d\n", out.getFileName().toRawUTF8(), img.getWidth(), img.getHeight());
}
} // namespace

int main (int argc, char** argv)
{
    swell::Licence::unlockForTesting();   // offline tools run without a licence file
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3) { std::printf ("usage: SwellCompUISnapshot <outdir> <audio> [audio...]\n"); return 2; }
    const juce::File outDir (juce::String::fromUTF8 (argv[1]));
    outDir.createDirectory();

    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SwellCompSnapshot-" + juce::String (juce::Time::currentTimeMillis()));
    temp.createDirectory();
    swell::ui::setPrefsFileForTesting (temp.getChildFile ("prefs.settings"));

    double sr = 48000.0;
    juce::AudioBuffer<float> audio (2, 0);
    for (int a = 2; a < argc; ++a)
    {
        double fileSr = 0;
        auto part = loadAudio (juce::File (juce::String::fromUTF8 (argv[a])), fileSr);
        if (part.getNumSamples() == 0) continue;
        if (audio.getNumSamples() == 0) sr = fileSr;
        if (fileSr != sr) continue;   // keep one sample rate
        const int at = audio.getNumSamples();
        audio.setSize (2, at + part.getNumSamples(), true, true);
        for (int c = 0; c < 2; ++c) audio.copyFrom (c, at, part, c, 0, part.getNumSamples());
    }
    if (audio.getNumSamples() < (int) (sr * 20)) { std::printf ("audio too short or unreadable (need 20 s)\n"); return 1; }

    {
        SwellCompProcessor proc;
        proc.setUserPresetFolderForTesting (temp.getChildFile ("presets"));
        const int bs = 512;
        proc.setRateAndBufferSizeDetails (sr, bs);
        proc.prepareToPlay (sr, bs);
        proc.loadFactoryPreset (11);   // SM7B · Energetic Peaks (host program 12) (Auto Threshold, Auto Release)

        std::unique_ptr<SwellCompEditor> ed (dynamic_cast<SwellCompEditor*> (proc.createEditor()));
        ed->applyZoom (100, false);

        juce::AudioBuffer<float> buf (4, bs);   // main stereo + sidechain stereo
        juce::MidiBuffer midi;
        int pos = 0, blocks = 0;
        auto play = [&] (double seconds)
        {
            const int end = std::min (audio.getNumSamples() - bs, pos + (int) (seconds * sr));
            for (; pos < end; pos += bs)
            {
                buf.clear();
                for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, audio, c, pos, bs);
                proc.processBlock (buf, midi);
                if (++blocks % 3 == 0) { proc.runMessageThreadTasks(); ed->refresh(); }
            }
        };

        // skip to the voice, let Auto Threshold settle, then capture with audio playing
        int start = 0;
        for (int j = 0; j + bs < audio.getNumSamples(); j += bs)
            if (audio.getMagnitude (0, j, bs) > 0.05f) { start = j; break; }
        pos = start;
        play (14.0);
        save (*ed, outDir.getChildFile ("swell-comp-100.png"));

        ed->applyZoom (75, false);
        play (0.5);
        save (*ed, outDir.getChildFile ("swell-comp-75.png"));
        ed->applyZoom (100, false);

        // Advanced panel
        ed->showAdvanced (true); play (0.3);
        save (*ed, outDir.getChildFile ("swell-comp-advanced.png"));
        ed->showAdvanced (false);

        // Analyze: Level intent on the next phrases
        ed->showAnalyze (true);
        proc.startAnalyze (swell::comp::Intent::Level);
        for (int guard = 0; guard < 400 && proc.pollAnalyze() != swell::comp::Analyzer::Done; ++guard)
        {
            if (proc.pollAnalyze() == swell::comp::Analyzer::Capturing) play (0.25);
            else juce::Thread::sleep (25);
            if (pos >= audio.getNumSamples() - bs * 2) pos = start;
            ed->getAnalyzePanel().refresh();
        }
        ed->getAnalyzePanel().refresh(); ed->refresh();
        std::printf ("  analyze state %d\n", (int) proc.pollAnalyze());
        save (*ed, outDir.getChildFile ("swell-comp-analyze.png"));
        proc.cancelAnalyze();
        ed->showAnalyze (false);

        // preset browser
        ed->showBrowser (true); ed->getBrowser().refresh();
        save (*ed, outDir.getChildFile ("swell-comp-browser.png"));
        ed->showBrowser (false);

        ed.reset();
        proc.releaseResources();
    }

    temp.deleteRecursively();
    std::printf ("temporary settings removed: %s\n", temp.exists() ? "no" : "yes");
    return 0;
}

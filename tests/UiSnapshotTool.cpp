#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/Localization.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <iostream>

using namespace starlight;

static juce::File writeTestWav(const juce::File& dir, const juce::String& name, float f1, float f2, bool percussive)
{
    const double sr = 44100.0;
    const int frames = 88200; // 2 sec @ 120 BPM (4 beats)
    juce::AudioBuffer<float> buf(2, frames);
    for (int i = 0; i < frames; ++i)
    {
        const double t = static_cast<double>(i) / sr;
        const double beatPhase = std::fmod(t * 2.0, 1.0);
        float env = percussive ? static_cast<float>(std::exp(-beatPhase * 14.0))
                               : static_cast<float>(0.45 + 0.55 * std::sin(beatPhase * 3.14159265));
        float s = env * (0.45f * std::sin(2.0f * 3.14159265f * f1 * static_cast<float>(t))
                       + 0.30f * std::sin(2.0f * 3.14159265f * f2 * static_cast<float>(t)));
        buf.setSample(0, i, s);
        buf.setSample(1, i, s * 0.95f);
    }
    auto file = dir.getChildFile(name);
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out(file.createOutputStream());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(out.get(), sr, 2, 16, {}, 0));
    if (w)
    {
        out.release();
        w->writeFromAudioSampleBuffer(buf, 0, frames);
    }
    return file;
}

static void saveSnapshot(juce::Component& comp, const juce::File& outFile)
{
    auto img = comp.createComponentSnapshot(comp.getLocalBounds(), true, 2.0f);
    outFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> out(outFile.createOutputStream());
    juce::PNGImageFormat png;
    png.writeImageToStream(img, *out);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    juce::File outDir(argc > 1 ? argv[1] : "/tmp/starlight_ui_snaps");
    outDir.createDirectory();
    auto wavDir = outDir.getChildFile("tmp_wavs");
    wavDir.createDirectory();

    const auto f0 = writeTestWav(wavDir, "120_Am_Synth_Pad.wav", 440.0f, 659.25f, false);
    const auto f1 = writeTestWav(wavDir, "120_Drum_Break.wav", 90.0f, 320.0f, true);
    const auto f2 = writeTestWav(wavDir, "120_C_Pluck_Arp.wav", 261.63f, 392.0f, false);
    const auto f3 = writeTestWav(wavDir, "120_Atmos_Texture.wav", 196.0f, 293.66f, false);

    StarlightAudioProcessor proc;
    proc.prepareToPlay(44100.0, 512);
    proc.addLibraryFolder(wavDir, false);
    juce::Thread::sleep(200);
    proc.importAudioFile(f0, 0);
    proc.importAudioFile(f1, 1);
    proc.importAudioFile(f2, 2);
    proc.importAudioFile(f3, 3);

    // Wait briefly for background cache worker to complete
    juce::Thread::sleep(450);

    // Add real LFO modulation routes and save Variation A
    proc.addOrUpdateModRoute(0, ModDestId::SourceWeight, 0, 0.72f, true);
    proc.addOrUpdateModRoute(1, ModDestId::RelayRate, -1, 0.65f, true);
    proc.setLaneLock(2, true);
    proc.toggleStepLock(0);
    proc.toggleStepLock(4);
    proc.saveVariation(0);

    // Process a couple blocks to populate live audio telemetry
    proc.setPreviewPlaying(true);
    juce::AudioBuffer<float> audio(2, 512);
    juce::MidiBuffer midi;
    for (int b = 0; b < 6; ++b)
        proc.processBlock(audio, midi);

    auto editor = std::make_unique<StarlightAudioProcessorEditor>(proc);
    editor->setBounds(0, 0, 1120, 720);
    editor->resized();

    // 1. Default Sonic Organism Canvas
    saveSnapshot(*editor, outDir.getChildFile("01_default_canvas.png"));

    // 2. Source Inspector open
    editor->openInspectorForSnapshot({ InspectorTargetKind::Lane, 0 });
    saveSnapshot(*editor, outDir.getChildFile("02_source_inspector.png"));

    // 3. Collision & Relay Inspector open
    editor->openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
    saveSnapshot(*editor, outDir.getChildFile("03_relay_inspector.png"));

    // 4. LFO Inspector open
    editor->openInspectorForSnapshot({ InspectorTargetKind::Lfo, 0 });
    saveSnapshot(*editor, outDir.getChildFile("04_lfo_inspector.png"));

    // 5. Precision Mode
    editor->setPrecisionModeForSnapshot(true);
    saveSnapshot(*editor, outDir.getChildFile("05_precision_mode.png"));

    // 6. Redesigned Quick Load Popover (EN)
    editor->setPrecisionModeForSnapshot(false);
    editor->setQuickLoadModeForSnapshot(LoadMode::QuickLoad);
    saveSnapshot(*editor, outDir.getChildFile("06_quick_load_popover.png"));

    // 7. Redesigned Custom Mix Popover (EN)
    editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
    saveSnapshot(*editor, outDir.getChildFile("07_custom_mix_popover.png"));

    // 8. Secondary Loading Preferences (Gear toggle)
    editor->setQuickLoadPrefsForSnapshot(true);
    saveSnapshot(*editor, outDir.getChildFile("08_loading_preferences.png"));

    // 9. Separated Library Management Inspector (EN)
    editor->setQuickLoadPopoverVisibleForSnapshot(false);
    editor->openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    saveSnapshot(*editor, outDir.getChildFile("09_library_management.png"));

    // 10. Chinese UI + Scaled 1440x900 Window: Quick Load & Custom Mix
    i18n::setLanguage(i18n::Language::Zh);
    editor->setBounds(0, 0, 1440, 900);
    editor->openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    editor->setQuickLoadModeForSnapshot(LoadMode::QuickLoad);
    saveSnapshot(*editor, outDir.getChildFile("10_zh_quick_load_1440x900.png"));

    editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
    saveSnapshot(*editor, outDir.getChildFile("11_zh_custom_mix_1440x900.png"));

    // 12. Layout Debug Overlay (ZH Custom Mix + Library at 1440x900)
#if defined(STARLIGHT_ENABLE_LAYOUT_DEBUG)
    editor->setLayoutDebugOverlayForSnapshot(true);
    saveSnapshot(*editor, outDir.getChildFile("12_debug_overlay_zh_custom_mix.png"));

    // 13. Layout Debug Overlay (EN Default 1120x720 + Library + Custom Mix)
    i18n::setLanguage(i18n::Language::En);
    editor->setBounds(0, 0, 1120, 720);
    editor->openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
    editor->setLayoutDebugOverlayForSnapshot(true);
    saveSnapshot(*editor, outDir.getChildFile("13_debug_overlay_en_1120x720.png"));
    editor->setLayoutDebugOverlayForSnapshot(false);
#endif

    // 14. Minimum Window Size (840x540 ZH)
    i18n::setLanguage(i18n::Language::Zh);
    editor->setBounds(0, 0, 840, 540);
    editor->openInspectorForSnapshot({ InspectorTargetKind::None, -1 });
    editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
    saveSnapshot(*editor, outDir.getChildFile("14_min_size_840x540_zh.png"));

    // 15. Light Theme (ZH 1120x720 + Custom Mix + Library)
    editor->setBounds(0, 0, 1120, 720);
    editor->setThemeModeForSnapshot(theme::Mode::Light);
    editor->openInspectorForSnapshot({ InspectorTargetKind::Library, 0 });
    editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
    saveSnapshot(*editor, outDir.getChildFile("15_light_mode_zh_1120x720.png"));

    // Restore defaults so snapshot tool doesn't alter user state
    editor->setThemeModeForSnapshot(theme::Mode::Dark);
    i18n::setLanguage(i18n::Language::En);

    editor.reset();
    wavDir.deleteRecursively();
    std::cout << "Saved 15 UI snapshots to " << outDir.getFullPathName() << "\n";
    return 0;
}

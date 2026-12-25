#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/Localization.h"
#include "ui/Theme.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>
#include <cstdio>
#include <iostream>

using namespace starlight;

static void writeFrameToPipe(FILE* pipe, juce::Component& comp, float scale)
{
    auto img = comp.createComponentSnapshot(comp.getLocalBounds(), true, scale);
    // Ensure exact 1920x1080 ARGB
    if (img.getWidth() != 1920 || img.getHeight() != 1080)
        img = img.rescaled(1920, 1080, juce::Graphics::highResamplingQuality);

    juce::Image::BitmapData bm(img, juce::Image::BitmapData::readOnly);
    // macOS JUCE ARGB native memory layout is BGRA (little-endian) or ARGB — write packed RGB24 explicitly!
    static std::vector<uint8_t> rgbBuf(1920 * 1080 * 3);
    for (int y = 0; y < 1080; ++y)
    {
        uint8_t* dst = rgbBuf.data() + static_cast<size_t>(y) * 1920 * 3;
        for (int x = 0; x < 1920; ++x)
        {
            const auto c = bm.getPixelColour(x, y);
            dst[x * 3 + 0] = c.getRed();
            dst[x * 3 + 1] = c.getGreen();
            dst[x * 3 + 2] = c.getBlue();
        }
    }
    fwrite(rgbBuf.data(), 1, rgbBuf.size(), pipe);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI guiInit;

    juce::File outDir(argc > 1 ? argv[1] : "/Users/balorclub/.gemini/antigravity/scratch/starlight_film/capture_v3");
    outDir.createDirectory();

    const juce::String sampleRoot = "/Users/balorclub/Documents/samples";
    const juce::StringArray samplePaths {
        sampleRoot + "/Channel_Surfing,_a_trndytrndy_moment/Moment_trndytrndy_Channel_Surfing/loops/tonal_loops/electric_guitar/MO_TRNDY_120_electric_guitar_chorus_desolate_Bmin.wav",
        sampleRoot + "/Dark_Angelic_Vocals_by_Julia_Alexa/Black_Octopus_Sound_-_Dark_Angelic_Vocals_by_Julia_Alexa/Loops/Vocal_Loops/Stack_Loops/BOS_DAV_120_Vocal_Stack_Loop_Void_Wet_Bm.wav",
        sampleRoot + "/Emmit_Fenn__Sounds_of_Winter/EMMITT_FENN_sample_pack/EF_tonal/EF_pad_loops/EF_pad_loop_wake_up_120_Bmaj.wav",
        sampleRoot + "/Shoegaze_&_Dream_Pop_Guitar/Shoegaze___Dream_Pop_Guitar/Loops/Atmospheres/SC_SDP_90_guitar_electric_atmos_dripping_ears_Dmaj.wav",
        sampleRoot + "/Soul_Drums_by_Tamuz/Splice_-_Soul_Drums_by_Tamuz/loops/drums/TAMUZ_SD_90_drum_this_is_funky_reverb.wav",
        sampleRoot + "/The_Kount_Sample_Pack_Vol._4/The_Kount_Sample_Pack_Vol._4/Loops/Drum_Loops/Full_Drum_Loops/THE_KOUNT_101_drums_2000s_bounce.wav"
    };

    StarlightAudioProcessor proc;
    constexpr double kSr = 48000.0;
    constexpr int kCaptureFps = 30;
    constexpr int kBlockSize = 1600; // 48000 / 30 = exact 1 video frame per audio block!
    constexpr int kTotalFrames = 24 * kCaptureFps; // 720 frames = 24.0 s

    proc.prepareToPlay(kSr, kBlockSize);
    proc.setPreviewBpm(120.0);
    proc.setTargetKeyAndMode(11, KeyMode::Minor); // B Minor
    proc.setRelayRate(DivisionId::Eighth);
    proc.setGateLength(0.88f);
    proc.setDensity(1.0f);
    proc.setAntiRepeat(false);
    proc.setGlobalSeed(408211ULL);

    for (int i = 0; i < samplePaths.size(); ++i)
    {
        juce::File f(samplePaths[i]);
        if (!f.existsAsFile())
        {
            std::cerr << "Missing sample: " << f.getFullPathName() << "\n";
            return 1;
        }
        proc.importAudioFile(f, i, false);
    }

    // Wait for all 6 background WSOLA + Key-Sync caches
    for (int waitMs = 0; waitMs < 15000; waitMs += 100)
    {
        const auto st = proc.getUiStateCopy();
        int ready = 0;
        for (int i = 0; i < 6; ++i)
            if (st.lanes[static_cast<size_t>(i)].cacheStatus == CacheStatus::Ready)
                ++ready;
        if (ready == 6)
            break;
        juce::Thread::sleep(100);
    }

    proc.setLaneGainDb(0, -1.0f);
    proc.setLaneGainDb(1, -1.5f);
    proc.setLaneGainDb(2, -2.5f);
    proc.setLaneGainDb(3, -3.0f);
    proc.setLaneGainDb(4,  0.5f);
    proc.setLaneGainDb(5,  0.0f);
    proc.setLaneLock(1, true); // Freeze Vocal Stack
    proc.addOrUpdateModRoute(0, ModDestId::SourceWeight, 0, 0.55f, true);
    proc.addOrUpdateModRoute(1, ModDestId::FilterCutoff, 2, 0.45f, true);
    proc.toggleStepLock(0);
    proc.saveVariation(0);

    // Native EXACT 16:9 editor (1280 x 720 * 1.5 = 1920 x 1080 — ZERO STRETCHING!)
    auto editor = std::make_unique<StarlightAudioProcessorEditor>(proc);
    i18n::setLanguage(i18n::Language::Zh);
    editor->setBounds(0, 0, 1280, 720);
    editor->setThemeModeForSnapshot(theme::Mode::Dark);
    editor->resized();

    // Open two FFmpeg pipes: live main UI capture (720 frames @ 30fps, exact 1920x1080)
    // and live Light Mode twin (only frames 510..660 = 17.0s..22.0s for seamless live Dark->Light matte!)
    const auto mainVidPath = outDir.getChildFile("live_ui_dark.mp4").getFullPathName();
    const auto lightVidPath = outDir.getChildFile("live_ui_light.mp4").getFullPathName();

    auto openPipe = [](const juce::String& path) -> FILE* {
        juce::String cmd = "ffmpeg -y -hide_banner -loglevel error "
                           "-f rawvideo -pix_fmt rgb24 -s 1920x1080 -r 30 -i pipe:0 "
                           "-c:v libx264 -preset fast -crf 12 -pix_fmt yuv420p \"" + path + "\"";
        return popen(cmd.toRawUTF8(), "w");
    };

    FILE* mainPipe = openPipe(mainVidPath);
    FILE* lightPipe = openPipe(lightVidPath);
    if (!mainPipe || !lightPipe)
    {
        std::cerr << "Failed to open ffmpeg pipes\n";
        return 1;
    }

    juce::AudioBuffer<float> fullAudio(2, kTotalFrames * kBlockSize);
    fullAudio.clear();
    juce::AudioBuffer<float> block(2, kBlockSize);
    juce::MidiBuffer midi;

    // Gentle studio stereo space tail for smooth ending decay
    constexpr int kDelayL = 18000, kDelayR = 24000;
    std::vector<float> delayBufL(kDelayL, 0.0f), delayBufR(kDelayR, 0.0f);
    int dPosL = 0, dPosR = 0;

    proc.setPreviewPlaying(true);

    std::cout << "Capturing 720 live 1920x1080 (exact 16:9) frames directly from starlight...\n";
    for (int f = 0; f < kTotalFrames; ++f)
    {
        // Live choreographed product interactions synced to 120 BPM bars:
        if (f == 120) // 4.0s: Open Custom Mix popover live!
            editor->setQuickLoadModeForSnapshot(LoadMode::CustomMix);
        else if (f == 225) // 7.5s: Dismiss popover -> full canvas
            editor->setQuickLoadPopoverVisibleForSnapshot(false);
        else if (f == 270) // 9.0s: Live Collide #1!
            proc.triggerGlobalCollision();
        else if (f == 330) // 11.0s: Live Collide #2!
            proc.triggerGlobalCollision();
        else if (f == 390) // 13.0s: Open Collision & Relay Inspector (Density 100%)
            editor->openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
        else if (f == 420) // 14.0s: Drop Density to 82%
        {
            proc.setDensity(0.82f);
            editor->openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
        }
        else if (f == 435) // 14.5s: Drop Density to 68%
        {
            proc.setDensity(0.68f);
            editor->openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
        }
        else if (f == 450) // 15.0s: Drop Density to 56% (audible & visible breathing rests!)
        {
            proc.setDensity(0.56f);
            editor->openInspectorForSnapshot({ InspectorTargetKind::CollisionRelay, 0 });
        }
        else if (f == 525) // 17.5s: Close inspector & return Density 88% for Dark->Light live showcase!
        {
            proc.setDensity(0.88f);
            editor->openInspectorForSnapshot({ InspectorTargetKind::None, -1 });
        }
        else if (f == 645) // 21.5s: Stop transport cleanly -> natural delay tail
            proc.setPreviewPlaying(false);

        block.clear();
        proc.processBlock(block, midi);

        const float* inL = block.getReadPointer(0);
        const float* inR = block.getReadPointer(1);
        float* dstL = fullAudio.getWritePointer(0, f * kBlockSize);
        float* dstR = fullAudio.getWritePointer(1, f * kBlockSize);
        const float tailFade = (f >= 690) ? std::max(0.0f, 1.0f - static_cast<float>(f - 690) / 30.0f) : 1.0f;

        for (int s = 0; s < kBlockSize; ++s)
        {
            const float dryL = inL[s], dryR = inR[s];
            const float wetL = delayBufL[static_cast<size_t>(dPosL)];
            const float wetR = delayBufR[static_cast<size_t>(dPosR)];
            delayBufL[static_cast<size_t>(dPosL)] = dryL * 0.20f + wetR * 0.42f;
            delayBufR[static_cast<size_t>(dPosR)] = dryR * 0.20f + wetL * 0.42f;
            dPosL = (dPosL + 1) % kDelayL;
            dPosR = (dPosR + 1) % kDelayR;
            dstL[s] = (dryL + wetL * 0.45f) * tailFade;
            dstR[s] = (dryR + wetR * 0.45f) * tailFade;
        }

        // Tick live JUCE animation (orbs, particles, LFO cables, playhead, waveform ribbon)
        editor->tickVisualsForCapture();
        writeFrameToPipe(mainPipe, *editor, 1.5f);

        // During 17.5s..22.0s (f 525..660), also render exact same live frame in Light Ceramic Mode!
        if (f >= 525 && f < 660)
        {
            editor->setThemeModeForSnapshot(theme::Mode::Light);
            writeFrameToPipe(lightPipe, *editor, 1.5f);
            editor->setThemeModeForSnapshot(theme::Mode::Dark);
        }

        if ((f + 1) % 120 == 0)
            std::cout << "  captured " << (f + 1) << "/" << kTotalFrames << " live frames\n";
    }

    pclose(mainPipe);
    pclose(lightPipe);

    // Save 24-bit 48kHz stereo WAV
    const auto wavFile = outDir.getChildFile("starlight_live_score.wav");
    if (wavFile.existsAsFile()) wavFile.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> outStream(wavFile.createOutputStream());
    if (outStream)
    {
        auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(kSr).withNumChannels(2).withBitsPerSample(24);
        if (auto writer = wav.createWriterFor(outStream, opts))
            writer->writeFromAudioSampleBuffer(fullAudio, 0, fullAudio.getNumSamples());
    }

    editor.reset();
    std::cout << "DONE capturing live 16:9 1920x1080 starlight footage!\n";
    return 0;
}

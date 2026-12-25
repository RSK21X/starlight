#include "audio/Exporter.h"
#include "dsp/RelayArbiter.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace starlight
{

bool Exporter::exportWav(const juce::File& destinationFile,
                         const std::shared_ptr<const AudioEngineSnapshot>& snapshot,
                         double bpm,
                         double sampleRate,
                         int numBars)
{
    if (!snapshot || bpm <= 20.0 || sampleRate <= 0.0)
        return false;

    const double beatsTotal = static_cast<double>(std::max(1, numBars)) * 4.0;
    const double secondsTotal = beatsTotal * 60.0 / bpm;
    const int totalSamples = static_cast<int>(std::ceil(secondsTotal * sampleRate));
    if (totalSamples <= 0)
        return false;

    RelayArbiter arbiter;
    arbiter.prepare(sampleRate, 512);

    juce::AudioBuffer<float> rendered(2, totalSamples);
    rendered.clear();

    const int blockSize = 512;
    double ppq = 0.0;
    const double ppqPerSample = bpm / (60.0 * sampleRate);

    for (int offset = 0; offset < totalSamples; offset += blockSize)
    {
        const int n = std::min(blockSize, totalSamples - offset);
        juce::AudioBuffer<float> block(rendered.getArrayOfWritePointers(), 2, offset, n);
        RelayArbiter::TransportInfo t;
        t.isPlaying = true;
        t.bpm = bpm;
        t.ppqPosition = ppq;
        t.timeSigNum = 4;
        t.timeSigDen = 4;
        arbiter.processBlock(block, *snapshot, t, nullptr);
        ppq += static_cast<double>(n) * ppqPerSample;
    }

    destinationFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(destinationFile.createOutputStream());
    if (!stream)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.get(), sampleRate, 2, 24, {}, 0));
    if (!writer)
        return false;

    stream.release(); // owned by writer
    return writer->writeFromAudioSampleBuffer(rendered, 0, totalSamples);
}

bool Exporter::exportMidi(const juce::File& destinationFile,
                          const std::shared_ptr<const AudioEngineSnapshot>& snapshot,
                          double bpm,
                          int numBars)
{
    if (!snapshot || bpm <= 20.0)
        return false;

    juce::MidiFile midi;
    const short ppqRes = 960;
    midi.setTicksPerQuarterNote(ppqRes);

    juce::MidiMessageSequence track;
    // Tempo meta event
    track.addEvent(juce::MidiMessage::tempoMetaEvent(static_cast<int>(std::round(60000000.0 / bpm))), 0.0);

    RelayArbiter arbiter;
    const double sr = 44100.0;
    arbiter.prepare(sr, 512);

    const double beatsTotal = static_cast<double>(std::max(1, numBars)) * 4.0;
    const auto events = arbiter.simulateSequenceEvents(*snapshot, bpm, beatsTotal, 4, 4);

    for (const auto& ev : events)
    {
        if (ev.laneIndex < 0 || ev.laneIndex >= kMaxLanes)
            continue;
        // Documented mapping: MIDI note = 36 + laneIndex * 8 + (sliceIndex % 8)
        const int note = std::clamp(36 + ev.laneIndex * 8 + (ev.sliceIndex % 8), 0, 127);
        const double startTick = ev.startPpq * static_cast<double>(ppqRes);
        const double endTick = std::max(startTick + 10.0, (ev.startPpq + ev.durationPpq) * static_cast<double>(ppqRes));
        track.addEvent(juce::MidiMessage::noteOn(1, note, 0.85f), startTick);
        track.addEvent(juce::MidiMessage::noteOff(1, note), endTick);
    }

    track.updateMatchedPairs();
    midi.addTrack(track);

    destinationFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(destinationFile.createOutputStream());
    if (!stream)
        return false;
    return midi.writeTo(*stream);
}

} // namespace starlight

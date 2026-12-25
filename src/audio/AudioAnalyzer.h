#pragma once

#include "model/StarlightState.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace starlight
{

class AudioAnalyzer
{
public:
    // Full multi-stage offline analysis (Stages A-E):
    // Decodes WAV/AIFF/FLAC, extracts bounded audio features, and classifies both
    // SampleType (Loop/OneShot/Phrase/Unknown) and SoundCategory (Melodic/Drums/Texture/FX/Unknown).
    static bool analyzeFile(const juce::File& file,
                            SampleRecord& outRecord,
                            juce::AudioBuffer<float>& outRawAudio);

    // Lightweight metadata + classification analysis (discards raw audio after analysis for library indexing)
    static bool analyzeFileMetadataOnly(const juce::File& file, SampleRecord& outRecord);

    // Analyzes an in-memory buffer (used by tests and offline pipeline).
    static void analyzeBuffer(const juce::AudioBuffer<float>& buffer,
                              double sampleRate,
                              const juce::String& pathOrNameHint,
                              SampleRecord& outRecord);

    static double parseBpmFromFilename(const juce::String& name);
    static int parseKeyFromFilename(const juce::String& name);
    static bool parseKeyAndModeFromFilename(const juce::String& name, int& outKey, KeyMode& outMode);

    // Fast path/filename token helpers (word-boundary safe, zero disk I/O)
    static bool isLikelyOneShotPath(const juce::File& file);
    static std::optional<PoolCategory> classifyByPathTokens(const juce::String& pathOrName);
};

} // namespace starlight

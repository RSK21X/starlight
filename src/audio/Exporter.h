#pragma once

#include "model/StarlightState.h"
#include <juce_core/juce_core.h>

namespace starlight
{

class Exporter
{
public:
    // Renders N bars of the current collage offline through the exact RelayArbiter & VoicePlayer
    // into a 24-bit stereo WAV file. Runs strictly off the audio thread.
    static bool exportWav(const juce::File& destinationFile,
                          const std::shared_ptr<const AudioEngineSnapshot>& snapshot,
                          double bpm,
                          double sampleRate,
                          int numBars = 2);

    // Exports slice-event MIDI file with documented note-to-slice mapping:
    // MIDI Note = clamp(36 + laneIndex * 8 + (sliceIndex % 8), 0, 127)
    // Note: MIDI contains slice trigger events only, not the original audio samples.
    static bool exportMidi(const juce::File& destinationFile,
                           const std::shared_ptr<const AudioEngineSnapshot>& snapshot,
                           double bpm,
                           int numBars = 2);
};

} // namespace starlight

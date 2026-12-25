#pragma once

#include "model/StarlightState.h"
#include <array>

namespace starlight
{

struct VoiceTriggerParams
{
    int laneIndex = 0;
    int sliceIndex = 0;
    const PreparedAudioBuffer* buffer = nullptr; // Lifetime guaranteed for the audio block
    int64_t startFrame = 0;
    int64_t endFrame = 0;
    int gateSamples = 1024;
    float gainLinear = 1.0f;
    float pan = 0.0f;
    float filterCutoffHz = 18000.0f;
    float filterResonance = 0.707f;
    float textureMod = 0.0f;
    double pitchRatio = 1.0; // 1.0 normally; chromatic pitch mod only when opt-in & non-Drum
};

// Real-time safe voice player enforcing strict Relay exclusivity:
// - Choke mode: at most 1 active voice at any sample (0 sample overlap).
// - Micro-XFade mode: at most 1 outgoing + 1 incoming voice during bounded crossfade.
// - Non-Relay mode: up to kMaxLanes polyphonic voices.
class VoicePlayer
{
public:
    static constexpr int kMaxPolyVoices = kMaxLanes;

    void prepare(double sampleRate) noexcept;
    void stopAll() noexcept;

    void triggerRelayVoice(const VoiceTriggerParams& params,
                           TransitionPolicy policy,
                           float crossfadeMs,
                           int stepDurationSamples) noexcept;

    void triggerPolyVoice(const VoiceTriggerParams& params) noexcept;

    // Renders 1 sample (called inside sample-accurate loop) and outputs stereo pair + active lane bitmask.
    void renderSample(float& outL,
                      float& outR,
                      uint8_t& outActiveLaneMask,
                      std::array<float, kMaxLanes>& laneEnergyAccum,
                      bool relayMode) noexcept;

    int getActiveVoiceCount() const noexcept;

private:
    struct TptFilter
    {
        float ic1eqL = 0.0f, ic2eqL = 0.0f;
        float ic1eqR = 0.0f, ic2eqR = 0.0f;
        float g = 0.5f, k = 1.414f;

        void reset() noexcept { ic1eqL = ic2eqL = ic1eqR = ic2eqR = 0.0f; }
        void setParams(float cutoffHz, float resonance, double sr) noexcept;
        void process(float& l, float& r) noexcept;
    };

    struct Voice
    {
        bool active = false;
        int laneIndex = -1;
        const PreparedAudioBuffer* buffer = nullptr;
        double readPos = 0.0;
        double endFrame = 0.0;
        double pitchRatio = 1.0;

        int samplesPlayed = 0;
        int gateSamples = 0;
        int releaseSamples = 64; // ~1.5 ms anti-click tail at gate end

        // Crossfade envelope
        int fadeInTotal = 0;
        int fadeInPos = 0;
        bool fadingOut = false;
        int fadeOutTotal = 0;
        int fadeOutPos = 0;

        float gainL = 1.0f;
        float gainR = 1.0f;
        float textureMod = 0.0f;
        float texturePhase = 0.0f;
        TptFilter filter;

        void start(const VoiceTriggerParams& p, double sr, int fadeInLen) noexcept;
        void beginFadeOut(int fadeOutLen) noexcept;
        void kill() noexcept { active = false; buffer = nullptr; laneIndex = -1; }
        bool render(float& l, float& r, double sr) noexcept;
    };

    double sr = 44100.0;
    // Relay voices: slot 0 = incoming/primary, slot 1 = bounded outgoing transition voice
    Voice relayPrimary;
    Voice relayOutgoing;
    // Non-relay polyphonic voices
    std::array<Voice, kMaxPolyVoices> polyVoices;
};

} // namespace starlight

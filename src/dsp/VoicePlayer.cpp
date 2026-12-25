#include "dsp/VoicePlayer.h"
#include <algorithm>
#include <cmath>

namespace starlight
{

void VoicePlayer::TptFilter::setParams(float cutoffHz, float resonance, double sr) noexcept
{
    const float fc = std::clamp(cutoffHz, 60.0f, static_cast<float>(sr * 0.45));
    const float q = std::clamp(resonance, 0.5f, 4.0f);
    g = std::tan(3.14159265f * fc / static_cast<float>(sr));
    k = 1.0f / q;
}

void VoicePlayer::TptFilter::process(float& l, float& r) noexcept
{
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;

    const float v3L = l - ic2eqL;
    const float v1L = a1 * ic1eqL + a2 * v3L;
    const float v2L = ic2eqL + a2 * ic1eqL + a3 * v3L;
    ic1eqL = 2.0f * v1L - ic1eqL;
    ic2eqL = 2.0f * v2L - ic2eqL;
    l = v2L;

    const float v3R = r - ic2eqR;
    const float v1R = a1 * ic1eqR + a2 * v3R;
    const float v2R = ic2eqR + a2 * ic1eqR + a3 * v3R;
    ic1eqR = 2.0f * v1R - ic1eqR;
    ic2eqR = 2.0f * v2R - ic2eqR;
    r = v2R;
}

void VoicePlayer::Voice::start(const VoiceTriggerParams& p, double sr, int fadeInLen) noexcept
{
    if (p.buffer == nullptr || p.buffer->audio.getNumSamples() <= 0)
    {
        kill();
        return;
    }

    active = true;
    laneIndex = p.laneIndex;
    buffer = p.buffer;
    const int64_t total = buffer->audio.getNumSamples();
    readPos = static_cast<double>(std::clamp<int64_t>(p.startFrame, 0, total - 1));
    endFrame = static_cast<double>(std::clamp<int64_t>(p.endFrame, static_cast<int64_t>(readPos) + 1, total));
    pitchRatio = std::clamp(p.pitchRatio, 0.25, 4.0);

    samplesPlayed = 0;
    gateSamples = std::max(16, p.gateSamples);
    // Musical curved release envelope: tight 4ms tail for full-gate steps, smoother up to 45ms decay for plucky chops
    const int desiredRel = std::clamp(gateSamples / 5, static_cast<int>(sr * 0.004), static_cast<int>(sr * 0.045));
    releaseSamples = std::clamp(desiredRel, 16, std::max(16, gateSamples / 3));

    fadeInTotal = std::max(0, fadeInLen);
    fadeInPos = 0;
    fadingOut = false;
    fadeOutTotal = 0;
    fadeOutPos = 0;

    // Constant-power pan
    const float pan01 = std::clamp(p.pan * 0.5f + 0.5f, 0.0f, 1.0f);
    gainL = p.gainLinear * std::cos(pan01 * 1.5707963f);
    gainR = p.gainLinear * std::sin(pan01 * 1.5707963f);
    textureMod = std::clamp(p.textureMod, 0.0f, 1.0f);
    texturePhase = 0.0f;

    filter.reset();
    filter.setParams(p.filterCutoffHz, p.filterResonance, sr);
}

void VoicePlayer::Voice::beginFadeOut(int fadeOutLen) noexcept
{
    if (!active)
        return;
    if (fadeOutLen <= 1)
    {
        kill();
        return;
    }
    fadingOut = true;
    fadeOutTotal = fadeOutLen;
    fadeOutPos = 0;
}

bool VoicePlayer::Voice::render(float& l, float& r, double sr) noexcept
{
    if (!active || buffer == nullptr)
        return false;

    const int numSamples = buffer->audio.getNumSamples();
    if (numSamples <= 0)
    {
        kill();
        return false;
    }
    // Seamless loop wraparound when a long Relay step (e.g. 1/4, 1/2, 1 Bar) extends past loop end
    if (readPos >= endFrame || readPos >= static_cast<double>(numSamples))
    {
        readPos = std::fmod(readPos, static_cast<double>(numSamples));
        if (readPos < 0.0)
            readPos = 0.0;
    }
    const int idx0 = std::clamp(static_cast<int>(readPos), 0, numSamples - 1);
    const int idx1 = (idx0 + 1 < numSamples) ? (idx0 + 1) : 0;
    const float frac = static_cast<float>(readPos - static_cast<double>(idx0));
    const float* ch0 = buffer->audio.getReadPointer(0);
    const float* ch1 = buffer->audio.getNumChannels() > 1 ? buffer->audio.getReadPointer(1) : ch0;

    float sL = ch0[idx0] + (ch0[idx1] - ch0[idx0]) * frac;
    float sR = ch1[idx0] + (ch1[idx1] - ch1[idx0]) * frac;

    // Apply per-voice filter
    filter.process(sL, sR);

    // Optional Texture pool stereo drift modulation
    if (textureMod > 0.001f)
    {
        texturePhase += static_cast<float>(2.0 * 3.14159265 * 0.75 / sr);
        if (texturePhase > 6.2831853f) texturePhase -= 6.2831853f;
        const float drift = std::sin(texturePhase) * textureMod * 0.35f;
        sL *= (1.0f - drift);
        sR *= (1.0f + drift);
    }

    // Compute envelope (fade-in, gate release, crossfade fade-out)
    float env = 1.0f;
    if (fadeInTotal > 0 && fadeInPos < fadeInTotal)
    {
        env *= static_cast<float>(fadeInPos) / static_cast<float>(fadeInTotal);
        ++fadeInPos;
    }

    const int remainingGate = gateSamples - samplesPlayed;
    if (remainingGate <= 0)
    {
        kill();
        return false;
    }
    if (remainingGate < releaseSamples)
    {
        const float relT = static_cast<float>(remainingGate) / static_cast<float>(releaseSamples);
        env *= relT * relT; // Smooth exponential-like musical decay tail (avoids abrupt scissor-cut feel)
    }

    if (fadingOut)
    {
        if (fadeOutPos >= fadeOutTotal)
        {
            kill();
            return false;
        }
        env *= 1.0f - static_cast<float>(fadeOutPos) / static_cast<float>(fadeOutTotal);
        ++fadeOutPos;
    }

    l = sL * gainL * env;
    r = sR * gainR * env;

    readPos += pitchRatio;
    ++samplesPlayed;
    return true;
}

void VoicePlayer::prepare(double sampleRate) noexcept
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    stopAll();
}

void VoicePlayer::stopAll() noexcept
{
    relayPrimary.kill();
    relayOutgoing.kill();
    for (auto& v : polyVoices)
        v.kill();
}

void VoicePlayer::triggerRelayVoice(const VoiceTriggerParams& params,
                                    TransitionPolicy policy,
                                    float crossfadeMs,
                                    int stepDurationSamples) noexcept
{
    // Stop any non-relay voices when switching into relay mode
    for (auto& v : polyVoices)
        v.kill();

    if (policy == TransitionPolicy::Choke)
    {
        // Strict Choke/Cut: zero sample-level overlap permitted, with a 1.2ms anti-click attack ramp on incoming voice
        relayOutgoing.kill();
        relayPrimary.kill();
        const int antiClickSamples = std::clamp(static_cast<int>(std::round(sr * 0.0012)), 12, 64);
        relayPrimary.start(params, sr, antiClickSamples);
        return;
    }

    // Micro-XFade: bounded 3-10 ms transition, clamped to available step interval.
    // Never accumulates multiple outgoing voices: any previous outgoing voice is terminated.
    const float clampedMs = std::clamp(crossfadeMs, 3.0f, 10.0f);
    int xfadeSamples = static_cast<int>(std::round(sr * static_cast<double>(clampedMs) * 0.001));
    xfadeSamples = std::clamp(xfadeSamples, 16, std::max(16, stepDurationSamples / 2));

    relayOutgoing.kill();
    if (relayPrimary.active)
    {
        relayOutgoing = relayPrimary;
        relayOutgoing.beginFadeOut(xfadeSamples);
    }
    relayPrimary.start(params, sr, xfadeSamples);
}

void VoicePlayer::triggerPolyVoice(const VoiceTriggerParams& params) noexcept
{
    relayPrimary.kill();
    relayOutgoing.kill();
    if (params.laneIndex >= 0 && params.laneIndex < kMaxPolyVoices)
        polyVoices[static_cast<size_t>(params.laneIndex)].start(params, sr, 32);
}

void VoicePlayer::renderSample(float& outL,
                               float& outR,
                               uint8_t& outActiveLaneMask,
                               std::array<float, kMaxLanes>& laneEnergyAccum,
                               bool relayMode) noexcept
{
    outL = 0.0f;
    outR = 0.0f;
    outActiveLaneMask = 0;

    if (relayMode)
    {
        float l = 0.0f, r = 0.0f;
        if (relayPrimary.active)
        {
            const int lane = relayPrimary.laneIndex;
            if (relayPrimary.render(l, r, sr))
            {
                outL += l;
                outR += r;
                if (lane >= 0 && lane < kMaxLanes)
                {
                    outActiveLaneMask |= static_cast<uint8_t>(1u << lane);
                    laneEnergyAccum[static_cast<size_t>(lane)] += 0.5f * (l * l + r * r);
                }
            }
        }
        if (relayOutgoing.active)
        {
            const int lane = relayOutgoing.laneIndex;
            if (relayOutgoing.render(l, r, sr))
            {
                outL += l;
                outR += r;
                if (lane >= 0 && lane < kMaxLanes)
                {
                    outActiveLaneMask |= static_cast<uint8_t>(1u << lane);
                    laneEnergyAccum[static_cast<size_t>(lane)] += 0.5f * (l * l + r * r);
                }
            }
        }
        return;
    }

    int activeCount = 0;
    for (int i = 0; i < kMaxPolyVoices; ++i)
    {
        auto& v = polyVoices[static_cast<size_t>(i)];
        if (!v.active) continue;
        float l = 0.0f, r = 0.0f;
        if (v.render(l, r, sr))
        {
            outL += l;
            outR += r;
            outActiveLaneMask |= static_cast<uint8_t>(1u << i);
            laneEnergyAccum[static_cast<size_t>(i)] += 0.5f * (l * l + r * r);
            ++activeCount;
        }
    }
    if (activeCount > 1)
    {
        const float norm = 1.0f / std::sqrt(static_cast<float>(activeCount));
        outL *= norm;
        outR *= norm;
    }
}

int VoicePlayer::getActiveVoiceCount() const noexcept
{
    int count = 0;
    if (relayPrimary.active) ++count;
    if (relayOutgoing.active) ++count;
    for (const auto& v : polyVoices)
        if (v.active) ++count;
    return count;
}

} // namespace starlight

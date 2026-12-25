#include "audio/CacheManager.h"
#include "audio/OfflineSlicer.h"
#include <algorithm>
#include <cmath>

namespace starlight
{

CacheManager::CacheManager(size_t maxMemoryBytes) : maxBytes(maxMemoryBytes) {}

CacheManager::~CacheManager()
{
    pool.removeAllJobs(true, 4000);
}

static juce::AudioBuffer<float> resampleCubic(const juce::AudioBuffer<float>& in, double ratio)
{
    const int inFrames = in.getNumSamples();
    const int numCh = in.getNumChannels();
    if (inFrames <= 1 || numCh <= 0 || ratio <= 0.0)
        return in;

    const int outFrames = std::max(1, static_cast<int>(std::round(static_cast<double>(inFrames) / ratio)));
    juce::AudioBuffer<float> out(numCh, outFrames);

    for (int ch = 0; ch < numCh; ++ch)
    {
        const float* src = in.getReadPointer(ch);
        float* dst = out.getWritePointer(ch);
        for (int i = 0; i < outFrames; ++i)
        {
            const double pos = static_cast<double>(i) * ratio;
            const int idx = static_cast<int>(pos);
            const float frac = static_cast<float>(pos - static_cast<double>(idx));

            const auto sampleAt = [&](int k) -> float {
                return src[std::clamp(k, 0, inFrames - 1)];
            };
            const float y0 = sampleAt(idx - 1);
            const float y1 = sampleAt(idx);
            const float y2 = sampleAt(idx + 1);
            const float y3 = sampleAt(idx + 2);

            // Catmull-Rom cubic interpolation
            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            dst[i] = ((c3 * frac + c2) * frac + c1) * frac + c0;
        }
    }
    return out;
}

// Category-aware, phase-locked stereo WSOLA time-stretcher (no external GPL dependency).
// - Uses mono-sum (L+R) Normalized Cross-Correlation (NCC) so wide stereo loops never suffer L/R phase cancellation.
// - Applies the exact same splice offset to all channels to preserve stereo imaging and inter-channel phase coherency.
// - Uses tighter 24 ms windows for Drums (transient clarity) and smoother 46 ms windows for Melodic/Texture.
static juce::AudioBuffer<float> timeStretchWsola(const juce::AudioBuffer<float>& in,
                                                 double sampleRate,
                                                 double timeScale,
                                                 PoolCategory category)
{
    if (std::abs(timeScale - 1.0) < 0.012 || in.getNumSamples() < 2048)
        return in;

    const int inFrames = in.getNumSamples();
    const int numCh = in.getNumChannels();
    const int outFrames = std::max(1024, static_cast<int>(std::round(static_cast<double>(inFrames) * timeScale)));

    const double winSec = (category == PoolCategory::Drum) ? 0.024 : 0.046;
    const int winSize = std::clamp(static_cast<int>(sampleRate * winSec), 512, 2400) & ~1;
    const int hopOut = winSize / 2;
    const int searchRadius = std::clamp(winSize / 3, 128, 768);

    std::vector<float> hann(static_cast<size_t>(winSize));
    for (int i = 0; i < winSize; ++i)
        hann[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(i) / static_cast<float>(winSize)));

    // Precompute mono-sum reference for phase-accurate stereo NCC search
    std::vector<float> inMono(static_cast<size_t>(inFrames), 0.0f);
    if (numCh >= 2)
    {
        const float* c0 = in.getReadPointer(0);
        const float* c1 = in.getReadPointer(1);
        for (int i = 0; i < inFrames; ++i)
            inMono[static_cast<size_t>(i)] = 0.5f * (c0[i] + c1[i]);
    }
    else
    {
        const float* c0 = in.getReadPointer(0);
        std::copy(c0, c0 + inFrames, inMono.begin());
    }

    juce::AudioBuffer<float> out(numCh, outFrames);
    out.clear();
    std::vector<float> outMono(static_cast<size_t>(outFrames), 0.0f);
    std::vector<float> norm(static_cast<size_t>(outFrames), 0.0f);

    auto evalNcc = [&](int cand, int outPos, int checkLen, int stride) -> float {
        double dot = 0.0, eIn = 1e-12, eOut = 1e-12;
        for (int k = 0; k < checkLen; k += stride)
        {
            const double a = static_cast<double>(inMono[static_cast<size_t>(cand + k)]);
            const double b = static_cast<double>(outMono[static_cast<size_t>(outPos + k)]);
            dot += a * b;
            eIn += a * a;
            eOut += b * b;
        }
        return static_cast<float>(dot / std::sqrt(eIn * eOut));
    };

    int outPos = 0;
    while (outPos < outFrames)
    {
        const int targetInPos = static_cast<int>(std::round(static_cast<double>(outPos) / timeScale));
        int bestInPos = std::clamp(targetInPos, 0, std::max(0, inFrames - winSize));

        // 2-stage coarse-to-fine NCC phase-lock search against already written overlap tail
        if (outPos > 0 && bestInPos > searchRadius && bestInPos + winSize + searchRadius < inFrames)
        {
            const int checkLen = std::min(hopOut, outFrames - outPos);
            float bestNcc = -2.0f;
            int coarseBest = bestInPos;
            for (int delta = -searchRadius; delta <= searchRadius; delta += 4)
            {
                const int cand = targetInPos + delta;
                if (cand < 0 || cand + checkLen >= inFrames) continue;
                const float ncc = evalNcc(cand, outPos, checkLen, 2);
                if (ncc > bestNcc)
                {
                    bestNcc = ncc;
                    coarseBest = cand;
                }
            }
            bestInPos = coarseBest;
            // Fine 1-sample phase refinement around coarse peak
            for (int delta = -3; delta <= 3; ++delta)
            {
                const int cand = coarseBest + delta;
                if (cand < 0 || cand + checkLen >= inFrames) continue;
                const float ncc = evalNcc(cand, outPos, checkLen, 1);
                if (ncc > bestNcc)
                {
                    bestNcc = ncc;
                    bestInPos = cand;
                }
            }
        }

        const int copyLen = std::min(winSize, std::min(inFrames - bestInPos, outFrames - outPos));
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* src = in.getReadPointer(ch);
            float* dst = out.getWritePointer(ch);
            for (int k = 0; k < copyLen; ++k)
                dst[outPos + k] += src[bestInPos + k] * hann[static_cast<size_t>(k)];
        }
        for (int k = 0; k < copyLen; ++k)
        {
            const float w = hann[static_cast<size_t>(k)];
            outMono[static_cast<size_t>(outPos + k)] += inMono[static_cast<size_t>(bestInPos + k)] * w;
            norm[static_cast<size_t>(outPos + k)] += w;
        }

        outPos += hopOut;
    }

    for (int ch = 0; ch < numCh; ++ch)
    {
        float* dst = out.getWritePointer(ch);
        for (int i = 0; i < outFrames; ++i)
        {
            const float w = norm[static_cast<size_t>(i)];
            if (w > 1e-4f)
                dst[i] /= w;
        }
    }
    return out;
}

std::shared_ptr<PreparedAudioBuffer> CacheManager::prepareAudioOffline(
    const juce::AudioBuffer<float>& rawAudio,
    double sourceSampleRate,
    double sourceBpm,
    double targetBpm,
    int pitchSemitones,
    double targetSampleRate,
    SliceMode sliceMode,
    PoolCategory category,
    uint32_t sourceRevision)
{
    auto prepared = std::make_shared<PreparedAudioBuffer>();
    prepared->sampleRate = targetSampleRate > 0.0 ? targetSampleRate : 44100.0;
    prepared->targetBpm = targetBpm > 20.0 ? targetBpm : 120.0;
    prepared->sourceRevision = sourceRevision;

    // Enforce category safety rule: Drum sources NEVER receive melodic pitch transposition.
    const int effectivePitch = (category == PoolCategory::Drum) ? 0 : std::clamp(pitchSemitones, -18, 18);
    prepared->pitchSemitones = effectivePitch;

    juce::AudioBuffer<float> working = rawAudio;

    // 1. Sample rate conversion if needed
    if (sourceSampleRate > 0.0 && std::abs(sourceSampleRate - prepared->sampleRate) > 1.0)
    {
        const double srRatio = sourceSampleRate / prepared->sampleRate;
        working = resampleCubic(working, srRatio);
    }

    // 2 & 3. Combined single-pass Pitch Shift + Tempo Sync!
    // Combining pitch time-compensation and BPM stretch into ONE WSOLA pass cuts transient smearing
    // and phase artifacts in half compared to running WSOLA twice.
    double combinedTimeScale = 1.0;
    if (effectivePitch != 0)
    {
        const double pitchRatio = std::pow(2.0, static_cast<double>(effectivePitch) / 12.0);
        working = resampleCubic(working, pitchRatio);
        combinedTimeScale *= pitchRatio;
    }
    if (sourceBpm >= 50.0 && sourceBpm <= 220.0 && targetBpm >= 40.0 && targetBpm <= 240.0)
    {
        // Half-Time / Double-Time Smart BPM Snap:
        // e.g. a 70 BPM loop in a 140 BPM host snaps to 140/140 = 1.0x (zero WSOLA quality loss!)
        double effectiveSrcBpm = sourceBpm;
        const double rawScale = sourceBpm / targetBpm;
        if (rawScale < 0.72 && std::abs((sourceBpm * 2.0) / targetBpm - 1.0) < std::abs(rawScale - 1.0))
            effectiveSrcBpm = sourceBpm * 2.0;
        else if (rawScale > 1.40 && std::abs((sourceBpm * 0.5) / targetBpm - 1.0) < std::abs(rawScale - 1.0))
            effectiveSrcBpm = sourceBpm * 0.5;

        const double bpmScale = std::clamp(effectiveSrcBpm / targetBpm, 0.5, 2.0);
        if (std::abs(bpmScale - 1.0) >= 0.015)
            combinedTimeScale *= bpmScale;
    }
    combinedTimeScale = std::clamp(combinedTimeScale, 0.30, 3.2);
    if (std::abs(combinedTimeScale - 1.0) >= 0.012)
        working = timeStretchWsola(working, prepared->sampleRate, combinedTimeScale, category);

    // Ensure stereo output buffer for uniform audio-thread playback
    if (working.getNumChannels() == 1)
    {
        juce::AudioBuffer<float> stereo(2, working.getNumSamples());
        stereo.copyFrom(0, 0, working, 0, 0, working.getNumSamples());
        stereo.copyFrom(1, 0, working, 0, 0, working.getNumSamples());
        prepared->audio = std::move(stereo);
    }
    else
    {
        prepared->audio = std::move(working);
    }

    // 3.5 Gentle RMS loudness normalization (-14 dBFS target, bounded +/-12 dB, peak ceiling -0.7 dBFS)
    // Ensures different sample packs blend smoothly during Relay transitions without jarring volume jumps.
    {
        const int nFrames = prepared->audio.getNumSamples();
        const int nCh = prepared->audio.getNumChannels();
        double activeSumSq = 0.0;
        int64_t activeCount = 0;
        float maxPeak = 0.0f;
        for (int ch = 0; ch < nCh; ++ch)
        {
            const float* p = prepared->audio.getReadPointer(ch);
            for (int i = 0; i < nFrames; ++i)
            {
                const float a = std::abs(p[i]);
                if (a > maxPeak) maxPeak = a;
                if (a > 0.005f)
                {
                    activeSumSq += static_cast<double>(p[i]) * static_cast<double>(p[i]);
                    ++activeCount;
                }
            }
        }
        if (activeCount > 64 && maxPeak > 1e-4f)
        {
            const float activeRms = static_cast<float>(std::sqrt(activeSumSq / static_cast<double>(activeCount)));
            constexpr float kTargetRms = 0.20f; // ~ -14 dBFS
            float gain = std::clamp(kTargetRms / std::max(1e-4f, activeRms), 0.25f, 8.0f);
            if (maxPeak * gain > 0.92f)
                gain = 0.92f / maxPeak;
            if (std::abs(gain - 1.0f) > 0.03f)
                prepared->audio.applyGain(gain);
        }
    }

    // 4. Offline slicing on the prepared tempo-synced buffer
    prepared->slices = OfflineSlicer::sliceBuffer(
        prepared->audio, prepared->sampleRate, prepared->targetBpm, sliceMode, category);

    return prepared;
}

std::shared_ptr<const PreparedAudioBuffer> CacheManager::getOrPrepareAsync(
    const CacheKey& key,
    std::shared_ptr<const juce::AudioBuffer<float>> rawAudio,
    double sourceSampleRate,
    double sourceBpm,
    std::function<void(std::shared_ptr<const PreparedAudioBuffer>)> onReady)
{
    const juce::String keyStr = key.toKeyString();
    const std::string stdKey = keyStr.toStdString();

    {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = lookup.find(stdKey);
        if (it != lookup.end())
        {
            lruList.splice(lruList.begin(), lruList, it->second);
            return it->second->buffer;
        }
    }

    if (!rawAudio)
        return nullptr;

    pool.addJob([this, key, keyStr, rawAudio, sourceSampleRate, sourceBpm, onReady = std::move(onReady)]() {
        auto prepared = prepareAudioOffline(
            *rawAudio,
            sourceSampleRate,
            sourceBpm,
            static_cast<double>(key.targetBpmTenths) * 0.1,
            key.pitchSemitones,
            static_cast<double>(key.targetSampleRate),
            static_cast<SliceMode>(key.sliceMode),
            static_cast<PoolCategory>(key.category),
            key.revision);

        {
            std::lock_guard<std::mutex> lock(mutex);
            insertLocked(keyStr, prepared);
        }

        if (onReady)
            onReady(prepared);
    });

    return nullptr;
}

void CacheManager::insertLocked(const juce::String& keyStr, std::shared_ptr<const PreparedAudioBuffer> buf)
{
    const std::string stdKey = keyStr.toStdString();
    const size_t bytes = static_cast<size_t>(buf->audio.getNumChannels())
                       * static_cast<size_t>(buf->audio.getNumSamples())
                       * sizeof(float);

    auto it = lookup.find(stdKey);
    if (it != lookup.end())
    {
        usedBytes -= it->second->bytes;
        lruList.erase(it->second);
        lookup.erase(it);
    }

    lruList.push_front(CacheEntry{ keyStr, std::move(buf), bytes });
    lookup[stdKey] = lruList.begin();
    usedBytes += bytes;
    evictIfNeededLocked();
}

void CacheManager::evictIfNeededLocked()
{
    while (usedBytes > maxBytes && lruList.size() > 1)
    {
        const auto& back = lruList.back();
        usedBytes -= back.bytes;
        lookup.erase(back.key.toStdString());
        lruList.pop_back();
    }
}

void CacheManager::clear()
{
    std::lock_guard<std::mutex> lock(mutex);
    lruList.clear();
    lookup.clear();
    usedBytes = 0;
}

size_t CacheManager::currentMemoryBytes() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return usedBytes;
}

size_t CacheManager::entryCount() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return lruList.size();
}

} // namespace starlight

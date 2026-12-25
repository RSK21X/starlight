#include "audio/OfflineSlicer.h"
#include <algorithm>
#include <cmath>

namespace starlight
{

static int64_t snapToZeroCrossing(const juce::AudioBuffer<float>& buffer, int64_t frame, double sampleRate)
{
    const int64_t total = buffer.getNumSamples();
    if (frame <= 0 || frame >= total - 1 || buffer.getNumChannels() <= 0)
        return frame;

    const int64_t radius = std::max<int64_t>(16, static_cast<int64_t>(sampleRate * 0.002)); // +/- 2 ms
    const int64_t lo = std::max<int64_t>(1, frame - radius);
    const int64_t hi = std::min<int64_t>(total - 1, frame + radius);
    const float* ch0 = buffer.getReadPointer(0);

    int64_t bestFrame = frame;
    int64_t bestDist = radius + 1;
    float bestAbs = std::abs(ch0[frame]);
    bool foundCrossing = false;

    for (int64_t i = lo; i <= hi; ++i)
    {
        const float a = ch0[i - 1];
        const float b = ch0[i];
        const bool crosses = (a <= 0.0f && b >= 0.0f) || (a >= 0.0f && b <= 0.0f);
        const int64_t dist = std::abs(i - frame);
        if (crosses)
        {
            if (!foundCrossing || dist < bestDist)
            {
                foundCrossing = true;
                bestDist = dist;
                bestFrame = i;
            }
        }
        else if (!foundCrossing && std::abs(b) < bestAbs)
        {
            bestAbs = std::abs(b);
            bestFrame = i;
        }
    }
    return bestFrame;
}

static void populateSliceWaveform(const juce::AudioBuffer<float>& buffer, SliceMeta& slice)
{
    slice.miniWaveform.fill(0.0f);
    const int64_t total = buffer.getNumSamples();
    const int64_t start = std::clamp<int64_t>(slice.startFrame, 0, total);
    const int64_t end = std::clamp<int64_t>(slice.endFrame, start + 1, total);
    const int64_t len = end - start;
    if (len <= 0 || buffer.getNumChannels() <= 0)
        return;

    float maxPeak = 0.0f;
    const int bins = static_cast<int>(slice.miniWaveform.size());
    for (int b = 0; b < bins; ++b)
    {
        const int64_t bStart = start + (b * len) / bins;
        const int64_t bEnd = std::max(bStart + 1, start + ((b + 1) * len) / bins);
        float p = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            const float* ptr = buffer.getReadPointer(ch);
            for (int64_t i = bStart; i < std::min(end, bEnd); ++i)
                p = std::max(p, std::abs(ptr[i]));
        }
        slice.miniWaveform[static_cast<size_t>(b)] = std::clamp(p, 0.0f, 1.0f);
        maxPeak = std::max(maxPeak, p);
    }
    slice.peakEnergy = maxPeak;
}

std::vector<SliceMeta> OfflineSlicer::sliceBuffer(const juce::AudioBuffer<float>& buffer,
                                                  double sampleRate,
                                                  double sourceBpm,
                                                  SliceMode mode,
                                                  PoolCategory category)
{
    std::vector<SliceMeta> slices;
    const int64_t totalFrames = buffer.getNumSamples();
    if (totalFrames <= 0 || sampleRate <= 0.0)
        return slices;

    const double bpm = (sourceBpm >= 50.0 && sourceBpm <= 220.0) ? sourceBpm : 120.0;
    const double framesPerBeat = sampleRate * 60.0 / bpm;

    // Transient-aware slicing (especially for Drum pool)
    if (mode == SliceMode::Transient || (category == PoolCategory::Drum && mode == SliceMode::Grid))
    {
        const int hop = std::max(64, static_cast<int>(sampleRate * 0.005)); // 5 ms
        const int numHops = static_cast<int>(totalFrames / hop);
        std::vector<float> energy(static_cast<size_t>(std::max(1, numHops)), 0.0f);
        const float* ch0 = buffer.getReadPointer(0);
        for (int h = 0; h < numHops; ++h)
        {
            float e = 0.0f;
            const int s = h * hop;
            const int eIdx = std::min(static_cast<int>(totalFrames), s + hop);
            for (int i = s; i < eIdx; ++i)
                e += std::abs(ch0[i]);
            energy[static_cast<size_t>(h)] = e / static_cast<float>(eIdx - s);
        }

        std::vector<int64_t> onsets;
        onsets.push_back(0);
        const int minSpacingHops = std::max(10, static_cast<int>(0.075 * sampleRate / hop)); // 75 ms min
        int lastOnsetHop = 0;
        for (int h = 2; h < numHops - 1; ++h)
        {
            const float prev = energy[static_cast<size_t>(h - 1)];
            const float curr = energy[static_cast<size_t>(h)];
            if ((h - lastOnsetHop) >= minSpacingHops && curr > 0.04f && curr > prev * 1.85f)
            {
                onsets.push_back(static_cast<int64_t>(h) * hop);
                lastOnsetHop = h;
                if (onsets.size() >= 32)
                    break;
            }
        }

        // Require at least 4 onsets spanning at least 50% of the loop; otherwise fall back to musical grid
        // so random Start always has rich start positions across the entire loop!
        const bool goodCoverage = (onsets.size() >= 4)
            && (onsets.back() >= totalFrames / 2);
        if (goodCoverage)
        {
            for (size_t i = 0; i < onsets.size(); ++i)
            {
                SliceMeta m;
                m.sliceId = static_cast<int>(i);
                m.startFrame = (i == 0) ? 0 : snapToZeroCrossing(buffer, onsets[i], sampleRate);
                m.endFrame = (i + 1 < onsets.size()) ? snapToZeroCrossing(buffer, onsets[i + 1], sampleRate) : totalFrames;
                if (m.endFrame <= m.startFrame)
                    m.endFrame = std::min(totalFrames, m.startFrame + 64);
                m.musicalBeats = static_cast<double>(m.endFrame - m.startFrame) / framesPerBeat;
                m.cacheReady = true;
                populateSliceWaveform(buffer, m);
                slices.push_back(m);
            }
            return slices;
        }
    }

    // Musical grid / phrase / texture slicing (ensure rich slice variety even on short Texture loops)
    double sliceBeats = 0.5;
    if (mode == SliceMode::Phrase)
        sliceBeats = 1.0;
    else if (mode == SliceMode::Texture || category == PoolCategory::Texture)
        sliceBeats = 1.0;
    else
        sliceBeats = 0.5;

    const int64_t sliceFrames = std::max<int64_t>(1024, static_cast<int64_t>(std::round(framesPerBeat * sliceBeats)));
    int numSlices = static_cast<int>(std::ceil(static_cast<double>(totalFrames) / static_cast<double>(sliceFrames)));
    const int minSlices = (totalFrames >= static_cast<int64_t>(sampleRate * 1.2)) ? 4 : 2;
    numSlices = std::clamp(numSlices, minSlices, 32);

    const int64_t evenFrames = std::max<int64_t>(1, totalFrames / numSlices);
    for (int i = 0; i < numSlices; ++i)
    {
        SliceMeta m;
        m.sliceId = i;
        m.startFrame = (i == 0) ? 0 : snapToZeroCrossing(buffer, static_cast<int64_t>(i) * evenFrames, sampleRate);
        m.endFrame = (i == numSlices - 1) ? totalFrames : snapToZeroCrossing(buffer, static_cast<int64_t>(i + 1) * evenFrames, sampleRate);
        if (m.endFrame <= m.startFrame)
            m.endFrame = std::min(totalFrames, m.startFrame + 64);
        m.musicalBeats = static_cast<double>(m.endFrame - m.startFrame) / framesPerBeat;
        m.cacheReady = true;
        populateSliceWaveform(buffer, m);
        slices.push_back(m);
    }
    return slices;
}

} // namespace starlight

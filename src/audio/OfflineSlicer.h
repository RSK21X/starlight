#pragma once

#include "model/StarlightState.h"

namespace starlight
{

class OfflineSlicer
{
public:
    // Generates slices offline according to SliceMode & PoolCategory.
    // Never called on the real-time audio thread.
    static std::vector<SliceMeta> sliceBuffer(const juce::AudioBuffer<float>& buffer,
                                              double sampleRate,
                                              double sourceBpm,
                                              SliceMode mode,
                                              PoolCategory category);
};

} // namespace starlight

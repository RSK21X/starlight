#pragma once

#include "model/StarlightState.h"
#include <functional>
#include <list>
#include <mutex>
#include <unordered_map>

namespace starlight
{

struct CacheKey
{
    juce::String sampleId;
    uint32_t revision = 1;
    int targetBpmTenths = 1200; // BPM * 10
    int pitchSemitones = 0;
    int targetSampleRate = 44100;
    int sliceMode = 0;
    int category = 0;
    int processingVersion = 1;

    juce::String toKeyString() const
    {
        return sampleId + "_" + juce::String(revision)
             + "_" + juce::String(targetBpmTenths)
             + "_" + juce::String(pitchSemitones)
             + "_" + juce::String(targetSampleRate)
             + "_" + juce::String(sliceMode)
             + "_" + juce::String(category)
             + "_v" + juce::String(processingVersion);
    }
};

// Background offline time-stretch (WSOLA) & pitch-shift cache with bounded LRU memory.
// Never blocks the audio thread.
class CacheManager
{
public:
    explicit CacheManager(size_t maxMemoryBytes = 128 * 1024 * 1024);
    ~CacheManager();

    // Synchronous preparation helper (callable from background worker or unit tests).
    static std::shared_ptr<PreparedAudioBuffer> prepareAudioOffline(
        const juce::AudioBuffer<float>& rawAudio,
        double sourceSampleRate,
        double sourceBpm,
        double targetBpm,
        int pitchSemitones,
        double targetSampleRate,
        SliceMode sliceMode,
        PoolCategory category,
        uint32_t sourceRevision);

    // Asynchronous request: returns cached buffer immediately if present,
    // otherwise schedules preparation on background thread pool and invokes callback.
    std::shared_ptr<const PreparedAudioBuffer> getOrPrepareAsync(
        const CacheKey& key,
        std::shared_ptr<const juce::AudioBuffer<float>> rawAudio,
        double sourceSampleRate,
        double sourceBpm,
        std::function<void(std::shared_ptr<const PreparedAudioBuffer>)> onReady);

    void clear();
    size_t currentMemoryBytes() const;
    size_t entryCount() const;

private:
    struct CacheEntry
    {
        juce::String key;
        std::shared_ptr<const PreparedAudioBuffer> buffer;
        size_t bytes = 0;
    };

    void insertLocked(const juce::String& keyStr, std::shared_ptr<const PreparedAudioBuffer> buf);
    void evictIfNeededLocked();

    size_t maxBytes;
    size_t usedBytes = 0;
    mutable std::mutex mutex;
    std::list<CacheEntry> lruList;
    std::unordered_map<std::string, std::list<CacheEntry>::iterator> lookup;
    juce::ThreadPool pool { 2 };
};

} // namespace starlight

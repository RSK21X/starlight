#pragma once

#include "model/StarlightState.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace starlight
{

struct EligibleCountInfo
{
    int totalMatching = 0;
    int availableAfterRecent = 0;
    int analyzingCount = 0;
};

struct FilterCountsSnapshot
{
    std::array<int, 5> categoryCounts {};      // All, Melodic, Drums, Texture, FX (for active QuickLoad typeFilter)
    std::array<int, 4> typeCounts {};          // Loops, Phrases, OneShots, Any (for active QuickLoad pool)
    std::array<int, 4> customMixAvailable {};  // Melodic, Drums, Texture, FX matching each row's sampleType
    std::array<int, 4> customMixUnused {};     // Not-recently-loaded counts for each Custom Mix row
    int totalMatching = 0;
    int availableUnused = 0;
    int analyzingCount = 0;
};

class LibraryScanner
{
public:
    LibraryScanner();
    ~LibraryScanner();

    static bool isSupportedAudioFile(const juce::File& file);

    // Recursively scans a folder on a background thread and incrementally classifies
    // discovered files into the versioned persistent index without blocking audio/UI.
    void scanFolderAsync(const juce::File& folder,
                         std::function<void(std::vector<juce::File>)> onComplete);

    std::vector<juce::File> getIndexedFiles() const;
    std::vector<SampleRecord> getIndexedRecords() const;
    std::optional<SampleRecord> getRecordByPath(const juce::String& filePath) const;
    std::vector<juce::File> getWatchedFolders() const;
    bool isScanning() const noexcept { return scanningCount.load() > 0; }
    bool isAnalyzing() const noexcept { return analyzingCount.load() > 0; }
    void removeFolder(const juce::File& folder);
    void reanalyzeAllAsync(std::function<void()> onDone);
    void clearAll();

    // Real accurate eligible sample counting for Quick Load, Custom Mix & Sample Library UI
    EligibleCountInfo countEligible(const QuickLoadSettings& settings,
                                    const std::deque<juce::String>& recentPaths) const;
    FilterCountsSnapshot computeFilterCounts(const QuickLoadSettings& settings,
                                             const std::deque<juce::String>& recentPaths) const;

    // Persist manual classification & key overrides across rescans and classifier upgrades
    void setManualOverride(const juce::String& filePath, int typeOverride, int categoryOverride);
    void setManualKeyOverride(const juce::String& filePath, int keyOverride, int modeOverride);
    void reanalyzeFileAsync(const juce::File& file, std::function<void(SampleRecord)> onDone);

private:
    juce::File getIndexFile() const;
    void loadPersistentIndex();
    void savePersistentIndexLocked() const;
    void scheduleBackgroundAnalysis(const std::vector<juce::File>& files);

    mutable std::mutex mutex;
    std::vector<juce::File> folders;
    std::vector<juce::File> indexedFiles;
    std::unordered_map<std::string, SampleRecord> recordByPath;
    std::atomic<int> scanningCount { 0 };
    std::atomic<int> analyzingCount { 0 };
    juce::ThreadPool scanPool { 1 };
    juce::ThreadPool analysisPool { 2 };
};

} // namespace starlight

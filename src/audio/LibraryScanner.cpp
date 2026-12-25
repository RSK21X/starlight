#include "audio/LibraryScanner.h"
#include "audio/AudioAnalyzer.h"

namespace starlight
{

LibraryScanner::LibraryScanner()
{
    loadPersistentIndex();
}

LibraryScanner::~LibraryScanner()
{
    scanPool.removeAllJobs(true, 3000);
    analysisPool.removeAllJobs(true, 3000);
    std::lock_guard<std::mutex> lock(mutex);
    savePersistentIndexLocked();
}

bool LibraryScanner::isSupportedAudioFile(const juce::File& file)
{
    if (!file.existsAsFile())
        return false;
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";
}

juce::File LibraryScanner::getIndexFile() const
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("starlight");
    dir.createDirectory();
    return dir.getChildFile("sample_index.xml");
}

void LibraryScanner::loadPersistentIndex()
{
    const auto f = getIndexFile();
    if (!f.existsAsFile())
        return;

    auto xml = juce::XmlDocument::parse(f);
    if (!xml || !xml->hasTagName("starlightSampleIndex"))
        return;

    std::lock_guard<std::mutex> lock(mutex);
    for (auto* e : xml->getChildIterator())
    {
        if (!e->hasTagName("sample"))
            continue;
        SampleRecord r;
        r.sampleId = e->getStringAttribute("sampleId");
        r.filePath = e->getStringAttribute("filePath");
        r.fileName = e->getStringAttribute("fileName");
        r.displayName = e->getStringAttribute("displayName");
        r.fileSize = e->getStringAttribute("fileSize").getLargeIntValue();
        r.lastModifiedMs = e->getStringAttribute("lastModified").getLargeIntValue();
        r.durationSeconds = e->getDoubleAttribute("duration", 0.0);
        r.sampleRate = e->getDoubleAttribute("sampleRate", 44100.0);
        r.numChannels = e->getIntAttribute("channels", 2);
        r.detectedBpm = e->getDoubleAttribute("bpm", 0.0);
        r.bpmConfidence = e->getDoubleAttribute("bpmConf", 0.0);
        r.detectedKey = e->getIntAttribute("key", -1);
        r.detectedKeyMode = static_cast<KeyMode>(std::clamp(e->getIntAttribute("keyMode", 0), 0, 1));
        r.keyConfidence = e->getDoubleAttribute("keyConf", 0.0);
        r.isTonal = e->getBoolAttribute("isTonal", false);
        r.sampleType = static_cast<SampleType>(std::clamp(e->getIntAttribute("sampleType", 0), 0, 3));
        r.sampleTypeConfidence = static_cast<float>(e->getDoubleAttribute("typeConf", 0.0));
        r.soundCategory = static_cast<SoundCategory>(std::clamp(e->getIntAttribute("soundCategory", 0), 0, 4));
        r.categoryConfidence = static_cast<float>(e->getDoubleAttribute("catConf", 0.0));
        r.classificationEvidence = e->getStringAttribute("evidence");
        r.manualTypeOverride = e->getIntAttribute("manualType", -1);
        r.manualCategoryOverride = e->getIntAttribute("manualCat", -1);
        r.overrideKey = e->getIntAttribute("overrideKey", -1);
        r.overrideKeyMode = e->getIntAttribute("overrideKeyMode", -1);
        r.classifierVersion = e->getIntAttribute("classifierVersion", 0);
        r.analysisStatus = (r.classifierVersion == kClassifierVersion)
            ? AnalysisStatus::Ready
            : AnalysisStatus::Pending; // Outdated classifier version -> re-analyze asynchronously while keeping overrides!
        r.isOneShot = (r.effectiveSampleType() == SampleType::OneShot);
        if (r.filePath.isNotEmpty())
            recordByPath[r.filePath.toStdString()] = std::move(r);
    }
}

void LibraryScanner::savePersistentIndexLocked() const
{
    auto root = std::make_unique<juce::XmlElement>("starlightSampleIndex");
    root->setAttribute("schemaVersion", kSchemaVersion);
    root->setAttribute("classifierVersion", kClassifierVersion);

    for (const auto& [path, r] : recordByPath)
    {
        auto* e = root->createNewChildElement("sample");
        e->setAttribute("sampleId", r.sampleId);
        e->setAttribute("filePath", r.filePath);
        e->setAttribute("fileName", r.fileName);
        e->setAttribute("displayName", r.displayName);
        e->setAttribute("fileSize", juce::String(r.fileSize));
        e->setAttribute("lastModified", juce::String(r.lastModifiedMs));
        e->setAttribute("duration", r.durationSeconds);
        e->setAttribute("sampleRate", r.sampleRate);
        e->setAttribute("channels", r.numChannels);
        e->setAttribute("bpm", r.detectedBpm);
        e->setAttribute("bpmConf", r.bpmConfidence);
        e->setAttribute("key", r.detectedKey);
        e->setAttribute("keyMode", static_cast<int>(r.detectedKeyMode));
        e->setAttribute("keyConf", r.keyConfidence);
        e->setAttribute("isTonal", r.isTonal);
        e->setAttribute("sampleType", static_cast<int>(r.sampleType));
        e->setAttribute("typeConf", static_cast<double>(r.sampleTypeConfidence));
        e->setAttribute("soundCategory", static_cast<int>(r.soundCategory));
        e->setAttribute("catConf", static_cast<double>(r.categoryConfidence));
        e->setAttribute("evidence", r.classificationEvidence);
        e->setAttribute("manualType", r.manualTypeOverride);
        e->setAttribute("manualCat", r.manualCategoryOverride);
        e->setAttribute("overrideKey", r.overrideKey);
        e->setAttribute("overrideKeyMode", r.overrideKeyMode);
        e->setAttribute("classifierVersion", r.classifierVersion);
    }

    root->writeTo(getIndexFile());
}

void LibraryScanner::scheduleBackgroundAnalysis(const std::vector<juce::File>& files)
{
    std::vector<juce::File> needsWork;
    {
        std::lock_guard<std::mutex> lock(mutex);
        for (const auto& f : files)
        {
            const auto key = f.getFullPathName().toStdString();
            const int64_t sz = f.getSize();
            const int64_t mod = f.getLastModificationTime().toMilliseconds();
            auto it = recordByPath.find(key);
            if (it != recordByPath.end()
                && it->second.classifierVersion == kClassifierVersion
                && it->second.analysisStatus == AnalysisStatus::Ready
                && it->second.fileSize == sz
                && it->second.lastModifiedMs == mod)
            {
                continue; // Fresh cached classification
            }
            // Preserve existing manual overrides across classifier upgrades
            SampleRecord pending;
            if (it != recordByPath.end())
                pending = it->second;
            pending.filePath = f.getFullPathName();
            pending.fileName = f.getFileName();
            pending.displayName = f.getFileNameWithoutExtension();
            pending.analysisStatus = AnalysisStatus::Analyzing;
            recordByPath[key] = pending;
            needsWork.push_back(f);
        }
    }

    if (needsWork.empty())
        return;

    analyzingCount.fetch_add(static_cast<int>(needsWork.size()));
    for (const auto& f : needsWork)
    {
        analysisPool.addJob([this, f]() {
            SampleRecord analyzed;
            const bool ok = AudioAnalyzer::analyzeFileMetadataOnly(f, analyzed);
            {
                std::lock_guard<std::mutex> lock(mutex);
                const auto key = f.getFullPathName().toStdString();
                auto it = recordByPath.find(key);
                if (it != recordByPath.end())
                {
                    analyzed.manualTypeOverride = it->second.manualTypeOverride;
                    analyzed.manualCategoryOverride = it->second.manualCategoryOverride;
                    analyzed.overrideKey = it->second.overrideKey;
                    analyzed.overrideKeyMode = it->second.overrideKeyMode;
                }
                analyzed.analysisStatus = ok ? AnalysisStatus::Ready : AnalysisStatus::Error;
                recordByPath[key] = std::move(analyzed);
            }
            if (analyzingCount.fetch_sub(1) == 1)
            {
                std::lock_guard<std::mutex> lock(mutex);
                savePersistentIndexLocked();
            }
        });
    }
}

void LibraryScanner::scanFolderAsync(const juce::File& folder,
                                     std::function<void(std::vector<juce::File>)> onComplete)
{
    if (!folder.isDirectory())
        return;

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (std::find(folders.begin(), folders.end(), folder) == folders.end())
            folders.push_back(folder);
    }

    scanningCount.fetch_add(1);
    scanPool.addJob([this, folder, onComplete = std::move(onComplete)]() {
        std::vector<juce::File> found;
        juce::RangedDirectoryIterator iter(folder, true, "*", juce::File::findFiles);
        for (const auto& entry : iter)
        {
            const auto f = entry.getFile();
            if (isSupportedAudioFile(f))
            {
                found.push_back(f);
                if (found.size() >= 2000)
                    break;
            }
        }
        std::sort(found.begin(), found.end(), [](const juce::File& a, const juce::File& b) {
            return a.getFullPathName() < b.getFullPathName();
        });

        {
            std::lock_guard<std::mutex> lock(mutex);
            for (const auto& f : found)
                if (std::find(indexedFiles.begin(), indexedFiles.end(), f) == indexedFiles.end())
                    indexedFiles.push_back(f);
        }

        scheduleBackgroundAnalysis(found);
        scanningCount.fetch_sub(1);

        if (onComplete)
            onComplete(std::move(found));
    });
}

void LibraryScanner::removeFolder(const juce::File& folder)
{
    std::lock_guard<std::mutex> lock(mutex);
    const auto targetPath = folder.getFullPathName();
    folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const juce::File& f) {
        return f.getFullPathName() == targetPath;
    }), folders.end());

    indexedFiles.erase(std::remove_if(indexedFiles.begin(), indexedFiles.end(), [&](const juce::File& f) {
        return f.isAChildOf(folder);
    }), indexedFiles.end());
}

void LibraryScanner::reanalyzeAllAsync(std::function<void()> onDone)
{
    std::vector<juce::File> filesCopy;
    {
        std::lock_guard<std::mutex> lock(mutex);
        filesCopy = indexedFiles;
        for (const auto& f : filesCopy)
        {
            auto it = recordByPath.find(f.getFullPathName().toStdString());
            if (it != recordByPath.end())
            {
                it->second.classifierVersion = 0; // force fresh classification while preserving manual overrides
                it->second.analysisStatus = AnalysisStatus::Pending;
            }
        }
    }
    if (filesCopy.empty())
    {
        if (onDone) onDone();
        return;
    }
    scheduleBackgroundAnalysis(filesCopy);
    if (onDone) onDone();
}

void LibraryScanner::clearAll()
{
    std::lock_guard<std::mutex> lock(mutex);
    folders.clear();
    indexedFiles.clear();
}

std::vector<juce::File> LibraryScanner::getIndexedFiles() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return indexedFiles;
}

std::vector<SampleRecord> LibraryScanner::getIndexedRecords() const
{
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<SampleRecord> out;
    out.reserve(indexedFiles.size());
    for (const auto& f : indexedFiles)
    {
        auto it = recordByPath.find(f.getFullPathName().toStdString());
        if (it != recordByPath.end())
            out.push_back(it->second);
    }
    return out;
}

std::optional<SampleRecord> LibraryScanner::getRecordByPath(const juce::String& filePath) const
{
    std::lock_guard<std::mutex> lock(mutex);
    auto it = recordByPath.find(filePath.toStdString());
    if (it != recordByPath.end())
        return it->second;
    return std::nullopt;
}

std::vector<juce::File> LibraryScanner::getWatchedFolders() const
{
    std::lock_guard<std::mutex> lock(mutex);
    return folders;
}

EligibleCountInfo LibraryScanner::countEligible(const QuickLoadSettings& settings,
                                                const std::deque<juce::String>& recentPaths) const
{
    EligibleCountInfo info;
    info.analyzingCount = analyzingCount.load();
    std::lock_guard<std::mutex> lock(mutex);

    for (const auto& f : indexedFiles)
    {
        const auto p = f.getFullPathName();
        auto it = recordByPath.find(p.toStdString());
        if (it == recordByPath.end())
            continue;
        if (!it->second.matchesStrictFilter(settings))
            continue;
        ++info.totalMatching;
        if (!settings.avoidRecent || std::find(recentPaths.begin(), recentPaths.end(), p) == recentPaths.end())
            ++info.availableAfterRecent;
    }
    return info;
}

FilterCountsSnapshot LibraryScanner::computeFilterCounts(const QuickLoadSettings& settings,
                                                         const std::deque<juce::String>& recentPaths) const
{
    FilterCountsSnapshot snap;
    snap.analyzingCount = analyzingCount.load();
    std::lock_guard<std::mutex> lock(mutex);

    for (const auto& f : indexedFiles)
    {
        const auto p = f.getFullPathName();
        auto it = recordByPath.find(p.toStdString());
        if (it == recordByPath.end())
            continue;
        const auto& rec = it->second;
        if (rec.analysisStatus != AnalysisStatus::Ready)
            continue;

        const bool isUnused = !settings.avoidRecent
            || (std::find(recentPaths.begin(), recentPaths.end(), p) == recentPaths.end());

        // 1. Dynamic category counts for the currently selected Quick Load Sample Type
        for (int c = 0; c < 5; ++c)
        {
            if (rec.matchesCategoryAndType(static_cast<QuickLoadPool>(c), settings.typeFilter))
                ++snap.categoryCounts[static_cast<size_t>(c)];
        }

        // 2. Dynamic sample type counts for the currently selected Quick Load Sound Category
        for (int t = 0; t < 4; ++t)
        {
            if (rec.matchesCategoryAndType(settings.pool, static_cast<QuickLoadTypeFilter>(t)))
                ++snap.typeCounts[static_cast<size_t>(t)];
        }

        // 3. Active Quick Load summary count
        if (rec.matchesCategoryAndType(settings.pool, settings.typeFilter))
        {
            ++snap.totalMatching;
            if (isUnused)
                ++snap.availableUnused;
        }

        // 4. Independent Custom Mix row counts (Melodic, Drums, Texture, FX)
        for (int r = 0; r < 4; ++r)
        {
            const auto& row = settings.customMix.categories[static_cast<size_t>(r)];
            if (rec.matchesCategoryAndType(soundCategoryToQuickLoadPool(row.category), row.sampleType))
            {
                ++snap.customMixAvailable[static_cast<size_t>(r)];
                if (isUnused)
                    ++snap.customMixUnused[static_cast<size_t>(r)];
            }
        }
    }
    return snap;
}

void LibraryScanner::setManualOverride(const juce::String& filePath, int typeOverride, int categoryOverride)
{
    std::lock_guard<std::mutex> lock(mutex);
    auto it = recordByPath.find(filePath.toStdString());
    if (it != recordByPath.end())
    {
        it->second.manualTypeOverride = typeOverride;
        it->second.manualCategoryOverride = categoryOverride;
        it->second.isOneShot = (it->second.effectiveSampleType() == SampleType::OneShot);
        savePersistentIndexLocked();
    }
}

void LibraryScanner::setManualKeyOverride(const juce::String& filePath, int keyOverride, int modeOverride)
{
    std::lock_guard<std::mutex> lock(mutex);
    auto it = recordByPath.find(filePath.toStdString());
    if (it != recordByPath.end())
    {
        it->second.overrideKey = (keyOverride >= 0 && keyOverride < 12) ? keyOverride : -1;
        it->second.overrideKeyMode = (modeOverride == 0 || modeOverride == 1) ? modeOverride : -1;
        if (it->second.overrideKey >= 0)
            it->second.isTonal = true;
        savePersistentIndexLocked();
    }
}

void LibraryScanner::reanalyzeFileAsync(const juce::File& file, std::function<void(SampleRecord)> onDone)
{
    analysisPool.addJob([this, file, onDone = std::move(onDone)]() {
        SampleRecord analyzed;
        const bool ok = AudioAnalyzer::analyzeFileMetadataOnly(file, analyzed);
        {
            std::lock_guard<std::mutex> lock(mutex);
            const auto key = file.getFullPathName().toStdString();
            auto it = recordByPath.find(key);
            if (it != recordByPath.end())
            {
                analyzed.manualTypeOverride = it->second.manualTypeOverride;
                analyzed.manualCategoryOverride = it->second.manualCategoryOverride;
            }
            analyzed.analysisStatus = ok ? AnalysisStatus::Ready : AnalysisStatus::Error;
            recordByPath[key] = analyzed;
            savePersistentIndexLocked();
        }
        if (onDone)
            onDone(analyzed);
    });
}

} // namespace starlight

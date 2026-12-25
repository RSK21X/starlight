#include "audio/AudioAnalyzer.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <regex>
#include <set>

namespace starlight
{

namespace
{

struct PathSignals
{
    int loopScore = 0;
    int oneShotScore = 0;
    int phraseScore = 0;

    int melodicScore = 0;
    int drumScore = 0;
    int textureScore = 0;
    int fxScore = 0;

    bool hasExplicitOneShotDir = false;
    bool hasExplicitLoopDir = false;
    bool hasConflict = false;
    juce::String evidence;
};

struct AudioFeatures
{
    double durationSec = 0.0;
    double effectiveDurationSec = 0.0;
    double rmsQ0 = 0.0;
    double rmsQ1 = 0.0;
    double rmsQ2 = 0.0;
    double rmsQ3 = 0.0;
    double decayRatio = 1.0;       // rmsQ3 / max(rmsQ0, 1e-6)
    double riseRatio = 1.0;        // rmsQ3 / max(rmsQ0, 1e-6) for risers
    double crestFactor = 0.0;
    int onsetCount = 0;
    double onsetDensity = 0.0;     // onsets per second
    double zcrRate = 0.0;          // zero-crossings per second
    double bpmConfidence = 0.0;
    double detectedBpm = 0.0;
    double keyConfidence = 0.0;
    int detectedKey = -1;
    KeyMode detectedKeyMode = KeyMode::Major;
};

static std::vector<std::string> tokenizeWordBoundaries(const juce::String& text)
{
    std::vector<std::string> tokens;
    const std::string s = text.toLowerCase().toStdString();
    std::string cur;
    for (char ch : s)
    {
        if (std::isalnum(static_cast<unsigned char>(ch)))
            cur.push_back(ch);
        else if (!cur.empty())
        {
            tokens.push_back(cur);
            cur.clear();
        }
    }
    if (!cur.empty())
        tokens.push_back(cur);
    return tokens;
}

static juce::String buildContextPath(const juce::File& file)
{
    juce::String ctx = file.getFileNameWithoutExtension();
    juce::File dir = file.getParentDirectory();
    for (int depth = 0; depth < 5 && dir.exists() && dir.getFileName().isNotEmpty(); ++depth)
    {
        ctx = dir.getFileName() + "/" + ctx;
        const auto parent = dir.getParentDirectory();
        if (parent == dir)
            break;
        dir = parent;
    }
    return ctx;
}

static PathSignals analyzePathSignals(const juce::String& pathOrName)
{
    PathSignals sig;
    // Split path segments so we can distinguish folder evidence from filename evidence
    juce::StringArray segs;
    segs.addTokens(pathOrName.replaceCharacter('\\', '/'), "/", "");
    segs.removeEmptyStrings();

    static const std::set<std::string> kLoopTokens {
        "loop", "loops", "breakbeat", "break", "breaks", "toploop", "groove", "grooves", "full", "progression"
    };
    static const std::set<std::string> kOneShotTokens {
        "oneshot", "oneshots", "1shot", "shot", "shots", "hit", "hits", "single", "singles", "stab", "stabs",
        "kicks", "snares", "claps", "hihats", "hats", "toms", "rims"
    };
    static const std::set<std::string> kPhraseTokens {
        "phrase", "phrases", "vocal", "vocals", "vox", "acapella", "spoken", "lick", "licks", "hook", "chops"
    };

    static const std::set<std::string> kDrumTokens {
        "drum", "drums", "kick", "kicks", "bd", "snare", "snares", "sd", "clap", "claps",
        "hihat", "hihats", "hat", "hats", "hh", "ch", "oh", "rim", "rims", "tom", "toms",
        "perc", "percs", "percussion", "cymbal", "cymbals", "cym", "crash", "ride",
        "shaker", "shakers", "tamb", "tambourine", "conga", "bongo", "break", "breaks",
        "breakbeat", "toploop", "top", "groove", "grooves", "beat", "beats", "kit", "fill", "fills",
        "808", "909", "707", "606"
    };
    static const std::set<std::string> kFxTokens {
        "fx", "sfx", "impact", "impacts", "riser", "risers", "downlifter", "uplifter",
        "sweep", "sweeps", "explosion", "transition", "transitions", "whoosh", "cinematic", "boom", "subdrop"
    };
    static const std::set<std::string> kTextureTokens {
        "texture", "textures", "tex", "pad", "pads", "atmos", "atmosphere", "atmospheric",
        "ambient", "ambience", "amb", "drone", "drones", "noise", "vinyl", "foley", "field",
        "rain", "wind", "soundscape", "soundscapes", "tape", "granular", "shimmer"
    };
    static const std::set<std::string> kMelodicTokens {
        "melody", "melodic", "melodies", "chord", "chords", "arp", "arps", "piano", "keys",
        "rhodes", "guitar", "guitars", "gtr", "synth", "synths", "lead", "leads", "pluck", "plucks",
        "flute", "string", "strings", "brass", "harp", "bell", "bells", "mallet", "organ",
        "riff", "music", "tonal", "bassline", "bass"
    };

    int folderCatVotes[4] = { 0, 0, 0, 0 }; // Melodic, Drums, Texture, FX
    int fileCatVotes[4]   = { 0, 0, 0, 0 };

    for (int sIdx = 0; sIdx < segs.size(); ++sIdx)
    {
        const bool isFile = (sIdx == segs.size() - 1);
        const int w = isFile ? 2 : 1;
        const auto toks = tokenizeWordBoundaries(segs[sIdx]);

        for (size_t i = 0; i < toks.size(); ++i)
        {
            const auto& t = toks[i];
            const std::string next = (i + 1 < toks.size()) ? toks[i + 1] : "";

            // Multi-word compound phrases
            if (t == "one" && (next == "shot" || next == "shots"))
            {
                sig.oneShotScore += 4 * w;
                if (!isFile) sig.hasExplicitOneShotDir = true;
                continue;
            }
            if (t == "single" && (next == "hit" || next == "hits"))
            {
                sig.oneShotScore += 4 * w;
                continue;
            }
            if (t == "hi" && (next == "hat" || next == "hats"))
            {
                sig.drumScore += 3 * w;
                (isFile ? fileCatVotes : folderCatVotes)[1] += 2;
                continue;
            }
            if (t == "drum" && (next == "loop" || next == "loops" || next == "break" || next == "breaks"))
            {
                sig.drumScore += 4 * w;
                sig.loopScore += 4 * w;
                (isFile ? fileCatVotes : folderCatVotes)[1] += 3;
                continue;
            }
            if ((t == "melody" || t == "melodic" || t == "synth" || t == "chord" || t == "piano" || t == "guitar")
                && (next == "loop" || next == "loops"))
            {
                sig.melodicScore += 4 * w;
                sig.loopScore += 4 * w;
                (isFile ? fileCatVotes : folderCatVotes)[0] += 3;
                continue;
            }
            if (t == "drum" && (next == "hit" || next == "hits"))
            {
                sig.drumScore += 4 * w;
                sig.oneShotScore += 4 * w;
                (isFile ? fileCatVotes : folderCatVotes)[1] += 3;
                continue;
            }

            if (kLoopTokens.count(t))
            {
                sig.loopScore += 3 * w;
                if (!isFile) sig.hasExplicitLoopDir = true;
            }
            if (kOneShotTokens.count(t))
            {
                sig.oneShotScore += 3 * w;
                if (!isFile) sig.hasExplicitOneShotDir = true;
            }
            if (kPhraseTokens.count(t))
            {
                sig.phraseScore += 3 * w;
            }

            if (kFxTokens.count(t))
            {
                sig.fxScore += 3 * w;
                (isFile ? fileCatVotes : folderCatVotes)[3] += 2;
            }
            if (kDrumTokens.count(t))
            {
                // "808" alone can be a drum or bass one-shot; don't over-vote melodic
                sig.drumScore += (t == "808" ? 2 : 3) * w;
                (isFile ? fileCatVotes : folderCatVotes)[1] += 2;
            }
            if (kTextureTokens.count(t))
            {
                sig.textureScore += 3 * w;
                (isFile ? fileCatVotes : folderCatVotes)[2] += 2;
            }
            if (kMelodicTokens.count(t))
            {
                // Do not treat "bass" alone as a guaranteed melodic loop
                sig.melodicScore += (t == "bass" ? 2 : 3) * w;
                (isFile ? fileCatVotes : folderCatVotes)[0] += 2;
            }
        }
    }

    // Detect conflicting folder vs filename category labels
    int bestFolderCat = -1, bestFolderVal = 0;
    int bestFileCat = -1, bestFileVal = 0;
    for (int c = 0; c < 4; ++c)
    {
        if (folderCatVotes[c] > bestFolderVal) { bestFolderVal = folderCatVotes[c]; bestFolderCat = c; }
        if (fileCatVotes[c] > bestFileVal)     { bestFileVal = fileCatVotes[c];     bestFileCat = c; }
    }
    if (bestFolderCat >= 0 && bestFileCat >= 0 && bestFolderCat != bestFileCat)
        sig.hasConflict = true;

    if (sig.hasExplicitOneShotDir && sig.hasExplicitLoopDir)
        sig.hasConflict = true;

    sig.evidence = "Path[L=" + juce::String(sig.loopScore)
                 + ",OS=" + juce::String(sig.oneShotScore)
                 + ",Ph=" + juce::String(sig.phraseScore)
                 + "|M=" + juce::String(sig.melodicScore)
                 + ",D=" + juce::String(sig.drumScore)
                 + ",T=" + juce::String(sig.textureScore)
                 + ",FX=" + juce::String(sig.fxScore)
                 + (sig.hasConflict ? ",CONFLICT" : "") + "]";
    return sig;
}

static AudioFeatures extractAudioFeatures(const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    AudioFeatures f;
    const int n = buffer.getNumSamples();
    if (n <= 0 || buffer.getNumChannels() <= 0 || sampleRate <= 0.0)
        return f;

    f.durationSec = static_cast<double>(n) / sampleRate;
    const float* ch0 = buffer.getReadPointer(0);

    // 1. Non-silent effective duration, peak, RMS, ZCR
    const float silenceThresh = 0.0056f; // ~ -45 dBFS
    int firstActive = n, lastActive = 0;
    double sumSq = 0.0;
    float peak = 0.0f;
    int zcr = 0;

    for (int i = 0; i < n; ++i)
    {
        const float v = ch0[i];
        const float av = std::abs(v);
        if (av > peak) peak = av;
        if (av > silenceThresh)
        {
            if (i < firstActive) firstActive = i;
            if (i > lastActive) lastActive = i;
        }
        sumSq += static_cast<double>(v) * static_cast<double>(v);
        if (i > 0 && ((ch0[i - 1] >= 0.0f && v < 0.0f) || (ch0[i - 1] < 0.0f && v >= 0.0f)))
            ++zcr;
    }

    f.effectiveDurationSec = (lastActive > firstActive)
        ? static_cast<double>(lastActive - firstActive) / sampleRate
        : 0.0;
    const double rms = std::sqrt(sumSq / static_cast<double>(n));
    f.crestFactor = rms > 1e-6 ? static_cast<double>(peak) / rms : 0.0;
    f.zcrRate = static_cast<double>(zcr) / std::max(0.05, f.durationSec);

    // 2. 4-quarter RMS envelope for decay/riser detection
    auto segRms = [&](int s0, int s1) -> double {
        const int len = std::max(1, s1 - s0);
        double acc = 0.0;
        for (int i = s0; i < s1; ++i)
            acc += static_cast<double>(ch0[i]) * static_cast<double>(ch0[i]);
        return std::sqrt(acc / static_cast<double>(len));
    };
    f.rmsQ0 = segRms(0, n / 4);
    f.rmsQ1 = segRms(n / 4, n / 2);
    f.rmsQ2 = segRms(n / 2, (n * 3) / 4);
    f.rmsQ3 = segRms((n * 3) / 4, n);
    f.decayRatio = f.rmsQ3 / std::max(f.rmsQ0, 1e-6);
    f.riseRatio  = f.rmsQ3 / std::max(f.rmsQ0, 1e-6);

    // 3. Onset envelope, onset count, and tempo autocorrelation periodicity
    const int hop = std::max(1, static_cast<int>(sampleRate / 100.0)); // 10 ms hop
    const int numHops = n / hop;
    if (numHops >= 16)
    {
        std::vector<float> flux(static_cast<size_t>(numHops), 0.0f);
        float prevE = 0.0f;
        float maxFlux = 0.0f;
        for (int h = 0; h < numHops; ++h)
        {
            float e = 0.0f;
            const int s = h * hop;
            const int end = std::min(n, s + hop);
            for (int i = s; i < end; ++i)
                e += std::abs(ch0[i]);
            e /= static_cast<float>(end - s);
            const float fl = std::max(0.0f, e - prevE);
            prevE = e;
            flux[static_cast<size_t>(h)] = fl;
            if (fl > maxFlux) maxFlux = fl;
        }

        const float onsetThresh = std::max(0.015f, maxFlux * 0.28f);
        int lastOnsetH = -10;
        for (int h = 1; h < numHops; ++h)
        {
            if (flux[static_cast<size_t>(h)] >= onsetThresh && (h - lastOnsetH) >= 8)
            {
                ++f.onsetCount;
                lastOnsetH = h;
            }
        }
        f.onsetDensity = static_cast<double>(f.onsetCount) / std::max(0.1, f.durationSec);

        // Autocorrelation periodicity for 70..175 BPM
        if (numHops >= 100)
        {
            const double envRate = sampleRate / static_cast<double>(hop);
            const int minLag = std::max(1, static_cast<int>(std::round(envRate * 60.0 / 175.0)));
            const int maxLag = std::min(numHops / 2, static_cast<int>(std::round(envRate * 60.0 / 70.0)));
            if (maxLag > minLag)
            {
                double bestScore = 0.0, meanScore = 0.0;
                int bestLag = minLag, count = 0;
                for (int lag = minLag; lag <= maxLag; ++lag)
                {
                    double corr = 0.0;
                    const int lim = numHops - lag;
                    for (int i = 0; i < lim; ++i)
                        corr += static_cast<double>(flux[static_cast<size_t>(i)]) * static_cast<double>(flux[static_cast<size_t>(i + lag)]);
                    corr /= static_cast<double>(lim);
                    meanScore += corr;
                    ++count;
                    if (corr > bestScore) { bestScore = corr; bestLag = lag; }
                }
                meanScore /= static_cast<double>(std::max(1, count));
                const double ratio = meanScore > 1e-12 ? (bestScore / meanScore) : 0.0;
                const double conf = std::clamp((ratio - 1.2) / 2.5, 0.0, 1.0);
                if (conf >= 0.35)
                {
                    f.detectedBpm = std::round((envRate * 60.0 / static_cast<double>(bestLag)) * 2.0) * 0.5;
                    f.bpmConfidence = conf;
                }
            }
        }
    }

    // 4. 12-pitch-class Goertzel chroma + Krumhansl-Schmuckler Major/Minor correlation
    const int kSamples = std::min(n, static_cast<int>(sampleRate * 6.0));
    if (kSamples >= 2048)
    {
        std::array<double, 12> chroma {};
        const int step = std::max(1, kSamples / 16384);
        const double effSr = sampleRate / static_cast<double>(step);

        for (int pc = 0; pc < 12; ++pc)
        {
            double energy = 0.0;
            for (int octave = 2; octave <= 5; ++octave)
            {
                const int midiNote = (octave + 1) * 12 + pc;
                const double freq = 440.0 * std::pow(2.0, (midiNote - 69) / 12.0);
                if (freq >= effSr * 0.45) continue;
                const double w = 2.0 * juce::MathConstants<double>::pi * freq / effSr;
                const double coeff = 2.0 * std::cos(w);
                double s0 = 0.0, s1 = 0.0, s2 = 0.0;
                for (int i = 0; i < kSamples; i += step)
                {
                    s0 = static_cast<double>(ch0[i]) + coeff * s1 - s2;
                    s2 = s1;
                    s1 = s0;
                }
                const double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
                energy += std::sqrt(std::max(0.0, power));
            }
            chroma[static_cast<size_t>(pc)] = energy;
        }

        double sumE = 0.0;
        for (double e : chroma) sumE += e;
        if (sumE > 1e-9)
        {
            static constexpr std::array<double, 12> kMajorProfile {
                6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
            };
            static constexpr std::array<double, 12> kMinorProfile {
                6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
            };
            const double meanC = sumE / 12.0;
            auto pearson = [&](const std::array<double, 12>& prof, int root) -> double {
                double meanP = 0.0;
                for (double v : prof) meanP += v;
                meanP /= 12.0;
                double num = 0.0, denC = 0.0, denP = 0.0;
                for (int i = 0; i < 12; ++i)
                {
                    const double dc = chroma[static_cast<size_t>((i + root) % 12)] - meanC;
                    const double dp = prof[static_cast<size_t>(i)] - meanP;
                    num += dc * dp;
                    denC += dc * dc;
                    denP += dp * dp;
                }
                const double denom = std::sqrt(denC * denP);
                return denom > 1e-12 ? (num / denom) : 0.0;
            };

            double bestCorr = -1.0;
            int bestRoot = -1;
            KeyMode bestMode = KeyMode::Major;
            for (int root = 0; root < 12; ++root)
            {
                const double rMaj = pearson(kMajorProfile, root);
                if (rMaj > bestCorr) { bestCorr = rMaj; bestRoot = root; bestMode = KeyMode::Major; }
                const double rMin = pearson(kMinorProfile, root);
                if (rMin > bestCorr) { bestCorr = rMin; bestRoot = root; bestMode = KeyMode::Minor; }
            }

            if (bestCorr >= 0.38 && bestRoot >= 0)
            {
                f.detectedKey = bestRoot;
                f.detectedKeyMode = bestMode;
                f.keyConfidence = std::clamp(bestCorr, 0.0, 1.0);
            }
        }
    }

    return f;
}

} // namespace

double AudioAnalyzer::parseBpmFromFilename(const juce::String& name)
{
    // Parse filename segment first so parent folder names (e.g. "Pack_100/...") never hijack BPM
    juce::String normalized = name.replaceCharacter('\\', '/');
    const int lastSlash = normalized.lastIndexOfChar('/');
    const juce::String filePart = (lastSlash >= 0) ? normalized.substring(lastSlash + 1) : normalized;

    auto parseSegment = [](const std::string& s) -> double {
        std::smatch m;
        // Pass 1: Explicit "128bpm" / "128_bpm" / "128.5 bpm"
        std::regex re1(R"((?:^|[^0-9])([6-9][0-9]|1[0-9]{2}|200)(?:\.[0-9]+)?\s*[_\-\s]?bpm(?:[^a-z]|$))");
        if (std::regex_search(s, m, re1) && m.size() >= 2)
        {
            const double val = std::stod(m[1].str());
            if (val >= 55.0 && val <= 205.0)
                return val;
        }
        // Pass 2: Standalone tempo integer including start/end of filename (e.g. "120_Am_Synth_Pad", "Drum_Break_128")
        std::regex re2(R"((?:^|[_\-\s\(\[])(7[0-9]|8[0-9]|9[0-9]|1[0-7][0-9])(?:$|[_\-\s\.\)\]]))");
        if (std::regex_search(s, m, re2) && m.size() >= 2)
        {
            const double val = std::stod(m[1].str());
            if (val >= 70.0 && val <= 179.0)
                return val;
        }
        return 0.0;
    };

    const double fileBpm = parseSegment(filePart.toLowerCase().toStdString());
    if (fileBpm > 0.0)
        return fileBpm;

    // Fallback: explicit "NNNbpm" in immediate parent folder only
    if (lastSlash > 0)
    {
        const juce::String parentPath = normalized.substring(0, lastSlash);
        const int prevSlash = parentPath.lastIndexOfChar('/');
        const juce::String parentDir = (prevSlash >= 0) ? parentPath.substring(prevSlash + 1) : parentPath;
        const std::string ps = parentDir.toLowerCase().toStdString();
        std::smatch m;
        std::regex reParent(R"((?:^|[^0-9])([6-9][0-9]|1[0-9]{2}|200)(?:\.[0-9]+)?\s*[_\-\s]?bpm(?:[^a-z]|$))");
        if (std::regex_search(ps, m, reParent) && m.size() >= 2)
        {
            const double val = std::stod(m[1].str());
            if (val >= 55.0 && val <= 205.0)
                return val;
        }
    }
    return 0.0;
}

bool AudioAnalyzer::parseKeyAndModeFromFilename(const juce::String& name, int& outKey, KeyMode& outMode)
{
    outKey = -1;
    outMode = KeyMode::Major;

    // Extract ONLY the filename segment first — never let parent folder names (e.g. "A_Pack/Vol_B/...")
    // override a key tag in the actual sample filename!
    juce::String normalized = name.replaceCharacter('\\', '/');
    const int lastSlash = normalized.lastIndexOfChar('/');
    const juce::String filePart = (lastSlash >= 0) ? normalized.substring(lastSlash + 1) : normalized;

    auto parseSegment = [](const std::string& s, int& keyOut, KeyMode& modeOut) -> bool {
        auto noteToPitch = [](char upperNote, const std::string& acc) -> int {
            int pitch = -1;
            switch (upperNote)
            {
                case 'C': pitch = 0; break;
                case 'D': pitch = 2; break;
                case 'E': pitch = 4; break;
                case 'F': pitch = 5; break;
                case 'G': pitch = 7; break;
                case 'A': pitch = 9; break;
                case 'B': pitch = 11; break;
                default: return -1;
            }
            if (acc == "#") pitch = (pitch + 1) % 12;
            else if (acc == "b") pitch = (pitch + 11) % 12;
            return pitch;
        };

        // Pass 1 (Highest Priority): Explicit key with accidental and/or mode qualifier
        // Case-sensitive so "m" = Minor and "M" = Major (never misread "CM" as C Minor!).
        // Matches: F#m, C#min, Bbmaj, Am, Dm, G_minor, Eb_Maj, F#_Major, C#M, F#, Bb, etc.
        {
            std::regex reExplicit(
                R"((?:^|[_\-\s\(\[])([A-G])([#b]?)[_\-\s]?(minor|min|major|maj|m|M)(?:$|[_\-\s\.\)\]]))");
            std::sregex_iterator it(s.begin(), s.end(), reExplicit);
            std::sregex_iterator end;
            // Prefer the last explicit key match in the filename (sample packs typically put BPM/Key near end)
            bool found = false;
            for (; it != end; ++it)
            {
                const auto& m = *it;
                const char note = m[1].str()[0];
                const std::string acc = m[2].str();
                const std::string qual = m[3].str();
                const int p = noteToPitch(note, acc);
                if (p >= 0)
                {
                    keyOut = p;
                    modeOut = (qual == "m" || qual == "min" || qual == "minor") ? KeyMode::Minor : KeyMode::Major;
                    found = true;
                }
            }
            if (found)
                return true;
        }

        // Pass 1b: Case-insensitive explicit multi-letter mode qualifier (e.g. "f#min", "a_minor", "bbmaj", "d_maj")
        {
            std::regex reQualIcase(
                R"((?:^|[_\-\s\(\[])([A-Ga-g])([#b]?)[_\-\s]?(minor|min|major|maj)(?:$|[_\-\s\.\)\]]))",
                std::regex_constants::icase);
            std::sregex_iterator it(s.begin(), s.end(), reQualIcase);
            std::sregex_iterator end;
            bool found = false;
            for (; it != end; ++it)
            {
                const auto& m = *it;
                const char note = static_cast<char>(std::toupper(static_cast<unsigned char>(m[1].str()[0])));
                const std::string acc = m[2].str();
                std::string qual = m[3].str();
                std::transform(qual.begin(), qual.end(), qual.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const int p = noteToPitch(note, acc);
                if (p >= 0)
                {
                    keyOut = p;
                    modeOut = (qual == "min" || qual == "minor") ? KeyMode::Minor : KeyMode::Major;
                    found = true;
                }
            }
            if (found)
                return true;
        }

        // Pass 2: Explicit sharp/flat key without Maj/Min suffix (e.g., "_F#_", "_Bb_", "_C#.")
        {
            std::regex reAcc(R"((?:^|[_\-\s\(\[])([A-G])([#b])(?:$|[_\-\s\.\)\]]))");
            std::sregex_iterator it(s.begin(), s.end(), reAcc);
            std::sregex_iterator end;
            bool found = false;
            for (; it != end; ++it)
            {
                const auto& m = *it;
                const int p = noteToPitch(m[1].str()[0], m[2].str());
                if (p >= 0)
                {
                    keyOut = p;
                    modeOut = KeyMode::Major;
                    found = true;
                }
            }
            if (found)
                return true;
        }

        // Pass 3: Bare uppercase single letter C..B (e.g., "120_C_Pluck_Arp", "Synth_Loop_G")
        // Guard against common false positives like "E_Piano", "E_Bass", "E_Guitar", "Part_A", "Vol_B", "Kit_C"
        {
            std::regex reBare(R"((?:^|[_\-\s\(\[])([A-G])(?:$|[_\-\s\.\)\]]))");
            std::sregex_iterator it(s.begin(), s.end(), reBare);
            std::sregex_iterator end;
            static const std::set<std::string> kFalseNext {
                "piano", "epiano", "bass", "guitar", "gtr", "kit", "section", "part", "take", "ver", "version", "side"
            };
            static const std::set<std::string> kFalsePrev {
                "part", "vol", "volume", "kit", "set", "pack", "section", "take", "side", "var", "variation", "bank", "group", "type"
            };

            bool found = false;
            for (; it != end; ++it)
            {
                const auto& m = *it;
                const size_t matchStart = static_cast<size_t>(m.position(1));
                const size_t matchEnd = matchStart + 1;

                // Extract previous word token
                std::string prevTok;
                if (matchStart > 0)
                {
                    size_t p = matchStart;
                    while (p > 0 && !std::isalnum(static_cast<unsigned char>(s[p - 1]))) --p;
                    size_t pe = p;
                    while (p > 0 && std::isalnum(static_cast<unsigned char>(s[p - 1]))) --p;
                    prevTok = s.substr(p, pe - p);
                    std::transform(prevTok.begin(), prevTok.end(), prevTok.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                }

                // Extract next word token
                std::string nextTok;
                if (matchEnd < s.size())
                {
                    size_t p = matchEnd;
                    while (p < s.size() && !std::isalnum(static_cast<unsigned char>(s[p]))) ++p;
                    size_t ps = p;
                    while (p < s.size() && std::isalnum(static_cast<unsigned char>(s[p]))) ++p;
                    nextTok = s.substr(ps, p - ps);
                    std::transform(nextTok.begin(), nextTok.end(), nextTok.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                }

                if (kFalsePrev.count(prevTok) || (m[1].str()[0] == 'E' && kFalseNext.count(nextTok)))
                    continue;

                const int p = noteToPitch(m[1].str()[0], "");
                if (p >= 0)
                {
                    keyOut = p;
                    modeOut = KeyMode::Major;
                    found = true;
                }
            }
            if (found)
                return true;
        }
        return false;
    };

    // Priority 1: Parse the filename itself
    if (parseSegment(filePart.toStdString(), outKey, outMode))
        return true;

    // Priority 2: Only if filename had NO key tag, check immediate parent folder for explicit key (e.g. "Key_Am/...")
    if (lastSlash > 0)
    {
        const juce::String parentPath = normalized.substring(0, lastSlash);
        const int prevSlash = parentPath.lastIndexOfChar('/');
        const juce::String parentDir = (prevSlash >= 0) ? parentPath.substring(prevSlash + 1) : parentPath;
        std::regex reParentExplicit(R"((?:^|[_\-\s])([A-G])([#b]?)[_\-\s]?(minor|min|major|maj|m)(?:$|[_\-\s]))");
        std::smatch m;
        const std::string ps = parentDir.toStdString();
        if (std::regex_search(ps, m, reParentExplicit) && m.size() >= 4)
            return parseSegment(ps, outKey, outMode);
    }

    return false;
}

int AudioAnalyzer::parseKeyFromFilename(const juce::String& name)
{
    int k = -1;
    KeyMode mode = KeyMode::Major;
    return parseKeyAndModeFromFilename(name, k, mode) ? k : -1;
}

bool AudioAnalyzer::isLikelyOneShotPath(const juce::File& file)
{
    const auto sig = analyzePathSignals(buildContextPath(file));
    return (sig.oneShotScore > sig.loopScore && sig.oneShotScore >= 3) || sig.hasExplicitOneShotDir;
}

std::optional<PoolCategory> AudioAnalyzer::classifyByPathTokens(const juce::String& pathOrName)
{
    const auto sig = analyzePathSignals(pathOrName);
    if (sig.drumScore > 0 && sig.drumScore >= sig.melodicScore && sig.drumScore >= sig.textureScore && sig.drumScore >= sig.fxScore)
        return PoolCategory::Drum;
    if (sig.textureScore > 0 && sig.textureScore >= sig.melodicScore)
        return PoolCategory::Texture;
    if (sig.melodicScore > 0)
        return PoolCategory::Melodic;
    return std::nullopt;
}

void AudioAnalyzer::analyzeBuffer(const juce::AudioBuffer<float>& buffer,
                                  double sampleRate,
                                  const juce::String& pathOrNameHint,
                                  SampleRecord& outRecord)
{
    outRecord.sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    outRecord.numChannels = buffer.getNumChannels();
    outRecord.numFrames = buffer.getNumSamples();
    outRecord.classifierVersion = kClassifierVersion;

    // Waveform preview (128 peak bins)
    outRecord.waveformPreview.fill(0.0f);
    if (buffer.getNumSamples() > 0 && buffer.getNumChannels() > 0)
    {
        const int n = buffer.getNumSamples();
        const int bins = static_cast<int>(outRecord.waveformPreview.size());
        for (int b = 0; b < bins; ++b)
        {
            const int start = (b * n) / bins;
            const int end = std::max(start + 1, ((b + 1) * n) / bins);
            float peak = 0.0f;
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const float* ptr = buffer.getReadPointer(ch);
                for (int i = start; i < std::min(n, end); ++i)
                    peak = std::max(peak, std::abs(ptr[i]));
            }
            outRecord.waveformPreview[static_cast<size_t>(b)] = std::clamp(peak, 0.0f, 1.0f);
        }
    }

    // Stage A: Metadata & Path Analysis
    const auto pathSig = analyzePathSignals(pathOrNameHint);
    const double fileBpm = parseBpmFromFilename(pathOrNameHint);

    // Stage B: Bounded Audio Feature Extraction
    const auto feat = extractAudioFeatures(buffer, outRecord.sampleRate);
    outRecord.durationSeconds = feat.durationSec;

    // BPM
    if (fileBpm > 0.0)
    {
        outRecord.detectedBpm = fileBpm;
        outRecord.bpmConfidence = 0.85;
    }
    else
    {
        outRecord.detectedBpm = feat.detectedBpm;
        outRecord.bpmConfidence = feat.bpmConfidence;
    }

    // Key & Mode: Filename tag ALWAYS takes priority over offline audio analysis.
    // Only accept audio chroma detection when confidence is strong (>= 0.50) to avoid false keys.
    int fileKey = -1;
    KeyMode fileMode = KeyMode::Major;
    if (parseKeyAndModeFromFilename(pathOrNameHint, fileKey, fileMode))
    {
        outRecord.detectedKey = fileKey;
        outRecord.detectedKeyMode = fileMode;
        outRecord.keyConfidence = 0.92;
        outRecord.isTonal = true;
    }
    else if (feat.detectedKey >= 0 && feat.keyConfidence >= 0.50)
    {
        outRecord.detectedKey = feat.detectedKey;
        outRecord.detectedKeyMode = feat.detectedKeyMode;
        outRecord.keyConfidence = feat.keyConfidence;
        outRecord.isTonal = true;
    }
    else
    {
        outRecord.detectedKey = -1;
        outRecord.detectedKeyMode = KeyMode::Major;
        outRecord.keyConfidence = 0.0;
        outRecord.isTonal = false;
    }

    // Stage C: Sample Type Classification (Loop / OneShot / Phrase / Unknown)
    // Uses multiple independent signals — NEVER duration alone and NEVER BPM metadata alone!
    float sLoop = static_cast<float>(pathSig.loopScore) * 0.25f;
    float sOneShot = static_cast<float>(pathSig.oneShotScore) * 0.28f;
    float sPhrase = static_cast<float>(pathSig.phraseScore) * 0.30f;

    const bool isSteadySustained = (feat.rmsQ0 > 0.01 && feat.decayRatio >= 0.38 && feat.decayRatio <= 2.6);
    const bool isMonotonicDecay  = (feat.rmsQ0 > 0.01 && feat.decayRatio < 0.16 && feat.rmsQ2 < feat.rmsQ0 * 0.55);
    const bool isMonotonicRiser  = (feat.rmsQ3 > 0.01 && feat.rmsQ0 < feat.rmsQ3 * 0.18 && feat.rmsQ1 < feat.rmsQ2 && feat.rmsQ2 < feat.rmsQ3);

    // Audio evidence for OneShot
    if (feat.effectiveDurationSec < 1.15)
        sOneShot += 0.65f;
    else if (feat.effectiveDurationSec < 1.75 && feat.onsetCount <= 2)
        sOneShot += 0.45f;
    if (isMonotonicDecay && feat.onsetCount <= 2)
        sOneShot += 0.72f; // catches 1.5s-4.5s reverb hits, 808s, crashes, impacts
    if (isMonotonicRiser)
        sOneShot += 0.72f; // catches long FX risers
    if (pathSig.fxScore > 0 && pathSig.loopScore == 0)
        sOneShot += 0.45f;

    // Audio evidence for Loop
    if (feat.durationSec >= 1.4 && feat.durationSec <= 35.0)
    {
        if (feat.bpmConfidence >= 0.40 && feat.onsetCount >= 3)
            sLoop += 0.65f;
        if (isSteadySustained && feat.durationSec >= 1.8 && !isMonotonicRiser)
            sLoop += 0.52f; // catches sustained pad/texture loops with few transients
        if (feat.onsetCount >= 4 && feat.onsetDensity >= 1.2 && !isMonotonicDecay)
            sLoop += 0.42f;
    }

    // Audio evidence for Phrase (e.g. vocal phrase without steady loop periodicity)
    if (pathSig.phraseScore > 0 && pathSig.loopScore == 0)
        sPhrase += 0.45f;

    // Resolve Sample Type with conflict awareness
    SampleType resolvedType = SampleType::Unknown;
    float typeConf = 0.0f;
    const float maxTypeScore = std::max({ sLoop, sOneShot, sPhrase });
    if (maxTypeScore >= 0.45f)
    {
        if (sOneShot >= sLoop && sOneShot >= sPhrase)
        {
            resolvedType = SampleType::OneShot;
            const float margin = sOneShot - std::max(sLoop, sPhrase);
            typeConf = std::clamp(0.45f + margin * 0.45f, 0.25f, 0.98f);
        }
        else if (sPhrase > sLoop && sPhrase > sOneShot)
        {
            resolvedType = SampleType::Phrase;
            const float margin = sPhrase - std::max(sLoop, sOneShot);
            typeConf = std::clamp(0.45f + margin * 0.45f, 0.25f, 0.95f);
        }
        else
        {
            resolvedType = SampleType::Loop;
            const float margin = sLoop - std::max(sOneShot, sPhrase);
            typeConf = std::clamp(0.45f + margin * 0.45f, 0.25f, 0.98f);
        }
        if (pathSig.hasConflict)
            typeConf *= 0.60f;
        if (typeConf < 0.42f)
            resolvedType = SampleType::Unknown;
    }

    outRecord.sampleType = resolvedType;
    outRecord.sampleTypeConfidence = typeConf;
    outRecord.isOneShot = (resolvedType == SampleType::OneShot);

    // Stage D: Sound Category Classification (Melodic / Drums / Texture / FX / Unknown)
    // NEVER defaults uncertain samples to Melodic!
    float cMel = static_cast<float>(pathSig.melodicScore) * 0.26f;
    float cDrm = static_cast<float>(pathSig.drumScore)    * 0.28f;
    float cTex = static_cast<float>(pathSig.textureScore) * 0.28f;
    float cFx  = static_cast<float>(pathSig.fxScore)      * 0.32f;

    // Audio evidence for Sound Category
    if (feat.crestFactor > 5.5 || (feat.zcrRate > 4200.0 && feat.keyConfidence < 0.45))
        cDrm += 0.58f;
    if (isMonotonicRiser)
        cFx += 0.65f;
    if (isMonotonicDecay && feat.durationSec >= 2.5 && feat.keyConfidence < 0.45 && pathSig.drumScore == 0)
        cFx += 0.48f;
    if (isSteadySustained && feat.crestFactor < 3.2 && feat.onsetCount <= 2)
        cTex += 0.52f;
    if (feat.keyConfidence >= 0.48 && feat.crestFactor < 5.5 && !isMonotonicRiser && pathSig.fxScore == 0 && pathSig.drumScore == 0)
        cMel += 0.55f;

    // Pitched drum rule: if strong drum evidence exists, chroma pitch must NOT turn it into Melodic
    if (pathSig.drumScore >= 3)
        cMel *= 0.35f;
    // Harmonic FX rule: if strong FX evidence exists, harmonic content must NOT turn it into Melodic
    if (pathSig.fxScore >= 3)
        cMel *= 0.30f;

    SoundCategory resolvedCat = SoundCategory::Unknown;
    float catConf = 0.0f;
    const float maxCatScore = std::max({ cMel, cDrm, cTex, cFx });
    if (maxCatScore >= 0.45f)
    {
        float secondBest = 0.0f;
        if (cFx >= cDrm && cFx >= cTex && cFx >= cMel)
        {
            resolvedCat = SoundCategory::FX;
            secondBest = std::max({ cDrm, cTex, cMel });
        }
        else if (cDrm >= cTex && cDrm >= cMel)
        {
            resolvedCat = SoundCategory::Drums;
            secondBest = std::max({ cFx, cTex, cMel });
        }
        else if (cTex >= cMel)
        {
            resolvedCat = SoundCategory::Texture;
            secondBest = std::max({ cFx, cDrm, cMel });
        }
        else
        {
            resolvedCat = SoundCategory::Melodic;
            secondBest = std::max({ cFx, cDrm, cTex });
        }

        const float margin = maxCatScore - secondBest;
        catConf = std::clamp(0.42f + margin * 0.48f, 0.25f, 0.98f);
        if (pathSig.hasConflict)
            catConf *= 0.55f;
        if (catConf < 0.42f)
            resolvedCat = SoundCategory::Unknown;
    }

    outRecord.soundCategory = resolvedCat;
    outRecord.categoryConfidence = catConf;
    outRecord.autoCategory = soundCategoryToPool(resolvedCat);
    outRecord.analysisStatus = AnalysisStatus::Ready;

    outRecord.classificationEvidence = pathSig.evidence
        + " Audio[dur=" + juce::String(feat.durationSec, 2) + "s"
        + ",eff=" + juce::String(feat.effectiveDurationSec, 2) + "s"
        + ",crest=" + juce::String(feat.crestFactor, 1)
        + ",onsets=" + juce::String(feat.onsetCount)
        + ",decay=" + juce::String(feat.decayRatio, 2)
        + ",keyC=" + juce::String(feat.keyConfidence, 2) + "]";
}

bool AudioAnalyzer::analyzeFile(const juce::File& file,
                                SampleRecord& outRecord,
                                juce::AudioBuffer<float>& outRawAudio)
{
    if (!file.existsAsFile())
    {
        outRecord.analysisStatus = AnalysisStatus::Error;
        return false;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
    if (!reader)
    {
        outRecord.analysisStatus = AnalysisStatus::Error;
        return false;
    }

    const int64_t maxFrames = static_cast<int64_t>(reader->sampleRate * 60.0);
    const int numFrames = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, maxFrames));
    const int numCh = std::clamp(static_cast<int>(reader->numChannels), 1, 2);
    if (numFrames <= 0)
    {
        outRecord.analysisStatus = AnalysisStatus::Error;
        return false;
    }

    outRawAudio.setSize(numCh, numFrames, false, true, true);
    reader->read(&outRawAudio, 0, numFrames, 0, true, numCh > 1);

    outRecord.filePath = file.getFullPathName();
    outRecord.fileName = file.getFileName();
    outRecord.displayName = file.getFileNameWithoutExtension();
    outRecord.fileSize = file.getSize();
    outRecord.lastModifiedMs = file.getLastModificationTime().toMilliseconds();
    outRecord.fingerprint = juce::String(outRecord.fileSize) + "_" + juce::String(outRecord.lastModifiedMs);
    outRecord.sampleId = juce::String::toHexString(outRecord.filePath.hashCode64());

    const auto contextPath = buildContextPath(file);
    analyzeBuffer(outRawAudio, reader->sampleRate, contextPath, outRecord);
    return true;
}

bool AudioAnalyzer::analyzeFileMetadataOnly(const juce::File& file, SampleRecord& outRecord)
{
    juce::AudioBuffer<float> tmp;
    return analyzeFile(file, outRecord, tmp);
}

} // namespace starlight

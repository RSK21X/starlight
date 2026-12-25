#pragma once

#include <array>
#include <cstdint>

namespace starlight
{

// Deterministic SplitMix64 for seed expansion & domain separation.
// Never uses wall-clock time or hardware entropy implicitly.
struct SplitMix64
{
    uint64_t state = 0;

    explicit constexpr SplitMix64(uint64_t seed) noexcept : state(seed) {}

    constexpr uint64_t next() noexcept
    {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
};

// Documented deterministic PRNG: xoshiro256** (v1 algorithm).
// Stable across compilers, platforms, and buffer sizes.
class SeedRng
{
public:
    static constexpr uint32_t kAlgorithmVersion = 1;

    explicit constexpr SeedRng(uint64_t seed = 0x57A811647ULL) noexcept
    {
        reseed(seed);
    }

    constexpr void reseed(uint64_t seed) noexcept
    {
        SplitMix64 sm(seed);
        s[0] = sm.next();
        s[1] = sm.next();
        s[2] = sm.next();
        s[3] = sm.next();
    }

    constexpr uint64_t nextU64() noexcept
    {
        const uint64_t result = rotl(s[1] * 5ULL, 7) * 9ULL;
        const uint64_t t = s[1] << 17;

        s[2] ^= s[0];
        s[3] ^= s[1];
        s[1] ^= s[2];
        s[0] ^= s[3];
        s[2] ^= t;
        s[3] = rotl(s[3], 45);
        return result;
    }

    // Uniform double in [0.0, 1.0)
    constexpr double nextDouble01() noexcept
    {
        return static_cast<double>(nextU64() >> 11) * (1.0 / 9007199254740992.0);
    }

    // Uniform float in [0.0f, 1.0f)
    constexpr float nextFloat01() noexcept
    {
        return static_cast<float>(nextDouble01());
    }

    // Uniform integer in [0, bound)
    constexpr int nextInt(int bound) noexcept
    {
        if (bound <= 1)
            return 0;
        return static_cast<int>(nextU64() % static_cast<uint64_t>(bound));
    }

    // Deterministic weighted index selection over a fixed array.
    // Returns -1 if total weight <= 0 or count <= 0.
    int weightedIndex(const double* weights, int count) noexcept
    {
        if (count <= 0 || weights == nullptr)
            return -1;
        double sum = 0.0;
        for (int i = 0; i < count; ++i)
            if (weights[i] > 0.0)
                sum += weights[i];
        if (sum <= 0.0)
            return -1;

        double target = nextDouble01() * sum;
        double accum = 0.0;
        int lastPositive = -1;
        for (int i = 0; i < count; ++i)
        {
            if (weights[i] > 0.0)
            {
                lastPositive = i;
                accum += weights[i];
                if (target < accum)
                    return i;
            }
        }
        return lastPositive;
    }

    // Independent stream derivation so unrelated parameter edits never alter locked streams.
    static constexpr uint64_t deriveStream(uint64_t globalSeed, uint32_t domainTag, uint64_t index) noexcept
    {
        SplitMix64 sm(globalSeed ^ (static_cast<uint64_t>(domainTag) << 32) ^ 0xA5A5A5A55A5A5A5AULL);
        uint64_t mixed = sm.next() ^ (index * 0x9e3779b97f4a7c15ULL);
        SplitMix64 sm2(mixed);
        return sm2.next();
    }

    // Domain tags for isolated deterministic streams
    static constexpr uint32_t kDomainRelayLane  = 0x01;
    static constexpr uint32_t kDomainSlicePick  = 0x02;
    static constexpr uint32_t kDomainTriggerPrb = 0x03;
    static constexpr uint32_t kDomainLfoSH      = 0x04;
    static constexpr uint32_t kDomainPerLane    = 0x05;

private:
    static constexpr uint64_t rotl(uint64_t x, int k) noexcept
    {
        return (x << k) | (x >> (64 - k));
    }

    std::array<uint64_t, 4> s { 0, 0, 0, 0 };
};

} // namespace starlight

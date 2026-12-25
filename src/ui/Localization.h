#pragma once

#include <juce_core/juce_core.h>
#include <atomic>

namespace starlight::i18n
{

enum class Language : int
{
    En = 0,
    Zh = 1
};

inline std::atomic<int>& currentLangStorage() noexcept
{
    static std::atomic<int> lang { static_cast<int>(Language::En) };
    return lang;
}

inline Language getLanguage() noexcept
{
    return static_cast<Language>(currentLangStorage().load(std::memory_order_relaxed));
}

inline void setLanguage(Language l) noexcept
{
    currentLangStorage().store(static_cast<int>(l), std::memory_order_relaxed);
}

inline bool isChinese() noexcept
{
    return getLanguage() == Language::Zh;
}

// Concise bilingual string lookup (UTF-8 safe for Space Grotesk + macOS system CJK fallback)
inline juce::String tr(const char* en, const char* zhUtf8)
{
    return isChinese() ? juce::String::fromUTF8(zhUtf8) : juce::String::fromUTF8(en);
}

} // namespace starlight::i18n

#pragma once

#include "ui/Localization.h"
#include "ui/Theme.h"
#include <juce_core/juce_core.h>

namespace starlight::prefs
{

inline juce::File getPrefsFile()
{
    auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                   .getChildFile("starlight");
    if (!dir.exists())
        dir.createDirectory();
    return dir.getChildFile("ui_preferences.xml");
}

inline void saveCurrentPreferences()
{
    juce::XmlElement root("starlightUiPreferences");
    root.setAttribute("language", i18n::isChinese() ? "zh" : "en");
    root.setAttribute("theme", theme::isLight() ? "light" : "dark");
    root.writeTo(getPrefsFile());
}

inline void loadAndApplyIfNeeded()
{
    static bool loaded = false;
    if (loaded)
        return;
    loaded = true;

    const auto f = getPrefsFile();
    if (!f.existsAsFile())
        return;

    if (auto xml = juce::XmlDocument::parse(f))
    {
        if (xml->hasTagName("starlightUiPreferences"))
        {
            const auto lang = xml->getStringAttribute("language", "en");
            const auto thm  = xml->getStringAttribute("theme", "dark");
            i18n::setLanguage(lang.equalsIgnoreCase("zh") ? i18n::Language::Zh : i18n::Language::En);
            theme::setMode(thm.equalsIgnoreCase("light") ? theme::Mode::Light : theme::Mode::Dark);
        }
    }
}

} // namespace starlight::prefs

#pragma once

#include "Localization.h"

namespace setup
{
enum class CopyResult { success, permission, busy, payload, disk, rollback };
using ui::Language;

using Progress = std::function<void (float, const juce::String&)>;

juce::File standardVstFolder();
bool verifyPayload();
CopyResult installBundles (const juce::File& destination);
inline juce::String translated (Language language, const char* english, const char* french, const char* russian)
{
    switch (language)
    {
        case Language::french: return juce::String::fromUTF8 (french);
        case Language::russian: return juce::String::fromUTF8 (russian);
        default: return juce::String::fromUTF8 (english);
    }
}
juce::Result install (Language, const Progress&);
}

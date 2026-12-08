#pragma once

#include <juce_core/juce_core.h>

namespace ui
{
enum class Language { english, french, russian };

Language savedLanguage();
bool saveLanguage (Language);
juce::String text (Language, juce::StringRef id);
}

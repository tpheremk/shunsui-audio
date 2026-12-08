#pragma once

#include <juce_core/juce_core.h>

namespace shunsui
{
inline juce::File appDirectory()
{
#if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Application Support/Shunsui Audio");
#else
    return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Shunsui Audio");
#endif
}
}

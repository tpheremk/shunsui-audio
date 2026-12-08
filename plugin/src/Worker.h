#pragma once

#include <juce_core/juce_core.h>
#if JUCE_MAC
 #include <sys/types.h>
#endif

struct ExportStatus
{
    juce::String phase, messageId, detail, platform, title, artist, key;
    juce::File wav;
    int progress = -1, bpm = 0;
};

class Worker
{
public:
    ~Worker();
    void start (const juce::String& mode, const juce::String& input);
    void poll();
    void cancel();

    bool busy() const;
    const ExportStatus& status() const { return current; }
    static juce::File exportDirectory();

private:
    void releaseProcess();
    juce::String startProcess (const juce::StringArray& arguments);
    bool processFinished (int& exitCode) const;

    ExportStatus current;
    juce::File workDirectory;
    juce::int64 progressBytes = 0;
#if JUCE_MAC
    pid_t process = -1;
#else
    void* process = nullptr;
    void* job = nullptr;
#endif
};

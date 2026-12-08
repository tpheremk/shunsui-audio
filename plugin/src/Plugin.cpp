#include <juce_audio_processors/juce_audio_processors.h>
#include "Localization.h"
#include "StickerArtwork.h"
#include "Worker.h"

using namespace juce;

namespace
{
class ShunsuiAudioProcessor final : public AudioProcessor
{
public:
    ShunsuiAudioProcessor() : AudioProcessor (createBuses()) {}

    const String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        const auto output = layout.getMainOutputChannelSet();
        if (JucePlugin_IsSynth)
            return output == AudioChannelSet::stereo();
        return layout.getMainInputChannelSet() == output
            && (output == AudioChannelSet::mono() || output == AudioChannelSet::stereo());
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (AudioBuffer<float>& buffer, MidiBuffer&) override
    {
        if (JucePlugin_IsSynth)
            buffer.clear();
    }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    Worker worker;
    Worker analysis;
    File analysisTarget;
    String lastInput;

private:
    static BusesProperties createBuses()
    {
        auto buses = BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true);
        if (! JucePlugin_IsSynth)
            buses = buses.withInput ("Input", AudioChannelSet::stereo(), true);
        return buses;
    }
};

class StickerButton final : public TextButton, private Timer
{
public:
    using TextButton::TextButton;
    ~StickerButton() override { shutdown(); }

    void shutdown()
    {
        stopping = true;
        stopTimer();
        onClick = nullptr;
    }

private:
    void buttonStateChanged() override
    {
        TextButton::buttonStateChanged();
        if (! stopping) startTimerHz (60);
    }

    void clicked() override
    {
        if (! stopping)
        {
            clickTime = Time::getMillisecondCounterHiRes();
            startTimerHz (60);
        }
    }

    void timerCallback() override
    {
        const auto target = isEnabled() && isOver() ? 1.0f : 0.0f;
        hover += (target - hover) * 0.26f;
        const auto progress = jlimit (0.0f, 1.0f, static_cast<float> ((Time::getMillisecondCounterHiRes() - clickTime) / 280.0));
        spring = std::sin (progress * MathConstants<float>::twoPi) * (1.0f - progress);
        if (progress >= 1.0f && std::abs (target - hover) < 0.004f)
        {
            hover = target;
            stopTimer();
        }
        repaint();
    }

    void paintButton (Graphics& g, bool highlighted, bool down) override
    {
        Graphics::ScopedSaveState save (g);
        const auto centre = getLocalBounds().toFloat().getCentre();
        const auto scale = 1.0f + 0.018f * hover + 0.074f * spring - (down ? 0.045f : 0.0f);
        g.addTransform (AffineTransform::scale (scale, scale, centre.x, centre.y)
            .rotated (-0.018f * hover + 0.05f * spring, centre.x, centre.y).translated (0.0f, -0.8f * hover));
        TextButton::paintButton (g, highlighted, down);
    }

    float hover = 0.0f, spring = 0.0f;
    double clickTime = -500.0;
    bool stopping = false;
};

class LanguageMenu final : public Component
{
public:
    explicit LanguageMenu (stickers::Artwork& art) : artwork (art)
    {
        english.setComponentID ("language-en");
        french.setComponentID ("language-fr");
        russian.setComponentID ("language-ru");
        int index = 0;
        for (auto* choice : choices())
        {
            addAndMakeVisible (*choice);
            choice->setToggleable (true);
            choice->onClick = [this, value = static_cast<ui::Language> (index++)]
            {
                setVisible (false);
                if (onSelect) onSelect (value);
            };
        }
        setVisible (false);
    }

    std::function<void (ui::Language)> onSelect;

    void show (ui::Language current)
    {
        language = current;
        setTitle (ui::text (language, "language"));
        int index = 0;
        for (auto* choice : choices())
            choice->setToggleState (index++ == static_cast<int> (current), dontSendNotification);
        setVisible (true);
        toFront (false);
        if (isShowing()) choices()[static_cast<std::size_t> (current)]->grabKeyboardFocus();
    }

    void setNightMode (float next)
    {
        night = next;
        const auto colours = stickers::palette (night);
        for (auto* choice : choices())
        {
            choice->setColour (TextButton::buttonColourId, colours.paper);
            choice->setColour (TextButton::buttonOnColourId, colours.accent);
        }
        if (isVisible()) repaint();
    }

    void shutdown()
    {
        onSelect = nullptr;
        for (auto* choice : choices()) choice->shutdown();
        setVisible (false);
    }

    void resized() override
    {
        auto row = panel.reduced (13, 0).withTrimmedTop (26);
        for (auto* choice : choices()) choice->setBounds (row.removeFromTop (33));
    }

    void paint (Graphics& g) override
    {
        const auto colours = stickers::palette (night);
        g.fillAll (colours.shade.withAlpha (0.25f));
        stickers::sticker (g, panel.toFloat(), colours.tint, colours, 4.0f);
        g.setColour (colours.ink);
        g.setFont (artwork.font (20.0f, true, language == ui::Language::russian));
        g.drawText (ui::text (language, "language"), panel.withTrimmedTop (4).withHeight (22), Justification::centred);
    }

    void mouseDown (const MouseEvent& event) override
    {
        if (! panel.contains (event.getPosition())) setVisible (false);
    }

    bool keyPressed (const KeyPress& key) override
    {
        if (key == KeyPress::escapeKey)
        {
            setVisible (false);
            return true;
        }
        return false;
    }

private:
    std::array<StickerButton*, 3> choices() { return { &english, &french, &russian }; }

    stickers::Artwork& artwork;
    const Rectangle<int> panel { 279, 57, 178, 135 };
    StickerButton english { "English" }, french { String::fromUTF8 ("Français") }, russian { String::fromUTF8 ("Русский") };
    ui::Language language = ui::Language::english;
    float night = 0.0f;
};

class WavCard final : public Component, private Timer
{
public:
    explicit WavCard (stickers::Artwork& art) : artwork (art)
    {
        setLanguage (ui::Language::english);
    }

    ~WavCard() override { stopTimer(); }
    void stopAnimation() { stopTimer(); }

    void setNightMode (float next) { night = next; repaint(); }
    void setIdlePhase (float next) { idlePhase = next; repaint(); }
    void setWorking (bool next) { if (working != next) { working = next; repaint(); } }

    void setLanguage (ui::Language next)
    {
        language = next;
        setTitle (ui::text (language, "waveTitle"));
        setDescription (ui::text (language, "waveHelp"));
        repaint();
    }

    void setFile (const File& next)
    {
        if (file == next)
            return;
        file = next;
        setMouseCursor (file == File {} ? MouseCursor::NormalCursor : MouseCursor::DraggingHandCursor);
        if (file != File {})
        {
            revealTime = Time::getMillisecondCounterHiRes();
            startTimerHz (60);
        }
        else
        {
            bounce = 0.0f;
            stopTimer();
        }
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto bounds = getLocalBounds();
        const auto& colours = stickers::palette (night);
        const auto hasFile = file != File {};
        const auto shape = stickers::cutout (bounds.toFloat().reduced (5.0f), 0.13f);
        g.setColour ((hasFile ? colours.tint : colours.paper).withAlpha (0.49f + 0.06f * night));
        g.fillPath (shape);
        g.setColour (colours.line.withAlpha (hasFile ? 0.86f : 0.56f));
        static constexpr float dashes[] { 3.3f, 4.5f };
        Path stitch;
        PathStrokeType (1.45f, PathStrokeType::curved, PathStrokeType::rounded).createDashedStroke (stitch, shape, dashes, 2);
        g.fillPath (stitch);

        const auto middle = static_cast<float> (getWidth()) * 0.5f;
        const auto waveColour = (hasFile || working ? colours.pink : colours.line).withAlpha (0.77f);
        const auto wavePhase = idlePhase * (working ? 12.0f : 3.0f);
        stickers::waveform (g, { middle - 133.0f, 43.0f, 57.0f, 22.0f }, waveColour, false, wavePhase);
        stickers::waveform (g, { middle + 76.0f, 43.0f, 57.0f, 22.0f }, waveColour, true, wavePhase + 1.7f);
        {
            Graphics::ScopedSaveState save (g);
            const auto scale = 1.0f + 0.19f * bounce;
            g.addTransform (AffineTransform::scale (scale, scale, middle, 52.0f)
                .rotated (0.030f * std::sin (idlePhase * 2.0f) - 0.16f * bounce, middle, 52.0f)
                .translated (0.0f, 1.8f * std::sin (idlePhase * 3.0f) - 8.0f * bounce));
            artwork.drawCassette (g, { middle - 82.0f, 7.0f, 164.0f, 87.0f }, night, hasFile ? 1.0f : 0.89f);
        }

        g.setColour (colours.ink);
        g.setFont (artwork.font (hasFile ? 23.0f : 19.0f, true, language == ui::Language::russian));
        g.drawFittedText (hasFile ? file.getFileName() : ui::text (language, "wavePlaceholder"),
                          bounds.withTrimmedTop (hasFile ? 94 : 98).withHeight (24).reduced (16, 0), Justification::centred, 1, 0.84f);
        if (! hasFile) return;

        g.setColour (colours.muted);
        g.setFont (artwork.font (16.0f, true, language == ui::Language::russian));
        g.drawText (ui::text (language, "dragWave"), bounds.withTrimmedTop (118).withHeight (18), Justification::centred);
    }

    void mouseDown (const MouseEvent&) override { dragging = false; }

    void mouseDrag (const MouseEvent& event) override
    {
        if (dragging || ! event.mods.isLeftButtonDown() || event.getDistanceFromDragStart() < 5 || ! file.existsAsFile())
            return;

        dragging = true;
        DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
    }

    void mouseDoubleClick (const MouseEvent&) override
    {
        if (file.existsAsFile())
            file.revealToUser();
    }

private:
    void timerCallback() override
    {
        const auto elapsed = static_cast<float> ((Time::getMillisecondCounterHiRes() - revealTime) / 460.0);
        bounce = elapsed < 1.0f ? std::sin (elapsed * 10.2f) * std::exp (-4.2f * elapsed) : 0.0f;
        if (elapsed >= 1.0f) stopTimer();
        repaint();
    }

    stickers::Artwork& artwork;
    File file;
    ui::Language language = ui::Language::english;
    bool dragging = false, working = false;
    float night = 0.0f, idlePhase = 0.0f, bounce = 0.0f;
    double revealTime = 0.0;
};

class ShunsuiAudioEditor final : public AudioProcessorEditor, private MultiTimer
{
public:
    explicit ShunsuiAudioEditor (ShunsuiAudioProcessor& owner)
        : AudioProcessorEditor (owner), processor (owner)
    {
        setLookAndFeel (&look);
        setSize (480, 480);
        addAndMakeVisible (url);
        url.setInputRestrictions (2048);
        url.setJustification (Justification::centredLeft);
        url.setBorder ({ 0, 7, 0, 7 });
        url.setIndents (7, 0);
        url.setText (processor.lastInput, dontSendNotification);
        url.onReturnKey = [this] { startUrl(); };
        url.onTextChange = [this] { processor.lastInput = url.getText(); refresh(); };

        for (auto* component : std::initializer_list<Component*> { &settings, &dayTheme, &nightTheme, &paste, &start, &platform, &title, &artist,
                                                                      &card, &status, &analyze, &folder })
            addAndMakeVisible (*component);

        addChildComponent (languageMenu);
        settings.setComponentID ("settings");
        analyze.setComponentID ("analyze");
        dayTheme.setComponentID ("sun");
        nightTheme.setComponentID ("moon");
        settings.onClick = [this] { languageMenu.show (language); };
        languageMenu.onSelect = [this] (ui::Language choice)
        {
            languageSaveFailed = ! ui::saveLanguage (choice);
            applyLanguage (choice);
            refresh();
        };
        dayTheme.setToggleable (true);
        nightTheme.setToggleable (true);
        dayTheme.onClick = [this] { changeTheme (false); };
        nightTheme.onClick = [this] { changeTheme (true); };

        status.setJustificationType (Justification::centred);
        status.setMinimumHorizontalScale (0.93f);
        status.setBorderSize ({ 0, 0, 0, 0 });
        for (auto* label : { &platform, &title, &artist })
            label->setBorderSize ({ 0, 0, 0, 0 });
        paste.onClick = [this] { url.setText (SystemClipboard::getTextFromClipboard().trim(), true); };
        start.onClick = [this]
        {
            if (processor.worker.busy()) processor.worker.cancel();
            else startUrl();
            refresh();
        };
        analyze.onClick = [this]
        {
            if (processor.analysis.busy()) processor.analysis.cancel();
            else startAnalysis();
            refresh();
        };
        folder.onClick = [this]
        {
            const auto wav = processor.worker.status().wav;
            if (wav.existsAsFile()) wav.revealToUser();
            else if (Worker::exportDirectory().createDirectory().wasOk()) Worker::exportDirectory().startAsProcess();
        };
        nightSelected = stickers::savedNightMode();
        applyLanguage (ui::savedLanguage());
        applyTheme (nightSelected ? 1.0f : 0.0f);
        timerCallback (workerTimer);
        visibilityChanged();
    }

    ~ShunsuiAudioEditor() override
    {
        closing = true;
        stopTimer (workerTimer);
        stopTimer (idleTimer);
        stopTimer (themeTimer);
        for (auto* button : { &settings, &dayTheme, &nightTheme, &paste, &start, &analyze, &folder })
            button->shutdown();
        card.stopAnimation();
        url.onReturnKey = nullptr;
        url.onTextChange = nullptr;
        languageMenu.shutdown();
        setLookAndFeel (nullptr);
    }

    void visibilityChanged() override
    {
        if (isVisible() && ! closing)
            startTimer (idleTimer, 110);
        else
            stopTimer (idleTimer);
    }

    void paint (Graphics& g) override
    {
        const auto& colours = stickers::palette (look.night);
        artwork.drawBackground (g, getLocalBounds().toFloat(), look.night, idlePhase);

        const Rectangle<float> wordmark { 23.0f, 16.0f, 137.0f, 34.0f };
        const Rectangle<float> wordmarkTail { 153.0f, 23.0f, 58.0f, 25.0f };
        {
            Graphics::ScopedSaveState save (g);
            g.addTransform (AffineTransform::rotation (-0.045f, 26.0f, 37.0f));
            stickers::sticker (g, wordmark, colours.paper, colours, 4.7f);
            g.setColour (colours.ink);
            g.setFont (artwork.font (42.0f, true));
            g.drawText ("shunsui", wordmark.translated (0.0f, -1.0f), Justification::centred);
        }
        stickers::sticker (g, wordmarkTail, colours.tint, colours, 3.0f);
        g.setColour (colours.ink);
        g.setFont (artwork.font (21.5f, true));
        g.drawText ("audio", wordmarkTail, Justification::centred);

        const auto linkShape = url.getBounds().toFloat().reduced (2.5f);
        stickers::sticker (g, linkShape, colours.paper, colours, 3.0f);

        const auto left = title.getX() - 90;
        const auto drawCaption = [&] (const Label& field, const String& caption, Colour fill)
        {
            const Rectangle<float> label { static_cast<float> (left), static_cast<float> (field.getY() + 2), 79.0f, 18.0f };
            stickers::sticker (g, label, fill, colours, 1.25f);
            g.setColour (colours.ink);
            g.setFont (artwork.font (16.5f, true, look.cyrillic));
            g.drawText (caption, label, Justification::centred);
        };
        drawCaption (platform, translated ("platform"), colours.tint);
        drawCaption (title, translated ("title"), colours.tint);
        drawCaption (artist, translated ("artist"), colours.tint);
    }

    void resized() override
    {
        settings.setBounds (309, 16, 49, 37);
        dayTheme.setBounds (359, 16, 49, 37);
        nightTheme.setBounds (409, 16, 49, 37);
        url.setBounds (24, 80, 339, 40);
        paste.setBounds (371, 80, 85, 40);
        start.setBounds (158, 130, 164, 40);
        platform.setBounds (116, 179, 336, 22);
        title.setBounds (116, 203, 336, 22);
        artist.setBounds (116, 227, 336, 22);
        card.setBounds (20, 253, 440, 149);
        status.setBounds (26, 402, 428, 31);
        analyze.setBounds (24, 434, 176, 32);
        folder.setBounds (282, 434, 174, 32);
        languageMenu.setBounds (getLocalBounds());
    }

private:
    enum { workerTimer = 1, idleTimer, themeTimer };

    String translated (StringRef id) const { return ui::text (language, id); }

    void applyLanguage (ui::Language choice)
    {
        language = choice;
        look.cyrillic = choice == ui::Language::russian;
        url.setName (translated ("mediaUrl"));
        url.setFont (artwork.font (22.0f, true, look.cyrillic));
        url.applyFontToAllText (url.getFont());
        url.setTextToShowWhenEmpty (translated ("pasteUrl"), stickers::palette (look.night).muted);
        for (auto* label : { &platform, &title, &artist }) label->setFont (artwork.font (21.5f, true, look.cyrillic));
        status.setFont (artwork.font (16.0f, true, look.cyrillic));
        settings.setButtonText (translated ("settings"));
        settings.setTooltip (translated ("settings"));
        dayTheme.setButtonText (translated ("light"));
        dayTheme.setTooltip (translated ("light"));
        nightTheme.setButtonText (translated ("dark"));
        nightTheme.setTooltip (translated ("dark"));
        paste.setButtonText (translated ("paste"));
        folder.setButtonText (translated ("showWave"));
        card.setLanguage (language);
        repaint();
    }

    void changeTheme (bool night)
    {
        if (night == nightSelected)
            return;
        nightSelected = night;
        themeFrom = look.night;
        themeStart = Time::getMillisecondCounterHiRes();
        startTimer (themeTimer, 16);
        stickers::saveNightMode (night);
    }

    void applyTheme (float night)
    {
        look.night = night;
        const auto& colours = stickers::palette (night);
        url.setColour (TextEditor::backgroundColourId, Colours::transparentBlack);
        url.setColour (TextEditor::textColourId, colours.ink);
        url.setColour (TextEditor::highlightColourId, colours.accent);
        url.setColour (TextEditor::highlightedTextColourId, colours.ink);
        url.setColour (CaretComponent::caretColourId, colours.ink);
        url.applyColourToAllText (colours.ink);
        url.setTextToShowWhenEmpty (translated ("pasteUrl"), colours.muted);

        for (auto* label : { &platform, &title, &artist })
            label->setColour (Label::textColourId, colours.ink);
        status.setColour (Label::textColourId, colours.muted);

        paste.setColour (TextButton::buttonColourId, colours.tint);
        settings.setColour (TextButton::buttonColourId, colours.tint);
        analyze.setColour (TextButton::buttonColourId, colours.paper);
        folder.setColour (TextButton::buttonColourId, colours.paper);
        start.setColour (TextButton::buttonColourId, colours.accent);
        for (auto* mode : { &dayTheme, &nightTheme })
        {
            mode->setColour (TextButton::buttonColourId, colours.paper);
            mode->setColour (TextButton::buttonOnColourId, colours.accent);
        }
        dayTheme.setToggleState (! nightSelected, dontSendNotification);
        nightTheme.setToggleState (nightSelected, dontSendNotification);
        card.setNightMode (night);
        languageMenu.setNightMode (night);
        repaint();
    }

    void startUrl()
    {
        processor.lastInput = url.getText();
        if (processor.worker.busy() || processor.lastInput.trim().isEmpty()) return;
        processor.analysis.cancel();
        processor.analysisTarget = File {};
        processor.worker.start ("url", processor.lastInput);
        refresh();
    }

    void startAnalysis()
    {
        const auto& wav = processor.worker.status().wav;
        if (processor.worker.busy() || wav == File {}) return;
        processor.analysisTarget = wav;
        processor.analysis.start ("analyze", wav.getFullPathName());
    }

    void timerCallback (int timer) override
    {
        if (closing) return;

        if (timer == idleTimer)
        {
            if (! isVisible()) return;
            exposure = (exposure + 1) % 120;
            idlePhase = MathConstants<float>::twoPi * static_cast<float> (exposure) / 120.0f;
            card.setIdlePhase (idlePhase);
            repaint();
            return;
        }
        if (timer == themeTimer)
        {
            const auto elapsed = jlimit (0.0f, 1.0f, static_cast<float> ((Time::getMillisecondCounterHiRes() - themeStart) / 460.0));
            const auto smooth = elapsed * elapsed * (3.0f - 2.0f * elapsed);
            applyTheme (jmap (smooth, themeFrom, nightSelected ? 1.0f : 0.0f));
            if (elapsed >= 1.0f) stopTimer (themeTimer);
            return;
        }
        processor.worker.poll();
        processor.analysis.poll();
        refresh();
    }

    void refresh()
    {
        const auto busy = processor.worker.busy();
        const auto analyzing = processor.analysis.busy();
        const auto& result = processor.worker.status();
        if ((busy || analyzing) && ! isTimerRunning (workerTimer)) startTimer (workerTimer, 83);
        if (! busy && ! analyzing && isTimerRunning (workerTimer)) stopTimer (workerTimer);

        const auto render = [] (const String& value) { return value.isEmpty() ? String::fromUTF8 ("—") : value; };
        platform.setText (render (result.platform == "localFile" ? translated ("localFile") : result.platform), dontSendNotification);
        title.setText (render (result.title), dontSendNotification);
        artist.setText (render (result.artist), dontSendNotification);
        card.setWorking (busy || analyzing);
        card.setFile (result.wav);
        status.setText (statusMessage (result), dontSendNotification);
        start.setButtonText (translated (busy ? "cancel" : "download"));
        analyze.setButtonText (translated (analyzing ? "cancel" : "analyze"));
        analyze.setTooltip (translated (analyzing ? "cancel" : "analyzeHelp"));
        start.setEnabled (busy || url.getText().trim().isNotEmpty());
        url.setEnabled (! busy);
        paste.setEnabled (! busy);
        analyze.setEnabled (! busy && result.wav != File {});
    }

    String statusMessage (const ExportStatus& result) const
    {
        if (languageSaveFailed && ! processor.worker.busy() && ! processor.analysis.busy())
            return translated ("preferenceError");

        if (result.wav == File {} || processor.analysisTarget != result.wav)
        {
            auto message = translated (result.messageId);
            if (result.phase == "downloading" && result.progress >= 0) message += " " + String (result.progress) + "%";
            if (result.messageId == "engineStopped" && result.detail.isNotEmpty()) message += " (" + result.detail + ")";
            return message;
        }

        const auto& info = processor.analysis.status();
        if (info.phase != "analyzed") return translated (info.messageId);
        if (info.key.isEmpty() && info.bpm <= 0) return translated ("noEstimate");
        const auto dash = String::fromUTF8 ("—");
        return translated ("keyLabel") + ": " + (info.key.isEmpty() ? dash : info.key)
            + String::fromUTF8 ("    ·    BPM: ") + (info.bpm > 0 ? String (info.bpm) : dash);
    }

    ShunsuiAudioProcessor& processor;
    stickers::Artwork artwork;
    stickers::Look look { artwork };
    TextEditor url;
    StickerButton settings, dayTheme, nightTheme, paste, start, analyze, folder;
    Label platform, title, artist, status;
    WavCard card { artwork };
    LanguageMenu languageMenu { artwork };
    ui::Language language = ui::Language::english;
    bool languageSaveFailed = false;
    bool nightSelected = false, closing = false;
    int exposure = 0;
    float idlePhase = 0.0f, themeFrom = 0.0f;
    double themeStart = 0.0;
};

AudioProcessorEditor* ShunsuiAudioProcessor::createEditor()
{
    return new ShunsuiAudioEditor (*this);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ShunsuiAudioProcessor();
}

#include "Installation.h"
#include "StickerArtwork.h"
#include <optional>
#if JUCE_MAC
 #include <cstdio>
#endif

using namespace juce;
using setup::Language;

namespace
{
struct SetupState
{
    float progress = 0.0f;
    String message;
    bool complete = false, succeeded = false;
};

class InstallationThread final : public Thread
{
public:
    InstallationThread() : Thread ("Shunsui Setup") {}
    ~InstallationThread() override { waitForThreadToExit (-1); }

    SetupState snapshot() const
    {
        const ScopedLock hold (lock);
        return state;
    }

    bool begin (Language selectedLanguage)
    {
        if (isThreadRunning()) return false;
        const ScopedLock hold (lock);
        language = selectedLanguage;
        state = {};
        return startThread();
    }

private:
    void run() override
    {
        const auto result = setup::install (language, [this] (float progress, const String& message)
        {
            const ScopedLock hold (lock);
            state.progress = progress;
            state.message = message;
        });
        const ScopedLock hold (lock);
        state.complete = true;
        state.succeeded = result.wasOk();
        if (state.succeeded) state.progress = 1.0f;
        state.message = result.getErrorMessage();
    }

    Language language = Language::english;
    mutable CriticalSection lock;
    SetupState state;
};

class SetupPanel final : public Component, private Timer
{
public:
    explicit SetupPanel (std::function<void()> dismiss)
        : closeWindow (std::move (dismiss))
    {
        setSize (480, 480);
        setLookAndFeel (&look);
        look.night = stickers::savedNightMode() ? 1.0f : 0.0f;
        const auto colours = stickers::palette (look.night);

        for (auto* button : { &action, &close }) addAndMakeVisible (*button);
        const auto addLanguage = [&] (TextButton& button, Language choice, const char* label, const char* id)
        {
            button.setComponentID (id);
            button.setButtonText (String::fromUTF8 (label));
            button.setColour (TextButton::buttonColourId, colours.accent);
            button.onClick = [this, choice]
            {
                language = choice;
                look.cyrillic = choice == Language::russian;
                refreshButtons();
                if (action.isShowing()) action.grabKeyboardFocus();
                repaint();
            };
            addAndMakeVisible (button);
        };
        addLanguage (english, Language::english, "English", "language-en");
        addLanguage (french, Language::french, "Français", "language-fr");
        addLanguage (russian, Language::russian, "Русский", "language-ru");

        action.setComponentID ("setup-action");
        close.setComponentID ("setup-close");
        action.setColour (TextButton::buttonColourId, colours.accent);
        close.setColour (TextButton::buttonColourId, colours.paper);
        close.setButtonText (String::fromUTF8 ("×"));
        close.onClick = [this] { closeWindow(); };
        action.onClick = [this]
        {
            if (! language || busy()) return;
            if (state.succeeded)
            {
                closeWindow();
                return;
            }
            started = true;
            if (worker.begin (*language))
            {
                state = {};
                state.message = tr ("Preparing the installation…", "Préparation de l’installation…", "Подготовка к установке…");
            }
            else
            {
                state = { 0.0f, tr ("Could not start the installation.", "Impossible de démarrer l’installation.",
                                    "Не удалось запустить установку."), true, false };
            }
            refreshButtons();
            repaint();
        };
        refreshButtons();
        startTimer (100);
    }

    ~SetupPanel() override
    {
        stopTimer();
        action.onClick = nullptr;
        close.onClick = nullptr;
        setLookAndFeel (nullptr);
    }

    bool busy() const { return worker.isThreadRunning(); }

    void resized() override
    {
        close.setBounds (414, 14, 43, 36);
        action.setBounds (129, 406, 222, 47);
        english.setBounds (51, 330, 118, 47);
        french.setBounds (181, 330, 118, 47);
        russian.setBounds (311, 330, 118, 47);
    }

    void paint (Graphics& g) override
    {
        const auto colours = stickers::palette (look.night);
        const auto phase = MathConstants<float>::twoPi * static_cast<float> (frame) / 120.0f;
        artwork.drawBackground (g, getLocalBounds().toFloat(), look.night, phase);

        const Rectangle<float> wordmark { 23.0f, 16.0f, 137.0f, 34.0f };
        {
            Graphics::ScopedSaveState save (g);
            g.addTransform (AffineTransform::rotation (-0.045f, 26.0f, 37.0f));
            stickers::sticker (g, wordmark, colours.paper, colours, 4.7f);
            g.setColour (colours.ink);
            g.setFont (artwork.font (42.0f, true));
            g.drawText ("shunsui", wordmark.translated (0.0f, -1.0f), Justification::centred);
        }
        const Rectangle<float> tail { 153.0f, 23.0f, 58.0f, 25.0f };
        stickers::sticker (g, tail, colours.tint, colours, 3.0f);
        g.setColour (colours.ink);
        g.setFont (artwork.font (21.5f, true));
        g.drawText ("audio", tail, Justification::centred);

        g.setColour (colours.muted);
        g.setFont (artwork.font (18.0f, true));
        g.drawText ("v" + version(), 267, 19, 122, 28, Justification::centredRight);

        const auto artY = state.succeeded ? -18.0f : 0.0f;
        stickers::waveform (g, { 48.0f, 148.0f + artY, 72.0f, 28.0f }, colours.line.withAlpha (0.85f), false, phase * 3.0f);
        stickers::waveform (g, { 360.0f, 148.0f + artY, 72.0f, 28.0f }, colours.pink.withAlpha (0.85f), true, phase * 3.0f + 1.7f);
        {
            Graphics::ScopedSaveState save (g);
            g.addTransform (AffineTransform::rotation (0.019f * std::sin (phase * 2.0f), 240.0f, 165.0f + artY));
            artwork.drawCassette (g, { 129.0f, 85.0f + artY + 2.6f * std::sin (phase * 3.0f), 222.0f, 146.0f }, look.night, 1.0f);
        }

        g.setColour (colours.ink);
        if (state.succeeded)
        {
            g.setFont (artwork.font (39.0f, true, look.cyrillic));
            g.drawFittedText (tr ("You’re all set", "Tout est prêt", "Всё готово"),
                              getLocalBounds().withSizeKeepingCentre (426, 52), Justification::centred, 1);
            return;
        }

        g.setFont (artwork.font (33.0f, true, look.cyrillic));
        if (! language)
        {
            g.drawFittedText ("Choose a language", 27, 253, 426, 46, Justification::centred, 1);
            return;
        }
        g.drawFittedText (tr ("Install Shunsui Audio", "Installer Shunsui Audio", "Установить Shunsui Audio"),
                          27, 248, 426, 46, Justification::centred, 1);

        if (started)
        {
            const Rectangle<float> track { 69.0f, 317.0f, 342.0f, 12.0f };
            stickers::sticker (g, track, colours.tint, colours, 3.1f);
            if (state.progress > 0.0f)
            {
                g.setColour (colours.pink);
                g.fillRoundedRectangle (track.reduced (4.0f, 3.2f).withWidth ((track.getWidth() - 8.0f) * state.progress), 2.5f);
            }
            g.setColour (colours.ink);
            g.setFont (artwork.font (18.5f, true, look.cyrillic));
            g.drawFittedText (state.message, 45, 344, 390, 48, Justification::centred, 2, 0.92f);
        }
    }

    void mouseDown (const MouseEvent& event) override
    {
        moving = event.y < 63;
        if (moving) dragger.startDraggingComponent (getTopLevelComponent(), event);
    }

    void mouseDrag (const MouseEvent& event) override
    {
        if (moving) dragger.dragComponent (getTopLevelComponent(), event, nullptr);
    }

private:
    static String version() { return SHUNSUI_SETUP_VERSION; }
    String tr (const char* en, const char* fr, const char* ru) const
    {
        return setup::translated (language.value_or (Language::english), en, fr, ru);
    }

    void refreshButtons()
    {
        const bool running = started && ! state.complete;
        for (auto* button : { &english, &french, &russian }) button->setVisible (! language);
        action.setVisible (language.has_value());
        action.setEnabled (! running);
        close.setEnabled (! running);
        close.setTitle (tr ("Close", "Fermer", "Закрыть"));
        action.setButtonText (state.succeeded ? tr ("Finish", "Terminer", "Готово")
                              : state.complete ? tr ("Try again", "Réessayer", "Повторить")
                              : running ? tr ("Installing…", "Installation…", "Установка…")
                                        : tr ("Install", "Installer", "Установить"));
    }

    void timerCallback() override
    {
        frame = (frame + 1) % 120;
        if (started && ! state.complete)
        {
            auto next = worker.snapshot();
            if (next.message.isEmpty() && ! next.complete) next.message = state.message;
            state = std::move (next);
            refreshButtons();
        }
        repaint();
    }

    std::optional<Language> language;
    std::function<void()> closeWindow;
    InstallationThread worker;
    SetupState state;
    stickers::Artwork artwork;
    stickers::Look look { artwork };
    TextButton action, close, english, french, russian;
    ComponentDragger dragger;
    bool started = false, moving = false;
    int frame = 0;
};

class SetupWindow final : public DocumentWindow
{
public:
    SetupWindow() : DocumentWindow ("Shunsui Audio Setup", Colour (0xffe1cdeb), 0)
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
        setResizable (false, false);
        panel = new SetupPanel ([this] { closeButtonPressed(); });
        setContentOwned (panel, true);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        if (! panel->busy()) JUCEApplication::getInstance()->quit();
    }

    BorderSize<int> getContentComponentBorder() const override { return {}; }

private:
    SetupPanel* panel = nullptr;
};

class SetupApplication final : public JUCEApplication
{
public:
    const String getApplicationName() override { return "Shunsui Audio Setup"; }
    const String getApplicationVersion() override { return SHUNSUI_SETUP_VERSION; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const String& commandLine) override
    {
        if (commandLine.trim() == "--install-vst3")
        {
            setApplicationReturnValue (static_cast<int> (setup::installBundles (setup::standardVstFolder())));
            quit();
        }
        else if (commandLine.trim() == "--verify-payload")
        {
            setApplicationReturnValue (setup::verifyPayload() ? 0 : 1);
            quit();
        }
#if JUCE_MAC
        else if (commandLine.trim() == "--install")
        {
            const auto result = setup::install (Language::english, [] (float, const String& status)
            {
                std::fprintf (stdout, "%s\n", status.toRawUTF8());
            });
            if (result.failed()) std::fprintf (stderr, "%s\n", result.getErrorMessage().toRawUTF8());
            setApplicationReturnValue (result.wasOk() ? 0 : 1);
            quit();
        }
#endif
        else
        {
            window = std::make_unique<SetupWindow>();
        }
    }

    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { if (window) window->closeButtonPressed(); else quit(); }

private:
    std::unique_ptr<SetupWindow> window;
};
}

START_JUCE_APPLICATION (SetupApplication)

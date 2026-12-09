#pragma once

#include "AppPaths.h"
#include "Localization.h"
#include "StickerArtwork.h"
#include "Worker.h"
#include <array>
#include <map>
#include <set>

class HistoryPanel final : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
    using File = juce::File;
    using String = juce::String;
    using StickerButton = stickers::StickerButton;
    static constexpr std::array notes { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    struct Entry
    {
        File wav;
        String title, artist, key;
        int bpm = 0;
        bool favorite = false;
    };

    class Row final : public juce::Component
    {
    public:
        explicit Row (HistoryPanel& owner) : panel (owner)
        {
            addAndMakeVisible (favorite);
            favorite.onClick = [this] { panel.toggleFavorite (entry); };
        }

        void set (const Entry& next)
        {
            if (entry.wav != next.wav) dragging = false;
            entry = next;
            favorite.setButtonText (entry.favorite ? String::fromUTF8 ("★") : String::fromUTF8 ("☆"));
            favorite.setTooltip (panel.text (entry.favorite ? "removeFavorite" : "addFavorite"));
            favorite.setTitle (favorite.getTooltip());
            favorite.setColour (juce::TextButton::buttonColourId, panel.palette().tint);
            setTitle (entry.title + " " + entry.artist);
            repaint();
        }

        void resized() override { favorite.setBounds (getWidth() - 53, 8, 39, 38); }
        void paint (juce::Graphics& g) override
        {
            const auto colours = panel.palette();
            stickers::sticker (g, getLocalBounds().toFloat().reduced (3.0f, 4.0f), colours.paper, colours, 1.4f);
            g.setColour (colours.ink);
            g.setFont (panel.font (20.0f));
            const int textWidth = juce::jmax (0, getWidth() - 73);
            g.drawFittedText (entry.title, 13, 5, textWidth, 22, juce::Justification::centredLeft, 1);
            g.setColour (colours.muted);
            g.setFont (panel.font (16.0f));
            String details = entry.artist;
            for (const auto& value : { entry.key, entry.bpm > 0 ? ui::bpmValues (panel.language, entry.bpm) + " BPM" : String {} })
                if (value.isNotEmpty())
                    details += (details.isEmpty() ? String {} : String::fromUTF8 ("  ·  ")) + value;
            g.drawFittedText (details, 13, 26, textWidth, 19, juce::Justification::centredLeft, 1);
        }

        void mouseDown (const juce::MouseEvent&) override { dragging = false; }
        void mouseDrag (const juce::MouseEvent& event) override
        {
            if (dragging || event.getDistanceFromDragStart() < 5 || ! entry.wav.existsAsFile()) return;
            dragging = true;
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ entry.wav.getFullPathName() }, false, this);
        }

    private:
        HistoryPanel& panel;
        Entry entry;
        StickerButton favorite;
        bool dragging = false;
    };

    class NoteMenu final : public juce::Component
    {
    public:
        explicit NoteMenu (HistoryPanel& owner) : panel (owner)
        {
            for (std::size_t i = 0; i < options.size(); ++i)
            {
                auto& option = options[i];
                addAndMakeVisible (option);
                option.setToggleable (true);
                option.onClick = [this, i] { panel.selectNote (i); };
            }
        }

        void refresh()
        {
            const auto colours = panel.palette();
            for (std::size_t i = 0; i < options.size(); ++i)
            {
                auto& option = options[i];
                option.setButtonText (panel.noteLabel (i));
                option.setToggleState (i == panel.selectedNote, juce::dontSendNotification);
                option.setColour (juce::TextButton::buttonColourId, colours.paper);
                option.setColour (juce::TextButton::buttonOnColourId, colours.accent);
            }
            repaint();
        }

        void focusSelected()
        {
            if (isShowing()) options[panel.selectedNote].grabKeyboardFocus();
        }

        void paint (juce::Graphics& g) override
        {
            const auto colours = panel.palette();
            const auto area = sheet.toFloat().reduced (2.0f);
            g.setColour (colours.shade);
            g.fillRoundedRectangle (area.translated (1.0f, 3.0f).expanded (2.0f), 11.0f);
            g.setColour (colours.edge);
            g.fillRoundedRectangle (area.expanded (1.5f), 10.0f);
            g.setColour (colours.tint);
            g.fillRoundedRectangle (area, 9.0f);
            g.setColour (colours.line.withAlpha (0.65f));
            g.drawRoundedRectangle (area, 9.0f, 1.0f);
        }

        void resized() override
        {
            auto bounds = sheet.reduced (6);
            for (auto& option : options) option.setBounds (bounds.removeFromTop (22));
        }

        void mouseDown (const juce::MouseEvent& event) override
        {
            if (! sheet.contains (event.getPosition())) panel.closeNoteMenu();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::escapeKey)
            {
                panel.closeNoteMenu();
                return true;
            }
            if (key != juce::KeyPress::upKey && key != juce::KeyPress::downKey) return false;
            for (std::size_t i = 0; i < options.size(); ++i)
                if (options[i].hasKeyboardFocus (false))
                {
                    const auto step = key == juce::KeyPress::upKey ? options.size() - 1 : 1;
                    options[(i + step) % options.size()].grabKeyboardFocus();
                    return true;
                }
            return false;
        }

    private:
        HistoryPanel& panel;
        std::array<StickerButton, notes.size() + 1> options;
        const juce::Rectangle<int> sheet { 24, 155, 170, 298 };
    };

public:
    explicit HistoryPanel (stickers::Artwork& art) : artwork (art)
    {
        setOpaque (true);
        for (auto* control : std::initializer_list<Component*> { &close, &search, &bpm, &note, &minor, &major, &favorites, &list })
            addAndMakeVisible (*control);
        addChildComponent (noteMenu);
        close.onClick = [this] { hide(); };
        search.onTextChange = bpm.onTextChange = [this] { filter(); };
        note.setComponentID ("history-note");
        note.onClick = [this]
        {
            noteMenu.setVisible (true);
            noteMenu.focusSelected();
        };
        for (auto* field : { &search, &bpm })
        {
            field->setBorder ({ 0, 10, 0, 10 });
            field->setIndents (0, 0);
        }
        search.setJustification (juce::Justification::centredLeft);
        bpm.setJustification (juce::Justification::centred);
        bpm.setInputRestrictions (5, "0123456789.,");
        search.setInputRestrictions (160);
        minor.onClick = [this] { toggleMode (" min"); };
        major.onClick = [this] { toggleMode (" maj"); };
        favorites.setClickingTogglesState (true);
        favorites.onClick = [this] { filter(); };
        list.setModel (this);
        list.setRowHeight (54);
    }

    ~HistoryPanel() override
    {
        stopTimer();
        list.setModel (nullptr);
    }

    void show()
    {
        setVisible (true);
        toFront (false);
        attempted.clear();
        reload();
        startTimer (150);
        if (isShowing()) search.grabKeyboardFocus();
    }

    void hide()
    {
        stopTimer();
        analysis.cancel();
        noteMenu.setVisible (false);
        setVisible (false);
    }

    void setLanguage (ui::Language next)
    {
        language = next;
        note.setButtonText (noteLabel (selectedNote));
        note.setTitle (text ("keyLabel"));
        close.setButtonText (text ("historyClose"));
        favorites.setButtonText (text ("favorites"));
        minor.setButtonText ("Min");
        major.setButtonText ("Maj");
        setNight (night);
    }

    void setIdlePhase (float phase)
    {
        idlePhase = phase;
        repaint();
    }

    void setNight (float next)
    {
        night = next;
        const auto colours = palette();
        for (auto* field : { &search, &bpm })
        {
            field->setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
            field->setColour (juce::TextEditor::textColourId, colours.ink);
            field->setColour (juce::CaretComponent::caretColourId, colours.ink);
            field->setColour (juce::TextEditor::highlightColourId, colours.accent);
            field->setColour (juce::TextEditor::highlightedTextColourId, colours.ink);
            field->setFont (font (18.0f));
            field->applyColourToAllText (colours.ink);
        }
        search.setTextToShowWhenEmpty (text ("historySearch"), colours.muted);
        search.setTitle (text ("historySearch"));
        bpm.setTextToShowWhenEmpty ("BPM", colours.muted);
        bpm.setTitle ("BPM");
        for (auto* button : { &close, &note, &favorites, &minor, &major })
        {
            button->setColour (juce::TextButton::buttonColourId, colours.paper);
            button->setColour (juce::TextButton::buttonOnColourId, colours.accent);
        }
        noteMenu.refresh();
        list.setColour (juce::ListBox::backgroundColourId, colours.paper.withAlpha (0.25f));
        if (isVisible()) list.updateContent();
        repaint();
    }

    void resized() override
    {
        close.setBounds (337, 15, 119, 39);
        search.setBounds (24, 76, 329, 36);
        bpm.setBounds (364, 76, 92, 36);
        note.setBounds (24, 121, 170, 34);
        minor.setBounds (199, 121, 62, 34);
        major.setBounds (265, 121, 62, 34);
        favorites.setBounds (335, 121, 121, 34);
        list.setBounds (24, 170, 432, 286);
        noteMenu.setBounds (getLocalBounds());
    }

    void paint (juce::Graphics& g) override
    {
        artwork.drawBackground (g, getLocalBounds().toFloat(), night, idlePhase);
        const auto colours = palette();
        for (const auto* field : { &search, &bpm })
            stickers::sticker (g, field->getBounds().toFloat().reduced (2.5f), colours.paper, colours, 1.4f);
        g.setColour (palette().ink);
        g.setFont (font (34.0f));
        g.drawFittedText (text ("history"), 26, 13, 299, 42, juce::Justification::centredLeft, 1);
        if (visible.empty())
        {
            g.setFont (font (21.0f));
            g.drawFittedText (text (entries.empty() ? "historyEmpty" : "historyNoMatches"),
                              list.getBounds().reduced (22), juce::Justification::centred, 2);
        }
    }

private:
    String text (const char* key) const { return ui::text (language, key); }
    String noteLabel (std::size_t index) const { return index == 0 ? text ("allKeys") : String (notes[index - 1]); }

    void selectNote (std::size_t index)
    {
        selectedNote = index;
        note.setButtonText (noteLabel (index));
        noteMenu.refresh();
        closeNoteMenu();
        filter();
    }

    void closeNoteMenu()
    {
        noteMenu.setVisible (false);
        if (note.isShowing()) note.grabKeyboardFocus();
    }

    auto palette() const -> stickers::Palette { return stickers::palette (night); }
    juce::Font font (float size) const { return artwork.font (size, true, language == ui::Language::russian); }
    static File cache() { return shunsui::appDirectory().getChildFile ("Cache"); }
    static File favoriteFile (const File& wav) { return cache().getChildFile ("Favorites").getChildFile (wav.getFileName() + ".fav"); }
    static String identity (const File& wav)
    {
        return String (wav.getSize()) + ":" + String (wav.getLastModificationTime().toMilliseconds());
    }

    void toggleMode (const String& next)
    {
        mode = mode == next ? String {} : next;
        minor.setToggleState (mode == " min", juce::dontSendNotification);
        major.setToggleState (mode == " maj", juce::dontSendNotification);
        filter();
    }

    void toggleFavorite (const Entry& entry)
    {
        const auto file = favoriteFile (entry.wav);
        if (file.loadFileAsString() == identity (entry.wav)) file.deleteFile();
        else if (file.getParentDirectory().createDirectory().wasOk()) file.replaceWithText (identity (entry.wav));
        needsReload = true;
    }

    void reload()
    {
        std::map<File, juce::var> metadata;
        const auto directory = Worker::exportDirectory();
        for (const auto& file : cache().findChildFiles (File::findFiles, false, "*.json"))
        {
            auto record = juce::JSON::parse (file);
            const auto path = record.getProperty ("wav", {}).toString();
            if (! File::isAbsolutePath (path)) continue;
            const File wav (path);
            if (wav.getParentDirectory() == directory && wav.existsAsFile()
                && wav.getSize() == static_cast<juce::int64> (record.getProperty ("size", -1)))
                metadata.insert_or_assign (wav, std::move (record));
        }

        entries.clear();
        auto files = directory.findChildFiles (File::findFiles, false, "*.wav");
        struct NewestFirst
        {
            int compareElements (const File& a, const File& b)
            {
                const auto left = a.getLastModificationTime(), right = b.getLastModificationTime();
                return left > right ? -1 : left < right ? 1 : a.getFileName().compareNatural (b.getFileName());
            }
        } order;
        files.sort (order);
        for (const auto& wav : files)
        {
            Entry entry;
            entry.wav = wav;
            if (const auto found = metadata.find (wav); found != metadata.end())
            {
                entry.title = found->second.getProperty ("title", {}).toString();
                entry.artist = found->second.getProperty ("artist", {}).toString();
            }
            if (entry.title.isEmpty()) entry.title = wav.getFileNameWithoutExtension();
            const auto tags = cache().getChildFile ("Analysis").getChildFile (wav.getFileName() + ".json");
            if (tags.existsAsFile() && tags.getLastModificationTime() >= wav.getLastModificationTime())
            {
                const auto result = juce::JSON::parse (tags);
                if (wav.getSize() == static_cast<juce::int64> (result.getProperty ("size", -1)))
                {
                    entry.key = result.getProperty ("key", {}).toString();
                    entry.bpm = static_cast<int> (result.getProperty ("bpm", 0));
                    constexpr int currentTempoVersion = 5;
                    if (static_cast<int> (result.getProperty ("tempoVersion", 0)) >= currentTempoVersion)
                        attempted.insert (wav);
                }
            }
            entry.favorite = favoriteFile (wav).loadFileAsString() == identity (wav);
            entries.push_back (std::move (entry));
        }
        filter();
        needsReload = false;
        lastReload = juce::Time::getMillisecondCounter();
    }

    void filter()
    {
        visible.clear();
        const auto query = search.getText().trim();
        const auto bpmQuery = bpm.getText().replaceCharacter (',', '.');
        const auto tempo = bpmQuery.indexOfChar ('.') == bpmQuery.lastIndexOfChar ('.') ? bpmQuery.getDoubleValue() : -1.0;
        for (const auto& entry : entries)
        {
            if (favorites.getToggleState() && ! entry.favorite) continue;
            if (! (entry.title + " " + entry.artist).containsIgnoreCase (query) && query.isNotEmpty()) continue;
            if (tempo != 0 && ! ui::matchesBpm (entry.bpm, tempo)) continue;
            if (selectedNote != 0 && entry.key.upToFirstOccurrenceOf (" ", false, false) != notes[selectedNote - 1]) continue;
            if (mode.isNotEmpty() && ! entry.key.endsWith (mode)) continue;
            visible.push_back (&entry);
        }
        list.updateContent();
        repaint();
    }

    void timerCallback() override
    {
        const bool wasBusy = analysis.busy();
        analysis.poll();
        if (needsReload || (wasBusy && ! analysis.busy()) || juce::Time::getMillisecondCounter() - lastReload >= 2000)
            reload();
        if (analysis.busy()) return;
        for (const auto& entry : entries)
            if (attempted.insert (entry.wav).second)
            {
                analysis.start ("analyze", entry.wav.getFullPathName());
                break;
            }
    }

    int getNumRows() override { return static_cast<int> (visible.size()); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    Component* refreshComponentForRow (int index, bool, Component* previous) override
    {
        if (index < 0 || index >= getNumRows()) { delete previous; return nullptr; }
        auto* row = previous != nullptr ? static_cast<Row*> (previous) : new Row (*this);
        row->set (*visible[static_cast<std::size_t> (index)]);
        return row;
    }

    stickers::Artwork& artwork;
    Worker analysis;
    ui::Language language = ui::Language::english;
    float night = 0, idlePhase = 0;
    juce::uint32 lastReload = 0;
    bool needsReload = false;
    std::size_t selectedNote = 0;
    String mode;
    std::set<File> attempted;
    std::vector<Entry> entries;
    std::vector<const Entry*> visible;
    juce::TextEditor search, bpm;
    StickerButton note, close, minor, major, favorites;
    juce::ListBox list;
    NoteMenu noteMenu { *this };
};

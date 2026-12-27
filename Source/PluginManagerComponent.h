#pragma once

#include "PluginHost.h"
#include "PluginRatings.h"
#include "VstenvFlow.h"
#include "Theme.h"
#include "FitRow.h"
#include "I18n.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>

namespace perf
{

/** JUCE's plugin table with a Rating column: JUCE's own model draws and sorts its columns,
    this one stands in front of it, adds how players rate each plugin, and can order the
    rows best rated first -- by a view of its own, leaving the plugin list's order alone.
    Everything that takes a row (the right-click menu, Remove, Rate) gets the list's index
    through modelRow(). */
class RatedPluginTable : public juce::TableListBoxModel
{
public:
    static constexpr int ratingCol = 100;     // JUCE's columns are 1 to 5

    RatedPluginTable (juce::TableListBox& t, juce::KnownPluginList& l, const PluginRatings*& r)
        : table (t), list (l), ratings (r), inner (*t.getModel())
    {
        table.getHeader().addColumn (tr ("Rating"), ratingCol, 90, 70, 120, juce::TableHeaderComponent::defaultFlags, 2);
        table.setModel (this);
    }
    ~RatedPluginTable() override { table.setModel (&inner); }

    /** The plugin list's index (or past it, a switched-off file) of a row as shown. */
    int modelRow (int row) const { return byRating && row >= 0 && row < (int) order.size() ? order[(size_t) row] : row; }
    std::function<void()> onDelete;

    int getNumRows() override
    {
        const int n = inner.getNumRows();
        if (byRating)
        {
            // Rebuilt with every change of the list: best rated first, switched-off files after, as they were
            const auto types = list.getTypes();
            order = ratings != nullptr ? ratings->bestFirst (types) : std::vector<int> {};
            if (! forwards) std::reverse (order.begin(), order.end());
            for (int i = (int) order.size(); i < n; ++i) order.push_back (i);
            order.resize ((size_t) n);
        }
        return n;
    }
    void paintRowBackground (juce::Graphics& g, int row, int w, int h, bool selected) override { inner.paintRowBackground (g, modelRow (row), w, h, selected); }
    void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool selected) override
    {
        if (col != ratingCol) { inner.paintCell (g, modelRow (row), col, w, h, selected); return; }
        const int i = modelRow (row);
        if (ratings == nullptr || i < 0 || i >= list.getNumTypes()) return;
        const auto r = ratings->of (list.getTypes()[i]);
        const auto mine = ratings->mine (list.getTypes()[i]);
        juce::String text = r.count > 0 ? juce::String (r.stars, 1) + "  (" + juce::String (r.count) + ")" : juce::String ("-");
        if (mine > 0) text << "  " << tr ("you {n}", { { "n", juce::String (mine) } });
        g.setColour (r.count > 0 ? theme::amber : table.findColour (juce::ListBox::textColourId).withAlpha (0.5f));
        g.setFont (juce::FontOptions ((float) h * 0.65f, juce::Font::bold));
        g.drawFittedText (text, 4, 0, w - 6, h, juce::Justification::centredLeft, 1, 0.9f);
    }
    juce::String getCellTooltip (int row, int col) override
    {
        const int i = modelRow (row);
        if (col != ratingCol || ratings == nullptr || i < 0 || i >= list.getNumTypes()) return {};
        const auto& d = list.getTypes()[i];
        auto t = tr ("{rating} (players of StageRig and VST Environment).", { { "rating", PluginRatings::longText (ratings->of (d)) } });
        if (const int m = ratings->mine (d); m > 0) t << " " << tr ("You gave it {n}.", { { "n", juce::String (m) } });
        return t + " " + tr ("Rate... rates the plugin selected.");
    }
    void cellClicked (int row, int col, const juce::MouseEvent& e) override { inner.cellClicked (modelRow (row), col, e); }
    void cellDoubleClicked (int row, int col, const juce::MouseEvent& e) override { inner.cellDoubleClicked (modelRow (row), col, e); }
    void backgroundClicked (const juce::MouseEvent& e) override { inner.backgroundClicked (e); }
    void deleteKeyPressed (int) override { if (onDelete) onDelete(); }
    void sortOrderChanged (int col, bool isForwards) override
    {
        const auto chosen = modelRow (table.getSelectedRow());
        byRating = col == ratingCol;
        forwards = isForwards;
        if (! byRating) inner.sortOrderChanged (col, isForwards);
        table.updateContent();
        if (byRating)       // the plugin chosen stays chosen
            for (int r = 0; r < (int) order.size(); ++r) if (order[(size_t) r] == chosen) { table.selectRow (r); break; }
        table.repaint();
    }
    int getColumnAutoSizeWidth (int col) override { return col == ratingCol ? 90 : inner.getColumnAutoSizeWidth (col); }

private:
    juce::TableListBox& table;
    juce::KnownPluginList& list;
    const PluginRatings*& ratings;
    juce::TableListBoxModel& inner;
    std::vector<int> order;
    bool byRating = false, forwards = true;
};

/**
    The Plugins window: JUCE's plugin table plus our own scan controls. Scans run in
    the app-owned PluginScanner with progress shown inline, so there is no popup that
    can land behind the main window and closing this window never interrupts a scan.
*/
class PluginManagerComponent : public juce::Component,
                               private juce::ChangeListener,
                               private juce::Timer
{
public:
    /** Rate a plugin, 1 to 5 (MainComponent::showRateMenu): the Rate... button, for the line selected. */
    std::function<void (const juce::PluginDescription&, juce::Component* target, std::function<void()> rated)> rate;
    /** Everyone's ratings, for the Rating column (MainComponent's; may be null). */
    const PluginRatings* ratings = nullptr;

    PluginManagerComponent (PluginHost& h, std::function<void (const juce::String&)> statusCallback = {})
        : host (h), onStatus (std::move (statusCallback)),
          list (h.getFormatManager(), h.getKnownPlugins(), h.getDeadMansPedalFile(), &h.getSettings(), true)
    {
        addAndMakeVisible (list);
        list.getOptionsButton().setVisible (false);     // replaced by the buttons below
        rated = std::make_unique<RatedPluginTable> (list.getTableListBox(), h.getKnownPlugins(), ratings);
        rated->onDelete = [this] { removeSelected(); };

        for (auto* format : host.getFormatManager().getFormats())
        {
            auto* b = scanButtons.add (new juce::TextButton (tr ("Scan {format}", { { "format", format->getName() } })));
            b->setTooltip (tr ("Look for new or updated {format} plugins in:", { { "format", format->getName() } }) + "\n" + host.getScanPaths (*format).toString().replace (";", "\n"));
            b->onClick = [this, format] { queue.push_back ({ format, host.getScanPaths (*format) }); startNext(); };
            addAndMakeVisible (b);
        }

        {
            // In the window's colours: JUCE's own header is light grey in a dark window.
            auto& th = list.getTableListBox().getHeader();
            th.setColour (juce::TableHeaderComponent::backgroundColourId, theme::bgRow);
            th.setColour (juce::TableHeaderComponent::textColourId, theme::textDim);
            th.setColour (juce::TableHeaderComponent::outlineColourId, theme::bgPanel);
            th.setColour (juce::TableHeaderComponent::highlightColourId, theme::accentDim);
        }

        addAndMakeVisible (folderBtn);
        folderBtn.setTooltip (tr ("Add a folder to the scan paths and scan it for every format"));
        folderBtn.onClick = [this] { chooseFolder(); };

        addAndMakeVisible (vstenvBtn);
        vstenvBtn.setTooltip (tr ("Opens VST Environment, a separate free app that installs Windows plugins and makes them appear here by themselves; installs it first if it is not on this computer"));
        vstenvBtn.onClick = [this] { openOrInstallVstenv ([self = juce::Component::SafePointer<PluginManagerComponent> (this)] (const juce::String& s) { if (self != nullptr) self->status (s); }); };

        addAndMakeVisible (removeBtn);
        removeBtn.setTooltip (tr ("Remove the selected plugin: it stays off, out of later scans too. Or switch back on one of the switched-off ones listed below"));
        removeBtn.onClick = [this] { removeSelected(); };

        addAndMakeVisible (rateBtn);
        rateBtn.setTooltip (tr ("Rate the selected plugin, 1 to 5, for other players: shared without your name. The Rating column's heading puts the best rated first"));
        rateBtn.onClick = [this] { rateSelected(); };

        addAndMakeVisible (clearBtn);
        clearBtn.setTooltip (tr ("Forget every plugin, including the ones switched off after hanging"));
        clearBtn.onClick = [this] { host.getKnownPlugins().clear(); host.getKnownPlugins().clearBlacklistedFiles(); host.saveKnownPlugins(); status (tr ("List cleared. Scan again to rebuild it.")); };

        addAndMakeVisible (cancelBtn);
        cancelBtn.onClick = [this] { queue.clear(); host.getScanner().cancel(); status (tr ("Cancelling: waiting for the plugins being tested to finish...")); };

        addAndMakeVisible (progress);
        addAndMakeVisible (statusLabel);
        statusLabel.setFont (juce::FontOptions (13.0f));
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        statusLabel.setMinimumHorizontalScale (0.7f);

        host.getScanner().addChangeListener (this);
        if (auto* left = RemainingScans::current()) { queue = std::move (left->queue); delete left; }
        updateScanState();
    }

    ~PluginManagerComponent() override
    {
        host.getScanner().removeChangeListener (this);
        rated.reset();                                  // JUCE's own model back before the table goes
        if (! queue.empty()) new RemainingScans (host, std::move (queue));      // deletes itself when they are done
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto bottom = r.removeFromBottom (24);
        r.removeFromBottom (6);
        auto buttons = r.removeFromBottom (26);
        r.removeFromBottom (6);
        list.setBounds (r);

        for (auto* b : scanButtons) { b->setBounds (buttons.removeFromLeft (110)); buttons.removeFromLeft (6); }
        folderBtn.setBounds (buttons.removeFromLeft (120)); buttons.removeFromLeft (6);
        vstenvBtn.setBounds (buttons.removeFromLeft (190));
        if (i18n::current() != "en")        // longer words: the row takes the room to its right too
        {
            vstenvBtn.setBounds (vstenvBtn.getBounds().withRight (r.getRight()));
            std::vector<juce::TextButton*> row (scanButtons.begin(), scanButtons.end());
            row.push_back (&folderBtn);
            row.push_back (&vstenvBtn);
            fitRow (row);
        }

        // What is done to the plugin selected, beside Cancel: the row above is the scans'
        cancelBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (18);
        clearBtn.setBounds (bottom.removeFromRight (90)); bottom.removeFromRight (6);
        removeBtn.setBounds (bottom.removeFromRight (130)); bottom.removeFromRight (6);
        rateBtn.setBounds (bottom.removeFromRight (80)); bottom.removeFromRight (12);
        fitRow ({ &rateBtn, &removeBtn, &clearBtn, &cancelBtn });
        progress.setBounds (bottom.removeFromLeft (220)); bottom.removeFromLeft (8);
        statusLabel.setBounds (bottom);
    }

private:
    struct QueuedScan { juce::AudioPluginFormat* format; juce::FileSearchPath paths; };

    /** The scans still waiting when the window is shut: carried on without it
        (Scan folder... is one scan for each format, and only the one in hand
        belongs to the scanner). A window opened again takes them back, so its
        Cancel stops them too. */
    struct RemainingScans : public juce::ChangeListener
    {
        RemainingScans (perf::PluginHost& h, std::vector<QueuedScan> q) : host (h), queue (std::move (q))
        {
            current() = this;
            host.getScanner().addChangeListener (this);
            next();
        }
        ~RemainingScans() override { host.getScanner().removeChangeListener (this); if (current() == this) current() = nullptr; }
        static RemainingScans*& current() { static RemainingScans* c = nullptr; return c; }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { next(); }
        void next()
        {
            if (host.getScanner().isScanning()) return;
            if (queue.empty()) { juce::MessageManager::callAsync ([this] { if (current() == this) delete this; }); return; }
            auto n = queue.front();
            queue.erase (queue.begin());
            host.getScanner().startScan (*n.format, n.paths);
        }
        perf::PluginHost& host;
        std::vector<QueuedScan> queue;
    };

    void startNext()
    {
        if (host.getScanner().isScanning() || queue.empty()) return;
        auto next = queue.front();
        queue.erase (queue.begin());
        if (! host.getScanner().startScan (*next.format, next.paths))
            status (tr ("A scan is already running."));
        updateScanState();
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (tr ("Choose a folder to scan for plugins"),
                                                       juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
        {
            auto folder = fc.getResult();
            if (! folder.isDirectory()) return;
            host.addScanFolder (folder);
            for (auto* format : host.getFormatManager().getFormats())
                queue.push_back ({ format, juce::FileSearchPath (folder.getFullPathName()) });
            startNext();
        });
    }

    void rateSelected()
    {
        const int row = rated->modelRow (list.getTableListBox().getSelectedRow());
        const auto types = host.getKnownPlugins().getTypes();
        if (row < 0 || row >= types.size()) { status (tr ("Select a plugin in the list first.")); return; }
        auto self = juce::Component::SafePointer<PluginManagerComponent> (this);
        if (rate) rate (types[row], &rateBtn, [self] { if (self != nullptr) { self->list.getTableListBox().updateContent(); self->list.getTableListBox().repaint(); } });
    }

    void removeSelected()
    {
        auto& kpl = host.getKnownPlugins();
        const int row = rated->modelRow (list.getTableListBox().getSelectedRow());
        if (row < 0) { status (tr ("Select a plugin in the list first.")); return; }
        const auto types = kpl.getTypes();
        if (row < types.size())
        {
            /* Off the list, and off the next scan too: a plugin removed by hand
               -- one with no licence, one that puts up a dialog -- must not
               come back the next time the folder is scanned. It sits in the
               switched-off rows below, where Remove switches it back on. */
            status (tr ("Removed {name}. It stays off until you select it below and switch it back on.", { { "name", types[row].name } }));
            kpl.addToBlacklist (types[row].fileOrIdentifier);
            for (const auto& t : kpl.getTypes()) if (t.fileOrIdentifier == types[row].fileOrIdentifier) kpl.removeType (t);
        }
        else
        {
            const int b = row - types.size();
            auto files = kpl.getBlacklistedFiles();
            if (b < files.size())
            {
                kpl.removeFromBlacklist (files[b]);
                status (tr ("Re-enabled {name}. Scan again to pick it up.", { { "name", juce::File (files[b]).getFileName() } }));
            }
        }
        host.saveKnownPlugins();
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { updateScanState(); }
    void timerCallback() override { progressValue = host.getScanner().getProgress(); }

    void updateScanState()
    {
        auto& scanner = host.getScanner();
        const bool scanning = scanner.isScanning();
        for (auto* b : scanButtons) b->setEnabled (! scanning || ! queue.empty());
        folderBtn.setEnabled (true);
        cancelBtn.setEnabled (scanning || ! queue.empty());
        progress.setVisible (scanning);

        if (scanning)
        {
            startTimer (100);
            auto current = scanner.getCurrentFile();
            statusLabel.setText (tr ("Scanning {format}", { { "format", scanner.getFormatName() } }) + (current.isNotEmpty() ? ":  " + current : juce::String()), juce::dontSendNotification);
            statusLabel.setColour (juce::Label::textColourId, juce::Colours::white);
        }
        else
        {
            stopTimer();
            progressValue = 0.0;
            if (wasScanning)
            {
                juce::String msg = tr ("Scan finished: {n} plugins known.", { { "n", juce::String (host.getKnownPlugins().getNumTypes()) } });
                auto failed = scanner.getFailedFiles();
                auto blacklisted = scanner.getNewlyBlacklistedFiles();
                auto removed = scanner.getRemovedPlugins();
                if (! removed.isEmpty())
                    msg << "  " << tr ("Removed (files gone): {names}.", { { "names", removed.joinIntoString (", ") } });
                if (! blacklisted.isEmpty())
                    msg << "  " << tr ("Switched off (hung while being tested): {names}", { { "names", blacklisted.joinIntoString (", ") } });
                if (! failed.isEmpty())
                {
                    juce::StringArray described;
                    for (auto& f : failed)
                    {
                        const auto missing = PluginHost::brokenBridgeTarget (f);
                        described.add (juce::File (f).getFileName()
                                       + (missing.isNotEmpty() ? " " + tr ("(yabridge link points to a missing file: {file} -- reinstall the plugin, then run yabridgectl sync)", { { "file", missing } }) : juce::String()));
                    }
                    msg << "  " << tr ("Not loadable: {names}", { { "names", described.joinIntoString (", ") } });
                }
                status (msg);
                statusLabel.setColour (juce::Label::textColourId, blacklisted.isEmpty() && failed.isEmpty() ? juce::Colours::lightgreen : juce::Colours::orange);
            }
            startNext();
        }
        wasScanning = scanning;
    }

    void status (const juce::String& s)
    {
        statusLabel.setText (s, juce::dontSendNotification);
        if (onStatus) onStatus (s);
    }

    PluginHost& host;
    std::function<void (const juce::String&)> onStatus;
    juce::PluginListComponent list;
    juce::OwnedArray<juce::TextButton> scanButtons;
    juce::TextButton folderBtn { tr ("Scan folder...") }, removeBtn { tr ("Remove selected") }, clearBtn { tr ("Clear list") }, cancelBtn { tr ("Cancel") };
    juce::TextButton vstenvBtn { tr ("Windows plugins (vstenv)...") };
    juce::TextButton rateBtn { tr ("Rate...") };
    std::unique_ptr<RatedPluginTable> rated;
    double progressValue = 0.0;
    juce::ProgressBar progress { progressValue };
    juce::Label statusLabel;
    std::vector<QueuedScan> queue;
    std::unique_ptr<juce::FileChooser> chooser;
    bool wasScanning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginManagerComponent)
};

} // namespace perf

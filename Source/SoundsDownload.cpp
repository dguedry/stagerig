#include "SoundsDownload.h"
#include "FitRow.h"
#include "SoundsPacks.h"
#include "Theme.h"
#include "I18n.h"
#include <thread>
#if ! JUCE_WINDOWS
 #include <signal.h>
#endif

namespace perf
{

using namespace juce;

namespace
{
    using namespace perf::theme;
    using namespace SoundsPacks;

    /** The download itself, which outlives the window: closing the window lets it carry on,
        the status line says how far it is, and the window opened again shows the same log.
        Everything here is the message thread's; the thread posts to it. */
    struct Job
    {
        bool running = false;
        std::shared_ptr<std::atomic<bool>> stop;
        std::atomic<bool> quitting { false }, threadLive { false };
        String logText;          // what the installer said, with each \r redraw already applied
        bool returned = false;   // a \r came last: the next text replaces the current line
        String lastSaid;
        std::function<void (const String&)> status;     // the main window's status line
        std::function<void (bool)> finished;
        std::function<void()> changed;                  // the window, while one is open
        std::function<void (bool)> ended;

        /** Adds the installer's output. curl redraws its progress bar after a \r,
            so that replaces the line in place. */
        void feed (const String& text)
        {
            for (auto c : text)
            {
                if (c == '\r') { returned = true; continue; }
                if (returned && c != '\n') logText = logText.upToLastOccurrenceOf ("\n", true, false);
                returned = false;
                logText << String::charToString (c);
            }
            if (changed) { changed(); return; }
            // No window: the status line follows it, a line at a time
            if (! running || ! status) return;
            StringArray lines = shown();
            lines.removeEmptyStrings();
            auto last = lines.isEmpty() ? String() : lines[lines.size() - 1].trim();
            // "12% downloaded" says of what: the line before it ("Downloading StageRig-Drums.zip...")
            if (lines.size() > 1 && lines[lines.size() - 1].startsWith ("  "))
                last = lines[lines.size() - 2].trim().trimCharactersAtEnd (".") + ", " + last;
            if (last.isEmpty() || last == lastSaid) return;
            lastSaid = last;
            status (tr ("StageRig Sounds: {line}", { { "line", last } }));
        }

        /** The log as it is read: a progress bar line shows as its percentage. */
        StringArray shown() const
        {
            StringArray lines;
            lines.addLines (logText);
            for (auto& l : lines)
            {
                const auto t = l.trim();
                if (t.isNotEmpty() && t.containsOnly ("#=O- 0123456789.%") && t.containsChar ('#'))
                    l = t.endsWithChar ('%') ? "  " + tr ("{percent} downloaded", { { "percent", t.fromLastOccurrenceOf (" ", false, false).trimCharactersAtStart ("#") } })
                                             : "  " + tr ("downloading...");
            }
            return lines;
        }

        void start (const StringArray& ids, const std::shared_ptr<Job>& job);

        void end (bool ok, bool stopped)
        {
            running = false;
            feed ("\n" + (ok      ? tr ("Done. The sounds are under + Add instrument... > Ready sound; the plugins appear in the list by themselves in a moment.")
                        : stopped ? tr ("Stopped. Download again carries on with what is not here yet.")
                                  : tr ("That did not finish. Download again picks up where it stopped.")) + "\n");
            if (status) status (ok      ? tr ("StageRig Sounds are installed.")
                              : stopped ? tr ("The sounds download was stopped; Options > Sounds and plugins > Download sounds and plugins... carries on with it.")
                                        : tr ("The sounds download did not finish; Options > Sounds and plugins > Download sounds and plugins... tries again."));
            if (auto f = std::exchange (finished, {})) f (ok);
            if (ended) ended (ok);
        }
    };

    std::shared_ptr<Job>& theJob()
    {
        static std::shared_ptr<Job> job = std::make_shared<Job>();
        return job;
    }

    void Job::start (const StringArray& ids, const std::shared_ptr<Job>& job)
    {
        running = true;
        logText.clear(); returned = false; lastSaid.clear();
        feed (tr ("Downloading the installer...") + "\n");
        stop = std::make_shared<std::atomic<bool>> (false);
        threadLive.store (true);
        std::thread ([job, ids, stop = stop]
        {
            auto say = [job] (const String& line)
            {
                if (! job->quitting.load()) MessageManager::callAsync ([job, line] { job->feed (line); });
            };
            TemporaryFile script ("install.sh");
            bool ok = false;
            {
                auto in = URL (releaseUrl() + "/install.sh").createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                                                .withConnectionTimeoutMs (10000)
                                                                                .withExtraHeaders ("User-Agent: StageRig"));
                const auto text = in != nullptr ? in->readEntireStreamAsString() : String();
                if (text.startsWith ("#!/bin/sh")) ok = script.getFile().replaceWithText (text, false, false, "\n");     // sh wants plain newlines, not JUCE's default CRLF
                else say (tr ("Could not fetch the installer from {address} (are you online?)", { { "address", releaseUrl() } }) + "\n");
            }
            if (ok)
            {
                /* The installer writes into a file, read every tenth of a second. Not
                   the pipe: readProcessOutput waits for a full buffer, so curl's progress
                   came in 4 KB lumps, and the lines after it ("Checking...", "Unpacking...")
                   sat in the pipe until the next download filled it -- a window that looked
                   stuck on "downloading..." while it unpacked.

                   It runs behind everything else, for the processor (nice) and, where the disk's
                   scheduler listens, for the disk (ionice, idle): someone may be playing. And as
                   its own group (setsid), told its number, so that stopping it stops the curl or
                   unzip it is in the middle of and not only the script. */
                TemporaryFile out ("install.log"), pidFile ("install.pid");
                auto quoted = [] (const File& f) { return "'" + f.getFullPathName().replace ("'", "'\\''") + "'"; };
                StringArray cmd { "/bin/sh", "-c",
                                  "echo $$ > " + quoted (pidFile.getFile()) + "; N='nice -n 19'; "
                                  "command -v ionice >/dev/null 2>&1 && N=\"$N ionice -c 3\"; "
                                  "command -v setsid >/dev/null 2>&1 && N=\"setsid $N\"; "
                                  "exec $N \"$0\" \"$@\" > " + quoted (out.getFile()) + " 2>&1" };
                cmd.addArray (installCommand (script.getFile(), ids));
                ChildProcess p;
                ok = p.start (cmd, ChildProcess::wantStdOut | ChildProcess::wantStdErr);
                if (! ok) say (tr ("Could not start {command}", { { "command", "sh" } }) + "\n");
                int64 readPos = 0;
                auto drain = [&]
                {
                    FileInputStream in (out.getFile());
                    if (! in.openedOk() || in.getTotalLength() <= readPos || ! in.setPosition (readPos)) return;
                    MemoryBlock mb;
                    in.readIntoMemoryBlock (mb);
                    readPos += (int64) mb.getSize();
                    say (String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize()));     // feed redraws curl's \r progress bar in place
                };
                while (ok && p.isRunning())
                {
                    if (stop->load())
                    {
                       #if ! JUCE_WINDOWS
                        if (const int pid = pidFile.getFile().loadFileAsString().getIntValue(); pid > 1)
                            ::kill (-pid, SIGTERM);       // the group; nothing happens when there was no setsid
                        // Time to clear away its half-fetched zip (hundreds of megabytes under /var/tmp) before it is made to go
                        for (int k = 0; k < 40 && p.isRunning(); ++k) Thread::sleep (50);
                       #endif
                        p.kill();
                        ok = false;
                        break;
                    }
                    drain();
                    Thread::sleep (100);
                }
                if (ok)
                {
                    drain();
                    ok = p.getExitCode() == 0;
                }
            }
            if (! job->quitting.load())
                MessageManager::callAsync ([job, ok, stopped = stop->load()] { job->end (ok, stopped); });
            job->threadLive.store (false);
        }).detach();
    }

    class DownloadComponent : public Component
    {
    public:
        DownloadComponent (PropertiesFile& s, bool first, std::function<void (const String&)> st, std::vector<Pack> newsIn = {},
                           std::function<void (bool)> fin = {})
            : settings (s), firstTime (first), status (std::move (st)), news (std::move (newsIn)), finished (std::move (fin))
        {
            addAndMakeVisible (intro);
            intro.setColour (Label::textColourId, textDim);
            intro.setFont (FontOptions (12.5f));
            intro.setJustificationType (Justification::topLeft);
            intro.setText (tr ("StageRig's free sounds: sampled pianos, keys, drums, a band and an orchestra, and a set of free synths and effects, "
                                   "all ready to play. Tick what you want; each is a download into your home folder, kept up to date from here. "
                                   "They are also the stagerig-sounds package, for everyone on the computer.")
                           + (firstTime ? " " + tr ("Nothing is downloaded unless you say so.") : String()), dontSendNotification);

            auto all = packs();
            for (const auto& p : news)          // packs newer than this StageRig, listed with the rest
            {
                bool known = false;
                for (const auto& k : all) known = known || k.zip() == p.zip();
                if (! known) all.push_back (p);
            }
            for (const auto& p : all)
            {
                auto row = std::make_unique<Row> (p);
                row->box.setToggleState (true, dontSendNotification);
                row->box.onClick = [this] { refreshButtons(); };
                addAndMakeVisible (*row);
                rows.push_back (std::move (row));
            }

            addAndMakeVisible (log);
            log.setMultiLine (true);
            log.setReadOnly (true);
            log.setScrollbarsShown (true);
            log.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain));
            log.setVisible (false);

            addAndMakeVisible (downloadBtn);
            downloadBtn.setColour (TextButton::buttonColourId, accentDim);
            downloadBtn.onClick = [this] { if (job->running) { if (job->stop != nullptr) job->stop->store (true); } else start(); };
            addAndMakeVisible (laterBtn);
            laterBtn.setButtonText (firstTime ? tr ("Not now") : tr ("Close"));
            laterBtn.onClick = [this] { close(); };
            addChildComponent (neverBtn);
            neverBtn.setVisible (firstTime);
            neverBtn.setTooltip (tr ("StageRig stops asking. Options > Sounds and plugins > Download sounds and plugins... is still there when you want them."));
            neverBtn.onClick = [this] { settings.setValue ("soundsOffer", "never"); close(); };
            // What the release changed, in its own words (WHATS-NEW.txt beside the list): shown in place of the packs.
            addChildComponent (whatsNewBtn);
            whatsNewBtn.setTooltip (tr ("What the latest StageRig Sounds release added and changed."));
            whatsNewBtn.onClick = [this] { showNews (! showingNews); };

            addAndMakeVisible (note);
            note.setColour (Label::textColourId, textDim);
            note.setFont (FontOptions (12.0f));
            note.setText (tr ("Looking up the latest release..."), dontSendNotification);
            refreshStates();
            fetchSums();

            // One already on its way, started from a window since closed: this window shows it
            job->status = status;
            job->changed = [this] { showLog(); };
            job->ended = [this] (bool) { showRunning(); refreshStates(); };
            if (job->running) showRunning();
        }

        ~DownloadComponent() override
        {
            job->changed = {};
            job->ended = {};
            if (job->running && status)
                status (tr ("The sounds download carries on in the background; Options > Sounds and plugins > Download sounds and plugins... shows it."));
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            intro.setBounds (r.removeFromTop (62));
            r.removeFromTop (8);
            auto bottom = r.removeFromBottom (28);
            r.removeFromBottom (6);
            note.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (6);
            downloadBtn.setBounds (bottom.removeFromLeft (140));   bottom.removeFromLeft (8);
            laterBtn.setBounds (bottom.removeFromLeft (roomFor (laterBtn, 90, bottom.getHeight())));       bottom.removeFromLeft (8);
            if (neverBtn.isVisible()) neverBtn.setBounds (bottom.removeFromLeft (130));
            if (whatsNewBtn.isVisible()) whatsNewBtn.setBounds (bottom.removeFromRight (i18n::current() == "en" ? 120 : jmin (bottom.getWidth(), roomFor (whatsNewBtn, 120, bottom.getHeight()))));
            if (log.isVisible())
            {
                for (auto& row : rows) row->setBounds (r.removeFromTop (0));
                log.setBounds (r);
                return;
            }
            for (auto& row : rows) { row->setBounds (r.removeFromTop (30)); r.removeFromTop (4); }
        }

        int preferredHeight() const { return 12 + 62 + 8 + (int) rows.size() * 34 + 6 + 20 + 6 + 28 + 12; }

    private:
        struct Row : public Component
        {
            explicit Row (const Pack& p) : pack (p)
            {
                addAndMakeVisible (box);
                box.setButtonText (p.name + "   " + (p.megabytes > 0 ? tr ("{n} MB", { { "n", String (p.megabytes) } }) : tr ("new")));
                box.setTooltip (p.about);
                addAndMakeVisible (about);
                about.setText (p.about, dontSendNotification);
                about.setColour (Label::textColourId, textDim);
                about.setFont (FontOptions (12.0f));
                about.setMinimumHorizontalScale (0.7f);
                addAndMakeVisible (state);
                state.setJustificationType (Justification::centredRight);
                state.setFont (FontOptions (12.0f));
            }
            void paint (Graphics& g) override { g.setColour (bgRow); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f); }
            void resized() override
            {
                auto r = getLocalBounds().reduced (6, 2);
                state.setBounds (r.removeFromRight (120));
                box.setBounds (r.removeFromLeft (230));
                about.setBounds (r);
            }
            const Pack pack;
            ToggleButton box;
            Label about, state;
        };

        void refreshStates()
        {
            bool anyToGet = false;
            for (auto& row : rows)
            {
                const auto st = stateOf (row->pack, sums);
                const bool get = st == State::notInstalled || st == State::outOfDate;
                row->state.setText (st == State::notInstalled ? String() : st == State::current ? tr ("installed, up to date")
                                  : st == State::outOfDate ? (needsOnlyUpdate (row->pack, sums) ? tr ("small update") : tr ("update available")) : tr ("installed"), dontSendNotification);
                row->state.setColour (Label::textColourId, st == State::outOfDate ? amber : textDim);
                row->box.setEnabled (get || sums.empty());
                bool ticked = get && (st == State::outOfDate || firstTime || ! anythingInstalled());
                if (! news.empty())             // what the release has new, and only that
                {
                    ticked = false;
                    for (const auto& p : news) ticked = ticked || (p.zip() == row->pack.zip() && get);
                }
                row->box.setToggleState (ticked, dontSendNotification);
                anyToGet = anyToGet || get;
            }
            refreshButtons();
            juce::ignoreUnused (anyToGet);
        }

        void refreshButtons()
        {
            int n = 0, mb = 0;
            bool unknown = false, small = false;
            for (auto& row : rows) if (row->box.getToggleState() && row->box.isEnabled()) 
            {
                ++n;
                if (needsOnlyUpdate (row->pack, sums)) { small = true; continue; }      // a few megabytes at most: not worth counting
                mb += row->pack.megabytes; unknown = unknown || row->pack.megabytes == 0;
            }
            if (job->running)       // nothing else to press but Stop
            {
                downloadBtn.setEnabled (true);
                downloadBtn.setButtonText (tr ("Stop"));
                return;
            }
            downloadBtn.setEnabled (n > 0);
            const auto size = mb >= 1000 ? tr ("{n} GB", { { "n", String (mb / 1000.0, 1) } }) : tr ("{n} MB", { { "n", String (mb) } });
            downloadBtn.setButtonText (n == 0 || (unknown && mb == 0) ? tr ("Download")
                                     : mb == 0 && small               ? tr ("Download  (small)")
                                     : unknown                        ? tr ("Download  ({size} and more)", { { "size", size } })
                                                                      : tr ("Download  ({size})", { { "size", size } }));
        }

        void fetchSums()
        {
            std::thread ([self = SafePointer<DownloadComponent> (this)]
            {
                String text;
                if (auto in = URL (releaseUrl() + "/SHA256SUMS").createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                                                    .withConnectionTimeoutMs (8000)
                                                                                    .withExtraHeaders ("User-Agent: StageRig")))
                    text = in->readEntireStreamAsString();
                // What changed, when the release says: a missing file answers 404 with a page, which is not shown
                String changes;
                int code = 0;
                if (auto in = URL (releaseUrl() + "/WHATS-NEW.txt").createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                                                                                       .withConnectionTimeoutMs (8000)
                                                                                       .withStatusCode (&code)
                                                                                       .withExtraHeaders ("User-Agent: StageRig")))
                    if (code == 200) changes = in->readEntireStreamAsString().substring (0, 30000).trim();
                if (changes.startsWithChar ('<')) changes.clear();
                MessageManager::callAsync ([self, text, changes]
                {
                    if (self == nullptr) return;
                    self->whatsNew = changes;
                    self->whatsNewBtn.setVisible (changes.isNotEmpty() && ! self->job->running);
                    self->resized();
                    self->sums = parseSums (text);
                    self->note.setText (self->sums.empty() ? tr ("Could not reach the release just now (are you online?). What is installed is still listed.")
                                                           : tr ("Downloads come from {address}", { { "address", releaseUrl().replace ("/download", "") } }), dontSendNotification);
                    self->refreshStates();
                });
            }).detach();
        }

        /** The release's own account of what changed, in place of the packs, and back. */
        void showNews (bool show)
        {
            if (job->running || whatsNew.isEmpty()) return;
            showingNews = show;
            for (auto& row : rows) row->setVisible (! show);
            log.setVisible (show);
            log.setText (show ? whatsNew : String(), false);
            log.setCaretPosition (0);
            whatsNewBtn.setButtonText (show ? tr ("Back to the packs") : tr ("What's new"));
            resized();
        }

        void start()
        {
            StringArray ids;
            for (auto& row : rows) if (row->box.getToggleState() && row->box.isEnabled()) ids.add (row->pack.id);
            if (ids.isEmpty()) return;
            settings.setValue ("soundsOffer", "asked");
            job->finished = finished;
            job->start (ids, job);
            showRunning();
        }

        /** The log in place of the packs, while a download runs and after it. */
        void showRunning()
        {
            showingNews = false;
            whatsNewBtn.setVisible (false);
            whatsNewBtn.setButtonText (tr ("What's new"));
            for (auto& row : rows) row->setVisible (false);
            log.setVisible (true);
            laterBtn.setButtonText (job->running ? tr ("Continue in the background") : tr ("Close"));
            laterBtn.setTooltip (job->running ? tr ("Closes this window; the download carries on, and the line at the bottom of StageRig says how far it is.") : String());
            neverBtn.setVisible (false);
            refreshButtons();
            resized();
            showLog();
        }

        void showLog()
        {
            log.setText (job->shown().joinIntoString ("\n"), false);
            log.moveCaretToEnd();
        }

        void close()
        {
            if (firstTime && settings.getValue ("soundsOffer").isEmpty()) settings.setValue ("soundsOffer", "asked");
            if (auto* w = findParentComponentOfClass<DialogWindow>()) w->exitModalState (0);
        }

        PropertiesFile& settings;
        const bool firstTime;
        std::function<void (const String&)> status;
        std::vector<Pack> news;
        std::function<void (bool)> finished;
        std::map<String, String> sums;
        const std::shared_ptr<Job> job = theJob();
        Label intro, note;
        std::vector<std::unique_ptr<Row>> rows;
        TextButton whatsNewBtn { tr ("What's new") };
        String whatsNew;         // the release's WHATS-NEW.txt, empty when it has none
        bool showingNews = false;
        TextEditor log;
        TextButton downloadBtn { tr ("Download") }, laterBtn { tr ("Not now") }, neverBtn { tr ("Don't ask again") };
    };
}

void showSoundsNews (PropertiesFile& settings, const std::vector<SoundsPacks::Pack>& news, std::function<void (const String&)> status)
{
    auto* content = new DownloadComponent (settings, false, std::move (status), news);
    perf::theme::launchDialog (content, tr ("StageRig Sounds: new sounds"), 720, content->preferredHeight());
}

void showSoundsDownload (PropertiesFile& settings, bool firstTime, std::function<void (const String&)> status, std::function<void (bool)> finished)
{
    auto* content = new DownloadComponent (settings, firstTime, std::move (status), {}, std::move (finished));
    perf::theme::launchDialog (content, firstTime ? tr ("Download StageRig's free sounds and plugins?") : tr ("StageRig Sounds: sounds and plugins"), 720, content->preferredHeight());
}

void stopSoundsDownload()
{
    auto job = theJob();
    job->quitting.store (true);
    job->status = {}; job->finished = {}; job->changed = {}; job->ended = {};
    if (job->stop != nullptr) job->stop->store (true);
    for (int k = 0; k < 60 && job->threadLive.load(); ++k) Thread::sleep (50);     // its installer told to stop
}

} // namespace perf

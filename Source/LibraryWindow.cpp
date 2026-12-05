#include "LibraryWindow.h"
#include "PluginHost.h"
#include "PluginInstall.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SoundFiles.h"
#include "Theme.h"
#include "VstenvFlow.h"

#include <map>
#include <optional>

namespace perf
{
using namespace juce;
using namespace theme;

//==============================================================================
class LibraryComponent : public Component,
                         private ListBoxModel,
                         private TextEditor::Listener,
                         private ChangeListener
{
public:
    explicit LibraryComponent (const LibraryWindow::Context& c) : ctx (c)
    {
        title.setFont (Font (FontOptions (17.0f, Font::bold)));
        title.setColour (Label::textColourId, heading);
        addAndMakeVisible (title);

        search.setTextToShowWhenEmpty ("Search by name, kind, plugin or who shared it", textDim);
        search.addListener (this);
        addAndMakeVisible (search);

        kinds.addItem ("All kinds", 1);
        int id = 2;
        for (const auto& k : SfzSynth::categories()) kinds.addItem (k, id++);
        kinds.setSelectedId (1, dontSendNotification);
        kinds.onChange = [this] { filter(); };
        addAndMakeVisible (kinds);

        refreshBtn.onClick = [this] { refresh(); };
        addAndMakeVisible (refreshBtn);

        list.setModel (this);
        list.setRowHeight (62);
        list.setColour (ListBox::backgroundColourId, bgPanel);
        addAndMakeVisible (list);

        useBtn.onClick = [this] { useSelected (true); };
        keepBtn.onClick = [this] { useSelected (false); };
        installBtn.onClick = [this] { installMissing(); };
        reportBtn.onClick = [this] { reportSelected(); };
        updateBtn.onClick = [this] { replaceProgram(); };
        removeBtn.onClick = [this] { removeSelected(); };
        signBtn.onClick = [this] { signInOrOut(); };
        shareBtn.onClick = [this] { shareProgram(); };
        shareFileBtn.onClick = [this] { shareFile(); };
        for (auto* b : { &useBtn, &keepBtn, &installBtn, &reportBtn, &updateBtn, &removeBtn, &signBtn, &shareBtn, &shareFileBtn }) addAndMakeVisible (b);
        useBtn.setColour (TextButton::buttonColourId, accentDim);
        keepBtn.setTooltip ("Saves the sound into My sounds, under Ready sound, without changing any sound");
        installBtn.setTooltip ("Installs the free plugins this sound needs through the system's package manager; it asks for your password");
        reportBtn.setTooltip ("Tell the library's keepers about a sound that should not be here");
        updateBtn.setTooltip ("Puts the sound you are on in place of this sound of yours, for everyone; its stars and downloads stay");
        removeBtn.setTooltip ("Takes this sound of yours out of the library; players who fetched it keep their copy");
        updateBtn.setVisible (false);      // until a sound of yours is chosen
        removeBtn.setVisible (false);

        status.setColour (Label::textColourId, textDim);
        status.setJustificationType (Justification::centredLeft);
        addAndMakeVisible (status);

        if (ctx.host != nullptr) ctx.host->getScanner().addChangeListener (this);
        setContext (ctx);
        setSize (1080, 640);
        refresh();
    }

    ~LibraryComponent() override
    {
        if (ctx.host != nullptr) ctx.host->getScanner().removeChangeListener (this);
    }

    void setContext (const LibraryWindow::Context& c)
    {
        ctx = c;
        title.setText (ctx.programLabel.isNotEmpty() ? "Community library  --  for " + ctx.programLabel : String ("Community library"), dontSendNotification);
        useBtn.setButtonText (ctx.programLabel.isNotEmpty() ? "Use in " + ctx.programLabel.upToFirstOccurrenceOf ("\"", false, false).trim() : String ("Use"));
        updateButtons();
    }

    void paint (Graphics& g) override { g.fillAll (bgDark); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (28);
        title.setBounds (top.removeFromLeft (jmax (240, top.getWidth() / 2)));
        signBtn.setBounds (top.removeFromRight (200));
        r.removeFromTop (8);
        auto row = r.removeFromTop (26);
        refreshBtn.setBounds (row.removeFromRight (80));
        row.removeFromRight (8);
        kinds.setBounds (row.removeFromRight (190));
        row.removeFromRight (8);
        search.setBounds (row);
        r.removeFromTop (8);
        status.setBounds (r.removeFromBottom (22));
        r.removeFromBottom (6);
        auto buttons = r.removeFromBottom (28);
        shareFileBtn.setBounds (buttons.removeFromRight (170));
        buttons.removeFromRight (6);
        shareBtn.setBounds (buttons.removeFromRight (170));
        useBtn.setBounds (buttons.removeFromLeft (170));
        buttons.removeFromLeft (6);
        keepBtn.setBounds (buttons.removeFromLeft (120));
        buttons.removeFromLeft (6);
        // A sound of yours has Update and Remove where another's has Report; Install only when there is something to install
        const int right = updateBtn.isVisible() ? 206 + 96 : 96;
        if (installBtn.isVisible())
        {
            installBtn.setBounds (buttons.removeFromLeft (jmin (300, jmax (120, buttons.getWidth() - right))));
            buttons.removeFromLeft (6);
        }
        reportBtn.setBounds (buttons.removeFromLeft (90));
        if (updateBtn.isVisible())
        {
            removeBtn.setBounds (reportBtn.getBounds());
            buttons.removeFromLeft (6);
            updateBtn.setBounds (buttons.removeFromLeft (200));
        }
        r.removeFromBottom (8);
        list.setBounds (r);
    }

    //==============================================================================
    /** Fetches the list again; `then` is what the status line says once it is here (else the count). */
    void refresh (const String& then = {})
    {
        if (ctx.library == nullptr) return;
        if (! Library::isConfigured())
        {
            status.setText ("The community library is not open yet: it comes with a later StageRig. Sounds from a file still open under Ready sound.", dontSendNotification);
            return;
        }
        busy = true;
        status.setText ("Looking in the library...", dontSendNotification);
        updateButtons();
        ctx.library->list ([self = SafePointer<LibraryComponent> (this), then] (Result r, Array<Library::Entry> entries)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.failed()) { self->status.setText ("Could not reach the library: " + r.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
            self->all = entries;
            self->haveCache.clear();
            self->standInCache.clear();
            self->filter();
            int mine = 0;
            for (const auto& e : entries) mine += e.mine ? 1 : 0;
            self->status.setText (then.isNotEmpty() ? then
                                : entries.isEmpty() ? String ("Nothing has been shared yet. Be the first: Share this sound.")
                                                    : String (entries.size()) + (entries.size() == 1 ? " sound" : " sounds") + " shared by players"
                                                      + (mine > 0 ? ", " + String (mine) + " of them by you" : String()) + ". Pick one.",
                                  dontSendNotification);
        });
    }

private:
    //==============================================================================
    // What a sound needs, and whether this computer has it
    struct Need { Library::Plugin plugin; bool have = false; String package, site; bool vstenv = false; String standIn; };   // vstenv: a Windows plugin, to get through VST Environment; standIn: what plays in place of a sampled instrument that is not here

    bool have (const Library::Plugin& p)
    {
        const auto key = p.format + "|" + p.name + "|" + p.id;
        if (auto it = haveCache.find (key); it != haveCache.end()) return it->second;
        bool yes = false;
        if (p.format == SamplerPluginFormat::getFormatName())
        {
            // The instrument itself: one like it that would stand in is not having it, and the player is told which library it is from
            String standIn;
            const auto f = SfzSynth::find (ctx.settingsFolder, p.name, p.id, &standIn);
            yes = f != File() && standIn.isEmpty();
            standInCache[key] = f != File() ? standIn : String();
        }
        else if (ctx.host != nullptr)
        {
            bool known = false;
            for (auto* f : ctx.host->getFormatManager().getFormats()) known |= f->getName() == p.format;
            if (! known) yes = true;              // a built-in: the General MIDI player, a MIDI effect
            else
            {
                // As opening the sound will judge it: the plugin itself, or the same one as this computer has it
                PluginDescription d;
                d.name = p.name; d.pluginFormatName = p.format; d.manufacturerName = p.maker; d.fileOrIdentifier = p.id;
                SoundFiles::applyStableId (d, p.stableId);
                yes = SoundFiles::findPlugin (d, ctx.settingsFolder, *ctx.host);
            }
        }
        haveCache[key] = yes;
        return yes;
    }

    Array<Need> needsOf (const Library::Entry& e)
    {
        Array<Need> needs;
        for (const auto& p : e.plugins)
        {
            Need n;
            n.plugin = p;
            n.have = have (p);
            if (! n.have)
            {
                n.package = PluginInstall::packageFor (p.name, p.maker);
                n.site = PluginInstall::siteFor (p.name, p.maker);
                if (p.format == SamplerPluginFormat::getFormatName())
                {
                    /* Its sharer's address for the library; a StageRig Sounds pack's is known; one from before
                       libraries were named is taken for a pack's, as it always was. */
                    n.standIn = standInCache[p.format + "|" + p.name + "|" + p.id];
                    n.site = p.source.isNotEmpty() ? p.source
                           : p.library.isEmpty() || Library::isSoundsPack (p.library) ? String ("https://github.com/dguedry/stagerig-sounds") : String();
                }
                // A Windows plugin with no Linux package: VST Environment installs it from its maker's installer
                if (p.bridged && n.package.isEmpty()) { n.vstenv = true; n.site = {}; }
            }
            needs.add (n);
        }
        return needs;
    }

    const Library::Entry* chosen() const
    {
        const int row = list.getSelectedRow();
        return row >= 0 && row < shown.size() ? &shown.getReference (row) : nullptr;
    }

    void filter()
    {
        const auto q = search.getText().trim().toLowerCase();
        const auto kind = kinds.getSelectedId() > 1 ? kinds.getText() : String();
        shown.clear();
        for (const auto& e : all)
        {
            if (kind.isNotEmpty() && e.kind != kind) continue;
            if (q.isNotEmpty())
            {
                String hay = e.name + " " + e.kind + " " + e.about + " " + e.uploaderName;
                for (const auto& p : e.plugins) hay << " " << p.name << " " << p.maker << " " << p.library;
                if (! hay.toLowerCase().contains (q)) continue;
            }
            shown.add (e);
        }
        list.updateContent();
        list.deselectAllRows();
        list.repaint();
        updateButtons();
    }

    void updateButtons()
    {
        auto* e = chosen();
        const bool can = e != nullptr && ! busy;
        useBtn.setEnabled (can && ctx.openIntoProgram != nullptr);
        keepBtn.setEnabled (can);
        const bool in = ctx.library != nullptr && ctx.library->isSignedIn();
        const bool mine = e != nullptr && e->mine && in;
        reportBtn.setEnabled (can && in);
        reportBtn.setVisible (! mine);
        removeBtn.setEnabled (can);
        updateBtn.setEnabled (can && ctx.writeProgramAsSound != nullptr);
        if (mine != updateBtn.isVisible())
        {
            updateBtn.setVisible (mine);
            removeBtn.setVisible (mine);
            resized();
        }
        const bool hadInstall = installBtn.isVisible();
        installBtn.setVisible (false);
        if (e != nullptr)
        {
            StringArray packages, sites;
            bool vstenv = false;
            for (const auto& n : needsOf (*e))
                if (! n.have) { if (n.package.isNotEmpty()) packages.addIfNotAlreadyThere (n.package); else if (n.site.isNotEmpty()) sites.addIfNotAlreadyThere (n.site); else if (n.vstenv) vstenv = true; }
            if (! packages.isEmpty())
            {
                installBtn.setButtonText ("Install what it needs  (" + String (packages.size()) + (packages.size() == 1 ? " package)" : " packages)"));
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy && ! PluginInstall::installCommand (packages).isEmpty());
            }
            else if (! sites.isEmpty())
            {
                installBtn.setButtonText ("Get what it needs from its maker...");
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy);
            }
            else if (vstenv)
            {
                installBtn.setButtonText (PluginInstall::vstenvInstalled() ? "Get it through VST Environment..." : "Install VST Environment for it...");
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy);
            }
        }
        if (hadInstall != installBtn.isVisible()) resized();
        signBtn.setButtonText (in ? "Sign out  (" + ctx.library->signedInName() + ")" : String ("Sign in to share..."));
        signBtn.setEnabled (! busy && Library::isConfigured());
        // The program may have been filled since the window opened (Use does that): writeProgramAsSound says if it is empty
        shareBtn.setEnabled (! busy && in && ctx.writeProgramAsSound != nullptr);
        shareFileBtn.setEnabled (! busy && in);
        refreshBtn.setEnabled (! busy && Library::isConfigured());
    }

    //==============================================================================
    // The list
    int getNumRows() override { return shown.size(); }

    void paintListBoxItem (int row, Graphics& g, int w, int h, bool isSelected) override
    {
        if (row < 0 || row >= shown.size()) return;
        const auto& e = shown.getReference (row);
        g.fillAll (isSelected ? selected : (row % 2 == 0 ? bgRow : bgPanel));
        auto r = Rectangle<int> (0, 0, w, h).reduced (10, 6);
        g.setColour (text);
        g.setFont (Font (FontOptions (15.0f, Font::bold)));
        auto line = r.removeFromTop (20);
        String right = e.uploaderName.isNotEmpty() ? (e.mine ? "shared by you" : "shared by " + e.uploaderName) : String();
        if (e.downloads > 0) right << (right.isNotEmpty() ? "   " : "") << e.downloads << (e.downloads == 1 ? " download" : " downloads");
        if (e.stars > 0) right << (right.isNotEmpty() ? "   " : "") << e.stars << (e.stars == 1 ? " star" : " stars") << (e.starred ? " (yours among them)" : "");
        g.setFont (Font (FontOptions (13.0f)));
        g.setColour (textDim);
        g.drawText (right, line.removeFromRight (jmin (300, w / 2)), Justification::centredRight, true);
        g.setColour (text);
        g.setFont (Font (FontOptions (15.0f, Font::bold)));
        g.drawText (e.name, line.removeFromLeft (GlyphArrangement::getStringWidthInt (g.getCurrentFont(), e.name + "   ")), Justification::centredLeft, true);
        g.setColour (textDim);
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (e.kind, line, Justification::centredLeft, true);

        g.setColour (text.withAlpha (0.85f));
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (e.about, r.removeFromTop (18), Justification::centredLeft, true);

        // What it plays through, the missing ones named, and only those in amber
        g.setFont (Font (FontOptions (12.0f)));
        auto plays = r.removeFromTop (16);
        const auto needs = needsOf (e);
        if (needs.isEmpty())
        {
            g.setColour (textDim);
            g.drawText ("Plays with StageRig's own instruments: nothing to install", plays, Justification::centredLeft, true);
        }
        else
        {
            auto piece = [&] (const String& text, Colour colour)
            {
                if (plays.getWidth() <= 0) return;
                const int w = jmin (plays.getWidth(), GlyphArrangement::getStringWidthInt (g.getCurrentFont(), text));
                g.setColour (colour);
                g.drawText (text, plays.removeFromLeft (w), Justification::centredLeft, true);
            };
            piece ("Plays through ", textDim);
            for (int i = 0; i < needs.size(); ++i)
            {
                const auto& n = needs.getReference (i);
                const bool sampled = n.plugin.format == SamplerPluginFormat::getFormatName();
                const auto from = sampled && n.plugin.library.isNotEmpty() ? "from the library " + n.plugin.library.quoted() + ": " : String();
                piece (n.plugin.name + (n.have ? String() : n.vstenv ? " (a Windows plugin: not installed)"
                                                  : n.standIn.isNotEmpty() ? " (" + from + "not here, " + n.standIn.upToFirstOccurrenceOf (" (", false, false) + " will play instead)"
                                                                           : " (" + from + "not installed)"), n.have ? textDim : amber);
                if (i + 1 < needs.size()) piece (", ", textDim);
            }
        }
    }

    void selectedRowsChanged (int) override { updateButtons(); }
    void listBoxItemDoubleClicked (int, const MouseEvent&) override { if (useBtn.isEnabled()) useSelected (true); }
    void textEditorTextChanged (TextEditor&) override { filter(); }

    //==============================================================================
    // Doing things with the chosen sound
    File communityFolder() const { return SoundFiles::mySoundsFolder (ctx.settingsFolder).getChildFile ("Community"); }

    void useSelected (bool open)
    {
        auto* e = chosen();
        if (e == nullptr || ctx.library == nullptr) return;
        const auto entry = *e;
        const auto dest = communityFolder().getChildFile (File::createLegalFileName (entry.name) + SoundFiles::extension);
        busy = true;
        updateButtons();
        status.setText ("Fetching " + entry.name + "...", dontSendNotification);
        ctx.library->download (entry, dest, [self = SafePointer<LibraryComponent> (this), entry, dest, open] (Result r)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.failed()) { self->status.setText ("Could not fetch " + entry.name + ": " + r.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
            if (open && self->ctx.openIntoProgram != nullptr)
            {
                self->status.setText (entry.name + " is in the sound. It is also under Ready sound > " + entry.kind + " from now on.", dontSendNotification);
                self->ctx.openIntoProgram (dest);
            }
            else
                self->status.setText ("Kept " + entry.name + ": it is under Ready sound > " + entry.kind + " from now on.", dontSendNotification);
            for (auto& x : self->all) if (x.id == entry.id) ++x.downloads;
            self->filter();
        });
    }

    void installMissing()
    {
        auto* e = chosen();
        if (e == nullptr || ctx.host == nullptr) return;
        StringArray packages, formats, sites, names;
        bool vstenv = false;
        for (const auto& n : needsOf (*e))
        {
            if (n.have) continue;
            if (n.package.isNotEmpty()) { packages.addIfNotAlreadyThere (n.package); formats.addIfNotAlreadyThere (n.plugin.format); names.addIfNotAlreadyThere (n.plugin.name); }
            else if (n.site.isNotEmpty()) sites.addIfNotAlreadyThere (n.site);
            else if (n.vstenv) vstenv = true;
        }
        if (packages.isEmpty() && sites.isEmpty() && vstenv)
        {
            openOrInstallVstenv ([self = SafePointer<LibraryComponent> (this)] (const String& s) { if (self != nullptr) self->status.setText (s, dontSendNotification); });
            return;
        }
        if (packages.isEmpty())
        {
            for (const auto& s : sites) URL (s).launchInDefaultBrowser();
            StringArray libraries;
            for (const auto& n : needsOf (*e))
                if (! n.have && n.plugin.format == SamplerPluginFormat::getFormatName() && n.plugin.library.isNotEmpty() && ! Library::isSoundsPack (n.plugin.library))
                    libraries.addIfNotAlreadyThere (n.plugin.library.quoted());
            status.setText (libraries.isEmpty() ? String ("Its maker's page is open in your browser. Install from there, then press Scan in Plugins... and come back.")
                                                : "The page for " + libraries.joinIntoString (", ") + " is open in your browser. Download the library, then Options > Sounds and plugins > Add a .zip file... (or Add a folder...) and come back.",
                            dontSendNotification);
            haveCache.clear();
            standInCache.clear();
            return;
        }
        busy = true;
        updateButtons();
        status.setText ("Installing " + names.joinIntoString (", ") + " -- the system asks for your password, then StageRig looks for the new plugins...", dontSendNotification);
        PluginInstall::installAndScan (*ctx.host, packages, formats, [self = SafePointer<LibraryComponent> (this), names] (bool ok, String output)
        {
            if (self == nullptr) return;
            self->busy = false;
            self->haveCache.clear();
            self->standInCache.clear();
            self->list.repaint();
            self->updateButtons();
            self->status.setText (ok ? "Installed " + names.joinIntoString (", ") + ". The sound will play."
                                     : "Not installed: " + output.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 160), dontSendNotification);
        });
    }

    /** A scan ended (this window's, or Plugins...'s): what is installed may have changed. */
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (ctx.host != nullptr && ! ctx.host->getScanner().isScanning()) { haveCache.clear(); list.repaint(); updateButtons(); }
    }

    void reportSelected()
    {
        auto* e = chosen();
        if (e == nullptr || ctx.library == nullptr) return;
        const auto entry = *e;
        auto* w = new AlertWindow ("Report " + entry.name, "What is wrong with it? The library's keepers read these and take down what should not be here.", MessageBoxIconType::NoIcon);
        w->addTextEditor ("reason", {});
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton ("Send", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, entry] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            const auto reason = w->getTextEditorContents ("reason").trim();
            if (r != 1 || reason.isEmpty() || self == nullptr) return;
            self->ctx.library->report (entry.id, reason, [self] (Result res)
            {
                if (self != nullptr) self->status.setText (res.wasOk() ? "Thank you: reported." : res.getErrorMessage(), dontSendNotification);
            });
        }), false);
    }

    //==============================================================================
    // Signing in and sharing
    void signInOrOut()
    {
        if (ctx.library == nullptr) return;
        if (ctx.library->isSignedIn())
        {
            ctx.library->signOut();
            refresh ("Signed out.");        // which sounds are yours and starred is known only signed in
            return;
        }
        busy = true;
        updateButtons();
        status.setText ("Asking the library how to sign in...", dontSendNotification);
        ctx.library->signInWays ([self = SafePointer<LibraryComponent> (this)] (bool, bool email)
        {
            if (self == nullptr) return;
            if (! email || Library::usingEmulator()) { self->signInWithGoogle(); return; }
            self->busy = false;
            self->status.setText ({}, dontSendNotification);
            self->updateButtons();
            auto* w = new AlertWindow ("Sign in to share", "With your Google account, in your browser; or with a code the library sends to your email, "
                                                           "for which no account is needed. Either way the library keeps only your first name.", MessageBoxIconType::NoIcon);
            w->addButton ("Google", 1, KeyPress (KeyPress::returnKey));
            w->addButton ("A code by email...", 2);
            w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([self, w] (int r)
            {
                std::unique_ptr<AlertWindow> owned (w);
                if (self == nullptr) return;
                if (r == 1) self->signInWithGoogle();
                else if (r == 2) self->signInByEmail();
            }), false);
        });
    }

    void signInWithGoogle()
    {
        busy = true;
        updateButtons();
        status.setText (Library::usingEmulator() ? "Signing in to the test library..." : "Your browser is opening Google's sign-in page. Choose an account there and come back.", dontSendNotification);
        ctx.library->signIn ([self = SafePointer<LibraryComponent> (this)] (Result r)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.wasOk()) self->refresh ("Signed in as " + self->ctx.library->signedInName() + ". You can share now.");   // the list, now with which sounds are yours
            else { self->status.setText (r.getErrorMessage(), dontSendNotification); self->updateButtons(); }
        });
    }

    /** The address and, the first time, a name; then the six digits from the mail. */
    void signInByEmail (const String& address = {}, const String& name = {})
    {
        auto* w = new AlertWindow ("Sign in with a code by email", "The library mails you six digits; type them here. The address is used to send the mail and not kept: "
                                                                    "you are known by your first name and an initial, nothing else.", MessageBoxIconType::NoIcon);
        w->addTextEditor ("email", address, "Your email address");
        w->addTextEditor ("name", name, "Your name  (the first time only; a first name and an initial is all the library shows)");
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton ("Send the code", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (self == nullptr || r != 1) return;
            const auto email = w->getTextEditorContents ("email").trim(), who = w->getTextEditorContents ("name").trim();
            if (! email.contains ("@") || email.length() < 5) { self->signInByEmail (email, who); return; }
            self->busy = true;
            self->updateButtons();
            self->status.setText ("Sending the code to " + email + "...", dontSendNotification);
            self->ctx.library->emailStart (email, who, [self, email, who] (Result res, String requestId, int minutes, String)
            {
                if (self == nullptr) return;
                self->busy = false;
                self->updateButtons();
                if (res.failed()) { self->status.setText (res.getErrorMessage(), dontSendNotification); return; }
                self->status.setText ("The code is on its way to " + email + ".", dontSendNotification);
                self->askForCode (requestId, minutes, email, who);
            });
        }), false);
    }

    void askForCode (const String& requestId, int minutes, const String& email, const String& name, const String& problem = {})
    {
        auto* w = new AlertWindow ("The code from the mail", (problem.isNotEmpty() ? problem + "\n\n" : String())
                                   + "Six digits, sent to " + email + ", good for " + String (minutes) + " minutes. Not there? Look in the spam folder.", MessageBoxIconType::NoIcon);
        w->addTextEditor ("code", {}, "The code");
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton ("Sign in", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Send it again", 2);
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, requestId, minutes, email, name] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (self == nullptr || r == 0) return;
            if (r == 2) { self->signInByEmail (email, name); return; }
            const auto code = w->getTextEditorContents ("code").removeCharacters (" ");
            if (code.length() != 6 || ! code.containsOnly ("0123456789")) { self->askForCode (requestId, minutes, email, name, "That is not six digits."); return; }
            self->busy = true;
            self->updateButtons();
            self->status.setText ("Signing in...", dontSendNotification);
            self->ctx.library->emailFinish (requestId, code, [self, requestId, minutes, email, name] (Result res)
            {
                if (self == nullptr) return;
                self->busy = false;
                if (res.wasOk()) { self->refresh ("Signed in as " + self->ctx.library->signedInName() + ". You can share now."); return; }
                self->updateButtons();
                self->status.setText (res.getErrorMessage(), dontSendNotification);
                self->askForCode (requestId, minutes, email, name, res.getErrorMessage());
            });
        }), false);
    }

    void shareProgram()
    {
        if (ctx.writeProgramAsSound == nullptr) return;
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-share-" + String (Time::currentTimeMillis()) + SoundFiles::extension);
        String error;
        if (! ctx.writeProgramAsSound (tmp, error)) { status.setText (error, dontSendNotification); return; }
        shareDialog (tmp, true);
    }

    /** The program you are on, in place of the chosen sound of yours. */
    void replaceProgram()
    {
        auto* e = chosen();
        if (ctx.writeProgramAsSound == nullptr || e == nullptr || ! e->mine) return;
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-share-" + String (Time::currentTimeMillis()) + SoundFiles::extension);
        String error;
        if (! ctx.writeProgramAsSound (tmp, error)) { status.setText (error, dontSendNotification); return; }
        shareDialog (tmp, true, *e);
    }

    void removeSelected()
    {
        auto* e = chosen();
        if (e == nullptr || ! e->mine || ctx.library == nullptr) return;
        const auto entry = *e;
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Remove " + entry.name + " from the library?",
                                      "It leaves the library for everyone. Players who fetched it keep their copy, and so do you, under My sounds, if you kept one.",
                                      "Remove", "Cancel", this, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), entry] (int result)
        {
            if (result != 1 || self == nullptr) return;
            self->busy = true;
            self->updateButtons();
            self->status.setText ("Removing " + entry.name + "...", dontSendNotification);
            self->ctx.library->remove (entry.id, [self, entry] (Result res)
            {
                if (self == nullptr) return;
                self->busy = false;
                if (res.failed()) { self->status.setText ("Not removed: " + res.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
                self->refresh (entry.name + " is out of the library.");
            });
        }));
    }

    void shareFile()
    {
        chooser = std::make_unique<FileChooser> ("A StageRig sound to share", SoundFiles::mySoundsFolder (ctx.settingsFolder), String ("*") + SoundFiles::extension);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [self = SafePointer<LibraryComponent> (this)] (const FileChooser& fc)
        {
            if (self != nullptr && fc.getResult().existsAsFile()) self->shareDialog (fc.getResult(), false);
        });
    }

    /** The share form; with `existing`, the sound of yours it replaces (its name,
        kind and sentence offered, to keep or change). */
    void shareDialog (const File& file, bool deleteAfter, std::optional<Library::Entry> existing = std::nullopt)
    {
        Result r = Result::ok();
        auto entry = Library::describe (file, r);
        if (r.failed()) { status.setText (r.getErrorMessage(), dontSendNotification); if (deleteAfter) file.deleteFile(); return; }
        if (existing)
        {
            entry.id = existing->id;
            entry.name = existing->name;
            entry.kind = existing->kind;
            entry.about = existing->about;
        }
        if (entry.name.isEmpty()) entry.name = file.getFileNameWithoutExtension();
        if (! SfzSynth::categories().contains (entry.kind)) entry.kind = SfzSynth::categoryOf (entry.name);
        /* Each sampled instrument: which library it is from, and its place in it,
           so another computer finds the same one. The recordings do not travel
           with a sound, and for a library that is not a StageRig Sounds pack
           the sharer can say where players get it. */
        StringArray ownLibraries;
        {
            const auto instruments = SfzSynth::installedInstruments (ctx.settingsFolder);
            const auto program = JSON::parse (file.loadFileAsString()).getProperty ("program", var());
            for (auto& p : entry.plugins)
            {
                if (p.format != SamplerPluginFormat::getFormatName()) continue;
                // The file the sound names, as written in it; failing that, the instrument of that name here
                File named;
                if (auto* slots = program.getProperty ("slots", var()).getArray())
                    for (const auto& sv : *slots)
                        if (const auto sd = SlotDef::fromVar (sv); sd.kind == SlotDef::Kind::plugin && sd.plugin.name == p.name && sd.plugin.pluginFormatName == p.format)
                        {
                            named = File::isAbsolutePath (sd.plugin.fileOrIdentifier) ? File (sd.plugin.fileOrIdentifier) : file.getParentDirectory().getChildFile (sd.plugin.fileOrIdentifier);
                            break;
                        }
                const SfzSynth::Instrument* found = nullptr;
                for (const auto& i : instruments) if (i.file == named) { found = &i; break; }
                if (found == nullptr) for (const auto& i : instruments) if (i.name.equalsIgnoreCase (p.name)) { found = &i; break; }
                if (found == nullptr) continue;
                p.library = found->library;
                p.id = SfzSynth::placeOf (*found);
                if (! Library::isSoundsPack (p.library))
                {
                    p.source = ctx.library->sourceFor (p.library);
                    ownLibraries.addIfNotAlreadyThere (p.library);
                }
            }
        }
        String plays;
        for (const auto& p : entry.plugins) { if (plays.isNotEmpty()) plays << ", "; plays << p.name; }

        auto* w = new AlertWindow (existing ? "Update " + entry.name : "Share " + entry.name,
                                   (existing ? "The sound you are on takes the place of " + entry.name + " in the library, for everyone; its stars and downloads stay. They can play it"
                                             : "Every player with StageRig will see it and can play it")
                                   + (plays.isNotEmpty() ? " once they have " + plays + "." : ".")
                                   + "\n\nIts settings go with it; nothing about you does but your first name."
                                   + (ownLibraries.isEmpty() ? String()
                                        : String ("\n\nIt plays recordings from ") + (ownLibraries.size() == 1 ? "the sample library " : "the sample libraries ") + ownLibraries.joinIntoString (", ")
                                          + ". The recordings are not shared, only the sound: other players need the library too. Say where they can get it, and they are sent there."),
                                   MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", entry.name, "Name");
        w->addComboBox ("kind", SfzSynth::categories(), "Kind of sound");
        w->getComboBoxComponent ("kind")->setSelectedId (SfzSynth::categories().indexOf (entry.kind) + 1, dontSendNotification);
        w->addTextEditor ("about", entry.about, "A sentence about it  (what it is for, how to play it)");
        for (int i = 0; i < ownLibraries.size(); ++i)
        {
            w->addTextEditor ("source" + String (i), ctx.library->sourceFor (ownLibraries[i]), "Where to get " + ownLibraries[i] + "  (its web page; leave empty if you do not know)");
            w->getTextEditor ("source" + String (i))->setTextToShowWhenEmpty ("https://...", textDim);
        }
        auto* tick = new ToggleButton ("I made this sound, and I give it to everyone: public domain (CC0), no conditions.");
        tick->setName ({});              // or the window writes the same words above it, as the component's label
        tick->setSize (520, 24);
        w->addCustomComponent (tick);
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (existing ? "Update" : "Share", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, tick, entry, file, deleteAfter, ownLibraries] (int result) mutable
        {
            std::unique_ptr<AlertWindow> owned (w);
            std::unique_ptr<ToggleButton> ownedTick (tick);
            if (self == nullptr) { if (deleteAfter) file.deleteFile(); return; }
            if (result != 1) { if (deleteAfter) file.deleteFile(); return; }
            if (! tick->getToggleState())
            {
                self->status.setText ("Not shared: the library takes only sounds given to everyone (tick the box).", dontSendNotification);
                if (deleteAfter) file.deleteFile();
                return;
            }
            entry.name = w->getTextEditorContents ("name").trim().substring (0, 60);
            entry.kind = w->getComboBoxComponent ("kind")->getText();
            entry.about = w->getTextEditorContents ("about").trim().substring (0, 300);
            if (entry.name.isEmpty()) { self->status.setText ("Not shared: it needs a name.", dontSendNotification); if (deleteAfter) file.deleteFile(); return; }
            for (int i = 0; i < ownLibraries.size(); ++i)
            {
                const auto typed = w->getTextEditorContents ("source" + String (i)).trim();
                const auto address = Library::tidyAddress (typed);
                if (typed.isNotEmpty() && address.isEmpty())
                {
                    self->status.setText ("Not shared: \"" + typed + "\" is not a web address. Give the page for " + ownLibraries[i] + " as https://..., or leave it empty.", dontSendNotification);
                    if (deleteAfter) file.deleteFile();
                    return;
                }
                self->ctx.library->rememberSource (ownLibraries[i], address);
                for (auto& p : entry.plugins) if (p.library == ownLibraries[i]) p.source = address;
            }
            self->busy = true;
            self->updateButtons();
            const bool replacing = entry.id.isNotEmpty();
            self->status.setText ((replacing ? "Updating " : "Sharing ") + entry.name + "...", dontSendNotification);
            auto finished = [self, entry, file, deleteAfter, replacing] (Result res)
            {
                if (deleteAfter) file.deleteFile();
                if (self == nullptr) return;
                self->busy = false;
                if (res.failed()) { self->status.setText ((replacing ? "Not updated: " : "Not shared: ") + res.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
                self->refresh (replacing ? "Updated: " + entry.name + " in the library is now this sound."
                                         : "Shared. Thank you: " + entry.name + " is in the library for everyone.");
            };
            if (replacing) self->ctx.library->replace (file, entry, finished);
            else self->ctx.library->share (file, entry, [finished] (Result res, String) { finished (res); });
        }), false);
    }

    //==============================================================================
    LibraryWindow::Context ctx;
    Array<Library::Entry> all, shown;
    std::map<String, bool> haveCache;
    std::map<String, String> standInCache;      // a sampled instrument that is not here: what would play in its place, or empty
    bool busy = false;

    Label title, status;
    TextEditor search;
    ComboBox kinds;
    TextButton refreshBtn { "Refresh" }, useBtn { "Use" }, keepBtn { "Keep for later" }, installBtn, reportBtn { "Report..." },
               updateBtn { "Update with this sound..." }, removeBtn { "Remove it..." },
               signBtn, shareBtn { "Share this sound..." }, shareFileBtn { "Share a sound file..." };
    ListBox list;
    std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
class LibraryDocumentWindow : public DocumentWindow
{
public:
    explicit LibraryDocumentWindow (const LibraryWindow::Context& ctx) : DocumentWindow ("Community library", bgDark, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (new LibraryComponent (ctx), true);
        setResizable (true, false);
        centreWithSize (1080, 640);
        setVisible (true);
    }
    void closeButtonPressed() override { LibraryWindow::close(); }
    LibraryComponent* content() { return dynamic_cast<LibraryComponent*> (getContentComponent()); }
};

static std::unique_ptr<LibraryDocumentWindow> libraryWindow;

void LibraryWindow::show (const Context& ctx)
{
    if (libraryWindow == nullptr) libraryWindow = std::make_unique<LibraryDocumentWindow> (ctx);
    else if (auto* c = libraryWindow->content()) c->setContext (ctx);
    libraryWindow->setVisible (true);
    libraryWindow->toFront (true);
}

void LibraryWindow::close() { libraryWindow.reset(); }

} // namespace perf

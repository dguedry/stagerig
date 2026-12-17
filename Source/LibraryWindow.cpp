#include "LibraryWindow.h"
#include "MidiFx.h"
#include "OpenOutside.h"
#include "PluginHost.h"
#include "PluginInstall.h"
#include "SamplerPluginFormat.h"
#include "SfzSynth.h"
#include "SongFiles.h"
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
/** The notes under the chosen sound: what players wrote about it, the one
    answer its sharer may give each, and a box to write one. */
class NotesPanel : public Component
{
public:
    std::function<void (const String& text)> onPost;
    std::function<void (const Library::Note&)> onAnswer, onReport;
    std::function<void (const String& noteId, bool isAnswer)> onRemove;

    NotesPanel()
    {
        titleLabel.setFont (Font (FontOptions (14.0f, Font::bold)));
        titleLabel.setColour (Label::textColourId, heading);
        addAndMakeVisible (titleLabel);
        messageLabel.setColour (Label::textColourId, textDim);
        messageLabel.setJustificationType (Justification::topLeft);
        messageLabel.setFont (Font (FontOptions (13.0f)));
        addAndMakeVisible (messageLabel);
        view.setViewedComponent (&holder, false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
        box.setInputRestrictions (500);
        box.onReturnKey = [this] { post(); };
        box.onTextChange = [this] { postBtn.setEnabled (canWrite && box.getText().trim().isNotEmpty()); };
        addAndMakeVisible (box);
        postBtn.onClick = [this] { post(); };
        postBtn.setTooltip ("Everyone who looks at this sees your note, with your first name");
        addAndMakeVisible (postBtn);
        clear ("Pick one to read what players say about it.");
    }

    /** Nothing chosen, or still asking: a sentence in place of the notes. */
    void clear (const String& message, const String& title = "Notes")
    {
        items.clear();
        titleLabel.setText (title, dontSendNotification);
        messageLabel.setText (message, dontSendNotification);
        messageLabel.setVisible (true);
        canWrite = false;
        setBox ({});
        resized();
    }

    void show (const String& soundName, const Array<Library::Note>& notes, bool canAnswer, bool signedIn, bool mineToAnswer)
    {
        items.clear();
        titleLabel.setText ("Notes on " + soundName, dontSendNotification);
        for (const auto& n : notes)
        {
            auto* item = items.add (new Item (*this, n, canAnswer, signedIn));
            holder.addAndMakeVisible (item);
        }
        messageLabel.setText (mineToAnswer ? "No notes yet. When a player writes one, you can answer it here."
                                           : "No notes yet. Played it? Say how it went: what it suits, what it wants.", dontSendNotification);
        messageLabel.setVisible (notes.isEmpty());
        canWrite = signedIn;
        setBox (signedIn ? "Write a note: how it plays, what it wants" : "Sign in to write a note");
        resized();
        view.setViewPosition (0, jmax (0, holder.getHeight() - view.getHeight()));     // the newest are at the bottom
    }

    void resized() override
    {
        auto r = getLocalBounds();
        titleLabel.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        auto write = r.removeFromBottom (26);
        postBtn.setBounds (write.removeFromRight (60));
        write.removeFromRight (6);
        box.setBounds (write);
        r.removeFromBottom (6);
        view.setBounds (r);
        messageLabel.setBounds (r.reduced (2, 6));
        const int w = jmax (80, r.getWidth() - view.getScrollBarThickness() - 2);
        int y = 0;
        for (auto* item : items)
        {
            const int h = item->layout (w);
            item->setBounds (0, y, w, h);
            y += h + 6;
        }
        holder.setSize (w, jmax (0, y - 6));
    }

    void paint (Graphics&) override {}

private:
    struct Item : public Component
    {
        Item (NotesPanel& o, const Library::Note& n, bool canAnswer, bool signedIn) : owner (o), note (n)
        {
            auto small = [this] (TextButton& b, bool wanted, std::function<void()> click)
            {
                b.setVisible (wanted);
                addChildComponent (b);
                b.setVisible (wanted);
                b.onClick = std::move (click);
            };
            small (answerBtn, canAnswer && note.answerId.isEmpty() && ! note.mine, [this] { if (owner.onAnswer) owner.onAnswer (note); });
            small (removeBtn, note.mine, [this] { if (owner.onRemove) owner.onRemove (note.id, false); });
            small (reportBtn, signedIn && ! note.mine, [this] { if (owner.onReport) owner.onReport (note); });
            small (removeAnswerBtn, note.answerId.isNotEmpty() && note.answerMine, [this] { if (owner.onRemove) owner.onRemove (note.answerId, true); });
            answerBtn.setTooltip ("You shared this: one answer to each note is yours to give");
            reportBtn.setTooltip ("Tell the library's keepers about a note that should not be here");
        }

        static AttributedString words (const String& who, const String& when, const String& what)
        {
            AttributedString s;
            s.setWordWrap (AttributedString::byWord);
            s.append (who, Font (FontOptions (13.0f, Font::bold)), text);
            if (when.isNotEmpty()) s.append ("   " + when, Font (FontOptions (12.0f)), textDim);
            s.append ("\n" + what, Font (FontOptions (13.0f)), text.withAlpha (0.9f));
            return s;
        }

        int layout (int width)
        {
            const float inner = (float) jmax (40, width - 16);
            body = words (note.name + (note.bySharer ? " (who shared it)" : ""), note.createdAt.toMilliseconds() > 0 ? note.createdAt.formatted ("%e %b %Y").trim() : String(), note.text);
            TextLayout a; a.createLayout (body, inner);
            bodyHeight = roundToInt (a.getHeight()) + 2;
            answerHeight = 0;
            if (note.answerId.isNotEmpty())
            {
                answer = words (note.answerName + ", who shared it", {}, note.answer);
                TextLayout b; b.createLayout (answer, inner - 14.0f);
                answerHeight = roundToInt (b.getHeight()) + 6;
            }
            const bool buttons = answerBtn.isVisible() || removeBtn.isVisible() || reportBtn.isVisible() || removeAnswerBtn.isVisible();
            const int h = 6 + bodyHeight + answerHeight + (buttons ? 24 : 0) + 6;
            auto row = Rectangle<int> (8, h - 26, width - 16, 20);
            for (auto* b : { &answerBtn, &removeBtn, &removeAnswerBtn, &reportBtn })
                if (b->isVisible()) { b->setBounds (row.removeFromLeft (b == &removeAnswerBtn ? 120 : 70)); row.removeFromLeft (6); }
            return h;
        }

        void paint (Graphics& g) override
        {
            g.setColour (bgRow);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            auto r = getLocalBounds().reduced (8, 6).toFloat();
            body.draw (g, r.removeFromTop ((float) bodyHeight));
            if (answerHeight > 0)
            {
                auto a = r.removeFromTop ((float) answerHeight).withTrimmedTop (4.0f);
                g.setColour (accentDim);
                g.fillRect (a.removeFromLeft (3.0f));
                a.removeFromLeft (11.0f);
                answer.draw (g, a);
            }
        }

        NotesPanel& owner;
        Library::Note note;
        AttributedString body, answer;
        int bodyHeight = 0, answerHeight = 0;
        TextButton answerBtn { "Answer..." }, removeBtn { "Remove" }, reportBtn { "Report..." }, removeAnswerBtn { "Remove answer" };
    };

    void setBox (const String& hint)
    {
        box.setText ({}, dontSendNotification);
        box.setTextToShowWhenEmpty (hint, textDim);
        box.setEnabled (canWrite);
        postBtn.setEnabled (false);
        box.repaint();
    }

    void post()
    {
        const auto words = box.getText().trim();
        if (! canWrite || words.isEmpty() || ! onPost) return;
        postBtn.setEnabled (false);
        onPost (words);
    }

    Label titleLabel, messageLabel;
    Viewport view;
    Component holder;
    OwnedArray<Item> items;
    TextEditor box;
    TextButton postBtn { "Post" };
    bool canWrite = false;
};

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
        updateBtn.setVisible (false);      // until a sound of yours is chosen
        removeBtn.setVisible (false);

        status.setColour (Label::textColourId, textDim);
        status.setJustificationType (Justification::centredLeft);
        addAndMakeVisible (status);

        addAndMakeVisible (notesPanel);
        notesPanel.onPost = [this] (const String& words) { writeNote (words, {}); };
        notesPanel.onAnswer = [this] (const Library::Note& n) { askFor ("Answer " + n.name, n.text.quoted() + "\n\nYour answer shows under the note, for everyone. One answer to a note.", "Answer", [this, id = n.id] (const String& words) { writeNote (words, id); }); };
        notesPanel.onReport = [this] (const Library::Note& n)
        {
            askFor ("Report this note", n.text.quoted() + "\n\nWhat is wrong with it? The library's keepers read these and take down what should not be here.", "Send", [this, id = n.id] (const String& reason)
            {
                ctx.library->reportNote (id, reason, [self = SafePointer<LibraryComponent> (this)] (Result res)
                {
                    if (self != nullptr) self->status.setText (res.wasOk() ? "Thank you: reported." : res.getErrorMessage(), dontSendNotification);
                });
            });
        };
        notesPanel.onRemove = [this] (const String& noteId, bool isAnswer)
        {
            ctx.library->removeNote (noteId, [self = SafePointer<LibraryComponent> (this), isAnswer] (Result res)
            {
                if (self == nullptr) return;
                self->status.setText (res.wasOk() ? String (isAnswer ? "Your answer is removed." : "Your note is removed.") : res.getErrorMessage(), dontSendNotification);
                self->loadNotes (true);
            });
        };

        if (ctx.host != nullptr) ctx.host->getScanner().addChangeListener (this);
        setContext (ctx);
        setSize (1280, 640);
    }

    // Sounds, or sets of effects: the same window, worded for the one it was opened for
    bool fx() const               { return ctx.effects; }
    bool song() const             { return ctx.songs; }
    Library::What what() const    { return song() ? Library::What::songs : fx() ? Library::What::effects : Library::What::sounds; }
    /** Of three wordings, the one for what the window shows. */
    String say (const char* forSounds, const char* forEffects, const char* forSongs) const { return song() ? forSongs : fx() ? forEffects : forSounds; }
    String one() const            { return say ("sound", "set of effects", "song"); }
    String ext() const            { return song() ? String (SongFiles::extension) : fx() ? String (EffectChains::extension) : String (SoundFiles::extension); }
    StringArray kindList() const  { return song() ? Library::songKinds() : fx() ? EffectChains::kinds() : SfzSynth::categories(); }
    String menuPlace() const      { return say ("Ready sound", "Add effect > Ready effects", "Share... > Open a song file..."); }
    File myFolder() const         { return song() ? ctx.settingsFolder.getChildFile ("Songs") : fx() ? EffectChains::myEffectsFolder (ctx.settingsFolder) : SoundFiles::mySoundsFolder (ctx.settingsFolder); }

    void applyMode()
    {
        kinds.clear (dontSendNotification);
        kinds.addItem ("All kinds", 1);
        int id = 2;
        for (const auto& k : kindList()) kinds.addItem (k, id++);
        kinds.setSelectedId (1, dontSendNotification);
        keepBtn.setTooltip (say ("Saves the sound into My sounds, under Ready sound, without changing any sound",
                                 "Saves the effects into My effects, under Add effect > Ready effects, without adding them anywhere",
                                 "Saves the song's file on this computer, without adding it to your songs"));
        installBtn.setTooltip ("Installs the free plugins this " + one() + " needs through the system's package manager; it asks for your password");
        reportBtn.setTooltip ("Tell the library's keepers about a " + one() + " that should not be here");
        updateBtn.setTooltip (say ("Puts the sound you are on in place of this sound of yours, for everyone; its stars and downloads stay",
                                   "Puts the effects you are on in place of this set of yours, for everyone; its stars and downloads stay",
                                   "Puts the song selected in the songs panel in place of this song of yours, for everyone; its stars and downloads stay"));
        removeBtn.setTooltip ("Takes this " + one() + " of yours out of the library; players who fetched it keep their copy");
        updateBtn.setButtonText (say ("Update with this sound...", "Update with these effects...", "Update with my song..."));
        shareBtn.setButtonText (say ("Share this sound...", "Share these effects...", "Share my song..."));
        shareFileBtn.setButtonText (say ("Share a sound file...", "Share an effects file...", "Share a song file..."));
        search.setTextToShowWhenEmpty (say ("Search by name, kind, plugin or who shared it", "Search by name, kind, plugin or who shared it", "Search by song, artist, sound, plugin or who shared it"), textDim);
        list.setRowHeight (song() ? 80 : 62);
        all.clear(); filter();
        refresh();
    }

    ~LibraryComponent() override
    {
        if (ctx.host != nullptr) ctx.host->getScanner().removeChangeListener (this);
    }

    void setContext (const LibraryWindow::Context& c)
    {
        const bool modeChanged = ! modeSet || c.effects != ctx.effects || c.songs != ctx.songs;
        ctx = c;
        shareAfterSignIn = shareOnceListed = false;      // a share asked for before was for what the window showed then
        modeSet = true;
        if (modeChanged) applyMode();
        const String heading = say ("Community library", "Community library: effects", "Community library: songs");
        title.setText (ctx.programLabel.isNotEmpty() && ! song() ? heading + "  --  for " + ctx.programLabel : heading, dontSendNotification);
        shareBtn.setTooltip (song() ? "Shares the song selected in the songs panel" : "");
        useBtn.setButtonText (song() ? String ("Add to my songs...") : fx() ? String ("Add to these effects")
                              : ctx.programLabel.isNotEmpty() ? "Use in " + ctx.programLabel.upToFirstOccurrenceOf ("\"", false, false).trim() : String ("Use"));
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
        notesPanel.setBounds (r.removeFromRight (jlimit (240, 360, r.getWidth() / 3)));
        r.removeFromRight (10);
        list.setBounds (r);
    }

    //==============================================================================
    /** Fetches the list again; `then` is what the status line says once it is here (else the count). */
    void refresh (const String& then = {})
    {
        if (ctx.library == nullptr) return;
        if (! Library::isConfigured())
        {
            status.setText ("The community library is not open yet: it comes with a later StageRig.", dontSendNotification);
            return;
        }
        busy = listing = true;
        status.setText ("Looking in the library...", dontSendNotification);
        updateButtons();
        ctx.library->list ([self = SafePointer<LibraryComponent> (this), then, asked = what()] (Result r, Array<Library::Entry> entries)
        {
            if (self == nullptr || asked != self->what()) return;      // opened for the other kind meanwhile
            self->busy = self->listing = false;
            if (r.failed()) { self->shareOnceListed = false; self->status.setText ("Could not reach the library: " + r.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
            self->all = entries;
            self->haveCache.clear();
            self->standInCache.clear();
            self->filter();
            int mine = 0;
            for (const auto& e : entries) mine += e.mine ? 1 : 0;
            self->status.setText (then.isNotEmpty() ? then
                                : entries.isEmpty() ? self->say ("Nothing has been shared yet. Be the first: Share this sound.", "No effects have been shared yet. Be the first: Share these effects.", "No songs have been shared yet. Be the first: Share my song.")
                                                    : String (entries.size()) + " " + (entries.size() == 1 ? self->one() : self->say ("sounds", "sets of effects", "songs")) + " shared by players"
                                                      + (mine > 0 ? ", " + String (mine) + " of them by you" : String()) + ". Pick one.",
                                  dontSendNotification);
            if (std::exchange (self->shareOnceListed, false)) self->shareWhenReady();
        }, what());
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
                String hay = e.name + " " + e.kind + " " + e.about + " " + e.uploaderName + " " + e.artist;
                for (const auto& k : e.keyboards) hay << " " << k.sounds.joinIntoString (" ");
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
        if (in != notesSignedIn && ! notesFor.isEmpty()) loadNotes (false);      // signed in or out: what may be written and removed changes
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
        if (e.notes > 0) right << (right.isNotEmpty() ? "   " : "") << e.notes << (e.notes == 1 ? " note" : " notes");
        g.setFont (Font (FontOptions (13.0f)));
        g.setColour (textDim);
        g.drawText (right, line.removeFromRight (jmin (300, w / 2)), Justification::centredRight, true);
        g.setColour (text);
        g.setFont (Font (FontOptions (15.0f, Font::bold)));
        g.drawText (e.name, line.removeFromLeft (GlyphArrangement::getStringWidthInt (g.getCurrentFont(), e.name + "   ")), Justification::centredLeft, true);
        g.setColour (textDim);
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (e.artist.isNotEmpty() ? "by " + e.artist + "   " + e.kind : e.kind, line, Justification::centredLeft, true);

        g.setColour (text.withAlpha (0.85f));
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (e.about, r.removeFromTop (18), Justification::centredLeft, true);

        // A song: how it goes, who plays what, and whether a chart comes with it
        if (e.song)
        {
            g.setColour (textDim);
            g.drawText (songLine (e), r.removeFromTop (18), Justification::centredLeft, true);
        }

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
            piece (ctx.effects ? "Its effects: " : "Plays through ", textDim);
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

    /** "125 BPM   D major   4 parts   Upper: Marimba, Flute   Chart: ..." */
    static String songLine (const Library::Entry& e)
    {
        StringArray facts;
        if (e.tempo > 0.0) facts.add (String (roundToInt (e.tempo)) + " BPM");
        if (e.keyRoot >= 0) facts.add (MidiFx::keyName (e.keyRoot, e.keyMode));
        if (! e.parts.isEmpty()) facts.add (String (e.parts.size()) + (e.parts.size() == 1 ? " part" : " parts"));
        StringArray charts;
        for (const auto& c : e.charts) charts.add (c.displayName());
        if (! charts.isEmpty()) facts.add ((charts.size() == 1 ? "Chart: " : "Charts: ") + charts.joinIntoString (", "));
        for (const auto& k : e.keyboards) facts.add (k.name + ": " + k.sounds.joinIntoString (", "));
        return facts.joinIntoString ("    ");
    }

    void selectedRowsChanged (int) override { updateButtons(); loadNotes (false); }
    void listBoxItemDoubleClicked (int, const MouseEvent&) override { if (useBtn.isEnabled()) useSelected (true); }
    void textEditorTextChanged (TextEditor&) override { filter(); }

    //==============================================================================
    // Doing things with the chosen sound
    File communityFolder() const { return myFolder().getChildFile ("Community"); }

    /** Where a fetched entry is kept: the file it was kept in before (fetched
        again, it is brought up to date), else a new one, never another
        player's of the same name. */
    File fileFor (const Library::Entry& entry) const
    {
        const auto folder = communityFolder();
        for (const auto& f : folder.findChildFiles (File::findFiles, false, "*" + ext()))
            if (JSON::parse (Library::textOf (f)).getProperty ("libraryId", var()).toString() == entry.id) return f;
        const auto plain = folder.getChildFile (File::createLegalFileName (entry.name) + ext());
        return plain.exists() ? plain.getNonexistentSibling (true) : plain;
    }

    /** Notes in the fetched file which entry it came from, and, when one kept
        already has its name, names it after its sharer too, so the two read
        apart in the menu. Returns the name it is listed by. */
    static String markFetched (const File& file, const Library::Entry& entry)
    {
        if (entry.song) return entry.name;                        // its file says where it is from already, and no menu lists it
        auto v = JSON::parse (file.loadFileAsString());
        auto* o = v.getDynamicObject();
        if (o == nullptr) return entry.name;
        o->setProperty ("libraryId", entry.id);
        String name = o->getProperty ("name").toString();
        if (name.isEmpty()) name = entry.name;
        bool clash = false;
        for (const auto& f : file.getParentDirectory().getParentDirectory().findChildFiles (File::findFiles, true, "*" + file.getFileExtension()))
            if (f != file)
            {
                const auto other = JSON::parse (f.loadFileAsString());
                clash = clash || (other.getProperty ("name", var()).toString() == name && other.getProperty ("libraryId", var()).toString() != entry.id);
            }
        if (clash && entry.uploaderName.isNotEmpty() && ! name.endsWith (" (" + entry.uploaderName + ")")) name << " (" << entry.uploaderName << ")";
        o->setProperty ("name", name);
        file.replaceWithText (JSON::toString (v));
        return name;
    }

    void useSelected (bool open)
    {
        auto* e = chosen();
        if (e == nullptr || ctx.library == nullptr) return;
        const auto entry = *e;
        const auto dest = fileFor (entry);
        busy = true;
        updateButtons();
        status.setText ("Fetching " + entry.name + "...", dontSendNotification);
        ctx.library->download (entry, dest, [self = SafePointer<LibraryComponent> (this), entry, dest, open] (Result r)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.failed()) { self->status.setText ("Could not fetch " + entry.name + ": " + r.getErrorMessage(), dontSendNotification); self->updateButtons(); return; }
            const auto listedAs = markFetched (dest, entry);
            if (open && self->ctx.openIntoProgram != nullptr)
            {
                if (const auto why = self->ctx.openIntoProgram (dest); why.isNotEmpty())
                    self->status.setText (why + " (" + listedAs + " is kept under " + self->menuPlace() + ".)", dontSendNotification);
                else if (self->song())
                    self->status.setText ("Fetched " + listedAs + ": say who plays what, and it is added to your songs. Its file is kept in " + dest.getParentDirectory().getFullPathName() + ".", dontSendNotification);
                else
                    self->status.setText (self->fx() ? "Added " + listedAs + ". It is also under Add effect > Ready effects > " + entry.kind + " from now on."
                                                     : listedAs + " is in the sound. It is also under Ready sound > " + entry.kind + " from now on.", dontSendNotification);
            }
            else if (self->song())
                self->status.setText ("Kept " + listedAs + " in " + dest.getFullPathName() + ". Open it with Share... > Open a song file..., in the songs panel.", dontSendNotification);
            else
                self->status.setText ("Kept " + listedAs + ": it is under " + self->menuPlace() + " > " + entry.kind + " from now on.", dontSendNotification);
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
            for (const auto& s : sites) OpenOutside::web (s);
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
            self->status.setText (ok ? "Installed " + names.joinIntoString (", ") + ". It will play."
                                     : "Not installed: " + output.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 160), dontSendNotification);
        });
    }

    /** A scan ended (this window's, or Plugins...'s): what is installed may have changed. */
    void changeListenerCallback (ChangeBroadcaster*) override
    {
        if (ctx.host != nullptr && ! ctx.host->getScanner().isScanning()) { haveCache.clear(); list.repaint(); updateButtons(); }
    }

    //==============================================================================
    // Notes on the chosen sound
    /** Asks the library for the chosen sound's notes. `again`: the same sound, after a change to them. */
    void loadNotes (bool again)
    {
        auto* e = chosen();
        if (e == nullptr || ctx.library == nullptr) { notesFor = {}; notesSignedIn = false; notesPanel.clear ("Pick one to read what players say about it."); return; }
        const bool in = ctx.library->isSignedIn();
        if (! again && e->id == notesFor && in == notesSignedIn) return;
        if (e->id != notesFor) notesPanel.clear ("Looking...", "Notes on " + e->name);
        notesFor = e->id;
        notesSignedIn = in;
        ctx.library->notes (e->id, [self = SafePointer<LibraryComponent> (this), id = e->id, name = e->name, mine = e->mine] (Result r, Array<Library::Note> notes, bool canAnswer)
        {
            if (self == nullptr || self->notesFor != id) return;      // another sound was chosen meanwhile
            if (r.failed()) { self->notesPanel.clear ("Could not read the notes: " + r.getErrorMessage(), "Notes on " + name); return; }
            self->notesPanel.show (name, notes, canAnswer, self->ctx.library->isSignedIn(), mine);
            // The row's count follows what is there now
            int count = 0;
            for (const auto& n : notes) count += n.answerId.isNotEmpty() ? 2 : 1;
            for (auto* entries : { &self->all, &self->shown })
                for (auto& entry : *entries) if (entry.id == id) entry.notes = count;
            self->list.repaint();
        });
    }

    void writeNote (const String& words, const String& answerTo)
    {
        if (notesFor.isEmpty() || ctx.library == nullptr) return;
        ctx.library->addNote (notesFor, words, answerTo, [self = SafePointer<LibraryComponent> (this), answerTo] (Result res)
        {
            if (self == nullptr) return;
            self->status.setText (res.wasOk() ? String (answerTo.isNotEmpty() ? "Your answer is there for everyone." : "Thank you: your note is there for everyone.") : res.getErrorMessage(), dontSendNotification);
            self->loadNotes (true);
        });
    }

    /** A window with one box to type in: `then` gets what was typed, if anything was. */
    void askFor (const String& heading, const String& message, const String& go, std::function<void (const String&)> then)
    {
        auto* w = new AlertWindow (heading, message, MessageBoxIconType::NoIcon);
        w->addTextEditor ("words", {});
        w->getTextEditor ("words")->setInputRestrictions (500);
        perf::theme::focusTypingBox (*w);
        w->addButton (go, 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, then] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            const auto words = w->getTextEditorContents ("words").trim();
            if (r == 1 && words.isNotEmpty() && self != nullptr) then (words);
        }), false);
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
                else self->shareAfterSignIn = false;           // not signing in: a later sign-in shares nothing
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
            if (r.wasOk()) { self->refresh ("Signed in as " + self->ctx.library->signedInName().trimCharactersAtEnd (".") + ". You can share now."); self->shareIfAsked(); }   // the list, now with which sounds are yours
            else { self->shareAfterSignIn = false; self->status.setText (r.getErrorMessage(), dontSendNotification); self->updateButtons(); }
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
            if (self == nullptr) return;
            if (r != 1) { self->shareAfterSignIn = false; return; }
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
                if (res.failed()) { self->shareAfterSignIn = false; self->status.setText (res.getErrorMessage(), dontSendNotification); return; }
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
            if (self == nullptr) return;
            if (r == 0) { self->shareAfterSignIn = false; return; }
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
                if (res.wasOk()) { self->refresh ("Signed in as " + self->ctx.library->signedInName().trimCharactersAtEnd (".") + ". You can share now."); self->shareIfAsked(); return; }
                self->updateButtons();
                self->status.setText (res.getErrorMessage(), dontSendNotification);
                self->askForCode (requestId, minutes, email, name, res.getErrorMessage());
            });
        }), false);
    }

public:
    /** Straight to the share form for what the window was opened on, by way of the sign-in when there is none yet. */
    void shareWhenReady()
    {
        if (ctx.library == nullptr || ! Library::isConfigured()) return;
        if (listing) { shareOnceListed = true; return; }    // the list is on its way: after it
        if (busy) { status.setText ("Wait for this to finish, then press Share again.", dontSendNotification); return; }
        if (ctx.library->isSignedIn()) { shareProgram(); return; }
        shareAfterSignIn = true;
        signInOrOut();
        if (shareAfterSignIn) status.setText ("Sign in first: sharing needs it, so that whoever shares something can be held to it. Then the share form opens.", dontSendNotification);
    }

private:
    void shareProgram()
    {
        if (ctx.writeProgramAsSound == nullptr) return;
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-share-" + String (Time::currentTimeMillis()) + ext());
        String error;
        if (! ctx.writeProgramAsSound (tmp, error)) { status.setText (error, dontSendNotification); return; }
        leftOut = song() ? error : String();
        shareDialog (tmp, true);
    }

    /** The program you are on, in place of the chosen sound of yours. */
    void replaceProgram()
    {
        auto* e = chosen();
        if (ctx.writeProgramAsSound == nullptr || e == nullptr || ! e->mine) return;
        const auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("stagerig-share-" + String (Time::currentTimeMillis()) + ext());
        String error;
        if (! ctx.writeProgramAsSound (tmp, error)) { status.setText (error, dontSendNotification); return; }
        leftOut = song() ? error : String();
        shareDialog (tmp, true, *e);
    }

    void removeSelected()
    {
        auto* e = chosen();
        if (e == nullptr || ! e->mine || ctx.library == nullptr) return;
        const auto entry = *e;
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "Remove " + entry.name + " from the library?",
                                      String ("It leaves the library for everyone. Players who fetched it keep their copy, and ") + (song() ? String ("so do you, among your songs.") : "so do you, under " + String (fx() ? "My effects" : "My sounds") + ", if you kept one."),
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
        chooser = std::make_unique<FileChooser> (say ("A StageRig sound to share", "A set of effects to share", "A StageRig song to share"), myFolder(), "*" + ext());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [self = SafePointer<LibraryComponent> (this)] (const FileChooser& fc)
        {
            if (self == nullptr || ! fc.getResult().existsAsFile()) return;
            self->leftOut.clear();
            self->shareDialog (fc.getResult(), false);
        });
    }

    /** The share form; with `existing`, the sound of yours it replaces (its name,
        kind and sentence offered, to keep or change). */
    void shareDialog (const File& file, bool deleteAfter, std::optional<Library::Entry> existing = std::nullopt)
    {
        Result r = Result::ok();
        auto entry = Library::describe (file, r);
        if (r.failed()) { status.setText (r.getErrorMessage(), dontSendNotification); if (deleteAfter) file.deleteFile(); return; }
        if (entry.song != song())
        {
            status.setText (entry.song ? file.getFileName() + " is a song: share it from the songs panel, Share... > Community library." : file.getFileName() + " is not a song", dontSendNotification);
            if (deleteAfter) file.deleteFile();
            return;
        }
        if (entry.effects != fx())
        {
            status.setText (fx() ? file.getFileName() + " is a sound: share it from Ready sound > Community library." : file.getFileName() + " is a set of effects: share it from Add effect > Ready effects > Community library.", dontSendNotification);
            if (deleteAfter) file.deleteFile();
            return;
        }
        if (existing)
        {
            entry.id = existing->id;
            entry.name = existing->name;
            entry.kind = existing->kind;
            entry.about = existing->about;
            entry.artist = existing->artist;
        }
        if (entry.name.isEmpty()) entry.name = file.getFileNameWithoutExtension();
        if (! kindList().contains (entry.kind)) entry.kind = fx() || song() ? String ("Other") : SfzSynth::categoryOf (entry.name);
        // A song's file names its plugins without their folders, so whether one is a Windows plugin is asked of the plugin here
        if (song() && ctx.host != nullptr)
            for (auto& p : entry.plugins)
                for (const auto& d : ctx.host->getKnownPlugins().getTypes())
                    if (d.name == p.name && d.pluginFormatName == p.format && File (d.fileOrIdentifier).getFileName() == File (p.id).getFileName())
                        { p.bridged = PluginHost::isWineBridged (d.fileOrIdentifier); break; }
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
                for (const auto& i : instruments) if (i.file == named || (p.id.containsChar ('/') && SfzSynth::placeOf (i) == p.id)) { found = &i; break; }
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

        if (song() && plays.length() > 300) plays = String (entry.plugins.size()) + " plugins and instruments, which the library lists";
        const String songWords = String (existing ? "Your song takes the place of " + entry.name + " in the library, for everyone; its stars and downloads stay." : String ("Every player with StageRig, and anyone on the library's web page, will see it and can fetch it."))
                               + (plays.isNotEmpty() ? " To play it they need " + plays + "." : String())
                               + "\n\nIts sounds, parts, tempo, key and notes go with it; nothing about you does but your first name."
                               + (leftOut.isNotEmpty() ? "\n\n" + leftOut : String());
        auto* w = new AlertWindow (existing ? "Update " + entry.name : "Share " + entry.name,
                                   (song() ? songWords : (existing ? String (fx() ? "The effects you are on take the place of " : "The sound you are on takes the place of ") + entry.name + " in the library, for everyone; its stars and downloads stay. They can " + (fx() ? "use it" : "play it")
                                             : String (fx() ? "Every player with StageRig will see it and can add it to a sound, an input, a send or an output" : "Every player with StageRig will see it and can play it"))
                                   + (plays.isNotEmpty() ? " once they have " + plays + "." : ".")
                                   + (fx() ? "\n\nThe effects go as they are set, with their knobs; nothing about you does but your first name." : "\n\nIts settings go with it; nothing about you does but your first name."))
                                   + (ownLibraries.isEmpty() ? String()
                                        : String ("\n\nIt plays recordings from ") + (ownLibraries.size() == 1 ? "the sample library " : "the sample libraries ") + ownLibraries.joinIntoString (", ")
                                          + ". The recordings are not shared, only the sound: other players need the library too. Say where they can get it, and they are sent there."),
                                   MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", entry.name, song() ? "Song" : "Name");
        if (song()) w->addTextEditor ("artist", entry.artist, "Who it is by  (the artist players will look for)");
        w->addComboBox ("kind", kindList(), say ("Kind of sound", "Kind of effects", "Kind of song"));
        w->getComboBoxComponent ("kind")->setSelectedId (kindList().indexOf (entry.kind) + 1, dontSendNotification);
        w->addTextEditor ("about", entry.about, say ("A sentence about it  (what it is for, how to play it)", "A sentence about it  (what it is for, what its knobs do)", "A sentence about it  (who plays what, what to watch for)"));
        ToggleButton* withCharts = nullptr;
        if (song() && ! entry.charts.isEmpty())
        {
            StringArray names;
            for (const auto& c : entry.charts) names.add (c.displayName());
            withCharts = new ToggleButton ((names.size() == 1 ? "Share its chart too: " : "Share its " + String (names.size()) + " charts too: ") + names.joinIntoString (", "));
            withCharts->setTooltip (names.joinIntoString ("\n"));
            withCharts->setToggleState (true, dontSendNotification);
            withCharts->setName ({});
            withCharts->setSize (520, 24);
            w->addCustomComponent (withCharts);
        }
        for (int i = 0; i < ownLibraries.size(); ++i)
        {
            w->addTextEditor ("source" + String (i), ctx.library->sourceFor (ownLibraries[i]), "Where to get " + ownLibraries[i] + "  (its web page; leave empty if you do not know)");
            w->getTextEditor ("source" + String (i))->setTextToShowWhenEmpty ("https://...", textDim);
        }
        auto* tick = new ToggleButton (say ("I made this sound, and I give it to everyone: public domain (CC0), no conditions.",
                                            "I set these effects up, and I give the set to everyone: public domain (CC0), no conditions.",
                                            "I set this song up, and I give its sounds and settings to everyone: public domain (CC0)."));
        tick->setName ({});              // or the window writes the same words above it, as the component's label
        tick->setSize (520, 24);
        w->addCustomComponent (tick);
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (existing ? "Update" : "Share", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, tick, withCharts, entry, file, deleteAfter, ownLibraries] (int result) mutable
        {
            std::unique_ptr<AlertWindow> owned (w);
            std::unique_ptr<ToggleButton> ownedTick (tick), ownedCharts (withCharts);
            if (self == nullptr) { if (deleteAfter) file.deleteFile(); return; }
            if (result != 1) { if (deleteAfter) file.deleteFile(); return; }
            if (! tick->getToggleState())
            {
                self->status.setText ("Not shared: the library takes only what is given to everyone (tick the box).", dontSendNotification);
                if (deleteAfter) file.deleteFile();
                return;
            }
            entry.name = w->getTextEditorContents ("name").trim().substring (0, 60);
            entry.kind = w->getComboBoxComponent ("kind")->getText();
            if (entry.song) entry.artist = w->getTextEditorContents ("artist").trim().substring (0, 80);
            if (withCharts != nullptr && ! withCharts->getToggleState()) entry.charts.clear();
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
                self->refresh (replacing ? "Updated: " + entry.name + " in the library is now " + (entry.song ? "your song as it is." : "what you are on.")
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
    bool busy = false, listing = false, modeSet = false, shareAfterSignIn = false, shareOnceListed = false;
    void shareIfAsked() { if (std::exchange (shareAfterSignIn, false)) shareProgram(); }

    NotesPanel notesPanel;
    String leftOut;              // a song about to be shared: what of it stays here
    String notesFor;             // the sound whose notes are shown
    bool notesSignedIn = false;  // ...and whether they were read signed in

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
        centreWithSize (1280, 640);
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
    /* Opened from a window that holds the screen (Outputs & master effects, a
       send's effects): it goes in front of that one and holds the screen in
       its turn, or it would sit behind it and take no click. */
    if (auto* holder = Component::getCurrentlyModalComponent(); holder != nullptr && holder != libraryWindow.get() && ! libraryWindow->isCurrentlyModal())
    {
        libraryWindow->enterModalState (true, nullptr, false);
    }
    libraryWindow->toFront (true);
    if (ctx.shareNow) if (auto* c = libraryWindow->content()) c->shareWhenReady();
}

void LibraryWindow::close() { libraryWindow.reset(); }

} // namespace perf

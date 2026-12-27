#include "LibraryWindow.h"
#include "FitRow.h"
#include "I18n.h"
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

/** How wide a button is: as designed, or as wide as its words need in another language. */
static int roomFor (TextButton& b, int designed, int height)
{
    return jmax (designed, b.getBestWidthForHeight (height) - height + 14);
}

/** A day as the language in use writes it; the month's name is English, so elsewhere it is a number. */
static String dateFormat()
{
    const auto language = i18n::current();
    return language == "fr" ? "%d/%m/%Y" : language == "de" ? "%d.%m.%Y" : "%e %b %Y";
}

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
        postBtn.setTooltip (tr ("Everyone who looks at this sees your note, with your first name"));
        addAndMakeVisible (postBtn);
        clear (tr ("Pick one to read what players say about it."));
    }

    /** Nothing chosen, or still asking: a sentence in place of the notes. */
    void clear (const String& message, const String& title = tr ("Notes"))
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
        titleLabel.setText (tr ("Notes on {name}", { { "name", soundName } }), dontSendNotification);
        for (const auto& n : notes)
        {
            auto* item = items.add (new Item (*this, n, canAnswer, signedIn));
            holder.addAndMakeVisible (item);
        }
        messageLabel.setText (mineToAnswer ? tr ("No notes yet. When a player writes one, you can answer it here.")
                                           : tr ("No notes yet. Played it? Say how it went: what it suits, what it wants."), dontSendNotification);
        messageLabel.setVisible (notes.isEmpty());
        canWrite = signedIn;
        setBox (signedIn ? tr ("Write a note: how it plays, what it wants") : tr ("Sign in to write a note"));
        resized();
        view.setViewPosition (0, jmax (0, holder.getHeight() - view.getHeight()));     // the newest are at the bottom
    }

    void resized() override
    {
        auto r = getLocalBounds();
        titleLabel.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        auto write = r.removeFromBottom (26);
        postBtn.setBounds (write.removeFromRight (roomFor (postBtn, 60, 26)));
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
            answerBtn.setTooltip (tr ("You shared this: one answer to each note is yours to give"));
            reportBtn.setTooltip (tr ("Tell the library's keepers about a note that should not be here"));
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
            body = words ((note.bySharer ? tr ("{name} (who shared it)", { { "name", note.name } }) : note.name), note.createdAt.toMilliseconds() > 0 ? note.createdAt.formatted (dateFormat()).trim() : String(), note.text);
            TextLayout a; a.createLayout (body, inner);
            bodyHeight = roundToInt (a.getHeight()) + 2;
            answerHeight = 0;
            if (note.answerId.isNotEmpty())
            {
                answer = words (tr ("{name}, who shared it", { { "name", note.answerName } }), {}, note.answer);
                TextLayout b; b.createLayout (answer, inner - 14.0f);
                answerHeight = roundToInt (b.getHeight()) + 6;
            }
            const bool buttons = answerBtn.isVisible() || removeBtn.isVisible() || reportBtn.isVisible() || removeAnswerBtn.isVisible();
            const int h = 6 + bodyHeight + answerHeight + (buttons ? 24 : 0) + 6;
            auto row = Rectangle<int> (8, h - 26, width - 16, 20);
            for (auto* b : { &answerBtn, &removeBtn, &removeAnswerBtn, &reportBtn })
                if (b->isVisible()) { b->setBounds (row.removeFromLeft (roomFor (*b, b == &removeAnswerBtn ? 120 : 70, 20))); row.removeFromLeft (6); }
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
        TextButton answerBtn { tr ("Answer...") }, removeBtn { tr ("Remove") }, reportBtn { tr ("Report...") }, removeAnswerBtn { tr ("Remove answer") };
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
    TextButton postBtn { tr ("Post") };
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

        search.setTextToShowWhenEmpty (tr ("Search by name, kind, plugin or who shared it"), textDim);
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
        notesPanel.onAnswer = [this] (const Library::Note& n) { askFor (tr ("Answer {name}", { { "name", n.name } }), n.text.quoted() + "\n\n" + tr ("Your answer shows under the note, for everyone. One answer to a note."), tr ("Answer"), [this, id = n.id] (const String& words) { writeNote (words, id); }); };
        notesPanel.onReport = [this] (const Library::Note& n)
        {
            askFor (tr ("Report this note"), n.text.quoted() + "\n\n" + tr ("What is wrong with it? The library's keepers read these and take down what should not be here."), tr ("Send"), [this, id = n.id] (const String& reason)
            {
                ctx.library->reportNote (id, reason, [self = SafePointer<LibraryComponent> (this)] (Result res)
                {
                    if (self != nullptr) self->status.setText (res.wasOk() ? tr ("Thank you: reported.") : res.getErrorMessage(), dontSendNotification);
                });
            });
        };
        notesPanel.onRemove = [this] (const String& noteId, bool isAnswer)
        {
            ctx.library->removeNote (noteId, [self = SafePointer<LibraryComponent> (this), isAnswer] (Result res)
            {
                if (self == nullptr) return;
                self->status.setText (res.wasOk() ? (isAnswer ? tr ("Your answer is removed.") : tr ("Your note is removed.")) : res.getErrorMessage(), dontSendNotification);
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
    String say (const String& forSounds, const String& forEffects, const String& forSongs) const { return song() ? forSongs : fx() ? forEffects : forSounds; }
    String ext() const            { return song() ? String (SongFiles::extension) : fx() ? String (EffectChains::extension) : String (SoundFiles::extension); }
    StringArray kindList() const  { return song() ? Library::songKinds() : fx() ? EffectChains::kinds() : SfzSynth::categories(); }
    String menuPlace() const      { return say (tr ("Ready sound"), tr ("Add effect > Ready effects"), tr ("Share... > Open a song file...")); }
    File myFolder() const         { return song() ? ctx.settingsFolder.getChildFile ("Songs") : fx() ? EffectChains::myEffectsFolder (ctx.settingsFolder) : SoundFiles::mySoundsFolder (ctx.settingsFolder); }

    void applyMode()
    {
        kinds.clear (dontSendNotification);
        kinds.addItem (tr ("All kinds"), 1);
        int id = 2;
        for (const auto& k : kindList()) kinds.addItem (tr (k), id++);
        kinds.setSelectedId (1, dontSendNotification);
        keepBtn.setTooltip (say (tr ("Saves the sound into My sounds, under Ready sound, without changing any sound"),
                                 tr ("Saves the effects into My effects, under Add effect > Ready effects, without adding them anywhere"),
                                 tr ("Saves the song's file on this computer, without adding it to your songs")));
        installBtn.setTooltip (say (tr ("Installs the free plugins this sound needs through the system's package manager; it asks for your password"),
                                    tr ("Installs the free plugins this set of effects needs through the system's package manager; it asks for your password"),
                                    tr ("Installs the free plugins this song needs through the system's package manager; it asks for your password")));
        reportBtn.setTooltip (say (tr ("Tell the library's keepers about a sound that should not be here"), tr ("Tell the library's keepers about a set of effects that should not be here"), tr ("Tell the library's keepers about a song that should not be here")));
        updateBtn.setTooltip (say (tr ("Puts the sound you are on in place of this sound of yours, for everyone; its stars and downloads stay"),
                                   tr ("Puts the effects you are on in place of this set of yours, for everyone; its stars and downloads stay"),
                                   tr ("Puts the song selected in the songs panel in place of this song of yours, for everyone; its stars and downloads stay")));
        removeBtn.setTooltip (say (tr ("Takes this sound of yours out of the library; players who fetched it keep their copy"), tr ("Takes this set of effects of yours out of the library; players who fetched it keep their copy"),
                                   tr ("Takes this song of yours out of the library; players who fetched it keep their copy")));
        updateBtn.setButtonText (say (tr ("Update with this sound..."), tr ("Update with these effects..."), tr ("Update with my song...")));
        shareBtn.setButtonText (say (tr ("Share this sound..."), tr ("Share these effects..."), tr ("Share my song...")));
        shareFileBtn.setButtonText (say (tr ("Share a sound file..."), tr ("Share an effects file..."), tr ("Share a song file...")));
        search.setTextToShowWhenEmpty (say (tr ("Search by name, kind, plugin or who shared it"), tr ("Search by name, kind, plugin or who shared it"), tr ("Search by song, artist, sound, plugin or who shared it")), textDim);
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
        const String heading = say (tr ("Community library"), tr ("Community library: effects"), tr ("Community library: songs"));
        title.setText (ctx.programLabel.isNotEmpty() && ! song() ? tr ("{heading}  --  for {sound}", { { "heading", heading }, { "sound", ctx.programLabel } }) : heading, dontSendNotification);
        shareBtn.setTooltip (song() ? tr ("Shares the song selected in the songs panel") : String());
        useBtn.setButtonText (song() ? tr ("Add to my songs...") : fx() ? tr ("Add to these effects")
                              : ctx.programLabel.isNotEmpty() ? tr ("Use in {sound}", { { "sound", ctx.programLabel.upToFirstOccurrenceOf ("\"", false, false).trim() } }) : tr ("Use"));
        updateButtons();
    }

    void paint (Graphics& g) override { g.fillAll (bgDark); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (28);
        signRow = top;
        title.setBounds (top.removeFromLeft (jmax (240, top.getWidth() / 2)));
        r.removeFromTop (8);
        auto row = r.removeFromTop (26);
        refreshBtn.setBounds (row.removeFromRight (roomFor (refreshBtn, 80, 26)));
        row.removeFromRight (8);
        kinds.setBounds (row.removeFromRight (190));
        row.removeFromRight (8);
        search.setBounds (row);
        r.removeFromTop (8);
        status.setBounds (r.removeFromBottom (i18n::current() == "en" ? 22 : 36));      // longer words may take a second line
        r.removeFromBottom (6);
        buttonRow = r.removeFromBottom (28);
        layOutButtons();
        r.removeFromBottom (8);
        notesPanel.setBounds (r.removeFromRight (jlimit (240, 360, r.getWidth() / 3)));
        r.removeFromRight (10);
        list.setBounds (r);
    }

    /** The buttons under the list, and the sign-in: as designed, or wider where their words need it. */
    void layOutButtons()
    {
        if (buttonRow.isEmpty()) return;
        signBtn.setBounds (signRow.withLeft (signRow.getRight() - jmin (signRow.getWidth() / 2, roomFor (signBtn, 200, signRow.getHeight()))));
        auto buttons = buttonRow;
        const int h = buttons.getHeight();
        shareFileBtn.setBounds (buttons.removeFromRight (roomFor (shareFileBtn, 170, h)));
        buttons.removeFromRight (6);
        shareBtn.setBounds (buttons.removeFromRight (roomFor (shareBtn, 170, h)));
        useBtn.setBounds (buttons.removeFromLeft (roomFor (useBtn, 170, h)));
        buttons.removeFromLeft (6);
        keepBtn.setBounds (buttons.removeFromLeft (roomFor (keepBtn, 120, h)));
        buttons.removeFromLeft (6);
        // A sound of yours has Update and Remove where another's has Report; Install only when there is something to install
        const int report = jmax (roomFor (reportBtn, 90, h), updateBtn.isVisible() ? roomFor (removeBtn, 90, h) : 0), update = roomFor (updateBtn, 200, h);
        const int right = report + (updateBtn.isVisible() ? update + 6 : 0) + 12;      // and a gap on either side
        if (installBtn.isVisible())
        {
            installBtn.setBounds (buttons.removeFromLeft (jmin (300, jmax (120, buttons.getWidth() - right))));
            buttons.removeFromLeft (6);
        }
        reportBtn.setBounds (buttons.removeFromLeft (report));
        if (updateBtn.isVisible())
        {
            removeBtn.setBounds (reportBtn.getBounds());
            buttons.removeFromLeft (6);
            updateBtn.setBounds (buttons.removeFromLeft (update));
        }
        std::vector<TextButton*> row;
        for (auto* b : { &useBtn, &keepBtn, &installBtn, updateBtn.isVisible() ? &removeBtn : &reportBtn, &updateBtn, &shareBtn, &shareFileBtn })
            if (b->isVisible()) row.push_back (b);
        fitRow (row);
    }

    //==============================================================================
    /** Fetches the list again; `then` is what the status line says once it is here (else the count). */
    void refresh (const String& then = {})
    {
        if (ctx.library == nullptr) return;
        if (! Library::isConfigured())
        {
            status.setText (tr ("The community library is not open yet: it comes with a later StageRig."), dontSendNotification);
            return;
        }
        busy = listing = true;
        status.setText (tr ("Looking in the library..."), dontSendNotification);
        updateButtons();
        ctx.library->list ([self = SafePointer<LibraryComponent> (this), then, asked = what()] (Result r, Array<Library::Entry> entries)
        {
            if (self == nullptr || asked != self->what()) return;      // opened for the other kind meanwhile
            self->busy = self->listing = false;
            if (r.failed()) { self->shareOnceListed = false; self->status.setText (tr ("Could not reach the library: {why}", { { "why", r.getErrorMessage() } }), dontSendNotification); self->updateButtons(); return; }
            self->all = entries;
            self->haveCache.clear();
            self->standInCache.clear();
            self->filter();
            int mine = 0;
            for (const auto& e : entries) mine += e.mine ? 1 : 0;
            const int n = entries.size();
            const auto shared = self->song() ? trn (n, "{n} song shared by players", "{n} songs shared by players")
                              : self->fx()   ? trn (n, "{n} set of effects shared by players", "{n} sets of effects shared by players")
                                             : trn (n, "{n} sound shared by players", "{n} sounds shared by players");
            self->status.setText (then.isNotEmpty() ? then
                                : entries.isEmpty() ? self->say (tr ("Nothing has been shared yet. Be the first: Share this sound."), tr ("No effects have been shared yet. Be the first: Share these effects."), tr ("No songs have been shared yet. Be the first: Share my song."))
                                : mine > 0          ? tr ("{shared}, {n} of them by you. Pick one.", { { "shared", shared }, { "n", String (mine) } })
                                                    : tr ("{shared}. Pick one.", { { "shared", shared } }),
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
        const auto kind = kinds.getSelectedId() > 1 ? kindList()[kinds.getSelectedId() - 2] : String();
        shown.clear();
        for (const auto& e : all)
        {
            if (kind.isNotEmpty() && e.kind != kind) continue;
            if (q.isNotEmpty())
            {
                String hay = e.name + " " + e.kind + " " + tr (e.kind) + " " + e.about + " " + e.uploaderName + " " + e.artist;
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
        }
        installBtn.setVisible (false);
        if (e != nullptr)
        {
            StringArray packages, sites;
            bool vstenv = false;
            for (const auto& n : needsOf (*e))
                if (! n.have) { if (n.package.isNotEmpty()) packages.addIfNotAlreadyThere (n.package); else if (n.site.isNotEmpty()) sites.addIfNotAlreadyThere (n.site); else if (n.vstenv) vstenv = true; }
            if (! packages.isEmpty())
            {
                installBtn.setButtonText (trn (packages.size(), "Install what it needs  ({n} package)", "Install what it needs  ({n} packages)"));
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy && ! PluginInstall::installCommand (packages).isEmpty());
            }
            else if (! sites.isEmpty())
            {
                installBtn.setButtonText (tr ("Get what it needs from its maker..."));
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy);
            }
            else if (vstenv)
            {
                installBtn.setButtonText (PluginInstall::vstenvInstalled() ? tr ("Get it through VST Environment...") : tr ("Install VST Environment for it..."));
                installBtn.setVisible (true);
                installBtn.setEnabled (! busy);
            }
        }
        signBtn.setButtonText (in ? tr ("Sign out  ({name})", { { "name", ctx.library->signedInName() } }) : tr ("Sign in to share..."));
        signBtn.setEnabled (! busy && Library::isConfigured());
        // The program may have been filled since the window opened (Use does that): writeProgramAsSound says if it is empty
        shareBtn.setEnabled (! busy && in && ctx.writeProgramAsSound != nullptr);
        shareFileBtn.setEnabled (! busy && in);
        refreshBtn.setEnabled (! busy && Library::isConfigured());
        layOutButtons();                 // what is there, and the words on it, may have changed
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
        String right = e.uploaderName.isNotEmpty() ? (e.mine ? tr ("shared by you") : tr ("shared by {name}", { { "name", e.uploaderName } })) : String();
        if (e.downloads > 0) right << (right.isNotEmpty() ? "   " : "") << trn (e.downloads, "{n} download", "{n} downloads");
        if (e.stars > 0) right << (right.isNotEmpty() ? "   " : "") << (e.starred ? trn (e.stars, "{n} star (yours)", "{n} stars (yours among them)") : trn (e.stars, "{n} star", "{n} stars"));
        // (Its gap is in the string: "{n} notes" alone is the notes of a tune, another word in other languages)
        if (e.notes > 0) right << trn (e.notes, "   {n} note", "   {n} notes");
        g.setFont (Font (FontOptions (13.0f)));
        g.setColour (textDim);
        g.drawText (right, line.removeFromRight (jmin (400, w / 2)), Justification::centredRight, true);
        g.setColour (text);
        g.setFont (Font (FontOptions (15.0f, Font::bold)));
        g.drawText (e.name, line.removeFromLeft (GlyphArrangement::getStringWidthInt (g.getCurrentFont(), e.name + "   ")), Justification::centredLeft, true);
        g.setColour (textDim);
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (e.artist.isNotEmpty() ? tr ("by {artist}", { { "artist", e.artist } }) + "   " + tr (e.kind) : tr (e.kind), line, Justification::centredLeft, true);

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
            g.drawText (tr ("Plays with StageRig's own instruments: nothing to install"), plays, Justification::centredLeft, true);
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
            piece ((ctx.effects ? tr ("Its effects:") : tr ("Plays through")) + " ", textDim);
            for (int i = 0; i < needs.size(); ++i)
            {
                const auto& n = needs.getReference (i);
                const bool sampled = n.plugin.format == SamplerPluginFormat::getFormatName();
                const bool fromLibrary = sampled && n.plugin.library.isNotEmpty();
                const auto instead = n.standIn.upToFirstOccurrenceOf (" (", false, false);
                piece (n.have ? n.plugin.name
                     : n.vstenv ? tr ("{name} (a Windows plugin: not installed)", { { "name", n.plugin.name } })
                     : instead.isNotEmpty() ? (fromLibrary ? tr ("{name} (from the library \"{library}\": not here, {instead} will play instead)", { { "name", n.plugin.name }, { "library", n.plugin.library }, { "instead", instead } })
                                                           : tr ("{name} (not here, {instead} will play instead)", { { "name", n.plugin.name }, { "instead", instead } }))
                     : fromLibrary ? tr ("{name} (from the library \"{library}\": not installed)", { { "name", n.plugin.name }, { "library", n.plugin.library } })
                                   : tr ("{name} (not installed)", { { "name", n.plugin.name } }), n.have ? textDim : amber);
                if (i + 1 < needs.size()) piece (", ", textDim);
            }
        }
    }

    /** "125 BPM   D major   4 parts   Upper: Marimba, Flute   Chart: ..." */
    static String songLine (const Library::Entry& e)
    {
        StringArray facts;
        if (e.tempo > 0.0) facts.add (tr ("{tempo} BPM", { { "tempo", String (roundToInt (e.tempo)) } }));
        if (e.keyRoot >= 0) facts.add (MidiFx::keyName (e.keyRoot, e.keyMode));
        if (! e.parts.isEmpty()) facts.add (trn (e.parts.size(), "{n} part", "{n} parts"));
        StringArray charts;
        for (const auto& c : e.charts) charts.add (c.displayName());
        if (! charts.isEmpty()) facts.add (trn (charts.size(), "Chart: {names}", "Charts: {names}", { { "names", charts.joinIntoString (", ") } }));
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
        status.setText (tr ("Fetching {name}...", { { "name", entry.name } }), dontSendNotification);
        ctx.library->download (entry, dest, [self = SafePointer<LibraryComponent> (this), entry, dest, open] (Result r)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.failed()) { self->status.setText (tr ("Could not fetch {name}: {why}", { { "name", entry.name }, { "why", r.getErrorMessage() } }), dontSendNotification); self->updateButtons(); return; }
            const auto listedAs = markFetched (dest, entry);
            if (open && self->ctx.openIntoProgram != nullptr)
            {
                if (const auto why = self->ctx.openIntoProgram (dest); why.isNotEmpty())
                    self->status.setText (tr ("{why} ({name} is kept under {place}.)", { { "why", why }, { "name", listedAs }, { "place", self->menuPlace() } }), dontSendNotification);
                else if (self->song())
                    self->status.setText (tr ("Fetched {name}: say who plays what, and it is added to your songs. Its file is kept in {folder}.", { { "name", listedAs }, { "folder", dest.getParentDirectory().getFullPathName() } }), dontSendNotification);
                else
                    self->status.setText (self->fx() ? tr ("Added {name}. It is also under Add effect > Ready effects > {kind} from now on.", { { "name", listedAs }, { "kind", tr (entry.kind) } })
                                                     : tr ("{name} is in the sound. It is also under Ready sound > {kind} from now on.", { { "name", listedAs }, { "kind", tr (entry.kind) } }), dontSendNotification);
            }
            else if (self->song())
                self->status.setText (tr ("Kept {name} in {file}. Open it with Share... > Open a song file..., in the songs panel.", { { "name", listedAs }, { "file", dest.getFullPathName() } }), dontSendNotification);
            else
                self->status.setText (tr ("Kept {name}: it is under {place} from now on.", { { "name", listedAs }, { "place", self->menuPlace() + " > " + tr (entry.kind) } }), dontSendNotification);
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
            status.setText (libraries.isEmpty() ? tr ("Its maker's page is open in your browser. Install from there, then press Scan in Plugins... and come back.")
                                                : tr ("The page for {libraries} is open in your browser. Download the library, then Options > Sounds and plugins > Add a .zip file... (or Add a folder...) and come back.", { { "libraries", libraries.joinIntoString (", ") } }),
                            dontSendNotification);
            haveCache.clear();
            standInCache.clear();
            return;
        }
        busy = true;
        updateButtons();
        status.setText (tr ("Installing {names} -- the system asks for your password, then StageRig looks for the new plugins...", { { "names", names.joinIntoString (", ") } }), dontSendNotification);
        PluginInstall::installAndScan (*ctx.host, packages, formats, [self = SafePointer<LibraryComponent> (this), names] (bool ok, String output)
        {
            if (self == nullptr) return;
            self->busy = false;
            self->haveCache.clear();
            self->standInCache.clear();
            self->list.repaint();
            self->updateButtons();
            self->status.setText (ok ? trn (names.size(), "Installed {names}. It will play.", "Installed {names}. They will play.", { { "names", names.joinIntoString (", ") } })
                                     : tr ("Not installed: {why}", { { "why", output.fromLastOccurrenceOf ("\n", false, false).trim().substring (0, 160) } }), dontSendNotification);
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
        if (e == nullptr || ctx.library == nullptr) { notesFor = {}; notesSignedIn = false; notesPanel.clear (tr ("Pick one to read what players say about it.")); return; }
        const bool in = ctx.library->isSignedIn();
        if (! again && e->id == notesFor && in == notesSignedIn) return;
        if (e->id != notesFor) notesPanel.clear (tr ("Looking..."), tr ("Notes on {name}", { { "name", e->name } }));
        notesFor = e->id;
        notesSignedIn = in;
        ctx.library->notes (e->id, [self = SafePointer<LibraryComponent> (this), id = e->id, name = e->name, mine = e->mine] (Result r, Array<Library::Note> notes, bool canAnswer)
        {
            if (self == nullptr || self->notesFor != id) return;      // another sound was chosen meanwhile
            if (r.failed()) { self->notesPanel.clear (tr ("Could not read the notes: {why}", { { "why", r.getErrorMessage() } }), tr ("Notes on {name}", { { "name", name } })); return; }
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
            self->status.setText (res.wasOk() ? (answerTo.isNotEmpty() ? tr ("Your answer is there for everyone.") : tr ("Thank you: your note is there for everyone.")) : res.getErrorMessage(), dontSendNotification);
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
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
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
        auto* w = new AlertWindow (tr ("Report {name}", { { "name", entry.name } }), tr ("What is wrong with it? The library's keepers read these and take down what should not be here."), MessageBoxIconType::NoIcon);
        w->addTextEditor ("reason", {});
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (tr ("Send"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, entry] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            const auto reason = w->getTextEditorContents ("reason").trim();
            if (r != 1 || reason.isEmpty() || self == nullptr) return;
            self->ctx.library->report (entry.id, reason, [self] (Result res)
            {
                if (self != nullptr) self->status.setText (res.wasOk() ? tr ("Thank you: reported.") : res.getErrorMessage(), dontSendNotification);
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
            refresh (tr ("Signed out."));        // which sounds are yours and starred is known only signed in
            return;
        }
        busy = true;
        updateButtons();
        status.setText (tr ("Asking the library how to sign in..."), dontSendNotification);
        ctx.library->signInWays ([self = SafePointer<LibraryComponent> (this)] (bool, bool email)
        {
            if (self == nullptr) return;
            if (! email || Library::usingEmulator()) { self->signInWithGoogle(); return; }
            self->busy = false;
            self->status.setText ({}, dontSendNotification);
            self->updateButtons();
            auto* w = new AlertWindow (tr ("Sign in to share"), tr ("With your Google account, in your browser; or with a code the library sends to your email, "
                                                                                     "for which no account is needed. Either way the library keeps only your first name."), MessageBoxIconType::NoIcon);
            w->addButton ("Google", 1, KeyPress (KeyPress::returnKey));
            w->addButton (tr ("A code by email..."), 2);
            w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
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
        status.setText (Library::usingEmulator() ? String ("Signing in to the test library...") : tr ("Your browser is opening Google's sign-in page. Choose an account there and come back."), dontSendNotification);
        ctx.library->signIn ([self = SafePointer<LibraryComponent> (this)] (Result r)
        {
            if (self == nullptr) return;
            self->busy = false;
            if (r.wasOk()) { self->refresh (tr ("Signed in as {name}. You can share now.", { { "name", self->ctx.library->signedInName().trimCharactersAtEnd (".") } })); self->shareIfAsked(); }   // the list, now with which sounds are yours
            else { self->shareAfterSignIn = false; self->status.setText (r.getErrorMessage(), dontSendNotification); self->updateButtons(); }
        });
    }

    /** The address and, the first time, a name; then the six digits from the mail. */
    void signInByEmail (const String& address = {}, const String& name = {})
    {
        auto* w = new AlertWindow (tr ("Sign in with a code by email"), tr ("The library mails you six digits; type them here. The address is used to send the mail and not kept: "
                                                                                            "you are known by your first name and an initial, nothing else."), MessageBoxIconType::NoIcon);
        w->addTextEditor ("email", address, tr ("Your email address"));
        w->addTextEditor ("name", name, tr ("Your name  (the first time only; a first name and an initial is all the library shows)"));
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (tr ("Send the code"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (self == nullptr) return;
            if (r != 1) { self->shareAfterSignIn = false; return; }
            const auto email = w->getTextEditorContents ("email").trim(), who = w->getTextEditorContents ("name").trim();
            if (! email.contains ("@") || email.length() < 5) { self->signInByEmail (email, who); return; }
            self->busy = true;
            self->updateButtons();
            self->status.setText (tr ("Sending the code to {email}...", { { "email", email } }), dontSendNotification);
            self->ctx.library->emailStart (email, who, [self, email, who] (Result res, String requestId, int minutes, String)
            {
                if (self == nullptr) return;
                self->busy = false;
                self->updateButtons();
                if (res.failed()) { self->shareAfterSignIn = false; self->status.setText (res.getErrorMessage(), dontSendNotification); return; }
                self->status.setText (tr ("The code is on its way to {email}.", { { "email", email } }), dontSendNotification);
                self->askForCode (requestId, minutes, email, who);
            });
        }), false);
    }

    void askForCode (const String& requestId, int minutes, const String& email, const String& name, const String& problem = {})
    {
        auto* w = new AlertWindow (tr ("The code from the mail"), (problem.isNotEmpty() ? problem + "\n\n" : String())
                                   + tr ("Six digits, sent to {email}, good for {n} minutes. Not there? Look in the spam folder.", { { "email", email }, { "n", String (minutes) } }), MessageBoxIconType::NoIcon);
        w->addTextEditor ("code", {}, tr ("The code"));
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (tr ("Sign in"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Send it again"), 2);
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, requestId, minutes, email, name] (int r)
        {
            std::unique_ptr<AlertWindow> owned (w);
            if (self == nullptr) return;
            if (r == 0) { self->shareAfterSignIn = false; return; }
            if (r == 2) { self->signInByEmail (email, name); return; }
            const auto code = w->getTextEditorContents ("code").removeCharacters (" ");
            if (code.length() != 6 || ! code.containsOnly ("0123456789")) { self->askForCode (requestId, minutes, email, name, tr ("That is not six digits.")); return; }
            self->busy = true;
            self->updateButtons();
            self->status.setText (tr ("Signing in..."), dontSendNotification);
            self->ctx.library->emailFinish (requestId, code, [self, requestId, minutes, email, name] (Result res)
            {
                if (self == nullptr) return;
                self->busy = false;
                if (res.wasOk()) { self->refresh (tr ("Signed in as {name}. You can share now.", { { "name", self->ctx.library->signedInName().trimCharactersAtEnd (".") } })); self->shareIfAsked(); return; }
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
        if (busy) { status.setText (tr ("Wait for this to finish, then press Share again."), dontSendNotification); return; }
        if (ctx.library->isSignedIn()) { shareProgram(); return; }
        shareAfterSignIn = true;
        signInOrOut();
        if (shareAfterSignIn) status.setText (tr ("Sign in first: sharing needs it, so that whoever shares something can be held to it. Then the share form opens."), dontSendNotification);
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
        AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, tr ("Remove {name} from the library?", { { "name", entry.name } }),
                                      say (tr ("It leaves the library for everyone. Players who fetched it keep their copy, and so do you, under My sounds, if you kept one."),
                                           tr ("It leaves the library for everyone. Players who fetched it keep their copy, and so do you, under My effects, if you kept one."),
                                           tr ("It leaves the library for everyone. Players who fetched it keep their copy, and so do you, among your songs.")),
                                      tr ("Remove"), tr ("Cancel"), this, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), entry] (int result)
        {
            if (result != 1 || self == nullptr) return;
            self->busy = true;
            self->updateButtons();
            self->status.setText (tr ("Removing {name}...", { { "name", entry.name } }), dontSendNotification);
            self->ctx.library->remove (entry.id, [self, entry] (Result res)
            {
                if (self == nullptr) return;
                self->busy = false;
                if (res.failed()) { self->status.setText (tr ("Not removed: {why}", { { "why", res.getErrorMessage() } }), dontSendNotification); self->updateButtons(); return; }
                self->refresh (tr ("{name} is out of the library.", { { "name", entry.name } }));
            });
        }));
    }

    void shareFile()
    {
        chooser = std::make_unique<FileChooser> (say (tr ("A StageRig sound to share"), tr ("A set of effects to share"), tr ("A StageRig song to share")), myFolder(), "*" + ext());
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
            status.setText (tr (entry.song ? "{file} is a song: share it from the songs panel, Share... > Community library." : "{file} is not a song", { { "file", file.getFileName() } }), dontSendNotification);
            if (deleteAfter) file.deleteFile();
            return;
        }
        if (entry.effects != fx())
        {
            status.setText (tr (fx() ? "{file} is a sound: share it from Ready sound > Community library." : "{file} is a set of effects: share it from Add effect > Ready effects > Community library.", { { "file", file.getFileName() } }), dontSendNotification);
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

        if (song() && plays.length() > 300) plays = tr ("{n} plugins and instruments, which the library lists", { { "n", String (entry.plugins.size()) } });
        // What happens to it, what a player needs to play it, what goes with it, what does not
        StringArray said;
        if (existing)
            said.add (say (tr ("The sound you are on takes the place of {name} in the library, for everyone; its stars and downloads stay.", { { "name", entry.name } }),
                           tr ("The effects you are on take the place of {name} in the library, for everyone; its stars and downloads stay.", { { "name", entry.name } }),
                           tr ("Your song takes the place of {name} in the library, for everyone; its stars and downloads stay.", { { "name", entry.name } })));
        else
            said.add (say (tr ("Every player with StageRig will see it and can play it."), tr ("Every player with StageRig will see it and can add it to a sound, an input, a send or an output."),
                           tr ("Every player with StageRig, and anyone on the library's web page, will see it and can fetch it.")));
        if (plays.isNotEmpty())
            said.add (fx() ? tr ("To use it they need {plugins}.", { { "plugins", plays } }) : tr ("To play it they need {plugins}.", { { "plugins", plays } }));
        String words = said.joinIntoString (" ") + "\n\n"
                     + say (tr ("Its settings go with it; nothing about you does but your first name."), tr ("The effects go as they are set, with their knobs; nothing about you does but your first name."),
                            tr ("Its sounds, parts, tempo, key and notes go with it; nothing about you does but your first name."));
        if (song() && leftOut.isNotEmpty()) words << "\n\n" << leftOut;
        if (! ownLibraries.isEmpty())
            words << "\n\n" << trn (ownLibraries.size(), "It plays recordings from the sample library {libraries}. The recordings are not shared, only the sound: other players need the library too. Say where they can get it, and they are sent there.",
                                    "It plays recordings from the sample libraries {libraries}. The recordings are not shared, only the sound: other players need the libraries too. Say where they can get them, and they are sent there.",
                                    { { "libraries", ownLibraries.joinIntoString (", ") } });
        auto* w = new AlertWindow (existing ? tr ("Update {name}", { { "name", entry.name } }) : tr ("Share {name}", { { "name", entry.name } }), words, MessageBoxIconType::NoIcon);
        // A tick box as wide as its words, which the window makes room for
        auto widthFor = [] (const String& label) { return jlimit (520, 900, GlyphArrangement::getStringWidthInt (Font (FontOptions (15.0f)), label) + 40); };
        w->addTextEditor ("name", entry.name, song() ? tr ("Song") : tr ("Name"));
        if (song()) w->addTextEditor ("artist", entry.artist, tr ("Who it is by  (the artist players will look for)"));
        w->addComboBox ("kind", trAll (kindList()), say (tr ("Kind of sound"), tr ("Kind of effects"), tr ("Kind of song")));
        w->getComboBoxComponent ("kind")->setSelectedId (kindList().indexOf (entry.kind) + 1, dontSendNotification);
        w->addTextEditor ("about", entry.about, say (tr ("A sentence about it  (what it is for, how to play it)"), tr ("A sentence about it  (what it is for, what its knobs do)"), tr ("A sentence about it  (who plays what, what to watch for)")));
        ToggleButton* withCharts = nullptr;
        if (song() && ! entry.charts.isEmpty())
        {
            StringArray names;
            for (const auto& c : entry.charts) names.add (c.displayName());
            withCharts = new ToggleButton (trn (names.size(), "Share its chart too: {names}", "Share its {n} charts too: {names}", { { "names", names.joinIntoString (", ") } }));
            withCharts->setTooltip (names.joinIntoString ("\n"));
            withCharts->setToggleState (true, dontSendNotification);
            withCharts->setName ({});
            withCharts->setSize (widthFor (withCharts->getButtonText()), 24);
            w->addCustomComponent (withCharts);
        }
        for (int i = 0; i < ownLibraries.size(); ++i)
        {
            w->addTextEditor ("source" + String (i), ctx.library->sourceFor (ownLibraries[i]), tr ("Where to get {library}  (its web page; leave empty if you do not know)", { { "library", ownLibraries[i] } }));
            w->getTextEditor ("source" + String (i))->setTextToShowWhenEmpty ("https://...", textDim);
        }
        auto* tick = new ToggleButton (say (tr ("I made this sound, and I give it to everyone: public domain (CC0), no conditions."),
                                            tr ("I set these effects up, and I give the set to everyone: public domain (CC0), no conditions."),
                                            tr ("I set this song up, and I give its sounds and settings to everyone: public domain (CC0).")));
        tick->setName ({});              // or the window writes the same words above it, as the component's label
        tick->setSize (widthFor (tick->getButtonText()), 24);
        w->addCustomComponent (tick);
        perf::theme::focusTypingBox (*w);      // typing goes in the box straight away
        w->addButton (existing ? tr ("Update") : tr ("Share"), 1, KeyPress (KeyPress::returnKey));
        w->addButton (tr ("Cancel"), 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([self = SafePointer<LibraryComponent> (this), w, tick, withCharts, entry, file, deleteAfter, ownLibraries] (int result) mutable
        {
            std::unique_ptr<AlertWindow> owned (w);
            std::unique_ptr<ToggleButton> ownedTick (tick), ownedCharts (withCharts);
            if (self == nullptr) { if (deleteAfter) file.deleteFile(); return; }
            if (result != 1) { if (deleteAfter) file.deleteFile(); return; }
            if (! tick->getToggleState())
            {
                self->status.setText (tr ("Not shared: the library takes only what is given to everyone (tick the box)."), dontSendNotification);
                if (deleteAfter) file.deleteFile();
                return;
            }
            entry.name = w->getTextEditorContents ("name").trim().substring (0, 60);
            entry.kind = self->kindList()[jmax (0, w->getComboBoxComponent ("kind")->getSelectedItemIndex())];
            if (entry.song) entry.artist = w->getTextEditorContents ("artist").trim().substring (0, 80);
            if (withCharts != nullptr && ! withCharts->getToggleState()) entry.charts.clear();
            entry.about = w->getTextEditorContents ("about").trim().substring (0, 300);
            if (entry.name.isEmpty()) { self->status.setText (tr ("Not shared: it needs a name."), dontSendNotification); if (deleteAfter) file.deleteFile(); return; }
            for (int i = 0; i < ownLibraries.size(); ++i)
            {
                const auto typed = w->getTextEditorContents ("source" + String (i)).trim();
                const auto address = Library::tidyAddress (typed);
                if (typed.isNotEmpty() && address.isEmpty())
                {
                    self->status.setText (tr ("Not shared: \"{typed}\" is not a web address. Give the page for {library} as https://..., or leave it empty.", { { "typed", typed }, { "library", ownLibraries[i] } }), dontSendNotification);
                    if (deleteAfter) file.deleteFile();
                    return;
                }
                self->ctx.library->rememberSource (ownLibraries[i], address);
                for (auto& p : entry.plugins) if (p.library == ownLibraries[i]) p.source = address;
            }
            self->busy = true;
            self->updateButtons();
            const bool replacing = entry.id.isNotEmpty();
            self->status.setText (tr (replacing ? "Updating {name}..." : "Sharing {name}...", { { "name", entry.name } }), dontSendNotification);
            auto finished = [self, entry, file, deleteAfter, replacing] (Result res)
            {
                if (deleteAfter) file.deleteFile();
                if (self == nullptr) return;
                self->busy = false;
                if (res.failed()) { self->status.setText (tr (replacing ? "Not updated: {why}" : "Not shared: {why}", { { "why", res.getErrorMessage() } }), dontSendNotification); self->updateButtons(); return; }
                self->refresh (! replacing ? tr ("Shared. Thank you: {name} is in the library for everyone.", { { "name", entry.name } })
                                         : tr (entry.song ? "Updated: {name} in the library is now your song as it is." : "Updated: {name} in the library is now what you are on.", { { "name", entry.name } }));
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
    Rectangle<int> buttonRow, signRow;      // where the buttons go (layOutButtons)
    TextEditor search;
    ComboBox kinds;
    TextButton refreshBtn { tr ("Refresh") }, useBtn { tr ("Use") }, keepBtn { tr ("Keep for later") }, installBtn, reportBtn { tr ("Report...") },
               updateBtn { tr ("Update with this sound...") }, removeBtn { tr ("Remove it...") },
               signBtn, shareBtn { tr ("Share this sound...") }, shareFileBtn { tr ("Share a sound file...") };
    ListBox list;
    std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
class LibraryDocumentWindow : public DocumentWindow
{
public:
    explicit LibraryDocumentWindow (const LibraryWindow::Context& ctx) : DocumentWindow (tr ("Community library"), bgDark, DocumentWindow::allButtons)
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

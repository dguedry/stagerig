#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace perf
{

/** The community library: ready sounds players share. A Cloudflare Worker
    keeps the index and the files and answers a small JSON API; the web page
    at stagerig.org/library uses the same one. stagerig.org's
    library/SCHEMA.md is the one description of it.

    Anyone may browse and download. Sharing, starring and reporting need a
    Google sign-in, so that whoever shares something can be held to it;
    everything shared is CC0.

    All network work runs on one background thread; every callback comes on
    the message thread. Callers that may be gone by then hold a SafePointer.

    STAGERIG_LIBRARY_EMULATOR=1 in the environment points everything at a
    Worker running here (wrangler dev, 127.0.0.1:8787, with DEV_FAKE_GOOGLE),
    where sign-in is a fake test account and no browser opens. The test and
    the UI check use it. */
class Library : private juce::Thread
{
public:
    explicit Library (juce::PropertiesFile& settings);
    ~Library() override;

    /** Whether there is a library to talk to. */
    static bool isConfigured();
    static bool usingEmulator();

    /** A plugin a sound plays through. `id` is its file or identifier as
        StageRig knows it (an LV2 URI, a VST3 path, an SFZ file's name), so
        whether this computer has it can be told without a scan; empty in
        entries from before it was kept. */
    struct Plugin
    {
        juce::String name, format, maker, id; bool bridged = false; juce::String stableId;
        /** A sampled instrument's library, by its folder's name ("VSCO 2 CE"), and a
            web address its sharer gave for getting it; both empty when not known. The
            recordings never travel with a sound: a player needs the library itself. */
        juce::String library, source;
    };   // bridged: a Windows plugin, through yabridge (vstenv) on the sharer's computer; stableId: SoundFiles::stableId

    struct Entry
    {
        juce::String id, name, kind, about, uploaderName, stagerigVersion;
        juce::Array<Plugin> plugins;
        int size = 0, downloads = 0, stars = 0, notes = 0;
        juce::Time createdAt;
        bool hidden = false, starred = false, mine = false;
        bool effects = false;      // a set of effects (a .stagerig-effects), not a sound

        /** A song (a .stagerig-song): who it is by, and what the list shows of it. */
        bool song = false;
        juce::String artist;
        double tempo = 0.0;                                             // 0: it names none
        int keyRoot = -1, keyMode = 0;                                  // as SongDef has them
        juce::StringArray parts;
        struct Keyboard { juce::String name; juce::StringArray sounds; };
        juce::Array<Keyboard> keyboards;
        /** Its charts. The library keeps each as a file of its own, so one can be
            left out of a share, or taken down, without the song. */
        struct Chart { juce::String id, name, title; int size = 0; juce::String displayName() const { return title.isNotEmpty() ? title : name; } };
        juce::Array<Chart> charts;
    };

    /** What the library holds: the three are shared, listed and fetched alike. */
    enum class What { sounds, effects, songs };

    /** The kinds of song, as the library has them. */
    static juce::StringArray songKinds();

    using Done = std::function<void (juce::Result)>;

    /** Every sound anyone may see, newest first (and, signed in, which are
        yours and which you starred); or the sets of effects, or the songs. */
    void list (std::function<void (juce::Result, juce::Array<Entry>)> done, What = What::sounds);

    /** Saves the sound's file to `dest` (made or replaced); the library counts the download.
        A song is made into its file here, with the charts the library has of it. */
    void download (const Entry&, const juce::File& dest, Done done);

    // --- sharing: needs sign-in ------------------------------------------------------
    bool isSignedIn() const;
    juce::String signedInName() const;
    juce::String signedInUid() const;

    /** Signs in with Google: opens the browser to Google's sign-in page, which
        sends the player back to a page StageRig serves on 127.0.0.1 for a
        moment; Google's answer is traded for a library session, kept in the
        settings until signOut(). In the emulator: a fixed test account. */
    void signIn (Done done);
    void signOut();

    /** Signing in with a code sent by email, for people without a Google
        account: what this library offers (an older one, or one that cannot
        send right now, offers Google alone); the code asked for an address
        (`name` is used only at that address's first sign-in); the code typed
        in, which signs in like Google does. `minutes` is how long the code is
        good for; `devCode` comes only from a library in development. */
    void signInWays (std::function<void (bool google, bool email)> done);
    void emailStart (const juce::String& email, const juce::String& name, std::function<void (juce::Result, juce::String requestId, int minutes, juce::String devCode)> done);
    void emailFinish (const juce::String& requestId, const juce::String& code, Done done);

    /** Shares the sound in `file` (a .stagerig-sound), as the entry describes
        it (name, kind, about, plugins). The file goes with the entry's name,
        kind and sentence written into it, so what is listed and what opens agree.
        A song's charts go too, those that are in entry.charts; if one does not
        arrive, the song is taken out again and nothing is shared. */
    void share (const juce::File& file, Entry entry, std::function<void (juce::Result, juce::String id)> done);

    /** Puts the sound in `file` in place of one you shared (entry.id): the
        file and all that describes it change; its id, stars and downloads stay. */
    void replace (const juce::File& file, Entry entry, Done done);

    /** Takes a sound you shared out of the library. */
    void remove (const juce::String& id, Done done);

    /** Stars a sound, or takes the star back. */
    void star (const juce::String& id, bool on, Done done);

    /** Reports a sound to the library's keepers. */
    void report (const juce::String& id, const juce::String& reason, Done done);

    /** A note under a sound: a line or two from a player (how it plays, what
        it wants), and the one answer whoever shared the sound may give it. */
    struct Note
    {
        juce::String id, name, text;
        juce::Time createdAt;
        bool mine = false, bySharer = false;
        juce::String answerId, answerName, answer;     // answerId empty: not answered
        bool answerMine = false;
    };
    /** A sound's notes, oldest first; `canAnswer`: you shared the sound. Anyone may read them. */
    void notes (const juce::String& soundId, std::function<void (juce::Result, juce::Array<Note>, bool canAnswer)> done);
    /** Writes a note (500 letters at most); with `answerTo`, the sharer's answer to that note. */
    void addNote (const juce::String& soundId, const juce::String& text, const juce::String& answerTo, Done done);
    /** Takes back a note you wrote (its answer goes with it). */
    void removeNote (const juce::String& noteId, Done done);
    void reportNote (const juce::String& noteId, const juce::String& reason, Done done);
    static juce::Array<Note> notesFromJson (const juce::var& answer, bool& canAnswer);

    /** The plugins a sound file plays through (stand-ins left out), for an
        entry; the sound's own name/kind/about too. Reads the file only: which
        library a sampled instrument is from is for the caller to add. */
    static Entry describe (const juce::File& soundFile, juce::Result& error);

    /** What a shared file says: a sound's or a set of effects' JSON, or a song's song.json. */
    static juce::String textOf (const juce::File&);
    /** A song's file: its song.json, and the charts in `folder` by the names given. */
    static bool writeSongFile (const juce::File& dest, const juce::String& songJson, const juce::File& folder, const juce::StringArray& charts);

    /** The web address this player last gave for getting a sample library, and keeping one. */
    juce::String sourceFor (const juce::String& library) const;
    void rememberSource (const juce::String& library, const juce::String& address);
    /** An address as typed made one to open ("pianobook.co.uk/x" gets its https://), or empty when it is not one. */
    static juce::String tidyAddress (const juce::String& typed);
    /** Whether a library's folder is one of StageRig Sounds' packs. */
    static bool isSoundsPack (const juce::String& library);

    /** What Google's browser came back with on the loopback page, "GET /?state=...&code=... HTTP/1.1":
        fills the code and state and returns nothing, or a sentence saying what was wrong. */
    static juce::String codeFromRequestLine (const juce::String& requestLine, const juce::String& expectedState, juce::String& code, juce::String& gotState);

    // --- the wire, for the test ------------------------------------------------------
    /** An entry as the API lists it. */
    static Entry entryFromJson (const juce::var&);
    /** What POST /v1/sounds (and PUT /v1/sounds/{id}) is sent for an entry and its file's text. */
    static juce::var shareBody (const Entry&, const juce::String& fileText, const juce::String& version);
    /** The file's text with the entry's name, kind and sentence written into it,
        and its plugins' paths cut to the files' names: a path is the sharer's
        computer's (and names its user), and a plugin is found by its name elsewhere.
        A sampled instrument gets its place in its library instead (the entry's
        `id` for it), which finds the same one where several share a name. */
    static juce::String fileTextFor (const juce::String& fileText, const Entry&);

private:
    struct Config;
    static const Config& config();

    struct Job { std::function<void()> run; };
    void run() override;
    void post (std::function<void()> work);
    static void onMessageThread (std::function<void()> f);

    /** One request to the library. `method` GET/POST/PUT/PATCH/DELETE; `body`
        JSON for the writing ones. Returns the status, -1 for no answer, and
        the answer's text. The session goes along when there is one. */
    int call (const juce::String& path, const juce::String& method, const juce::String& body, juce::String& response) const;
    /** A song's charts, each sent as it is; what went wrong, or nothing. */
    juce::String sendCharts (const juce::File& songFile, const Entry&, const juce::String& id) const;
    int send (const juce::File& file, const Entry&, const juce::String& path, const juce::String& method, juce::String& response, juce::String& why) const;
    static int request (const juce::String& url, const juce::String& method, const juce::String& body,
                        const juce::String& contentType, const juce::StringArray& headers, juce::String& response);
    static int requestToFile (const juce::String& url, const juce::File& dest);
    static juce::String errorText (int status, const juce::String& response);

    juce::Result googleSignInInBrowser (juce::var& sessionRequest);
    void remember (const juce::String& session, const juce::String& uid, const juce::String& name);

    juce::PropertiesFile& settings;
    juce::CriticalSection jobLock;
    std::vector<Job> jobs;
    juce::WaitableEvent wake;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Library)
};

} // namespace perf

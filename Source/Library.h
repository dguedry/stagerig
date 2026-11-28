#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>

namespace perf
{

/** The community library: ready sounds players share, kept in Firebase
    (Firestore for the index, Storage for the files) and talked to over its
    REST APIs. The web page at stagerig.org/library reads and writes the same
    data; stagerig.org's library/SCHEMA.md is the one description of it.

    Anyone may browse and download. Sharing needs a Google sign-in, so that
    whoever shares something can be held to it; everything shared is CC0.

    All network work runs on one background thread; every callback comes on
    the message thread. Callers that may be gone by then hold a SafePointer.

    STAGERIG_LIBRARY_EMULATOR=1 in the environment points everything at
    Firebase's local emulator (project demo-stagerig, the ports library/
    firebase.json gives), where sign-in is a fake test account and no browser
    opens. The test and the UI check use it. */
class Library : private juce::Thread
{
public:
    explicit Library (juce::PropertiesFile& settings);
    ~Library() override;

    /** Whether there is a library to talk to: the real project is set, or the
        emulator is asked for. Until the Firebase project exists the UI says
        the library is not open yet rather than failing on a blank address. */
    static bool isConfigured();
    static bool usingEmulator();

    /** A plugin a sound plays through. `id` is its file or identifier as
        StageRig knows it (an LV2 URI, a VST3 path, an SFZ file's name), so
        whether this computer has it can be told without a scan; empty in
        entries from before it was kept. */
    struct Plugin { juce::String name, format, maker, id; };

    struct Entry
    {
        juce::String id, name, kind, about, uploaderName, filePath;
        juce::Array<Plugin> plugins;
        int size = 0, downloads = 0, stars = 0;
        juce::Time createdAt;
        bool hidden = false;
    };

    using Done = std::function<void (juce::Result)>;

    /** Every sound anyone may see, newest first. */
    void list (std::function<void (juce::Result, juce::Array<Entry>)> done);

    /** Saves the sound's file to `dest` (made or replaced) and counts the download. */
    void download (const Entry&, const juce::File& dest, Done done);

    // --- sharing: needs sign-in ------------------------------------------------------
    bool isSignedIn() const;
    juce::String signedInName() const;
    juce::String signedInUid() const;

    /** Signs in with Google: opens the browser to Google's sign-in page, which
        sends the player back to a page StageRig serves on 127.0.0.1 for a
        moment; then Firebase. The sign-in is remembered (a refresh token in
        the settings) until signOut(). In the emulator: a fixed test account. */
    void signIn (Done done);
    void signOut();

    /** Shares the sound in `file` (a .stagerig-sound), as the entry describes
        it (name, kind, about, plugins): the file goes to Storage, the entry to
        the index. The uploader's name and the licence are filled in here. */
    void share (const juce::File& file, Entry entry, std::function<void (juce::Result, juce::String id)> done);

    /** Reports a sound to the library's keepers. */
    void report (const juce::String& id, const juce::String& reason, Done done);

    /** The plugins a sound file plays through (stand-ins left out), for an
        entry; the sound's own name/kind/about too. Reads the file only. */
    static Entry describe (const juce::File& soundFile, juce::Result& error);

    // --- the wire, for the test ------------------------------------------------------
    /** A Firestore document (REST JSON) as an Entry. */
    static Entry entryFromDocument (const juce::var& document);
    /** An Entry as Firestore REST `fields` (no createdAt: a transform sets it). */
    static juce::var fieldsFromEntry (const Entry&, const juce::String& uid, const juce::String& uploaderName, const juce::String& version);

private:
    struct Config;
    static const Config& config();

    struct Job { std::function<void()> run; };
    void run() override;
    void post (std::function<void()> work);
    static void onMessageThread (std::function<void()> f);

    /** One HTTPS request. `method` GET/POST/PATCH/DELETE; `body` sent for the
        others with `contentType`. Returns the status code, -1 for no answer. */
    static int request (const juce::String& url, const juce::String& method, const juce::String& body,
                        const juce::String& contentType, const juce::StringArray& headers, juce::String& response);
    /** The same, into a file (a download). */
    static int requestToFile (const juce::String& url, const juce::File& dest);

    juce::Result ensureToken (juce::String& idToken);          // refreshes when the hour is up
    juce::Result signInWithGoogleIdToken (const juce::String& googleIdToken);
    juce::Result googleSignInInBrowser (juce::String& googleIdToken);
    void remember (const juce::String& refreshToken, const juce::String& uid, const juce::String& name);

    juce::PropertiesFile& settings;
    juce::CriticalSection jobLock;
    std::vector<Job> jobs;
    juce::WaitableEvent wake;

    juce::CriticalSection tokenLock;
    juce::String idToken;
    juce::Time tokenGot;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Library)
};

} // namespace perf

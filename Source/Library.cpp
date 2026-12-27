#include "Library.h"
#include "I18n.h"
#include "OpenOutside.h"
#include "ClapPluginFormat.h"
#include "PluginId.h"
#include "Model.h"

#include <juce_cryptography/juce_cryptography.h>
#include "SoundsPacks.h"

static const char* const samplerFormat = "SFZ";      // SamplerPluginFormat::getFormatName(), which this file is built without

namespace perf
{
using namespace juce;

//==============================================================================
// Where the library lives
//==============================================================================
struct Library::Config
{
    String base;                              // ".../v1"
    String oauthClientId;                     // Google's desktop OAuth client for the sign-in
    bool emulator = false;
};

/* The Worker's address, and Google's desktop OAuth client. The client id is
   public by design; the client secret Google issues with it is not here or in
   this program at all -- StageRig only gets the sign-in code from Google, and
   the Worker (which holds the secret) trades it for the tokens. */
static const char* const kLibraryUrl = "https://library.stagerig.org";
static const char* const kOAuthClientId = "675919577227-3vvbh4nveuk6ieha1m0qgr50qb7hqlgk.apps.googleusercontent.com";

const Library::Config& Library::config()
{
    static const Config c = []
    {
        Config x;
        x.emulator = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_EMULATOR", "").isNotEmpty();
        if (x.emulator)
        {
            const auto host = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_URL", "http://127.0.0.1:8787");
            x.base = host + "/v1";
        }
        else
        {
            x.base = String (kLibraryUrl) + "/v1";
            x.oauthClientId = kOAuthClientId;
        }
        return x;
    }();
    return c;
}

bool Library::isConfigured()  { return config().base.isNotEmpty(); }
bool Library::usingEmulator() { return config().emulator; }

//==============================================================================
namespace
{
    var obj (std::initializer_list<std::pair<const char*, var>> props)
    {
        auto* o = new DynamicObject();
        for (const auto& p : props) o->setProperty (p.first, p.second);
        return var (o);
    }
    String str (const var& v, const char* name) { return v.getProperty (name, var()).toString(); }
}

String Library::errorText (int status, const String& response)
{
    // The library answers in English: what it says to a player is translated here, and anything else shown as it came
    static const auto said = trNames ("Sign in first",
                                  "Sign in again",
                                  "Your sign-in has run out: sign in again",
                                  "That sign-in has expired: sign in again",
                                  "Could not reach Google to check the sign-in",
                                  "Google did not sign this (try signing in again)",
                                  "There is no such sound",
                                  "There is no such song",
                                  "There is no such chart",
                                  "There is no such note",
                                  "There is no such note to answer",
                                  "The sound's file is missing",
                                  "This is too big to share",
                                  "This sound is too big to share (over 1 MB)",
                                  "The song's charts are too big to share together (over 25 MB)",
                                  "That chart's name cannot be used",
                                  "That is not a kind of chart StageRig shows",
                                  "This account cannot share",
                                  "This account cannot write notes",
                                  "Only whoever shared it can replace it",
                                  "Only whoever shared it can remove it",
                                  "Only whoever wrote it can remove it",
                                  "Only whoever shared the sound can answer a note",
                                  "That note has its answer already",
                                  "Signing in by email is not set up on this library",
                                  "Signing in by email is not available right now: sign in with Google, or try again later",
                                  "That does not look like an email address",
                                  "That address has been sent several codes already: use the newest one, or try again later",
                                  "The library has sent all the sign-in mail it can today: use Google, or try again tomorrow",
                                  "The sign-in mail could not be sent: check the address, or try again in a little while",
                                  "That code has run out: ask for a new one",
                                  "Too many wrong codes: ask for a new one",
                                  "That is not the code in the mail: check it and try again",
                                  "Something went wrong in the library");
    if (const auto msg = str (JSON::parse (response), "error"); msg.isNotEmpty()) return said.contains (msg) ? tr (msg) : msg;
    if (status < 0) return tr ("no answer from the library (are you online?)");
    return tr ("the library answered {status}", { { "status", String (status) } });
}

//==============================================================================
// Entries on the wire
//==============================================================================
Library::Entry Library::entryFromJson (const var& v)
{
    Entry e;
    e.id = str (v, "id");
    e.name = str (v, "name");
    e.kind = str (v, "kind");
    e.about = str (v, "about");
    e.uploaderName = str (v, "uploaderName");
    e.stagerigVersion = str (v, "stagerigVersion");
    e.size = (int) v.getProperty ("size", 0);
    e.downloads = (int) v.getProperty ("downloads", 0);
    e.stars = (int) v.getProperty ("stars", 0);
    e.notes = (int) v.getProperty ("notes", 0);
    e.hidden = (bool) v.getProperty ("hidden", false);
    e.starred = (bool) v.getProperty ("starred", false);
    e.mine = (bool) v.getProperty ("mine", false);
    e.createdAt = Time::fromISO8601 (str (v, "createdAt"));
    e.effects = str (v, "what") == "effects";
    e.song = str (v, "what") == "song";
    if (e.song)
    {
        e.artist = str (v, "artist");
        const auto facts = v.getProperty ("song", var());
        e.tempo = (double) facts.getProperty ("tempo", 0.0);
        e.keyRoot = jlimit (-1, 11, (int) facts.getProperty ("key", -1));
        e.keyMode = jmax (0, (int) facts.getProperty ("keyMode", 0));
        if (auto* ps = facts.getProperty ("parts", var()).getArray()) for (const auto& p : *ps) e.parts.add (p.toString());
        if (auto* ks = facts.getProperty ("keyboards", var()).getArray())
            for (const auto& k : *ks)
            {
                Entry::Keyboard kb { str (k, "name"), {} };
                if (auto* ss = k.getProperty ("sounds", var()).getArray()) for (const auto& s : *ss) kb.sounds.add (s.toString());
                e.keyboards.add (kb);
            }
        if (auto* cs = v.getProperty ("charts", var()).getArray())
            for (const auto& c : *cs) e.charts.add ({ str (c, "id"), str (c, "name"), str (c, "title"), (int) c.getProperty ("size", 0) });
    }
    if (auto* ps = v.getProperty ("plugins", var()).getArray())
        for (const auto& p : *ps)
            e.plugins.add ({ str (p, "name"), str (p, "format"), str (p, "maker"), str (p, "id"), (bool) p.getProperty ("bridged", false), str (p, "stableId"),
                             str (p, "library"), tidyAddress (str (p, "source")) });
    return e;
}

var Library::shareBody (const Entry& e, const String& fileText, const String& version)
{
    Array<var> plugins;
    for (const auto& p : e.plugins)
    {
        auto m = obj ({ { "name", p.name }, { "format", p.format }, { "maker", p.maker } });
        if (p.id.isNotEmpty()) m.getDynamicObject()->setProperty ("id", p.id.substring (0, 500));
        if (p.bridged) m.getDynamicObject()->setProperty ("bridged", true);
        if (p.stableId.isNotEmpty()) m.getDynamicObject()->setProperty ("stableId", p.stableId.substring (0, 200));
        if (p.library.isNotEmpty()) m.getDynamicObject()->setProperty ("library", p.library.substring (0, 120));
        if (p.source.isNotEmpty()) m.getDynamicObject()->setProperty ("source", p.source.substring (0, 300));
        plugins.add (m);
    }
    auto body = obj ({ { "name", e.name.substring (0, 60) },
                       { "kind", e.kind },
                       { "about", e.about.substring (0, 300) },
                       { "plugins", var (plugins) },
                       { "stagerigVersion", version },
                       { "file", fileText } });
    if (e.song) body.getDynamicObject()->setProperty ("artist", e.artist.substring (0, 80));
    return body;
}

StringArray Library::songKinds()
{
    return trNames ("Pop", "Rock", "Soul and funk", "Blues", "Jazz", "Country and folk", "Gospel and worship", "Latin", "Electronic", "Classical", "Stage and screen", "Other");
}

//==============================================================================
// A song's file: a zip, with song.json and the charts (SongFiles.h)
//==============================================================================
static bool isSongFile (const File& f) { return f.hasFileExtension (".stagerig-song"); }

String Library::textOf (const File& f)
{
    if (! isSongFile (f)) return f.loadFileAsString();
    ZipFile zip (f);
    const auto* entry = zip.getEntry ("song.json");
    if (entry == nullptr || entry->uncompressedSize > 64 * 1024 * 1024) return {};
    std::unique_ptr<InputStream> in (zip.createStreamForEntry (*entry));
    return in != nullptr ? in->readEntireStreamAsString() : String();
}

bool Library::writeSongFile (const File& dest, const String& songJson, const File& folder, const StringArray& charts)
{
    ZipFile::Builder zip;
    zip.addEntry (std::make_unique<MemoryInputStream> (songJson.toRawUTF8(), songJson.getNumBytesAsUTF8(), true), 6, "song.json", Time::getCurrentTime());
    for (const auto& name : charts) zip.addFile (folder.getChildFile (name), 6, "charts/" + name);
    if (! dest.getParentDirectory().createDirectory()) return false;
    TemporaryFile tmp (dest);
    {
        FileOutputStream out (tmp.getFile());
        if (! out.openedOk() || ! zip.writeToStream (out, nullptr)) return false;
        out.flush();
        if (out.getStatus().failed()) return false;
    }
    return tmp.overwriteTargetFileWithTemporary();
}

/** The controllers every keyboard has as the same thing: the wheel, breath, the foot
    controller, expression, and the sustain pedal and its neighbours. */
static bool everyonesController (int cc) { return cc == 1 || cc == 2 || cc == 4 || cc == 11 || (cc >= 64 && cc <= 67); }

/** The sharer's own controllers out of a file, wherever it has them (a sound, a set
    of effects, each of a song's sounds): the slider somebody taught is on their
    keyboard, and on another's the same number does something else. A panel knob stays
    without its controller; a mapping is nothing but one, and goes. Pitch bend, pressure
    and everyonesController() stay. */
static void withoutOwnControllers (const var& v)
{
    if (auto* list = v.getArray()) { for (const auto& x : *list) withoutOwnControllers (x); return; }
    auto* o = v.getDynamicObject();
    if (o == nullptr) return;
    if (auto* knobs = o->getProperty ("panel").getArray())
        for (const auto& k : *knobs)
            if (auto* knob = k.getDynamicObject(); knob != nullptr && knob->hasProperty ("cc"))
                if (! everyonesController ((int) knob->getProperty ("cc")))
                {
                    knob->removeProperty ("cc");
                    knob->removeProperty ("latch");          // how that button behaves: the next one may not
                }
    if (auto* maps = o->getProperty ("mappings").getArray())
        maps->removeIf ([] (const var& m) { return (int) m.getProperty ("source", 0) == (int) MappingDef::Source::CC && ! everyonesController ((int) m.getProperty ("number", 1)); });
    for (const auto& p : o->getProperties()) withoutOwnControllers (p.value);
}

String Library::fileTextFor (const String& fileText, const Entry& e)
{
    auto v = JSON::parse (fileText);
    auto* o = v.getDynamicObject();
    if (o == nullptr) return fileText;
    withoutOwnControllers (v);
    o->setProperty ("name", e.name.substring (0, 60));
    o->setProperty ("kind", e.kind);
    if (e.song) o->setProperty ("artist", e.artist.substring (0, 80));
    o->removeProperty ("libraryId");          // which entry a fetched copy came from: this computer's note, not the sharer's
    if (e.about.isNotEmpty()) o->setProperty ("about", e.about.substring (0, 300)); else o->removeProperty ("about");
    const auto program = v.getProperty ("program", var());
    if (auto* po = program.getDynamicObject()) po->setProperty ("name", e.name.substring (0, 60));
    auto strip = [&e] (var holder)
    {
        auto* ho = holder.getDynamicObject();
        if (ho == nullptr) return;
        auto xml = parseXML (ho->getProperty ("plugin").toString());
        if (xml == nullptr) return;
        const auto id = xml->getStringAttribute ("file");
        const auto path = ClapPluginFormat::pathFromIdentifier (id);        // a CLAP's carries its plugin id after the path
        if (! File::isAbsolutePath (path)) return;
        // A sampled instrument: its place in its library, which the entry holds, so the same one is found elsewhere
        if (xml->getStringAttribute ("format") == samplerFormat)
            for (const auto& p : e.plugins)
                if (p.format == samplerFormat && p.name == xml->getStringAttribute ("name") && p.id.containsChar ('/') && ! File::isAbsolutePath (p.id))
                {
                    xml->setAttribute ("file", p.id);
                    ho->setProperty ("plugin", xml->toString (XmlElement::TextFormat().singleLine()));
                    return;
                }
        xml->setAttribute ("file", File (path).getFileName() + id.substring (path.length()));
        ho->setProperty ("plugin", xml->toString (XmlElement::TextFormat().singleLine()));
    };
    auto chain = [&] (var effects) { if (auto* arr = effects.getArray()) for (const auto& ev : *arr) strip (ev); };
    if (auto* slots = program.getProperty ("slots", var()).getArray())
        for (const auto& sv : *slots)
        {
            strip (sv);
            chain (sv.getProperty ("effects", var()));
            chain (sv.getProperty ("midiEffects", var()));
            // A preset file or a soundfont picked from this computer's folders: its name goes, not where it is kept
            if (auto* so = sv.getDynamicObject())
                for (const char* key : { "soundFile", "soundfont" })
                    if (const auto path = so->getProperty (key).toString(); File::isAbsolutePath (path))
                        so->setProperty (key, File (path).getFileName());
        }
    chain (program.getProperty ("effects", var()));
    if ((int) v.getProperty ("stagerigEffects", 0) >= 1) chain (v.getProperty ("effects", var()));
    /* And whatever else names the home folder, now or in a field added
       later: the folder's name is the player's, and the file is public. */
    const auto home = File::getSpecialLocation (File::userHomeDirectory).getFullPathName();
    std::function<void (var&)> scrub = [&] (var& x)
    {
        if (x.isString()) { if (home.length() > 1 && x.toString().contains (home)) x = x.toString().replace (home, "~"); }
        else if (auto* arr = x.getArray()) { for (auto& item : *arr) scrub (item); }
        else if (auto* obj = x.getDynamicObject())
            for (auto& prop : obj->getProperties()) { auto value = prop.value; scrub (value); obj->setProperty (prop.name, value); }
    };
    scrub (v);
    return JSON::toString (v);
}

String Library::tidyAddress (const String& typed)
{
    auto a = typed.trim();
    if (a.isEmpty() || a.containsAnyOf (" \t\r\n\"<>")) return {};
    // Nothing a shell could read as a command: the address is opened on other players' computers.
    if (a.containsAnyOf ("'`$\\;|(){}")) return {};
    if (! a.startsWithIgnoreCase ("http://") && ! a.startsWithIgnoreCase ("https://"))
    {
        if (a.contains ("://") || ! a.upToFirstOccurrenceOf ("/", false, false).containsChar ('.')) return {};     // another scheme, or not a site's name
        a = "https://" + a;
    }
    a = a.substring (0, 300);
    return OpenOutside::isWebAddress (a) ? a : String();
}

bool Library::isSoundsPack (const String& library)
{
    for (const auto& pack : SoundsPacks::packs()) if (pack.folder.equalsIgnoreCase (library)) return true;
    return false;
}

String Library::sourceFor (const String& library) const
{
    return tidyAddress (settings.getValue ("librarySource." + library.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789")));
}

void Library::rememberSource (const String& library, const String& address)
{
    const auto key = "librarySource." + library.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");
    if (tidyAddress (address).isEmpty()) settings.removeValue (key); else settings.setValue (key, tidyAddress (address));
    settings.saveIfNeeded();
}

Library::Entry Library::describe (const File& soundFile, Result& error)
{
    Entry e;
    const auto v = JSON::parse (textOf (soundFile));
    e.effects = v.isObject() && (int) v.getProperty ("stagerigEffects", 0) >= 1;
    e.song = v.isObject() && (int) v.getProperty ("stagerigSong", 0) >= 1;
    if (! v.isObject() || (! e.effects && ! e.song && (int) v.getProperty ("stagerigSound", 0) < 1))
    {
        error = Result::fail (tr ("{file} is not a StageRig sound, set of effects or song", { { "file", soundFile.getFileName() } }));
        return e;
    }
    error = Result::ok();
    e.name = v.getProperty ("name", soundFile.getFileNameWithoutExtension()).toString();
    e.kind = str (v, "kind");
    e.about = str (v, "about");
    e.size = (int) soundFile.getSize();
    auto add = [&] (const PluginDescription& d)
    {
        if (d.name.isEmpty()) return;
        for (const auto& p : e.plugins) if (p.name == d.name && p.format == d.pluginFormatName) return;
        // A path is this computer's (and names its user): the file's name goes, and finds the plugin on another
        const auto id = File::isAbsolutePath (d.fileOrIdentifier) ? File (d.fileOrIdentifier).getFileName() : d.fileOrIdentifier;
        // Through yabridge (PluginHost::isWineBridged's rule): a Windows plugin, which the library says, so a player without it is pointed at vstenv
        const bool bridged = File::isAbsolutePath (d.fileOrIdentifier) && d.fileOrIdentifier.containsIgnoreCase ("/yabridge/");
        e.plugins.add ({ d.name, d.pluginFormatName, d.manufacturerName, id, bridged, stablePluginId (d), {}, {} });
    };
    auto effects = [&] (const var& chain)
    {
        if (auto* arr = chain.getArray())
            for (const auto& ev : *arr)
                if (ev.hasProperty ("plugin") && str (ev, "kind").isEmpty())
                    add (EffectDef::fromVar (ev).plugin);        // its orElse stand-ins are not what it plays
    };
    auto wholeSound = [&] (const var& program)
    {
        if (auto* slots = program.getProperty ("slots", var()).getArray())
            for (const auto& sv : *slots)
            {
                const auto s = SlotDef::fromVar (sv);
                if (s.kind == SlotDef::Kind::plugin) add (s.plugin);
                effects (sv.getProperty ("effects", var()));
                effects (sv.getProperty ("midiEffects", var()));     // an arpeggiator that is a plugin is needed too
            }
        effects (program.getProperty ("effects", var()));
    };
    wholeSound (v.getProperty ("program", var()));
    if (e.effects) effects (v.getProperty ("effects", var()));      // a set of effects: the file is the chain
    if (e.song)
    {
        e.artist = str (v, "artist");
        if (auto* keyboards = v.getProperty ("keyboards", var()).getArray())
            for (const auto& k : *keyboards)
                if (auto* sounds = k.getProperty ("sounds", var()).getArray())
                    for (const auto& p : *sounds) wholeSound (p);
        ZipFile zip (soundFile);
        if (auto* charts = v.getProperty ("song", var()).getProperty ("charts", var()).getArray())
            for (const auto& c : *charts)
            {
                const auto name = str (c, "file");
                bool listed = false;                       // one file on two stands goes once
                for (const auto& have : e.charts) listed = listed || have.name == name;
                if (const auto* in = zip.getEntry ("charts/" + name); in != nullptr && name.isNotEmpty() && ! listed)
                    e.charts.add ({ {}, name, str (c, "title"), (int) jmin ((int64) 0x7fffffff, (int64) in->uncompressedSize) });
            }
    }
    return e;
}

//==============================================================================
// HTTP
//==============================================================================
int Library::request (const String& url, const String& method, const String& body, const String& contentType,
                      const StringArray& headers, String& response)
{
    URL u (url);
    const bool hasBody = method != "GET";
    if (hasBody) u = u.withPOSTData (body);
    String extra;
    if (hasBody) extra << "Content-Type: " << contentType << "\r\n";
    for (const auto& h : headers) extra << h << "\r\n";
    int status = -1;
    // The body is the POST data as given; the address keeps its parameters (inPostData would move them into the body)
    const auto opts = URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                          .withExtraHeaders (extra).withConnectionTimeoutMs (20000).withStatusCode (&status).withNumRedirectsToFollow (0)
                          .withHttpRequestCmd (hasBody && method != "POST" ? method : String());
    if (auto stream = u.createInputStream (opts))
        response = stream->readEntireStreamAsString();
    return status;
}

int Library::requestToFile (const String& url, const File& dest)
{
    int status = -1;
    auto opts = URL::InputStreamOptions (URL::ParameterHandling::inAddress).withConnectionTimeoutMs (20000).withStatusCode (&status);
    auto stream = URL (url).createInputStream (opts);
    if (stream == nullptr || status != 200) return status;
    dest.getParentDirectory().createDirectory();
    TemporaryFile tmp (dest);
    {
        FileOutputStream out (tmp.getFile());
        if (! out.openedOk() || out.writeFromInputStream (*stream, -1) < 0) return -2;
    }
    return tmp.overwriteTargetFileWithTemporary() ? 200 : -2;
}

int Library::call (const String& path, const String& method, const String& body, String& response) const
{
    StringArray headers;
    if (const auto session = settings.getValue ("librarySession"); session.isNotEmpty())
        headers.add ("Authorization: Bearer " + session);
    return request (config().base + path, method, body, "application/json", headers, response);
}

//==============================================================================
// The thread
//==============================================================================
Library::Library (PropertiesFile& s) : Thread ("Library"), settings (s)
{
    startThread();
}

Library::~Library()
{
    signalThreadShouldExit();
    wake.signal();
    stopThread (8000);
}

void Library::post (std::function<void()> work)
{
    { const ScopedLock sl (jobLock); jobs.push_back ({ std::move (work) }); }
    wake.signal();
}

void Library::run()
{
    while (! threadShouldExit())
    {
        std::vector<Job> now;
        { const ScopedLock sl (jobLock); std::swap (now, jobs); }
        for (auto& j : now)
        {
            if (threadShouldExit()) return;
            j.run();
        }
        wake.wait (500);
    }
}

void Library::onMessageThread (std::function<void()> f)
{
    MessageManager::callAsync (std::move (f));
}

//==============================================================================
// Reading
//==============================================================================
void Library::list (std::function<void (Result, Array<Entry>)> done, What what)
{
    post ([this, done, what]
    {
        const String path = what == What::effects ? "/sounds?what=effects" : what == What::songs ? "/sounds?what=song" : "/sounds";
        String response;
        const int status = call (path, "GET", {}, response);
        if (status == 401)
        {
            // The session has run out: listed as anyone, and the next share asks for a sign-in
            onMessageThread ([this] { remember ({}, {}, {}); });
            StringArray none;
            request (config().base + path, "GET", {}, {}, none, response);
        }
        Array<Entry> entries;
        const auto parsed = JSON::parse (response);           // owns the rows for as long as they are read
        auto* rows = parsed.getProperty ("sounds", var()).getArray();
        if ((status != 200 && status != 401) || rows == nullptr)
        {
            onMessageThread ([done, status, response] { done (Result::fail (errorText (status, response)), {}); });
            return;
        }
        for (const auto& row : *rows)
            if (auto e = entryFromJson (row); e.song == (what == What::songs)) entries.add (e);      // a library from before songs answers with its sounds
        onMessageThread ([done, entries] { done (Result::ok(), entries); });
    });
}

void Library::download (const Entry& e, const File& dest, Done done)
{
    post ([this, e, dest, done]
    {
        const auto at = config().base + "/sounds/" + e.id;
        int status = -1;
        if (! e.song) status = requestToFile (at + "/file", dest);
        else
        {
            String text;
            StringArray none, charts;
            status = request (at + "/file", "GET", {}, {}, none, text);
            auto v = JSON::parse (text);
            if (status == 200 && ! v.isObject()) status = -1;
            const auto folder = File::createTempFile ("songcharts");
            if (status == 200 && ! folder.createDirectory()) status = -2;
            if (status == 200)
                for (const auto& c : e.charts)
                {
                    // Written into a folder here by its own name: a name alone, or not at all
                    if (c.name.isEmpty() || c.name.startsWithChar ('.') || c.name.containsAnyOf ("/\\") || ! c.id.containsOnly ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789")) continue;
                    const int got = requestToFile (at + "/charts/" + c.id, folder.getChildFile (c.name));
                    if (got == 200) charts.add (c.name);
                    else if (got != 404) { status = got; break; }                // one taken down since the list was read: the song goes on without it
                }
            if (status == 200)
            {
                v.getDynamicObject()->setProperty ("libraryId", e.id);
                if (auto* listed = v.getProperty ("song", var()).getProperty ("charts", var()).getArray())
                    listed->removeIf ([&charts] (const var& c) { return ! charts.contains (c.getProperty ("file", var()).toString()); });
                if (! writeSongFile (dest, JSON::toString (v), folder, charts)) status = -2;
            }
            folder.deleteRecursively();
        }
        if (status != 200)
        {
            const auto why = status == -2 ? tr ("could not write {file}", { { "file", dest.getFullPathName() } })
                           : status == 404 ? tr ("it is no longer in the library") : errorText (status, {});
            onMessageThread ([done, why] { done (Result::fail (why)); });
            return;
        }
        onMessageThread ([done] { done (Result::ok()); });
    });
}

//==============================================================================
// Signing in
//==============================================================================
bool Library::isSignedIn() const       { return settings.getValue ("librarySession").isNotEmpty(); }
String Library::signedInName() const   { return settings.getValue ("libraryName"); }
String Library::signedInUid() const    { return settings.getValue ("libraryUid"); }

void Library::remember (const String& session, const String& uid, const String& name)
{
    settings.setValue ("librarySession", session);
    settings.setValue ("libraryUid", uid);
    settings.setValue ("libraryName", name);
    settings.saveIfNeeded();
}

void Library::signOut()
{
    remember ({}, {}, {});
}

namespace
{
    String base64url (const MemoryBlock& b)
    {
        return Base64::toBase64 (b.getData(), b.getSize()).replaceCharacter ('+', '-').replaceCharacter ('/', '_').removeCharacters ("=");
    }
}

/* What Google's browser came back with: "GET /?state=...&code=... HTTP/1.1".
   Empty when the code is there and the state is ours; otherwise why not. */
String Library::codeFromRequestLine (const String& requestLine, const String& expectedState, String& code, String& gotState)
{
    const auto path = requestLine.fromFirstOccurrenceOf (" ", false, false).upToLastOccurrenceOf (" ", false, false);
    const auto query = path.fromFirstOccurrenceOf ("?", false, false);
    code = gotState = {};
    String error;
    for (const auto& pair : StringArray::fromTokens (query, "&", {}))
    {
        const auto key = pair.upToFirstOccurrenceOf ("=", false, false);
        const auto value = URL::removeEscapeChars (pair.fromFirstOccurrenceOf ("=", false, false).replaceCharacter ('+', ' '));
        if (key == "code") code = value;
        else if (key == "state") gotState = value;
        else if (key == "error") error = value;
    }
    if (requestLine.isEmpty()) return tr ("the browser sent nothing back");
    if (error.isNotEmpty()) return tr ("Google said \"{error}\"", { { "error", error } });
    if (code.isEmpty()) return tr ("the browser's reply had no sign-in code");
    if (gotState != expectedState) return tr ("the browser's reply was not for this sign-in");
    return {};
}

Result Library::googleSignInInBrowser (var& sessionRequest)
{
    const auto& c = config();
    if (c.oauthClientId.isEmpty()) return Result::fail (tr ("Signing in is not set up in this StageRig"));

    StreamingSocket listener;
    if (! listener.createListener (0, "127.0.0.1")) return Result::fail (tr ("Could not open a port on this computer for Google to answer on"));
    const auto redirect = "http://127.0.0.1:" + String (listener.getBoundPort());

    Random rnd;
    String verifier, state;
    for (int i = 0; i < 64; ++i) verifier << "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~"[rnd.nextInt (66)];
    for (int i = 0; i < 16; ++i) state << "abcdefghijklmnopqrstuvwxyz0123456789"[rnd.nextInt (36)];
    const SHA256 sha (verifier.toRawUTF8(), verifier.getNumBytesAsUTF8());
    const auto challenge = base64url (sha.getRawData());

    const auto authUrl = "https://accounts.google.com/o/oauth2/v2/auth?client_id=" + URL::addEscapeChars (c.oauthClientId, true)
                       + "&redirect_uri=" + URL::addEscapeChars (redirect, true)
                       + "&response_type=code&scope=" + URL::addEscapeChars ("openid email profile", true)
                       + "&code_challenge=" + challenge + "&code_challenge_method=S256&state=" + state + "&prompt=select_account";
    onMessageThread ([authUrl] { OpenOutside::web (authUrl); });

    // Google sends the browser back here, once. Three minutes to pick an account.
    std::unique_ptr<StreamingSocket> conn;
    for (int waited = 0; waited < 180000 && ! threadShouldExit(); waited += 250)
    {
        if (listener.waitUntilReady (true, 250) == 1) { conn.reset (listener.waitForNextConnection()); if (conn != nullptr) break; }
    }
    if (conn == nullptr) return Result::fail (tr ("No answer from the browser: sign-in cancelled"));

    // The browser's request line, which may arrive a moment after the connection does.
    char buf[8192] = {};
    int have = 0;
    while (have < (int) sizeof (buf) - 1 && String::fromUTF8 (buf, have).indexOf ("\r\n") < 0)
    {
        if (conn->waitUntilReady (true, 5000) != 1) break;
        const int n = conn->read (buf + have, (int) sizeof (buf) - 1 - have, false);
        if (n <= 0) break;
        have += n;
    }
    const auto requestLine = String::fromUTF8 (buf, have).upToFirstOccurrenceOf ("\r\n", false, false);
    String code, gotState;
    const auto why = codeFromRequestLine (requestLine, state, code, gotState);
    const bool ok = why.isEmpty();
    const String page = "<!doctype html><meta charset=utf-8><title>StageRig</title><body style=\"font-family:system-ui;max-width:32em;margin:4em auto;text-align:center\"><h2>"
                      + (ok ? tr ("Signed in") : tr ("Not signed in")) + "</h2><p>"
                      + (ok ? tr ("You can close this tab and go back to StageRig.")
                            : tr ("Google did not sign you in. Close this tab and try again in StageRig.")) + "</p>";
    const auto reply = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + String (page.getNumBytesAsUTF8()) + "\r\nConnection: close\r\n\r\n" + page;
    conn->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
    conn->close();
    if (! ok) return Result::fail (tr ("Google did not sign you in: {why}", { { "why", why } }));

    // The library trades the code for Google's tokens, with the client secret only it has.
    sessionRequest = obj ({ { "googleCode", code }, { "codeVerifier", verifier }, { "redirectUri", redirect } });
    return Result::ok();
}

void Library::signIn (Done done)
{
    post ([this, done]
    {
        Result r = Result::ok();
        var sessionRequest;
        if (config().emulator)
            sessionRequest = obj ({ { "googleIdToken", JSON::toString (obj ({ { "sub", "test-player" }, { "email", "player@example.com" }, { "name", "Test Player" } }), true) } });
        else
            r = googleSignInInBrowser (sessionRequest);
        if (r.wasOk())
        {
            String response;
            const int status = request (config().base + "/session", "POST", JSON::toString (sessionRequest, true), "application/json", {}, response);
            const auto v = JSON::parse (response);
            const auto session = str (v, "token"), uid = str (v, "uid"), name = str (v, "name");
            if (status != 200 || session.isEmpty() || uid.isEmpty())
                r = Result::fail (tr ("Google signed you in, but the library did not: {why}", { { "why", errorText (status, response) } }));
            else
                onMessageThread ([this, session, uid, name] { remember (session, uid, name); });
        }
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::signInWays (std::function<void (bool, bool)> done)
{
    post ([this, done]
    {
        String response;
        const int status = request (config().base + "/signin", "GET", {}, {}, {}, response);
        const bool email = status == 200 && (bool) JSON::parse (response).getProperty ("email", false);
        onMessageThread ([done, email] { done (true, email); });
    });
}

void Library::emailStart (const String& email, const String& name, std::function<void (Result, String, int, String)> done)
{
    post ([this, email, name, done]
    {
        String response;
        const int status = request (config().base + "/session/email", "POST",
                                    JSON::toString (obj ({ { "email", email.trim() }, { "name", name.trim().substring (0, 60) } }), true), "application/json", {}, response);
        const auto v = JSON::parse (response);
        const auto id = str (v, "request");
        const auto r = status == 202 && id.isNotEmpty() ? Result::ok() : Result::fail (errorText (status, response));
        const int minutes = (int) v.getProperty ("minutes", 15);
        const auto devCode = str (v, "devCode");
        onMessageThread ([done, r, id, minutes, devCode] { done (r, id, minutes, devCode); });
    });
}

void Library::emailFinish (const String& requestId, const String& code, Done done)
{
    post ([this, requestId, code, done]
    {
        String response;
        const int status = request (config().base + "/session", "POST",
                                    JSON::toString (obj ({ { "emailRequest", requestId }, { "emailCode", code.removeCharacters (" ") } }), true), "application/json", {}, response);
        const auto v = JSON::parse (response);
        const auto session = str (v, "token"), uid = str (v, "uid"), name = str (v, "name");
        const auto r = status == 200 && session.isNotEmpty() && uid.isNotEmpty() ? Result::ok() : Result::fail (errorText (status, response));
        if (r.wasOk()) onMessageThread ([this, session, uid, name] { remember (session, uid, name); });
        onMessageThread ([done, r] { done (r); });
    });
}

//==============================================================================
// Writing
//==============================================================================
// A share or a replacement: the file as the entry describes it, posted; the status and the answer.
int Library::send (const File& file, const Entry& entry, const String& path, const String& method, String& response, String& why) const
{
    if (! isSignedIn()) { why = tr ("Sign in first"); return -1; }
    const auto content = textOf (file);
    if (content.isEmpty()) { why = tr ("Could not read {file}", { { "file", file.getFullPathName() } }); return -1; }
    if (content.getNumBytesAsUTF8() > (entry.song ? 4000000u : 1000000u)) { why = entry.song ? tr ("This song's sounds are too big to share (over 4 MB): a plugin's settings must be enormous") : tr ("This sound is too big to share (over 1 MB): a plugin's settings must be enormous"); return -1; }
    const auto version = JUCEApplicationBase::getInstance() != nullptr ? JUCEApplicationBase::getInstance()->getApplicationVersion() : String ("test");
    return call (path, method, JSON::toString (shareBody (entry, fileTextFor (content, entry), version), true), response);
}

String Library::sendCharts (const File& songFile, const Entry& entry, const String& id) const
{
    ZipFile zip (songFile);
    for (const auto& c : entry.charts)
    {
        const auto* in = zip.getEntry ("charts/" + c.name);
        std::unique_ptr<InputStream> stream (in != nullptr ? zip.createStreamForEntry (*in) : nullptr);
        MemoryBlock bytes;
        if (stream != nullptr) stream->readIntoMemoryBlock (bytes);
        if (bytes.isEmpty()) return tr ("the chart \"{chart}\" could not be read", { { "chart", c.displayName() } });
        // Its bytes are the request: a PDF does not go through a String
        const auto url = URL (config().base + "/sounds/" + id + "/charts").withParameter ("name", c.name).withParameter ("title", c.title).withPOSTData (bytes);
        int status = -1;
        String response;
        const auto opts = URL::InputStreamOptions (URL::ParameterHandling::inAddress)
                              .withExtraHeaders ("Content-Type: application/octet-stream\r\nAuthorization: Bearer " + settings.getValue ("librarySession") + "\r\n")
                              .withConnectionTimeoutMs (60000).withStatusCode (&status).withNumRedirectsToFollow (0);
        if (auto answer = url.createInputStream (opts)) response = answer->readEntireStreamAsString();
        if (status != 201) return tr ("the chart \"{chart}\" did not go: {why}", { { "chart", c.displayName() }, { "why", errorText (status, response) } });
    }
    return {};
}

void Library::share (const File& file, Entry entry, std::function<void (Result, String)> done)
{
    post ([this, file, entry, done]
    {
        auto fail = [&] (const String& why) { onMessageThread ([done, why] { done (Result::fail (why), {}); }); };
        String response, why;
        const int status = send (file, entry, "/sounds", "POST", response, why);
        if (why.isNotEmpty()) return fail (why);
        if (status == 401) onMessageThread ([this] { remember ({}, {}, {}); });
        if (status != 201) return fail (errorText (status, response));
        const auto id = str (JSON::parse (response), "id");
        if (entry.song)
            if (why = sendCharts (file, entry, id); why.isNotEmpty())
            {
                call ("/sounds/" + id, "DELETE", {}, response);          // all of it, or none
                return fail (why);
            }
        onMessageThread ([done, id] { done (Result::ok(), id); });
    });
}

void Library::replace (const File& file, Entry entry, Done done)
{
    post ([this, file, entry, done]
    {
        String response, why;
        const int status = send (file, entry, "/sounds/" + entry.id, "PUT", response, why);
        if (status == 401) onMessageThread ([this] { remember ({}, {}, {}); });
        auto r = why.isNotEmpty() ? Result::fail (why) : status == 200 ? Result::ok() : Result::fail (errorText (status, response));
        if (r.wasOk() && entry.song)
            if (why = sendCharts (file, entry, entry.id); why.isNotEmpty()) r = Result::fail (tr ("the song is updated, but {why}. Update it again to send its charts.", { { "why", why } }));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::remove (const String& id, Done done)
{
    post ([this, id, done]
    {
        String response;
        const int status = call ("/sounds/" + id, "DELETE", {}, response);
        const auto r = status == 200 ? Result::ok() : Result::fail (status == 401 ? tr ("Sign in first") : errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::star (const String& id, bool on, Done done)
{
    post ([this, id, on, done]
    {
        String response;
        const int status = call ("/sounds/" + id + "/star", on ? "PUT" : "DELETE", on ? "{}" : String(), response);
        const auto r = status == 200 ? Result::ok() : Result::fail (errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::report (const String& id, const String& reason, Done done)
{
    post ([this, id, reason, done]
    {
        String response;
        const int status = call ("/sounds/" + id + "/report", "POST", JSON::toString (obj ({ { "reason", reason.substring (0, 300) } }), true), response);
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? tr ("Sign in first") : tr ("Could not send the report: {why}", { { "why", errorText (status, response) } }));
        onMessageThread ([done, r] { done (r); });
    });
}

//==============================================================================
// Notes on a sound
//==============================================================================
Array<Library::Note> Library::notesFromJson (const var& answer, bool& canAnswer)
{
    Array<Note> notes;
    canAnswer = (bool) answer.getProperty ("canReply", false);
    if (auto* rows = answer.getProperty ("notes", var()).getArray())
        for (const auto& v : *rows)
        {
            Note n;
            n.id = str (v, "id");
            n.name = str (v, "name");
            n.text = str (v, "text");
            n.createdAt = Time::fromISO8601 (str (v, "createdAt"));
            n.mine = (bool) v.getProperty ("mine", false);
            n.bySharer = (bool) v.getProperty ("bySharer", false);
            if (const auto r = v.getProperty ("reply", var()); r.isObject())
            {
                n.answerId = str (r, "id");
                n.answerName = str (r, "name");
                n.answer = str (r, "text");
                n.answerMine = (bool) r.getProperty ("mine", false);
            }
            if (n.id.isNotEmpty()) notes.add (n);
        }
    return notes;
}

void Library::notes (const String& soundId, std::function<void (Result, Array<Note>, bool)> done)
{
    post ([this, soundId, done]
    {
        String response;
        int status = call ("/sounds/" + soundId + "/notes", "GET", {}, response);
        if (status == 401)      // the sign-in has run out: read as anyone
        {
            StringArray none;
            status = request (config().base + "/sounds/" + soundId + "/notes", "GET", {}, {}, none, response);
        }
        bool canAnswer = false;
        Array<Note> got;
        if (status == 200) got = notesFromJson (JSON::parse (response), canAnswer);
        const auto r = status == 200 ? Result::ok() : Result::fail (errorText (status, response));
        onMessageThread ([done, r, got, canAnswer] { done (r, got, canAnswer); });
    });
}

void Library::addNote (const String& soundId, const String& text, const String& answerTo, Done done)
{
    post ([this, soundId, text, answerTo, done]
    {
        String response;
        auto body = obj ({ { "text", text.substring (0, 500) } });
        if (answerTo.isNotEmpty()) body.getDynamicObject()->setProperty ("replyTo", answerTo);
        const int status = call ("/sounds/" + soundId + "/notes", "POST", JSON::toString (body, true), response);
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? tr ("Sign in first") : errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::removeNote (const String& noteId, Done done)
{
    post ([this, noteId, done]
    {
        String response;
        const int status = call ("/notes/" + noteId, "DELETE", {}, response);
        const auto r = status == 200 ? Result::ok() : Result::fail (status == 401 ? tr ("Sign in first") : errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::reportNote (const String& noteId, const String& reason, Done done)
{
    post ([this, noteId, reason, done]
    {
        String response;
        const int status = call ("/notes/" + noteId + "/report", "POST", JSON::toString (obj ({ { "reason", reason.substring (0, 300) } }), true), response);
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? tr ("Sign in first") : tr ("Could not send the report: {why}", { { "why", errorText (status, response) } }));
        onMessageThread ([done, r] { done (r); });
    });
}

} // namespace perf

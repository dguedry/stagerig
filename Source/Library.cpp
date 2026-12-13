#include "Library.h"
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
    if (const auto msg = str (JSON::parse (response), "error"); msg.isNotEmpty()) return msg;
    if (status < 0) return "no answer from the library (are you online?)";
    return "the library answered " + String (status);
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
    return obj ({ { "name", e.name.substring (0, 60) },
                  { "kind", e.kind },
                  { "about", e.about.substring (0, 300) },
                  { "plugins", var (plugins) },
                  { "stagerigVersion", version },
                  { "file", fileText } });
}

String Library::fileTextFor (const String& fileText, const Entry& e)
{
    auto v = JSON::parse (fileText);
    auto* o = v.getDynamicObject();
    if (o == nullptr) return fileText;
    o->setProperty ("name", e.name.substring (0, 60));
    o->setProperty ("kind", e.kind);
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
    const auto v = JSON::parse (soundFile.loadFileAsString());
    e.effects = v.isObject() && (int) v.getProperty ("stagerigEffects", 0) >= 1;
    if (! v.isObject() || (! e.effects && (int) v.getProperty ("stagerigSound", 0) < 1))
    {
        error = Result::fail (soundFile.getFileName() + " is not a StageRig sound or set of effects");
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
    const auto program = v.getProperty ("program", var());
    if (auto* slots = program.getProperty ("slots", var()).getArray())
        for (const auto& sv : *slots)
        {
            const auto s = SlotDef::fromVar (sv);
            if (s.kind == SlotDef::Kind::plugin) add (s.plugin);
            effects (sv.getProperty ("effects", var()));
            effects (sv.getProperty ("midiEffects", var()));     // an arpeggiator that is a plugin is needed too
        }
    effects (program.getProperty ("effects", var()));
    if (e.effects) effects (v.getProperty ("effects", var()));      // a set of effects: the file is the chain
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
void Library::list (std::function<void (Result, Array<Entry>)> done, bool effects)
{
    post ([this, done, effects]
    {
        const String path = effects ? "/sounds?what=effects" : "/sounds";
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
        for (const auto& row : *rows) entries.add (entryFromJson (row));
        onMessageThread ([done, entries] { done (Result::ok(), entries); });
    });
}

void Library::download (const Entry& e, const File& dest, Done done)
{
    post ([this, e, dest, done]
    {
        const int status = requestToFile (config().base + "/sounds/" + e.id + "/file", dest);
        if (status != 200)
        {
            const auto why = status == -2 ? "could not write " + dest.getFullPathName()
                           : status == 404 ? String ("it is no longer in the library") : errorText (status, {});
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
    if (requestLine.isEmpty()) return "the browser sent nothing back";
    if (error.isNotEmpty()) return "Google said \"" + error + "\"";
    if (code.isEmpty()) return "the browser's reply had no sign-in code";
    if (gotState != expectedState) return "the browser's reply was not for this sign-in";
    return {};
}

Result Library::googleSignInInBrowser (var& sessionRequest)
{
    const auto& c = config();
    if (c.oauthClientId.isEmpty()) return Result::fail ("Signing in is not set up in this StageRig");

    StreamingSocket listener;
    if (! listener.createListener (0, "127.0.0.1")) return Result::fail ("Could not open a port on this computer for Google to answer on");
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
    if (conn == nullptr) return Result::fail ("No answer from the browser: sign-in cancelled");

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
    const String page = "<!doctype html><meta charset=utf-8><title>StageRig</title><body style=\"font-family:system-ui;max-width:32em;margin:4em auto;text-align:center\">"
                        + String (ok ? "<h2>Signed in</h2><p>You can close this tab and go back to StageRig.</p>"
                                     : "<h2>Not signed in</h2><p>Google did not sign you in. Close this tab and try again in StageRig.</p>");
    const auto reply = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + String (page.getNumBytesAsUTF8()) + "\r\nConnection: close\r\n\r\n" + page;
    conn->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
    conn->close();
    if (! ok) return Result::fail ("Google did not sign you in: " + why);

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
                r = Result::fail ("Google signed you in, but the library did not: " + errorText (status, response));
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
    if (! isSignedIn()) { why = "Sign in first"; return -1; }
    const auto content = file.loadFileAsString();
    if (content.isEmpty()) { why = "Could not read " + file.getFullPathName(); return -1; }
    if (content.getNumBytesAsUTF8() > 1000000) { why = "This sound is too big to share (over 1 MB): a plugin's settings must be enormous"; return -1; }
    const auto version = JUCEApplicationBase::getInstance() != nullptr ? JUCEApplicationBase::getInstance()->getApplicationVersion() : String ("test");
    return call (path, method, JSON::toString (shareBody (entry, fileTextFor (content, entry), version), true), response);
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
        const auto r = why.isNotEmpty() ? Result::fail (why) : status == 200 ? Result::ok() : Result::fail (errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::remove (const String& id, Done done)
{
    post ([this, id, done]
    {
        String response;
        const int status = call ("/sounds/" + id, "DELETE", {}, response);
        const auto r = status == 200 ? Result::ok() : Result::fail (status == 401 ? String ("Sign in first") : errorText (status, response));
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
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? String ("Sign in first") : "Could not send the report: " + errorText (status, response));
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
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? String ("Sign in first") : errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::removeNote (const String& noteId, Done done)
{
    post ([this, noteId, done]
    {
        String response;
        const int status = call ("/notes/" + noteId, "DELETE", {}, response);
        const auto r = status == 200 ? Result::ok() : Result::fail (status == 401 ? String ("Sign in first") : errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

void Library::reportNote (const String& noteId, const String& reason, Done done)
{
    post ([this, noteId, reason, done]
    {
        String response;
        const int status = call ("/notes/" + noteId + "/report", "POST", JSON::toString (obj ({ { "reason", reason.substring (0, 300) } }), true), response);
        const auto r = status == 201 ? Result::ok() : Result::fail (status == 401 ? String ("Sign in first") : "Could not send the report: " + errorText (status, response));
        onMessageThread ([done, r] { done (r); });
    });
}

} // namespace perf

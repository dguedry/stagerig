#include "Library.h"
#include "Model.h"

#include <juce_cryptography/juce_cryptography.h>

namespace perf
{
using namespace juce;

//==============================================================================
// Where the library lives
//==============================================================================
struct Library::Config
{
    String projectId, apiKey, bucket, oauthClientId, oauthClientSecret;
    String firestore, storage, identity, securetoken;      // the APIs' addresses
    bool emulator = false;
};

/* The Firebase project. Filled in when it exists; until then isConfigured()
   is false and the UI says the library is not open yet. The web API key and
   the desktop OAuth client are public by design (Google's installed-app flow
   has no secret that stays secret); the rules on the server are the guard. */
static const char* const kProjectId = "";
static const char* const kApiKey = "";
static const char* const kBucket = "";                       // <project>.firebasestorage.app
static const char* const kOAuthClientId = "";
static const char* const kOAuthClientSecret = "";

const Library::Config& Library::config()
{
    static const Config c = []
    {
        Config x;
        x.emulator = SystemStats::getEnvironmentVariable ("STAGERIG_LIBRARY_EMULATOR", "").isNotEmpty();
        if (x.emulator)
        {
            x.projectId = "demo-stagerig";
            x.apiKey = "fake-api-key";
            x.bucket = "demo-stagerig.appspot.com";
            // The emulator's own variables (firebase emulators:exec sets them), else its usual ports
            auto host = [] (const char* env, const char* usual)
            {
                const auto v = SystemStats::getEnvironmentVariable (env, "");
                return "http://" + (v.isNotEmpty() ? v : String (usual));
            };
            x.firestore = host ("FIRESTORE_EMULATOR_HOST", "127.0.0.1:8080");
            x.storage = host ("FIREBASE_STORAGE_EMULATOR_HOST", "127.0.0.1:9199");
            const auto auth = host ("FIREBASE_AUTH_EMULATOR_HOST", "127.0.0.1:9099");
            x.identity = auth + "/identitytoolkit.googleapis.com";
            x.securetoken = auth + "/securetoken.googleapis.com";
        }
        else
        {
            x.projectId = kProjectId;
            x.apiKey = kApiKey;
            x.bucket = kBucket;
            x.oauthClientId = kOAuthClientId;
            x.oauthClientSecret = kOAuthClientSecret;
            x.firestore = "https://firestore.googleapis.com";
            x.storage = "https://firebasestorage.googleapis.com";
            x.identity = "https://identitytoolkit.googleapis.com";
            x.securetoken = "https://securetoken.googleapis.com";
        }
        return x;
    }();
    return c;
}

bool Library::isConfigured()  { return config().projectId.isNotEmpty() && config().apiKey.isNotEmpty(); }
bool Library::usingEmulator() { return config().emulator; }

//==============================================================================
// Firestore's JSON: every value wrapped in its type
//==============================================================================
namespace
{
    var obj (std::initializer_list<std::pair<const char*, var>> props)
    {
        auto* o = new DynamicObject();
        for (const auto& p : props) o->setProperty (p.first, p.second);
        return var (o);
    }
    var fsString (const String& s)  { return obj ({ { "stringValue", s } }); }
    var fsInt (int64 i)             { return obj ({ { "integerValue", String (i) } }); }
    var fsBool (bool b)             { return obj ({ { "booleanValue", b } }); }
    var fsArray (const Array<var>& items)
    {
        return obj ({ { "arrayValue", obj ({ { "values", var (items) } }) } });
    }
    var fsMap (const var& fields)   { return obj ({ { "mapValue", obj ({ { "fields", fields } }) } }); }

    var field (const var& fields, const char* name) { return fields.getProperty (name, var()); }
    String str (const var& fields, const char* name)  { return field (fields, name).getProperty ("stringValue", var()).toString(); }
    int    num (const var& fields, const char* name)  { return field (fields, name).getProperty ("integerValue", var()).toString().getIntValue(); }
    bool   boolean (const var& fields, const char* name) { return (bool) field (fields, name).getProperty ("booleanValue", false); }

    String randomId()
    {
        static const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
        Random r (Time::currentTimeMillis() ^ (int64) Thread::getCurrentThreadId());
        String s;
        for (int i = 0; i < 20; ++i) s << alphabet[r.nextInt (62)];
        return s;
    }

    String base64url (const MemoryBlock& b)
    {
        return Base64::toBase64 (b.getData(), b.getSize()).replaceCharacter ('+', '-').replaceCharacter ('/', '_').removeCharacters ("=");
    }

    /** The one JSON error message Google's APIs give, else the status. */
    String errorText (int status, const String& response)
    {
        const auto v = JSON::parse (response);
        if (auto msg = v.getProperty ("error", var()).getProperty ("message", var()).toString(); msg.isNotEmpty()) return msg;
        if (v.isArray() && v.size() > 0)
            if (auto msg = v[0].getProperty ("error", var()).getProperty ("message", var()).toString(); msg.isNotEmpty()) return msg;
        if (status < 0) return "no answer from the library (are you online?)";
        return "the library answered " + String (status);
    }
}

//==============================================================================
// Entries on the wire
//==============================================================================
Library::Entry Library::entryFromDocument (const var& document)
{
    Entry e;
    e.id = document.getProperty ("name", var()).toString().fromLastOccurrenceOf ("/", false, false);
    const auto f = document.getProperty ("fields", var());
    e.name = str (f, "name");
    e.kind = str (f, "kind");
    e.about = str (f, "about");
    e.uploaderName = str (f, "uploaderName");
    e.filePath = str (f, "file");
    e.size = num (f, "size");
    e.downloads = num (f, "downloads");
    e.stars = num (f, "stars");
    e.hidden = boolean (f, "hidden");
    e.createdAt = Time::fromISO8601 (field (f, "createdAt").getProperty ("timestampValue", var()).toString());
    if (auto* vals = field (f, "plugins").getProperty ("arrayValue", var()).getProperty ("values", var()).getArray())
        for (const auto& v : *vals)
        {
            const auto m = v.getProperty ("mapValue", var()).getProperty ("fields", var());
            e.plugins.add ({ str (m, "name"), str (m, "format"), str (m, "maker"), str (m, "id") });
        }
    return e;
}

var Library::fieldsFromEntry (const Entry& e, const String& uid, const String& uploaderName, const String& version)
{
    Array<var> plugins;
    for (const auto& p : e.plugins)
    {
        auto m = obj ({ { "name", fsString (p.name) }, { "format", fsString (p.format) }, { "maker", fsString (p.maker) } });
        if (p.id.isNotEmpty()) m.getDynamicObject()->setProperty ("id", fsString (p.id.substring (0, 500)));
        plugins.add (fsMap (m));
    }
    return obj ({ { "name", fsString (e.name.substring (0, 60)) },
                  { "kind", fsString (e.kind) },
                  { "about", fsString (e.about.substring (0, 300)) },
                  { "plugins", fsArray (plugins) },
                  { "file", fsString (e.filePath) },
                  { "size", fsInt (e.size) },
                  { "uploaderUid", fsString (uid) },
                  { "uploaderName", fsString (uploaderName) },
                  { "licence", fsString ("CC0-1.0") },
                  { "stagerigVersion", fsString (version) },
                  { "downloads", fsInt (0) },
                  { "stars", fsInt (0) },
                  { "hidden", fsBool (false) } });
}

Library::Entry Library::describe (const File& soundFile, Result& error)
{
    Entry e;
    const auto v = JSON::parse (soundFile.loadFileAsString());
    if (! v.isObject() || (int) v.getProperty ("stagerigSound", 0) < 1)
    {
        error = Result::fail (soundFile.getFileName() + " is not a StageRig sound");
        return e;
    }
    error = Result::ok();
    e.name = v.getProperty ("name", soundFile.getFileNameWithoutExtension()).toString();
    e.kind = v.getProperty ("kind", var()).toString();
    e.about = v.getProperty ("about", var()).toString();
    e.size = (int) soundFile.getSize();
    auto add = [&] (const PluginDescription& d)
    {
        if (d.name.isEmpty()) return;
        for (const auto& p : e.plugins) if (p.name == d.name && p.format == d.pluginFormatName) return;
        // An SFZ's id is its file's name: the path is this computer's, the name finds it on another
        const auto id = d.pluginFormatName == "SFZ" ? File (d.fileOrIdentifier).getFileName() : d.fileOrIdentifier;
        e.plugins.add ({ d.name, d.pluginFormatName, d.manufacturerName, id });
    };
    auto effects = [&] (const var& chain)
    {
        if (auto* arr = chain.getArray())
            for (const auto& ev : *arr)
                if (ev.hasProperty ("plugin") && ev.getProperty ("kind", var()).toString().isEmpty())
                    add (EffectDef::fromVar (ev).plugin);        // its orElse stand-ins are not what it plays
    };
    const auto program = v.getProperty ("program", var());
    if (auto* slots = program.getProperty ("slots", var()).getArray())
        for (const auto& sv : *slots)
        {
            const auto s = SlotDef::fromVar (sv);
            if (s.kind == SlotDef::Kind::plugin) add (s.plugin);
            effects (sv.getProperty ("effects", var()));
        }
    effects (program.getProperty ("effects", var()));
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
    // The body is the POST data as given; the address keeps its ?key= (inPostData would move it into the body)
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
void Library::list (std::function<void (Result, Array<Entry>)> done)
{
    post ([this, done]
    {
        const auto& c = config();
        const auto body = JSON::toString (obj ({ { "structuredQuery",
            obj ({ { "from", var (Array<var> { obj ({ { "collectionId", "sounds" } }) }) },
                   { "where", obj ({ { "fieldFilter", obj ({ { "field", obj ({ { "fieldPath", "hidden" } }) },
                                                              { "op", "EQUAL" },
                                                              { "value", fsBool (false) } }) } }) },
                   { "limit", 1000 } }) } }), true);
        String response;
        const auto docs = c.firestore + "/v1/projects/" + c.projectId + "/databases/(default)/documents";
        const int status = request (docs + ":runQuery?key=" + c.apiKey, "POST", body, "application/json", {}, response);
        Array<Entry> entries;
        if (status != 200)
        {
            onMessageThread ([done, status, response] { done (Result::fail (errorText (status, response)), {}); });
            return;
        }
        const auto parsed = JSON::parse (response);           // owns the rows for as long as they are read
        if (auto* rows = parsed.getArray())
            for (const auto& row : *rows)
                if (row.hasProperty ("document")) entries.add (entryFromDocument (row.getProperty ("document", var())));
        std::sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b) { return a.createdAt > b.createdAt; });
        onMessageThread ([done, entries] { done (Result::ok(), entries); });
    });
}

void Library::download (const Entry& e, const File& dest, Done done)
{
    post ([this, e, dest, done]
    {
        const auto& c = config();
        const auto url = c.storage + "/v0/b/" + c.bucket + "/o/" + URL::addEscapeChars (e.filePath, true) + "?alt=media";
        const int status = requestToFile (url, dest);
        if (status != 200)
        {
            const auto why = status == -2 ? "could not write " + dest.getFullPathName() : errorText (status, {});
            onMessageThread ([done, why] { done (Result::fail (why)); });
            return;
        }
        // Counted, best effort: a miscount is not worth bothering the player about.
        const auto docName = "projects/" + c.projectId + "/databases/(default)/documents/sounds/" + e.id;
        const auto body = JSON::toString (obj ({ { "writes", var (Array<var> {
            obj ({ { "transform", obj ({ { "document", docName },
                                         { "fieldTransforms", var (Array<var> { obj ({ { "fieldPath", "downloads" }, { "increment", fsInt (1) } }) }) } }) } }) }) } }), true);
        String response;
        request (c.firestore + "/v1/projects/" + c.projectId + "/databases/(default)/documents:commit?key=" + c.apiKey,
                 "POST", body, "application/json", {}, response);
        onMessageThread ([done] { done (Result::ok()); });
    });
}

//==============================================================================
// Signing in
//==============================================================================
bool Library::isSignedIn() const       { return settings.getValue ("libraryRefreshToken").isNotEmpty(); }
String Library::signedInName() const   { return settings.getValue ("libraryName"); }
String Library::signedInUid() const    { return settings.getValue ("libraryUid"); }

void Library::remember (const String& refreshToken, const String& uid, const String& name)
{
    settings.setValue ("libraryRefreshToken", refreshToken);
    settings.setValue ("libraryUid", uid);
    settings.setValue ("libraryName", name);
    settings.saveIfNeeded();
}

void Library::signOut()
{
    remember ({}, {}, {});
    const ScopedLock sl (tokenLock);
    idToken.clear();
}

Result Library::signInWithGoogleIdToken (const String& googleIdToken)
{
    const auto& c = config();
    const auto body = JSON::toString (obj ({ { "postBody", "id_token=" + googleIdToken + "&providerId=google.com" },
                                            { "requestUri", "http://localhost" },
                                            { "returnSecureToken", true } }), true);
    String response;
    const int status = request (c.identity + "/v1/accounts:signInWithIdp?key=" + c.apiKey, "POST", body, "application/json", {}, response);
    if (status != 200) return Result::fail ("Google signed you in, but the library did not: " + errorText (status, response));
    const auto v = JSON::parse (response);
    const auto refresh = v.getProperty ("refreshToken", var()).toString();
    const auto token = v.getProperty ("idToken", var()).toString();
    const auto uid = v.getProperty ("localId", var()).toString();
    auto name = v.getProperty ("displayName", var()).toString().trim();
    if (name.isEmpty()) name = v.getProperty ("fullName", var()).toString().trim();
    if (name.isEmpty()) name = v.getProperty ("email", var()).toString().upToFirstOccurrenceOf ("@", false, false);
    if (refresh.isEmpty() || token.isEmpty() || uid.isEmpty()) return Result::fail ("The library's answer to the sign-in made no sense");
    // First name and an initial: enough to say who shared a sound, no more.
    auto parts = StringArray::fromTokens (name, " ", "");
    parts.removeEmptyStrings();
    if (parts.size() > 1) name = parts[0] + " " + parts[parts.size() - 1].substring (0, 1) + ".";
    {
        const ScopedLock sl (tokenLock);
        idToken = token;
        tokenGot = Time::getCurrentTime();
    }
    const auto r = refresh;
    onMessageThread ([this, r, uid, name] { remember (r, uid, name); });
    return Result::ok();
}

Result Library::googleSignInInBrowser (String& googleIdToken)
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
    onMessageThread ([authUrl] { URL (authUrl).launchInDefaultBrowser(); });

    // Google sends the browser back here, once. Three minutes to pick an account.
    std::unique_ptr<StreamingSocket> conn;
    for (int waited = 0; waited < 180000 && ! threadShouldExit(); waited += 250)
    {
        if (listener.waitUntilReady (true, 250) == 1) { conn.reset (listener.waitForNextConnection()); if (conn != nullptr) break; }
    }
    if (conn == nullptr) return Result::fail ("No answer from the browser: sign-in cancelled");

    char buf[4096] = {};
    const int n = conn->read (buf, (int) sizeof (buf) - 1, false);
    const auto requestLine = String::fromUTF8 (buf, jmax (0, n)).upToFirstOccurrenceOf ("\r\n", false, false);
    const URL got ("http://127.0.0.1" + requestLine.fromFirstOccurrenceOf (" ", false, false).upToLastOccurrenceOf (" ", false, false));
    const auto code = got.getParameterValues()[got.getParameterNames().indexOf ("code")];
    const auto gotState = got.getParameterValues()[got.getParameterNames().indexOf ("state")];
    const bool ok = code.isNotEmpty() && gotState == state;
    const String page = "<!doctype html><meta charset=utf-8><title>StageRig</title><body style=\"font-family:system-ui;max-width:32em;margin:4em auto;text-align:center\">"
                        + String (ok ? "<h2>Signed in</h2><p>You can close this tab and go back to StageRig.</p>"
                                     : "<h2>Not signed in</h2><p>Google did not sign you in. Close this tab and try again in StageRig.</p>");
    const auto reply = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + String (page.getNumBytesAsUTF8()) + "\r\nConnection: close\r\n\r\n" + page;
    conn->write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
    conn->close();
    if (! ok) return Result::fail ("Google did not sign you in");

    // The code for the tokens. Nothing in the answer but the ID token is kept.
    const auto body = "code=" + URL::addEscapeChars (code, true) + "&client_id=" + URL::addEscapeChars (c.oauthClientId, true)
                    + "&client_secret=" + URL::addEscapeChars (c.oauthClientSecret, true) + "&redirect_uri=" + URL::addEscapeChars (redirect, true)
                    + "&grant_type=authorization_code&code_verifier=" + verifier;
    String response;
    const int status = request ("https://oauth2.googleapis.com/token", "POST", body, "application/x-www-form-urlencoded", {}, response);
    if (status != 200) return Result::fail ("Google would not finish the sign-in: " + errorText (status, response));
    googleIdToken = JSON::parse (response).getProperty ("id_token", var()).toString();
    if (googleIdToken.isEmpty()) return Result::fail ("Google's answer to the sign-in made no sense");
    return Result::ok();
}

void Library::signIn (Done done)
{
    post ([this, done]
    {
        Result r = Result::ok();
        String googleToken;
        if (config().emulator)
            googleToken = JSON::toString (obj ({ { "sub", "test-player" }, { "email", "player@example.com" }, { "email_verified", true }, { "name", "Test Player" } }), true);
        else
            r = googleSignInInBrowser (googleToken);
        if (r.wasOk()) r = signInWithGoogleIdToken (googleToken);
        onMessageThread ([done, r] { done (r); });
    });
}

Result Library::ensureToken (String& token)
{
    {
        const ScopedLock sl (tokenLock);
        if (idToken.isNotEmpty() && (Time::getCurrentTime() - tokenGot).inMinutes() < 50) { token = idToken; return Result::ok(); }
    }
    const auto refresh = settings.getValue ("libraryRefreshToken");
    if (refresh.isEmpty()) return Result::fail ("Sign in first");
    const auto& c = config();
    String response;
    const int status = request (c.securetoken + "/v1/token?key=" + c.apiKey, "POST",
                                "grant_type=refresh_token&refresh_token=" + URL::addEscapeChars (refresh, true),
                                "application/x-www-form-urlencoded", {}, response);
    if (status != 200) return Result::fail ("Your sign-in has run out: sign in again (" + errorText (status, response) + ")");
    const auto v = JSON::parse (response);
    const auto newToken = v.getProperty ("id_token", var()).toString();
    const auto newRefresh = v.getProperty ("refresh_token", var()).toString();
    if (newToken.isEmpty()) return Result::fail ("Sign in again");
    {
        const ScopedLock sl (tokenLock);
        idToken = newToken;
        tokenGot = Time::getCurrentTime();
    }
    token = newToken;
    if (newRefresh.isNotEmpty() && newRefresh != refresh)
    {
        const auto uid = signedInUid(), name = signedInName();
        onMessageThread ([this, newRefresh, uid, name] { remember (newRefresh, uid, name); });
    }
    return Result::ok();
}

//==============================================================================
// Writing
//==============================================================================
void Library::share (const File& file, Entry entry, std::function<void (Result, String)> done)
{
    post ([this, file, entry, done]
    {
        auto fail = [&] (const String& why) { onMessageThread ([done, why] { done (Result::fail (why), {}); }); };
        String token;
        if (auto r = ensureToken (token); r.failed()) return fail (r.getErrorMessage());
        const auto& c = config();
        const auto content = file.loadFileAsString();
        if (content.isEmpty()) return fail ("Could not read " + file.getFullPathName());
        if (content.getNumBytesAsUTF8() > 1000000) return fail ("This sound is too big to share (over 1 MB): a plugin's settings must be enormous");

        Entry e = entry;
        e.id = randomId();
        e.filePath = "sounds/" + e.id + ".stagerig-sound";
        e.size = (int) content.getNumBytesAsUTF8();

        // The file first: a file with no entry is swept up; an entry with no file would be a dead sound.
        // A multipart upload, as Firebase's own web SDK sends: its metadata, then the file.
        const auto boundary = "stagerig" + randomId();
        String upload;
        upload << "--" << boundary << "\r\nContent-Type: application/json; charset=utf-8\r\n\r\n"
               << JSON::toString (obj ({ { "name", e.filePath }, { "contentType", "application/json" } }), true)
               << "\r\n--" << boundary << "\r\nContent-Type: application/json\r\n\r\n" << content << "\r\n--" << boundary << "--\r\n";
        String response;
        int status = request (c.storage + "/v0/b/" + c.bucket + "/o?uploadType=multipart&name=" + URL::addEscapeChars (e.filePath, true),
                              "POST", upload, "multipart/related; boundary=" + boundary,
                              { "Authorization: Firebase " + token, "X-Goog-Upload-Protocol: multipart" }, response);
        if (status != 200) return fail ("Could not upload the sound: " + errorText (status, response));

        const auto version = JUCEApplicationBase::getInstance() != nullptr ? JUCEApplicationBase::getInstance()->getApplicationVersion() : String ("test");
        const auto docName = "projects/" + c.projectId + "/databases/(default)/documents/sounds/" + e.id;
        const auto body = JSON::toString (obj ({ { "writes", var (Array<var> {
            obj ({ { "update", obj ({ { "name", docName }, { "fields", fieldsFromEntry (e, signedInUid(), signedInName(), version) } }) },
                   { "updateTransforms", var (Array<var> { obj ({ { "fieldPath", "createdAt" }, { "setToServerValue", "REQUEST_TIME" } }) }) },
                   { "currentDocument", obj ({ { "exists", false } }) } }) }) } }), true);
        status = request (c.firestore + "/v1/projects/" + c.projectId + "/databases/(default)/documents:commit?key=" + c.apiKey,
                          "POST", body, "application/json", { "Authorization: Bearer " + token }, response);
        if (status != 200) return fail ("The sound was uploaded but could not be listed: " + errorText (status, response));
        const auto id = e.id;
        onMessageThread ([done, id] { done (Result::ok(), id); });
    });
}

void Library::report (const String& id, const String& reason, Done done)
{
    post ([this, id, reason, done]
    {
        auto finish = [&] (Result r) { onMessageThread ([done, r] { done (r); }); };
        String token;
        if (auto r = ensureToken (token); r.failed()) return finish (r);
        const auto& c = config();
        const auto docName = "projects/" + c.projectId + "/databases/(default)/documents/reports/" + randomId();
        const auto body = JSON::toString (obj ({ { "writes", var (Array<var> {
            obj ({ { "update", obj ({ { "name", docName },
                                      { "fields", obj ({ { "target", fsString ("sounds/" + id) },
                                                         { "uid", fsString (signedInUid()) },
                                                         { "reason", fsString (reason.substring (0, 300)) } }) } }) },
                   { "updateTransforms", var (Array<var> { obj ({ { "fieldPath", "createdAt" }, { "setToServerValue", "REQUEST_TIME" } }) }) },
                   { "currentDocument", obj ({ { "exists", false } }) } }) }) } }), true);
        String response;
        const int status = request (c.firestore + "/v1/projects/" + c.projectId + "/databases/(default)/documents:commit?key=" + c.apiKey,
                                    "POST", body, "application/json", { "Authorization: Bearer " + token }, response);
        finish (status == 200 ? Result::ok() : Result::fail ("Could not send the report: " + errorText (status, response)));
    });
}

} // namespace perf

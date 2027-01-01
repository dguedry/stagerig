#include "RemotePlugin.h"
#include "I18n.h"
#include "ExecutablePath.h"
#include "Ipc/ProcWork.h"
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <signal.h>
#include <condition_variable>
#include <unistd.h>
#include <cstdio>

extern char** environ;

using namespace juce;

namespace perf
{

namespace
{
    constexpr int kLoadTimeoutMs     = 120000;
    constexpr int kStateTimeoutMs    = 30000;
    constexpr int kSlowGraceMs       = 180000;   // on top of a request's own limit, only while the plugin is seen working
    constexpr int kControlTimeoutMs  = 10000;
    constexpr int kEditorTimeoutMs   = 15000;
    constexpr int kQuitTimeoutMs     = 2000;

    std::atomic<int> shmCounter { 0 };

    void reapProcess (pid_t pid, int patienceMs)
    {
        // Give it a moment to exit on its own, then insist.
        for (int i = 0; i < juce::jmax (1, patienceMs / 50); ++i)
        {
            int status = 0;
            const auto r = ::waitpid (pid, &status, WNOHANG);
            if (r == pid || (r < 0 && errno == ECHILD)) return;
            Thread::sleep (50);
        }
        ::kill (pid, SIGKILL);
        int status = 0;
        ::waitpid (pid, &status, 0);
    }

    /* Reaping happens off the calling thread so that many hosts can be given
       their patience at once; the count lets a quit wait for the last of
       them, or a detached reaper dies with the program and a host that
       would not leave on its own is left running with nobody to serve. */
    std::mutex reaperMutex;
    std::condition_variable reaperDone;
    int reapersInFlight = 0;

    void reapInBackground (pid_t pid, int patienceMs)
    {
        { const std::lock_guard<std::mutex> l (reaperMutex); ++reapersInFlight; }
        std::thread ([pid, patienceMs]
        {
            reapProcess (pid, patienceMs);
            { const std::lock_guard<std::mutex> l (reaperMutex); --reapersInFlight; }
            reaperDone.notify_all();
        }).detach();
    }
}

void RemotePlugin::waitForReapers (int maxWaitMs)
{
    std::unique_lock<std::mutex> l (reaperMutex);
    reaperDone.wait_for (l, std::chrono::milliseconds (maxWaitMs), [] { return reapersInFlight == 0; });
}

//==============================================================================
RemotePlugin::RemotePlugin() {}

RemotePlugin::~RemotePlugin()
{
    shutdown();
}

File RemotePlugin::findHostExecutable()
{
    const auto env = SystemStats::getEnvironmentVariable ("STAGERIG_PLUGIN_HOST",
                                                          SystemStats::getEnvironmentVariable ("PERFORMER_PLUGIN_HOST", {}));
    if (env.isNotEmpty() && File (env).existsAsFile())
        return File (env);

    const auto exe = executableFile();
    const auto dir = exe.getParentDirectory();
    const String name ("stagerig-plugin-host");

    for (auto& candidate : { dir.getChildFile (name),
                             dir.getParentDirectory().getParentDirectory().getChildFile ("StageRigPluginHost_artefacts").getChildFile (dir.getFileName()).getChildFile (name),
                             dir.getParentDirectory().getParentDirectory().getChildFile ("StageRigPluginHost_artefacts").getChildFile (name),
                             File ("/usr/local/bin").getChildFile (name),
                             File ("/usr/bin").getChildFile (name) })
        if (candidate.existsAsFile())
            return candidate;
    return {};
}

std::vector<std::string> RemotePlugin::buildHelperEnvironment (std::vector<char*>& pointers)
{
    std::vector<std::string> env;
    String path = SystemStats::getEnvironmentVariable ("PATH", "/usr/local/bin:/usr/bin:/bin");
    String wineLoader = SystemStats::getEnvironmentVariable ("WINELOADER", {});

    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    const auto localBin = home.getChildFile (".local/bin");
    if (localBin.getChildFile ("wine").existsAsFile())
    {
        auto parts = StringArray::fromTokens (path, ":", {});
        parts.removeString (localBin.getFullPathName());
        parts.insert (0, localBin.getFullPathName());
        path = parts.joinIntoString (":");
    }

    // systemd environment.d files (KEY=value lines) are applied at login by desktops
    // that support it; a terminal or launcher that predates them misses out. Apply any
    // variable from there that this process doesn't already have -- that is where a
    // session-based Wine setup puts WINELOADER and WINEFSYNC for DAWs. (vstenv does
    // not need this: it records the loader in the prefix instead.)
    std::map<String, String> extra;
    for (const auto& conf : home.getChildFile (".config/environment.d").findChildFiles (File::findFiles, false, "*.conf"))
        for (auto& raw : StringArray::fromLines (conf.loadFileAsString()))
        {
            const auto line = raw.trim();
            if (line.isEmpty() || line.startsWith ("#") || ! line.contains ("=")) continue;
            const auto key = line.upToFirstOccurrenceOf ("=", false, false).trim();
            const auto value = line.fromFirstOccurrenceOf ("=", false, false).trim().unquoted();
            if (key.isNotEmpty() && SystemStats::getEnvironmentVariable (key, {}).isEmpty())
                extra[key] = value;
        }
    if (wineLoader.isEmpty() && extra.count ("WINELOADER") != 0 && File (extra["WINELOADER"]).existsAsFile())
        wineLoader = extra["WINELOADER"];
    extra.erase ("WINELOADER");
    extra.erase ("PATH");

    for (char** e = environ; *e != nullptr; ++e)
    {
        const String entry (*e);
        if (entry.startsWith ("PATH=") || entry.startsWith ("WINELOADER=")) continue;
        env.push_back (*e);
    }
    env.push_back (("PATH=" + path).toStdString());
    if (wineLoader.isNotEmpty())
        env.push_back (("WINELOADER=" + wineLoader).toStdString());
    for (auto& [k, v] : extra)
        env.push_back ((k + "=" + v).toStdString());

    pointers.clear();
    for (auto& e : env) pointers.push_back (const_cast<char*> (e.c_str()));
    pointers.push_back (nullptr);
    return env;
}

String RemotePlugin::getLastError() const
{
    /* Written down in English, here and by the plugin's own process, which
       knows nothing of the language chosen; in the player's as it is read. */
    static const auto known = trNames ("connection to plugin host lost", "plugin host process ended", "plugin host stopped responding",
                                       "plugin gave only invalid sound (not a number)", "plugin stopped processing audio",
                                       "could not create plugin", "plugin threw an unknown exception", "the plugin refused to initialise",
                                       "the plugin could not load it", "the plugin cannot be given its presets", "not a CLAP plugin",
                                       "That file has no CLAP plugin factory.", "That bundle holds no plugins.", "The plugin could not be created.");
    const std::lock_guard<std::mutex> l (errorMutex);
    return known.contains (lastError) ? tr (lastError) : lastError;
}

//==============================================================================
bool RemotePlugin::spawn (String& error)
{
    const auto exe = findHostExecutable();
    if (exe == File())
    {
        error = tr ("stagerig-plugin-host executable not found (set STAGERIG_PLUGIN_HOST)");
        return false;
    }

    /* Once per run: the shared memory of a StageRig that crashed is still in
       /dev/shm under its process number, a few megabytes a plugin, until the
       computer restarts. What belongs to a process that no longer exists is
       removed; a running copy's is its own. */
    static const bool swept = []
    {
        for (const auto& f : File ("/dev/shm").findChildFiles (File::findFiles, false, "stagerig-*"))
        {
            const int owner = f.getFileName().fromFirstOccurrenceOf ("stagerig-", false, false).upToFirstOccurrenceOf ("-", false, false).getIntValue();
            if (owner > 1 && owner != (int) ::getpid() && ::kill (owner, 0) != 0 && errno == ESRCH)
                ipc::unlinkSharedBlock ("/" + f.getFileName());
        }
        return true;
    }();
    ignoreUnused (swept);
    shmName = "/stagerig-" + String ((int) ::getpid()) + "-" + String (shmCounter++) + "-" + String::toHexString (Random::getSystemRandom().nextInt64());
    shm = ipc::createSharedBlock (shmName);
    if (shm == nullptr) { error = tr ("could not create shared memory {name}", { { "name", shmName } }); return false; }

    /* Close-on-exec from birth, not after the fact. Programs load on several
       threads at once, so another spawn can happen between this socketpair
       and the close of our copy of the child's end below; a host started in
       that window inherits both ends of this pair, and as long as it lives
       the socket never reaches end-of-file when this host dies -- its reader
       sits in recv for ever, and every request waits out its full timeout on
       the message thread. The kernel only clears the flag on the one fd the
       child is meant to have, the dup2 to 3. */
    int fds[2];
    if (::socketpair (AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, fds) != 0)
    {
        error = "socketpair failed";
        return false;
    }

    /* A send waits ten seconds at most: a host that has stopped reading
       (wedged with an earlier request unanswered) and is sent a state bigger
       than the socket holds would otherwise keep the message thread in
       send() for ever, where no timeout of ours reaches. */
    {
        const timeval patience { 10, 0 };
        ::setsockopt (fds[0], SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof (patience));
    }

    // The child gets its socket end as fd 3; everything of ours stays private.
    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init (&actions);
    ::posix_spawn_file_actions_adddup2 (&actions, fds[1], 3);
    if (fds[1] != 3) ::posix_spawn_file_actions_addclose (&actions, fds[1]);
    if (fds[0] != 3) ::posix_spawn_file_actions_addclose (&actions, fds[0]);

    const auto exePath = exe.getFullPathName().toStdString();
    const auto shmStd  = shmName.toStdString();
    const char* argv[] = { exePath.c_str(), "--serve", shmStd.c_str(), "3", nullptr };

    std::vector<char*> envp;
    const auto envStorage = buildHelperEnvironment (envp);
    const int rc = ::posix_spawn (&pid, exePath.c_str(), &actions, nullptr, const_cast<char**> (argv), envp.data());
    ::posix_spawn_file_actions_destroy (&actions);
    ::close (fds[1]);

    if (rc != 0)
    {
        ::close (fds[0]);
        pid = -1;
        error = tr ("could not start {program}: {why}", { { "program", exe.getFullPathName() }, { "why", String (strerror (rc)) } });
        return false;
    }

    socketFd = fds[0];
    alive.store (true);
    reader = std::thread ([this] { readerLoop(); });
    return true;
}

/** The longer wait a slow request is given, on the thread making it: only
    the request it is set around, never one another thread makes meanwhile
    (the autosave's look at a plugin's state keeps its own short limit). */
static thread_local int tlGraceMs = 0;
struct GraceFor
{
    explicit GraceFor (int ms) : before (tlGraceMs) { tlGraceMs = ms; }
    ~GraceFor() { tlGraceMs = before; }
    int before;
};

bool RemotePlugin::load (const PluginDescription& desc, double sampleRate, int blockSize, String& error)
{
    description = desc;
    name = desc.name;

    if (! spawn (error))
        return false;

    MemoryOutputStream out;
    if (auto xml = desc.createXml())
        out.writeString (xml->toString (XmlElement::TextFormat().singleLine()));
    else
        out.writeString ({});
    out.writeDouble (sampleRate);
    out.writeInt (blockSize);

    const GraceFor slow (kSlowGraceMs);
    if (! request (ipc::Msg::load, out.getMemoryBlock(), kLoadTimeoutMs))
    {
        error = getLastError();
        if (error.isEmpty()) error = tr ("plugin host did not respond");
        return false;
    }

    MemoryBlock info;
    if (request (ipc::Msg::getInfo, {}, kControlTimeoutMs, &info))
    {
        MemoryInputStream in (info, false);
        name = in.readString();
        instrument = in.readBool();
        editorAvailable = in.readBool();
        in.readInt();                                        // its latency
        sidechainInput = ! in.isExhausted() && in.readBool();
    }

    MemoryBlock paramData;
    if (request (ipc::Msg::getParameters, {}, kControlTimeoutMs, &paramData))
    {
        MemoryInputStream in (paramData, false);
        const int count = in.readInt();
        params.clear();
        params.reserve ((size_t) jmax (0, count));
        for (int i = 0; i < count && ! in.isExhausted(); ++i)
        {
            ParamInfo p;
            p.index = in.readInt();
            p.id = in.readString();
            p.name = in.readString();
            p.automatable = in.readBool();
            p.discrete = in.readBool();
            p.boolean = in.readBool();
            p.numSteps = in.readInt();
            p.value = in.readFloat();
            p.midiChannel = in.readInt();
            p.midiController = in.readInt();
            params.push_back (std::move (p));
        }
        paramValues.reset (new std::atomic<float>[params.size() + 1]);
        for (size_t i = 0; i < params.size(); ++i)
            paramValues[i].store (params[i].value);
    }
    return true;
}

bool RemotePlugin::prepare (double sampleRate, int blockSize)
{
    currentSampleRate = sampleRate;      // needed to advance the musical position
    MemoryOutputStream out;
    out.writeDouble (sampleRate);
    out.writeInt (blockSize);
    return request (ipc::Msg::prepare, out.getMemoryBlock(), kControlTimeoutMs);
}

void RemotePlugin::setTempo (double bpm, int numerator, int denominator)
{
    tempoBpm.store (jlimit (20.0, 300.0, bpm), std::memory_order_relaxed);
    tempoNumerator.store (jmax (1, numerator), std::memory_order_relaxed);
    tempoDenominator.store (jmax (1, denominator), std::memory_order_relaxed);
}

//==============================================================================
int RemotePlugin::findParameterIndex (const String& id) const
{
    for (auto& p : params)
        if (p.id == id) return p.index;
    if (id.containsOnly ("0123456789"))
    {
        const int idx = id.getIntValue();
        if (idx >= 0 && idx < (int) params.size()) return idx;
    }
    return -1;
}

float RemotePlugin::getCachedParameterValue (int index) const
{
    if (paramValues == nullptr || index < 0 || index >= (int) params.size()) return 0.0f;
    return paramValues[(size_t) index].load();
}

bool RemotePlugin::fetchParameterValue (int index, float& value)
{
    MemoryOutputStream out;
    out.writeInt (index);
    MemoryBlock resp;
    if (! request (ipc::Msg::getParameterValue, out.getMemoryBlock(), kControlTimeoutMs, &resp)) return false;
    MemoryInputStream in (resp, false);
    value = in.readFloat();
    if (paramValues != nullptr && index >= 0 && index < (int) params.size())
        paramValues[(size_t) index].store (value);
    return true;
}

String RemotePlugin::parameterText (int index, float value)
{
    MemoryOutputStream out;
    out.writeInt (index);
    out.writeFloat (value);
    MemoryBlock resp;
    if (! request (ipc::Msg::getParameterText, out.getMemoryBlock(), 300, &resp)) return {};
    MemoryInputStream in (resp, false);
    return in.readString();
}

String RemotePlugin::stepText (int index, float value)
{
    for (const auto& p : params)
    {
        if (p.index != index) continue;
        if (p.numSteps < 2 || p.numSteps > 32) return {};
        const int place = roundToInt (jlimit (0.0f, 1.0f, value) * (float) (p.numSteps - 1));
        if (const auto it = stepTexts.find ({ index, place }); it != stepTexts.end()) return it->second;
        const auto text = isAlive() ? parameterText (index, (float) place / (float) (p.numSteps - 1)).trim() : String();
        if (text.isNotEmpty()) stepTexts[{ index, place }] = text;
        return text;
    }
    return {};
}

bool RemotePlugin::parameterValueForText (int index, const String& text, float& value)
{
    MemoryOutputStream out;
    out.writeInt (index);
    out.writeString (text);
    MemoryBlock resp;
    if (! request (ipc::Msg::getParameterValueForText, out.getMemoryBlock(), 300, &resp) || resp.getSize() < sizeof (float)) return false;
    MemoryInputStream in (resp, false);
    value = in.readFloat();
    return true;
}

bool RemotePlugin::pollParameterValue (int index, float& value)
{
    MemoryOutputStream out;
    out.writeInt (index);
    MemoryBlock resp;
    // 60ms: far longer than a healthy plugin needs, short enough that a wedged
    // one cannot make the interface stutter noticeably.
    if (! request (ipc::Msg::getParameterValue, out.getMemoryBlock(), 60, &resp)) return false;
    MemoryInputStream in (resp, false);
    value = in.readFloat();
    if (paramValues != nullptr && index >= 0 && index < (int) params.size())
        paramValues[(size_t) index].store (value);
    return true;
}

bool RemotePlugin::setParameterValue (int index, float value, int timeoutMs)
{
    if (paramValues != nullptr && index >= 0 && index < (int) params.size())
        paramValues[(size_t) index].store (value);
    stateDirty.store (true);
    MemoryOutputStream out;
    out.writeInt (index);
    out.writeFloat (value);
    return request (ipc::Msg::setParameterValue, out.getMemoryBlock(), timeoutMs < 0 ? kControlTimeoutMs : timeoutMs);
}

bool RemotePlugin::getState (MemoryBlock& state, int timeoutMs)
{
    // Clear first: a change arriving while the host serialises is a change after this snapshot.
    stateDirty.store (false);
    /* Put down for not answering only when it had time to: a caller with a
       budget (the autosave mid-set, a program change) may have a few
       milliseconds left of it, and a healthy plugin that takes longer than
       that to write itself out is slow, not wedged. Given a second and a half
       and silent, it is wedged -- and left alone would hold every autosave
       for its whole budget, never noticed while its program is not playing. */
    const bool fullTime = timeoutMs < 0 || timeoutMs >= 1500;
    const bool ok = request (ipc::Msg::getState, {}, timeoutMs < 0 ? kStateTimeoutMs : timeoutMs, &state, fullTime);
    if (! ok) stateDirty.store (true);
    return ok;
}

void RemotePlugin::requestQuit()
{
    if (! alive.load()) return;
    /* Fire and forget: the reply, if any, is not worth waiting for here, and
       the reaper in shutdown() will see the process go. */
    {
        const std::lock_guard<std::mutex> l (sendMutex);
        ipc::sendFrame (socketFd, ipc::Msg::quit, nextRequestId++, {});
    }
    if (shm != nullptr)
    {
        shm->quit.store (1);
        ::sem_post (&shm->request);
    }
    alive.store (false);
}

bool RemotePlugin::setState (const MemoryBlock& state)
{
    const GraceFor slow (kSlowGraceMs);
    const bool ok = request (ipc::Msg::setState, state, kStateTimeoutMs, nullptr, true);
    if (ok) stateDirty.store (false);          // the model and the plugin agree
    return ok;
}

StringArray RemotePlugin::getProgramNames()
{
    StringArray names;
    MemoryBlock data;
    if (! request (ipc::Msg::getPrograms, {}, kControlTimeoutMs, &data)) return names;
    MemoryInputStream in (data, false);
    const int n = in.readInt();
    for (int i = 0; i < n && ! in.isExhausted(); ++i)
    {
        /* A name that is only a number is no sound: "Program 3", "Default",
           Kontakt's 128 "MIDI channel 0 sound 5", Analog Lab's "ProgramChange 5"
           and FM8's "<disabled>", which are slots for program changes. Left blank, so the rest keep their numbers. */
        auto name = in.readString().trim();
        auto words = StringArray::fromTokens (name.toLowerCase(), " _-:#.", "");
        words.removeEmptyStrings();
        bool generic = true;
        for (const auto& w : words)
            if (! w.containsOnly ("0123456789") && ! StringArray { "midi", "channel", "ch", "program", "prog", "preset", "patch",
                                                                   "default", "init", "initial", "unnamed", "untitled", "empty",
                                                                   "programchange", "disabled", "<disabled>" }.contains (w))
                generic = false;
        names.add (generic ? String() : name);
    }
    // Fewer than two real names is no list to choose from.
    StringArray named (names);
    named.removeEmptyStrings();
    if (named.size() < 2) names.clear();
    return names;
}

bool RemotePlugin::setProgram (int index)
{
    MemoryOutputStream out;
    out.writeInt (index);
    const bool ok = request (ipc::Msg::setProgram, out.getMemoryBlock(), kStateTimeoutMs, nullptr, true);
    if (ok) stateDirty.store (true);       // the plugin's state is another now
    return ok;
}

std::vector<ClapPreset> RemotePlugin::getPresets()
{
    std::vector<ClapPreset> presets;
    MemoryBlock data;
    // Reads every preset file's details: thousands, for some, so it is given its time.
    const GraceFor slow (kSlowGraceMs);
    if (! request (ipc::Msg::getPresets, {}, kStateTimeoutMs, &data)) return presets;
    MemoryInputStream in (data, false);
    const int n = in.readInt();
    for (int i = 0; i < n && ! in.isExhausted(); ++i)
    {
        ClapPreset p;
        p.name = in.readString();
        p.kind = in.readInt();
        p.location = in.readString();
        p.loadKey = in.readString();
        p.group = StringArray::fromLines (in.readString());
        p.group.removeEmptyStrings();
        p.also = in.readString();
        presets.push_back (std::move (p));
    }
    return presets;
}

bool RemotePlugin::loadPreset (const ClapPreset& p)
{
    MemoryOutputStream out;
    out.writeInt (p.kind);
    out.writeString (p.location);
    out.writeString (p.loadKey);
    const bool ok = request (ipc::Msg::loadPreset, out.getMemoryBlock(), kStateTimeoutMs, nullptr, true);
    if (ok) stateDirty.store (true);
    return ok;
}

bool RemotePlugin::showEditor (const String& title)
{
    MemoryOutputStream out;
    out.writeString (title);
    // A window that takes its time to come up (a sampler loading its pictures and samples) is waited for while it works.
    const GraceFor slow (kSlowGraceMs);
    const bool ok = request (ipc::Msg::showEditor, out.getMemoryBlock(), kEditorTimeoutMs, nullptr, true);
    if (ok) { editorOpen.store (true); stateDirty.store (true); }    // a window is where things get changed
    return ok;
}

bool RemotePlugin::keepEditorOnTop (bool onTop)
{
    MemoryOutputStream out;
    out.writeBool (onTop);
    return request (ipc::Msg::keepEditorOnTop, out.getMemoryBlock(), kEditorTimeoutMs, nullptr, true);
}

bool RemotePlugin::hideEditor()
{
    editorOpen.store (false);
    return request (ipc::Msg::hideEditor, {}, kEditorTimeoutMs, nullptr, true);
}

//==============================================================================
bool RemotePlugin::request (ipc::Msg type, const MemoryBlock& payload, int timeoutMs, MemoryBlock* response, bool killIfLate)
{
    if (! alive.load()) return false;

    Pending p;
    const auto id = nextRequestId++;
    {
        const std::lock_guard<std::mutex> l (pendingMutex);
        pending[id] = &p;
    }

    bool sent;
    {
        const std::lock_guard<std::mutex> l (sendMutex);
        sent = ipc::sendFrame (socketFd, type, id, payload);
    }

    const bool arrived = sent && waitForReply (p, timeoutMs);
    {
        const std::lock_guard<std::mutex> l (pendingMutex);
        pending.erase (id);
    }

    // Not sent: gone, or not reading for so long that the socket is full (a wedged host). Either way it is over.
    if (! sent) { if (! hostExited()) killHost(); markDead ("connection to plugin host lost"); return false; }
    if (! arrived)
    {
        if (! alive.load()) return false;                      // the reader saw it go while we waited
        if (hostExited()) { markDead ("plugin host process ended"); return false; }
        if (killIfLate)
        {
            /* Alive and silent for this long means wedged -- typically a
               bridged plugin whose Wine half has died, leaving the host
               blocked for ever on a reply that will never come. Left alone
               it would cost every later request the same full wait; put it
               down now so the plugin reads as dead and can be reloaded. */
            killHost();
            markDead ("plugin host stopped responding");
            return false;
        }
        const std::lock_guard<std::mutex> l (errorMutex);
        lastError = tr ("plugin host did not respond within {seconds} s", { { "seconds", String (timeoutMs / 1000) } });
        return false;
    }

    /* Woken with nothing in hand: the plugin's process ended while this
       waited (markDead wakes everyone). That is not an answer, and what
       markDead wrote down as the reason must not be wiped by reading one
       out of an empty reply. */
    if (p.response.getSize() == 0) return false;

    MemoryInputStream in (p.response, false);
    const bool ok = in.readBool();
    if (! ok)
    {
        const std::lock_guard<std::mutex> l (errorMutex);
        lastError = in.readString();
        return false;
    }
    if (response != nullptr)
    {
        const auto pos = (size_t) in.getPosition();
        response->setSize (p.response.getSize() - pos);
        if (response->getSize() > 0)
            response->copyFrom (static_cast<const char*> (p.response.getData()) + pos, 0, response->getSize());
    }
    return true;
}

bool RemotePlugin::waitForReply (Pending& p, int timeoutMs)
{
    if (waitForReplyUntil (p, timeoutMs)) return true;
    /* Out of time. Slow is not stuck: a plugin still reading its samples, or
       working flat out, is given longer -- as long as it is seen at it, up
       to the grace this request has. One that has gone quiet is not. */
    const int grace = tlGraceMs;
    for (int waited = 0; waited < grace && ! hostExited() && alive.load(); waited += 2000)
    {
        const auto before = procwork::measure (getHostPid());
        if (waitForReplyUntil (p, 2000)) return true;
        if (! procwork::busyBetween (before, procwork::measure (getHostPid()), 2.0)) return false;
    }
    return false;
}

bool RemotePlugin::waitForReplyUntil (Pending& p, int timeoutMs)
{
    /* Wait in slices and look at the process between them. A dead host
       normally shows as end-of-file on the socket, but not while some other
       process still holds the host's end of it; then the reply simply never
       comes and the wait would run its full course. The process table is the
       authority: exited means dead, whatever the socket says. */
    const auto deadline = Time::getMillisecondCounterHiRes() + timeoutMs;
    for (;;)
    {
        const auto remaining = deadline - Time::getMillisecondCounterHiRes();
        if (remaining <= 0) return false;
        if (p.event.wait ((int) jmin (200.0, remaining))) return true;
        if (hostExited()) return false;
    }
}

bool RemotePlugin::hostExited()
{
    const std::lock_guard<std::mutex> l (pidMutex);
    if (pid <= 0) return hostGone;
    int status = 0;
    if (::waitpid (pid, &status, WNOHANG) == 0) return false;
    pid = -1;           // reaped here; shutdown() has nothing left to wait for
    hostGone = true;
    return true;
}

void RemotePlugin::killHost()
{
    const std::lock_guard<std::mutex> l (pidMutex);
    if (pid <= 0) return;
    ::kill (pid, SIGKILL);
    int status = 0;
    ::waitpid (pid, &status, 0);
    pid = -1;
    hostGone = true;
}

void RemotePlugin::readerLoop()
{
    ipc::FrameHeader header;
    MemoryBlock payload;
    while (ipc::readFrame (socketFd, header, payload))
    {
        if ((ipc::Msg) header.type == ipc::Msg::response)
        {
            const std::lock_guard<std::mutex> l (pendingMutex);
            auto it = pending.find (header.requestId);
            if (it != pending.end())
            {
                it->second->response = payload;
                it->second->ok = true;
                it->second->event.signal();
            }
        }
        else
        {
            handleNotification (header, payload);
        }
    }
    markDead ("plugin host process ended");
}

void RemotePlugin::handleNotification (const ipc::FrameHeader& header, const MemoryBlock& payload)
{
    MemoryInputStream in (payload, false);
    switch ((ipc::Msg) header.type)
    {
        case ipc::Msg::notifyParamTouched:
        case ipc::Msg::notifyParamChanged:
        {
            const int index = in.readInt();
            const float value = in.readFloat();
            if (std::getenv ("STAGERIG_REPORT_PARAMS") != nullptr)
                std::fprintf (stderr, "[host] %s reported param %d = %.3f\n",
                              name.toRawUTF8(), index, value);
            if (paramValues != nullptr && index >= 0 && index < (int) params.size())
                paramValues[(size_t) index].store (value);
            stateDirty.store (true);
            if (listener != nullptr)
            {
                if (auto* l = listener.load())
                {
                    if ((ipc::Msg) header.type == ipc::Msg::notifyParamTouched) l->remoteParameterTouched (*this, index, value);
                    else                                                        l->remoteParameterChanged (*this, index, value);
                }
            }
            break;
        }
        case ipc::Msg::notifyEditorClosed:
            editorOpen.store (false);
            stateDirty.store (true);
            if (auto* l = listener.load()) l->remoteEditorClosed (*this);
            break;
        case ipc::Msg::notifyLog:
            std::fprintf (stderr, "[plugin-host %s] %s\n", name.toRawUTF8(), in.readString().toRawUTF8());
            break;
        default:
            break;
    }
}

void RemotePlugin::markDead (const String& why)
{
    if (! alive.exchange (false)) return;
    {
        const std::lock_guard<std::mutex> l (errorMutex);
        lastError = why;
    }
    {
        /* Collect the process, or it stays a zombie until shutdown(), which
           for a crashed plugin may be hours away. Off this thread, with a
           little patience: a crash is still writing its core. */
        const std::lock_guard<std::mutex> l (pidMutex);
        if (pid > 0)
        {
            reapInBackground (pid, 3000);
            pid = -1;
            hostGone = true;
        }
    }
    {
        const std::lock_guard<std::mutex> l (pendingMutex);
        for (auto& [id, p] : pending) p->event.signal();
    }
    if (auto* l = listener.load()) l->remoteDied (*this);
}

bool RemotePlugin::killIfStalled (int stalledMs)
{
    if (shm == nullptr || ! alive.load()) return false;
    const auto now = Time::getMillisecondCounter();
    // Nothing but invalid sound for some three hundred blocks running: it will not come right by itself.
    if (garbageRun.load (std::memory_order_relaxed) > 300)
    {
        garbageRun.store (0);
        killHost();
        markDead ("plugin gave only invalid sound (not a number)");
        return true;
    }
    const auto done = shm->completedSeq.load (std::memory_order_acquire);
    const auto asked = shm->requestSeq.load (std::memory_order_acquire);
    bool answering;
    {
        /* Busy with a request -- a preset, a state, an editor -- is not stuck:
           many plugins hold their audio while they load, and each request
           has its own timeout for a host that never answers. */
        const std::lock_guard<std::mutex> l (pendingMutex);
        answering = ! pending.empty();
    }
    /* Not looked at for a while (the message thread was held up, perhaps by a
       request to this very plugin that kept its audio waiting): the clock
       starts afresh, or the first look after would put down a plugin for
       time nobody was watching. */
    const bool lookedLately = now - watchLookedMs < 1500;
    watchLookedMs = now;
    if (! watchStarted || ! lookedLately || answering || asked == done || done != watchSeq)
    {
        // Idle, or still finishing blocks: nothing stuck.
        watchStarted = true;
        watchSeq = done;
        watchSinceMs = now;
        return false;
    }
    if (now - watchSinceMs < (juce::uint32) stalledMs) return false;

    killHost();
    markDead ("plugin stopped processing audio");
    return true;
}

//==============================================================================
// Real-time
//==============================================================================
void RemotePlugin::queueParameterChange (int index, float value)
{
    if (paramValues != nullptr && index >= 0 && index < (int) params.size())
        paramValues[(size_t) index].store (value);
    stateDirty.store (true, std::memory_order_relaxed);
    if (pendingParamCount < ipc::kMaxParamChanges)
        pendingParams[pendingParamCount++] = { (uint32_t) index, value };
}

void RemotePlugin::drainDoneSemaphore()
{
    while (::sem_trywait (&shm->done) == 0) {}
}

void RemotePlugin::beginProcess (const float* inL, const float* inR, const MidiBuffer& midi, int numSamples,
                                 const float* sidechainL, const float* sidechainR)
{
    blockInFlight = false;
    if (shm == nullptr || ! alive.load()) return;

    /* Still busy with a block it missed the deadline for? Skip this one --
       but not what it says: a note-off or a pedal coming up in a skipped
       block was lost, and the note hung until Panic. Note-ons are let go (a
       note late by a block or more is better not played); the rest waits for
       the next block the plugin takes. */
    if (shm->completedSeq.load (std::memory_order_acquire) != shm->requestSeq.load (std::memory_order_relaxed))
    {
        for (const auto meta : midi)
        {
            if (meta.numBytes > 3 || meta.numBytes <= 0) continue;
            if ((meta.data[0] & 0xf0) == 0x90 && meta.numBytes == 3 && meta.data[2] != 0) continue;      // a note-on
            if (carryCount >= kCarry) { carryOverflowed = true; break; }
            auto& ev = carry[carryCount++];
            ev.samplePosition = 0;
            ev.size = (uint8_t) meta.numBytes;
            std::memcpy (ev.data, meta.data, (size_t) meta.numBytes);
        }
        return;
    }

    drainDoneSemaphore();

    const int n = jmin (numSamples, ipc::kMaxBlock);
    shm->numSamples = n;

    /* Tempo for this block. The musical position advances by however many beats
       this block covers, so a synced delay lands where the plugin expects rather
       than restarting from zero every block. */
    const double bpm = tempoBpm.load (std::memory_order_relaxed);
    if (positionReset.exchange (false, std::memory_order_relaxed))
        ppqPosition = 0.0;
    shm->bpm = bpm;
    shm->ppqPosition = ppqPosition;
    shm->timeSigNumerator = tempoNumerator.load (std::memory_order_relaxed);
    shm->timeSigDenominator = tempoDenominator.load (std::memory_order_relaxed);
    if (currentSampleRate > 0.0)
        ppqPosition += ((double) n / currentSampleRate) * (bpm / 60.0);

    uint32_t count = 0;
    // First what the blocks it missed would have told it.
    if (carryOverflowed)
    {
        for (int ch = 0; ch < 16 && count + 2 <= ipc::kMaxMidi; ++ch)
            for (const int cc : { 64, 123 })
            {
                auto& ev = shm->midi[count++];
                ev.samplePosition = 0;
                ev.size = 3;
                ev.data[0] = (uint8_t) (0xb0 | ch); ev.data[1] = (uint8_t) cc; ev.data[2] = 0;
            }
    }
    else
        for (uint32_t i = 0; i < carryCount && count < ipc::kMaxMidi; ++i)
            shm->midi[count++] = carry[i];
    carryCount = 0;
    carryOverflowed = false;
    for (const auto meta : midi)
    {
        if (count >= ipc::kMaxMidi) break;
        if (meta.numBytes > 3 || meta.numBytes <= 0) continue;
        auto& ev = shm->midi[count++];
        ev.samplePosition = jlimit (0, n - 1, meta.samplePosition);
        ev.size = (uint8_t) meta.numBytes;
        std::memcpy (ev.data, meta.data, (size_t) meta.numBytes);
    }
    shm->midiCount = count;

    shm->paramChangeCount = pendingParamCount;
    if (pendingParamCount > 0)
        std::memcpy (shm->paramChanges, pendingParams, sizeof (ipc::ParamChange) * pendingParamCount);
    pendingParamCount = 0;

    if (inL != nullptr) FloatVectorOperations::copy (shm->inL, inL, n); else FloatVectorOperations::clear (shm->inL, n);
    if (inR != nullptr) FloatVectorOperations::copy (shm->inR, inR, n); else FloatVectorOperations::clear (shm->inR, n);
    shm->sidechainOn = sidechainL != nullptr ? 1u : 0u;
    if (sidechainL != nullptr)
    {
        FloatVectorOperations::copy (shm->scL, sidechainL, n);
        FloatVectorOperations::copy (shm->scR, sidechainR != nullptr ? sidechainR : sidechainL, n);
    }

    shm->requestSeq.fetch_add (1, std::memory_order_release);
    ::sem_post (&shm->request);
    blockInFlight = true;
    inFlightSamples = n;
}

bool RemotePlugin::blockReady() const
{
    return ! blockInFlight || ! alive.load()
        || shm->completedSeq.load (std::memory_order_acquire) == shm->requestSeq.load (std::memory_order_relaxed);
}

bool RemotePlugin::waitForBlock (const timespec& until)
{
    return blockReady() || (ipc::waitSemaphoreUntil (shm->done, until) && blockReady());
}

bool RemotePlugin::finishProcess (float* outL, float* outR, const timespec& deadline, MidiBuffer* midiOut)
{
    if (! blockInFlight) return false;
    blockInFlight = false;

    const auto seq = shm->requestSeq.load (std::memory_order_relaxed);
    while (shm->completedSeq.load (std::memory_order_acquire) != seq)
    {
        if (! alive.load() || ! ipc::waitSemaphoreUntil (shm->done, deadline))
        {
            missedBlocks.fetch_add (1);
            return false;
        }
    }

    /* Not a number, or infinite, anywhere in the block: not sound. Passed on,
       it would get into the delay lines of every effect after this plugin and
       stay there, the output silent (the guard at the end sees to that) until
       each was loaded again. The block is refused instead -- silence from an
       instrument, the sound let past an effect -- and a plugin that gives
       nothing else for a few seconds is started again by the watch
       (killIfStalled). x * 0 is 0 for every real number and not for these. */
    if (outL != nullptr || outR != nullptr)
    {
        float poison = 0.0f;
        for (int i = 0; i < inFlightSamples; ++i) poison += shm->outL[i] * 0.0f + shm->outR[i] * 0.0f;
        if (poison != 0.0f)        // NaN compares unequal to everything
        {
            garbageBlocks.fetch_add (1, std::memory_order_relaxed);
            garbageRun.fetch_add (1, std::memory_order_relaxed);
            return false;
        }
        garbageRun.store (0, std::memory_order_relaxed);
    }
    if (outL != nullptr) FloatVectorOperations::copy (outL, shm->outL, inFlightSamples);
    if (outR != nullptr) FloatVectorOperations::copy (outR, shm->outR, inFlightSamples);
    if (midiOut != nullptr)
    {
        midiOut->clear();
        const auto count = jmin (shm->midiOutCount, (uint32_t) ipc::kMaxMidi);
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto& ev = shm->midiOut[i];
            midiOut->addEvent (ev.data, (int) jlimit ((uint8_t) 1, (uint8_t) 3, ev.size), ev.samplePosition);
        }
    }
    return true;
}

//==============================================================================
void RemotePlugin::shutdown (int patienceMs)
{
    if (pid < 0 && socketFd < 0 && shm == nullptr) return;

    if (alive.load())
        request (ipc::Msg::quit, {}, kQuitTimeoutMs);

    if (shm != nullptr)
    {
        shm->quit.store (1);
        ::sem_post (&shm->request);
    }

    alive.store (false);
    if (socketFd >= 0)
    {
        ::shutdown (socketFd, SHUT_RDWR);
        if (reader.joinable()) reader.join();
        ::close (socketFd);
        socketFd = -1;
    }
    else if (reader.joinable())
    {
        reader.join();
    }

    {
        const std::lock_guard<std::mutex> l (pidMutex);
        if (pid > 0)
        {
            reapInBackground (pid, patienceMs);
            pid = -1;
        }
    }

    if (shm != nullptr)
    {
        ipc::closeSharedBlock (shm);
        ipc::unlinkSharedBlock (shmName);
        shm = nullptr;
    }
}

} // namespace perf

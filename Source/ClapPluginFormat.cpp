#include "ClapPluginFormat.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <clap/clap.h>
#include <dlfcn.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <poll.h>
#include <vector>

namespace perf
{

using namespace juce;

/* Defined after ClapEditor: a size the plugin asked for, applied without sending it back. */
static void applyRequestedEditorSize (juce::Component* editor, int w, int h);

class ClapInstance;

namespace
{
    /* "<path>|<clap plugin id>". A pipe because a CLAP id is a reverse-DNS
       string ("com.u-he.diva") and a path is a path: neither contains one. */
    constexpr char kIdSeparator = '|';

    /** A loaded .clap bundle: the shared object plus its entry point.

        Closing the library runs the plugin's deinit, so this is kept alive for
        exactly as long as it is being used and no longer. Scanning loads and
        unloads around each bundle; an instance will hold one open for its
        lifetime. */
    class Bundle
    {
    public:
        static std::shared_ptr<Bundle> open (const File& file)
        {
            if (! file.exists()) return {};

            /* RTLD_LOCAL so one plugin's symbols cannot satisfy another's
               undefined ones -- two bundles built against different versions of
               the same library would otherwise resolve to whichever loaded
               first, and crash in ways that look like the second plugin's
               fault. */
            auto* handle = ::dlopen (file.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
            if (handle == nullptr) return {};

            auto* entry = reinterpret_cast<const clap_plugin_entry_t*> (::dlsym (handle, "clap_entry"));
            if (entry == nullptr || entry->init == nullptr || entry->get_factory == nullptr)
            {
                ::dlclose (handle);
                return {};
            }

            // Not a CLAP we understand: refuse rather than guess at its ABI.
            if (! clap_version_is_compatible (entry->clap_version))
            {
                ::dlclose (handle);
                return {};
            }

            if (! entry->init (file.getFullPathName().toRawUTF8()))
            {
                ::dlclose (handle);
                return {};
            }

            return std::shared_ptr<Bundle> (new Bundle (handle, entry));
        }

        ~Bundle()
        {
            if (entry != nullptr && entry->deinit != nullptr) entry->deinit();
            if (handle != nullptr) ::dlclose (handle);
        }

        const clap_plugin_factory_t* factory() const
        {
            if (entry == nullptr) return nullptr;
            return static_cast<const clap_plugin_factory_t*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID));
        }

        /** The bundle's preset-discovery factory, by its released id or the draft one. */
        const clap_preset_discovery_factory_t* presetFactory() const
        {
            if (entry == nullptr) return nullptr;
            if (auto* f = entry->get_factory (CLAP_PRESET_DISCOVERY_FACTORY_ID))
                return static_cast<const clap_preset_discovery_factory_t*> (f);
            return static_cast<const clap_preset_discovery_factory_t*> (entry->get_factory (CLAP_PRESET_DISCOVERY_FACTORY_ID_COMPAT));
        }

    private:
        Bundle (void* h, const clap_plugin_entry_t* e) : handle (h), entry (e) {}

        void* handle = nullptr;
        const clap_plugin_entry_t* entry = nullptr;

        JUCE_DECLARE_NON_COPYABLE (Bundle)
    };

    /** Fills in a JUCE description from a CLAP descriptor. */
    PluginDescription describe (const clap_plugin_descriptor_t& d, const File& file)
    {
        PluginDescription desc;
        desc.pluginFormatName = ClapPluginFormat::getFormatName();
        desc.name             = String::fromUTF8 (d.name != nullptr ? d.name : "");
        desc.descriptiveName  = String::fromUTF8 (d.description != nullptr ? d.description : "");
        desc.manufacturerName = String::fromUTF8 (d.vendor != nullptr ? d.vendor : "");
        desc.version          = String::fromUTF8 (d.version != nullptr ? d.version : "");
        desc.fileOrIdentifier = ClapPluginFormat::makeIdentifier (file.getFullPathName(),
                                                                  String::fromUTF8 (d.id != nullptr ? d.id : ""));
        desc.lastFileModTime  = file.getLastModificationTime();
        desc.lastInfoUpdateTime = Time::getCurrentTime();

        if (desc.name.isEmpty()) desc.name = file.getFileNameWithoutExtension();

        /* A CLAP says what it is in a null-terminated list of feature strings.
           "instrument" is the one that decides whether it can be a slot's
           instrument or only an effect. */
        bool isInstrument = false;
        StringArray features;
        if (d.features != nullptr)
            for (const char* const* f = d.features; *f != nullptr; ++f)
            {
                const String feature (String::fromUTF8 (*f));
                features.add (feature);
                if (feature == CLAP_PLUGIN_FEATURE_INSTRUMENT
                    || feature == CLAP_PLUGIN_FEATURE_SYNTHESIZER)
                    isInstrument = true;
            }

        desc.isInstrument = isInstrument;
        desc.category     = features.joinIntoString (", ");

        /* A plausible channel count for the list. CLAP reports its real port
           layout only once instantiated, so these are corrected when it is
           actually loaded rather than guessed at harder here. */
        desc.numInputChannels  = isInstrument ? 0 : 2;
        desc.numOutputChannels = 2;

        /* The id is what identifies a plugin across machines, so it is what the
           unique id is derived from -- a path would break the moment someone
           installed to a different prefix. */
        desc.uniqueId = desc.deprecatedUid = (int) String::fromUTF8 (d.id != nullptr ? d.id : "").hashCode();
        return desc;
    }
}


//==============================================================================
/** One parameter of a CLAP plugin.

    CLAP parameters carry plain values in their own range; JUCE wants 0..1. The
    conversion lives here so the rest of StageRig -- MIDI learn, mappings,
    the tablet -- sees parameters exactly as it does for VST3. */
class ClapParameter final : public HostedAudioProcessorParameter
{
public:
    ClapParameter (ClapInstance& o, const clap_param_info_t& info, int index)
        : owner (o), id (info.id), idx (index),
          paramName (String::fromUTF8 (info.name)),
          minValue (info.min_value), maxValue (info.max_value),
          defaultValue (info.default_value),
          stepped ((info.flags & CLAP_PARAM_IS_STEPPED) != 0)
    {
    }

    String getParameterID() const override      { return String ((int64) id); }
    String getName (int maximumLength) const override { return paramName.substring (0, maximumLength); }
    String getLabel() const override            { return {}; }
    bool isDiscrete() const override            { return stepped; }
    bool isBoolean() const override             { return stepped && (maxValue - minValue) == 1.0; }

    int getNumSteps() const override
    {
        if (! stepped) return AudioProcessor::getDefaultNumParameterSteps();
        const auto span = maxValue - minValue;
        return span > 0.0 && span < 10000.0 ? (int) span + 1 : AudioProcessor::getDefaultNumParameterSteps();
    }

    float getValue() const override             { return toNormalised (currentPlain.load()); }
    float getDefaultValue() const override      { return toNormalised (defaultValue); }
    void setValue (float newValue) override;
    String getText (float normalised, int maximumLength) const override;
    float getValueForText (const String& text) const override;

    /** Called from the audio thread when the plugin reports a change of its own. */
    void setFromPlugin (double plain)
    {
        currentPlain.store (plain);
        sendValueChangedMessageToListeners (toNormalised (plain));
    }

    double toPlain (float normalised) const
    {
        return minValue + jlimit (0.0, 1.0, (double) normalised) * (maxValue - minValue);
    }

    clap_id getClapId() const { return id; }
    /** The value in the plugin's own units, exactly: going through getValue()'s
        0..1 float turned 70 into 69.99999, which a stepped setting reads as 69. */
    double getPlain() const { return currentPlain.load(); }

private:
    float toNormalised (double plain) const
    {
        const auto span = maxValue - minValue;
        return span > 0.0 ? (float) jlimit (0.0, 1.0, (plain - minValue) / span) : 0.0f;
    }

    ClapInstance& owner;
    const clap_id id;
    const int idx;
    const String paramName;
    const double minValue, maxValue, defaultValue;
    const bool stepped;
    std::atomic<double> currentPlain { 0.0 };

    JUCE_DECLARE_NON_COPYABLE (ClapParameter)
};

//==============================================================================
/** A CLAP plugin, presented to JUCE as an AudioPluginInstance.

    The host side of CLAP is a set of callbacks the plugin may call, some from
    the audio thread and some only from the main thread; the split matters,
    because doing main-thread work from the audio callback is how a host gets
    dropouts. Everything here that the plugin can call at any time is either
    lock-free or deferred.
*/
class ClapInstance final : public AudioPluginInstance,
                           private Timer
{
public:
    ClapInstance (std::shared_ptr<Bundle> b, const clap_plugin_t* p, PluginDescription d)
        : bundle (std::move (b)), plugin (p), description (std::move (d))
    {
        host.host_data = this;
        host.clap_version = CLAP_VERSION;
        host.name = "StageRig";
        host.vendor = "dguedry";
        host.url = "https://github.com/dguedry/stagerig";
        host.version = "1.0";
        host.get_extension = &hostGetExtension;
        host.request_restart = &hostRequestRestart;
        host.request_process = &hostRequestProcess;
        host.request_callback = &hostRequestCallback;
    }

    ~ClapInstance() override
    {
        stopTimer();
        if (plugin != nullptr)
        {
            if (active) { stopProcessingFromAudioThread(); plugin->deactivate (plugin); }
            plugin->destroy (plugin);
        }
    }

    /** Reads the plugin's ports and parameters. Must run before the plugin is used. */
    bool initialise (double sampleRate, int blockSize, String& error);

    /* CLAP plugins do their non-audio work -- including, for some, driving
       their own GUI redraws -- in on_main_thread(), which the host has to call
       after request_callback(). Surge XT embeds and maps its window and then
       never paints a pixel without this, which looks exactly like a broken
       embed. request_restart() is handled here too, since both are main-thread
       obligations the plugin is entitled to expect. */
    void timerCallback() override
    {
        auto* p = plugin;
        if (p == nullptr) return;

        if (callbackRequested.exchange (false) && p->on_main_thread != nullptr)
            p->on_main_thread (p);

        serviceFds (p);
        serviceTimers (p);

        if (restartRequested.exchange (false))
        {
            const auto sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
            const auto bs = getBlockSize()  > 0 ? getBlockSize()  : 512;
            /* The audio thread stops the plugin's processing itself, at its
               next block; then no block runs while the plugin is deactivated
               and activated again. Before this the plugin could be
               deactivated in the middle of its own process(). */
            stopProcessingFromAudioThread();
            const ScopedLock sl (runLock);
            prepareToPlay (sr, bs);
        }
    }

    /** Poll whatever the plugin registered and tell it which are ready. This is
        how a Linux plugin gets to read its own X11 socket: it has no event loop
        of its own and relies on the host to notice and call back. */
    void serviceFds (const clap_plugin_t* p)
    {
        std::vector<FdEntry> snapshot;
        {
            const ScopedLock sl (fdLock);
            snapshot = fds;
        }
        if (snapshot.empty()) return;

        auto* ext = static_cast<const clap_plugin_posix_fd_support_t*>
                        (p->get_extension (p, CLAP_EXT_POSIX_FD_SUPPORT));
        if (ext == nullptr || ext->on_fd == nullptr) return;

        std::vector<pollfd> pfds;
        pfds.reserve (snapshot.size());
        for (const auto& e : snapshot)
        {
            short ev = 0;
            if (e.flags & CLAP_POSIX_FD_READ)  ev |= POLLIN;
            if (e.flags & CLAP_POSIX_FD_WRITE) ev |= POLLOUT;
            pfds.push_back ({ e.fd, ev, 0 });
        }

        // Zero timeout: this is a poll from inside our own timer, never a wait.
        if (::poll (pfds.data(), (nfds_t) pfds.size(), 0) <= 0) return;

        for (size_t i = 0; i < pfds.size(); ++i)
        {
            clap_posix_fd_flags_t got = 0;
            if (pfds[i].revents & POLLIN)  got |= CLAP_POSIX_FD_READ;
            if (pfds[i].revents & POLLOUT) got |= CLAP_POSIX_FD_WRITE;
            if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) got |= CLAP_POSIX_FD_ERROR;
            if (got != 0)
                ext->on_fd (p, pfds[i].fd, got);
        }
    }

    /** Fire any timer the plugin registered that is due. */
    void serviceTimers (const clap_plugin_t* p)
    {
        auto* ext = static_cast<const clap_plugin_timer_support_t*>
                        (p->get_extension (p, CLAP_EXT_TIMER_SUPPORT));
        if (ext == nullptr || ext->on_timer == nullptr) return;

        const auto now = Time::getMillisecondCounterHiRes();
        std::vector<clap_id> due;
        {
            const ScopedLock sl (fdLock);
            for (auto& t : timers)
                if (now >= t.nextDueMs)
                {
                    due.push_back (t.id);
                    t.nextDueMs = now + (double) t.periodMs;
                }
        }
        for (auto id : due)
            ext->on_timer (p, id);
    }

    //==============================================================================
    const String getName() const override                   { return description.name; }
    double getTailLengthSeconds() const override            { return 0.0; }
    bool acceptsMidi() const override                       { return hasNoteInput; }
    bool producesMidi() const override                      { return hasNoteOutput; }

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override;
    void processBlock (AudioBuffer<float>&, MidiBuffer&) override;

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                         { return gui != nullptr; }

    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const String getProgramName (int) override              { return {}; }
    void changeProgramName (int, const String&) override    {}

    void getStateInformation (MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void fillInPluginDescription (PluginDescription& d) const override { d = description; }

    /** Queued by a parameter being set from the UI; drained into the plugin at
        the top of the next block, because that is the only place CLAP allows
        parameter events to be delivered.

        Lock-free on purpose: the audio thread drains this, and a knob being
        dragged must never be able to block an audio callback. If the queue is
        full the write is dropped rather than waiting -- a lost intermediate
        value during a fast drag is invisible, a dropout is not, and the final
        value of any gesture still arrives. */
    void queueParameterChange (clap_id id, double plainValue)
    {
        /* One writer at a time: values come from the window's thread, from a
           sound being set, and from the audio thread itself (a controller
           mapped to a parameter). Two writing at once took the same place in
           the queue, and one value was lost or half-written. Held for a few
           instructions, so nobody waits to speak of. */
        const SpinLock::ScopedLockType oneWriter (queueWriters);
        const auto w = queueWrite.load (std::memory_order_relaxed);
        const auto next = (w + 1) % queueCapacity;
        if (next == queueRead.load (std::memory_order_acquire))
            return;                      // full; drop this one

        queue[w] = { id, plainValue };
        queueWrite.store (next, std::memory_order_release);
    }

    const clap_plugin_t* getPlugin() const { return plugin; }
    const Bundle& getBundle() const        { return *bundle; }
    juce::String getClapId() const         { return ClapPluginFormat::pluginIdFromIdentifier (description.fileOrIdentifier); }

    /* What the plugin said of the last preset it was asked to load
       (clap.preset-load, host side): loaded, or why not. Any thread. */
    std::atomic<int> presetAnswer { 0 };          // 0 nothing yet, 1 loaded, 2 failed
    juce::String presetError;                     // written before presetAnswer becomes 2

    /** The host struct a plugin is created with; it must outlive the plugin. */
    const clap_host_t* hostStruct() const { return &host; }

    /** Takes ownership of the plugin the factory made for this host struct. */
    void adopt (const clap_plugin_t* p) { plugin = p; }

private:
    //==============================================================================
    // Host callbacks. `request_*` may arrive from any thread.
    static ClapInstance* self (const clap_host_t* h) { return static_cast<ClapInstance*> (h->host_data); }

    static const void* CLAP_ABI hostGetExtension (const clap_host_t* h, const char* id)
    {
        if (h == nullptr || id == nullptr) return nullptr;

        /* clap.gui has to be offered, not just answered with null: a plugin that
           cannot ask the host to resize may decline to build its window at all,
           which is what Surge XT does -- the editor frame comes up empty. */
        if (std::strcmp (id, CLAP_EXT_GUI) == 0) return &hostGuiExt;

        /* A Linux plugin draws its own GUI on its own X11 connection. It has no
           event loop of its own, so it hands the host its socket and its redraw
           timer and expects to be called back. Without these two the window
           embeds and maps correctly and then never paints a single pixel --
           which is exactly how Surge XT fails. */
        if (std::strcmp (id, CLAP_EXT_POSIX_FD_SUPPORT) == 0) return &hostPosixFdExt;
        if (std::strcmp (id, CLAP_EXT_TIMER_SUPPORT) == 0)     return &hostTimerExt;

        /* Without this a plugin has to guess which thread it is on. That guess
           happens to be right when the host has only one thread, and wrong as
           soon as there is a separate audio thread -- which is why Surge XT
           builds its GUI in a single-threaded test and refuses to in the real
           out-of-process host. */
        if (std::strcmp (id, CLAP_EXT_THREAD_CHECK) == 0) return &hostThreadCheckExt;

        // So a plugin can say a preset it was given has loaded, or why it could not.
        if (std::strcmp (id, CLAP_EXT_PRESET_LOAD) == 0 || std::strcmp (id, CLAP_EXT_PRESET_LOAD_COMPAT) == 0) return &hostPresetLoadExt;

        /* Anything else: null is the normal answer for a host that does not
           implement something, and every plugin handles it. */
        return nullptr;
    }

    //==============================================================================
    /* Host side of clap.gui. The plugin calls these from the message thread when
       it wants its frame resized. */
    static void CLAP_ABI hostGuiResizeHintsChanged (const clap_host_t*) {}

    static bool CLAP_ABI hostGuiRequestResize (const clap_host_t* h, uint32_t width, uint32_t height)
    {
        auto* inst = self (h);
        if (inst == nullptr) return false;
        const auto asked = ((uint64_t) width << 32) | (uint64_t) height;
        inst->requestedEditorSize.store (asked);
        if (auto* ed = inst->getActiveEditor())
        {
            Component::SafePointer<Component> sp (ed);
            MessageManager::callAsync ([sp, inst, asked, width, height]
            {
                /* Only the newest request. Two in flight used to undo each other: TAL
                   Reverb 4 keeps its shape, so each size we gave it came back as a
                   request one pixel off, and applying the older request after the
                   newer one sent it a size it answered again -- the window changed
                   size forever and could not be moved or closed (#14). */
                if (sp == nullptr || inst->requestedEditorSize.load() != asked) return;
                applyRequestedEditorSize (sp.getComponent(), (int) width, (int) height);
            });
        }
        return true;
    }

    static bool CLAP_ABI hostGuiRequestShow (const clap_host_t*) { return false; }
    static bool CLAP_ABI hostGuiRequestHide (const clap_host_t*) { return false; }
    static void CLAP_ABI hostGuiClosed (const clap_host_t*, bool) {}

    static void CLAP_ABI hostPresetError (const clap_host_t* h, uint32_t, const char*, const char*, int32_t, const char* msg)
    {
        if (auto* inst = self (h))
        {
            inst->presetError = msg != nullptr ? String::fromUTF8 (msg) : String ("the plugin could not load it");
            inst->presetAnswer.store (2);
        }
    }
    static void CLAP_ABI hostPresetLoaded (const clap_host_t* h, uint32_t, const char*, const char*)
    {
        if (auto* inst = self (h)) inst->presetAnswer.store (1);
    }
    static constexpr clap_host_preset_load_t hostPresetLoadExt { &hostPresetError, &hostPresetLoaded };

    static constexpr clap_host_gui_t hostGuiExt
    {
        &hostGuiResizeHintsChanged,
        &hostGuiRequestResize,
        &hostGuiRequestShow,
        &hostGuiRequestHide,
        &hostGuiClosed
    };

    //==============================================================================
    /* Host side of clap.posix-fd-support: the plugin's file descriptors are
       polled on the message thread and on_fd() is called when one is ready. */
    static bool CLAP_ABI hostRegisterFd (const clap_host_t* h, int fd, clap_posix_fd_flags_t flags)
    {
        auto* inst = self (h);
        if (inst == nullptr || fd < 0) return false;
        const ScopedLock sl (inst->fdLock);
        for (auto& e : inst->fds) if (e.fd == fd) { e.flags = flags; return true; }
        inst->fds.push_back ({ fd, flags });
        return true;
    }

    static bool CLAP_ABI hostModifyFd (const clap_host_t* h, int fd, clap_posix_fd_flags_t flags)
    {
        auto* inst = self (h);
        if (inst == nullptr) return false;
        const ScopedLock sl (inst->fdLock);
        for (auto& e : inst->fds) if (e.fd == fd) { e.flags = flags; return true; }
        return false;
    }

    static bool CLAP_ABI hostUnregisterFd (const clap_host_t* h, int fd)
    {
        auto* inst = self (h);
        if (inst == nullptr) return false;
        const ScopedLock sl (inst->fdLock);
        for (auto it = inst->fds.begin(); it != inst->fds.end(); ++it)
            if (it->fd == fd) { inst->fds.erase (it); return true; }
        return false;
    }

    static constexpr clap_host_posix_fd_support_t hostPosixFdExt
    {
        &hostRegisterFd, &hostModifyFd, &hostUnregisterFd
    };

    //==============================================================================
    /* Host side of clap.timer-support. The plugin asks for a period and gets
       on_timer() at roughly that rate on the message thread. */
    static bool CLAP_ABI hostRegisterTimer (const clap_host_t* h, uint32_t periodMs, clap_id* timerId)
    {
        auto* inst = self (h);
        if (inst == nullptr || timerId == nullptr) return false;
        const ScopedLock sl (inst->fdLock);
        const auto id = inst->nextTimerId++;
        inst->timers.push_back ({ id, jmax (1u, periodMs), 0.0 });
        *timerId = id;
        return true;
    }

    static bool CLAP_ABI hostUnregisterTimer (const clap_host_t* h, clap_id timerId)
    {
        auto* inst = self (h);
        if (inst == nullptr) return false;
        const ScopedLock sl (inst->fdLock);
        for (auto it = inst->timers.begin(); it != inst->timers.end(); ++it)
            if (it->id == timerId) { inst->timers.erase (it); return true; }
        return false;
    }

    static constexpr clap_host_timer_support_t hostTimerExt
    {
        &hostRegisterTimer, &hostUnregisterTimer
    };

    //==============================================================================
    /* Host side of clap.thread-check. */
    static bool CLAP_ABI hostIsMainThread (const clap_host_t*)
    {
        return MessageManager::existsAndIsCurrentThread();
    }

    static bool CLAP_ABI hostIsAudioThread (const clap_host_t* h)
    {
        auto* inst = self (h);
        if (inst == nullptr) return false;
        const auto id = inst->audioThreadId.load();
        return id != nullptr && id == Thread::getCurrentThreadId();
    }

    static constexpr clap_host_thread_check_t hostThreadCheckExt
    {
        &hostIsMainThread, &hostIsAudioThread
    };

    static void CLAP_ABI hostRequestRestart (const clap_host_t* h)  { self (h)->restartRequested.store (true); }
    static void CLAP_ABI hostRequestProcess (const clap_host_t*)    {}
    static void CLAP_ABI hostRequestCallback (const clap_host_t* h) { self (h)->callbackRequested.store (true); }

    //==============================================================================
    std::shared_ptr<Bundle> bundle;
    const clap_plugin_t* plugin = nullptr;
    PluginDescription description;
    clap_host_t host {};

    const clap_plugin_params_t* params = nullptr;
    const clap_plugin_state_t* state = nullptr;
    const clap_plugin_gui_t* gui = nullptr;
    const clap_plugin_audio_ports_t* audioPorts = nullptr;
    const clap_plugin_note_ports_t* notePorts = nullptr;

    bool active = false, hasNoteInput = false, hasNoteOutput = false;
    bool activatedBefore = false;       // a later prepareToPlay is a reactivation, not the first load
    std::atomic<bool> processing { false };     // set by the audio thread
    std::atomic<bool> wantProcessing { false }; // set by whoever prepares us

    void stopProcessingFromAudioThread();

    bool isAudioThread() const
    {
        const auto id = audioThreadId.load();
        return id != nullptr && id == Thread::getCurrentThreadId();
    }
    bool noteDialectMidi = true;         // false = CLAP's own note events
    int mainInChannels = 0, mainOutChannels = 2;

    Array<ClapParameter*> clapParams;    // owned by AudioProcessor
    std::atomic<bool> restartRequested { false }, callbackRequested { false };
    std::atomic<uint64_t> requestedEditorSize { 0 };   // width<<32 | height

    /* Registered by the plugin through clap.posix-fd-support and
       clap.timer-support, serviced on the message thread. */
    struct FdEntry    { int fd; clap_posix_fd_flags_t flags; };
    struct TimerEntry { clap_id id; uint32_t periodMs; double nextDueMs; };
    /* Whichever thread last called processBlock. The plugin is entitled to ask
       whether it is on the audio thread, and the honest answer is "the one the
       host actually processes on", which we only learn by being called. */
    std::atomic<void*> audioThreadId { nullptr };

    CriticalSection fdLock;
    std::vector<FdEntry> fds;
    std::vector<TimerEntry> timers;
    clap_id nextTimerId = 1;
    int64_t steadyTime = 0;

    /* Single-producer/single-consumer ring: the message thread writes, the
       audio thread reads. Capacity is generous enough for every parameter of
       a large plugin to be re-sent in one go, which is what a reactivation
       does. */
    struct PendingParam { clap_id id; double plain; };
    static constexpr int queueCapacity = 4096;
    std::array<PendingParam, queueCapacity> queue {};
    std::atomic<int> queueWrite { 0 }, queueRead { 0 };
    SpinLock queueWriters;
    /* Held by a block while it runs, and by a restart the plugin asked for
       (request_restart) while it prepares the plugin again: the two never
       overlap. The audio thread only tries it -- a block that meets a
       restart is silent, it does not wait. */
    CriticalSection runLock;
public:
    void askToStopProcessing()  { wantProcessing.store (false); }
private:

    /* Event scratch for one process call. Lives here, not on the stack, so its
       storage is reserved once rather than allocated per block. */
    struct Events
    {
        std::vector<clap_event_header_t*> list;
        std::vector<clap_event_param_value_t> paramStore;
        std::vector<clap_event_note_t> noteStore;
        std::vector<clap_event_midi_t> midiStore;
    } events;
    MidiBuffer midiOut;                 // what the plugin plays, collected during process

    // Scratch buffers for the process call, sized in prepareToPlay.
    std::vector<float*> inPtrs, outPtrs;
    AudioBuffer<float> silentIn;

    friend class ClapParameter;
    friend class ClapEditor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClapInstance)
};

//==============================================================================
void ClapParameter::setValue (float newValue)
{
    const auto plain = toPlain (newValue);
    currentPlain.store (plain);
    owner.queueParameterChange (id, plain);
}

String ClapParameter::getText (float normalised, int maximumLength) const
{
    if (owner.params != nullptr && owner.params->value_to_text != nullptr)
    {
        char buf[CLAP_NAME_SIZE] = {};
        if (owner.params->value_to_text (owner.getPlugin(), id, toPlain (normalised), buf, sizeof (buf)))
        {
            buf[sizeof (buf) - 1] = 0;          // a plugin that filled it all
            return String::fromUTF8 (buf).substring (0, maximumLength);
        }
    }
    return String (toPlain (normalised), 2).substring (0, maximumLength);
}

float ClapParameter::getValueForText (const String& text) const
{
    if (owner.params != nullptr && owner.params->text_to_value != nullptr)
    {
        double plain = 0.0;
        if (owner.params->text_to_value (owner.getPlugin(), id, text.toRawUTF8(), &plain))
            return toNormalised (plain);
    }
    return toNormalised (text.getDoubleValue());
}

//==============================================================================
bool ClapInstance::initialise (double sampleRate, int blockSize, String& error)
{
    if (plugin == nullptr) { error = "no plugin"; return false; }
    if (! plugin->init (plugin)) { error = "the plugin refused to initialise"; return false; }

    params     = static_cast<const clap_plugin_params_t*>      (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
    state      = static_cast<const clap_plugin_state_t*>       (plugin->get_extension (plugin, CLAP_EXT_STATE));
    audioPorts = static_cast<const clap_plugin_audio_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS));
    notePorts  = static_cast<const clap_plugin_note_ports_t*>  (plugin->get_extension (plugin, CLAP_EXT_NOTE_PORTS));

    /* The GUI extension is only useful if the plugin can embed in an X11
       window; a floating-window-only plugin would need a different path, and
       claiming hasEditor() for one would give an empty frame. */
    if (auto* g = static_cast<const clap_plugin_gui_t*> (plugin->get_extension (plugin, CLAP_EXT_GUI)))
        if (g->is_api_supported != nullptr && g->is_api_supported (plugin, CLAP_WINDOW_API_X11, false))
            gui = g;

    // --- audio ports: the main ones decide the bus layout -----------------
    if (audioPorts != nullptr)
    {
        clap_audio_port_info_t info {};
        if (audioPorts->count (plugin, true) > 0 && audioPorts->get (plugin, 0, true, &info))
            mainInChannels = (int) info.channel_count;
        if (audioPorts->count (plugin, false) > 0 && audioPorts->get (plugin, 0, false, &info))
            mainOutChannels = (int) info.channel_count;
    }
    mainOutChannels = jmax (1, mainOutChannels);

    setPlayConfigDetails (mainInChannels, mainOutChannels, sampleRate, blockSize);

    // --- note ports: can it be played, and in which dialect? ---------------
    if (notePorts != nullptr && notePorts->count (plugin, true) > 0)
    {
        clap_note_port_info_t np {};
        if (notePorts->get (plugin, 0, true, &np))
        {
            hasNoteInput = true;
            /* Prefer CLAP's own note events: they carry note ids and per-note
               expression that MIDI 1.0 cannot. Fall back to MIDI when that is
               all the port accepts. */
            noteDialectMidi = (np.supported_dialects & CLAP_NOTE_DIALECT_CLAP) == 0;
        }
    }

    // A note effect -- an arpeggiator, a chord generator -- plays notes back out.
    hasNoteOutput = notePorts != nullptr && notePorts->count (plugin, false) > 0;

    // --- parameters --------------------------------------------------------
    if (params != nullptr && params->count != nullptr)
    {
        const uint32_t n = params->count (plugin);
        for (uint32_t i = 0; i < n; ++i)
        {
            clap_param_info_t info {};
            if (! params->get_info (plugin, i, &info)) continue;

            auto* cp = new ClapParameter (*this, info, (int) i);
            clapParams.add (cp);
            addHostedParameter (std::unique_ptr<HostedAudioProcessorParameter> (cp));

            double value = info.default_value;
            if (params->get_value != nullptr) params->get_value (plugin, info.id, &value);
            cp->setFromPlugin (value);
        }
    }

    description.numInputChannels  = mainInChannels;
    description.numOutputChannels = mainOutChannels;
    /* 60 Hz: this services the plugin's registered fds and timers as well as
       its main-thread callbacks, and a GUI redrawing at 30 fps wants to be
       polled faster than it draws. The poll is non-blocking and does nothing
       at all until the plugin registers something. */
    startTimerHz (60);

    return true;

}

void ClapInstance::prepareToPlay (double sampleRate, int blockSize)
{
    if (plugin == nullptr) return;

    if (active)
    {
        stopProcessingFromAudioThread();
        plugin->deactivate (plugin);
    }
    active = false;

    setRateAndBufferSizeDetails (sampleRate, blockSize);

    /* activate() is a main-thread call; start_processing() is not. CLAP is
       strict about this and a plugin may refuse to run at all if the host gets
       it wrong -- Surge XT reports "called on wrong thread" and then never
       draws its GUI. So processing is started by the audio thread itself, at
       the top of the first block after activation. */
    if (! plugin->activate (plugin, sampleRate, 1u, (uint32_t) jmax (1, blockSize))) return;
    active = true;
    wantProcessing.store (true);

    inPtrs.assign ((size_t) jmax (1, mainInChannels), nullptr);
    outPtrs.assign ((size_t) jmax (1, mainOutChannels), nullptr);
    /* A plugin with an input port that JUCE does not give us one for still has
       to be handed something: silence, not a null pointer. */
    silentIn.setSize (jmax (1, mainInChannels), jmax (1, blockSize));
    silentIn.clear();

    /* Reserve the event scratch now so the audio thread never has to grow it.
       A block can carry at most one event per sample in practice; reserving
       for the block size plus every parameter covers both notes and a full
       parameter re-send. */
    const size_t evRoom = (size_t) jmax (256, blockSize) + (size_t) clapParams.size();
    events.list.reserve (evRoom);
    events.paramStore.reserve (evRoom);
    events.noteStore.reserve (evRoom);
    events.midiStore.reserve (evRoom);
    midiOut.ensureSize (evRoom * 8);

    /* Reactivating resets the plugin to its own defaults, so anything the host
       had set is gone. Queue every current value to be re-sent at the first
       block -- otherwise preparing to play silently undoes a sound, which is
       exactly what happens when the audio device changes mid-session.

       Not on the first activation: the values here are still the plugin's
       defaults, setState comes next, and re-sending them at the first block
       would undo it. */
    if (activatedBefore && params != nullptr)
        for (auto* cp : clapParams)
            queueParameterChange (cp->getClapId(), cp->getPlain());
    activatedBefore = true;
}

void ClapInstance::releaseResources()
{
    if (plugin == nullptr || ! active) return;
    stopProcessingFromAudioThread();
    plugin->deactivate (plugin);
    active = false;
}

/* stop_processing() is [audio-thread] in clap/plugin.h, with no exception for
   teardown -- and Surge XT says so out loud when a host gets it wrong. So it
   is only ever called from processBlock(), and this just asks.

   Where the audio thread is still running blocks (the host reprepares a
   plugin mid-session) the wait below is all it takes. Where it has already
   stopped, nothing calls stop_processing at all: deactivate() is
   [main-thread & active] and is well defined from here regardless, and a
   plugin that is deactivated has by definition stopped processing. Calling it
   from the wrong thread to tidy a flag would be trading a real rule for a
   cosmetic one. */
void ClapInstance::stopProcessingFromAudioThread()
{
    wantProcessing.store (false);

    if (! processing.load() || plugin == nullptr || plugin->stop_processing == nullptr)
    {
        processing.store (false);
        return;
    }

    if (isAudioThread())
    {
        // Already on the audio thread: this is the one place it may happen.
        if (processing.exchange (false))
            plugin->stop_processing (plugin);
        return;
    }

    /* Give the audio thread a chance to notice and do it. 100 ms is far
       longer than any sane block, and this returns the moment it happens. */
    const auto deadline = Time::getMillisecondCounter() + 100;
    while (processing.load() && Time::getMillisecondCounter() < deadline)
        Thread::sleep (1);

    /* Still processing means no audio thread is left to ask -- we are being
       torn down. Drop the flag and let deactivate() do the rest. */
    processing.store (false);
}

void fillClapTransport (const AudioPlayHead::PositionInfo& pos, clap_event_transport& t)
{
    t = {};
    t.header.size = sizeof (t);
    t.header.type = CLAP_EVENT_TRANSPORT;
    t.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    if (pos.getIsPlaying())   t.flags |= CLAP_TRANSPORT_IS_PLAYING;
    if (pos.getIsRecording()) t.flags |= CLAP_TRANSPORT_IS_RECORDING;
    if (const auto bpm = pos.getBpm(); bpm.hasValue() && *bpm > 0.0)
    {
        t.flags |= CLAP_TRANSPORT_HAS_TEMPO;
        t.tempo = *bpm;
    }
    int num = 4, den = 4;
    if (const auto sig = pos.getTimeSignature(); sig.hasValue() && sig->numerator > 0 && sig->denominator > 0)
    {
        num = sig->numerator; den = sig->denominator;
        t.flags |= CLAP_TRANSPORT_HAS_TIME_SIGNATURE;
        t.tsig_num = (uint16_t) num; t.tsig_denom = (uint16_t) den;
    }
    if (const auto ppq = pos.getPpqPosition(); ppq.hasValue())
    {
        t.flags |= CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
        t.song_pos_beats = (clap_beattime) std::llround (*ppq * (double) CLAP_BEATTIME_FACTOR);
        // The bar this block starts in: a bar is so many quarter notes long.
        const double barLength = (double) num * 4.0 / (double) den;
        const double bar = std::floor (*ppq / barLength);
        t.bar_number = (int32_t) bar;
        t.bar_start = (clap_beattime) std::llround (bar * barLength * (double) CLAP_BEATTIME_FACTOR);
    }
    if (const auto secs = pos.getTimeInSeconds(); secs.hasValue())
    {
        t.flags |= CLAP_TRANSPORT_HAS_SECONDS_TIMELINE;
        t.song_pos_seconds = (clap_sectime) std::llround (*secs * (double) CLAP_SECTIME_FACTOR);
    }
}

bool clapAskToStopProcessing (AudioPluginInstance& instance)
{
    if (auto* c = dynamic_cast<ClapInstance*> (&instance)) { c->askToStopProcessing(); return true; }
    return false;
}

void ClapInstance::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    audioThreadId.store (Thread::getCurrentThreadId());

    // Being prepared again at the plugin's own request (timerCallback): silence for this block.
    const CriticalSection::ScopedTryLockType running (runLock);
    if (! running.isLocked())
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
        return;
    }

    /* This is the audio thread, which is the only place CLAP allows
       start_processing() and stop_processing() to be called from. */
    if (plugin != nullptr)
    {
        if (active && wantProcessing.load() && ! processing.load())
            processing.store (plugin->start_processing != nullptr && plugin->start_processing (plugin));
        else if (! wantProcessing.load() && processing.load())
        {
            if (plugin->stop_processing != nullptr) plugin->stop_processing (plugin);
            processing.store (false);
            return;                       // nothing more to do this block
        }
    }

    const int numSamples = buffer.getNumSamples();
    if (plugin == nullptr || ! processing.load() || numSamples <= 0)
    {
        for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch)
            buffer.clear (ch, 0, numSamples);
        return;
    }

    /* Events in: parameter changes queued from the UI, then notes. CLAP wants
       them in ascending time order, and everything we send is at frame 0 or at
       the message's own sample position, so the queue goes first. */
    /* Reused across blocks and reserved in prepareToPlay: processBlock runs on
       the audio thread and must not allocate. Capacity only ever grows, and
       only if a block somehow carries more events than reserved. */
    auto& ev = events;
    ev.list.clear();
    ev.paramStore.clear();
    ev.noteStore.clear();
    ev.midiStore.clear();

    {
        auto r = queueRead.load (std::memory_order_relaxed);
        const auto w = queueWrite.load (std::memory_order_acquire);
        while (r != w)
        {
            const auto pc = queue[r];
            clap_event_param_value_t e {};
            e.header.size = sizeof (e);
            e.header.type = CLAP_EVENT_PARAM_VALUE;
            e.header.time = 0;
            e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
            e.param_id = pc.id;
            e.port_index = -1; e.key = -1; e.channel = -1; e.note_id = -1;
            e.value = pc.plain;
            ev.paramStore.push_back (e);
            r = (r + 1) % queueCapacity;
        }
        queueRead.store (r, std::memory_order_release);
    }

    if (hasNoteInput)
    {
        ev.noteStore.reserve ((size_t) midi.getNumEvents());
        ev.midiStore.reserve ((size_t) midi.getNumEvents());
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            const auto time = (uint32_t) jlimit (0, numSamples - 1, meta.samplePosition);

            if (! noteDialectMidi && (m.isNoteOn() || m.isNoteOff()))
            {
                clap_event_note_t n {};
                n.header.size = sizeof (n);
                n.header.type = m.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF;
                n.header.time = time;
                n.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                n.note_id = -1;
                n.port_index = 0;
                n.channel = (int16_t) (m.getChannel() - 1);
                n.key = (int16_t) m.getNoteNumber();
                n.velocity = m.isNoteOn() ? m.getFloatVelocity() : 0.0;
                ev.noteStore.push_back (n);
            }
            else
            {
                /* All notes off and all sound off, when the notes went in as
                   CLAP note events: say it in that dialect too -- a wildcard
                   note-off (every key, every channel) and a choke -- since a
                   plugin that takes CLAP notes need not map CC 123 to them. */
                if (! noteDialectMidi && m.isController() && (m.getControllerNumber() == 123 || m.getControllerNumber() == 120))
                {
                    clap_event_note_t n {};
                    n.header.size = sizeof (n);
                    n.header.type = m.getControllerNumber() == 120 ? CLAP_EVENT_NOTE_CHOKE : CLAP_EVENT_NOTE_OFF;
                    n.header.time = time;
                    n.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                    n.note_id = -1;
                    n.port_index = 0;
                    n.channel = -1;
                    n.key = -1;
                    n.velocity = 0.0;
                    ev.noteStore.push_back (n);
                }
                // Everything else -- CC, bend, pressure -- goes as MIDI 1.0.
                const auto* raw = m.getRawData();
                const int len = m.getRawDataSize();
                if (len < 1 || len > 3) continue;
                clap_event_midi_t e {};
                e.header.size = sizeof (e);
                e.header.type = CLAP_EVENT_MIDI;
                e.header.time = time;
                e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                e.port_index = 0;
                std::memset (e.data, 0, sizeof (e.data));
                std::memcpy (e.data, raw, (size_t) len);
                ev.midiStore.push_back (e);
            }
        }
    }

    /* The pointers are gathered after the stores are filled: a vector that
       reallocates mid-fill would leave the list pointing at freed memory. */
    ev.list.reserve (ev.paramStore.size() + ev.noteStore.size() + ev.midiStore.size());
    for (auto& e : ev.paramStore) ev.list.push_back (&e.header);
    for (auto& e : ev.noteStore)  ev.list.push_back (&e.header);
    for (auto& e : ev.midiStore)  ev.list.push_back (&e.header);
    std::stable_sort (ev.list.begin(), ev.list.end(),
                      [] (auto* a, auto* b) { return a->time < b->time; });

    clap_input_events_t in {};
    in.ctx = &ev;
    in.size = [] (const clap_input_events_t* l) -> uint32_t
    { return (uint32_t) static_cast<Events*> (l->ctx)->list.size(); };
    in.get = [] (const clap_input_events_t* l, uint32_t i) -> const clap_event_header_t*
    { return static_cast<Events*> (l->ctx)->list[(size_t) i]; };

    /* Output events: the plugin tells us when it changes a parameter itself,
       which is what makes a knob on the plugin's own GUI move the mapping;
       and a note effect hands back the notes it plays. */
    midiOut.clear();
    clap_output_events_t out {};
    out.ctx = this;
    out.try_push = [] (const clap_output_events_t* l, const clap_event_header_t* h) -> bool
    {
        auto* me = static_cast<ClapInstance*> (l->ctx);
        if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE)
        {
            const auto* pv = reinterpret_cast<const clap_event_param_value_t*> (h);
            for (auto* cp : me->clapParams)
                if (cp->getClapId() == pv->param_id) { cp->setFromPlugin (pv->value); break; }
        }
        else if (h->space_id == CLAP_CORE_EVENT_SPACE_ID
                 && (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF || h->type == CLAP_EVENT_NOTE_CHOKE))
        {
            const auto* n = reinterpret_cast<const clap_event_note_t*> (h);
            const int ch = jlimit (1, 16, n->channel + 1), key = jlimit (0, 127, (int) n->key);
            if (h->type == CLAP_EVENT_NOTE_ON)
                me->midiOut.addEvent (MidiMessage::noteOn (ch, key, (float) jlimit (0.0, 1.0, n->velocity)), (int) h->time);
            else
                me->midiOut.addEvent (MidiMessage::noteOff (ch, key, (float) jlimit (0.0, 1.0, n->velocity)), (int) h->time);
        }
        else if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_MIDI)
        {
            const auto* e = reinterpret_cast<const clap_event_midi_t*> (h);
            const int len = MidiMessage::getMessageLengthFromFirstByte (e->data[0]);
            if (len >= 1 && len <= 3) me->midiOut.addEvent (e->data, len, (int) h->time);
        }
        return true;
    };

    // --- buffers ----------------------------------------------------------
    for (size_t ch = 0; ch < inPtrs.size(); ++ch)
        inPtrs[ch] = (int) ch < buffer.getNumChannels() && (int) ch < mainInChannels
                       ? buffer.getWritePointer ((int) ch)
                       : silentIn.getWritePointer ((int) jmin ((int) ch, silentIn.getNumChannels() - 1));
    for (size_t ch = 0; ch < outPtrs.size(); ++ch)
        outPtrs[ch] = (int) ch < buffer.getNumChannels()
                        ? buffer.getWritePointer ((int) ch)
                        : silentIn.getWritePointer (0);

    clap_audio_buffer_t ab_in {}, ab_out {};
    ab_in.data32 = inPtrs.data();   ab_in.channel_count  = (uint32_t) inPtrs.size();
    ab_out.data32 = outPtrs.data(); ab_out.channel_count = (uint32_t) outPtrs.size();

    clap_process_t proc {};
    proc.steady_time = steadyTime;
    proc.frames_count = (uint32_t) numSamples;
    /* The rig's tempo and position, where the host keeps one (the plugin host
       process does): a synced delay, an arpeggiator or a sampler follows it as
       the VST3 version does. With no play head, null: CLAP allows a free-running host. */
    clap_event_transport_t transport {};
    proc.transport = nullptr;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
        {
            fillClapTransport (*pos, transport);
            proc.transport = &transport;
        }
    proc.audio_inputs = mainInChannels > 0 ? &ab_in : nullptr;
    proc.audio_inputs_count = mainInChannels > 0 ? 1u : 0u;
    proc.audio_outputs = &ab_out;
    proc.audio_outputs_count = 1;
    proc.in_events = &in;
    proc.out_events = &out;

    const auto status = plugin->process (plugin, &proc);
    steadyTime += numSamples;

    if (status == CLAP_PROCESS_ERROR)
        buffer.clear();

    // Anything JUCE gave us beyond the plugin's own outputs must not be stale.
    for (int ch = mainOutChannels; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    midi.swapWith (midiOut);            // what it played, if anything; the input is spent
}

//==============================================================================
void ClapInstance::getStateInformation (MemoryBlock& destData)
{
    destData.reset();
    if (state == nullptr || state->save == nullptr) return;

    clap_ostream_t os {};
    os.ctx = &destData;
    os.write = [] (const clap_ostream_t* stream, const void* src, uint64_t numBytes) -> int64_t
    {
        static_cast<MemoryBlock*> (stream->ctx)->append (src, (size_t) numBytes);
        return (int64_t) numBytes;
    };
    // A save that failed part-way is no state at all: what it wrote before failing must not be kept as the sound.
    if (! state->save (plugin, &os)) destData.reset();
}

void ClapInstance::setStateInformation (const void* data, int size)
{
    if (state == nullptr || state->load == nullptr || data == nullptr || size <= 0) return;

    struct Reader { const char* data; int size; int pos; } reader { (const char*) data, size, 0 };
    clap_istream_t is {};
    is.ctx = &reader;
    is.read = [] (const clap_istream_t* stream, void* dest, uint64_t numBytes) -> int64_t
    {
        auto* r = static_cast<Reader*> (stream->ctx);
        const auto n = jmin ((int) numBytes, r->size - r->pos);
        if (n <= 0) return 0;
        std::memcpy (dest, r->data + r->pos, (size_t) n);
        r->pos += n;
        return (int64_t) n;
    };
    state->load (plugin, &is);

    /* The plugin's parameters have moved underneath us; tell the UI. And queue
       the sound's own values: anything still queued from before -- what
       prepareToPlay re-sends after the audio device changed, which is the old
       sound -- goes to the plugin at the next block, and would undo this one.
       These follow it in the queue, so the sound is what the plugin ends on. */
    if (params != nullptr && params->get_value != nullptr)
        for (auto* cp : clapParams)
        {
            double v = 0.0;
            if (params->get_value (plugin, cp->getClapId(), &v))
            {
                cp->setFromPlugin (v);
                queueParameterChange (cp->getClapId(), v);
            }
        }
}

//==============================================================================
/** The plugin's own window, embedded in a JUCE component.

    CLAP hands us a native X11 window id to parent into, which is exactly what
    JUCE's XEmbedComponent exists for. */
class ClapEditor final : public AudioProcessorEditor,
                         private ComponentPeer::ScaleFactorListener
{
public:
    ClapEditor (ClapInstance& o) : AudioProcessorEditor (o), owner (o)
    {
        auto* plugin = owner.getPlugin();
        auto* gui = owner.gui;

        if (gui == nullptr || gui->create == nullptr
            || ! gui->create (plugin, CLAP_WINDOW_API_X11, false))
        {
            setSize (400, 120);
            return;
        }

        created = true;

        /* X11 embedding is XEmbed, which is a protocol and not just a reparent:
           the client waits to be told it has been embedded before it will draw.
           Doing the reparent by hand gives a correctly sized, completely blank
           window. XEmbedComponent speaks it -- and with no client window id it
           runs the host-initiated flow, which is the order CLAP uses: we supply
           a window, the plugin parents itself into it. */
        /* withIgnoreXembedMapped matters here. XEmbedComponent normally waits to
           see XEMBED_MAPPED on a client window it discovered itself before it
           maps anything. A CLAP plugin is handed the host window and parents
           itself into it, so there is no discovery and the flag is never read
           -- the plugin is correctly embedded inside a window that is never
           mapped, and the editor stays blank. JUCE's own plugin hosting sets
           this for the same reason. */
        /* The plugin's own window does not size ours: a CLAP asks through
           request_resize. Letting both do it (as this once did) gave two
           sizes to fight over -- XEmbed pushes the plugin's window back to
           ours on every move, the plugin pushes back -- and the window shook
           on a move or a resize until it could not even be closed (TAL Reverb,
           LSP). JUCE's own VST and VST3 hosting turn it off for the same reason. */
        embed = std::make_unique<XEmbedComponent> (XEmbedComponentOptions{}
                                                       .withWantsKeyboardFocus (true)
                                                       .withAllowForeignWidgetToResizeComponent (false)
                                                       .withIgnoreXembedMapped (true));
        addAndMakeVisible (*embed);

        uint32_t w = 600, h = 400;
        if (gui->get_size != nullptr && ! gui->get_size (plugin, &w, &h)) { w = 600; h = 400; }
        setSize ((int) jmax (64u, w), (int) jmax (64u, h));

        setResizable (gui->can_resize != nullptr && gui->can_resize (plugin), false);
    }

    ~ClapEditor() override
    {
        followScaleOf (nullptr);
        if (embed != nullptr) embed->removeClient();
        if (created && owner.gui != nullptr && owner.gui->destroy != nullptr)
            owner.gui->destroy (owner.getPlugin());
    }

    /* The host window exists once we are in a window, not in the constructor,
       so the plugin cannot be parented any earlier than this. */
    void parentHierarchyChanged() override  { if (attached) followScaleOf (getPeer()); attachIfPossible(); refreshEmbedMapping(); }
    void visibilityChanged() override       { attachIfPossible(); refreshEmbedMapping(); }

    void resized() override
    {
        if (embed != nullptr)
        {
            embed->setBounds (getLocalBounds());
            embed->updateEmbeddedBounds();
        }
        /* Not back to the plugin when this is the size it just asked for: it
           has it already, and a plugin that asks again from set_size would
           go round. */
        const auto asked = owner.requestedEditorSize.load();
        const bool itsOwn = applyingPluginSize
                         || (asked != 0 && toOurs ((uint32_t) (asked >> 32)) == getWidth() && toOurs ((uint32_t) (asked & 0xffffffffu)) == getHeight());
        if (attached && ! itsOwn)
            sendSizeToPlugin (toPlugins (getWidth()), toPlugins (getHeight()));
    }

    void paint (Graphics& g) override
    {
        if (created) return;
        g.fillAll (Colours::black);
        g.setColour (Colours::white);
        g.drawFittedText ("This plugin has no window that can be embedded.",
                          getLocalBounds().reduced (10), Justification::centred, 2);
    }

    /* The size the plugin asked for (request_resize): it has it already, so
       it is not sent back to it, whatever the window does meanwhile. In the
       screen's pixels, as every size a CLAP gives or takes on X11. */
    void applyPluginSize (int w, int h)
    {
        const ScopedValueSetter<bool> applying (applyingPluginSize, true);
        setSize (toOurs ((uint32_t) jmax (1, w)), toOurs ((uint32_t) jmax (1, h)));
    }

private:
    bool applyingPluginSize = false;
    ComponentPeer* scalePeer = nullptr;

    /* A CLAP's sizes are the screen's pixels; a component's are what they are
       before the desktop's scale. Taken for one another, a window at 200% was
       twice as big as the plugin in it, the rest of it black (#23). */
    double scaleNow() const
    {
        auto* peer = getPeer();
        const auto scale = peer != nullptr ? peer->getPlatformScaleFactor() : 1.0;
        return scale > 0.0 ? scale : 1.0;
    }
    int toOurs (uint32_t pixels) const      { return jmax (1, roundToInt ((double) pixels / scaleNow())); }
    uint32_t toPlugins (int size) const     { return (uint32_t) jmax (1, roundToInt ((double) size * scaleNow())); }

    void followScaleOf (ComponentPeer* peer)
    {
        if (peer == scalePeer) return;
        if (scalePeer != nullptr && ComponentPeer::isValidPeer (scalePeer)) scalePeer->removeScaleFactorListener (this);
        scalePeer = peer;
        if (scalePeer != nullptr) scalePeer->addScaleFactorListener (this);
    }

    /* The desktop's scale was changed, or the window went to a screen with another. */
    void nativeScaleFactorChanged (double) override
    {
        MessageManager::callAsync ([sp = Component::SafePointer<ClapEditor> (this)]
        {
            if (sp == nullptr || ! sp->attached) return;
            auto* gui = sp->owner.gui;
            auto* plugin = sp->owner.getPlugin();
            if (gui->set_scale != nullptr) gui->set_scale (plugin, sp->scaleNow());
            sp->fitToPlugin();
        });
    }

    /* set_size must only ever be given a size adjust_size has approved -- a
       plugin may reject anything else, and Surge XT does, by refusing the size
       and warning about it. Returns the size actually agreed. */
    std::pair<uint32_t, uint32_t> sendSizeToPlugin (uint32_t w, uint32_t h, bool evenIfNotAttached = false)
    {
        auto* gui = owner.gui;
        auto* plugin = owner.getPlugin();
        if (gui == nullptr || gui->set_size == nullptr) return { w, h };
        if (! evenIfNotAttached && ! attached) return { w, h };
        if (gui->can_resize == nullptr || ! gui->can_resize (plugin)) return { w, h };

        if (gui->adjust_size != nullptr)
        {
            uint32_t aw = w, ah = h;
            if (gui->adjust_size (plugin, &aw, &ah) && aw > 0 && ah > 0)
            { w = aw; h = ah; }
        }
        gui->set_size (plugin, w, h);
        return { w, h };
    }

    /* XEmbedComponent only maps its X11 windows while the component is
       showing, and it learns that from a listener that does not fire for every
       way a component can start showing. The out-of-process host creates the
       editor before the window is made visible, so the mapping check runs once
       with isShowing() false and never again: the plugin is correctly parented
       into a window that is never mapped, and nothing is drawn. Nudging the
       bounds re-runs the check once we really are showing. */
    void refreshEmbedMapping()
    {
        if (embed == nullptr || ! isShowing()) return;

        const auto b = embed->getBounds();
        if (b.isEmpty()) return;

        embed->setBounds (b.withHeight (b.getHeight() + 1));
        embed->setBounds (b);
        embed->updateEmbeddedBounds();
    }

    void attachIfPossible()
    {
        if (attached || ! created || embed == nullptr) return;

        /* Wait until this component is genuinely on screen. A plugin asked to
           embed into a window that is not yet showing can simply decline to
           build its GUI -- Surge XT does, and the editor then stays blank
           forever because nothing asks it again. isShowing() is the honest
           test: it means this component and every parent is visible and has a
           peer. */
        if (! isShowing() || getPeer() == nullptr) return;

        auto* gui = owner.gui;
        auto* plugin = owner.getPlugin();
        if (gui == nullptr || gui->set_parent == nullptr) return;

        embed->setBounds (getLocalBounds());
        const auto hostWindow = embed->getHostWindowID();
        if (hostWindow == 0) return;

        /* The order clap/ext/gui.h sets out: scale, then size, then parent,
           then show. Size after parenting leaves plugins drawing wrongly. */
        uint32_t unscaledW = 0, unscaledH = 0;
        if (gui->get_size != nullptr) gui->get_size (plugin, &unscaledW, &unscaledH);
        if (gui->set_scale != nullptr)
            gui->set_scale (plugin, scaleNow());

        uint32_t w = 0, h = 0;
        if (gui->get_size == nullptr || ! gui->get_size (plugin, &w, &h) || w == 0 || h == 0)
        {
            w = toPlugins (getWidth());
            h = toPlugins (getHeight());
        }
        if (gui->can_resize != nullptr && gui->can_resize (plugin))
        {
            const auto agreed = sendSizeToPlugin (w, h, true);
            w = agreed.first; h = agreed.second;
        }

        clap_window_t win {};
        win.api = CLAP_WINDOW_API_X11;
        win.x11 = hostWindow;
        if (! gui->set_parent (plugin, &win)) return;

        attached = true;
        followScaleOf (getPeer());
        if (gui->show != nullptr) gui->show (plugin);

        /* Some take the scale and stay as small as they were, but fill a window
           that is bigger (Dragonfly, the Zam plugins): theirs stays scaled up,
           unless the plugin turns out not to have followed it. */
        if (scaleNow() > 1.0 && w == unscaledW && h == unscaledH)
            Timer::callAfterDelay (300, [sp = Component::SafePointer<ClapEditor> (this)] { if (sp != nullptr) sp->fitToPlugin(); });
        else
            applyPluginSize ((int) w, (int) h);

        embed->updateEmbeddedBounds();
    }

    void fitToPlugin()
    {
        uint32_t w = 0, h = 0;
        if (attached && owner.gui->get_size != nullptr && owner.gui->get_size (owner.getPlugin(), &w, &h) && w > 0 && h > 0)
            applyPluginSize ((int) w, (int) h);
    }

    ClapInstance& owner;
    std::unique_ptr<XEmbedComponent> embed;
    bool created = false;
    bool attached = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClapEditor)
};

static void applyRequestedEditorSize (juce::Component* editor, int w, int h)
{
    if (auto* ce = dynamic_cast<ClapEditor*> (editor)) ce->applyPluginSize (w, h);
    else if (editor != nullptr) editor->setSize (juce::jmax (1, w), juce::jmax (1, h));
}

AudioProcessorEditor* ClapInstance::createEditor()
{
    return gui != nullptr ? new ClapEditor (*this) : nullptr;
}

//==============================================================================
std::unique_ptr<AudioPluginInstance> ClapPluginFormat::createInstance (const PluginDescription& desc,
                                                                      double sampleRate, int blockSize,
                                                                      String& error)
{
    const File file (pathFromIdentifier (desc.fileOrIdentifier));
    const auto wantedId = pluginIdFromIdentifier (desc.fileOrIdentifier);

    auto bundle = Bundle::open (file);
    if (bundle == nullptr) { error = "Could not open " + file.getFileName(); return {}; }

    const auto* factory = bundle->factory();
    if (factory == nullptr || factory->create_plugin == nullptr)
    { error = "That file has no CLAP plugin factory."; return {}; }

    /* Find the descriptor whose id we were asked for; a bundle can hold
       several, and loading the wrong one would be worse than failing. */
    String id = wantedId;
    if (id.isEmpty())
    {
        const uint32_t n = factory->get_plugin_count (factory);
        if (n > 0)
            if (const auto* d = factory->get_plugin_descriptor (factory, 0))
                if (d->id != nullptr) id = String::fromUTF8 (d->id);
    }
    if (id.isEmpty()) { error = "That bundle holds no plugins."; return {}; }

    auto instance = std::make_unique<ClapInstance> (bundle, nullptr, desc);
    const auto* created = factory->create_plugin (factory, instance->hostStruct(), id.toRawUTF8());
    if (created == nullptr) { error = "The plugin could not be created."; return {}; }

    instance->adopt (created);
    if (! instance->initialise (sampleRate, blockSize, error)) return {};
    return instance;
}

void ClapPluginFormat::createPluginInstance (const PluginDescription& desc, double sampleRate,
                                             int blockSize, PluginCreationCallback callback)
{
    String error;
    auto instance = createInstance (desc, sampleRate, blockSize, error);
    if (callback != nullptr)
        callback (std::move (instance), error);
}

//==============================================================================
namespace
{
    /** One run of preset discovery: what the providers declare (the indexer's
        side), then what they say of each file (the metadata receiver's side). */
    struct Discovery
    {
        String wantedId;                            // this plugin's CLAP id: presets for another of the bundle's are left out
        int limit = 20000;

        // Declared by the provider.
        StringArray extensions;                     // without the dot, lower case; empty: any file
        bool anyFile = false;
        struct Location { String name; uint32_t kind; String path; };
        std::vector<Location> locations;
        std::map<String, String> packs;             // sound pack id -> name

        // Said of the file (or the plugin) being read now.
        uint32_t kind = CLAP_PRESET_DISCOVERY_LOCATION_FILE;
        String path;
        StringArray group;
        std::vector<ClapPreset> found;
        bool currentWanted = true, currentNamed = false;
        std::vector<bool> forOther;                 // per preset: names plugins, none of them this one

        ClapPreset* current() { return found.empty() ? nullptr : &found.back(); }

        static Discovery& of (const clap_preset_discovery_indexer_t* i) { return *static_cast<Discovery*> (i->indexer_data); }
        static Discovery& of (const clap_preset_discovery_metadata_receiver_t* r) { return *static_cast<Discovery*> (r->receiver_data); }

        static bool CLAP_ABI declareFiletype (const clap_preset_discovery_indexer_t* i, const clap_preset_discovery_filetype_t* t)
        {
            if (t == nullptr) return false;
            auto& d = of (i);
            const auto ext = String::fromUTF8 (t->file_extension != nullptr ? t->file_extension : "").trimCharactersAtStart (".").toLowerCase();
            if (ext.isEmpty()) d.anyFile = true; else d.extensions.addIfNotAlreadyThere (ext);
            return true;
        }
        static bool CLAP_ABI declareLocation (const clap_preset_discovery_indexer_t* i, const clap_preset_discovery_location_t* l)
        {
            if (l == nullptr) return false;
            of (i).locations.push_back ({ String::fromUTF8 (l->name != nullptr ? l->name : ""), l->kind,
                                          String::fromUTF8 (l->location != nullptr ? l->location : "") });
            return true;
        }
        static bool CLAP_ABI declareSoundpack (const clap_preset_discovery_indexer_t* i, const clap_preset_discovery_soundpack_t* p)
        {
            if (p == nullptr || p->id == nullptr) return false;
            of (i).packs[String::fromUTF8 (p->id)] = String::fromUTF8 (p->name != nullptr ? p->name : p->id);
            return true;
        }
        static const void* CLAP_ABI indexerExtension (const clap_preset_discovery_indexer_t*, const char*) { return nullptr; }

        static void CLAP_ABI onError (const clap_preset_discovery_metadata_receiver_t*, int32_t, const char*) {}
        static bool CLAP_ABI beginPreset (const clap_preset_discovery_metadata_receiver_t* r, const char* name, const char* key)
        {
            auto& d = of (r);
            if ((int) d.found.size() >= d.limit) return false;
            ClapPreset p;
            p.kind = (int) d.kind;
            p.location = d.path;
            p.loadKey = String::fromUTF8 (key != nullptr ? key : "");
            p.name = String::fromUTF8 (name != nullptr ? name : "").trim();
            if (p.name.isEmpty()) p.name = File (d.path).getFileNameWithoutExtension();
            p.group = d.group;
            d.found.push_back (std::move (p));
            d.forOther.push_back (false);
            d.currentNamed = false;
            return true;
        }
        static void CLAP_ABI addPluginId (const clap_preset_discovery_metadata_receiver_t* r, const clap_universal_plugin_id_t* id)
        {
            auto& d = of (r);
            if (d.found.empty() || id == nullptr || id->abi == nullptr || id->id == nullptr) return;
            // For this plugin if any id it names is this one's; a preset that names none is for every plugin of the bundle.
            const bool ours = String::fromUTF8 (id->abi) == "clap" && String::fromUTF8 (id->id) == d.wantedId;
            if (! d.currentNamed) { d.forOther.back() = ! ours; d.currentNamed = true; }
            else if (ours) d.forOther.back() = false;
        }
        static void CLAP_ABI setSoundpack (const clap_preset_discovery_metadata_receiver_t* r, const char* pack)
        {
            auto& d = of (r);
            if (auto* p = d.current(); p != nullptr && pack != nullptr)
                if (const auto it = d.packs.find (String::fromUTF8 (pack)); it != d.packs.end() && it->second.isNotEmpty())
                    p->group.insert (0, it->second);
        }
        static void CLAP_ABI setFlags (const clap_preset_discovery_metadata_receiver_t*, uint32_t) {}
        static void CLAP_ABI addWords (const clap_preset_discovery_metadata_receiver_t* r, const char* text)
        {
            if (auto* p = of (r).current(); p != nullptr && text != nullptr) p->also << " " << String::fromUTF8 (text);
        }
        static void CLAP_ABI setTimestamps (const clap_preset_discovery_metadata_receiver_t*, clap_timestamp, clap_timestamp) {}
        static void CLAP_ABI addExtra (const clap_preset_discovery_metadata_receiver_t*, const char*, const char*) {}

        /** Reads one provider: its declarations, then every file in its locations. */
        void read (const clap_preset_discovery_factory_t& factory, const char* providerId)
        {
            clap_preset_discovery_indexer_t indexer {};
            indexer.clap_version = CLAP_VERSION;
            indexer.name = "StageRig";
            indexer.indexer_data = this;
            indexer.declare_filetype = &declareFiletype;
            indexer.declare_location = &declareLocation;
            indexer.declare_soundpack = &declareSoundpack;
            indexer.get_extension = &indexerExtension;

            extensions.clear(); anyFile = false; locations.clear(); packs.clear();
            const auto* provider = factory.create (&factory, &indexer, providerId);
            if (provider == nullptr) return;
            if (provider->init != nullptr && provider->init (provider) && provider->get_metadata != nullptr)
            {
                clap_preset_discovery_metadata_receiver_t receiver {};
                receiver.receiver_data = this;
                receiver.on_error = &onError;
                receiver.begin_preset = &beginPreset;
                receiver.add_plugin_id = &addPluginId;
                receiver.set_soundpack_id = &setSoundpack;
                receiver.set_flags = &setFlags;
                receiver.add_creator = &addWords;
                receiver.set_description = &addWords;
                receiver.set_timestamps = &setTimestamps;
                receiver.add_feature = &addWords;
                receiver.add_extra_info = &addExtra;

                for (const auto& l : locations)
                {
                    if ((int) found.size() >= limit) break;
                    kind = l.kind;
                    if (l.kind == CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN)
                    {
                        path.clear();
                        group = l.name.isNotEmpty() ? StringArray { l.name } : StringArray();
                        provider->get_metadata (provider, CLAP_PRESET_DISCOVERY_LOCATION_PLUGIN, nullptr, &receiver);
                        continue;
                    }
                    const File root (l.path);
                    Array<File> files;
                    if (root.isDirectory())
                    {
                        for (const auto& f : root.findChildFiles (File::findFiles, true, "*"))
                            if (anyFile || extensions.isEmpty() || extensions.contains (f.getFileExtension().trimCharactersAtStart (".").toLowerCase()))
                                files.add (f);
                        files.sort();
                    }
                    else if (root.existsAsFile())
                        files.add (root);
                    for (const auto& f : files)
                    {
                        if ((int) found.size() >= limit) break;
                        path = f.getFullPathName();
                        // The location, then the folders the file is in below it.
                        group.clear();
                        if (l.name.isNotEmpty()) group.add (l.name);
                        if (root.isDirectory())
                            for (const auto& part : StringArray::fromTokens (f.getParentDirectory().getRelativePathFrom (root), "/", ""))
                                if (part.isNotEmpty() && part != ".") group.add (part);
                        provider->get_metadata (provider, CLAP_PRESET_DISCOVERY_LOCATION_FILE, path.toRawUTF8(), &receiver);
                    }
                }
            }
            if (provider->destroy != nullptr) provider->destroy (provider);
        }
    };
}

std::vector<ClapPreset> clapPresets (AudioPluginInstance& instance, int limit)
{
    auto* clap = dynamic_cast<ClapInstance*> (&instance);
    if (clap == nullptr) return {};
    const auto* factory = clap->getBundle().presetFactory();
    if (factory == nullptr || factory->count == nullptr || factory->get_descriptor == nullptr || factory->create == nullptr) return {};

    Discovery d;
    d.wantedId = clap->getClapId();
    d.limit = limit;
    const uint32_t providers = factory->count (factory);
    for (uint32_t i = 0; i < providers; ++i)
        if (const auto* desc = factory->get_descriptor (factory, i); desc != nullptr && desc->id != nullptr)
            d.read (*factory, desc->id);

    std::vector<ClapPreset> out;
    for (size_t i = 0; i < d.found.size(); ++i)
        if (! d.forOther[i])
        {
            d.found[i].also = d.found[i].also.trim();
            out.push_back (std::move (d.found[i]));
        }
    return out;
}

bool clapLoadPreset (AudioPluginInstance& instance, int kind, const String& location, const String& loadKey, String& error)
{
    auto* clap = dynamic_cast<ClapInstance*> (&instance);
    if (clap == nullptr || clap->getPlugin() == nullptr) { error = "not a CLAP plugin"; return false; }
    const auto* p = clap->getPlugin();
    auto* ext = static_cast<const clap_plugin_preset_load_t*> (p->get_extension (p, CLAP_EXT_PRESET_LOAD));
    if (ext == nullptr) ext = static_cast<const clap_plugin_preset_load_t*> (p->get_extension (p, CLAP_EXT_PRESET_LOAD_COMPAT));
    if (ext == nullptr || ext->from_location == nullptr) { error = "the plugin cannot be given its presets"; return false; }

    const bool inFile = kind == CLAP_PRESET_DISCOVERY_LOCATION_FILE;
    // Gone since it was listed: some plugins say yes to a file that is not there and change nothing.
    if (inFile && ! File (location).existsAsFile()) { error = File (location).getFileName() + " is not there any more"; return false; }
    clap->presetAnswer.store (0);
    if (! ext->from_location (p, (uint32_t) kind, inFile ? location.toRawUTF8() : nullptr,
                              loadKey.isNotEmpty() ? loadKey.toRawUTF8() : nullptr))
    {
        error = clap->presetAnswer.load() == 2 ? clap->presetError : String ("the plugin could not load it");
        return false;
    }
    /* A plugin may finish loading later, on its audio thread (which runs on its
       own here), and say so: waited for a moment, so the sound kept after this
       is the new one. One that never says goes on after that moment. */
    for (int waited = 0; clap->presetAnswer.load() == 0 && waited < 1000; waited += 5) Thread::sleep (5);
    if (clap->presetAnswer.load() == 2) { error = clap->presetError; return false; }
    return true;
}

//==============================================================================
ClapPluginFormat::ClapPluginFormat() = default;
ClapPluginFormat::~ClapPluginFormat() = default;

String ClapPluginFormat::makeIdentifier (const String& path, const String& pluginId)
{
    return pluginId.isEmpty() ? path : path + String::charToString (kIdSeparator) + pluginId;
}

String ClapPluginFormat::pathFromIdentifier (const String& identifier)
{
    return identifier.upToFirstOccurrenceOf (String::charToString (kIdSeparator), false, false);
}

String ClapPluginFormat::pluginIdFromIdentifier (const String& identifier)
{
    return identifier.fromFirstOccurrenceOf (String::charToString (kIdSeparator), false, false);
}

//==============================================================================
void ClapPluginFormat::findAllTypesForFile (OwnedArray<PluginDescription>& results,
                                            const String& fileOrIdentifier)
{
    const File file (pathFromIdentifier (fileOrIdentifier));
    if (! fileMightContainThisPluginType (file.getFullPathName())) return;

    auto bundle = Bundle::open (file);
    if (bundle == nullptr) return;

    const auto* factory = bundle->factory();
    if (factory == nullptr || factory->get_plugin_count == nullptr
        || factory->get_plugin_descriptor == nullptr)
        return;

    /* One bundle, possibly several plugins: Surge XT ships the synth and its
       effects in one file. Each gets its own description. */
    const auto wanted = pluginIdFromIdentifier (fileOrIdentifier);
    const uint32_t count = factory->get_plugin_count (factory);

    for (uint32_t i = 0; i < count; ++i)
    {
        const auto* d = factory->get_plugin_descriptor (factory, i);
        if (d == nullptr || d->id == nullptr) continue;

        // Asked for one in particular (a rescan of a known plugin): skip the rest.
        if (wanted.isNotEmpty() && String::fromUTF8 (d->id) != wanted) continue;

        results.add (new PluginDescription (describe (*d, file)));
    }
}

bool ClapPluginFormat::fileMightContainThisPluginType (const String& fileOrIdentifier)
{
    const File f (pathFromIdentifier (fileOrIdentifier));
    return f.hasFileExtension ("clap") && f.existsAsFile();
}

String ClapPluginFormat::getNameOfPluginFromIdentifier (const String& fileOrIdentifier)
{
    return File (pathFromIdentifier (fileOrIdentifier)).getFileNameWithoutExtension();
}

bool ClapPluginFormat::pluginNeedsRescanning (const PluginDescription& desc)
{
    return File (pathFromIdentifier (desc.fileOrIdentifier)).getLastModificationTime()
             != desc.lastFileModTime;
}

bool ClapPluginFormat::doesPluginStillExist (const PluginDescription& desc)
{
    return File (pathFromIdentifier (desc.fileOrIdentifier)).existsAsFile();
}

StringArray ClapPluginFormat::searchPathsForPlugins (const FileSearchPath& path, bool recursive, bool)
{
    StringArray found;
    for (int i = 0; i < path.getNumPaths(); ++i)
        for (const auto& f : path[i].findChildFiles (File::findFiles, recursive, "*.clap"))
            found.add (f.getFullPathName());

    found.sort (true);
    return found;
}

FileSearchPath ClapPluginFormat::getDefaultLocationsToSearch()
{
    /* The locations the CLAP specification names for Linux, plus the one
       yabridge uses for bridged Windows plugins. */
    FileSearchPath path;
    path.add (File::getSpecialLocation (File::userHomeDirectory).getChildFile (".clap"));
    path.add (File ("/usr/lib/clap"));
    path.add (File ("/usr/local/lib/clap"));
    return path;
}

} // namespace perf

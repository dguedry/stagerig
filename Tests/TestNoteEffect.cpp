/*  A CLAP note effect for the tests: everything it hears comes back out, the
    notes an octave up. Small enough to trust, so EngineTest can tell what a
    MIDI processor in a slot's chain does to the notes after it -- and that
    a plugin's MIDI output makes it back from the host process at all.

    It has one setting, "Last note", which it changes itself as it renders
    (a CLAP output event), the way a plugin's own edits reach the host. Its
    saved state is that setting, as the 8 bytes of a double. */

#include <clap/clap.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
const char* const features[] = { CLAP_PLUGIN_FEATURE_NOTE_EFFECT, nullptr };

const clap_plugin_descriptor_t descriptor = {
    CLAP_VERSION_INIT,
    "studio.stagerig.test-octave-up",
    "StageRig Test Octave Up",
    "StageRig",
    "", "", "", "1.0",
    "Plays every note an octave higher (for tests)",
    features
};

uint32_t notePortCount (const clap_plugin_t*, bool) { return 1; }

bool notePortGet (const clap_plugin_t*, uint32_t index, bool isInput, clap_note_port_info_t* info)
{
    if (index != 0) return false;
    info->id = isInput ? 0 : 1;
    info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    std::strncpy (info->name, isInput ? "In" : "Out", sizeof (info->name));
    return true;
}

const clap_plugin_note_ports_t notePorts = { notePortCount, notePortGet };

uint32_t audioPortCount (const clap_plugin_t*, bool) { return 0; }
bool audioPortGet (const clap_plugin_t*, uint32_t, bool, clap_audio_port_info_t*) { return false; }
const clap_plugin_audio_ports_t audioPorts = { audioPortCount, audioPortGet };

int16_t up (int16_t key) { return key + 12 <= 127 ? (int16_t) (key + 12) : key; }

// "Last note": the key of the last note on, set by the plugin itself as it renders.
struct State { std::atomic<double> lastNote { 0.0 }; };
State& stateOf (const clap_plugin_t* p) { return *static_cast<State*> (p->plugin_data); }
constexpr clap_id kLastNote = 0;

uint32_t paramCount (const clap_plugin_t*) { return 1; }
bool paramInfo (const clap_plugin_t*, uint32_t index, clap_param_info_t* info)
{
    if (index != 0) return false;
    *info = {};
    info->id = kLastNote;
    info->flags = CLAP_PARAM_IS_STEPPED;
    std::strncpy (info->name, "Last note", sizeof (info->name));
    info->min_value = 0.0; info->max_value = 127.0; info->default_value = 0.0;
    return true;
}
bool paramValue (const clap_plugin_t* p, clap_id id, double* v)
{
    if (id != kLastNote) return false;
    *v = stateOf (p).lastNote.load();
    return true;
}
bool paramToText (const clap_plugin_t*, clap_id, double v, char* out, uint32_t size) { std::snprintf (out, size, "%d", (int) v); return true; }
bool paramFromText (const clap_plugin_t*, clap_id, const char* text, double* v)     { *v = std::atof (text); return true; }
void takeParamEvents (const clap_plugin_t* p, const clap_input_events_t* in)
{
    for (uint32_t i = 0, n = in->size (in); i < n; ++i)
    {
        const auto* h = in->get (in, i);
        if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE)
        {
            const auto* e = reinterpret_cast<const clap_event_param_value_t*> (h);
            if (e->param_id == kLastNote) stateOf (p).lastNote.store (e->value);
        }
    }
}
void paramFlush (const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t*) { takeParamEvents (p, in); }
const clap_plugin_params_t paramsExt = { paramCount, paramInfo, paramValue, paramToText, paramFromText, paramFlush };

bool stateSave (const clap_plugin_t* p, const clap_ostream_t* out)
{
    const double v = stateOf (p).lastNote.load();
    return out->write (out, &v, sizeof (v)) == (int64_t) sizeof (v);
}
bool stateLoad (const clap_plugin_t* p, const clap_istream_t* in)
{
    double v = 0.0;
    if (in->read (in, &v, sizeof (v)) != (int64_t) sizeof (v)) return false;
    stateOf (p).lastNote.store (v);
    return true;
}
const clap_plugin_state_t stateExt = { stateSave, stateLoad };

// The plugin changes its own setting and tells the host, as it renders.
void lastNoteFromPlugin (const clap_plugin_t* plugin, const clap_process_t* p, int key, uint32_t time)
{
    stateOf (plugin).lastNote.store ((double) key);
    clap_event_param_value_t e {};
    e.header.size = sizeof (e); e.header.time = time; e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    e.header.type = CLAP_EVENT_PARAM_VALUE; e.header.flags = 0;
    e.param_id = kLastNote; e.cookie = nullptr;
    e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
    e.value = (double) key;
    p->out_events->try_push (p->out_events, &e.header);
}

clap_process_status process (const clap_plugin_t* plugin, const clap_process_t* p)
{
    takeParamEvents (plugin, p->in_events);

    for (uint32_t ch = 0; ch < p->audio_outputs_count; ++ch)
        for (uint32_t c = 0; c < p->audio_outputs[ch].channel_count; ++c)
            std::memset (p->audio_outputs[ch].data32[c], 0, sizeof (float) * p->frames_count);

    const uint32_t n = p->in_events->size (p->in_events);
    for (uint32_t i = 0; i < n; ++i)
    {
        const auto* h = p->in_events->get (p->in_events, i);
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
        if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF)
        {
            clap_event_note_t e = *reinterpret_cast<const clap_event_note_t*> (h);
            if (h->type == CLAP_EVENT_NOTE_ON) lastNoteFromPlugin (plugin, p, e.key, h->time);
            e.key = up (e.key);
            e.port_index = 0;
            p->out_events->try_push (p->out_events, &e.header);
        }
        else if (h->type == CLAP_EVENT_MIDI)
        {
            clap_event_midi_t e = *reinterpret_cast<const clap_event_midi_t*> (h);
            const int status = e.data[0] & 0xf0;
            if (status == 0x90 && e.data[2] > 0) lastNoteFromPlugin (plugin, p, e.data[1], h->time);
            if (status == 0x80 || status == 0x90) e.data[1] = (uint8_t) up (e.data[1]);
            p->out_events->try_push (p->out_events, &e.header);
        }
    }
    return CLAP_PROCESS_CONTINUE;
}

const void* getExtension (const clap_plugin_t*, const char* id)
{
    if (std::strcmp (id, CLAP_EXT_NOTE_PORTS) == 0)  return &notePorts;
    if (std::strcmp (id, CLAP_EXT_AUDIO_PORTS) == 0) return &audioPorts;
    if (std::strcmp (id, CLAP_EXT_PARAMS) == 0)      return &paramsExt;
    if (std::strcmp (id, CLAP_EXT_STATE) == 0)       return &stateExt;
    return nullptr;
}

bool init (const clap_plugin_t*)                                   { return true; }
void destroy (const clap_plugin_t* p)                              { delete static_cast<State*> (p->plugin_data); delete p; }
bool activate (const clap_plugin_t*, double, uint32_t, uint32_t)   { return true; }
void deactivate (const clap_plugin_t*)                             {}
bool startProcessing (const clap_plugin_t*)                        { return true; }
void stopProcessing (const clap_plugin_t*)                         {}
void reset (const clap_plugin_t*)                                  {}
void onMainThread (const clap_plugin_t*)                           {}

uint32_t factoryCount (const clap_plugin_factory_t*) { return 1; }
const clap_plugin_descriptor_t* factoryDescriptor (const clap_plugin_factory_t*, uint32_t i) { return i == 0 ? &descriptor : nullptr; }

const clap_plugin_t* factoryCreate (const clap_plugin_factory_t*, const clap_host_t*, const char* id)
{
    if (std::strcmp (id, descriptor.id) != 0) return nullptr;
    auto* p = new clap_plugin_t {};
    p->desc = &descriptor;
    p->plugin_data = new State();
    p->init = init;
    p->destroy = destroy;
    p->activate = activate;
    p->deactivate = deactivate;
    p->start_processing = startProcessing;
    p->stop_processing = stopProcessing;
    p->reset = reset;
    p->process = process;
    p->get_extension = getExtension;
    p->on_main_thread = onMainThread;
    return p;
}

const clap_plugin_factory_t factory = { factoryCount, factoryDescriptor, factoryCreate };

bool entryInit (const char*) { return true; }
void entryDeinit()           {}
const void* entryFactory (const char* id) { return std::strcmp (id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : nullptr; }
}

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = { CLAP_VERSION_INIT, entryInit, entryDeinit, entryFactory };

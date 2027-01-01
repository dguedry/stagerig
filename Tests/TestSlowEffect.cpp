/*  A CLAP audio effect for the tests: what goes in comes out at half its level,
    with the sidechain added -- and it takes its time over each block, as long as
    its "Milliseconds" says, as a heavy effect would. With sums this plain, EngineTest
    can say exactly what should come out of many of them, and in which block. */

#include <clap/clap.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>

namespace
{
const char* const features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_STEREO, nullptr };
const clap_plugin_descriptor_t descriptor = { CLAP_VERSION_INIT, "studio.stagerig.test-slow-half", "StageRig Test Slow Half", "StageRig", "", "", "", "1.0", "Half the level, slowly (for tests)", features };

struct State { std::atomic<double> ms { 0.6 }; };
State& stateOf (const clap_plugin_t* p) { return *static_cast<State*> (p->plugin_data); }

uint32_t portCount (const clap_plugin_t*, bool isInput) { return isInput ? 2 : 1; }
bool portGet (const clap_plugin_t*, uint32_t index, bool isInput, clap_audio_port_info_t* info)
{
    if (index >= (isInput ? 2u : 1u)) return false;
    *info = {};
    info->id = (isInput ? 0u : 10u) + index;
    std::strncpy (info->name, index == 0 ? "Main" : "Sidechain", sizeof (info->name) - 1);
    info->flags = index == 0 ? CLAP_AUDIO_PORT_IS_MAIN : 0;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports_t audioPorts = { portCount, portGet };

uint32_t paramCount (const clap_plugin_t*) { return 1; }
bool paramInfo (const clap_plugin_t*, uint32_t index, clap_param_info_t* info)
{
    if (index != 0) return false;
    *info = {};
    std::strncpy (info->name, "Milliseconds", sizeof (info->name) - 1);
    info->min_value = 0.0; info->max_value = 100.0; info->default_value = 0.6;
    return true;
}
bool paramValue (const clap_plugin_t* p, clap_id, double* v)                        { *v = stateOf (p).ms.load(); return true; }
bool paramToText (const clap_plugin_t*, clap_id, double v, char* out, uint32_t size) { std::snprintf (out, size, "%g", v); return true; }
bool paramFromText (const clap_plugin_t*, clap_id, const char* text, double* v)      { *v = std::atof (text); return true; }
void paramFlush (const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t*)
{
    for (uint32_t i = 0, n = in->size (in); i < n; ++i)
        if (const auto* h = in->get (in, i); h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE)
            stateOf (p).ms.store (reinterpret_cast<const clap_event_param_value_t*> (h)->value);
}
const clap_plugin_params_t paramsExt = { paramCount, paramInfo, paramValue, paramToText, paramFromText, paramFlush };

clap_process_status process (const clap_plugin_t* plugin, const clap_process_t* p)
{
    paramFlush (plugin, p->in_events, p->out_events);
    const auto ns = (long) (stateOf (plugin).ms.load() * 1.0e6);
    const timespec t { ns / 1000000000L, ns % 1000000000L };
    ::nanosleep (&t, nullptr);
    for (uint32_t c = 0; c < 2; ++c)
        for (uint32_t i = 0; i < p->frames_count; ++i)
            p->audio_outputs[0].data32[c][i] = 0.5f * p->audio_inputs[0].data32[c][i]
                                             + (p->audio_inputs_count > 1 && p->audio_inputs[1].data32 != nullptr ? p->audio_inputs[1].data32[c][i] : 0.0f);
    return CLAP_PROCESS_CONTINUE;
}

const void* getExtension (const clap_plugin_t*, const char* id)
{
    if (std::strcmp (id, CLAP_EXT_AUDIO_PORTS) == 0) return &audioPorts;
    if (std::strcmp (id, CLAP_EXT_PARAMS) == 0)      return &paramsExt;
    return nullptr;
}

const clap_plugin_t* factoryCreate (const clap_plugin_factory_t*, const clap_host_t*, const char* id)
{
    if (std::strcmp (id, descriptor.id) != 0) return nullptr;
    auto* p = new clap_plugin_t {};
    p->desc = &descriptor;
    p->plugin_data = new State();
    p->init = [] (const clap_plugin_t*) { return true; };
    p->destroy = [] (const clap_plugin_t* q) { delete static_cast<State*> (q->plugin_data); delete q; };
    p->activate = [] (const clap_plugin_t*, double, uint32_t, uint32_t) { return true; };
    p->deactivate = [] (const clap_plugin_t*) {};
    p->start_processing = [] (const clap_plugin_t*) { return true; };
    p->stop_processing = [] (const clap_plugin_t*) {};
    p->reset = [] (const clap_plugin_t*) {};
    p->process = process;
    p->get_extension = getExtension;
    p->on_main_thread = [] (const clap_plugin_t*) {};
    return p;
}

const clap_plugin_factory_t factory = { [] (const clap_plugin_factory_t*) -> uint32_t { return 1; },
                                        [] (const clap_plugin_factory_t*, uint32_t i) { return i == 0 ? &descriptor : nullptr; },
                                        factoryCreate };
}

extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = { CLAP_VERSION_INIT, [] (const char*) { return true; }, [] {},
    [] (const char* id) -> const void* { return std::strcmp (id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : nullptr; } };

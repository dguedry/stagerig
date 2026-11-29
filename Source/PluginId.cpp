#include "PluginId.h"
#include "ClapPluginFormat.h"

namespace perf
{
using namespace juce;

String stablePluginId (const PluginDescription& d)
{
    if (d.pluginFormatName == "VST3" || d.pluginFormatName == "VST")
        return d.uniqueId != 0 ? d.pluginFormatName.toLowerCase() + ":" + String::toHexString (d.uniqueId) : String();
    if (d.pluginFormatName == ClapPluginFormat::getFormatName())
    {
        const auto id = ClapPluginFormat::pluginIdFromIdentifier (d.fileOrIdentifier);
        return id.isNotEmpty() ? "clap:" + id : String();
    }
    if (d.pluginFormatName == "LV2") return d.fileOrIdentifier.isNotEmpty() ? "lv2:" + d.fileOrIdentifier : String();
    return {};
}

void applyStablePluginId (PluginDescription& d, const String& id)
{
    const auto kind = id.upToFirstOccurrenceOf (":", false, false), rest = id.fromFirstOccurrenceOf (":", false, false);
    if (rest.isEmpty()) return;
    if ((kind == "vst3" && d.pluginFormatName == "VST3") || (kind == "vst" && d.pluginFormatName == "VST")) d.uniqueId = rest.getHexValue32();
    else if (kind == "clap" && d.pluginFormatName == ClapPluginFormat::getFormatName())
        d.fileOrIdentifier = ClapPluginFormat::makeIdentifier (ClapPluginFormat::pathFromIdentifier (d.fileOrIdentifier), rest);
    else if (kind == "lv2" && d.pluginFormatName == "LV2") d.fileOrIdentifier = rest;
}

} // namespace perf

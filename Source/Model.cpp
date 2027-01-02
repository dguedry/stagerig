#include "Model.h"
#include "GmSynth.h"
#include "I18n.h"
#include <map>

using namespace juce;

namespace perf
{

namespace
{
    DynamicObject* obj (const var& v) { return v.getDynamicObject(); }

    template <typename T>
    T prop (const var& v, const char* name, T def)
    {
        if (auto* o = obj (v))
            if (o->hasProperty (name))
                return static_cast<T> (o->getProperty (name));
        return def;
    }

    String propStr (const var& v, const char* name, const String& def = {})
    {
        if (auto* o = obj (v))
            if (o->hasProperty (name))
                return o->getProperty (name).toString();
        return def;
    }
}

//==============================================================================
static var effectsToVar (const std::vector<EffectDef>& effects)
{
    Array<var> arr;
    for (auto& e : effects) arr.add (e.toVar());
    return arr;
}

static std::vector<EffectDef> effectsFromVar (const var& parent, const char* key = "effects")
{
    std::vector<EffectDef> out;
    if (auto* arr = obj (parent) != nullptr ? obj (parent)->getProperty (key).getArray() : nullptr)
        for (auto& e : *arr) out.push_back (EffectDef::fromVar (e));
    return out;
}

/* An output's, a send's or an input's own effects keep their knobs too:
   written only when there are some, so setups without stay as they were. */
static void panelToVar (DynamicObject& o, const std::vector<PanelKnob>& panel, int onTablet = -1)
{
    if (onTablet >= 0) o.setProperty ("panelOnTablet", onTablet > 0);
    if (panel.empty()) return;
    Array<var> arr;
    for (auto& k : panel) arr.add (k.toVar());
    o.setProperty ("panel", arr);
}

static std::vector<PanelKnob> panelFromVar (const var& parent)
{
    std::vector<PanelKnob> out;
    if (auto* arr = obj (parent) != nullptr ? obj (parent)->getProperty ("panel").getArray() : nullptr)
        for (auto& k : *arr) out.push_back (PanelKnob::fromVar (k));
    return out;
}

static int panelOnTabletFromVar (const var& parent)
{
    if (auto* o = obj (parent); o != nullptr && o->hasProperty ("panelOnTablet")) return (bool) o->getProperty ("panelOnTablet") ? 1 : 0;
    return -1;
}

std::vector<std::vector<int>> EffectDef::defaultBandChords()
{
    /* The chords of a major key as a big band section voices them: the 6th
       on I and IV, 7ths on the rest, and a diminished 7th on each step in
       between, so a chromatic passing note is harmonised too. */
    const std::vector<int> sixth { 0, 4, 7, 9 }, minor7 { 0, 3, 7, 10 }, dom7 { 0, 4, 7, 10 }, halfDim { 0, 3, 6, 10 }, dim7 { 0, 3, 6, 9 };
    return { sixth, dim7, minor7, dim7, minor7, sixth, dim7, dom7, dim7, minor7, dim7, halfDim };
}

var EffectDef::toVar() const
{
    auto* o = new DynamicObject();
    if (isSend())
    {
        o->setProperty ("kind", "midiSend");
        o->setProperty ("port", portIdentifier);
        o->setProperty ("portName", portName);
        if (channel > 0)  o->setProperty ("channel", channel);
        if (bankMsb >= 0) o->setProperty ("bankMsb", bankMsb);
        if (bankLsb >= 0) o->setProperty ("bankLsb", bankLsb);
        if (patch >= 0)   o->setProperty ("patch", patch);
        o->setProperty ("bypassed", bypassed);
        return var (o);
    }
    if (isBuiltIn())
    {
        o->setProperty ("kind", kind == Kind::arpeggio ? "arpeggio" : kind == Kind::chord ? "chord" : kind == Kind::scale ? "scale" : kind == Kind::bigBand ? "bigBand"
                              : kind == Kind::humanize ? "humanize" : kind == Kind::phrase ? "phrase" : kind == Kind::voice ? "voice" : kind == Kind::controller ? "controller" : kind == Kind::falls ? "falls" : "run");
        if (kind == Kind::arpeggio)
        {
            o->setProperty ("rate", arpRate);
            o->setProperty ("mode", arpMode);
            o->setProperty ("octaves", arpOctaves);
            o->setProperty ("gate", arpGate);
            if (arpLatch) o->setProperty ("latch", true);
        }
        else if (kind == Kind::chord) o->setProperty ("chord", chordType);
        else if (kind == Kind::humanize)
        {
            o->setProperty ("timing", humanTimingMs);
            o->setProperty ("velocity", humanVelocity);
        }
        else if (kind == Kind::falls)
        {
            o->setProperty ("fall", fallSteps);
            o->setProperty ("shake", shakeSemitones);
            if (voiceLow > 0)     o->setProperty ("lowest", voiceLow);
            if (voiceHigh < 127)  o->setProperty ("highest", voiceHigh);
        }
        else if (kind == Kind::controller)
        {
            o->setProperty ("from", ctrlFrom);
            o->setProperty ("to", ctrlTo);
            o->setProperty ("low", ctrlLow);
            o->setProperty ("high", ctrlHigh);
        }
        else if (kind == Kind::voice)
        {
            o->setProperty ("voice", voicePick);
            o->setProperty ("short", voiceShort);
            o->setProperty ("gather", voiceGatherMs);
            if (voiceLow > 0)     o->setProperty ("lowest", voiceLow);
            if (voiceHigh < 127)  o->setProperty ("highest", voiceHigh);
            if (voiceTrill > 0) { o->setProperty ("trill", voiceTrill); o->setProperty ("trillRate", voiceTrillRate); if (voiceBend > 0) o->setProperty ("bend", voiceBend); }
        }
        else if (kind == Kind::phrase)
        {
            if (phraseName.isNotEmpty()) o->setProperty ("name", phraseName);
            o->setProperty ("beats", phraseBeats);
            if (phraseRoot >= 0) o->setProperty ("root", phraseRoot);
            if (phraseRoot == -2) o->setProperty ("fixed", true);
            if (phraseStop) o->setProperty ("stop", true);
            if (phraseLoop) o->setProperty ("loop", true);
            Array<var> notes;
            for (const auto& n : phraseNotes) { Array<var> one; one.add (n.beat); one.add (n.length); one.add (n.note); one.add (n.velocity); notes.add (var (one)); }
            o->setProperty ("notes", var (notes));
        }
        else
        {
            o->setProperty ("root", scaleRoot);
            o->setProperty ("scale", scaleMode);
            if (kind == Kind::run)
            {
                o->setProperty ("notes", runNotes);
                o->setProperty ("beats", runBeats);
                if (runDegree) o->setProperty ("degree", runDegree);
                if (runDown) o->setProperty ("down", true);
                if (runToKey) o->setProperty ("toKey", true);
                if (! runHoldLast) o->setProperty ("holdLast", false);
            }
            if (kind == Kind::bigBand)
            {
                Array<var> rows;
                for (const auto& row : bandChords) { Array<var> notes; for (int n : row) notes.add (n); rows.add (var (notes)); }
                o->setProperty ("chords", var (rows));
            }
            if (! followSongKey) o->setProperty ("ownKey", true);
        }
        o->setProperty ("bypassed", bypassed);
        return var (o);
    }
    if (auto xml = plugin.createXml())
        o->setProperty ("plugin", xml->toString (XmlElement::TextFormat().singleLine()));
    o->setProperty ("state", state.toBase64Encoding());
    if (stateFormat.isNotEmpty()) o->setProperty ("stateFormat", stateFormat);
    if (soundName.isNotEmpty()) o->setProperty ("soundName", soundName);
    if (sidechain != sidechainNone) o->setProperty ("sidechain", sidechain);
    o->setProperty ("bypassed", bypassed);
    return var (o);
}

EffectDef EffectDef::fromVar (const var& v)
{
    EffectDef e;
    if (propStr (v, "kind") == "midiSend")
    {
        e.kind = Kind::midiSend;
        e.portIdentifier = propStr (v, "port");
        e.portName = propStr (v, "portName");
        e.channel = jlimit (0, 16, prop<int> (v, "channel", 0));
        e.bankMsb = jlimit (-1, 127, prop<int> (v, "bankMsb", -1));
        e.bankLsb = jlimit (-1, 127, prop<int> (v, "bankLsb", -1));
        e.patch   = jlimit (-1, 127, prop<int> (v, "patch", -1));
        e.bypassed = prop<bool> (v, "bypassed", false);
        return e;
    }
    if (const auto kind = propStr (v, "kind"); kind == "arpeggio" || kind == "chord" || kind == "scale" || kind == "run" || kind == "bigBand" || kind == "humanize" || kind == "phrase" || kind == "voice" || kind == "controller" || kind == "falls")
    {
        e.kind = kind == "arpeggio" ? Kind::arpeggio : kind == "chord" ? Kind::chord : kind == "scale" ? Kind::scale : kind == "bigBand" ? Kind::bigBand
               : kind == "humanize" ? Kind::humanize : kind == "phrase" ? Kind::phrase : kind == "voice" ? Kind::voice : kind == "controller" ? Kind::controller : kind == "falls" ? Kind::falls : Kind::run;
        if (e.kind == Kind::falls)
        {
            e.fallSteps = jlimit (3, 24, prop<int> (v, "fall", 8));
            e.shakeSemitones = jlimit (1, 12, prop<int> (v, "shake", 3));
            e.voiceLow = jlimit (0, 127, prop<int> (v, "lowest", 0));
            e.voiceHigh = jlimit (e.voiceLow, 127, prop<int> (v, "highest", 127));
        }
        if (e.kind == Kind::controller)
        {
            e.ctrlFrom = jlimit (0, 127, prop<int> (v, "from", 1));
            e.ctrlTo = jlimit (0, 127, prop<int> (v, "to", 11));
            e.ctrlLow = jlimit (0, 127, prop<int> (v, "low", 0));
            e.ctrlHigh = jlimit (0, 127, prop<int> (v, "high", 127));
        }
        if (e.kind == Kind::voice)
        {
            e.voicePick = jlimit (0, 8, prop<int> (v, "voice", 1));
            e.voiceShort = jlimit (0, 2, prop<int> (v, "short", 0));
            e.voiceGatherMs = jlimit (0, 50, prop<int> (v, "gather", 10));
            e.voiceLow = jlimit (0, 127, prop<int> (v, "lowest", 0));
            e.voiceHigh = jlimit (e.voiceLow, 127, prop<int> (v, "highest", 127));
            e.voiceTrill = jlimit (0, 4, prop<int> (v, "trill", 0));
            e.voiceTrillRate = jlimit (2.0f, 12.0f, (float) prop<double> (v, "trillRate", 6.0));
            e.voiceBend = prop<int> (v, "bend", 0) == 100 ? 100 : jlimit (0, 48, prop<int> (v, "bend", 0));
        }
        if (e.kind == Kind::humanize)
        {
            e.humanTimingMs = jlimit (0, 100, prop<int> (v, "timing", 12));
            e.humanVelocity = jlimit (0, 64, prop<int> (v, "velocity", 10));
        }
        if (e.kind == Kind::phrase)
        {
            e.phraseName = propStr (v, "name");
            e.phraseBeats = jlimit (0.0f, 1024.0f, (float) prop<double> (v, "beats", 0.0));
            if (e.phraseBeats > 0.0f) e.phraseBeats = jmax (0.25f, e.phraseBeats);      // a phrase shorter than that would loop hundreds of times a block
            e.phraseRoot = prop<bool> (v, "fixed", false) ? -2 : jlimit (-1, 127, prop<int> (v, "root", -1));
            e.phraseStop = prop<bool> (v, "stop", false);
            e.phraseLoop = prop<bool> (v, "loop", false);
            if (auto* notes = v.getProperty ("notes", var()).getArray())
                for (const auto& one : *notes)
                    if (auto* f = one.getArray(); f != nullptr && f->size() == 4 && e.phraseNotes.size() < 512)
                        e.phraseNotes.push_back ({ jlimit (0.0f, 1024.0f, (float) (double) (*f)[0]), jlimit (0.0f, 1024.0f, (float) (double) (*f)[1]),
                                                   jlimit (0, 127, (int) (*f)[2]), jlimit (1, 127, (int) (*f)[3]) });
        }
        if (auto* rows = v.getProperty ("chords", var()).getArray(); rows != nullptr && rows->size() == 12)
            for (int r = 0; r < 12; ++r)
            {
                auto& row = e.bandChords[(size_t) r];
                row.clear();
                if (auto* notes = (*rows)[r].getArray())
                    for (const auto& n : *notes) if (row.size() < 8) row.push_back (jlimit (-36, 36, (int) n));
            }
        e.runNotes   = jlimit (2, 16, prop<int> (v, "notes", 8));
        e.runBeats   = jlimit (0.25f, 16.0f, (float) prop<double> (v, "beats", 1.0));
        e.runDegree  = jlimit (0, 6, prop<int> (v, "degree", 0));
        e.runDown    = prop<bool> (v, "down", false) ? 1 : 0;
        e.runToKey   = prop<bool> (v, "toKey", false) ? 1 : 0;
        e.runHoldLast = prop<bool> (v, "holdLast", true);
        e.followSongKey = ! prop<bool> (v, "ownKey", false);
        e.arpRate    = jlimit (0, 4, prop<int> (v, "rate", 2));
        e.arpMode    = jlimit (0, 4, prop<int> (v, "mode", 0));
        e.arpOctaves = jlimit (1, 4, prop<int> (v, "octaves", 1));
        e.arpGate    = jlimit (5, 100, prop<int> (v, "gate", 80));
        e.arpLatch   = prop<bool> (v, "latch", false);
        e.chordType  = jlimit (0, 9, prop<int> (v, "chord", 0));
        e.scaleRoot  = jlimit (0, 11, prop<int> (v, "root", 0));
        e.scaleMode  = jlimit (0, 10, prop<int> (v, "scale", 0));
        e.bypassed   = prop<bool> (v, "bypassed", false);
        return e;
    }
    if (auto xml = parseXML (propStr (v, "plugin")))
        e.plugin.loadFromXml (*xml);
    e.sidechain = jmax ((int) sidechainTrack, prop<int> (v, "sidechain", sidechainNone));
    e.state.fromBase64Encoding (propStr (v, "state"));
    e.stateFormat = propStr (v, "stateFormat");
    e.soundName = propStr (v, "soundName");
    e.bypassed = prop<bool> (v, "bypassed", false);
    return e;
}

//==============================================================================
var SlotDef::toVar() const
{
    auto* o = new DynamicObject();
    if (auto xml = plugin.createXml())
        o->setProperty ("plugin", xml->toString (XmlElement::TextFormat().singleLine()));
    o->setProperty ("state", state.toBase64Encoding());
    if (stateFormat.isNotEmpty()) o->setProperty ("stateFormat", stateFormat);
    if (soundName.isNotEmpty()) o->setProperty ("soundName", soundName);
    if (soundFile.isNotEmpty()) o->setProperty ("soundFile", soundFile);
    o->setProperty ("enabled", enabled);
    o->setProperty ("gainDb", gainDb);
    if (matchDb != 0.0f) o->setProperty ("matchDb", matchDb);
    o->setProperty ("transpose", transpose);
    o->setProperty ("lowKey", lowKey);
    o->setProperty ("highKey", highKey);
    o->setProperty ("lowVelocity", lowVelocity);
    o->setProperty ("highVelocity", highVelocity);
    o->setProperty ("velocityCurve", velocityCurve);
    if (! velocityPoints.empty()) o->setProperty ("velocityPoints", velocityPointsText (velocityPoints));
    o->setProperty ("pan", pan);
    if (! panelParams.empty()) { Array<var> ids; for (const auto& id : panelParams) ids.add (id); o->setProperty ("panel", var (ids)); }
    if (controlMap.isNotEmpty()) o->setProperty ("controlMap", controlMap);
    o->setProperty ("outChannel", outChannel);
    if (output >= 0) o->setProperty ("output", output);
    if (! hearsAll())
    {
        Array<var> chans;
        for (int ch = 1; ch <= 16; ++ch) if (hears (ch)) chans.add (ch);
        o->setProperty ("listensTo", chans);
    }
    if (! hearsPedal) o->setProperty ("pedal", false);
    if (isGm())
    {
        o->setProperty ("kind", "gm");
        Array<var> mix;
        for (int ch = 1; ch <= 16; ++ch)
        {
            const auto& c = gmChannels[(size_t) ch - 1];
            if (c.isDefault()) continue;
            auto* co = new DynamicObject();
            co->setProperty ("ch", ch);
            if (c.program >= 0) co->setProperty ("program", c.program);
            if (c.volume >= 0)  co->setProperty ("volume", c.volume);
            if (c.pan >= 0)     co->setProperty ("pan", c.pan);
            if (c.muted)        co->setProperty ("muted", true);
            mix.add (var (co));
        }
        if (! mix.isEmpty()) o->setProperty ("gmChannels", mix);
        if (gmSoundfont.isNotEmpty()) o->setProperty ("soundfont", gmSoundfont);
    }
    else if (isInput())
    {
        o->setProperty ("kind", "input");
        o->setProperty ("targetInput", targetInput);
        o->setProperty ("targetInputName", targetInputName);
        if (targetProgram >= 0)
        {
            o->setProperty ("targetProgram", targetProgram);
            o->setProperty ("targetProgramName", targetProgramName);
        }
    }
    else if (isShared())
    {
        o->setProperty ("kind", "shared");
        o->setProperty ("shared", sharedIndex);
        o->setProperty ("sharedName", sharedName);
    }
    else if (isExternal())
    {
        o->setProperty ("kind", "external");
        o->setProperty ("midiOut", midiOutIdentifier);
        o->setProperty ("midiOutName", midiOutName);
        if (bankMsb >= 0) o->setProperty ("bankMsb", bankMsb);
        if (bankLsb >= 0) o->setProperty ("bankLsb", bankLsb);
        if (patch >= 0)   o->setProperty ("patch", patch);
    }
    if (! isPlugin() && returnLeft >= 0)
    {
        o->setProperty ("returnLeft", returnLeft);
        o->setProperty ("returnRight", returnRight);
    }
    if (! midiEffects.empty()) o->setProperty ("midiEffects", effectsToVar (midiEffects));
    o->setProperty ("effects", effectsToVar (effects));
    return var (o);
}

SlotDef SlotDef::fromVar (const var& v)
{
    SlotDef s;
    if (auto xml = parseXML (propStr (v, "plugin")))
        s.plugin.loadFromXml (*xml);
    s.state.fromBase64Encoding (propStr (v, "state"));
    s.stateFormat = propStr (v, "stateFormat");
    s.soundName  = propStr (v, "soundName");
    s.soundFile  = propStr (v, "soundFile");
    s.enabled    = prop<bool>  (v, "enabled", true);
    s.gainDb     = prop<float> (v, "gainDb", 0.0f);
    s.matchDb    = jlimit (-30.0f, 30.0f, prop<float> (v, "matchDb", 0.0f));
    s.transpose  = prop<int>   (v, "transpose", 0);
    s.hearsPedal = prop<bool>  (v, "pedal", true);
    s.lowKey     = prop<int>   (v, "lowKey", 0);
    s.highKey    = prop<int>   (v, "highKey", 127);
    s.lowVelocity   = juce::jlimit (1, 127, prop<int> (v, "lowVelocity", 1));
    s.highVelocity  = juce::jlimit (s.lowVelocity, 127, prop<int> (v, "highVelocity", 127));
    s.velocityCurve = juce::jlimit (-1.0f, 1.0f, prop<float> (v, "velocityCurve", 0.0f));
    if (! parseVelocityPoints (propStr (v, "velocityPoints"), s.velocityPoints)) s.velocityPoints.clear();
    s.pan           = juce::jlimit (-1.0f, 1.0f, prop<float> (v, "pan", 0.0f));
    s.outChannel = prop<int>   (v, "outChannel", 0);
    s.output     = juce::jmax (-1, prop<int> (v, "output", -1));
    if (auto* ids = obj (v) != nullptr ? obj (v)->getProperty ("panel").getArray() : nullptr)
        for (const auto& id : *ids) if (s.panelParams.size() < 16) s.panelParams.push_back (id.toString());
    s.controlMap = propStr (v, "controlMap");
    if (auto* chans = obj (v) != nullptr ? obj (v)->getProperty ("listensTo").getArray() : nullptr)
    {
        s.listensTo = 0;
        for (auto& c : *chans) s.setHears ((int) c, true);
    }
    else if (const int one = juce::jlimit (0, 16, prop<int> (v, "receiveChannel", 0)); one > 0)   // older: one channel or all
    {
        s.listensTo = 0;
        s.setHears (one, true);
    }
    const auto kind = propStr (v, "kind");
    if (kind == "gm")
    {
        s.kind = Kind::gm;
        s.gmSoundfont = propStr (v, "soundfont");
        if (auto* mix = obj (v)->getProperty ("gmChannels").getArray())
            for (auto& cv : *mix)
            {
                const int ch = prop<int> (cv, "ch", 0);
                if (ch < 1 || ch > 16) continue;
                auto& c = s.gmChannels[(size_t) ch - 1];
                c.program = GmSynth::validCode (prop<int> (cv, "program", -1));   // a GS variation keeps its bank
                c.volume  = juce::jlimit (-1, 127, prop<int> (cv, "volume", -1));
                c.pan     = juce::jlimit (-1, 127, prop<int> (cv, "pan", -1));
                c.muted   = prop<bool> (cv, "muted", false);
            }
    }
    else if (kind == "input")
    {
        s.kind = Kind::input;
        s.targetInput = prop<int> (v, "targetInput", -1);
        s.targetInputName = propStr (v, "targetInputName");
        s.targetProgram = prop<int> (v, "targetProgram", -1);
        s.targetProgramName = propStr (v, "targetProgramName");
    }
    else if (kind == "shared")
    {
        s.kind = Kind::shared;
        s.sharedIndex = prop<int> (v, "shared", -1);
        s.sharedName = propStr (v, "sharedName");
        s.outChannel = juce::jlimit (1, 16, s.outChannel);
    }
    else if (kind == "external")
    {
        s.kind = Kind::external;
        s.midiOutIdentifier = propStr (v, "midiOut");
        s.midiOutName = propStr (v, "midiOutName");
        s.bankMsb = juce::jlimit (-1, 127, prop<int> (v, "bankMsb", -1));
        s.bankLsb = juce::jlimit (-1, 127, prop<int> (v, "bankLsb", -1));
        s.patch   = juce::jlimit (-1, 127, prop<int> (v, "patch", -1));
    }
    if (! s.isPlugin())
    {
        s.returnLeft  = juce::jlimit (-1, 63, prop<int> (v, "returnLeft", -1));
        s.returnRight = juce::jlimit (-1, 63, prop<int> (v, "returnRight", -1));
    }
    s.midiEffects = effectsFromVar (v, "midiEffects");
    // A send belongs to the MIDI chain only: one found among the effects is dropped.
    for (auto& e : effectsFromVar (v))
        if (! e.isSend()) s.effects.push_back (std::move (e));
    return s;
}

String SlotDef::listensToText() const
{
    if (hearsAll()) return tr ("All channels");
    StringArray parts;
    for (int ch = 1; ch <= 16; ++ch) if (hears (ch)) parts.add (String (ch));
    if (parts.isEmpty()) return tr ("No channel");
    return parts.size() == 1 ? tr ("Channel {c}", { { "c", parts[0] } }) : tr ("Channels {channels}", { { "channels", parts.joinIntoString (", ") } });
}

//==============================================================================
String MappingDef::sourceDescription() const
{
    switch (source)
    {
        case Source::CC:              return "CC " + String (number);
        case Source::PitchBend:       return "Pitch Bend";
        case Source::ChannelPressure: return "Aftertouch";
    }
    return {};
}

var MappingDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("source", (int) source);
    o->setProperty ("number", number);
    o->setProperty ("slot", slot);
    o->setProperty ("effect", effect);
    o->setProperty ("paramId", paramId);
    o->setProperty ("paramName", paramName);
    o->setProperty ("min", minValue);
    o->setProperty ("max", maxValue);
    o->setProperty ("passThrough", passThrough);
    if (toggle) o->setProperty ("toggle", true);
    return var (o);
}

MappingDef MappingDef::fromVar (const var& v)
{
    MappingDef m;
    m.source      = (Source) prop<int> (v, "source", 0);
    m.number      = prop<int>   (v, "number", 1);
    m.slot        = prop<int>   (v, "slot", 0);
    m.effect      = prop<int>   (v, "effect", -1);
    m.paramId     = propStr (v, "paramId");
    m.paramName   = propStr (v, "paramName");
    m.minValue    = prop<float> (v, "min", 0.0f);
    m.maxValue    = prop<float> (v, "max", 1.0f);
    m.passThrough = prop<bool>  (v, "passThrough", false);
    m.toggle      = prop<bool>  (v, "toggle", false);
    return m;
}

//==============================================================================
var PanelKnob::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    if (isSwitch) o->setProperty ("switch", true);
    o->setProperty ("value", value);
    o->setProperty ("slot", slot);
    if (cc > 0) o->setProperty ("cc", cc);
    if (latch) o->setProperty ("latch", true);
    Array<var> arr;
    for (const auto& t : targets)
    {
        auto* to = new DynamicObject();
        to->setProperty ("effect", t.effect);
        to->setProperty ("paramId", t.paramId);
        to->setProperty ("paramName", t.paramName);
        to->setProperty ("min", t.minValue);
        to->setProperty ("max", t.maxValue);
        arr.add (var (to));
    }
    o->setProperty ("targets", arr);
    return var (o);
}

PanelKnob PanelKnob::fromVar (const var& v)
{
    PanelKnob k;
    k.name     = propStr (v, "name");
    k.isSwitch = prop<bool>  (v, "switch", false);
    k.value    = jlimit (0.0f, 1.0f, prop<float> (v, "value", 0.5f));
    k.slot     = prop<int>   (v, "slot", -1);
    k.cc       = jlimit (0, 127, prop<int> (v, "cc", 0));
    k.latch    = prop<bool>  (v, "latch", false);
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("targets").getArray() : nullptr)
        for (auto& tv : *arr)
        {
            Target t;
            t.effect    = prop<int>   (tv, "effect", 0);
            t.paramId   = propStr (tv, "paramId");
            t.paramName = propStr (tv, "paramName");
            t.minValue  = prop<float> (tv, "min", 0.0f);
            t.maxValue  = prop<float> (tv, "max", 1.0f);
            k.targets.push_back (t);
        }
    return k;
}

//==============================================================================
var SoundMessage::toVar() const
{
    auto* o = new DynamicObject();
    if (whenLeft) o->setProperty ("whenLeft", true);
    if (slot >= 0)
    {
        o->setProperty ("slot", slot);
        if (effect >= 0) o->setProperty ("effect", effect);
    }
    else
    {
        o->setProperty ("port", portIdentifier);
        o->setProperty ("portName", portName);
        o->setProperty ("channel", channel);
    }
    o->setProperty ("type", type == Type::patch ? "patch" : type == Type::note ? "note" : "cc");
    if (type == Type::patch)
    {
        if (bankMsb >= 0) o->setProperty ("bankMsb", bankMsb);
        if (bankLsb >= 0) o->setProperty ("bankLsb", bankLsb);
    }
    o->setProperty ("data1", data1);
    if (type != Type::patch) o->setProperty ("data2", data2);
    return var (o);
}

SoundMessage SoundMessage::fromVar (const var& v)
{
    SoundMessage m;
    m.whenLeft = prop<bool> (v, "whenLeft", false);
    m.slot = jmax (-1, prop<int> (v, "slot", -1));
    m.effect = m.slot >= 0 ? jmax (-1, prop<int> (v, "effect", -1)) : -1;
    m.portIdentifier = propStr (v, "port");
    m.portName = propStr (v, "portName");
    m.channel = jlimit (1, 16, prop<int> (v, "channel", 1));
    const auto t = propStr (v, "type");
    m.type = t == "patch" ? Type::patch : t == "note" ? Type::note : Type::controller;
    m.bankMsb = jlimit (-1, 127, prop<int> (v, "bankMsb", -1));
    m.bankLsb = jlimit (-1, 127, prop<int> (v, "bankLsb", -1));
    m.data1 = jlimit (m.type == Type::patch ? -1 : 0, 127, prop<int> (v, "data1", 0));   // a patch may be banks alone
    m.data2 = jlimit (0, 127, prop<int> (v, "data2", 127));
    return m;
}

//==============================================================================
var ProgramDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    // Only written when set, so setups without groups stay byte-identical.
    if (group.isNotEmpty()) o->setProperty ("group", group);

    Array<var> slotArr;
    for (auto& s : slots) slotArr.add (s.toVar());
    o->setProperty ("slots", slotArr);
    o->setProperty ("effects", effectsToVar (effects));
    if (inputGainDb != 0.0f) o->setProperty ("inputGainDb", inputGainDb);

    Array<var> mapArr;
    for (auto& m : mappings) mapArr.add (m.toVar());
    o->setProperty ("mappings", mapArr);
    if (panelOnTablet >= 0) o->setProperty ("panelOnTablet", panelOnTablet > 0);
    if (! panel.empty())        // only written when there is one, so setups without stay as they were
    {
        Array<var> panelArr;
        for (auto& k : panel) panelArr.add (k.toVar());
        o->setProperty ("panel", panelArr);
    }
    bool anySend = false;
    for (auto& sl : sends) anySend = anySend || sl.isUsed() || ! sl.on;
    if (anySend)
    {
        Array<var> sendArr;
        for (auto& sl : sends)
        {
            DynamicObject::Ptr so (new DynamicObject());
            so->setProperty ("gainDb", sl.gainDb);
            if (! sl.on) so->setProperty ("on", false);
            sendArr.add (var (so.get()));
        }
        o->setProperty ("sends", sendArr);
    }
    if (! messages.empty())     // only written when there are some
    {
        Array<var> arr;
        for (auto& m : messages) arr.add (m.toVar());
        o->setProperty ("messages", arr);
    }
    return var (o);
}

ProgramDef ProgramDef::fromVar (const var& v)
{
    ProgramDef p;
    p.name = propStr (v, "name");
    p.group = propStr (v, "group");      // absent in setups written before groups
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("slots").getArray() : nullptr)
        for (auto& s : *arr) p.slots.push_back (SlotDef::fromVar (s));
    p.effects = effectsFromVar (v);
    p.inputGainDb = (float) prop<double> (v, "inputGainDb", 0.0);
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("mappings").getArray() : nullptr)
        for (auto& m : *arr) p.mappings.push_back (MappingDef::fromVar (m));
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("panel").getArray() : nullptr)
        for (auto& k : *arr) p.panel.push_back (PanelKnob::fromVar (k));
    p.panelOnTablet = panelOnTabletFromVar (v);
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("sends").getArray() : nullptr)
        for (auto& sv : *arr)
        {
            SendLevel sl;
            sl.gainDb = jlimit (SendLevel::offDb, 12.0f, (float) prop<double> (sv, "gainDb", SendLevel::offDb));
            sl.on = prop<bool> (sv, "on", true);
            p.sends.push_back (sl);
        }
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("messages").getArray() : nullptr)
        for (auto& mv : *arr) p.messages.push_back (SoundMessage::fromVar (mv));
    return p;
}

//==============================================================================
var OutputDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    o->setProperty ("left", left);
    o->setProperty ("right", right);
    if (gainDb != 0.0f) o->setProperty ("gainDb", gainDb);
    if (volumeCC > 0)   o->setProperty ("volumeCC", volumeCC);
    if (pedalTopDb != 0.0f) o->setProperty ("pedalTopDb", pedalTopDb);
    if (monitor)
    {
        o->setProperty ("monitor", true);
        if (monitorTrackDb != 0.0f)   o->setProperty ("monitorTrackDb", monitorTrackDb);
        if (! monitorSendsDb.empty())
        {
            Array<var> a;
            for (float d : monitorSendsDb) a.add (d);
            o->setProperty ("monitorSendsDb", a);
        }
        if (monitorClickDb > -60.0f)  o->setProperty ("monitorClickDb", monitorClickDb);
    }
    o->setProperty ("effects", effectsToVar (chain.effects));
    panelToVar (*o, chain.panel);
    return var (o);
}

OutputDef OutputDef::fromVar (const var& v)
{
    OutputDef d;
    d.name     = propStr (v, "name", "Main");
    d.left     = jlimit (0, 63, prop<int> (v, "left", 0));
    d.right    = jlimit (-1, 63, prop<int> (v, "right", 1));
    d.gainDb   = (float) prop<double> (v, "gainDb", 0.0);
    d.volumeCC = jlimit (0, 127, prop<int> (v, "volumeCC", 0));
    d.pedalTopDb = jlimit (0.0f, 12.0f, (float) prop<double> (v, "pedalTopDb", 0.0));
    d.monitor = prop<bool> (v, "monitor", false);
    d.monitorTrackDb   = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "monitorTrackDb", 0.0));
    if (auto* a = v["monitorSendsDb"].getArray())
        for (auto& e : *a)
        {
            if ((int) d.monitorSendsDb.size() >= Setup::maxSends) break;
            d.monitorSendsDb.push_back (jlimit (-60.0f, 12.0f, (float) (double) e));
        }
    d.monitorClickDb = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "monitorClickDb", -60.0));
    d.chain.effects = effectsFromVar (v);
    d.chain.panel = panelFromVar (v);
    return d;
}

//==============================================================================
var SendDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    if (output != 0) o->setProperty ("output", output);
    if (returnDb != 0.0f) o->setProperty ("returnDb", returnDb);
    o->setProperty ("effects", effectsToVar (chain.effects));
    panelToVar (*o, chain.panel, chain.panelOnTablet);
    return var (o);
}

SendDef SendDef::fromVar (const var& v)
{
    SendDef d;
    d.name     = propStr (v, "name", "Reverb");
    d.output   = jmax (0, prop<int> (v, "output", 0));
    d.returnDb = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "returnDb", 0.0));
    d.chain.effects = effectsFromVar (v);
    d.chain.panel = panelFromVar (v);
    d.chain.panelOnTablet = panelOnTabletFromVar (v);
    return d;
}

void SendDef::dropEffectName (int place, const String& takenOff)
{
    const bool plain = name == "Reverb" || name == "Delay" || name == "Chorus";     // what older versions called them
    if (! chain.effects.empty())
    {
        // The effect's full name says which reverb it is
        const auto& full = chain.effects.front().plugin.name;
        if (plain && full.containsWholeWord (name)) name = full;
        return;
    }
    const bool numbered = name.startsWith ("Send ") && name.length() > 5 && name.substring (5).containsOnly ("0123456789");     // ...and what they called an empty one
    if (plain || numbered || isNamedAfter (name, takenOff)) name = "Shared effect " + String (place + 1);
}

bool SendDef::isNamedAfter (const String& name, const String& effect)
{
    if (effect.isEmpty() || ! name.startsWith (effect)) return false;
    const auto rest = name.substring (effect.length());
    return rest.isEmpty() || (rest.startsWithChar (' ') && rest.length() > 1 && rest.substring (1).containsOnly ("0123456789"));
}

//==============================================================================
var InputDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    // Only written for an audio input, so keyboard setups stay byte-identical.
    if (kind == Kind::track)
        o->setProperty ("kind", "track");
    else if (kind == Kind::audio)
    {
        o->setProperty ("kind", "audio");
        o->setProperty ("audioLeft", audioLeft);
        o->setProperty ("audioRight", audioRight);
        if (notesFromName.isNotEmpty()) o->setProperty ("notesFrom", notesFromName);
    }
    if (output != 0) o->setProperty ("output", output);
    o->setProperty ("midiDeviceIdentifier", midiDeviceIdentifier);
    o->setProperty ("midiDeviceName", midiDeviceName);
    if (! extraDeviceNames.isEmpty())
    {
        Array<var> extras;
        for (const auto& n : extraDeviceNames) extras.add (n);
        o->setProperty ("alsoListensTo", extras);
    }
    o->setProperty ("channel", channel);
    if (! controlSwaps.empty())
    {
        Array<var> a;
        for (const auto& [from, to] : controlSwaps)
        {
            auto* e = new DynamicObject();
            e->setProperty ("from", from);
            e->setProperty ("to", to);
            a.add (var (e));
        }
        o->setProperty ("controlSwaps", a);
    }
    if (! controlNames.empty())
    {
        Array<var> a;
        for (const auto& [cc, name] : controlNames)
            if (name.isNotEmpty())
            {
                auto* e = new DynamicObject();
                e->setProperty ("cc", cc);
                e->setProperty ("name", name);
                a.add (var (e));
            }
        if (! a.isEmpty()) o->setProperty ("controlNames", a);
    }
    o->setProperty ("respondToProgramChange", respondToProgramChange);
    if (hiddenOnStage) o->setProperty ("hiddenOnStage", true);
    if (notesMuted) o->setProperty ("notesMuted", true);
    if (std::any_of (monitorDb.begin(), monitorDb.end(), [] (float d) { return d != 0.0f; }))
    {
        Array<var> a;
        for (float d : monitorDb) a.add (d);
        o->setProperty ("monitorDb", a);
    }
    if (levelDb != 0.0f) o->setProperty ("levelDb", levelDb);
    if (muted)           o->setProperty ("muted", true);
    if (pan != 0.0f)     o->setProperty ("pan", pan);
    if (groups != 0)     o->setProperty ("groups", groups);
    if (! notches.empty())
    {
        Array<var> a;
        for (const auto& n : notches)
        {
            auto* e = new DynamicObject();
            e->setProperty ("hz", n.hz);
            e->setProperty ("db", n.db);
            a.add (var (e));
        }
        o->setProperty ("notches", a);
    }
    if (! sendsArePlain())
    {
        Array<var> a;
        for (const auto& s : channelSends)
        {
            auto* e = new DynamicObject();
            e->setProperty ("db", s.db);
            if (s.pre) e->setProperty ("pre", true);
            a.add (var (e));
        }
        o->setProperty ("channelSends", a);
    }
    if (midi1Only) o->setProperty ("midi1Only", true);
    o->setProperty ("programChangeChannel", programChangeChannel);
    o->setProperty ("currentProgram", currentProgram);
    if (! controls.isEmpty()) o->setProperty ("controls", controls.toVar());
    if (! rack.effects.empty()) o->setProperty ("effects", effectsToVar (rack.effects));
    if (! rack.mappings.empty())
    {
        Array<var> maps;
        for (auto& m : rack.mappings) maps.add (m.toVar());
        o->setProperty ("effectMappings", maps);
    }
    panelToVar (*o, rack.panel, rack.panelOnTablet);

    // Only store non-empty programs to keep files small.
    Array<var> progs;
    for (int i = 0; i < (int) programs.size(); ++i)
    {
        // Empty of everything that is saved -- an audio input's sound may be only its sends, or a pedal's mapping.
        const auto& pd = programs[(size_t) i];
        bool anySend = false;
        for (auto& sl : pd.sends) anySend = anySend || sl.isUsed() || ! sl.on;
        if (pd.isEmpty() && pd.name.isEmpty() && pd.inputGainDb == 0.0f && ! anySend && pd.mappings.empty() && pd.group.isEmpty() && pd.panel.empty())
            continue;
        auto pv = programs[(size_t) i].toVar();
        pv.getDynamicObject()->setProperty ("index", i);
        progs.add (pv);
    }
    o->setProperty ("programs", progs);
    return var (o);
}

var SurfaceControls::toVar() const
{
    DynamicObject::Ptr o (new DynamicObject());
    Array<var> knobs;
    for (int cc : knobCC) knobs.add (cc);
    o->setProperty ("knobs", var (knobs));
    if (knobsRelative) o->setProperty ("relative", true);
    if (takeover >= 0) o->setProperty ("takeover", takeover);
    static const char* const keys[] = { "programUp", "programDown", "pageUp", "pageDown", "instrumentNext", "programBankUp", "programBankDown" };
    for (int a = 0; a < numActions; ++a)
        if (buttons[(size_t) a].isNotEmpty()) o->setProperty (keys[a], buttons[(size_t) a]);
    return var (o.get());
}

SurfaceControls SurfaceControls::fromVar (const var& v)
{
    SurfaceControls c;
    if (obj (v) == nullptr) return c;
    if (auto* knobs = obj (v)->getProperty ("knobs").getArray())
        for (int k = 0; k < numKnobs && k < knobs->size(); ++k)
            c.knobCC[(size_t) k] = jlimit (0, 127, (int) knobs->getReference (k));
    c.knobsRelative = prop<bool> (v, "relative", false);
    c.takeover = jlimit (-1, 2, prop<int> (v, "takeover", -1));
    static const char* const keys[] = { "programUp", "programDown", "pageUp", "pageDown", "instrumentNext", "programBankUp", "programBankDown" };
    for (int a = 0; a < numActions; ++a)
        c.buttons[(size_t) a] = propStr (v, keys[a]);
    return c;
}

InputDef InputDef::fromVar (const var& v)
{
    InputDef in;
    in.name                   = propStr (v, "name", "Input");
    in.kind                   = propStr (v, "kind", "midi") == "audio" ? Kind::audio
                              : propStr (v, "kind", "midi") == "track" ? Kind::track : Kind::midi;
    in.audioLeft              = jlimit (0, 63, prop<int> (v, "audioLeft", 0));
    in.audioRight             = jlimit (-1, 63, prop<int> (v, "audioRight", 1));
    if (in.kind == Kind::audio) in.notesFromName = propStr (v, "notesFrom");
    in.output                 = jmax (0, prop<int> (v, "output", 0));
    in.midiDeviceIdentifier   = propStr (v, "midiDeviceIdentifier");
    in.midiDeviceName         = propStr (v, "midiDeviceName");
    if (auto* extras = obj (v) != nullptr ? obj (v)->getProperty ("alsoListensTo").getArray() : nullptr)
        for (const auto& e : *extras)
            if (e.toString().isNotEmpty()) in.extraDeviceNames.addIfNotAlreadyThere (e.toString());
    in.channel                = prop<int>  (v, "channel", 0);
    if (auto* swaps = obj (v) != nullptr ? obj (v)->getProperty ("controlSwaps").getArray() : nullptr)
        for (const auto& e : *swaps)
        {
            const int from = (int) e.getProperty ("from", -1), to = (int) e.getProperty ("to", -1);
            if (from >= 0 && from < 128 && to >= 0 && to < 128 && from != to) in.controlSwaps[from] = to;
        }
    if (auto* names = obj (v) != nullptr ? obj (v)->getProperty ("controlNames").getArray() : nullptr)
        for (const auto& e : *names)
        {
            const int cc = (int) e.getProperty ("cc", -1);
            const auto name = e.getProperty ("name", var()).toString().trim();
            if (cc >= 0 && cc < 128 && name.isNotEmpty()) in.controlNames[cc] = name;
        }
    in.respondToProgramChange = prop<bool> (v, "respondToProgramChange", true);
    in.hiddenOnStage = prop<bool> (v, "hiddenOnStage", false);
    in.notesMuted = prop<bool> (v, "notesMuted", false);
    if (auto* a = v["monitorDb"].getArray())
        for (auto& d : *a) in.monitorDb.push_back (jlimit (-60.0f, 12.0f, (float) (double) d));
    in.levelDb = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "levelDb", 0.0));
    in.muted   = prop<bool> (v, "muted", false);
    in.pan     = jlimit (-1.0f, 1.0f, (float) prop<double> (v, "pan", 0.0));
    in.groups  = prop<int> (v, "groups", 0) & ((1 << Setup::maxMixGroups) - 1);
    if (auto* a = v["notches"].getArray())
        for (auto& e : *a)
            if ((int) in.notches.size() < maxNotches)
                in.notches.push_back ({ jlimit (40.0f, 16000.0f, (float) (double) e.getProperty ("hz", 1000.0)),
                                        jlimit (-36.0f, -3.0f, (float) (double) e.getProperty ("db", -12.0)) });
    if (auto* a = v["channelSends"].getArray())
        for (auto& e : *a)
            if ((int) in.channelSends.size() < Setup::maxSends)
                in.channelSends.push_back ({ jlimit (-60.0f, 12.0f, (float) prop<double> (e, "db", -60.0)), prop<bool> (e, "pre", false) });
    in.midi1Only              = prop<bool> (v, "midi1Only", false);
    in.programChangeChannel   = juce::jlimit (-1, 16, prop<int> (v, "programChangeChannel", InputDef::pcChannelSameAsNotes));
    in.currentProgram         = jlimit (0, numPrograms - 1, prop<int> (v, "currentProgram", 0));
    in.controls               = SurfaceControls::fromVar (obj (v) != nullptr ? obj (v)->getProperty ("controls") : var());
    in.rack.effects           = effectsFromVar (v);
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("effectMappings").getArray() : nullptr)
        for (auto& m : *arr) in.rack.mappings.push_back (MappingDef::fromVar (m));
    in.rack.panel = panelFromVar (v);
    in.rack.panelOnTablet = panelOnTabletFromVar (v);

    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("programs").getArray() : nullptr)
        for (auto& pv : *arr)
        {
            int idx = prop<int> (pv, "index", -1);
            if (idx >= 0 && idx < numPrograms)
                in.programs[(size_t) idx] = ProgramDef::fromVar (pv);
        }
    return in;
}

//==============================================================================
//==============================================================================
var ChartRef::toVar() const
{
    DynamicObject::Ptr o (new DynamicObject());
    o->setProperty ("file", file);
    if (title.isNotEmpty()) o->setProperty ("title", title);
    if (writtenIn >= 0) o->setProperty ("writtenIn", writtenIn);
    if (moveFrets) o->setProperty ("moveFrets", true);
    if (stand.isNotEmpty()) o->setProperty ("stand", stand);
    {
        int last = partStands.size();
        while (last > 0 && partStands[last - 1].isEmpty()) --last;
        if (last > 0)
        {
            Array<var> a;
            for (int i = 0; i < last; ++i) a.add (partStands[i]);
            o->setProperty ("partStands", a);
        }
    }
    return var (o.get());
}

ChartRef ChartRef::fromVar (const var& v)
{
    ChartRef c;
    if (auto* o = v.getDynamicObject())
    {
        c.file  = o->getProperty ("file").toString();
        c.title = o->getProperty ("title").toString();
        c.writtenIn = o->hasProperty ("writtenIn") ? jlimit (-1, 11, (int) o->getProperty ("writtenIn")) : -1;
        c.moveFrets = (bool) o->getProperty ("moveFrets");
        c.stand = o->getProperty ("stand").toString().trim();
        if (auto* a = o->getProperty ("partStands").getArray())
            for (const auto& s : *a) { if (c.partStands.size() < 64) c.partStands.add (s.toString().trim()); }
    }
    return c;
}

StringArray chartStands (const std::vector<SongDef>& songs)
{
    StringArray all;
    for (const auto& sg : songs)
        for (const auto& c : sg.charts)
        {
            if (c.stand.isNotEmpty()) all.addIfNotAlreadyThere (c.stand, true);
            for (const auto& s : c.partStands) if (s.isNotEmpty()) all.addIfNotAlreadyThere (s, true);
        }
    return all;
}

File chartsFolderFor (const File& setupFile)
{
    if (setupFile == File()) return {};
    // "MySetup.stagerig.json" -> "MySetup.stagerig.charts"
    return setupFile.getSiblingFile (setupFile.getFileNameWithoutExtension() + ".charts");
}

var ActionDef::toVar() const
{
    auto* o = new DynamicObject();
    static const char* kinds[] = { "program", "part", "effect", "midi", "instrument", "tempo", "preset" };
    o->setProperty ("kind", kinds[(int) kind]);
    switch (kind)
    {
        case Kind::program:
            o->setProperty ("input", input);
            o->setProperty ("program", program);
            break;
        case Kind::part:
            o->setProperty ("channel", channel);
            o->setProperty ("on", on);
            break;
        case Kind::effect:
            o->setProperty ("input", input);
            if (program >= 0) o->setProperty ("program", program);
            o->setProperty ("chain", chain);
            o->setProperty ("effect", effect);
            o->setProperty ("on", on);
            break;
        case Kind::instrument:
            o->setProperty ("input", input);
            if (program >= 0) o->setProperty ("program", program);
            o->setProperty ("slot", slot);
            o->setProperty ("on", on);
            o->setProperty ("gainDb", gainDb);
            break;
        case Kind::tempo:
            o->setProperty ("bpm", bpm);
            break;
        case Kind::preset:
            o->setProperty ("input", input);
            if (program >= 0) o->setProperty ("program", program);
            o->setProperty ("slot", slot);
            o->setProperty ("preset", data1);
            o->setProperty ("presetName", presetName);
            break;
        case Kind::midi:
            o->setProperty ("portIdentifier", portIdentifier);
            o->setProperty ("portName", portName);
            o->setProperty ("type", midiType == MidiType::programChange ? "pc" : midiType == MidiType::controller ? "cc" : "note");
            o->setProperty ("channel", channel);
            o->setProperty ("data1", data1);
            o->setProperty ("data2", data2);
            break;
    }
    return var (o);
}

ActionDef ActionDef::fromVar (const var& v)
{
    ActionDef a;
    const auto kind = propStr (v, "kind");
    a.kind = kind == "part" ? Kind::part : kind == "effect" ? Kind::effect : kind == "midi" ? Kind::midi
           : kind == "instrument" ? Kind::instrument : kind == "tempo" ? Kind::tempo : kind == "preset" ? Kind::preset : Kind::program;
    a.input   = jmax (0, prop<int> (v, "input", 0));
    a.program = jlimit (-1, InputDef::numPrograms - 1, prop<int> (v, "program", a.kind == Kind::effect || a.kind == Kind::instrument || a.kind == Kind::preset ? -1 : 0));
    a.slot    = jmax (0, prop<int> (v, "slot", 0));
    a.gainDb  = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "gainDb", 0.0));
    a.channel = jlimit (1, 16, prop<int> (v, "channel", 1));
    a.on      = prop<bool> (v, "on", true);
    a.chain   = prop<int> (v, "chain", -1);
    a.effect  = jmax (0, prop<int> (v, "effect", 0));
    a.portIdentifier = propStr (v, "portIdentifier");
    a.portName = propStr (v, "portName");
    const auto t = propStr (v, "type");
    a.midiType = t == "cc" ? MidiType::controller : t == "note" ? MidiType::noteOn : MidiType::programChange;
    a.data1 = jlimit (0, 127, prop<int> (v, "data1", 0));
    a.data2 = jlimit (0, 127, prop<int> (v, "data2", 127));
    a.bpm = jlimit (20.0, 300.0, prop<double> (v, "bpm", 120.0));
    if (a.kind == Kind::preset) a.data1 = jmax (0, prop<int> (v, "preset", 0));
    a.presetName = propStr (v, "presetName");
    return a;
}

var MarkerDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    o->setProperty ("seconds", seconds);
    if (vamp) o->setProperty ("vamp", true);
    if (fadeSeconds > 0.0) o->setProperty ("fade", fadeSeconds);
    if (trigger.kind != Trigger::Kind::none)
    {
        auto* t = new DynamicObject();
        t->setProperty ("kind", trigger.kind == Trigger::Kind::key ? "key" : trigger.kind == Trigger::Kind::controller ? "cc" : "pc");
        t->setProperty ("input", trigger.input);
        t->setProperty ("number", trigger.number);
        o->setProperty ("trigger", var (t));
    }
    if (! actions.empty())
    {
        Array<var> arr;
        for (const auto& a : actions) arr.add (a.toVar());
        o->setProperty ("actions", arr);
    }
    return var (o);
}

MarkerDef MarkerDef::fromVar (const var& v)
{
    MarkerDef m;
    m.name    = propStr (v, "name");
    m.seconds = jmax (0.0, prop<double> (v, "seconds", 0.0));
    m.vamp    = prop<bool> (v, "vamp", false);
    m.fadeSeconds = jlimit (0.0, 60.0, prop<double> (v, "fade", 0.0));
    if (auto* arr = v.getProperty ("actions", var()).getArray())
        for (const auto& a : *arr) m.actions.push_back (ActionDef::fromVar (a));
    if (const auto t = v.getProperty ("trigger", var()); t.isObject())
    {
        const auto kind = propStr (t, "kind");
        m.trigger.kind = kind == "key" ? Trigger::Kind::key : kind == "cc" ? Trigger::Kind::controller : kind == "pc" ? Trigger::Kind::program : Trigger::Kind::none;
        m.trigger.input = jmax (0, prop<int> (t, "input", 0));
        m.trigger.number = jlimit (0, 127, prop<int> (t, "number", 0));
    }
    return m;
}

String MarkerDef::Trigger::text() const
{
    switch (kind)
    {
        case Kind::none:       return {};
        case Kind::key:        return MidiMessage::getMidiNoteName (number, true, true, 4);
        case Kind::controller: return "CC " + String (number);
        case Kind::program:    return "PC " + String (number + 1);
    }
    return {};
}

var StemDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("file", file);
    if (name.isNotEmpty()) o->setProperty ("name", name);
    if (! followsKey) o->setProperty ("staysInKey", true);
    if (! isMidi())
    {
        o->setProperty ("output", output);
        if (gainDb != 0.0f) o->setProperty ("gainDb", gainDb);
    }
    return var (o);
}

StemDef StemDef::fromVar (const var& v)
{
    StemDef d;
    d.file   = propStr (v, "file");
    d.name   = propStr (v, "name");
    d.output = jmax (0, prop<int> (v, "output", 0));
    d.gainDb = (float) prop<double> (v, "gainDb", 0.0);
    d.followsKey = ! (bool) prop<bool> (v, "staysInKey", false);
    if (! d.isMidi()) return d;

    /* Older setups: either a per-channel table, or before that one input
       (and perhaps one channel) for the whole file. Kept for the migration. */
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("channels").getArray() : nullptr)
    {
        d.hasLegacyRoutes = true;
        for (auto& rv : *arr)
        {
            const int ch = prop<int> (rv, "ch", 0);
            if (ch < 1 || ch > 16) continue;
            auto& r = d.legacyRoutes[(size_t) ch - 1];
            const auto kind = propStr (rv, "kind");
            r.kind = kind == "keys" ? LegacyMidiRoute::Kind::keys : kind == "slot" ? LegacyMidiRoute::Kind::slot
                   : kind == "mute" ? LegacyMidiRoute::Kind::mute : LegacyMidiRoute::Kind::gm;
            r.input   = jmax (0, prop<int> (rv, "input", 0));
            r.slot    = jlimit (-1, 255, prop<int> (rv, "slot", -1));
            r.program = jlimit (-1, InputDef::numPrograms - 1, prop<int> (rv, "program", -1));
        }
    }
    else if (obj (v) != nullptr && obj (v)->hasProperty ("input"))
    {
        d.hasLegacyRoutes = true;
        const int input = jmax (0, prop<int> (v, "input", 0));
        const int only = jlimit (0, 16, prop<int> (v, "midiChannel", 0));
        const int slot = jlimit (-1, 255, prop<int> (v, "slot", -1));
        const int program = jlimit (-1, InputDef::numPrograms - 1, prop<int> (v, "program", -1));
        for (int ch = 1; ch <= 16; ++ch)
        {
            auto& r = d.legacyRoutes[(size_t) ch - 1];
            r.input = input;
            if (only > 0 && ch != only)   r.kind = LegacyMidiRoute::Kind::mute;
            else if (slot >= 0)           { r.kind = LegacyMidiRoute::Kind::slot; r.slot = slot; r.program = program; }
            else                          r.kind = LegacyMidiRoute::Kind::keys;
        }
    }
    return d;
}

var DeskMix::toVar() const
{
    auto list = [] (const std::vector<Chan>& v)
    {
        Array<var> a;
        for (const auto& c : v)
        {
            auto* e = new DynamicObject();
            e->setProperty ("db", c.levelDb);
            if (c.muted) e->setProperty ("mute", true);
            a.add (var (e));
        }
        return a;
    };
    auto* o = new DynamicObject();
    o->setProperty ("inputs", list (inputs));
    if (! groups.empty()) o->setProperty ("groups", list (groups));
    return var (o);
}

DeskMix DeskMix::fromVar (const var& v)
{
    DeskMix m;
    auto read = [&v] (const char* key, std::vector<Chan>& into)
    {
        if (auto* a = v[key].getArray())
            for (const auto& e : *a)
            {
                Chan c;
                c.levelDb = jlimit (-60.0f, 12.0f, (float) (double) e["db"]);
                c.muted = (bool) e["mute"];
                into.push_back (c);
                if (into.size() >= 64) break;
            }
    };
    read ("inputs", m.inputs);
    read ("groups", m.groups);
    return m;
}

var SongDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    if (ownMix) o->setProperty ("mix", mix.toVar());
    Array<var> progArr;
    for (int p : programs) progArr.add (p);
    o->setProperty ("programs", progArr);
    // Only written when set, so a setup without songs stays byte-identical.
    if (tempoBpm > 0.0)    o->setProperty ("tempoBpm", tempoBpm);
    if (transpose != 0)    o->setProperty ("transpose", transpose);
    if (notes.isNotEmpty()) o->setProperty ("notes", notes);
    if (! charts.empty())
    {
        juce::Array<juce::var> arr;
        for (const auto& c : charts) arr.add (c.toVar());
        o->setProperty ("charts", arr);
    }
    if (! stems.empty())
    {
        juce::Array<juce::var> arr;
        for (const auto& st : stems) arr.add (st.toVar());
        o->setProperty ("stems", arr);
    }
    if (countInBeats > 0 || click)
    {
        o->setProperty ("countInBeats", countInBeats);
        o->setProperty ("countInOutput", countInOutput);
    }
    if (click)              o->setProperty ("click", true);
    if (beatsPerBar != 4)   o->setProperty ("beatsPerBar", beatsPerBar);
    if (firstBeat != 0.0)   o->setProperty ("firstBeat", firstBeat);
    if (startSeconds > 0.0) o->setProperty ("start", startSeconds);
    if (trackBpm > 0.0)     o->setProperty ("trackBpm", trackBpm);
    if (transposeTrack)     o->setProperty ("transposeTrack", true);
    if (jumpAt != JumpAt::endOfPart) o->setProperty ("jumpAt", jumpAt == JumpAt::nextBar ? "bar" : "beat");
    if (keyRoot >= 0)       { o->setProperty ("key", keyRoot); o->setProperty ("keyMode", keyMode); }
    if (transposeMovesChart) o->setProperty ("transposeMoves", "chart");
    if (! markers.empty())
    {
        juce::Array<juce::var> arr;
        for (const auto& m : markers) arr.add (m.toVar());
        o->setProperty ("markers", arr);
    }
    return var (o);
}

SongDef SongDef::fromVar (const var& v)
{
    SongDef s;
    if (auto* o = v.getDynamicObject())
    {
        s.name     = o->getProperty ("name").toString();
        if (o->hasProperty ("mix")) { s.ownMix = true; s.mix = DeskMix::fromVar (o->getProperty ("mix")); }
        s.tempoBpm = (double) o->getProperty ("tempoBpm");
        s.transpose = (int) o->getProperty ("transpose");
        s.notes    = o->getProperty ("notes").toString();
        if (auto* arr = o->getProperty ("charts").getArray())
            for (const auto& c : *arr)
                if (auto ref = ChartRef::fromVar (c); ref.file.isNotEmpty())
                    s.charts.push_back (ref);
        if (auto* arr = o->getProperty ("programs").getArray())
            for (auto& p : *arr)
                s.programs.push_back ((int) p);
        if (auto* arr = o->getProperty ("stems").getArray())
            for (const auto& st : *arr)
                if (auto stem = StemDef::fromVar (st); stem.file.isNotEmpty())
                    s.stems.push_back (stem);
        if (auto* arr = o->getProperty ("markers").getArray())
            for (const auto& m : *arr)
                s.markers.push_back (MarkerDef::fromVar (m));
        s.countInBeats  = jlimit (0, 16, (int) o->getProperty ("countInBeats"));
        s.countInOutput = jmax (0, (int) o->getProperty ("countInOutput"));
        s.click         = (bool) o->getProperty ("click");
        s.beatsPerBar   = o->hasProperty ("beatsPerBar") ? jlimit (1, 16, (int) o->getProperty ("beatsPerBar")) : 4;
        s.firstBeat     = jmax (0.0, (double) o->getProperty ("firstBeat"));
        s.startSeconds  = jmax (0.0, (double) o->getProperty ("start"));
        s.trackBpm      = jmax (0.0, (double) o->getProperty ("trackBpm"));
        s.transposeTrack = (bool) o->getProperty ("transposeTrack");
        {
            const auto j = o->getProperty ("jumpAt").toString();
            s.jumpAt = j == "bar" ? SongDef::JumpAt::nextBar : j == "beat" ? SongDef::JumpAt::nextBeat : SongDef::JumpAt::endOfPart;
        }
        s.keyRoot       = o->hasProperty ("key") ? jlimit (-1, 11, (int) o->getProperty ("key")) : -1;
        s.keyMode       = jmax (0, (int) o->getProperty ("keyMode"));
        s.transposeMovesChart = o->getProperty ("transposeMoves").toString() == "chart";
    }
    return s;
}

//==============================================================================
var SetDef::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("name", name);
    Array<var> songArr;
    for (int i : songs) songArr.add (i);
    o->setProperty ("songs", songArr);
    return var (o);
}

SetDef SetDef::fromVar (const var& v)
{
    SetDef s;
    if (auto* o = v.getDynamicObject())
    {
        s.name = o->getProperty ("name").toString();
        if (auto* arr = o->getProperty ("songs").getArray())
            for (auto& i : *arr)
                s.songs.push_back ((int) i);
    }
    return s;
}

//==============================================================================
int Setup::neededFormatVersion() const
{
    auto has = [] (const std::vector<ProgramDef>& programs, EffectDef::Kind kind)
    {
        for (auto& pd : programs) for (auto& sl : pd.slots) for (auto& e : sl.midiEffects) if (e.kind == kind) return true;
        return false;
    };
    auto hasVoice = [&has] (const std::vector<ProgramDef>& programs) { return has (programs, EffectDef::Kind::voice); };
    for (auto& in : inputs) if (! in.sendsArePlain()) return 9;                    // the channels' own sends
    if (! mixGroups.empty() || clickDb != 0.0f) return 8;                          // the mixing desk
    for (auto& in : inputs) if (! in.channelIsPlain()) return 8;
    for (auto& sg : songs) if (sg.ownMix) return 8;                                // a song's own mix
    for (auto& in : inputs) if (has (in.programs, EffectDef::Kind::falls)) return 7;         // Falls and shakes
    if (has (shared, EffectDef::Kind::falls)) return 7;
    for (auto& in : inputs) if (has (in.programs, EffectDef::Kind::controller)) return 6;    // the Controller effect
    if (has (shared, EffectDef::Kind::controller)) return 6;
    for (auto& in : inputs) if (hasVoice (in.programs)) return 5;                  // the Voice effect
    if (hasVoice (shared)) return 5;
    for (auto& in : inputs)
        if (! in.rack.effects.empty() || ! in.rack.mappings.empty()) return 4;     // input effects
    if (! sends.empty()) return 4;                                                 // send effects
    return shared.empty() ? 2 : 3;                                                 // shared instruments
}

var Setup::toVar() const
{
    auto* o = new DynamicObject();
    o->setProperty ("format", "stagerig-setup");
    o->setProperty ("version", neededFormatVersion());     // a setup that uses nothing newer still opens in an older StageRig without a warning
    o->setProperty ("clickApart", true);        // the monitor mixes' click levels are all the click they hear (see fromVar)
    o->setProperty ("unloadAfterChange", ! preloadAllPrograms);
    o->setProperty ("preloadAllPrograms", preloadAllPrograms);     // for StageRig 0.1.106 and older
    o->setProperty ("releaseTailSeconds", releaseTailSeconds);
    o->setProperty ("holdAcrossChange", holdAcrossChange);
    o->setProperty ("programChangesPick", programChangesPick == PcPicks::part ? "part" : programChangesPick == PcPicks::song ? "song" : "sound");
    o->setProperty ("programChangesPickScenes", programChangesPick == PcPicks::part);     // for StageRig 0.1.126 and older
    o->setProperty ("tempoBpm", tempoBpm);
    o->setProperty ("tapTempoCC", tapTempoCC);
    if (! clockOut.empty())
    {
        Array<var> ports;
        for (const auto& c : clockOut)
        {
            auto* po = new DynamicObject();
            po->setProperty ("identifier", c.identifier);
            po->setProperty ("name", c.name);
            ports.add (var (po));
        }
        o->setProperty ("clockOut", ports);
    }
    if (clockIn.name.isNotEmpty() || clockIn.identifier.isNotEmpty())
    {
        auto* ci = new DynamicObject();
        ci->setProperty ("identifier", clockIn.identifier);
        ci->setProperty ("name", clockIn.name);
        ci->setProperty ("startStop", clockInStartStop);
        o->setProperty ("clockIn", var (ci));
    }
    Array<var> arr;
    for (auto& i : inputs) arr.add (i.toVar());
    o->setProperty ("inputs", arr);
    if (! shared.empty())
    {
        Array<var> sharedArr;
        for (auto& sh : shared) sharedArr.add (sh.toVar());
        o->setProperty ("shared", sharedArr);
    }

    // Only when there is more to say than "Main on 1-2": older setups stay byte-identical.
    if (! sends.empty())
    {
        Array<var> sendArr;
        for (auto& sd : sends) sendArr.add (sd.toVar());
        o->setProperty ("sends", sendArr);
    }

    if (! (outputs.size() == 1 && outputs[0].isDefault()))
    {
        Array<var> outArr;
        for (auto& out : outputs) outArr.add (out.toVar());
        o->setProperty ("outputs", outArr);
    }

    /* Songs and sets are only written when there are any, so every setup made
       before this existed still saves and loads byte-identically. */
    if (! songs.empty())
    {
        Array<var> songArr;
        for (auto& sg : songs) songArr.add (sg.toVar());
        o->setProperty ("songs", songArr);
    }
    if (! sets.empty())
    {
        Array<var> setArr;
        for (auto& st : sets) setArr.add (st.toVar());
        o->setProperty ("sets", setArr);
        o->setProperty ("currentSet", currentSet);
        o->setProperty ("currentSongInSet", currentSongInSet);
    }
    if (nextSongCC > 0) o->setProperty ("nextSongCC", nextSongCC);
    if (prevSongCC > 0) o->setProperty ("prevSongCC", prevSongCC);
    if (transportCC > 0) o->setProperty ("transportCC", transportCC);
    if (sectionCC > 0)   o->setProperty ("sectionCC", sectionCC);
    if (knobTakeover != 0) o->setProperty ("knobTakeover", knobTakeover);
    if (looperCC > 0)    o->setProperty ("looperCC", looperCC);
    if (looperClearCC > 0) o->setProperty ("looperClearCC", looperClearCC);
    if (tunerCC > 0)     o->setProperty ("tunerCC", tunerCC);
    if (! mixGroups.empty())
    {
        Array<var> a;
        for (const auto& g : mixGroups)
        {
            auto* e = new DynamicObject();
            e->setProperty ("name", g.name);
            if (g.levelDb != 0.0f) e->setProperty ("levelDb", g.levelDb);
            if (g.muted) e->setProperty ("muted", true);
            a.add (var (e));
        }
        o->setProperty ("mixGroups", a);
    }
    if (clickDb != 0.0f) o->setProperty ("clickDb", clickDb);
    if (mixSong >= 0 && mixSong < (int) songs.size() && songs[(size_t) mixSong].ownMix)
    {
        o->setProperty ("mixSong", mixSong);
        o->setProperty ("baseMix", baseMix.toVar());
    }
    if (soloOutput >= 0) o->setProperty ("soloOutput", soloOutput);
    if (recordInputs)    o->setProperty ("recordInputs", true);
    if (! bookmarks.empty())
    {
        Array<var> arr;
        for (const auto& b : bookmarks)
        {
            DynamicObject::Ptr bo (new DynamicObject());
            bo->setProperty ("name", b.name);
            bo->setProperty ("url", b.url);
            if (b.ownTab) bo->setProperty ("ownTab", true);
            arr.add (var (bo.get()));
        }
        o->setProperty ("bookmarks", arr);
    }
    return var (o);
}

float Setup::monitorSendDb (int output, int send) const
{
    if (output < 0 || output >= (int) outputs.size() || send < 0 || send >= (int) sends.size()) return 0.0f;
    const auto& levels = outputs[(size_t) output].monitorSendsDb;
    const auto& sd = sends[(size_t) send];
    return sd.output == output || send >= (int) levels.size() ? sd.returnDb : levels[(size_t) send];
}

StringArray Setup::feeding (int send) const
{
    StringArray names;
    auto sends = [send] (const ProgramDef& p) { const auto s = p.sendLevel (send); return s.isUsed() && s.on; };
    for (const auto& in : inputs)
    {
        bool there = in.channelSend (send).isUsed();
        if (! there && in.currentProgram >= 0 && in.currentProgram < (int) in.programs.size())
        {
            const auto& now = in.programs[(size_t) in.currentProgram];
            there = sends (now);
            for (const auto& sl : now.slots)            // a shared instrument it plays sends for itself
                there = there || (sl.isShared() && sl.enabled && sl.sharedIndex >= 0 && sl.sharedIndex < (int) shared.size() && sends (shared[(size_t) sl.sharedIndex]));
        }
        if (there) names.add (in.name);
    }
    return names;
}

std::vector<int> Setup::outputsSharing (int output) const
{
    std::vector<int> same;
    if (output < 0 || output >= (int) outputs.size()) return same;
    const auto& mine = outputs[(size_t) output];
    const auto plays = [] (const OutputDef& o, int channel) { return channel >= 0 && (o.left == channel || o.right == channel); };
    for (int k = 0; k < (int) outputs.size(); ++k)
        if (k != output && (plays (outputs[(size_t) k], mine.left) || plays (outputs[(size_t) k], mine.right))) same.push_back (k);
    return same;
}

Setup Setup::fromVar (const var& v)
{
    Setup s;
    s.loadedFormatVersion = prop<int> (v, "version", 1);
    s.preloadAllPrograms = ! prop<bool> (v, "unloadAfterChange", false);
    s.releaseTailSeconds = prop<double> (v, "releaseTailSeconds", 4.0);
    s.holdAcrossChange = prop<bool> (v, "holdAcrossChange", true);
    {
        const auto pick = prop<String> (v, "programChangesPick", {});
        s.programChangesPick = pick == "song" ? PcPicks::song
                             : pick == "part" || (pick.isEmpty() && prop<bool> (v, "programChangesPickScenes", false)) ? PcPicks::part
                             : PcPicks::sound;
    }
    s.tempoBpm           = prop<double> (v, "tempoBpm", 120.0);   // absent in older setups
    s.tapTempoCC         = prop<int>    (v, "tapTempoCC", 0);
    if (auto* ports = obj (v) != nullptr ? obj (v)->getProperty ("clockOut").getArray() : nullptr)
        for (const auto& pv : *ports)
            if (const auto id = propStr (pv, "identifier"); id.isNotEmpty())
                s.clockOut.push_back ({ id, propStr (pv, "name") });
    if (const auto ci = obj (v) != nullptr ? obj (v)->getProperty ("clockIn") : var(); ci.isObject())
    {
        s.clockIn = { propStr (ci, "identifier"), propStr (ci, "name") };
        s.clockInStartStop = prop<bool> (ci, "startStop", false);
    }
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("inputs").getArray() : nullptr)
        for (auto& iv : *arr) s.inputs.push_back (InputDef::fromVar (iv));
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("outputs").getArray() : nullptr)
        if (arr->size() > 0)
        {
            s.outputs.clear();
            for (auto& ov : *arr) s.outputs.push_back (OutputDef::fromVar (ov));
        }
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("shared").getArray() : nullptr)
        for (auto& sv : *arr)
        {
            auto def = ProgramDef::fromVar (sv);
            if (def.slots.size() > 1) def.slots.resize (1);
            s.shared.push_back (std::move (def));
        }
    /* A row that names a shared instrument that is not there (a setup
       hand-edited) stays, red, with its name: never a crash. */
    for (auto& in : s.inputs)
        for (auto& pd : in.programs)
            for (auto& sd : pd.slots)
                if (sd.isShared() && (sd.sharedIndex < 0 || sd.sharedIndex >= (int) s.shared.size())) sd.sharedIndex = -1;
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("sends").getArray() : nullptr)
        for (auto& sv : *arr)
            if ((int) s.sends.size() < maxSends)
            {
                s.sends.push_back (SendDef::fromVar (sv));
                s.sends.back().dropEffectName ((int) s.sends.size() - 1);      // older versions made it empty and called it "Reverb"
            }
    if (s.soloOutput >= (int) s.outputs.size()) s.soloOutput = -1;
    // An input on an output that is not there lands on the first one rather than nowhere.
    for (auto& in : s.inputs)
        if (in.output >= (int) s.outputs.size()) in.output = 0;
    for (auto& sd : s.sends)
        if (sd.output >= (int) s.outputs.size()) sd.output = 0;
    /* A monitor mix from before each send effect had a level of its own there: it heard them all at
       one level, after their returns. Each starts at what the player heard. */
    if (auto* arr = v["outputs"].getArray())
        for (int o = 0; o < (int) s.outputs.size() && o < arr->size(); ++o)
        {
            auto& out = s.outputs[(size_t) o];
            if (! out.monitor || arr->getReference (o).hasProperty ("monitorSendsDb")) continue;
            const float all = jlimit (-60.0f, 12.0f, (float) prop<double> (arr->getReference (o), "monitorEffectsDb", 0.0));
            for (const auto& sd : s.sends)
                out.monitorSendsDb.push_back (all <= -59.9f || sd.returnDb <= -59.9f ? -60.0f : jlimit (-60.0f, 12.0f, sd.returnDb + all));
        }
    // An instrument on an output that is not there plays on its keyboard's.
    for (auto& in : s.inputs)
        for (auto& pd : in.programs)
            for (auto& sd : pd.slots)
                if (sd.output >= (int) s.outputs.size()) sd.output = -1;

    s.nextSongCC = prop<int> (v, "nextSongCC", 0);
    s.prevSongCC = prop<int> (v, "prevSongCC", 0);
    s.transportCC = jlimit (0, 127, prop<int> (v, "transportCC", 0));
    s.sectionCC   = jlimit (0, 127, prop<int> (v, "sectionCC", 0));
    s.knobTakeover = jlimit (0, 2, prop<int> (v, "knobTakeover", 0));
    s.looperCC    = jlimit (0, 127, prop<int> (v, "looperCC", 0));
    s.looperClearCC = jlimit (0, 127, prop<int> (v, "looperClearCC", 0));
    s.tunerCC     = jlimit (0, 127, prop<int> (v, "tunerCC", 0));
    if (auto* a = v["mixGroups"].getArray())
        for (auto& e : *a)
        {
            if ((int) s.mixGroups.size() >= maxMixGroups) break;
            MixGroup g;
            g.name = e.getProperty ("name", "Group").toString();
            g.levelDb = jlimit (-60.0f, 12.0f, (float) (double) e.getProperty ("levelDb", 0.0));
            g.muted = (bool) e.getProperty ("muted", false);
            s.mixGroups.push_back (g);
        }
    s.clickDb = jlimit (-60.0f, 12.0f, (float) prop<double> (v, "clickDb", 0.0));
    s.mixSong = prop<int> (v, "mixSong", -1);
    if (s.mixSong >= 0) s.baseMix = DeskMix::fromVar (v["baseMix"]);
    s.recordInputs = prop<bool> (v, "recordInputs", false);
    s.soloOutput = prop<int> (v, "soloOutput", -1);
    if (auto* o = obj (v))
    {
        if (auto* arr = o->getProperty ("songs").getArray())
            for (auto& sv : *arr) s.songs.push_back (SongDef::fromVar (sv));
        if (auto* arr = o->getProperty ("sets").getArray())
            for (auto& sv : *arr) s.sets.push_back (SetDef::fromVar (sv));
    }
    /* Before "clickApart", a click on one of the house's outputs reached every monitor mix with the
       backing track, whatever its own Click said. What a player heard then is what it is set to now. */
    if (! prop<bool> (v, "clickApart", false))
    {
        const bool heard = std::any_of (s.songs.begin(), s.songs.end(), [&s] (const SongDef& g)
        {
            return (g.click || g.countInBeats > 0) && ! (g.countInOutput > 0 && g.countInOutput < (int) s.outputs.size() && s.outputs[(size_t) g.countInOutput].monitor);
        });
        if (heard)
            for (auto& out : s.outputs)
                if (out.monitor)
                    out.monitorClickDb = jlimit (-60.0f, 12.0f, Decibels::gainToDecibels (Decibels::decibelsToGain (out.monitorTrackDb, -59.9f) + Decibels::decibelsToGain (out.monitorClickDb, -59.9f), -60.0f));
    }
    if (auto* arr = obj (v) != nullptr ? obj (v)->getProperty ("bookmarks").getArray() : nullptr)
        for (const auto& bv : *arr)
        {
            // A hand-edited file cannot slip a page that is not a web page onto the tablets.
            const auto url = cleanBookmarkUrl (propStr (bv, "url"));
            if (url.isEmpty() || (int) s.bookmarks.size() >= maxBookmarks) continue;
            auto name = propStr (bv, "name").trim();
            s.bookmarks.push_back ({ name.isNotEmpty() ? name : url, url, prop<bool> (bv, "ownTab", false) });
        }
    s.currentSet       = prop<int> (v, "currentSet", -1);
    s.currentSongInSet = prop<int> (v, "currentSongInSet", -1);

    /* A set or song index that no longer exists -- a setup hand-edited, or a
       song deleted by an older build -- must not be able to crash a gig. */
    if (s.currentSet >= (int) s.sets.size()) { s.currentSet = -1; s.currentSongInSet = -1; }
    for (auto& st : s.sets)
        st.songs.erase (std::remove_if (st.songs.begin(), st.songs.end(),
                                        [&] (int i) { return i < 0 || i >= (int) s.songs.size(); }),
                        st.songs.end());
    s.migrateMidiFiles();
    return s;
}

String Setup::cleanBookmarkUrl (const String& typed)
{
    auto url = typed.trim();
    if (url.isEmpty() || url.length() > 2000) return {};
    // Nothing a page could break out of an address with, nor a space a tablet would choke on.
    if (url.containsAnyOf (" \t\r\n\"'<>`\\")) return {};
    const auto lower = url.toLowerCase();
    if (! lower.startsWith ("http://") && ! lower.startsWith ("https://"))
    {
        if (lower.contains ("://")) return {};                 // ftp://, file://: not a web page
        /* A bare address, given "http://". A colon in it is a port (10.10.1.1:8080)
           or a scheme of its own (javascript:, data:, mailto:), which is refused. */
        const auto host = lower.upToFirstOccurrenceOf ("/", false, false);
        if (host.contains (":"))
        {
            const auto port = host.fromLastOccurrenceOf (":", false, false);
            if (port.isEmpty() || ! port.containsOnly ("0123456789") || host.upToLastOccurrenceOf (":", false, false).contains (":"))
                return {};
        }
        url = "http://" + url;
    }
    // A host after the scheme, at least.
    if (url.fromFirstOccurrenceOf ("://", false, false).upToFirstOccurrenceOf ("/", false, false).isEmpty()) return {};
    return url;
}

int Setup::sharedUses (int k) const
{
    int n = 0;
    for (const auto& in : inputs)
        for (const auto& pd : in.programs)
            for (const auto& sd : pd.slots)
                if (sd.isShared() && sd.sharedIndex == k) ++n;
    return n;
}

ProgramDef Setup::standalone (const ProgramDef& def) const
{
    ProgramDef out = def;
    for (auto& sd : out.slots)
    {
        if (! sd.isShared()) continue;
        const int k = sd.sharedIndex;
        if (k < 0 || k >= (int) shared.size() || shared[(size_t) k].slots.empty()) continue;
        const auto& own = shared[(size_t) k].slots[0];
        sd.kind = SlotDef::Kind::plugin;
        sd.plugin = own.plugin;
        sd.state = own.state;
        sd.stateFormat = own.stateFormat;
        sd.soundName = own.soundName;
        sd.soundFile = own.soundFile;
        sd.gainDb = own.gainDb;
        sd.matchDb = own.matchDb;
        sd.pan = own.pan;
        sd.effects = own.effects;
        sd.sharedIndex = -1;
        sd.sharedName.clear();
        if (sd.outChannel <= 0) sd.outChannel = 1;
    }
    // Its sends name this setup's send effects, which another setup does not have;
    // a message to a port names this computer's, where its own devices' go with them.
    out.sends.clear();
    out.messages.erase (std::remove_if (out.messages.begin(), out.messages.end(),
                                        [] (const SoundMessage& m) { return ! m.ownDevice(); }), out.messages.end());
    out.mappings.erase (std::remove_if (out.mappings.begin(), out.mappings.end(),
                                        [] (const MappingDef& m) { return MappingDef::sendOf (m.slot) >= 0; }), out.mappings.end());
    return out;
}

int Setup::trackInput() const
{
    for (int i = 0; i < (int) inputs.size(); ++i)
        if (inputs[(size_t) i].isTrack()) return i;
    return -1;
}

void Setup::migrateMidiFiles()
{
    for (auto& song : songs)
    {
        bool any = false, legacy = false;
        for (auto& st : song.stems) if (st.isMidi()) { any = true; legacy = legacy || st.hasLegacyRoutes; }
        if (! any) continue;

        int track = trackInput();
        if (track < 0)
        {
            InputDef in;
            in.name = InputDef::trackName;
            in.kind = InputDef::Kind::track;
            in.channel = 0;
            in.respondToProgramChange = false;
            inputs.push_back (in);
            track = (int) inputs.size() - 1;
        }
        if (song.programFor (track) >= 0 && ! legacy) continue;      // already the new way

        // An unused program on the track input, named after the song.
        auto& programs = inputs[(size_t) track].programs;
        int p = -1;
        for (int i = 0; i < (int) programs.size(); ++i)
            if (programs[(size_t) i].isEmpty() && programs[(size_t) i].name.isEmpty()) { p = i; break; }
        if (p < 0) p = InputDef::numPrograms - 1;
        auto& prog = programs[(size_t) p];
        prog = ProgramDef();
        prog.name = song.name;

        /* What the old routes said, as instruments: the GM player for the
           channels that went to it (or everything, for a file routed no
           way at all), and another input's sounds for channels that went
           through a keyboard -- or into one of its plugins, which is the
           nearest thing without copying the plugin. */
        int gmMask = 0;
        std::map<int, int> toInput;                 // input index -> channels
        for (auto& st : song.stems)
        {
            if (! st.isMidi()) continue;
            if (! st.hasLegacyRoutes) { gmMask = SlotDef::kAllChannels; continue; }
            for (int ch = 1; ch <= 16; ++ch)
            {
                const auto& r = st.legacyRoutes[(size_t) ch - 1];
                const int bit = 1 << (ch - 1);
                if (r.kind == LegacyMidiRoute::Kind::gm) gmMask |= bit;
                else if (r.kind != LegacyMidiRoute::Kind::mute && r.input >= 0 && r.input < (int) inputs.size() && ! inputs[(size_t) r.input].isTrack())
                    toInput[r.input] |= bit;
            }
            st.hasLegacyRoutes = false;
        }
        if (gmMask != 0)
        {
            SlotDef gm; gm.kind = SlotDef::Kind::gm; gm.listensTo = gmMask;
            prog.slots.push_back (gm);
        }
        for (auto& [input, mask] : toInput)
        {
            SlotDef sd; sd.kind = SlotDef::Kind::input; sd.targetInput = input;
            sd.targetInputName = inputs[(size_t) input].name; sd.listensTo = mask;
            prog.slots.push_back (sd);
        }
        if (song.programs.size() <= (size_t) track) song.programs.resize ((size_t) track + 1, -1);
        song.programs[(size_t) track] = p;
    }
}

File Setup::backupOf (const File& f) { return f.getSiblingFile (f.getFileName() + ".bak"); }

File Setup::historyFolderOf (const File& f) { return f.getSiblingFile (f.getFileName() + ".history"); }

bool Setup::keepHistory (const File& f, int keep, int minutesApart, int64 maxBytes)
{
    if (! f.existsAsFile() || f.getSize() <= 2) return false;
    const auto folder = historyFolderOf (f);
    // Only what this made: anything else someone put in the folder is theirs.
    auto copies = folder.findChildFiles (File::findFiles, false, "????-??-?? ??.??.??.stagerig.json");
    std::sort (copies.begin(), copies.end(), [] (const File& a, const File& b) { return a.getFileName() < b.getFileName(); });   // dated names: oldest first

    const auto now = Time::getCurrentTime();
    if (! copies.isEmpty())
    {
        // A copy from the future is a clock put right since: no reason to wait for it.
        const auto age = now - copies.getLast().getLastModificationTime();
        if (age >= RelativeTime() && age < RelativeTime::minutes (minutesApart)) return false;
    }

    // A file cut short is no version worth keeping, and must not push a good one out.
    var parsed;
    if (JSON::parse (f.loadFileAsString(), parsed).failed() || ! parsed.isObject()) return false;

    if (! folder.createDirectory()) return false;
    const auto copy = folder.getChildFile (now.formatted ("%Y-%m-%d %H.%M.%S") + ".stagerig.json");
    if (! f.copyFileTo (copy)) { copy.deleteFile(); return false; }      // a full disk: no half copy left behind
    copy.setLastModificationTime (now);

    copies.removeFirstMatchingValue (copy);
    int kept = 1;
    int64 bytes = copy.getSize();
    for (int i = copies.size(); --i >= 0;)
    {
        bytes += copies[i].getSize();
        if (++kept > jmax (1, keep) || bytes > maxBytes) { for (int k = 0; k <= i; ++k) copies[k].deleteFile(); break; }
    }
    return true;
}

Result Setup::saveToFile (const File& f) const { return writeText (f, toText()); }

String Setup::toText() const { return JSON::toString (toVar()); }

Result Setup::writeText (const File& f, const String& text)
{
    if (! f.getParentDirectory().createDirectory())
        return Result::fail (tr ("Could not create the folder {folder}", { { "folder", f.getParentDirectory().getFullPathName() } }));

    /* Written beside the file, pushed to the disk, and checked, before it
       takes the file's place: a full disk or a failing one must leave the
       setup as it was, never a piece of the new one. The save before stays as
       <name>.bak, which loading falls back on. */
    TemporaryFile temp (f);
    {
        FileOutputStream out (temp.getFile());
        if (! out.openedOk())
            return Result::fail (tr ("Could not write {file}", { { "file", f.getFullPathName() } }));
        out.writeText (text, false, false, nullptr);
        out.flush();
        if (out.getStatus().failed())
            return Result::fail (tr ("Could not write {file}: {why} (is the disk full?)", { { "file", f.getFullPathName() }, { "why", out.getStatus().getErrorMessage() } }));
    }
    if (temp.getFile().getSize() < 2)
        return Result::fail (tr ("Could not write {file} (is the disk full?)", { { "file", f.getFullPathName() } }));
    if (f.existsAsFile() && f.getSize() > 2)
    {
        const auto bak = backupOf (f);
        bak.deleteFile();
        if (! f.moveFileTo (bak)) f.copyFileTo (bak);
    }
    if (! temp.overwriteTargetFileWithTemporary())
    {
        // The save before is put back if the new one could not take its place.
        if (! f.existsAsFile()) backupOf (f).copyFileTo (f);
        return Result::fail (tr ("Could not replace {file}", { { "file", f.getFullPathName() } }));
    }
    return Result::ok();
}

Result Setup::loadFromFile (const File& f, Setup& out)
{
    if (! f.existsAsFile())
        return Result::fail (tr ("File not found: {file}", { { "file", f.getFullPathName() } }));

    var parsed;
    auto r = JSON::parse (f.loadFileAsString(), parsed);
    if (r.failed())
        return r;
    // "performer-setup" is what the program wrote under its old name; those files are the same thing.
    if (propStr (parsed, "format") != "stagerig-setup" && propStr (parsed, "format") != "performer-setup")
        return Result::fail (tr ("Not a StageRig setup file"));

    out = fromVar (parsed);
    return Result::ok();
}

Setup Setup::makeDefault()
{
    Setup s;
    InputDef upper; upper.name = "Upper"; upper.channel = 1;
    InputDef lower; lower.name = "Lower"; lower.channel = 2;
    s.inputs.push_back (upper);
    s.inputs.push_back (lower);
    return s;
}

//==============================================================================
bool SlotDef::parseVelocityPoints (const juce::String& text, std::vector<VelocityPoint>& out, juce::String* problem)
{
    using namespace juce;
    auto fail = [problem] (const String& why) { if (problem != nullptr) *problem = why; return false; };
    out.clear();
    auto rows = StringArray::fromTokens (text.replace ("\r", "\n"), ";\n", "");
    rows.trim();
    rows.removeEmptyStrings();
    std::vector<VelocityPoint> pts;
    for (int r = 0; r < rows.size(); ++r)
    {
        auto nums = StringArray::fromTokens (rows[r], ", \t", "");
        nums.removeEmptyStrings();
        const auto isNumber = [] (const String& t) { return t.containsOnly ("0123456789.+-") && t.containsAnyOf ("0123456789"); };
        if (nums.size() != 2 || ! isNumber (nums[0]) || ! isNumber (nums[1]))
        {
            if (r == 0 && pts.empty() && ! rows[r].containsAnyOf ("0123456789")) continue;     // a spreadsheet's heading row
            return fail (tr ("\"{text}\" is not a pair of numbers, like 60,75", { { "text", rows[r] } }));
        }
        const int in = roundToInt (nums[0].getDoubleValue()), o = roundToInt (nums[1].getDoubleValue());
        if (in < 0 || in > 127 || o < 0 || o > 127) return fail (tr ("\"{text}\": velocities go from 0 to 127", { { "text", rows[r] } }));
        pts.push_back ({ in, o });
    }
    if (pts.empty()) return true;
    if (pts.size() < 2) return fail (tr ("A curve needs at least two points"));
    std::stable_sort (pts.begin(), pts.end(), [] (const VelocityPoint& a, const VelocityPoint& b) { return a.in < b.in; });
    for (size_t i = 1; i < pts.size(); ++i)
        if (pts[i].in == pts[i - 1].in) return fail (tr ("Two points for {velocity}: each played velocity once", { { "velocity", String (pts[i].in) } }));
    out = std::move (pts);
    return true;
}

juce::String SlotDef::velocityPointsText (const std::vector<VelocityPoint>& pts)
{
    juce::StringArray parts;
    for (const auto& p : pts) parts.add (juce::String (p.in) + "," + juce::String (p.out));
    return parts.joinIntoString (";");
}

int SlotDef::velocityThrough (const std::vector<VelocityPoint>& pts, int velocity)
{
    if (pts.empty()) return velocity;
    int out;
    if (velocity <= pts.front().in)     out = pts.front().out;
    else if (velocity >= pts.back().in) out = pts.back().out;
    else
    {
        size_t i = 1;
        while (pts[i].in < velocity) ++i;
        const auto& a = pts[i - 1]; const auto& b = pts[i];
        out = (int) std::lround (a.out + (double) (b.out - a.out) * (velocity - a.in) / (double) (b.in - a.in));
    }
    return juce::jlimit (1, 127, out);
}

} // namespace perf

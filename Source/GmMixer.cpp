#include "GmMixer.h"
#include "Theme.h"
#include "GmSynth.h"

using namespace juce;

namespace perf
{

namespace
{
    using namespace perf::theme;

    const char* const familyNames[16] = { "Piano", "Chromatic percussion", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
                                          "Reed", "Pipe", "Synth lead", "Synth pad", "Synth effects", "Ethnic", "Percussive", "Sound effects" };
    struct Kit { int program; const char* name; };
    const Kit kits[] = { { 0, "Standard kit" }, { 8, "Room kit" }, { 16, "Power kit" }, { 24, "Electronic kit" }, { 25, "TR-808 kit" },
                         { 32, "Jazz kit" }, { 40, "Brush kit" }, { 48, "Orchestra kit" }, { 56, "Sound FX kit" } };
}

namespace
{
    /* The soundfont's own presets, when it has a table we can read: bank 0's
       128 instruments, the variations in banks 1-119 (GS: 120 and up are drum
       kits and special banks), and bank 128's kits. */
    std::vector<GmSynth::Preset> table (const File& sf) { return GmSynth::presets (sf != File() ? sf : GmSynth::namingSoundfont()); }
    bool isVariationBank (int bank) { return bank > 0 && bank < 120; }
}

String gmKitName (int p, const File& sf)
{
    for (const auto& pr : table (sf)) if (pr.bank == 128 && pr.program == p && pr.name.isNotEmpty()) return pr.name;
    for (auto& k : kits) if (k.program == p) return k.name;
    return "Kit " + String (p + 1);
}

String gmInstrumentName (int code, const File& sf)
{
    const int bank = GmSynth::bankOf (code), program = GmSynth::programOf (code);
    for (const auto& pr : table (sf)) if (pr.bank == bank && pr.program == program && pr.name.isNotEmpty()) return pr.name;
    const String gm (GmSynth::programName (program));
    return bank == 0 ? gm : gm + " (bank " + String (bank) + ")";
}

String gmFamilyName (int program) { return familyNames[jlimit (0, 15, GmSynth::programOf (program) / 8)]; }

std::vector<int> gmKitPrograms (const File& sf)
{
    std::vector<int> all;
    for (const auto& pr : table (sf)) if (pr.bank == 128) all.push_back (pr.program);
    if (all.empty()) for (auto& k : kits) all.push_back (k.program);
    return all;
}

std::vector<int> gmVariations (int program, const File& sf)
{
    std::vector<int> all;
    for (const auto& pr : table (sf))
        if (pr.program == program && isVariationBank (pr.bank)) all.push_back (GmSynth::instrumentCode (pr.bank, pr.program));
    return all;
}

/* The kind each instrument is listed under, by program: mostly its family's,
   with the ones a family holds that a player would look for elsewhere (the
   accordion with the organs is not where it is looked for; timpani are drums). */
static String gmKind (int p)
{
    if (p < 8)    return "Pianos & Keys";
    if (p < 16)   return "Mallets & Bells";
    if (p < 21)   return "Organs";
    if (p < 24)   return "Other";                       // accordions, harmonica
    if (p < 32)   return "Guitars";
    if (p < 40)   return "Bass";
    if (p == 47)  return "Drums & Percussion";          // timpani
    if (p < 52)   return "Strings";
    if (p < 55)   return "Voices";                      // choir aahs, voice oohs, synth voice
    if (p == 55)  return "Other";                       // orchestra hit
    if (p < 64)   return "Brass";
    if (p < 80)   return "Woodwinds";                   // reeds and pipes
    if (p < 104)  return "Synths";                      // leads, pads, effects
    if (p < 108)  return "Guitars";                     // sitar, banjo, shamisen, koto
    if (p == 108) return "Mallets & Bells";             // kalimba
    if (p == 109 || p == 111) return "Woodwinds";       // bagpipe, shanai
    if (p == 110) return "Strings";                     // fiddle
    if (p == 112) return "Mallets & Bells";             // tinkle bell
    if (p < 120)  return "Drums & Percussion";
    return "Other";                                     // sound effects
}

std::vector<GmSound> gmSounds (const File& sf)
{
    // Each instrument with its variations beside it, then the kits
    std::vector<GmSound> all;
    for (int p = 0; p < 128; ++p)
    {
        all.push_back ({ "GM " + gmInstrumentName (p, sf), gmKind (p), p });
        for (int v : gmVariations (p, sf)) all.push_back ({ "GM " + gmInstrumentName (v, sf), gmKind (p), v });
    }
    for (int k : gmKitPrograms (sf)) all.push_back ({ "GM " + gmKitName (k, sf), "Drums & Percussion", GmSynth::kitBase + k });
    return all;
}

String gmSlotSoundName (const SlotDef& def)
{
    /* The instrument channels speak for it; the kit on channel 10 only when
       that is all it plays (a player on every channel is named by its
       instrument, not called mixed because the drums have a kit). */
    int program = -2;
    bool drums = true;
    for (int c = 1; c <= 16; ++c) if (c != 10 && def.hears (c)) drums = false;
    for (int c = 1; c <= 16; ++c)
    {
        if (! def.hears (c) || (c == 10) != drums) continue;
        const int p = def.gmChannels[(size_t) c - 1].program;
        if (program == -2) program = p;
        else if (program != p) return tr ("mixed sounds");
    }
    if (program == -2) return tr ("no channel");
    if (program < 0)   return tr ("as the notes say");
    const File sf = def.gmSoundfont.isNotEmpty() && File::isAbsolutePath (def.gmSoundfont) && File (def.gmSoundfont).existsAsFile() ? File (def.gmSoundfont) : File();
    return drums ? gmKitName (program, sf) : gmInstrumentName (program, sf);
}

void addGmInstrumentsToMenu (PopupMenu& menu, int idBase, int selected, const File& sf)
{
    const int selectedProgram = selected >= 0 ? GmSynth::programOf (selected) : -1;
    for (int f = 0; f < 16; ++f)
    {
        PopupMenu fam;
        for (int p = f * 8; p < f * 8 + 8; ++p)
        {
            fam.addItem (idBase + p, String (p + 1) + "  " + gmInstrumentName (p, sf), true, p == selected);
            for (int v : gmVariations (p, sf))       // a GS soundfont's variations, under the instrument they vary
                fam.addItem (idBase + v, "      " + gmInstrumentName (v, sf), true, v == selected);
        }
        menu.addSubMenu (tr (familyNames[f]), fam, true, nullptr, selectedProgram >= f * 8 && selectedProgram < f * 8 + 8);
    }
}

void addGmKitsToMenu (PopupMenu& menu, int idBase, int selected, const File& sf)
{
    for (int k : gmKitPrograms (sf)) menu.addItem (idBase + k, gmKitName (k, sf), true, k == selected);
}

String partInstrumentName (const Engine& engine, int track, int program, int channel, int fileProgram)
{
    const auto& inputs = engine.getSetup().inputs;
    if (track < 0 || track >= (int) inputs.size() || program < 0) return tr ("Nothing");
    const auto& prog = inputs[(size_t) track].programs[(size_t) program];
    for (const auto& sd : prog.slots)
    {
        if (! sd.hears (channel)) continue;
        if (sd.isGm())
        {
            const int p = sd.gmChannels[(size_t) channel - 1].program;
            const int shown = p >= 0 ? p : fileProgram;
            const File sf = sd.gmSoundfont.isNotEmpty() && File::isAbsolutePath (sd.gmSoundfont) && File (sd.gmSoundfont).existsAsFile() ? File (sd.gmSoundfont) : File();
            return (channel == 10 ? gmKitName (shown, sf) : gmInstrumentName (shown, sf)) + "   \xc2\xb7  General MIDI";
        }
        return sd.displayName();
    }
    return tr ("Nothing");
}

} // namespace perf

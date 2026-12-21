#pragma once

#include "Engine.h"

namespace perf
{

/** Menus and names for the General MIDI player and for a MIDI file's parts. */

/* A soundfont argument left empty means the rig's usual one (GmSynth::namingSoundfont):
   names and lists come from the soundfont's own presets where it has them, the
   General MIDI standard's where not. Instruments are GmSynth's codes: the program
   for bank 0, GmSynth::instrumentCode (bank, program) for a variation. */

/** The instruments for a menu, by family, each with its variations under it, as idBase + code
    (so idBase leaves room above it for GmSynth::variationBase + 128 * 128). */
void addGmInstrumentsToMenu (juce::PopupMenu&, int idBase, int selectedProgram = -1, const juce::File& soundfont = {});
/** The drum kits (program numbers on channel 10), as idBase + program. */
void addGmKitsToMenu (juce::PopupMenu&, int idBase, int selectedProgram = -1, const juce::File& soundfont = {});
juce::String gmKitName (int program, const juce::File& soundfont = {});
/** An instrument's name: the soundfont's, else the General MIDI one. */
juce::String gmInstrumentName (int code, const juce::File& soundfont = {});
/** The General MIDI family an instrument belongs to ("Piano", "Organ"...). */
juce::String gmFamilyName (int code);
/** The sound a General MIDI player has on the channels it takes notes from:
    one name when they agree, as a keyboard's do. */
juce::String gmSlotSoundName (const SlotDef&);
/** The drum kits' program numbers, in menu order. */
std::vector<int> gmKitPrograms (const juce::File& soundfont = {});
/** A program's variations in the soundfont's other banks, as codes. */
std::vector<int> gmVariations (int program, const juce::File& soundfont = {});

/** One of the General MIDI player's sounds offered as a ready sound: its
    instruments, their variations and its kits, each under the kind of sound it is. */
struct GmSound
{
    juce::String name;        // "GM Fretless Bass", "GM Jazz Kit"
    juce::String kind;        // one of SfzSynth::categories()
    int program = 0;          // the instrument's code, or GmSynth::kitBase + a kit
    bool isKit() const { return program >= 1000 && program < 1128; }
};
/** Every instrument with its variations, in program order, kits last. */
std::vector<GmSound> gmSounds (const juce::File& soundfont = {});

/** What plays channel `channel` of the backing-track program `program` on
    input `track`: the instrument's name, with the GM player's instrument for
    that channel spelled out (`fileProgram` being the file's own choice). */
juce::String partInstrumentName (const Engine&, int track, int program, int channel, int fileProgram);

} // namespace perf

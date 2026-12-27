#include "GmSynth.h"
#include "I18n.h"
#include <dlfcn.h>
#include <mutex>
#include <map>

using namespace juce;

namespace perf
{

namespace
{
    /* The part of FluidSynth's C API used here, declared by hand: the library
       is opened at run time, so no headers are needed to build. */
    struct Fluid
    {
        void* (*newSettings)() = nullptr;
        void  (*deleteSettings) (void*) = nullptr;
        int   (*setNum) (void*, const char*, double) = nullptr;
        int   (*setInt) (void*, const char*, int) = nullptr;
        void* (*newSynth) (void*) = nullptr;
        void  (*deleteSynth) (void*) = nullptr;
        int   (*sfload) (void*, const char*, int) = nullptr;
        int   (*noteOn) (void*, int, int, int) = nullptr;
        int   (*noteOff) (void*, int, int) = nullptr;
        int   (*cc) (void*, int, int, int) = nullptr;
        int   (*programChange) (void*, int, int) = nullptr;
        int   (*pitchBend) (void*, int, int) = nullptr;
        int   (*channelPressure) (void*, int, int) = nullptr;
        int   (*keyPressure) (void*, int, int, int) = nullptr;
        int   (*allSoundsOff) (void*, int) = nullptr;
        int   (*allNotesOff) (void*, int) = nullptr;
        int   (*systemReset) (void*) = nullptr;
        int   (*writeFloat) (void*, int, void*, int, int, void*, int, int) = nullptr;
        void* (*setLogFunction) (int, void*, void*) = nullptr;
        // Optional: GS and GM system exclusive (resets, a part made a drum part)
        int   (*sysex) (void*, const char*, int, char*, int*, int*, int) = nullptr;
        bool ok = false;
    };

    const Fluid& fluid()
    {
        static Fluid f = []
        {
            Fluid r;
            void* lib = nullptr;
            for (auto* name : { "libfluidsynth.so.3", "libfluidsynth.so.2", "libfluidsynth.so" })
                if ((lib = dlopen (name, RTLD_NOW | RTLD_LOCAL)) != nullptr) break;
            if (lib == nullptr) return r;
            auto get = [lib] (auto& fn, const char* sym) { fn = reinterpret_cast<std::remove_reference_t<decltype (fn)>> (dlsym (lib, sym)); return fn != nullptr; };
            r.ok = get (r.newSettings, "new_fluid_settings") && get (r.deleteSettings, "delete_fluid_settings")
                && get (r.setNum, "fluid_settings_setnum") && get (r.setInt, "fluid_settings_setint")
                && get (r.newSynth, "new_fluid_synth") && get (r.deleteSynth, "delete_fluid_synth")
                && get (r.sfload, "fluid_synth_sfload") && get (r.noteOn, "fluid_synth_noteon")
                && get (r.noteOff, "fluid_synth_noteoff") && get (r.cc, "fluid_synth_cc")
                && get (r.programChange, "fluid_synth_program_change") && get (r.pitchBend, "fluid_synth_pitch_bend")
                && get (r.channelPressure, "fluid_synth_channel_pressure") && get (r.keyPressure, "fluid_synth_key_pressure")
                && get (r.allSoundsOff, "fluid_synth_all_sounds_off") && get (r.allNotesOff, "fluid_synth_all_notes_off")
                && get (r.writeFloat, "fluid_synth_write_float") && get (r.systemReset, "fluid_synth_system_reset");
            // Its own messages go nowhere: a missing preset is not worth a line on stderr per note.
            if (r.ok) get (r.sysex, "fluid_synth_sysex");
            if (r.ok && get (r.setLogFunction, "fluid_set_log_function"))
                for (int level = 0; level <= 4; ++level) r.setLogFunction (level, nullptr, nullptr);
            return r;
        }();
        return f;
    }

    /* One synth per soundfont kept for the life of the process: FluidSynth
       shares sample data between synths that load the same file, so while
       this one holds it, a new song's synth loads in milliseconds. */
    std::mutex keeperMutex;
    std::unique_ptr<GmSynth> keeper;
    String keeperPath;
}

bool GmSynth::isAvailable() { return fluid().ok; }

Array<File> GmSynth::packSoundfontFolders()
{
    // The StageRig Plugins pack's Soundfonts folder, in the user's install or the stagerig-sounds package's
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    return { home.getChildFile (".local/share/stagerig/StageRig Plugins/Soundfonts"),
             File ("/usr/lib/stagerig/StageRig Plugins/Soundfonts") };
}

File GmSynth::findSoundfont (const File& preferred)
{
    if (preferred.existsAsFile()) return preferred;
    // GeneralUser GS from the Plugins pack: better made than the distributions' FluidR3, and a quarter of its size
    for (const auto& dir : packSoundfontFolders())
        if (dir.getChildFile (packDefault).existsAsFile()) return dir.getChildFile (packDefault);
    for (auto* path : { "/usr/share/sounds/sf2/FluidR3_GM.sf2",       // Debian, Ubuntu
                        "/usr/share/soundfonts/FluidR3_GM.sf2",       // Fedora, Arch
                        "/usr/share/soundfonts/FluidR3_GM2-2.sf2",
                        "/usr/share/sounds/sf2/default-GM.sf2",
                        "/usr/share/soundfonts/default.sf2",
                        "/usr/share/sounds/sf2/TimGM6mb.sf2" })
        if (File (path).existsAsFile()) return File (path);
    return {};
}

Array<File> GmSynth::installedSoundfonts (const File& settingsFolder)
{
    Array<File> found;
    for (const auto& dir : { File ("/usr/share/sounds/sf2"), File ("/usr/share/soundfonts"), File ("/usr/share/sounds/sf3"),
                             File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/sounds/sf2"),
                             File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/soundfonts"),
                             settingsFolder.getChildFile ("Soundfonts"),
                             packSoundfontFolders()[0], packSoundfontFolders()[1] })
        for (const auto& f : dir.findChildFiles (File::findFiles, false, "*.sf2;*.sf3"))
        {
            bool seen = false;       // one folder is often a link to the other, and default-GM a link to the real one
            for (const auto& g : found) seen = seen || g.getFileName() == f.getFileName() || g.getLinkedTarget() == f.getLinkedTarget();
            if (! seen) found.add (f);
        }
    std::sort (found.begin(), found.end(), [] (const File& a, const File& b) { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });
    return found;
}

String GmSynth::unavailableReason (const File& preferred)
{
    if (! isAvailable())
        return tr ("the General MIDI player needs FluidSynth (install libfluidsynth3, or fluidsynth-libs on Fedora)");
    if (findSoundfont (preferred) == File())
        return tr ("no General MIDI soundfont found (install the StageRig Plugins pack, or fluid-soundfont-gm, or choose one under Options > Sounds and plugins)");
    return {};
}

std::unique_ptr<GmSynth> GmSynth::create (double sampleRate, const File& soundfont, String& error)
{
    const auto& f = fluid();
    if (! f.ok) { error = unavailableReason(); return nullptr; }
    if (! soundfont.existsAsFile()) { error = tr ("soundfont not found: {file}", { { "file", soundfont.getFullPathName() } }); return nullptr; }

    std::unique_ptr<GmSynth> s (new GmSynth());
    s->settings = f.newSettings();
    if (s->settings == nullptr) { error = tr ("FluidSynth could not start"); return nullptr; }
    f.setNum (s->settings, "synth.sample-rate", sampleRate);
    f.setNum (s->settings, "synth.gain", 0.5);
    f.setInt (s->settings, "synth.polyphony", 256);
    f.setInt (s->settings, "synth.cpu-cores", 1);
    f.setInt (s->settings, "synth.threadsafe-api", 0);        // only the audio thread plays it
    f.setInt (s->settings, "synth.dynamic-sample-loading", 0);
    /* The reverb and chorus GeneralUser GS's maker recommends: FluidSynth 2.4's
       own, near enough, where 2.3 (Ubuntu 24.04's) sounds like a small room
       through too much chorus. Good for any soundfont; CC 91 and 93 send to them. */
    f.setNum (s->settings, "synth.reverb.damp", 0.3);
    f.setNum (s->settings, "synth.reverb.level", 0.7);
    f.setNum (s->settings, "synth.reverb.room-size", 0.5);
    f.setNum (s->settings, "synth.reverb.width", 0.8);
    f.setNum (s->settings, "synth.chorus.depth", 3.6);
    f.setNum (s->settings, "synth.chorus.level", 0.55);
    f.setInt (s->settings, "synth.chorus.nr", 4);
    f.setNum (s->settings, "synth.chorus.speed", 0.36);
    s->synth = f.newSynth (s->settings);
    if (s->synth == nullptr) { error = tr ("FluidSynth could not start"); return nullptr; }

    {
        // Under the keeper's lock, so two songs loading at once share one read of the file.
        const std::lock_guard<std::mutex> l (keeperMutex);
        if (f.sfload (s->synth, soundfont.getFullPathName().toRawUTF8(), 1) < 0)
        {
            error = tr ("{file} is not a soundfont FluidSynth can read", { { "file", soundfont.getFileName() } });
            return nullptr;
        }
        if (keeperPath != soundfont.getFullPathName())
        {
            keeper.reset();
            std::unique_ptr<GmSynth> k (new GmSynth());
            k->settings = f.newSettings();
            k->synth = k->settings != nullptr ? f.newSynth (k->settings) : nullptr;
            if (k->synth != nullptr && f.sfload (k->synth, soundfont.getFullPathName().toRawUTF8(), 1) >= 0)
            {
                keeper = std::move (k);
                keeperPath = soundfont.getFullPathName();
            }
        }
    }
    s->scratch.setSize (2, 8192);
    return s;
}

GmSynth::~GmSynth()
{
    const auto& f = fluid();
    if (synth != nullptr)    f.deleteSynth (synth);
    if (settings != nullptr) f.deleteSettings (settings);
}

void GmSynth::handle (const MidiMessage& m)
{
    const auto& f = fluid();
    const int ch = m.getChannel() - 1;
    if (ch < 0 || ch > 15) return;
    if (m.isNoteOn())                 f.noteOn (synth, ch, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff())           f.noteOff (synth, ch, m.getNoteNumber());
    else if (m.isController())        f.cc (synth, ch, m.getControllerNumber(), m.getControllerValue());
    else if (m.isProgramChange())     f.programChange (synth, ch, m.getProgramChangeNumber());
    else if (m.isPitchWheel())        f.pitchBend (synth, ch, m.getPitchWheelValue());
    else if (m.isChannelPressure())   f.channelPressure (synth, ch, m.getChannelPressureValue());
    else if (m.isAftertouch())        f.keyPressure (synth, ch, m.getNoteNumber(), m.getAfterTouchValue());
}

void GmSynth::handleSysEx (const MidiMessage& m)
{
    // GS reset, GM on, a part made a drum part, master volume...: FluidSynth knows them (F0 and F7 left off)
    const auto& f = fluid();
    if (f.sysex != nullptr && m.getSysExDataSize() > 0)
        f.sysex (synth, reinterpret_cast<const char*> (m.getSysExData()), m.getSysExDataSize(), nullptr, nullptr, nullptr, 0);
}

void GmSynth::silence()
{
    const auto& f = fluid();
    f.allNotesOff (synth, -1);
    f.allSoundsOff (synth, -1);
}

void GmSynth::reset()
{
    // Voices, controllers and the reverb and chorus tails: a stopped track left them frozen mid-decay.
    const auto& f = fluid();
    f.systemReset (synth);
    /* FluidSynth renders in blocks of 64 and hands out what is left of the
       last one first: up to 64 samples of the sound from before. Drawn off
       here, unheard. */
    f.writeFloat (synth, 64, scratch.getWritePointer (0), 0, 1, scratch.getWritePointer (1), 0, 1);
}

void GmSynth::renderAdding (const MidiBuffer& midi, float* left, float* right, int numSamples, float startGain, float endGain)
{
    const auto& f = fluid();
    auto* l = scratch.getWritePointer (0);
    auto* r = scratch.getWritePointer (1);
    const int cap = scratch.getNumSamples();
    auto it = midi.cbegin();
    int done = 0;
    while (done < numSamples)
    {
        // Every event due by here, then audio up to the next one: notes land on their sample.
        while (it != midi.cend() && (*it).samplePosition <= done)
        {
            const auto m = (*it).getMessage();
            if (m.isSysEx()) handleSysEx (m); else handle (m);
            ++it;
        }
        int upTo = numSamples;
        if (it != midi.cend()) upTo = jmin (upTo, (*it).samplePosition);
        const int len = jmin (upTo - done, cap);
        if (len <= 0) continue;
        f.writeFloat (synth, len, l, 0, 1, r, 0, 1);
        // The fade, ramped across the block.
        const float g0 = startGain + (endGain - startGain) * (float) done / (float) numSamples;
        const float step = (endGain - startGain) / (float) numSamples;
        for (int i = 0; i < len; ++i)
        {
            const float g = g0 + step * (float) i;
            left[done + i]  += l[i] * g;
            right[done + i] += r[i] * g;
        }
        done += len;
    }
}

namespace
{
    std::map<String, std::pair<String, std::vector<GmSynth::Preset>>> presetCache;   // path -> (size and time, presets)
    File namingChoice;
    std::mutex presetMutex;

    /* The soundfont's preset headers (the pdta list's phdr chunk): 38 bytes
       each, a 20-character name, the program and the bank; the last is the
       end marker. The samples are stepped over, not read. */
    std::vector<GmSynth::Preset> readPresets (const File& file)
    {
        std::vector<GmSynth::Preset> out;
        FileInputStream in (file);
        if (! in.openedOk()) return out;
        char id[4];
        auto readId = [&] { return in.read (id, 4) == 4; };
        if (! readId() || memcmp (id, "RIFF", 4) != 0) return out;
        in.readInt();
        if (! readId() || memcmp (id, "sfbk", 4) != 0) return out;
        while (! in.isExhausted())
        {
            if (! readId()) break;
            const auto size = (int64) (uint32) in.readInt();
            const auto next = in.getPosition() + size + (size & 1);
            char type[4];
            if (memcmp (id, "LIST", 4) == 0 && in.read (type, 4) == 4 && memcmp (type, "pdta", 4) == 0)
            {
                const auto end = in.getPosition() - 4 + size;
                while (in.getPosition() + 8 <= end)
                {
                    if (! readId()) break;
                    const auto sub = (int64) (uint32) in.readInt();
                    const auto after = in.getPosition() + sub + (sub & 1);
                    if (memcmp (id, "phdr", 4) == 0)
                    {
                        const int n = (int) (sub / 38);
                        for (int i = 0; i < n - 1; ++i)     // the last is "EOP"
                        {
                            char rec[38];
                            if (in.read (rec, 38) != 38) break;
                            GmSynth::Preset p;
                            p.name = String (CharPointer_UTF8 (rec), (size_t) strnlen (rec, 20)).trim();
                            p.program = (uint8) rec[20] | ((uint8) rec[21] << 8);
                            p.bank = (uint8) rec[22] | ((uint8) rec[23] << 8);
                            if (p.program < 128 && p.bank <= 128) out.push_back (p);
                        }
                        std::sort (out.begin(), out.end(), [] (const auto& a, const auto& b)
                                   { return a.bank != b.bank ? a.bank < b.bank : a.program < b.program; });
                        return out;
                    }
                    in.setPosition (after);
                }
                return out;
            }
            if (! in.setPosition (next)) break;
        }
        return out;
    }
}

std::vector<GmSynth::Preset> GmSynth::presets (const File& soundfont)
{
    if (! soundfont.existsAsFile()) return {};
    const auto stamp = String (soundfont.getSize()) + "/" + String (soundfont.getLastModificationTime().toMilliseconds());
    const std::lock_guard<std::mutex> l (presetMutex);
    auto& entry = presetCache[soundfont.getFullPathName()];
    if (entry.first != stamp) entry = { stamp, readPresets (soundfont) };
    return entry.second;
}

void GmSynth::setNamingSoundfont (const File& rigChoice) { const std::lock_guard<std::mutex> l (presetMutex); namingChoice = rigChoice; }
File GmSynth::namingSoundfont() { File c; { const std::lock_guard<std::mutex> l (presetMutex); c = namingChoice; } return findSoundfont (c); }

const char* GmSynth::programName (int p)
{
    static const char* const names[128] = {
        "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honky-tonk Piano", "Electric Piano 1", "Electric Piano 2", "Harpsichord", "Clavinet",
        "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone", "Tubular Bells", "Dulcimer",
        "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion", "Harmonica", "Tango Accordion",
        "Nylon Guitar", "Steel Guitar", "Jazz Guitar", "Clean Guitar", "Muted Guitar", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
        "Acoustic Bass", "Fingered Bass", "Picked Bass", "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2",
        "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Orchestral Harp", "Timpani",
        "String Ensemble 1", "String Ensemble 2", "Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit",
        "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
        "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet",
        "Piccolo", "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina",
        "Square Lead", "Sawtooth Lead", "Calliope Lead", "Chiff Lead", "Charang Lead", "Voice Lead", "Fifths Lead", "Bass + Lead",
        "New Age Pad", "Warm Pad", "Polysynth Pad", "Choir Pad", "Bowed Pad", "Metallic Pad", "Halo Pad", "Sweep Pad",
        "Rain", "Soundtrack", "Crystal", "Atmosphere", "Brightness", "Goblins", "Echoes", "Sci-fi",
        "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai",
        "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal",
        "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause", "Gunshot" };
    return p >= 0 && p < 128 ? names[p] : "";
}

} // namespace perf

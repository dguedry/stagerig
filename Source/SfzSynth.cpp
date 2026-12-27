#include "SfzSynth.h"
#include "DecentSampler.h"
#include "I18n.h"

#include <filesystem>
#include <sfizz.hpp>
#include <sfizz_message.h>

namespace perf
{
using namespace juce;

SfzSynth::SfzSynth() = default;
SfzSynth::~SfzSynth() = default;

namespace
{
    /* The instrument words, in the order they are tried: the first that is
       in a name says what it is. A word written " tom" must start a word,
       " bass " must be one; others may sit anywhere ("SalamanderGrandPiano").
       Order settles the overlaps: a bass drum is a drum before it is a bass,
       a bass recorder a woodwind, a steel drum a mallet instrument. */
    struct Rule { const char* category; std::initializer_list<const char*> words; };
    const Rule rules[] = {
        { "Drums & Percussion", { "cowbell", "agogo" } },
        { "Pianos & Keys",      { "piano", "harpsichord", "clavi", "celest", "rhodes", "wurli", " ep ", "e piano", "spinet", "harmonium",
                                  " keys", "virginal", "mellotron", "toy piano" } },
        { "Organs",             { "organ", "hammond", " b3 ", "leslie", "farfisa" } },
        { "Bass",               { "bass guitar", "electric bass", "upright bass", "double bass", "acoustic bass", "fretless", "synth bass",
                                  "bass synth", " contrabass ", "sub bass", "slap bass", "finger bass", "picked bass", " basses " } },
        { "Guitars",            { "guitar", "ukulele", " uke", "banjo", "mandolin", " lute", "sitar", "dobro", "strumstick", "bouzouki", " oud ",
                                  "charango", "balalaika" } },
        { "Strings",            { "violin", "viola", "cello", "string", " harp", "fiddle", "zither", "psaltery", "dulcimer", "koto", "dan tranh",
                                  "erhu", "hurdy", "kantele", "guzheng", "nyckelharpa" } },
        { "Woodwinds",          { "flute", "piccolo", "recorder", "clarinet", "oboe", "bassoon", " sax", "whistle", "ocarina", "pan pipe",
                                  "panpipe", " fife", "harmonica", "accordion", "concertina", "melodica", "kazoo", "shawm", "bagpipe", "didgeridoo",
                                  "duduk", "shakuhachi", "woodwind", "english horn", "cor anglais" } },
        { "Brass",              { "trumpet", "trombone", " horn", "alphorn", "tuba", "cornet", "flugel", "bugle", "euphonium", "sousaphone",
                                  " brass", "mellophone" } },
        { "Mallets & Bells",    { "marimba", "xylophone", "vibraphone", " vibes", "glockenspiel", "bell", "chime", "balafon", "kalimba", "mbira",
                                  "nyunga", "gamelan", "crotale", "steel drum", "steelpan", "steel pan", "music box", "gong", "tingsha", "handpan",
                                  "hang drum", "mark tree", "glass", "tubular", "singing bowl", "metallophone", "carillon" } },
        { "Drums & Percussion", { "drum", "snare", "kick", " tom", "cymbal", " hat", "hihat", "conga", "bongo", "cajon", "djembe", "tabla",
                                  "darbuka", "timpani", "tambourine", "shaker", "cabasa", "maraca", "clave", "guiro", "woodblock", "block",
                                  "triangle", "anvil", "castanet", " frame", "rattle", "clap", "perc", "bodhran", " udu", "washboard", "spoons",
                                  "ratchet", " whip", "slapstick", "vibraslap", "rainstick", "thunder", "flexatone", "siren", " kit " } },
        { "Synths",             { "synth", "tx81z", " fm ", " pad", " lead", "moog", " arp ", "analog", "juno", "jupiter", "prophet", " dx7" } },
        { "Voices",             { "choir", "vocal", "voice", " aah", " ooh", " vox ", "singer" } },
        { "Bass",               { " bass " } },
    };

    /* Words that say how an instrument is played, not which it is. */
    const char* const styleWords[] = {
        "staccato", "stac", "stacc", "spiccato", "sustain", "sustained", "sus", "susvib", "vib", "vibrato", "nonvib", "legato", "keyswitch", "ks",
        "normal", "soft", "hard", "medium", "loud", "accented", "accent", "handvib", "tremolo", "trem", "gliss", "glissando", "fx", "legacy",
        "long", "short", "pizz", "pizzicato", "arco", "mute", "muted", "open", "closed", "mallet", "mallets", "traditional", "individual",
        "stroke", "roll", "rolls", "hit", "hits", "plucked", "bowed", "damped", "sticks", "brushes", "rods", "hands", "finger", "fingers",
        "slap", "pedal", "release", "dry", "wet", "close", "far", "room", "stereo", "mono", "flutter", "growl", "harmonics", "and", "with",
        "no", "main", "all", "full", "lite", "light", "single", "double", "velocity", "vel", "quiet", "pluck", "plucks", "bow", "bows",
        "longbow", "lute", "buff", "coupled", "stop", "stops", "principal", "ft" };

    // " grand piano steinway b ": lower case, one space between words and at either end.
    String wordsOf (const String& name)
    {
        String out;
        for (auto c : name.toLowerCase())
            out << (CharacterFunctions::isLetterOrDigit (c) ? String::charToString (c) : String (" "));
        return " " + out.trim().replace ("  ", " ").replace ("  ", " ").replace ("  ", " ") + " ";
    }

    File canonical (const File& f)
    {
        std::error_code ec;
        const auto c = std::filesystem::canonical (f.getFullPathName().toStdString(), ec);
        return ec ? f : File (String (c.string()));
    }
}

StringArray SfzSynth::categories()
{
    return trNames ("Pianos & Keys", "Organs", "Guitars", "Bass", "Strings", "Woodwinds", "Brass", "Mallets & Bells",
             "Drums & Percussion", "Synths", "Voices", "Other");
}

String SfzSynth::categoryOf (const String& name)
{
    const auto words = wordsOf (name);
    for (const auto& r : rules)
        for (const auto* w : r.words)
            if (words.contains (w)) return r.category;
    return "Other";
}

void SfzSynth::splitStyle (const String& name, String& family, String& style)
{
    family = name.trim();
    style.clear();
    const int dash = family.lastIndexOf (" - ");
    if (dash <= 0) return;
    const auto tail = family.substring (dash + 3).trim();
    const auto words = StringArray::fromTokens (wordsOf (tail), " ", "");
    bool allStyle = false;
    for (const auto& w : words)
    {
        if (w.isEmpty()) continue;
        bool known = w.containsOnly ("0123456789");      // an organ's or a harpsichord's stop: 4', 8'
        for (const auto* s : styleWords) known = known || w == s;
        if (! known) return;               // "FM Piano": a sound of its own
        allStyle = true;
    }
    if (! allStyle) return;
    style = tail;
    family = family.substring (0, dash).trim();
}

int SfzSynth::styleRank (const String& style)
{
    const auto s = style.toLowerCase();
    if (s.isEmpty()) return 0;
    if (s == "normal" || s == "sustain" || s == "sus" || s == "main") return 1;
    if (s.contains ("keyswitch") || s == "ks") return 3;     // for those who know what a keyswitch is
    return 2;
}

Array<File> SfzSynth::libraries (const File& settingsFolder)
{
    Array<File> out;
    if (settingsFolder == File()) return out;
    StringArray lines;
    lines.addLines (settingsFolder.getChildFile ("Sample libraries.txt").loadFileAsString());
    for (auto l : lines)
        if (l.trim().isNotEmpty() && File::isAbsolutePath (l.trim())) out.addIfNotAlreadyThere (File (l.trim()));
    return out;
}

bool SfzSynth::addLibrary (const File& settingsFolder, const File& folder)
{
    auto all = libraries (settingsFolder);
    if (all.contains (folder)) return true;
    all.add (folder);
    StringArray lines;
    for (const auto& f : all) lines.add (f.getFullPathName());
    return settingsFolder.createDirectory() && settingsFolder.getChildFile ("Sample libraries.txt").replaceWithText (lines.joinIntoString ("\n") + "\n");
}

void SfzSynth::removeLibrary (const File& settingsFolder, const File& folder)
{
    auto all = libraries (settingsFolder);
    all.removeAllInstancesOf (folder);
    StringArray lines;
    for (const auto& f : all) lines.add (f.getFullPathName());
    settingsFolder.getChildFile ("Sample libraries.txt").replaceWithText (lines.isEmpty() ? String() : lines.joinIntoString ("\n") + "\n");
}

File SfzSynth::unpackDownload (const File& zipFile, String& error)
{
    ZipFile zip (zipFile);
    if (zip.getNumEntries() == 0)
    {
        error = tr ("{file} could not be opened as a .zip file. Has it finished downloading?", { { "file", zipFile.getFileName() } });
        return {};
    }
    // One folder at the top (most libraries): unpacked as that folder. Loose files: into a folder of the zip's name.
    String top;
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto name = zip.getEntry (i)->filename.replaceCharacter ('\\', '/');
        const auto first = name.upToFirstOccurrenceOf ("/", false, false);
        /* An entry that climbs out of the folder (../) or starts at the root is
           not a library's: unpacking refuses it, but a top folder of ".." was
           then taken for the library -- the folder above the download. */
        if (name.startsWithChar ('/') || name == ".." || name.startsWith ("../") || name.contains ("/../") || name.endsWith ("/.."))
        {
            error = tr ("{file} holds files that would be put outside its own folder; it was not unpacked.", { { "file", zipFile.getFileName() } });
            return {};
        }
        if (! name.containsChar ('/') || (top.isNotEmpty() && first != top)) { top.clear(); break; }
        top = first;
    }
    const auto parent = zipFile.getParentDirectory();
    const auto into = top.isNotEmpty() ? parent.getChildFile (top) : parent.getChildFile (zipFile.getFileNameWithoutExtension());
    if (into.isDirectory()) return into;
    const auto r = zip.uncompressTo (top.isNotEmpty() ? parent : into, false);
    if (r.failed())
    {
        error = tr ("Could not unpack {file}: {why} (is the disk full?)", { { "file", zipFile.getFileName() }, { "why", r.getErrorMessage() } });
        return {};
    }
    return into;
}

/** A sound pack's folder installed for everyone while this user has a copy of
    their own (SoundsPacks::shadowed says the same of any pack; this file is
    also built into the plugin host, which has no SoundsPacks). The user's copy
    is the one StageRig updates, and listing both showed every instrument twice. */
static bool shadowedPack (const File& d)
{
    static const File shared ("/usr/share/stagerig/instruments");
    return d.getParentDirectory() == shared
        && File::getSpecialLocation (File::userHomeDirectory).getChildFile (".local/share/sounds/sfz").getChildFile (d.getFileName()).isDirectory();
}

std::vector<SfzSynth::Root> SfzSynth::searchRoots (const File& settingsFolder)
{
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    /* Shared folders hold several libraries, one a folder; a chosen library is one itself. */
    std::vector<Root> roots;
    for (const auto& d : { File ("/usr/share/stagerig/instruments"), File ("/usr/local/share/stagerig/instruments"),
                           File ("/usr/share/sounds/sfz"), home.getChildFile (".local/share/sounds/sfz"),
                           settingsFolder != File() ? settingsFolder.getChildFile ("Instruments") : File() })
        roots.push_back ({ d, false });
    for (const auto& d : libraries (settingsFolder)) roots.push_back ({ d, true });
    return roots;
}

Array<SfzSynth::Instrument> SfzSynth::installedInstruments (const File& settingsFolder)
{
    Array<Instrument> found;
    Array<File> seen;
    for (const auto& root : searchRoots (settingsFolder))
    {
        if (! root.dir.isDirectory()) continue;
        // A few folders deep, not the whole tree: an instrument's samples sit in folders below its .sfz.
        std::function<void (const File&, int, const String&)> look = [&] (const File& d, int depth, const String& library)
        {
            if (shadowedPack (d)) return;      // the user's own copy of this pack is the one listed
            /* SFZ files and Decent Sampler presets. A library that comes in
               both lists each instrument once, as its SFZ file. */
            auto files = d.findChildFiles (File::findFiles, false, "*.sfz;*.dspreset");
            std::stable_sort (files.begin(), files.end(), [] (const File& a, const File& b)
                              { return a.hasFileExtension ("sfz") && ! b.hasFileExtension ("sfz"); });
            StringArray here;
            for (const auto& f : files)
            {
                if (here.contains (f.getFileNameWithoutExtension(), true)) continue;
                // A preset that is all synthesizer or drawing (no samples) is not one to offer.
                if (f.hasFileExtension ("dspreset") && ! f.loadFileAsString().contains ("<sample")) continue;
                here.add (f.getFileNameWithoutExtension());
                const auto real = canonical (f);
                if (seen.contains (real)) continue;
                seen.add (real);
                Instrument i;
                i.name = f.getFileNameWithoutExtension();
                i.file = f;
                splitStyle (i.name, i.family, i.style);
                i.category = categoryOf (i.family);
                i.library = library.isNotEmpty() ? library : d.getFileName();
                i.path = f.getRelativePathFrom (root.dir);
                found.add (i);
            }
            if (depth > 0)
                for (const auto& sub : d.findChildFiles (File::findDirectories, false))
                    look (sub, depth - 1, library.isNotEmpty() ? library : sub.getFileName());
        };
        look (root.dir, 4, root.isLibrary ? root.dir.getFileName() : String());
    }
    std::sort (found.begin(), found.end(), [] (const Instrument& a, const Instrument& b)
    {
        if (const int c = a.family.compareNatural (b.family, false)) return c < 0;
        if (const int c = a.library.compareNatural (b.library, false)) return c < 0;
        if (styleRank (a.style) != styleRank (b.style)) return styleRank (a.style) < styleRank (b.style);
        return a.style.compareNatural (b.style, false) < 0;
    });
    return found;
}

String SfzSynth::placeOf (const Instrument& i)
{
    const auto path = i.path.replaceCharacter ('\\', '/');
    return path.startsWithIgnoreCase (i.library + "/") ? path : i.library + "/" + path;
}

/** How many folders two places share, counted back from the file: of two
    instruments with one name, the one in the library the sound named. */
static int foldersShared (const String& a, const String& b)
{
    auto folders = [] (const String& path) { auto parts = StringArray::fromTokens (path.replaceCharacter ('\\', '/'), "/", ""); parts.removeEmptyStrings(); if (parts.size() > 0) parts.remove (parts.size() - 1); return parts; };
    const auto x = folders (a), y = folders (b);
    int n = 0;
    while (n < x.size() && n < y.size() && x[x.size() - 1 - n].equalsIgnoreCase (y[y.size() - 1 - n])) ++n;
    return n;
}

File SfzSynth::find (const File& settingsFolder, const String& name, const String& path, String* standIn)
{
    if (standIn != nullptr) standIn->clear();
    if (path.isNotEmpty() && File::isAbsolutePath (path) && File (path).existsAsFile()) return File (path);
    if (name.isEmpty()) return {};
    const auto installed = installedInstruments (settingsFolder);
    /* By its name; and where several libraries have one of that name (a
       "Grand Piano" in each), the one whose folders are the ones `path` names:
       a shared sound says "Library/Folder/Grand Piano.sfz", and a library
       moved on this computer still ends in its own folders. */
    const Instrument* named = nullptr;
    int most = -1;
    for (const auto& i : installed)
        if (i.name.equalsIgnoreCase (name))
            if (const int n = path.isNotEmpty() ? foldersShared (path, i.file.getFullPathName()) : 0; n > most) { most = n; named = &i; }
    if (named != nullptr) return named->file;
    if (const auto* s = standInFor (name, installed))
    {
        if (standIn != nullptr) *standIn = s->name + " (" + whereOf (*s) + ")";
        return s->file;
    }
    return {};
}

namespace
{
    // "SalamanderGrandPianoV3" -> salamander grand piano v3: split where the case turns and at anything not a letter or digit
    StringArray nameWords (const String& name)
    {
        String spaced;
        juce_wchar prev = 0;
        for (const auto c : name)
        {
            if (! CharacterFunctions::isLetterOrDigit (c)) spaced << ' ';
            else
            {
                if (prev != 0 && CharacterFunctions::isLowerCase (prev) && CharacterFunctions::isUpperCase (c)) spaced << ' ';
                spaced << String::charToString (c);
            }
            prev = c;
        }
        auto words = StringArray::fromTokens (spaced.toLowerCase(), " ", "");
        words.removeEmptyStrings();
        return words;
    }
}

/* "SalamanderGrandPianoV3" is not here, but a Salamander is: the telling words
   of the wanted name (five letters or more, not a kind of sound, not a playing
   style) are looked for in each instrument's whole path below its folder --
   the pack, the library inside it, the file -- since a packaged library sits a
   folder or two down ("StageRig Pianos/Accurate-Salamander Grand Piano/Grand
   Piano.sfz"). Failing a telling word, an instrument of the same kind whose
   name shares two words or more with the wanted one ("Grand Piano" for a
   "...GrandPiano...") still stands in; one word ("piano") is too little to
   choose by, and the player is asked instead (MainComponent::openSound). */
const SfzSynth::Instrument* SfzSynth::standInFor (const String& wanted, const Array<Instrument>& installed)
{
    String wantedFamily, wantedStyle;
    splitStyle (wanted, wantedFamily, wantedStyle);
    const auto want = nameWords (wanted);
    const auto wantedKind = categoryOf (wantedFamily.replace ("_", " "));
    StringArray telling;
    for (const auto& w : want)
    {
        String family, style;
        splitStyle (w, family, style);
        if (w.length() >= 5 && categoryOf (w) == "Other" && style.isEmpty()) telling.add (w);
    }
    const Instrument* best = nullptr;
    int bestScore = 0;
    for (const auto& i : installed)
    {
        const auto where = nameWords (i.path.isNotEmpty() ? i.library + "/" + i.path : i.library + "/" + i.name);
        bool named = false;
        for (const auto& w : telling) named = named || where.contains (w);
        // A telling word names a library, not a kind of sound: "French" is not a French horn's harpsichord.
        if (named && wantedKind != "Other" && i.category != "Other" && i.category != wantedKind) named = false;
        const auto fam = nameWords (i.family);
        int shared = 0;
        for (const auto& w : fam) shared += want.contains (w) ? 1 : 0;
        if (! named && ! (shared >= 2 && i.category == wantedKind && wantedKind != "Other")) continue;
        const int score = (named ? 1000 : 0) + 100 + shared * 10 - (fam.size() - shared) * 2 - styleRank (i.style);
        if (best == nullptr || score > bestScore) { best = &i; bestScore = score; }
    }
    return best;
}

String SfzSynth::whereOf (const Instrument& i)
{
    const auto folder = i.file.getParentDirectory().getFileName();
    return folder.isEmpty() || folder == i.library ? i.library : folder + ", " + i.library;
}

std::unique_ptr<SfzSynth> SfzSynth::create (double sampleRate, int blockSize, const File& instrument, String& error)
{
    if (! instrument.existsAsFile()) { error = tr ("instrument not found: {file}", { { "file", instrument.getFullPathName() } }); return nullptr; }

    std::unique_ptr<SfzSynth> s (new SfzSynth());
    s->synth = std::make_unique<sfz::Sfizz>();
    s->maxBlock = jmax (16, blockSize);
    s->synth->setSampleRate ((float) sampleRate);
    s->synth->setSamplesPerBlock (s->maxBlock);
    s->synth->setNumVoices (128);          // a piano with the pedal down wants more than the 64 it starts with
    if (instrument.hasFileExtension ("dspreset"))
    {
        /* A Decent Sampler preset, as the SFZ that plays the same; its
           samples are found from the preset's own folder. */
        const auto sfz = DecentSampler::toSfz (instrument, error);
        if (sfz.isEmpty()) return nullptr;
        s->synth->loadSfzString (instrument.getFullPathName().toStdString(), sfz.toStdString());
    }
    else if (! s->synth->loadSfzFile (instrument.getFullPathName().toStdString()))
    {
        error = tr ("{file} could not be read as an SFZ instrument", { { "file", instrument.getFileName() } });
        return nullptr;
    }
    if (s->synth->getNumRegions() == 0)
    {
        error = tr ("{file} has no sounds in it (or its samples are missing)", { { "file", instrument.getFileName() } });
        return nullptr;
    }
    s->scratch.setSize (2, s->maxBlock);
    return s;
}

std::vector<SfzSynth::Control> SfzSynth::controls() const
{
    std::vector<Control> found;
    if (synth == nullptr) return found;
    /* The values are asked for the way sfizz's own window asks: a message to
       the engine, answered at once into `heard`. */
    struct Heard { float value = 0.0f; };
    Heard heard;
    auto client = sfz::Sfizz::createClient (&heard);
    sfz::Sfizz::setReceiveCallback (*client, [] (void* data, int, const char*, const char* sig, const sfizz_arg_t* args)
    {
        if (sig != nullptr && sig[0] == 'f' && args != nullptr) static_cast<Heard*> (data)->value = args[0].f;
    });
    for (const auto& [cc, label] : synth->getCCLabels())
    {
        if (label.empty()) continue;
        heard.value = 0.0f;
        synth->sendMessage (*client, 0, ("/cc" + std::to_string ((int) cc) + "/value").c_str(), "", nullptr);
        found.push_back ({ (int) cc, String::fromUTF8 (label.c_str()), jlimit (0.0f, 1.0f, heard.value) });
    }
    std::sort (found.begin(), found.end(), [] (const Control& a, const Control& b) { return a.cc < b.cc; });
    return found;
}

void SfzSynth::setControl (int cc, float value)
{
    if (synth != nullptr) synth->hdcc (0, cc, jlimit (0.0f, 1.0f, value));
}

void SfzSynth::waitForSamples()
{
    if (synth != nullptr) synth->enableFreeWheeling();
}

void SfzSynth::silence()
{
    if (synth != nullptr) synth->allSoundOff();
}

void SfzSynth::renderAdding (const MidiBuffer& midi, float* left, float* right, int numSamples)
{
    if (synth == nullptr || numSamples <= 0) return;

    // In pieces no longer than the synth was told a block is.
    auto event = midi.begin();
    for (int done = 0; done < numSamples;)
    {
        const int n = jmin (maxBlock, numSamples - done);
        for (auto& s : startedAt) s = -1;
        for (int i = 0; i < numLateOff; ++i) synth->noteOff (0, lateOff[i], 0);
        numLateOff = 0;
        for (; event != midi.end() && (*event).samplePosition < done + n; ++event)
        {
            const auto m = (*event).getMessage();
            const int at = jlimit (0, n - 1, (*event).samplePosition - done);
            if (m.isNoteOn())                 { synth->noteOn (at, m.getNoteNumber(), m.getVelocity()); startedAt[m.getNoteNumber()] = (int16_t) jmin (at, 32767); }
            else if (m.isNoteOff())
            {
                const int note = m.getNoteNumber();
                if (startedAt[note] < 0 || at > startedAt[note])   synth->noteOff (at, note, m.getVelocity());
                else if (startedAt[note] + 1 < n)                   synth->noteOff (startedAt[note] + 1, note, m.getVelocity());
                else if (numLateOff < 128)                          lateOff[numLateOff++] = (uint8_t) note;
            }
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { synth->allSoundOff(); numLateOff = 0; }
            else if (m.isController())        synth->cc (at, m.getControllerNumber(), m.getControllerValue());
            else if (m.isPitchWheel())        synth->pitchWheel (at, m.getPitchWheelValue() - 8192);
            else if (m.isChannelPressure())   synth->channelAftertouch (at, m.getChannelPressureValue());
            else if (m.isAftertouch())        synth->polyAftertouch (at, m.getNoteNumber(), m.getAfterTouchValue());
        }
        float* out[2] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
        synth->renderBlock (out, (size_t) n);
        FloatVectorOperations::add (left + done,  out[0], n);
        FloatVectorOperations::add (right + done, out[1], n);
        done += n;
    }
}

} // namespace perf

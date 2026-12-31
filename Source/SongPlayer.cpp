#include "SongPlayer.h"
#include "I18n.h"
#include "Stretch.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <juce_audio_basics/juce_audio_basics.h>

using namespace juce;

namespace perf
{

SongPlayer::SongPlayer (AudioFormatManager& f, const File& folder, const SongDef& song, double sr, int bs)
    : formats (f), sampleRate (sr > 0.0 ? sr : 48000.0), blockSize (jmax (16, bs))
{
    /* Played at the song's tempo when the files' own is known and differs;
       moved with the song's transpose when asked. Both are baked into the
       loaded track, so a change re-arms the song. */
    if (song.trackBpm > 0.0 && song.tempoBpm > 0.0 && std::abs (song.trackBpm - song.tempoBpm) > 0.005)
        timeScale = jlimit (0.25, 4.0, song.trackBpm / song.tempoBpm);
    if (song.transposeTrack) pitchSemitones = jlimit (-24, 24, song.transpose);
    for (int i = 0; i < (int) song.stems.size(); ++i)
    {
        const auto& def = song.stems[(size_t) i];
        auto stem = std::make_unique<Stem>();
        stem->defIndex = i;
        stem->file = folder.getChildFile (def.file);
        stem->output.store (jmax (0, def.output));
        stem->gain.store (Decibels::decibelsToGain (def.gainDb, -60.0f));
        stem->midi = def.isMidi();
        stem->shift = def.followsKey ? pitchSemitones : 0;
        stems.push_back (std::move (stem));
    }
    numStemDefs = (int) stems.size();
    setClick (song.click, song.beatsPerBar, song.firstBeat);
    jumpAt.store ((int) song.jumpAt);
    startSeconds = jmax (0.0, song.startSeconds);
    startSamples.store ((int64) (startSeconds * sampleRate * timeScale));
    cuedPosition.store (startSamples.load());
    position.store (startSamples.load());
    fadeLength = jmax (1, (int) (0.03 * sampleRate));
    scratch.setSize (2, blockSize, false, true, true);
    setMarkers (song.markers);
    currentSection.store (sectionAt (startSamples.load()));      // the section the start point is in, shown while idle
    startLoading();
}

SongPlayer::~SongPlayer()
{
    stopLoading();
}

String SongPlayer::getProblems() const
{
    return ready.load() ? problems.joinIntoString ("; ") : String();
}

//==============================================================================
void SongPlayer::startLoading()
{
    stopLoading();
    ready.store (false);
    loadProgress.store (0.0f);
    loaderStop.store (false);
    loader = std::thread ([this] { load(); });
}

void SongPlayer::stopLoading()
{
    loaderStop.store (true);
    if (loader.joinable()) loader.join();
}

void SongPlayer::load()
{
    problems.clear();
    int64 longest = 0;
    for (size_t i = 0; i < stems.size() && ! loaderStop.load(); ++i)
    {
        auto& s = *stems[i];
        if (s.midi ? loadMidiStem (s) : loadStem (s))
            longest = jmax (longest, s.midi ? s.midiLength : (int64) s.left.size());
        loadProgress.store ((float) (i + 1) / (float) stems.size());
    }
    if (loaderStop.load()) return;
    // A metronome with no files runs for an hour, or until it is stopped.
    lengthSamples = stems.empty() ? (int64) (3600.0 * sampleRate) : longest;
    if (stems.empty()) loadProgress.store (1.0f);

    /* Where the song starts: the first sound in any of its files, a little
       before it so no attack is clipped. Play from the top begins there
       unless the song has a start point of its own or a cue was asked for. */
    int64 first = -1;
    for (auto& st : stems)
        if (st->midi ? ! st->events.empty() : ! st->left.empty())
            first = first < 0 ? st->firstSound : jmin (first, st->firstSound);
    leadIn.store (jmax ((int64) 0, first - (int64) (0.01 * sampleRate)));
    if (! cuedByUser.load() && startSamples.load() == 0)
    {
        cuedPosition.store (leadIn.load());
        position.store (leadIn.load());
        currentSection.store (sectionAt (leadIn.load()));
    }
    ready.store (true);
}

void SongPlayer::setStart (double seconds)
{
    startSeconds = jmax (0.0, seconds);
    startSamples.store ((int64) (startSeconds * sampleRate * timeScale));
    if (getState() == State::idle && ! cuedByUser.load())
    {
        cuedPosition.store (home());
        position.store (home());
        currentSection.store (sectionAt (home()));
    }
}

void SongPlayer::setClick (bool on, int beatsPerBar, double firstBeatSeconds)
{
    clickOn.store (on);
    clickBeatsPerBar.store (jlimit (1, 16, beatsPerBar));
    firstBeat.store (jmax (0.0, firstBeatSeconds));
}

bool SongPlayer::loadStem (Stem& s)
{
    std::unique_ptr<AudioFormatReader> reader (s.file.existsAsFile() ? formats.createReaderFor (s.file) : nullptr);
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
    {
        problems.add (s.file.getFileName() + ": " + (s.file.existsAsFile() ? tr ("not an audio file StageRig can read") : tr ("file missing")));
        s.left.clear(); s.right.clear();
        return false;
    }

    const double ratio = reader->sampleRate / sampleRate;           // input samples per output sample
    const int64 outLength = (int64) std::ceil ((double) reader->lengthInSamples / ratio);
    s.left.assign ((size_t) outLength, 0);
    s.right.assign ((size_t) outLength, 0);

    /* Read in chunks and resample as we go, so a long stem never sits in
       memory as floats at the file's rate as well. */
    constexpr int chunk = 65536;
    AudioBuffer<float> in (2, chunk + 8);
    std::vector<float> outL ((size_t) ((double) chunk / ratio + 16.0)), outR (outL.size());
    LagrangeInterpolator interpL, interpR;
    int64 readPos = 0, written = 0;
    int carried = 0;                                                  // input samples left over from the last chunk

    auto store = [&s, &written, outLength] (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n && written < outLength; ++i, ++written)
        {
            s.left [(size_t) written] = (int16_t) jlimit (-32767.0f, 32767.0f, l[i] * 32767.0f);
            s.right[(size_t) written] = (int16_t) jlimit (-32767.0f, 32767.0f, r[i] * 32767.0f);
        }
    };

    while (readPos < reader->lengthInSamples && ! loaderStop.load())
    {
        const int want = (int) jmin ((int64) (chunk - carried), reader->lengthInSamples - readPos);
        // A mono file fills both sides.
        reader->read (&in, carried, want, readPos, true, true);
        readPos += want;
        const int available = carried + want;
        const bool last = readPos >= reader->lengthInSamples;

        if (std::abs (ratio - 1.0) < 1e-9)
        {
            store (in.getReadPointer (0), in.getReadPointer (1), available);
            carried = 0;
            continue;
        }

        // Keep a few input samples back for the interpolator, except at the very end.
        const int usable = last ? available : jmax (0, available - 8);
        const int outCount = jmin ((int) outL.size(), (int) ((double) usable / ratio));
        if (outCount <= 0) { carried = available; continue; }
        const int used = interpL.process (ratio, in.getReadPointer (0), outL.data(), outCount);
        interpR.process (ratio, in.getReadPointer (1), outR.data(), outCount);
        store (outL.data(), outR.data(), outCount);

        carried = jmax (0, available - used);
        if (carried > 0)
            for (int c = 0; c < 2; ++c)
                std::memmove (in.getWritePointer (c), in.getReadPointer (c) + used, (size_t) carried * sizeof (float));
    }
    s.left.resize ((size_t) written);
    s.right.resize ((size_t) written);
    if (std::abs (timeScale - 1.0) > 1e-6 || s.shift != 0)
        stretchAndShift (s.left, s.right, timeScale, s.shift, sampleRate, [this] { return loaderStop.load(); });

    // The first sample above -45 dBFS on either side: the head of the file up to there is silence.
    s.firstSound = (int64) s.left.size();
    for (size_t i = 0; i < s.left.size(); ++i)
        if (std::abs ((int) s.left[i]) >= 184 || std::abs ((int) s.right[i]) >= 184) { s.firstSound = (int64) i; break; }
    return ! loaderStop.load();
}

bool SongPlayer::loadMidiStem (Stem& s)
{
    MidiFile mf;
    FileInputStream in (s.file);
    if (! s.file.existsAsFile() || ! in.openedOk() || ! mf.readFrom (in))
    {
        problems.add (s.file.getFileName() + ": " + (s.file.existsAsFile() ? tr ("not a MIDI file StageRig can read") : tr ("file missing")));
        s.events.clear();
        return false;
    }
    // Times in seconds by the file's own tempo map, then device samples.
    mf.convertTimestampTicksToSeconds();

    std::vector<Stem::Event> events;
    for (int t = 0; t < mf.getNumTracks(); ++t)
        if (auto* track = mf.getTrack (t))
            for (const auto* e : *track)
            {
                const auto& m = e->message;
                /* Channel messages only: no sysex, no meta. Program changes
                   are kept for the GM player -- they are how the file says
                   which instrument plays -- and dropped on the way to your
                   own sounds, in the engine). */
                if (! (m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isAftertouch()
                       || m.isChannelPressure() || m.isProgramChange()))
                    continue;
                Stem::Event ev {};
                ev.at = (int64) (m.getTimeStamp() * sampleRate * timeScale);
                ev.size = (uint8_t) jmin (3, m.getRawDataSize());
                std::memcpy (ev.data, m.getRawData(), ev.size);
                if (s.shift != 0 && m.isNoteOnOrOff() && m.getChannel() != 10)      // the drums stay where they are
                {
                    const int note = m.getNoteNumber() + s.shift;
                    if (note < 0 || note > 127) continue;
                    ev.data[1] = (uint8_t) note;
                }
                events.push_back (ev);
            }
    std::stable_sort (events.begin(), events.end(), [] (const Stem::Event& a, const Stem::Event& b) { return a.at < b.at; });
    s.midiLength = events.empty() ? 0 : events.back().at + 1;
    s.firstSound = s.midiLength;
    for (const auto& ev : events)
        if (ev.size == 3 && (ev.data[0] & 0xf0) == 0x90 && ev.data[2] > 0) { s.firstSound = ev.at; break; }
    s.events = std::move (events);

    return true;
}

void SongPlayer::midiForRun (Stem& s, MidiBuffer& out, int64 from, int count, int at)
{
    // The first event at or after `from`; the list is in order.
    auto it = std::lower_bound (s.events.begin(), s.events.end(), from,
                                [] (const Stem::Event& e, int64 t) { return e.at < t; });
    for (; it != s.events.end() && it->at < from + count; ++it)
    {
        out.addEvent (it->data, it->size, at + (int) (it->at - from));
        s.notesSounding = true;
    }
}

void SongPlayer::allNotesOff (MidiBuffer& out, int at)
{
    for (int ch = 1; ch <= 16; ++ch)
    {
        out.addEvent (MidiMessage::allNotesOff (ch), at);
        out.addEvent (MidiMessage::controllerEvent (ch, 64, 0), at);     // a sustain held in the file must not ring on
    }
}

void SongPlayer::chase (const Stem& s, MidiBuffer& out, int64 from, int at)
{
    /* Whatever the file set before `from`, latest wins, sent again: playing
       from a section in the middle must sound as it does when the song gets
       there from the top. Only what the file actually set -- no defaults,
       which would reach instruments that were never told otherwise. */
    constexpr int ccs[] = { 0, 32, 1, 7, 10, 11, 91, 93 };
    int program[16], bend[16], cc[16][8];
    for (int c = 0; c < 16; ++c) { program[c] = -1; bend[c] = -1; for (auto& v : cc[c]) v = -1; }
    for (const auto& e : s.events)
    {
        if (e.at >= from) break;
        const int status = e.data[0] & 0xf0, c = e.data[0] & 0x0f;
        if (status == 0xc0) program[c] = e.data[1];
        else if (status == 0xe0) bend[c] = e.data[1] | (e.data[2] << 7);
        else if (status == 0xb0)
            for (int k = 0; k < 8; ++k)
                if (ccs[k] == e.data[1]) cc[c][k] = e.data[2];
    }
    for (int c = 0; c < 16; ++c)
    {
        for (int k = 0; k < 2; ++k) if (cc[c][k] >= 0) out.addEvent (MidiMessage::controllerEvent (c + 1, ccs[k], cc[c][k]), at);
        if (program[c] >= 0) out.addEvent (MidiMessage::programChange (c + 1, program[c]), at);
        for (int k = 2; k < 8; ++k) if (cc[c][k] >= 0) out.addEvent (MidiMessage::controllerEvent (c + 1, ccs[k], cc[c][k]), at);
        if (bend[c] >= 0) out.addEvent (MidiMessage::pitchWheel (c + 1, bend[c]), at);
    }
}

//==============================================================================
void SongPlayer::prepare (double sr, int bs)
{
    const double newRate = sr > 0.0 ? sr : 48000.0;
    const bool rateChanged = std::abs (newRate - sampleRate) > 0.5;
    blockSize = jmax (16, bs);
    scratch.setSize (2, blockSize, false, true, true);
    if (! rateChanged) return;

    // A new rate: everything is stopped and loaded again at it.
    state.store ((int) State::idle);
    sampleRate = newRate;
    fadeLength = jmax (1, (int) (0.03 * sampleRate));
    for (int i = 0; i < numSections; ++i)
        sectionStart[i] = (int64) (sectionSeconds[i] * sampleRate * timeScale);
    startSamples.store ((int64) (startSeconds * sampleRate * timeScale));
    cuedByUser.store (false);
    cuedPosition.store (startSamples.load());
    position.store (startSamples.load());
    startLoading();
}

void SongPlayer::setMarkers (const std::vector<MarkerDef>& markers)
{
    std::vector<int> order ((size_t) markers.size());
    for (int i = 0; i < (int) markers.size(); ++i) order[(size_t) i] = i;
    std::sort (order.begin(), order.end(), [&markers] (int a, int b) { return markers[(size_t) a].seconds < markers[(size_t) b].seconds; });

    /* Whatever comes before the first marker is a section of its own -- the
       intro -- unless the first marker is at the very top. */
    int n = 0;
    if (order.empty() || markers[(size_t) order.front()].seconds > 0.001)
    {
        sectionSeconds[0] = 0.0;
        sectionName[0] = order.empty() ? "Song" : "Start";
        sectionVamp[0] = false;
        sectionMarker[0] = -1;
        n = 1;
    }
    for (int idx : order)
    {
        if (n >= kMaxSections) break;
        const auto& m = markers[(size_t) idx];
        sectionSeconds[n] = jmax (0.0, m.seconds);
        sectionName[n] = m.name.isNotEmpty() ? m.name : tr ("Part {n}", { { "n", String (n + 1) } });
        sectionVamp[n] = m.vamp;
        sectionMarker[n] = idx;
        ++n;
    }
    for (int i = 0; i < n; ++i)
        sectionStart[i] = (int64) (sectionSeconds[i] * sampleRate * timeScale);
    numSections = n;
    if (queuedSection.load() >= numSections) queuedSection.store (-1);
    if (currentSection.load() >= numSections) currentSection.store (0);
}

String SongPlayer::getSectionName (int i) const     { return i >= 0 && i < numSections ? sectionName[i] : String(); }
int SongPlayer::getSectionMarker (int i) const      { return i >= 0 && i < numSections ? sectionMarker[i] : -1; }
double SongPlayer::getSectionStart (int i) const    { return i >= 0 && i < numSections ? sectionSeconds[i] : 0.0; }
bool SongPlayer::isSectionVamp (int i) const        { return i >= 0 && i < numSections && sectionVamp[i]; }

int SongPlayer::sectionAt (int64 pos) const
{
    int s = 0;
    for (int i = 0; i < numSections; ++i)
        if (sectionStart[i] <= pos) s = i;
    return s;
}

int64 SongPlayer::nextGridLine (int64 pos, bool bar) const
{
    const int64 fb = (int64) (firstBeat.load (std::memory_order_relaxed) * sampleRate * timeScale);
    const int64 unit = jmax ((int64) 1, beatSamples * (bar ? (int64) jmax (1, clickBeatsPerBar.load (std::memory_order_relaxed)) : 1));
    const int64 rel = pos - fb;
    int64 k = rel / unit;
    if (rel < 0 && k * unit != rel) --k;                // floor, before the first beat
    return fb + (k + 1) * unit;                         // strictly after pos
}

int64 SongPlayer::sectionEnd (int s) const
{
    return s + 1 < numSections ? jmin (sectionStart[s + 1], lengthSamples) : lengthSamples;
}

//==============================================================================
void SongPlayer::start (int beats, double beatSeconds, int output, int64 delaySamples)
{
    if (getState() != State::idle) return;
    pendingDelay.store (jmax ((int64) -1, delaySamples));         // -1: hold until releaseStart()
    startDelay = -1;
    pendingCountInBeats.store (jmax (0, beats));
    pendingBeatSeconds.store (jmax (0.05, beatSeconds));
    countInOutput.store (jmax (0, output));
    position.store (cuedPosition.load());
    currentSection.store (sectionAt (cuedPosition.load()));
    vampHold.store (isSectionVamp (currentSection.load()));
    vamping.store (false);
    queuedSection.store (-1);
    fadeRemaining = 0;
    state.store ((int) State::waiting);            // the audio thread begins the count-in once loading is done
}

void SongPlayer::stop()
{
    int expected = (int) State::playing;
    if (! state.compare_exchange_strong (expected, (int) State::stopping))
    {
        expected = (int) State::countIn;
        if (! state.compare_exchange_strong (expected, (int) State::idle))
        {
            expected = (int) State::waiting;
            state.compare_exchange_strong (expected, (int) State::idle);
        }
    }
    cuedPosition.store (home());
    cuedByUser.store (false);
    queuedSection.store (-1);
    vamping.store (false);
}

void SongPlayer::queueSection (int index)
{
    if (index < 0 || index >= numSections) { queuedSection.store (-1); return; }
    if (getState() == State::idle)
    {
        // Stopped: this is where Play will start.
        cuedByUser.store (true);
        cuedPosition.store (sectionStart[index]);
        position.store (sectionStart[index]);
        currentSection.store (index);
        queuedSection.store (-1);
        return;
    }
    queuedSection.store (index);
}

void SongPlayer::cue (double seconds)
{
    if (getState() != State::idle) return;
    // Before loading has finished the length is not known yet: the cue is taken as it is.
    const auto wanted = jmax ((int64) 0, (int64) (seconds * sampleRate * timeScale));
    const auto p = ready.load() ? jmin (wanted, lengthSamples) : wanted;
    cuedByUser.store (true);
    cuedPosition.store (p);
    position.store (p);
    currentSection.store (sectionAt (p));
}

void SongPlayer::advance()
{
    if (vamping.load() && vampHold.load() && getJumpAt() == SongDef::JumpAt::endOfPart) { releaseVamp(); return; }
    const int q = queuedSection.load();
    const int next = (q >= 0 ? q : currentSection.load()) + 1;
    if (next < numSections) queueSection (next);
}

void SongPlayer::setStemMix (int stemIndex, int output, float gainDb)
{
    for (auto& s : stems)
        if (s->defIndex == stemIndex)
        {
            s->output.store (jmax (0, output));
            s->gain.store (Decibels::decibelsToGain (gainDb, -60.0f));
        }
}

//==============================================================================
float SongPlayer::clickSample (int64 inBeat, bool accent) const
{
    /* A short sine blip on every beat, higher on the first of the bar: the
       sound of a drummer's sticks, enough to count by on a monitor mix. */
    const int64 clickLen = (int64) (0.03 * sampleRate);
    if (inBeat < 0 || inBeat >= clickLen) return 0.0f;
    const double freq = accent ? 1600.0 : 1000.0;
    const float env = 1.0f - (float) inBeat / (float) clickLen;
    return 0.5f * clickGain.load (std::memory_order_relaxed) * env * (float) std::sin (MathConstants<double>::twoPi * freq * (double) inBeat / sampleRate);
}

void SongPlayer::addCountInClicks (float* l, float* r, int n, float gain)
{
    for (int i = 0; i < n; ++i)
    {
        const int64 t = countInDone + i;
        const int64 beat = t / beatSamples;
        if (beat >= countInTotalBeats) continue;
        const float v = gain * clickSample (t % beatSamples, beat == 0);
        if (l != nullptr) l[i] += v;
        if (r != nullptr) r[i] += v;
    }
}

void SongPlayer::addClickRun (float* l, float* r, int at, int64 from, int count, float gain)
{
    /* The click through the song: a beat every `beatSamples` from the first
       beat, accented every bar. Follows the position, so a vamp or a jump
       keeps it on the music's own grid. */
    const int64 fb = (int64) (firstBeat.load (std::memory_order_relaxed) * sampleRate * timeScale);
    const int bpb = jmax (1, clickBeatsPerBar.load (std::memory_order_relaxed));
    const int64 clickLen = (int64) (0.03 * sampleRate);
    for (int i = 0; i < count; ++i)
    {
        const int64 rel = from + i - fb;
        int64 k = rel / beatSamples;
        if (rel < 0 && k * beatSamples != rel) --k;                 // floor, for a beat before the first
        const int64 inBeat = rel - k * beatSamples;
        if (inBeat >= clickLen) { i += (int) jmin ((int64) (count - i - 1), beatSamples - inBeat - 1); continue; }
        const float v = gain * clickSample (inBeat, ((k % bpb) + bpb) % bpb == 0);
        if (l != nullptr) l[at + i] += v;
        if (r != nullptr) r[at + i] += v;
    }
}

SongPlayer::Happened SongPlayer::render (float* (*outputs)[2], int numOutputs, MidiBuffer* trackMidi, int n, float* click)
{
    auto st = getState();
    if (st == State::idle) return Happened::nothing;
    if (stems.empty() && ! clickOn.load (std::memory_order_relaxed))
    {
        // A metronome whose click was turned off has nothing left to play: it stops, cleanly, rather than sit "playing" for good.
        state.store ((int) State::idle);
        position.store (home());
        cuedPosition.store (home());
        cuedByUser.store (false);
        currentSection.store (0);
        return Happened::stopped;
    }
    if (n > scratch.getNumSamples()) return Happened::nothing;    // larger than prepared: never allocate here

    Happened happened = Happened::nothing;

    if (st == State::waiting)
    {
        if (! ready.load()) return Happened::nothing;
        // Asked to start on a shared bar line: wait for it, in whole blocks. -1 = not yet told how long: hold.
        if (startDelay < 0)
        {
            if (pendingDelay.load() < 0) return Happened::nothing;
            startDelay = pendingDelay.exchange (0);
        }
        if (startDelay > 0) { startDelay -= n; return Happened::nothing; }
        countInTotalBeats = pendingCountInBeats.load();
        beatSamples = jmax ((int64) 1, (int64) (pendingBeatSeconds.load() * sampleRate));
        /* The count-in leads into the music's own beat: its last click is one
           beat before the first beat at or after the cue, so when the first
           beat sits a little way into the file (a lead-in, a breath) the
           files start that little way before the count-in's grid ends. */
        int64 phase = 0;
        if (countInTotalBeats > 0)
        {
            const int64 fb = (int64) (firstBeat.load() * sampleRate * timeScale);
            const int64 rel = position.load() - fb;
            int64 k = rel / beatSamples;
            if (rel < 0 && k * beatSamples != rel) --k;
            phase = (k * beatSamples + beatSamples - rel) % beatSamples;     // to the next grid beat, in [0, beat)
        }
        countInRemaining = countInTotalBeats > 0 ? (int64) countInTotalBeats * beatSamples - phase : 0;
        countInDone = 0;
        lastRunEnd = -1;
        for (auto& stem : stems) stem->needsChase = true;      // the instruments are told where the file is
        if (countInRemaining > 0) { state.store ((int) State::countIn); st = State::countIn; }
        else                      { state.store ((int) State::playing); st = State::playing; happened = Happened::stemsStarted; }
    }

    int offset = 0;
    if (st == State::countIn)
    {
        const int now = (int) jmin ((int64) n, countInRemaining);
        const int clickOut = countInOutput.load();
        if (click != nullptr) addCountInClicks (click, nullptr, now);
        else if (clickOut >= 0 && clickOut < numOutputs)
            addCountInClicks (outputs[clickOut][0], outputs[clickOut][1], now);
        for (int m = 0; click == nullptr && m < numOutputs && m < maxClickOutputs; ++m)      // and in each monitor mix that asks for it
            if (const float g = clickTo[m].load (std::memory_order_relaxed); g > 0.0f && m != clickOut)
                addCountInClicks (outputs[m][0], outputs[m][1], now, g);
        countInDone += now;
        countInRemaining -= now;
        offset = now;
        if (countInRemaining > 0) return Happened::nothing;
        state.store ((int) State::playing);
        st = State::playing;
        happened = Happened::stemsStarted;
    }

    const int len = n - offset;
    if (len <= 0) return happened;

    /* Where each part of this block comes from. Usually one run; a section
       boundary inside the block -- a vamp going round, a queued jump, the
       end -- splits it, and each part reads from its own place. */
    struct Run { int at; int64 from; int count; };
    Run runs[16];
    int numRuns = 0;
    bool ended = false;
    int64 pos = position.load();
    int done = 0;
    while (done < len && numRuns < 16)
    {
        const int sec = sectionAt (pos);
        int64 end = sectionEnd (sec);
        /* A part asked for lands at the end of this one, or sooner on the
           song's next bar or beat line when the song says so. Reaching that
           line with nothing queued just plays on. */
        bool atLine = false;
        if (const auto j = getJumpAt(); j != SongDef::JumpAt::endOfPart && queuedSection.load() >= 0)
            if (const int64 line = nextGridLine (pos, j == SongDef::JumpAt::nextBar); line < end) { end = line; atLine = true; }
        const int count = (int) jmin ((int64) (len - done), jmax ((int64) 0, end - pos));
        if (count > 0) { runs[numRuns++] = { offset + done, pos, count }; done += count; pos += count; }
        if (pos < end) break;

        // At the end of section `sec` (or a bar or beat line): a queued section, a vamp going round, the next section, or the end.
        if (atLine && queuedSection.load() < 0) continue;      // the queue was cancelled meanwhile: play on
        if (const int q = queuedSection.exchange (-1); q >= 0)
        {
            pos = sectionStart[q];
            vampHold.store (sectionVamp[q]);
        }
        else if (sectionVamp[sec] && vampHold.load())
        {
            pos = sectionStart[sec];
        }
        else if (end >= lengthSamples)
        {
            ended = true;
            break;
        }
        else
        {
            vampHold.store (sectionVamp[sectionAt (pos)]);
        }
        if (count == 0 && sectionEnd (sectionAt (pos)) <= pos) { ended = true; break; }   // nothing left to play
    }
    position.store (pos);
    const int sec = sectionAt (pos);
    currentSection.store (sec);
    vamping.store (sectionVamp[sec] && vampHold.load());

    // Fading out: a short ramp, so a stop never clicks.
    float startGain = 1.0f, endGain = 1.0f;
    if (st == State::stopping)
    {
        if (fadeRemaining <= 0) fadeRemaining = fadeLength;
        const int step = jmin (len, fadeRemaining);
        startGain = (float) fadeRemaining / (float) fadeLength;
        endGain = (float) (fadeRemaining - step) / (float) fadeLength;
        fadeRemaining -= step;
    }

    for (auto& s : stems)
    {
        if (s->midi)
        {
            if (trackMidi == nullptr) continue;
            auto& out = *trackMidi;
            for (int r = 0; r < numRuns; ++r)
            {
                /* A run that does not follow on from the one before -- a vamp
                   going round, a jump -- starts with every note let go, or a
                   note held across the seam would hang; the instruments are
                   then caught up on what the file had set by the new place. */
                const bool seam = r > 0 || (lastRunEnd >= 0 && runs[0].from != lastRunEnd);
                if (seam && s->notesSounding) { allNotesOff (out, runs[r].at); s->notesSounding = false; }
                if (seam || s->needsChase) { chase (*s, out, runs[r].from, runs[r].at); s->needsChase = false; }
                if (st != State::stopping)
                    midiForRun (*s, out, runs[r].from, runs[r].count, runs[r].at);
            }
            if ((st == State::stopping || ended) && s->notesSounding) { allNotesOff (out, n - 1); s->notesSounding = false; }
            continue;
        }

        const int o = s->output.load (std::memory_order_relaxed);
        if (o < 0 || o >= numOutputs || s->left.empty()) continue;
        const float gTo = s->gain.load (std::memory_order_relaxed) / 32767.0f, gFrom = s->gainWas < 0.0f ? gTo : s->gainWas;
        s->gainWas = gTo;
        const float a = gFrom * startGain, b = gTo * endGain;
        const int64 stemLen = (int64) s->left.size();

        scratch.clear (0, n);
        for (int r = 0; r < numRuns; ++r)
        {
            const auto& run = runs[r];
            auto* l = scratch.getWritePointer (0) + run.at;
            auto* rr = scratch.getWritePointer (1) + run.at;
            const int count = (int) jmax ((int64) 0, jmin ((int64) run.count, stemLen - run.from));
            for (int i = 0; i < count; ++i)
            {
                l[i]  = (float) s->left [(size_t) (run.from + i)];
                rr[i] = (float) s->right[(size_t) (run.from + i)];
            }
        }
        for (int c = 0; c < 2; ++c)
            if (auto* dest = outputs[o][c])
            {
                const float* src = scratch.getReadPointer (c);
                if (a == b)
                    FloatVectorOperations::addWithMultiply (dest + offset, src + offset, a, len);
                else
                    for (int i = 0; i < len; ++i)
                        dest[offset + i] += src[offset + i] * (a + (b - a) * (float) i / (float) len);
            }
    }

    if (clickOn.load (std::memory_order_relaxed) && st != State::stopping)
    {
        const int o = countInOutput.load();
        if (click != nullptr)
            for (int r = 0; r < numRuns; ++r)
                addClickRun (click, nullptr, runs[r].at, runs[r].from, runs[r].count);
        else if (o >= 0 && o < numOutputs)
            for (int r = 0; r < numRuns; ++r)
                addClickRun (outputs[o][0], outputs[o][1], runs[r].at, runs[r].from, runs[r].count);
        for (int m = 0; click == nullptr && m < numOutputs && m < maxClickOutputs; ++m)      // and in each monitor mix that asks for it
            if (const float g = clickTo[m].load (std::memory_order_relaxed); g > 0.0f && m != o)
                for (int r = 0; r < numRuns; ++r)
                    addClickRun (outputs[m][0], outputs[m][1], runs[r].at, runs[r].from, runs[r].count, g);
    }

    if (numRuns > 0) lastRunEnd = runs[numRuns - 1].from + runs[numRuns - 1].count;

    if (st == State::stopping && fadeRemaining <= 0)
    {
        state.store ((int) State::idle);
        position.store (home());
        currentSection.store (0);
        return Happened::stopped;
    }
    if (ended)
    {
        state.store ((int) State::idle);
        position.store (home());
        cuedPosition.store (home());
        cuedByUser.store (false);
        currentSection.store (0);
        vamping.store (false);
        return Happened::ended;
    }
    return happened;
}

} // namespace perf

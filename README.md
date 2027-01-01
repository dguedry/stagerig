# StageRig

**A live-performance plugin host for Linux -- for keyboards and for audio.**
Point your keyboards at it and it plays instruments; plug a microphone, a
guitar or a hardware synth into your audio interface and it runs them through
effects. Build a sound for each one your show needs, and change sounds from
the keyboard or a footswitch while you play -- or from a tablet on a music
stand, with no app to install.

And not just the sounds: any plugin you have loaded can be opened and **fully
operated** from that tablet, laptop or phone -- its own interface, mirrored,
with every knob, drawbar and menu live under your finger. Pull a drawbar on the
tablet and the organ on stage moves.

**Why Linux?** A computer on a stage should do one job. With
[StageRig OS](https://github.com/dguedry/stagerig-os) nothing else wants the
machine during a show: no updates, no pop-ups, no sleep. You get a kernel that
answers on time, and latency down to 1.3 ms, even with Windows plugins brought
over by [VST Environment](https://github.com/dguedry/vstenv). Every plugin
runs on its own, so one that fails doesn't stop the show. And it's free and
open source, with no licence, no dongle and no account.

<p align="center">
  <img src="docs/images/stagerig.png" alt="StageRig: songs and a wedding set list with tempos, two keyboards (the upper one with a pad controller added), a program list grouped by kind, and a Piano &amp; Pad sound: Kontakt 8 (a Windows plugin) playing a grand piano, with a Windows synth pad layered from C3 up, 9 dB down" width="900">
</p>

<p align="center">
  <a href="https://youtu.be/sNTdsIjQmZ0"><img src="docs/images/getting-started-video.jpg" alt="StageRig, the basics: a 7-minute video on YouTube" width="640"></a><br>
  <b>New here?</b> <a href="https://youtu.be/sNTdsIjQmZ0">Watch the basics in 7 minutes</a>: a first sound, layers, knobs and pedals, a guitar and its effects, the mixer, songs and set lists.<br>
  <b>Then:</b> <a href="https://youtu.be/382Ot36g-9M">Guitar and Vocals</a>: the tuner, input effects, a shared reverb and a mixer.<br>
  <b>More, in order:</b> <a href="https://youtu.be/vR5yD0FFda8">Songs Deep Dive</a> · <a href="https://youtu.be/IduFAPcfQls">Program Changes: a Sound, the Part, or the Song</a> · <a href="https://youtu.be/2Etb9X7BH9E">More Inputs, Footswitches, Knobs and MIDI Out</a> · <a href="https://youtu.be/utrDvdshOQQ">Mix the Whole Band</a> · <a href="https://youtu.be/C7c99W8Hcuc">StageRig on a Tablet</a> · <a href="https://youtu.be/4nIGup4UY14">A Chart for Every Player</a> · <a href="https://youtu.be/uqAeEp8-8nw">Backing Tracks and Vamps</a> · <a href="https://youtu.be/_MVvn1iuYhE">Play a Song in Another Key Tonight</a> · <a href="https://youtu.be/pmDhu2iIB2w">Your Own Effects Rack</a> · <a href="https://youtu.be/ZuyXexgpQEY">One Kontakt, Many Sounds</a> · <a href="https://youtu.be/poY9cXuzvSQ">Velocity Curves</a> · <a href="https://www.youtube.com/playlist?list=PLOYzvuJDQU0g">all of them in one list</a>
</p>

A live host is the program a player uses on stage to change sounds from song
to song; it is not a DAW. StageRig can record the show as you play, but there
is no editing or mixing afterwards. Linux has good DAWs and plugin hosts, but I could not find a live host for it, so I wrote one. It hosts **VST3**,
**CLAP**, **LV2** and **LADSPA** plugins natively, Windows VST3s and CLAPs
bridged with [yabridge](https://github.com/robbert-vdh/yabridge) work like any
other plugin, and it plays sampled instruments itself.

- **MIDI inputs and audio inputs, side by side.** An input is a keyboard (a
  MIDI device and channel) or an audio source (one or two of the interface's
  input channels). Each has its own 128 sounds, selected by MIDI Program
  Change while you play: Upper and Lower manuals change independently, and a
  vocal mic or a guitar steps through its effects from a footswitch the
  same way. Group sounds by kind -- organs, strings, brass -- to find things
  quickly.
- **Keyboards play instruments**, with splits and layers: per-instrument key range,
  velocity range, velocity curve (a bar, or drawn by points: `0,0;60,60;100,85;127,100`), transpose, gain and pan, and the MIDI
  channels each instrument takes notes from, so one sound can sort a
  multi-channel keyboard or a MIDI file into its parts.
- **One Kontakt, many sounds.** A shared instrument is a plugin loaded once
  for the whole setup, with an instrument on each channel: every sound plays
  the channel it wants, so ten sounds with the same piano hold one copy of it
  in memory, and changing between them loads nothing. Any plugin that plays
  different sounds on different MIDI channels works this way: Kontakt,
  SampleTank, a General MIDI player. Separate copies still work as before.
- **Find a plugin, and what other players think of it.** **Find a plugin...**
  searches every instrument by name as you type. A star makes one a favorite,
  and favorites head the Add menus. **Rate...** gives a plugin one to five
  stars for other players. **Best rated** sorts by the ratings given in
  StageRig and VST Environment, and the Add menus show them too ("4.3/5").
  Which Windows plugins work on Linux, plugin by plugin, is on
  [stagerig.org/works.html](https://stagerig.org/works.html).
- **Effects that stay put.** Each input can have its own effects that no
  program change touches -- a gate before a guitar's amp, a compressor on a
  vocal mic, a rotary speaker on the organ manual -- switched and turned from
  that input's pedals and knobs. **Shared effects** are a reverb or
  delay loaded once for the whole setup: each sound uses as much of it as it
  wants, and its tail rings on across a change. Audio inputs have a **tuner**,
  which silences the sound while you tune.
- **A MIDI monitor, and a light on every input.** Each input blinks when
  MIDI reaches it, and the monitor lists every message as it arrives: which
  device and channel, what it was, and what became of it.
- **A mixer, and parts that fade.** One window shows every level with a
  meter: each instrument of the sounds in play, the shared effects, the
  outputs. A song's part can fade its instruments in and out over 1 to 16
  seconds instead of switching them.
- **Program changes never cut a note.** Keys you are holding and the sustain
  pedal keep sounding on the sound you left while the new one plays, and
  then ring out over a release tail you set (4 seconds unless you change it),
  so a pad held over the change carries on. On by default; Options can turn it off.
- **Sampled instruments, built in.** No plugin to install: StageRig plays
  these formats itself, and a library is added from the `.zip` it was
  downloaded as.

  | Format | Files | Played by |
  |---|---|---|
  | **SFZ** | a `.sfz` file and its recordings (WAV, FLAC, AIFF, Ogg) | the built-in sampler ([sfizz](https://github.com/sfztools/sfizz)), read from disk as you play |
  | **Decent Sampler** | a `.dspreset` file and its recordings, or a packed `.dslibrary` | the built-in sampler, turned into SFZ as it loads, its envelope and volume knobs kept |
  | **SoundFont** | one `.sf2` or `.sf3` file | the built-in General MIDI player (the system's FluidSynth library, which the apt and Arch packages bring; on Fedora `sudo dnf install fluidsynth-libs fluid-soundfont-gm`) |

  Instruments are sorted by kind of sound -- pianos, organs, strings,
  woodwinds -- from their names, the same way for every library, and an
  instrument recorded in several playing styles is listed once.

  To start with, [StageRig Sounds](https://github.com/dguedry/stagerig-sounds)
  has 103 free instruments in seven packs -- pianos, electric pianos, bass,
  guitar, drums, an orchestra and a choir, organs and mallets, world
  instruments and hand percussion -- each one tested in StageRig, and free
  to gig and record with, plus an eighth pack of free
  synths and effects (28 free plugins). They are a separate download, so StageRig itself stays
  small: it offers them the first time it starts, and under **Options ▸
  Download sounds and plugins...** after; or `sudo apt install
  stagerig-sounds` (or dnf, or pacman, from the same repository as StageRig)
  for everyone on the computer.

  **More free sounds.** [FreePats](https://freepats.zenvoid.org/) and
  [SFZ Instruments](https://sfzinstruments.github.io/) list free SFZ
  libraries by kind of sound, and [Pianobook](https://www.pianobook.co.uk/)
  has hundreds of free Decent Sampler instruments; StageRig plays all of
  them itself. Many of the big makers give away a library too (Spitfire's
  BBC Symphony Orchestra Discover, Native Instruments' Komplete Start),
  played through their Windows plugins via
  [vstenv](#windows-plugins-via-yabridge-and-vstenv). The manual's
  [Free sampled instruments](docs/MANUAL.md#free-sampled-instruments) and
  [Free sounds from the big makers](docs/MANUAL.md#free-sounds-from-the-big-makers)
  say how to add each, and what to check in its licence.
- **Ready sounds.** A whole sound in a file -- instruments, splits and
  layers, effects, levels, knob mappings -- opened into any sound from
  **+ Add instrument ▸ Ready sound**, sorted by kind. StageRig Sounds comes
  with 88 of them, set to one loudness: a concert grand in a hall, a string
  section across the keyboard, a Rhodes with a bass split, a church organ.
  Save any sound as one of your own, and open it into another setup or
  give it to another player. A sound names the plugins it needs and says
  what is missing -- and offers to install a missing free plugin through the
  system's package manager; a reverb it uses falls back to another
  (Dragonfly's, or Calf's where a Linux has no Dragonfly).
- **The community library.** Sounds other players shared, browsed from the
  same menu (**Ready sound ▸ Community library...**) or at
  [stagerig.org/library](https://stagerig.org/library), each saying what it
  plays through and what this computer lacks. Fetch one into the sound
  you are on, or keep it for later; share your own after signing in, with Google or with a code the library mails you.
  Everything there is public domain (CC0). A Cloudflare Worker keeps the
  index and the files and answers a small JSON API; the client is
  `Source/Library.cpp`, and the Worker and the API's description
  are in the stagerig.org repository under `library/`, the page at its top.

  ![Add instrument, Sampled instrument (built in): the kinds of sound, the strings among them, and the choices to add a library from its .zip, from a folder, or one instrument file](docs/images/sampled-instruments.png)

- **Separate pad boxes, knob boxes and footswitches** count as part of a
  keyboard: an Akai LPD8's knobs or a MIDI footswitch are learned, mapped
  and used exactly like the keyboard's own.
- **MIDI devices too.** An instrument can be a hardware synth or a lighting
  controller on a MIDI port -- with patch recall when the sound is
  selected, and a synth's audio back through the interface into the
  sound's effects and outputs.
- **Every instrument is a chain.** MIDI effects (arpeggiators, chord
  generators) before it, audio effects after it, and any MIDI device that
  should play along.
- **Audio runs through effects.** An audio input's sounds are effects
  with an input trim -- reverb on the vocal for the ballad, drive on the guitar
  for the solo -- and a level meter on the laptop and on the tablet. Effects
  get MIDI too, so a vocoder or harmoniser plays from the keyboard. Harmony
  and a Vocoder with five sounds are built in: they follow a keyboard, the
  chords of a guitar, or a part of a song's MIDI file.
- **Insert effects** per instrument and per sound.
- **Your own effects rack.** Give a set of effects a panel of knobs and
  switches you name, each turning one or more settings at once (one
  *Process* knob raising an EQ's highs and an exciter together), turned on
  screen or from a keyboard knob, wheel or pedal: right-click the knob or
  switch, choose **Learn**, and move the control. What you taught is listed
  with the sound's other controls, and all but the wheel and pedals is left
  out when you share the sound, since the next player's keyboard is not yours. Keep the set as a **ready
  effect** and add it in one step to an instrument, a sound, an input, a
  send or the main output, or share it in the community library.
- **Outputs on the interface's channels.** Each input lands on an output -- a
  pair of the interface's output channels -- so the keyboards, the vocal and
  the guitar can reach the desk on separate channels; every output has a
  master effects chain and a volume you can put on a pedal.
- **MIDI learn** for any plugin parameter, with suggested mappings from
  parameter names and reusable per-plugin templates.
- **Every plugin in its own process.** A plugin that crashes or hangs takes
  only itself down; the rest of the rig plays on, and the plugin is
  restarted by itself with its state.
- **Built to stay up.** A watchman restarts StageRig itself if it ever dies,
  back on the same song and part; a safety guard on every output stops
  broken audio and anything over full scale; and a **pre-show check** lists
  everything that could go wrong before the first song.
- **Built for low latency**: a native PipeWire/JACK client, 128-sample blocks
  by default, parallel plugin loading, and a late-block counter you can watch.
- **Loop a passage** on a keyboard from a footswitch, in whole bars at the rig's tempo, and play over it.
- **Songs have parts**: verse, chorus, solo, each holding what every keyboard plays, down to which instruments of a sound are on, how loud, and which effects are in. One sound carries a song in ten parts, and one B3 serves every song with the amp in or out. Stepped from a footswitch, the panel, the tablet or the keyboard's own patch buttons; a backing track steps through them itself, and a part can also mute a part or cue the lights.
- **Built-in MIDI effects**: an arpeggiator, a chord, a scale, a run and a big band (each key plays the chord on that step of the key, voiced as you set it), following the song's key; a humanizer; a phrase player that plays a short MIDI file from each key; and a voice splitter that gives each instrument one note of the chord you hold, so four horns play a note apiece; and a controller changer, so the mod wheel can play an instrument's vibrato. Nothing to install.
- **A performance view**: each keyboard's sound in large type, with a front panel under it -- level, pan, and the page of eight knobs the keyboard's own knobs are on, the same names and values as on the keyboard's screens and the tablet, with the page arrows.
- **The keyboard's knobs follow what you play**: eight knobs turn the instrument in play, in pages, with buttons for the next page, instrument and sound, taught by turning and pressing them. NKS-ready plugins (SWAM, Super 8, BBC Symphony Orchestra and the like) bring their makers' knob pages, read from their NKS presets, on any keyboard. **Knob layouts** name a plugin's knob pages and colour its keys (keyswitches, a kit's pads) and are files you can share. A Novation Launchkey MK4's screen shows the sound and the knobs; a Komplete Kontrol S MK3 names the sounds on its screen and chooses them with its track buttons (an MK2, A or M needs NI's own software for that, which Linux does not have: those are taught like any keyboard); a Komplete Kontrol S-series MK1's light guide shows each instrument's keys and its nine screens the sound and the knobs, on Linux, with nothing from Native Instruments installed.
- **MIDI 2.0 keyboards at full resolution**: a keyboard that speaks MIDI 2.0 is heard as MIDI 2.0, so mapped knobs and pedals move plugins smoothly rather than in 128 steps; the plugins still get MIDI 1.0. A keyboard that speaks MIDI-CI Property Exchange (a Korg Keystage, say) shows the sound and knob names on its screen.
- **A pedal for a layer or an effect**: mappings can switch an instrument or an effect, or be its level; one knob can move several things.
- **Backing tracks follow the song's tempo and key**: find the tempo in the audio, and the files stretch and transpose with the song.
- **Record the gig**: every output to WAV as it left for the desk, and the keyboards to a MIDI file, in a dated folder beside the setup.
- **Ableton Link**: the tempo and the beat shared over the network with Live, Bitwig, DJ software and loop apps; Play waits for the shared bar.
- **A global tempo with tap tempo** and **MIDI clock out** to hardware, so tempo-synced delays and arpeggiators
  have something to sync to. Tap it in the toolbar or from a footswitch.
- **Follow an external MIDI clock**: tick a drum machine or a sequencer and the rig's tempo is its clock's,
  with its Start and Stop running the backing track if you want.
- **OSC, for a lighting desk or a show controller**: other gear on the network can call songs and parts and be told what is playing. Off until you turn it on.
- **Made to be an appliance**: StageRig can start by itself when the computer starts, and draws everything
  bigger (up to 200%) for a small or distant screen.
- **An on-screen keyboard** for building a setup without a controller attached.
- **Tablet control -- the whole plugin, not a remote control for it.** A
  built-in web app changes sounds from a music stand, and opens any loaded
  plugin's own interface on the tablet, laptop or phone: the real editor,
  mirrored and fully interactive, so you can reach a Kontakt library's every
  page or a B-3X's drawbars without walking back to the computer. Nothing to
  install -- scan the code or type a short one, and add it to the home screen if
  you like. StageRig can serve its own wifi network when the venue has none.
  A **Mixer** tab puts every level on the stand with meters, and a guitar or
  bass is tuned from it: the tuner silences the input while you tune.
  **Bookmarks** put other web pages one tap away on every tablet -- a digital
  mixer's own page, where each player sets their in-ear mix mid-song -- with
  one tap back to StageRig and the chart where it was.
- **Backing tracks.** A song can carry audio files -- a full mix, or drums,
  bass and pads apart, plus a click and cues for the in-ears -- each on its
  own output, and MIDI files whose parts each play on what you choose: the
  built-in General MIDI player (FluidSynth), one of your own sounds by
  keyboard and by name (*Upper: Big Strings*, kept playing whatever Upper
  itself is on), or a MIDI device. A piano roll edits the notes. With a
  count-in and a click for the in-ears, started and stopped from a footswitch, the laptop or the tablet,
  where parts can be muted from the stand. Mark its parts on a timeline of
  the files' waveforms and notes, jump between them in time (at the end of the part, or on the next bar or beat), and vamp an
  intro until a pedal lets it go on. Tempo-synced
  effects lock to the track.
- **Charts on the stand.** Attach a lead sheet, a scan or a chord chart to a
  song -- PDF, image, text, ChordPro, MusicXML or Guitar Pro -- or type a chord chart in the app,
  with the page beside the text -- and the tablet shows it, turning
  PDF pages a tap at a time and following the set list from song to song. A
  band's charts can be given to their stands -- Cello, Trumpet, Violin 1 --
  and each tablet, told which it is, opens its own part for every song -- one
  instrument out of a MusicXML score too, a transposing instrument's in the
  key its player reads. Files
  are kept in a folder beside the setup, so the two travel together.
- **Play a song in another key tonight**, from the laptop or the tablet: pick
  the key to play in, or go a semitone at a time, and choose what moves -- the
  keyboards (the chart stays as written, your hands play what they know) or the
  chart (shown in the new key, the keyboards as they are): a ChordPro chart
  moves its chords, and written music from a MusicXML file is drawn again in
  the new key, notes, signature and chord symbols together; a Guitar Pro tab
  is drawn a part at a time and gets a capo going up, or its fret numbers
  moved if you prefer, and lower frets going down. The
  Scale and Run effects and a backing track follow either way.

**[Read the user manual](https://github.com/dguedry/stagerig/blob/main/docs/MANUAL.md)** for everyday use, or press **Help**
in the toolbar to read the same manual inside the app. If something goes
wrong on stage, its **[When something goes wrong](https://github.com/dguedry/stagerig/blob/main/docs/MANUAL.md#when-something-goes-wrong)**
section has a step-by-step for each symptom, and everything that happened is
in `~/.config/StageRig/stagerig.log`. The rest of this file is for building
from source and for how it works inside.

Requires Linux, JUCE 8 (fetched as a submodule) and a C++17 compiler.
Licensed under the [GPL-3.0](LICENSE).

## Built so that no one failure stops the sound

StageRig runs every plugin in its own process, so a plugin that crashes
takes only itself down, never the show. It was built that way from the
start, and then tested by pulling the plugs:

- **A plugin crashes:** it runs in its own process, so it takes only itself
  down, and is started again at once with its saved state on the sound it
  was in. It is restarted up to three times in a minute; after that it is left off, with a Reload button.
- **A plugin hangs or runs late:** five seconds without audio and it is
  restarted. One that misses its deadline is silent for that block while the
  rest of the rig plays on -- no click through the PA -- and the note-offs it
  missed reach it with its next block.
- **A plugin sends out garbage:** every output passes a safety guard; a
  sample that is not a number becomes silence, and anything over full scale
  is turned down at once and let go over a tenth of a second.
- **StageRig itself stops:** a watchman starts it again within a second, on
  the same song, part, sounds and tempo, and says so in the status bar.
- **A keyboard or MIDI interface drops out:** what it held is let go at once;
  when it is back it is picked up by name, whatever port it gets this time,
  knobs, screens and lights included.
- **The audio interface drops out, or the sound system restarts:** StageRig
  reconnects within about two seconds, inputs included, never saves a stand-in
  device over your choice, and leaves a stuck input out so the output plays on.

The manual's [*When something fails on stage*](docs/MANUAL.md#when-something-fails-on-stage)
has each of these in full, and **Options ▸ Pre-show check...** lists, worst
first, everything that can be known before the first song.

## Concepts

| Term | Meaning |
|------|---------|
| **Input** | A keyboard (a MIDI device plus an optional channel filter), an audio input (device channels, with a MIDI device for program changes and pedals), or the **Backing track** -- the songs' MIDI files, which play instruments as a keyboard would. Each input has its own current sound. Two inputs may share one device (e.g. channel 1 = Upper, channel 2 = Lower). |
| **Sound** | One of 128 per input, selected by MIDI Program Change (on that keyboard only), a click, a song, a part, a footswitch or the tablet. Holds instruments and MIDI mappings. |
| **Instrument** | One instrument inside a sound -- a plugin, a shared instrument (one plugin for many sounds, on a channel), a MIDI device (hardware synth, lights) on a port, the built-in General MIDI player, or another keyboard's sound -- with enable, gain, pan, transpose, key range, velocity range, velocity curve and the channels it takes notes from, plus its MIDI chain and effects. Key and velocity ranges make splits and touch-switched layers; the curve matches a controller's feel to a library. |
| **Effects** | Ordered effects with bypass. Each instrument has its own (MIDI chain → instrument → effects → gain), the MIDI chain holding MIDI effects and sends to MIDI devices; the sound's **EFFECTS ON THE WHOLE SOUND** work on the sum of all instruments. Effects receive the same MIDI as their instrument. |
| **Mapping** | A CC / pitch-bend / aftertouch message → one parameter on any instrument or effect, scaled between min and max. Optionally also passed through to the plugin. |
| **Output** | A pair of the interface's channels with a master effects chain and a volume. Every input lands on one; the default setup has one, "Main", on channels 1-2. |
| **Song** | What to load for one number: a sound per input, a tempo, stage notes, charts, and its backing track -- audio and MIDI files. A MIDI file's **parts** (its channels) each play on an instrument of the song's sound on the Backing track input. |
| **Part** | A stretch of a song -- intro, verse, chorus -- and what every keyboard plays in it, with any cues. Stepped by Next part, a footswitch, the tablet, or (with *the keyboards' program changes pick the part* on) the keyboards' program changes. With a backing track, each part starts at a time on it; a part asked for lands at the end of the part in play, or on the next bar or beat, as the song sets. A part can vamp. |
| **Set list** | Songs in order, stepped from a footswitch or the tablet. (Called a set list everywhere, because in Ableton Live a *Set* is the file.) |
| **Setup** | The whole document (inputs, outputs, sounds, songs, set lists, plugin states). Saved as `*.stagerig.json`, with the songs' charts and track files in a `.charts/` folder beside it. |

If you know Ableton Live: a Live *Set* is StageRig's setup file; a MIDI
track with its device chain is an **input** with the **sound** it is on;
a Rack's zones are a sound's instruments with their key and velocity
ranges; a scene per song is a **song**; locators are **parts**. The manual
has the full table (*If you know Ableton Live*).

A program change leaves what you are holding to the previous sound: keys
down and the sustain pedal keep sounding there until you let go, and then a
configurable release tail lets it ring out, so a pad held under the change or a
pedal down over the bar line is never cut. Every used sound is loaded at
start and stays loaded, so changes are instant; on a computer short of memory,
**Free up memory** unloads a sound once you change away from it.

## Install

Add StageRig's package repository once, and every new release arrives with
your system's ordinary updates (`apt upgrade`, `dnf upgrade`, or the desktop's
update manager). Packages are for x86-64. They install `StageRig` and
`stagerig-plugin-host` into `/usr/bin`, plus a launcher entry and the icon.

```sh
# Debian / Ubuntu / Linux Mint
sudo install -d /etc/apt/keyrings
curl -fsSL https://dguedry.github.io/stagerig/key.gpg | sudo tee /etc/apt/keyrings/stagerig.gpg >/dev/null
echo "deb [signed-by=/etc/apt/keyrings/stagerig.gpg] https://dguedry.github.io/stagerig/apt stable main" \
  | sudo tee /etc/apt/sources.list.d/stagerig.list
sudo apt update && sudo apt install stagerig

# Fedora
sudo curl -fsSL -o /etc/yum.repos.d/stagerig.repo https://dguedry.github.io/stagerig/stagerig.repo
sudo dnf install stagerig

# Arch Linux, Manjaro, EndeavourOS
curl -fsSL https://dguedry.github.io/stagerig/key.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key 0584CCE943945336497166DDE3745FD7E8DEB0F3
printf '\n[stagerig]\nServer = https://dguedry.github.io/stagerig/arch\n' | sudo tee -a /etc/pacman.conf
sudo pacman -Syu stagerig pipewire-jack
```

The repository is signed: apt checks it against the key saved above, dnf
asks you to accept the same key the first time, and pacman checks every
package against the key it was given. It holds the last ten releases. On Arch it
also carries noVNC and websockify, which the tablet uses and Arch's own
repositories don't have.

Verified on Ubuntu 24.04, Linux Mint 22.3 (Cinnamon) and Fedora 43, with native
LV2/VST3 plugins and Windows plugins bridged through
[vstenv](https://github.com/dguedry/vstenv).

**Without the repository:** each release's `.deb`, `.rpm` and Arch `.pkg.tar.zst` are on the
**[releases page](https://github.com/dguedry/stagerig/releases/latest)**.
Installed this way, StageRig does not update by itself.

```sh
# Debian / Ubuntu
gh release download --repo dguedry/stagerig --pattern '*.deb'
sudo apt install ./stagerig_*_amd64.deb

# Fedora
gh release download --repo dguedry/stagerig --pattern '*.rpm'
sudo dnf install ./stagerig-*.x86_64.rpm
```

StageRig ships no plugins but the General MIDI player. For sounds to play
straight away, add **StageRig Sounds** from the same repository: 119 sampled
instruments, 238 ready sounds (118 sampled, 120 made with the free plugins), and the reverbs they play
through. Installing it downloads the instruments (about 6.1 GB, plus 0.65 GB for the plugins) and checks
them, and brings the free plugins below.

```sh
sudo apt install stagerig-sounds      # or: sudo dnf install stagerig-sounds
                                      # or: sudo pacman -S stagerig-sounds
```

The free plugins, good enough to gig with -- Surge XT, OB-Xf, setBfree,
ZynAddSubFX, AVL Drumkits, Dragonfly Reverb, LSP, x42, Calf, Guitarix,
ZamAudio -- one by one (OB-Xf is packaged only on Arch: elsewhere, its
[Linux download](https://github.com/surge-synthesizer/OB-Xf/releases)):

```sh
sudo apt install surge-xt setbfree zynaddsubfx-lv2 avldrums.lv2 dragonfly-reverb \
                 lsp-plugins-lv2 x42-plugins calf-plugins guitarix-lv2 zam-plugins

# Arch Linux
sudo pacman -S surge-xt ob-xf-lv2 setbfree dexed zynaddsubfx avldrums.lv2 dragonfly-reverb \
               lsp-plugins-lv2 x42-plugins-lv2 calf guitarix zam-plugins-lv2
```

The manual's *Good free plugins to start with* says what each is for, gives
the Fedora line, and lists the ones worth fetching from their own sites.

Every push to `main` is a release unless its commit says otherwise, so the
latest release is the latest build.

For plugins you will also want `calf-plugins` (or any LV2/VST3 instruments),
`pipewire-jack` for the low-latency audio path, and
[yabridge](https://github.com/robbert-vdh/yabridge) for Windows plugins.
[vstenv](https://github.com/dguedry/vstenv) sets up the Wine side and bridges
Windows plugins (Native Instruments, Steinberg, iZotope and others) into the
folders StageRig scans, if you would rather not configure Wine and yabridge by
hand.

## Build

Requirements (Ubuntu 24.04 names): `build-essential cmake ninja-build
libasound2-dev libjack-jackd2-dev libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev
libcurl4-openssl-dev ladspa-sdk`.
On Arch: `base-devel cmake ninja alsa-lib jack2 libx11 libxrandr libxinerama
libxcursor freetype2 fontconfig mesa ladspa` (or `pipewire-jack` for `jack2`).

```sh
git clone --recurse-submodules https://github.com/dguedry/stagerig.git
cd stagerig
# if you cloned without --recurse-submodules:
git submodule update --init --recursive --depth 1

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/StageRig_artefacts/Release/StageRig            # opens the last setup
./build/StageRig_artefacts/Release/StageRig my.stagerig.json
cmake --install build --prefix ~/.local                  # optional: binaries, launcher entry and icon
```

## Using it

See the **[user manual](https://github.com/dguedry/stagerig/blob/main/docs/MANUAL.md)**: inputs and keyboards, sounds,
instruments, splits and layers, effects, MIDI mappings, the on-screen keyboard, audio
settings and latency, live checklist, troubleshooting and the files StageRig
uses.

The short version: **Audio...** to pick an output, **Plugins...** to scan for
plugins, select an input and give it a MIDI device, click a sound, press
**+ Add instrument...**, then **Save As...**.

**Perform** gives the window to the performance view: each keyboard's sound
in letters a foot high, and under it the page of knobs the keyboard's own knobs
are on.

![Perform: Horn Section and B3 Organ in large type, and under them the B3's drawbars, the page the lower keyboard's knobs are on](docs/images/perform-view.png)

With the editing panes shown, **Stage** keeps the performance view above them.

![The Stage view above the editing panes: Horn Section and B3 Organ in large type with the B3's drawbar knobs, then songs and the set list, inputs, the organ sounds and the Controls panel](docs/images/stage-view.png)

An instrument's **Knobs** window is what the keyboard's eight knobs turn on it,
in pages; the layout is the plugin's, so it is the same in every sound.

![The Knobs window for a Hammond plugin: eight knob boxes named Reverb Size, Vibrato and Chorus, Leslie Drive and the drawbars, on a page called Sound](docs/images/knobs-window.png)

**Your keyboards** lists each keyboard an input plays from and how StageRig
talks to it.

![Your keyboards: a Komplete Kontrol S88 MK1 over its USB connection with names on its screen, its keys lit and its knobs working by themselves; a Saffire's MIDI port as plain MIDI](docs/images/your-keyboards.png)

**Parts and backing track...** under the songs list opens the song's window:
its parts, and below them its backing track's audio and MIDI files. Each audio file has its output and level; each part of a MIDI file
says what plays it -- here the keys, bass and drums on the General MIDI
player and the strings on one of your own sounds. Above, the song's parts on a
timeline of the files: the intro vamps until a pedal lets it go on, and the
chorus puts Upper on its strings by itself.

![Backing track for one song: three audio stems on the main output, a MIDI file whose keys, bass and drums play on General MIDI and whose strings play Upper's Strings sound, and the parts on a timeline of waveforms and notes, with the intro marked as a vamp](docs/images/backing-track.png)

**Edit notes...** opens the MIDI file in a piano roll, part by part.

![The piano roll: the file's four parts listed at the top with what each plays on, the bass line's notes under the section markers, and their velocities below](docs/images/piano-roll.png)

## Tablet control

**Tablet** in the toolbar opens the Tablets window, where tablet control
starts a small web app on your network, for picking sounds from a music stand
instead of the laptop.

![The tablet set list for a Saturday wedding: September highlighted with its key, Horn Section on the upper keyboard and B3 Organ on the lower, the rest of the running order, and a search](docs/images/tablet-setlist.png)

The Sounds tab is the same page's other half -- every sound on every
keyboard, grouped, with a GUI button per input:

![The tablet showing the sounds of both keyboards, grouped by kind: Piano & Pad on the upper with the pad's filter, chorus and envelope knobs, and B3 Organ on the lower with the Hammond's buttons](docs/images/tablet-app.png)

![The Tablets window](docs/images/tablet-control.png)

Scan the square code with the tablet's camera, or type the address and the
six-character code. The code survives a restart, so a home-screen shortcut keeps
working, and **Options ▸ The show ▸ Print the sound list...** puts the same scannable code on the printed sound
sheet.

### Bookmarks: the mixer one tap away

A band that reads charts on its tablets often sets its in-ear mixes on the
same tablets, from a digital mixer's web page (a Soundcraft Ui24R, say). A
bookmark makes that one tap, without leaving StageRig:

- Each bookmark is a button beside the setup's name, on the tablet's main page
  and on its chart page.
- A tap opens the page over StageRig, under a slim bar. **◀ StageRig** in the
  bar, or the tablet's back gesture, comes back to the same song and the same
  place in the chart. The bar sits above the page, so none of a mixer's own
  controls are covered.
- The page stays loaded while it is hidden, so a mixer does not reconnect
  every time, and StageRig keeps playing underneath.

Make them in the **Tablets** window (**Tablet** in the toolbar), under
**Bookmarks**: a name, such as *My in-ears*, and the page's address as the
browser shows it, such as `http://10.10.1.1`. A tablet can add, change and
reorder them too, from the Setup sheet (tap the setup's name), while
**Allow editing from the tablet** is on. They are saved with the setup, so
every tablet the band uses has them.

Only web addresses (`http://` or `https://`) are accepted; a bare `10.10.1.1`
is taken as `http://10.10.1.1`. A few pages refuse to be shown inside another
one: tick **Its own tab** for those, and the button opens them in a browser tab
instead. To try it without a mixer, Soundcraft's online demo of the Ui24R's
page works: `https://www.soundcraft.com/ui24-software-demo/mixer.html`.

### Charts: each player's own page

*On video:* [A Chart for Every Player](https://youtu.be/4nIGup4UY14) puts a chord chart, a score and a
guitar tab on one song, gives the trumpet its own part, and moves all three to another key.

A song's charts are files in a folder beside the setup, and the tablet's
**Chart** button opens them on a page of their own that follows the set list.
What kind of file it is decides how it is shown:

| Chart | How it is shown | Follows the song's key |
|---|---|---|
| PDF | Turned into page pictures once, then turned a page at a time | No: it is a picture |
| Image, plain text | As it is | No |
| ChordPro (`.cho`, `.crd`, `.chopro`) | Chords set above the words | Yes: the chords move |
| MusicXML (`.musicxml`, `.mxl`, `.xml`) | Drawn as pages of notation by StageRig | Yes: notes, signature, chord symbols |
| Guitar Pro (`.gp`, `.gpx`, `.gp5`, `.gp4`, `.gp3`) | Drawn as pages of notation and tablature by StageRig | Yes: a capo or moved frets going up, lower frets going down |

Written music and tabs are drawn on the computer, not on the tablet: the pages
are made the first time a key is asked for, kept beside the file, and sent to
every tablet as pictures. Nothing is installed on the tablets and no internet
is needed. Written music comes out the size of a printed page; **-** and **+**
on the chart page make it larger or smaller on that tablet.

**One file for the band.** A MusicXML score of several instruments is shown
whole (drawn smaller, as a printed full score is) or one instrument at a time,
and a Guitar Pro tab one part at a time, chosen with buttons above the page.
A part for a transposing instrument is drawn in the key its player reads: for
a song in C, a B flat trumpet's is in D and an alto saxophone's in A.

**Each tablet opens its own part.** Three steps:

1. In the chart window (**Chart... ▸ Open <name>...** under the songs list),
   choose whose the chart is in **For**: pick a stand or type a new one --
   Cello, Trumpet, Violin 1. For a score or a tab, choose the part in its box
   first; **For** then speaks of that part.
2. On each tablet's chart page, choose the stand in **I play...**. The tablet
   remembers it. (Or add `&stand=Cello` to the address the tablet opens.)
3. Press **Chart**. The tablet opens that stand's chart, and with **Follow** on
   it moves to that stand's chart for each song as the set goes on.

Where nobody has been named, a chart or part is found by its name: a file
called `Superstition - Cello.pdf`, or a part named Cello, is the Cello
stand's. When a song has nothing for a stand, its first chart is shown and the
title says so. The [manual](docs/MANUAL.md#charts-on-the-stand) has the rest.

### The plugin itself, on the stand

The tablet opens on the set list: the song you are on in large type with what
each keyboard is playing, the rest of the running order underneath, and a search
once there are enough songs to need one.

**GUI** beside each input's sound puts that plugin's own interface on the
tablet -- not a picture of it, but the working editor:

![IK Multimedia's Hammond B-3X mirrored to the tablet: the real drawbars, the Leslie and the vibrato, drawn by the plugin itself](docs/images/tablet-plugin-gui.png)

Everything works: pull those drawbars, kick the Leslie from slow to fast, open a
menu, load a different patch. Input travels back to the plugin, so the tablet is a
second screen and mouse for it rather than a remote with a fixed set of buttons.
A laptop or phone on the same network does the same job -- it is a web page, so
whatever you point at it is a full editor for every plugin in the rig.

That matters most for plugins nothing else can reach. The tablet's front
panel has sliders for the knob pages a plugin publishes, and they follow the
plugin. But Kontakt's host-visible parameters are MIDI controller inputs --
values go in and nothing comes back -- so a slider could drive an organ but
never follow it when you moved a drawbar in the plugin itself. Mirroring the
real editor sidesteps that, and needs no setting up per plugin: whatever the
plugin shows is what you get. It opens only for a tablet that has the code.

A touch holds for as long as your finger does, so the plugin's own keyboard
plays properly -- one finger at a time, since the mirror is a single pointer. **+**/**-** and **Fit to screen** handle zoom, **Move view**
switches to panning and pinching, and **Full screen** hides the browser's address bar.
Taps arrive on the computer as real clicks, so the plugin window must not be
covered by another window there -- StageRig keeps it above everything else for
as long as a tablet is looking at it. Each plugin gets its own tab, named after the
sound. Needs `x11vnc`, `websockify`, `xdotool` and `novnc`, and works on
Wayland desktops as well as X11 ones -- StageRig and plugin editors are X11
windows, so they run through XWayland, which `x11vnc` reads and writes
normally. A Wayland session with no XWayland is the one case that does not
work, and StageRig says so rather than showing a black screen.

With a song selected, the Set list tab carries **Play** / **Stop**, the track's
parts (tap one to go there when the current one ends, or **End vamp ▸** to let a vamp go
on), and **Parts** -- the MIDI files' parts, each with what plays it, a
**Mute** for the one you will play yourself tonight, and **GUI** when a
plugin in the song's own sound plays it.

If the tablet cannot connect, the usual cause is a firewall on the computer
rather than anything else; the desktop can still open the address itself, which
makes it look like the tablet is at fault. Open the port for private networks
only:

```
sudo ufw allow from 192.168.0.0/16 to any port 7777 proto tcp
sudo ufw allow from 10.0.0.0/8 to any port 7777 proto tcp
sudo ufw allow from 172.16.0.0/12 to any port 7777 proto tcp
```

No wifi at the venue? **Create a wifi network** makes the computer serve its
own, which the tablet joins directly. StageRig asks once which wifi adapter to
use and remembers it; a spare USB adapter lets the machine stay on its normal
network at the same time. See the [manual](https://github.com/dguedry/stagerig/blob/main/docs/MANUAL.md) for the details.

## Windows plugins via yabridge and vstenv

Windows VST3s and CLAPs bridged with [yabridge](https://github.com/robbert-vdh/yabridge) appear as normal plugins of that
format, and StageRig does not care how the Wine side was set up. yabridge
bridges both, so a Windows CLAP is scanned from `~/.clap/yabridge` and hosted
like any other -- its own window and all.

[vstenv](https://github.com/dguedry/vstenv) is the easy way to get one: it
provisions its own Wine, installs each vendor's manager application (Native
Access, IK Product Manager, Steinberg Download Assistant, Arturia Software
Center, Waves Central, XLN Online Installer and more) and the products they
deliver, or any plain installer, and bridges the result into the folders
StageRig scans. Which Windows plugins work this way, plugin by plugin, is on
**[stagerig.org/works.html](https://stagerig.org/works.html)**. A prefix it manages records which wine belongs to it,
and vstenv teaches `yabridge-host.exe` to read that record -- so the right wine
is used whatever starts the plugin, with nothing on `PATH` and nothing set in
the session. StageRig needs to do nothing special for it.

For a prefix set up by hand, StageRig also follows the older convention:
`~/.local/bin` goes first on a helper's `PATH` when a `wine` shim is
there, and variables from `~/.config/environment.d/*.conf` (`WINELOADER`,
`WINEFSYNC`) are applied when the session lacks them. That matters because a
desktop launcher and a terminal do not always agree about the environment.

While a vendor's installer replaces a plugin file, the yabridge bundle briefly
points at nothing. StageRig reports that as "yabridge link points to a missing
file" rather than blacklisting the plugin; once the install finishes and
`yabridgectl sync` has run, scan again and the plugin comes back.

## Process model

Every plugin runs in its own `stagerig-plugin-host` process. StageRig talks to
each one over a shared-memory block (audio, MIDI and parameter changes, one
block at a time, with two semaphores) plus a socket for everything that is not
real-time: loading, state, parameter lists, editor windows and notifications.

- A plugin that crashes takes only its own process down. The engine starts a
  fresh process with the saved state at once, up to three times a minute;
  past that the UI marks it red and its **Reload** button tries again.
- A host stuck inside the plugin's processing, alive but never answering a
  block, is killed after five seconds by a watchdog and restarted the same
  way.
- A plugin that hangs (a stuck editor, a bridge waiting on Wine) can't freeze
  StageRig: requests to it time out, and the audio thread waits for each
  process only until 85 % of the block period has passed. Late blocks are
  counted in the status bar as "N dropouts"; a late instrument is silent for
  that block, a late effect lets the sound past dry, and the note-offs and
  pedals a busy plugin missed reach it with its next block.
- Plugin editors are windows of the host process, so they survive independently
  of StageRig's UI. Instruments of one sound render in parallel, one process
  per core; effect chains run in order.
- Plugin scanning also happens in helper processes (`stagerig-plugin-host --scan`),
  so a crashing plugin can't kill the scan.

The helper is looked for via `$STAGERIG_PLUGIN_HOST`, then next to the
`StageRig` executable, then in the build tree.

## Layout of the code

- `Source/Model.*` – the document (`Setup → InputDef → ProgramDef → SlotDef / MappingDef`) and JSON persistence.
- `Source/PluginHost.*` – plugin formats, known-plugin list, out-of-process probing, mapping templates.
- `Source/PluginScanner.*` – app-owned background scan; `Source/PluginManagerComponent.h` – the Plugins window.
- `Source/MappingSuggestions.*` – per-plugin mapping templates and name-based CC suggestions.
- `Source/PluginIcons.*` – plugin icons: Windows PE icon resources, VST3 snapshots, generated badges.
- `Source/SfzSynth.*`, `Source/SamplerPluginFormat.*` – the built-in sampler (sfizz) and its instrument list; `Source/DecentSampler.*` – Decent Sampler presets as SFZ.
- `Source/Engine.*` – audio/MIDI engine: device management, program (sound) loading and switching, MIDI routing, mappings, learn.
- `Source/RemotePlugin.*` – host-side proxy for one plugin process (spawn, control channel, real-time block exchange).
- `Source/Ipc/Protocol.*` – shared-memory layout and framing shared by both executables.
- `Source/PluginHostProcess/PluginHostMain.cpp` – the `stagerig-plugin-host` executable.
- `Source/MainComponent.*` – the UI (inputs, sounds, slots, mappings panels).
- `Source/Charts.*`, `Source/ChartViewer.*` – chart files and the chart window; `Source/Notation.*` – pages of written music and tabs, kept beside the file (one part out of a score, a transposing part's key); `Source/NotationEngine.*` – the doorway to Verovio; `Source/TabEngine.*`, `Source/TabPages.*`, `Resources/tab/driver.js` – alphaTab run in QuickJS and its drawing made into pages; `Source/NotationPaint.*` – painting those pages in the chart window.
- `Source/KeyboardPanel.h` – on-screen keyboard and test controllers.
- `Source/ParamPicker.h` – searchable parameter picker; `Source/AudioSettingsComponent.h` – the Audio window.
- `Source/LowLatency.*` – PipeWire JACK preload, quantum control, realtime checks.
- `Source/Main.cpp` – application entry.

## Tests

```sh
ctest --test-dir build
# Optionally exercise a specific VST3 (e.g. a yabridge-bridged plugin) through the engine:
STAGERIG_TEST_VST3="$HOME/.vst3/yabridge/Kontakt 8.vst3" ./build/EngineTest_artefacts/Release/EngineTest
```

All plugin buses are kept active and rendered into a full-size buffer; only the
main bus is mixed. Disabling aux buses makes JUCE pass null channel pointers,
which crashes plugins that write to them regardless (Kontakt via yabridge).

Settings live in `~/.config/StageRig/`.

## Low latency (live use)

StageRig is meant to be played live, so it goes for the smallest safe block:

* It loads PipeWire's JACK client library itself (`pipewire-jack`, package
  `pipewire-jack` on Debian/Ubuntu), so it does not need to be started with
  `pw-jack`, and it defaults to the **JACK** device type at 48 kHz. That makes
  StageRig a direct node in the PipeWire graph; the ALSA type goes through
  PipeWire's ALSA emulation with its own buffering and resampling.
* **Audio...** has a **LEVEL AND LATENCY** section: the buffer size to ask
  for (default 128 samples = 2.7 ms at 48 kHz; 64 if the machine is quiet),
  **Make the whole system use this buffer size while StageRig runs**, and the
  **Linux volume** of the chosen output (PipeWire's own volume for it, which
  a new USB device often starts well below 100%). With the whole-system box on,
  StageRig forces the PipeWire graph to that quantum (`clock.force-quantum`)
  and restores the previous value when it quits or the box is unticked, so
  the desktop's `min-quantum`/`default.clock.quantum` settings do not get in
  the way. Every change applies at once; **Reopen audio** reconnects after the
  sound system restarts. The status bar shows the block size actually
  delivered and the resulting latency.
* **Another application can hold the clock.** Bitwig Studio, for example,
  forces `clock.force-quantum` to its own block size every few seconds while
  it runs; StageRig then reports *clock held by another app* in the status
  bar. Close that application or set its block size to StageRig's.
* **Realtime scheduling.** Small blocks only stay glitch-free when the audio
  thread can run at realtime priority. Check `ulimit -r`: if it prints 0, add
  yourself to the `pipewire` group (`sudo usermod -aG pipewire $USER`, then
  log out and back in) or otherwise grant `rtprio`/`memlock` in
  `/etc/security/limits.d/`. The Audio dialog reports whether realtime
  scheduling is available.
* Plugins load in parallel (half the machine's threads, 4 to 12, by default; `parallelLoads` in
  `~/.config/StageRig/StageRig.settings` changes it), so preloading
  fills a setup quickly. Wine-bridged plugins load in parallel too
  (`parallelBridgedLoads`, default the same); two Kontakts starting together on
  a cold prefix both come up in the time one takes. If a machine stalls on
  concurrent Wine start-ups, `bridgedColdStartSolo=1` starts the first bridged
  plugin alone when no wineserver is running yet.
* Every plugin runs in its own process; a plugin that does not finish its
  block in time is silenced for that block and counted as a *dropout* in the
  status bar, so one slow plugin cannot stall the whole rig.

## Releasing

Every push to `main` is a release: the *Packages* workflow raises the patch
version, tags it, builds the `.deb`, the `.rpm`, the Arch package and the
source tarball, runs the tests, creates the GitHub release with generated
notes, and puts the packages in the apt, dnf and pacman repositories. A
commit whose subject ends in `[no-release]` is built and tested without a
release.

Local packages: `cmake --build build && (cd build && cpack -G DEB)` or `-G RPM`
on a machine with `rpm-build`.

## Contributing

Issues and pull requests are welcome. Please run the tests before opening a PR:

```sh
cmake --build build && ctest --test-dir build
```

Two things worth knowing before changing the engine: nothing may block the
audio thread (plugin calls go through the shared-memory block with a deadline),
and nothing may block the message thread on a plugin (loading happens on the
loader pool, and every plugin call from the UI has a timeout). `Tests/EngineTest.cpp`
runs real plugins through real helper processes and is the place to add
coverage.

## Who makes it, and how

I'm Donnie Guedry. I have played keyboards and written software for a living
for almost forty years, and I built StageRig because I wanted this rig for my
own playing.

- **Written with an AI assistant.** Most of the code and much of the
  documentation, this file included, were written with Claude, Anthropic's
  coding assistant. I design the program, decide what it does and test it.
  Every commit the assistant helped with carries a `Co-Authored-By: Claude`
  line, so the history shows how much. The program itself has no AI in it.
- **How it is tested.** On my rig, with real keyboards, pedals and commercial
  plugins, and by `Tests/EngineTest.cpp`, which runs real plugins through the
  engine before each release. It has not yet been tested on many other
  people's hardware.
- **Not ours.** Windows plugins run under [Wine](https://www.winehq.org/) and
  are bridged by [yabridge](https://github.com/robbert-vdh/yabridge). SFZ
  playback is [sfizz](https://github.com/sfztools/sfizz). MusicXML charts are
  drawn by [Verovio](https://www.verovio.org/), Guitar Pro charts by
  [alphaTab](https://alphatab.net/), which runs in
  [QuickJS](https://github.com/quickjs-ng/quickjs). The application is
  built on [JUCE](https://juce.com/).
- **Status.** Version 0.1, released often, by one developer. Try it at
  rehearsal before you rely on it at a show.
- **Known limits.** Linux only, on 64-bit Intel and AMD. It records the show
  as it was played, but does not edit audio. Some Windows plugins with strict copy protection do not work.
- **Missing something?** Say so in
  [Discussions](https://github.com/dguedry/stagerig/discussions) or open an
  [issue](https://github.com/dguedry/stagerig/issues).

## License

GPL-3.0-or-later. See [LICENSE](LICENSE).

JUCE is included as a submodule and carries [its own licence](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md):
JUCE 8 is offered under the AGPLv3 or a commercial licence, and StageRig uses it
under the AGPLv3. GPLv3 section 13 allows the two to be combined, so a StageRig
binary is distributed under the GPLv3 for StageRig's own code and the AGPLv3 for
JUCE's. The CLAP headers are MIT-licensed. [Ableton Link](https://github.com/Ableton/link)
is included as a submodule under its GPLv2-or-later licence (it is also
offered commercially by Ableton), together with the standalone Asio library it
uses, under the Boost Software License.
The Komplete Kontrol MK1 screens' letters come from the 16-segment font in
[cabl](https://github.com/shaduzlabs/cabl) (Copyright (C) 2015 Vincenzo Pacella,
MIT licence).

Packaging for distributions: see [docs/PACKAGING.md](https://github.com/dguedry/stagerig/blob/main/docs/PACKAGING.md).

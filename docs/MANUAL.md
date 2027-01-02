# StageRig user manual

StageRig is a live-performance plugin host for Linux: it runs your instrument
and effect plugins on stage. Your keyboards play instruments; a microphone, a
guitar or a hardware synth plugged into the audio interface runs through
effects. You build a sound for each one you need, and change sounds from
the keyboard, a footswitch or a tablet while you play.

This manual covers everyday use. For building from source and how the sound
works inside, see the [README](../README.md).

- [The idea in one minute](#the-idea-in-one-minute)
- [What computer you need](#what-computer-you-need)
- [First run](#first-run)
- [The main window](#the-main-window)
- [Inputs: keyboards, and audio](#inputs-keyboards-and-audio)
  - [Audio inputs](#audio-inputs)
  - [The tuner](#the-tuner)
- [Sounds](#sounds)
  - [Find a sound](#find-a-sound)
  - [Find a plugin, and favorite plugins](#find-a-plugin-and-favorite-plugins)
  - [Ready sounds](#ready-sounds)
  - [Grouping sounds](#grouping-sounds)
- [Instruments inside a sound](#instruments-inside-a-sound)
  - [A section from one chord](#a-section-from-one-chord)
  - [Routing by channel](#routing-by-channel)
  - [MIDI devices](#midi-devices)
  - [An instrument's MIDI chain](#an-instruments-midi-chain)
- [Splits and layers](#splits-and-layers)
- [Effects](#effects)
  - [Input effects: the same whatever the sound](#input-effects-the-same-whatever-the-sound)
    - [Shared effects: one reverb for every sound](#shared-effects-one-reverb-for-every-sound)
- [MIDI mappings: knobs and pedals](#midi-mappings-knobs-and-pedals)
- [Keyboards: knobs, buttons, screens and lights](#keyboards-knobs-buttons-screens-and-lights)
- [Outputs and master effects](#outputs-and-master-effects)
  - [More outputs than one interface has](#more-outputs-than-one-interface-has)
  - [The mixer](#the-mixer)
- [Songs and set lists](#songs-and-set-lists)
  - [Making a song](#making-a-song)
  - [Making a set list](#making-a-set-list)
  - [Playing a set list](#playing-a-set-list)
  - [Parts: the stretches of a song](#parts-the-stretches-of-a-song)
  - [What a program change changes](#what-a-program-change-changes)
- [Charts on the stand](#charts-on-the-stand)
- [Backing tracks](#backing-tracks)
  - [Audio files](#audio-files)
  - [MIDI files](#midi-files)
  - [The Backing track input's sound](#the-backing-track-inputs-sound)
  - [Parts on the timeline, and vamps](#parts-on-the-timeline-and-vamps)
  - [When a part change lands](#when-a-part-change-lands)
  - [Playing it](#playing-it)
- [Reading the stage display](#reading-the-stage-display)
- [The tablet](#the-tablet)
  - [Set list](#set-list)
  - [The Sounds tab](#the-sounds-tab)
  - [The Mixer tab](#the-mixer-tab)
  - [Showing a plugin's own window](#showing-a-plugins-own-window)
  - [If the tablet cannot connect](#if-the-tablet-cannot-connect)
  - [When the venue has no usable wifi](#when-the-venue-has-no-usable-wifi)
  - [Adding it to the home screen](#adding-it-to-the-home-screen)
- [Tempo](#tempo)
- [Printing the sound list](#printing-the-sound-list)
- [The on-screen keyboard](#the-on-screen-keyboard)
- [Audio settings and latency](#audio-settings-and-latency)
- [Saving your setup](#saving-your-setup)
- [Playing live](#playing-live)
- [When something fails on stage](#when-something-fails-on-stage)
- [How long loading takes](#how-long-loading-takes)
- [Plugin formats](#plugin-formats)
- [Good free plugins to start with](#good-free-plugins-to-start-with)
- [Free sampled instruments](#free-sampled-instruments)
- [Free sounds from the big makers](#free-sounds-from-the-big-makers)
- [Windows plugins](#windows-plugins)
- [When something goes wrong](#when-something-goes-wrong)
- [Files StageRig uses](#files-stagerig-uses)
- [Keyboard and mouse reference](#keyboard-and-mouse-reference)
- [Appendix: If you know Ableton Live](#appendix-if-you-know-ableton-live)

## The idea in one minute

An **input** is where notes or sound come from, and there are three kinds:

- a **keyboard** -- a MIDI device, or one MIDI channel of it -- which plays
  instruments;
- an **audio input** -- one or two of the audio interface's input channels: a
  microphone, a guitar, a hardware synth -- which runs through effects;
- the **Backing track** -- the songs' MIDI files, which play instruments
  exactly as a keyboard would. It appears when you add the first MIDI file.

Each input holds **128 sounds**. On a keyboard, a sound is one patch of
your show, numbered as its Program Change: one or more **instruments**, each with its own key range, velocity
range, transpose, gain, pan and effects. An instrument is a plugin, a MIDI
device (a hardware synth, a lighting controller), the built-in General MIDI
player, or another keyboard's sound. On an audio input, a sound is a row
of **effects** with an input trim -- the clean vocal, the vocal with the long
reverb, the vocoder.

You change sounds with the keyboard's own patch buttons (a MIDI Program
Change), a footswitch, a click on the laptop, or a tap on the tablet. Every
input changes independently, so the left hand can stay on a bass while the
right hand moves through leads, and the vocal can go to its ballad reverb
without touching either. A **song** selects every input's sound at once,
with its tempo, and can bring a backing track; a **set list** is the songs in
order.

```
Keyboard  ──> Input "Upper" (ch 1)  ──> Program 007 "Solo"    ──> Lead synth   C4-C8
                                                              └─> String pad   C4-C8, soft only
Keyboard  ──> Input "Lower" (ch 2)  ──> Program 002 "Bass"    ──> Electric bass C0-B3
Mic       ──> Input "Vocal" (in 1)  ──> Program 004 "Ballad"  ──> EQ ──> Plate reverb
MIDI file ──> Input "Backing track" ──> Program "Oye Como Va" ──> General MIDI player (drums, bass)
                                                              └─> Upper: Big Strings (the strings part, channel 5)
```

Every input lands on an **output** -- a pair of the interface's output
channels -- with its own master effects and volume, so the keyboards and the
vocal can go to the desk on separate channels.

Everything here -- inputs, sounds, songs, set lists, and each plugin's own
settings -- is one file, the **setup** (`*.stagerig.json`). **Save As...**
names it.

If one sentence has to do: *a sound is what a keyboard plays -- instruments
and effects; a song is which sound every keyboard is on, in parts that can
change them; a set list is the songs in order.* If you
know Ableton Live, the [appendix](#appendix-if-you-know-ableton-live) maps its
words onto these.

## What computer you need

You need a PC with a 64-bit Intel or AMD processor (x86-64). Computers with ARM
processors, such as Macs with Apple silicon, Snapdragon laptops and the
Raspberry Pi, will not run the StageRig packages.

The mixing takes very little; the instruments you load decide. The table is
one rig that grows: each step includes everything above it, so go down to the
last thing you use and read that row.

| Your rig, step by step | This adds | Memory in use | Computer to buy |
|---|---|---|---|
| **1. The system and StageRig** | 2.3 GB | 2.3 GB | 2 cores, 4 GB memory |
| **2. + A 5-piece band**, with effects and a monitor mix each | 0.2 GB | 2.5 GB | 4 cores, 8 GB memory |
| **3. + 10 StageRig library sounds** (pianos, organs, strings, etc...) | 2 GB | 4.5 GB | 4 cores, 8 GB memory |
| **4. + 10 Windows synths** | 4 GB | 8.5 GB | 6 cores, 16 GB memory |
| **5. + 10 big sampled instruments**, the kind with huge sound libraries | 12.5 GB | 21 GB | 8 cores, 32 GB memory, 1 TB SSD |

Not using one of the steps? Leave out what it adds.

These are estimates. Plugins vary a lot, so check the ones you use most.

Each stereo monitor mix also needs two outputs on your audio interface. Keep a
laptop plugged in while you play: on battery it slows down.

## First run

1. Start StageRig. It opens with two empty inputs, **Upper** and **Lower**,
   and the songs panel on the left.
2. Open **Audio...** and choose your output. StageRig defaults to the JACK
   device type at 48 kHz. On most current Linux desktops the sound system is
   PipeWire, which speaks JACK, and that is the lowest-latency way in. See
   [Audio settings and latency](#audio-settings-and-latency).
3. Open **Plugins...** and press **Scan VST3**, **Scan LV2**, **Scan LADSPA**
   or **Scan CLAP** -- these are the plugin formats Linux plugins come in; a
   plugin's download page says which it ships. **Scan folder...** looks in a
   folder of your own. The scan runs in the background; you can close the
   window and keep working (scans still waiting carry on too), and a plugin that crashes while being looked at
   cannot take the scan down with it. No plugins yet? See
   [Good free plugins to start with](#good-free-plugins-to-start-with).
4. Select **Upper** on the left, choose its **MIDI device** and **Channel**.
5. Click sound **000** in the middle list and press **+ Add instrument...
   ▸ Ready sound** for a finished sound (see [Ready sounds](#ready-sounds)),
   or **▸ Plugin instrument** to build one yourself; name the sound.
6. Play. Press **Save As...** when the setup is worth keeping.

**Help** in the toolbar opens this manual inside StageRig, so the answer to
"why won't the tablet connect" is reachable from the stage without finding a
browser. The list on the left jumps to a section, and the search box narrows to
whichever section answers what you typed. **How-to videos**, under the list,
opens the twelve short videos on YouTube, in order, from a first sound to a full
band show; the manual itself needs no connection. To copy from it, click a paragraph,
a step or a command (drag or Shift-click for several) and press Ctrl+C, or
right-click for **Copy**, **Copy this whole section** and **Select
everything** (Ctrl+A).

## The main window

| Area | What it does |
|---|---|
| **Toolbar** (top) | **New**, **Open...**, **Save**, **Save As...**, **Tablet**, **Help**, **Audio...**, **Plugins...**, **Options**, the **Out** level, the tempo and **Tap**, **Tail** with its seconds bar, the **Songs**, **Perform**, **Stage** and **Keys** toggles, **PANIC**. |
| **Songs** (far left, on by default) | Every song on top, the running order of the chosen set list below, and the backing track's **Play**. |
| **Inputs** (left) | Your keyboards and audio inputs. Select one to edit its sounds; its name, device, channel and Program Change settings are below the list. |
| **Sounds** (middle) | The 128 sounds of the selected input. Clicking one activates it. The name box, the group box, **Copy**, **Paste**, **Move...** and **Clear** are below. |
| **Instruments** (right, top) | The instruments of the current sound, each with its controls, MIDI chain and effects, then **EFFECTS ON THE WHOLE SOUND** and **SHARED EFFECTS**. |
| **Controls** (right, bottom) | Three tabs. **This sound**: knobs and pedals mapped to plugin parameters in this sound, with Learn and Suggest. **Everywhere, and each keyboard**: every pedal and button job, and each keyboard's knobs. **Learned**: everything a control was given to do. |
| **Keys** (bottom, optional) | An on-screen keyboard for trying sounds without a controller. |
| **Status bar** | Current file, CPU, sample rate, buffer size and latency, and warnings such as *N dropouts* (a plugin answered late), *N underruns* (the audio interface ran dry: a click or a gap) or *clock held by another app*. Either count climbing means the buffer is too small for the sound: raise it one step in **Audio...**. |

**New** starts an empty setup, and asks first when the current one has unsaved
changes. **Open...** opens a setup file.

An empty setup shows **Three steps to your first sound** in place of the
instruments: choose what the sound comes out of, say which keyboard you play
(or play the keys on the screen), and pick a sound. Each step is ticked as it
is done, and the steps go away with the first sound.

**Options** opens a window of the things set once, in five tabs. Each row
is a button or a tick with a line beside it saying what it does, so nothing
needs looking up; each is explained where it matters below.

| Tab | What is in it |
| --- | --- |
| **Sounds and plugins** (it opens here) | **Download sounds and plugins...** (StageRig's free sounds and plugins), **Windows plugins...** (installs or opens VST Environment), **Open the demo**, **Tell me when StageRig Sounds has new sounds**; your own sample libraries (**Add a .zip file...**, **Add a folder...**, **Remove** each); **Plugins...**; the General MIDI player's soundfont (**Choose a soundfont...**) |
| **Inputs** | **Your keyboards...**, **Pedals and buttons...**, **MIDI monitor...**, **Rescan MIDI devices**; how sounds change: **Let held notes ring through a program change**, what **Program changes pick** (a sound, the part or the song), **Free up memory** |
| **Audio and sync** | **Audio interface...**, **Outputs and master effects...**, **Mixer...**, **Shared effects...**, MIDI clock to each MIDI device, **Follow a MIDI clock**, **Ableton Link** |
| **The show** | **Pre-show check...**, **Print the sound list...**, **Record the gig** |
| **StageRig** | **Start StageRig when the computer starts**, **Size**, **Language**, **Colours**, **Check for updates once a day** |

**Open the demo** opens a set list of songs made with the free sounds, to
play and take apart; it needs the free plugins (**Download sounds and
plugins...**) first. What you have open is saved before it goes: a setup
with a file to its file, one never saved as *Before the demo <date>* beside
StageRig's settings. The demo is a fresh copy each time, *StageRig Demo* in
the same folder, and takes whatever keyboard is plugged in.

Pressing **Options** again brings the window forward; Escape closes it, and
it opens on the tab you last used.

Ready sounds come from the sound packs, from the free-plugins pack (its own,
made with the plugins in it, under its `Sounds` folder) and from **My
sounds** beside the settings.

**Options ▸ Sounds and plugins ▸ Windows plugins...** is the way to plugins
made for Windows -- Kontakt, Pianoteq, Arturia, most commercial instruments.
They run through [VST Environment](https://github.com/dguedry/vstenv) (vstenv), a separate free app that installs
each from its maker's own installer and bridges it in. The button installs
VST Environment the first time (around a gigabyte; StageRig keeps working) and
opens it after that. Whatever it installs appears in StageRig by itself a
moment later, ready to add; the status line says so. See *Windows plugins*.

**Options ▸ Sounds and plugins ▸ Download sounds and plugins...** is StageRig Sounds: the sampled
pianos, electric pianos, band, drums, orchestra and choir, organs, world
instruments and hand percussion, and a set of
free synths and effects (Surge XT, Dexed, OB-Xf, a Juno, a pipe organ,
modelled pianos, setBfree, Dragonfly and more), each a pack you tick, with its size and whether it is installed, up
to date or out of date. **Download** fetches them into your home folder and
shows how it goes. You need not wait for it: **Continue in the background** closes
the window and the download carries on, quietly enough to keep playing (though
not during a show); the line at the bottom of StageRig says how far it is, and
the same menu item shows it again, with **Stop**. A download that stopped, or
that was running when StageRig closed, carries on next time with the packs not
yet finished. The
first time StageRig starts with none of them it asks, with **Not now** and
**Don't ask again**. When StageRig Sounds has new or updated packs, a
**New sounds** button appears at the bottom of the window, once per release:
it opens the same list with those ticked. StageRig reads the release's list of
packs once a run and daily after, and sends nothing; **Options ▸ Sounds and plugins ▸ Tell me when StageRig Sounds has new sounds** turns it off. The same packs come as the stagerig-sounds package, for
everyone on the computer (see *Install*); StageRig finds either. The free
plugins are looked for first, so a sound saved with one of them plays with
that copy even where the distribution has its own.

**Options ▸ StageRig ▸ Check for updates once a day** is on unless you turn
it off; the status line says so once, before the first check. StageRig looks once a day, and when a newer release
is out a button at the bottom of the window says so. Press it and StageRig offers
to install the new version with the computer's own software installer, which
asks for your password; StageRig plays on meanwhile, and when it is in, asks
whether to restart now or later (your setup comes back as it is). Nothing is
installed until you press that button, so updating stays something you do
after the show. Where StageRig did not come from its package repository (see
*Install*), and on Arch, the button opens the download page instead.
It sends the version, "linux", the distribution's name (*ubuntu*, *fedora*),
which of the StageRig Sounds packs are installed (*pianos*, *orchestra*) and a
random number made once for this computer, nothing else: no name, no setups,
no other plugins or sounds. The library's server keeps a scrambled copy of
that number for each day, which is how StageRig knows how many people play it
and which packs they use.
When the server cannot be reached, GitHub answers instead and nothing is
counted.

**Options ▸ StageRig ▸ Size** draws everything bigger or smaller: the
words, the buttons, the lists, in every StageRig window at once. Choose 110%,
125%, 150% or more when the screen sits far from you, or 75% to fit more on
a small one; 100% is the size it was designed at. Only the sizes your screen has room for are
offered, so the window's buttons never end up off its edge, and a window
that would be taller than the screen is brought inside it. Bigger means
less fits: at 150% a 1920 x 1080 screen holds what a 1280 x 720 one does at
100%. Plugins' own windows are the plugins' and keep their size. The choice
is remembered.

**Options ▸ StageRig ▸ Language** is the language of StageRig's windows and
the tablet: **Automatic** (the computer's own, when StageRig has it),
**English**, **Français** or **Deutsch**. It takes over
at once, in this manual too, and what is playing goes on. A chart or notes
not saved yet are asked about first. To help translate, or to put a wrong
word right, see `Translations/README.md` in StageRig's source.

**Options ▸ StageRig ▸ Start StageRig when the computer starts** makes the
computer an instrument you switch on: StageRig opens by itself as soon as
you are logged in, with the setup you had open. If the computer asks for a
password first, turn on *automatic login* in the system's own settings
(usually under **Users**), and then the power button is all there is.
Untick it to go back; it is a small file in `~/.config/autostart`, which is
how Linux desktops start things at login, and it needs no administrator's
password.

**Options ▸ StageRig ▸ Colours** chooses how StageRig looks: **Calm** (nearly black,
soft blue, amber only on what is live now), **Vivid** (deep blue and bright
amber, as in the StageRig picture) or **Classic** (plain dark grey with one
blue). The windows change at once; the tablet takes the new colours the
next time its page is opened.

Starting up is simple: StageRig comes back on the same song, part, sounds,
tempo, chosen input and knob page, in the same window, and a keyboard switched on
late or plugged back in is picked up by itself and named in the status bar;
**Rescan MIDI devices** is only a fallback. A backing track comes back armed, never
running. [The boot playbook](BOOT_PLAYBOOK.md) has the full checklist.

Where a control is set, in one line: every pedal, wheel, knob and button
is in the **CONTROLS** panel, under the instruments. Its **This sound**
tab is a pedal, wheel or slider that moves one plugin parameter in this
sound (a MIDI mapping); its **Everywhere, and each keyboard** tab is the
jobs of the rig -- the set list, the track, the tempo, the loop, an
output's volume -- and, under each keyboard's name, its sounds, knob pages
and, on a plain MIDI keyboard, its knobs. What the keyboard's eight knobs
turn on an instrument is its **Physical knobs** button. Which keyboards are
connected and how StageRig talks to each is **Your keyboards**.

**Out**, beside the tempo, is the level going out of the first output, after
its effects and its level, in every view: green up to -12 dB, amber to -3 dB,
red above, and the mark at its end stays lit for a moment after a clip. The
level itself is set in **Options ▸ Audio and sync ▸ Outputs and master
effects...**. On a narrow window, where the toolbar has no room, it is left out.
**Options ▸ Audio and sync ▸ Show the output's level in the toolbar** hides it.
The tablet shows the same level as two thin lines along the bottom of its top
bar, red for a moment after a clip; tap the setup's name there and untick
**Show the output's level along the top bar** to hide it on that tablet.

**Tail** is how many seconds the previous sound keeps sounding after a
program change, so releases and reverbs fade instead of being cut. Drag the
bar beside the word, from 0 to 20 seconds in half-second steps; four seconds
is a good default.

**PANIC** sends all-notes-off to every instrument and MIDI device, and stops
the backing track. Use it if a note hangs, or when a song has to stop now --
the tablet's PANIC does the same.

Under the toolbar a line says where the show is: the set list and how far
through it, the song, its part, and the sound each input is on (or *No song
in play*).

The panes are separated by thin dividers (three dots in the gap). Drag one to
give a pane more room, and the widths are remembered. Dragging the Songs
divider well past its narrowest hides the Songs panel; the **Songs** button
in the toolbar brings it back. A narrow window squeezes
the panes for the time being and spreads them out again as it grows.

## Inputs: keyboards, and audio

*On video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) adds pads, pedals and a
footswitch to an input.

An input is a keyboard, usually. **+ Add** under the list offers **Keyboard
(MIDI)** and **Audio input (microphone, guitar, hardware synth)**.

An audio input's sounds are effects -- there is no instrument to load, the
signal is the instrument -- and in every other way it is an input like the
others: it has 128 sounds, it changes them from a footswitch, a song or the
tablet, its effects take MIDI mappings, and a program change leaves the
outgoing effects to ring out for the tail. See *Audio inputs* below.

The songs' MIDI files play into an input of their own, the **Backing
track**, made by StageRig when the first MIDI file is added to a song. It has
no device or channel and nothing you need to set, so it has no row in the
list: what plays each part of a file is chosen in the song's **Parts and
backing track...** window (see *MIDI files* under *Backing tracks*). **+ Add ▸ Show
the backing track's instruments here** gives it a row, for the few things
that window does not have.

Each keyboard input has, below the list:

- **Name** -- what the input is called everywhere: in the songs, on the
  tablet, on the printed list. Type in the box.
- **MIDI device** -- any MIDI device the system can see (USB or DIN).
  **Find it: play a key...** under it finds the keyboard for you: press it,
  then play any key within twenty seconds, and the device the note came from
  is chosen (click the button again to stop listening). Use it when a
  keyboard shows up as several devices (a Studiologic SL as *SL CTRL*, *SL
  DAW* and *SL LINK*): only one of them carries the keys.
  A keyboard plugged in after starting is picked up by itself. A device is
  known by its name, so if a saved device is missing, the list shows it as
  *(disconnected)* -- even when another keyboard has since taken its place in
  the system -- and the input reconnects when it returns. To play another
  keyboard on that input, choose it in the list.
- **Add a controller...** -- other MIDI devices that belong with this
  keyboard: a pad or knob box (an Akai LPD8, a Korg nanoKONTROL), a MIDI
  footswitch. Tick each in the list. What they send arrives as if the
  keyboard had sent it, moved to the keyboard's channel whatever channel the
  box is set to, so everything that listens to the keyboard listens to them
  too: **Learn MIDI** in the mappings, the knobs taught in the Controls
  panel, the pedal jobs (next song, next sound, tap tempo), and Sound
  Change. A pad box's pads play notes like keys. Its program changes are
  moved to the keyboard's channel too -- unless **Arrive on** names a channel
  or says *Any channel*: then they keep the channel the box sends them on, so
  **Arrive on** *Ch 2* takes only the program changes the box sends on
  channel 2. The button then names them
  (**Also: LPD8**); one that is not plugged in is marked *unplugged* and
  joins in again when it is. Untick it in the same list to take it off.
- **Channel** -- **All channels** takes everything the device sends, or pick
  one. Two inputs can share one physical keyboard by taking different
  channels, which is how a single controller drives both a left-hand and a
  right-hand sound.
- **Respond to Program Change** -- untick for an input whose sounds you want to
  change only by hand. A program change that gets through picks this input's
  sound of that number, or -- with **Program changes pick the part** or **the
  song** chosen under **Options > Inputs** -- the part of the song in play
  or the song in the set list (see *What a program change changes*).
- **Arrive on** -- which channel this input's Program Change messages arrive
  on. *Same as notes* is the default and is right for most keyboards. Some
  workstations send program changes on a fixed channel instead of the one they
  play on: a Roland Jupiter-50 sends its registration changes on channel 16
  while its parts play on 1, 3 and 4, so **Arrive on** *Ch 16* lets its
  front-panel buttons select StageRig sounds. *Any channel* accepts sound
  changes from anywhere on that MIDI port: the setting to try when they are
  not getting through and you do not know what the keyboard sends.
  A named channel also applies to the keyboard's added controllers: only
  program changes they send on that channel get through.
- **Hide on Stage, Perform and tablet** -- for an input with nothing to read
  or turn on stage: one that only passes program changes on to a pedal board
  or a switcher, say. It still works exactly as before; it is only left out
  of the Stage and Perform views, the line at the top of the window and the
  tablet. The list of inputs marks it *not on stage*.
- **Mute its notes** (a keyboard input) -- the keyboard's notes are not
  played, for when you are using the keyboard's own sounds and do not want
  StageRig's under them. What it was holding is let go. Its pedals, knobs
  and program changes go on working, so a sound can still be chosen while it
  is muted. The list of inputs marks it *muted*, and the setup keeps it.
  The tablet has the same switch: **Mute** beside each keyboard's name, red
  and reading **Muted** while it is on.
- **A light on each input** in the list blinks whenever MIDI arrives on it,
  from the keyboard or from a controller added to it. No blink when you play:
  the keyboard is not reaching this input -- look at its **MIDI device**. A
  blink but no sound: it arrives, and something further on is the matter (the
  **Channel**, or a sound with nothing in it).
- **The MIDI monitor** (**Options ▸ Inputs ▸ MIDI monitor...**) lists every
  message your inputs hear as it arrives: the input, the device it came from,
  the channel it was sent on, what it was (*Note on C3*, *Controller 64
  = 127 Hold Pedal*, *Program change 5*) and what became of it. That last
  column is the one to read when something does not respond: *moved to ch 3*
  for an added controller's message taken to the keyboard's channel;
  *accepted* for a program change that got through; *ignored: Arrive on
  wants ch 2* or *ignored: Respond to Program Change is off* for one that
  did not; *not this input's channel* for anything else on a channel the
  input is not set to. **Pause** holds the list still to read it; **Clear**
  empties it. It shows only devices that belong to an input: one that is on
  none is not heard at all.

  ![The MIDI monitor](images/midi-monitor.png)

  *A keyboard on channel 1 with a pad box added, and **Arrive on** set to
  Ch 2: the pads' notes are moved to the keyboard's channel, and only the
  program change sent on channel 2 is accepted.*
- A keyboard that speaks MIDI 2.0 is heard as MIDI 2.0 by itself: its knobs,
  pedals, pressure and pitch bend arrive at full resolution instead of in
  MIDI 1.0's 128 steps, so a slow sweep of a mapped knob, a keyboard knob or
  an output's fader moves smoothly rather than in small jumps. The plugins
  are still sent MIDI 1.0, which is what nearly all of them understand, so
  velocity reaches them in 128 steps either way. **Hear as MIDI 1.0**, on
  the keyboard's row in **Your keyboards**, is for one that misbehaves when
  heard as MIDI 2.0; it is about the keyboard, so it covers every input that
  plays from it. On Linux this needs a kernel and ALSA new enough to speak
  MIDI 2.0 (Linux 6.5 and ALSA 1.2.10 or later); on macOS and Windows it
  depends on the system's own MIDI 2.0 support. Not yet tried with a real
  MIDI 2.0 keyboard: tell us how it goes.
- **Output** -- which output this input's sound goes to. See *Outputs and
  master effects*.

**- Remove** takes an input and all its sounds away, and asks first. There
is no fixed limit of two; add an input for a pedalboard, a second tier, or a
drum pad.

### Another keyboard in its place: its controls

**Controls...**, beside *Add a controller...* under an input, lists every
controller the setup gives a job to on that keyboard: the sounds' mappings,
the knobs of the sounds' own panels, the keyboard's knobs and buttons, the
pedal jobs, the parts' triggers. Each says what it does ("Cutoff in 12
sounds; the Next song pedal"). Give each a name -- *Expression pedal*,
*Sustain* -- and it is easier to find again.

When the keyboard is swapped for another -- a borrowed one at a festival, a
new one at home -- its pedal or knob may send a different number. Instead of
changing every sound, press **Teach** beside the controller and move that
control on the new keyboard: from then on it does what the old one did, in
every sound and every job. The row then says *comes from CC 4*; **Undo** puts
it back, and **Hear every controller as it is again** forgets them all, for
when the old keyboard is back. A controller with no job in the setup -- an
expression pedal that goes straight to the plugins -- can be added with
**Add one** and taught the same way. It is all saved with the setup.

### Audio inputs

An audio input has, in place of the instruments:

- **Audio channels** -- which of the interface's inputs it listens to: one
  channel (mono, sent to both sides) or a pair. The list offers the channels
  that are open in **Audio...**; if it says no input is open, choose an input
  device and tick its channels there first.
- **Control MIDI device**, **Channel** and the Program Change settings work as
  for a keyboard. Program changes step through the sounds the way they step
  through sounds on a keyboard; controllers drive mapped effect parameters, the
  tap pedal, the song footswitches and an output's volume. Notes are passed to
  the effects too -- a vocoder or harmoniser wants them -- though there is no
  instrument here to play them.
- **Follows (for Harmony, Vocoder)** -- a keyboard input whose keys this
  input also hears, or another audio input -- a guitar -- whose chords it
  hears, so a singer's Harmony or Vocoder follows the chords played there
  (see *Harmony and Vocoder: a voice that follows the keys*, under
  Effects). The keyboard or guitar still plays its own sound; renaming it
  keeps the link. (none) hears only the control MIDI device above.
- Each sound has an **INPUT TRIM** (in the header of the effects panel) and
  its effects, added with **+ Add effect**. A sound with no effects passes
  the signal straight through at its trim.
- A **level meter** shows what is arriving, before the trim: in the input's
  row, beside the trim, on the stage display and on the tablet. Green to
  -12 dB, amber to -3, red above, and a mark that stays lit for two seconds
  after the signal touches full scale. Set the interface's gain so the loudest
  you play stays out of the red; the trim is for balancing sounds, not for
  rescuing a hot input.

The tablet's **GUI** button opens an audio input's effects the way it opens a
keyboard's instruments.

### The tuner

*On video:* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) adds a guitar as an audio input, tunes it,
gives it sounds, input effects and a shared reverb, and opens the mixer.

An audio input's effects panel has a **Tuner** button beside its meter. Play
one string or one note: the window shows the note (A2, E4...), a needle
that leans left when you are flat and right when you are sharp, and the
cents and hertz. It turns green within 3 cents. It hears the low B of a
five-string bass and up to about 1.5 kHz.

A footswitch can open and close it: **Pedals...** has **Tuner on / off**,
taught like every other pedal. Pressed on an audio input's own controller it
tunes that input; pressed anywhere else, the first audio input.

**Silence the sound while tuning** (on unless you untick it) keeps the
audience from hearing you tune: while the window is open the input's sound
gets nothing -- a reverb or delay still rings out -- and closing the window
brings it straight back. The tuner listens only while its window is open.

## Sounds

The middle column is the 128 sounds, numbered the way your keyboard's
Program Change messages are (000-127), and the same numbers appear everywhere
StageRig names a sound. One in **bold with an instrument count** has
something in it: the count is green when the sound is loaded, orange while a
plugin of it is loading, and grey when it is not loaded. An audio input's
sound says *straight through* or how many effects it has.

- **Click** a sound to make it current and edit it.
- **Name** it in the box below the list. Names appear in the list and make a
  set list readable from a distance.
- **Copy** / **Paste** duplicate a whole sound, including plugin state, to
  another number. This is the fast way to make a variation of a sound.
- **Move...** puts the sound at another number, to put a sound set in order.
  Choose the number: an empty one takes it, and a sound already there swaps
  places with it. The songs and their parts follow, so every song still
  plays what it did, and the keyboard stays on the sound. A program change
  from a keyboard or a sheet-music app picks by number, so send the new
  number to get it there. Moving reloads the two sounds as they are saved:
  a level changed only for the part in play goes back to the sound's own.
- **Clear** empties a sound, and asks first. **Paste** does not ask: it
  replaces whatever was at that number.

Every sound with something in it is loaded at start and kept loaded, so
program changes are instant. That costs memory: each plugin is a full copy,
unless it is a shared instrument (see *One plugin, many sounds*).
If the computer runs short -- less than about 1.5 GB left -- StageRig stops
loading more and says so; what is loaded stays, and the rest loads when you
choose it.

**Options ▸ Inputs ▸ Free up memory**
(off by default) is for a computer that cannot hold the whole set. A sound
then loads when you choose it, which takes as long as its plugins need
(Kontakt is several seconds), and is unloaded once you change to another.

**Options ▸ Inputs ▸ Let held notes ring through a program change** (on by default)
means a program change leaves whatever you are holding to the previous
sound: keys still down and the sustain pedal keep sounding there, following
the wheels and pedals, until you let go. New notes go to the new sound from
the moment of the change. Turn it off for a clean cut at the change --
percussive sounds, or a switch you want to land exactly on the beat.

**Tail** (in the toolbar) is how long the outgoing sound keeps sounding after
that -- after you let go with the option on, after the change with it off.

### Find a sound

**+ Add instrument... ▸ Find a sound...** searches every sound on this
computer at once: the ready sounds, the sampled instruments, every plugin's
own built-in programs, and the sounds your plugins have in files -- Surge XT's
and OB-Xf's patches, Odin 2's presets, every voice of Dexed's DX7 cartridges,
WJ-8000's banks, VST3 presets, the makers' NKS sounds, and the ones you kept
under an instrument's **Presets...**. Type words from a sound's name, a plugin,
its maker, a sample library or a kind of sound, in any order: *warm pad*,
*dx7 bass*, *surge keys*, *zynaddsubfx strings*, *black and blue*. Every word
must be somewhere in the sound's name, its plugin or maker, its kind, the
library or pack it is in, or the maker's groups and tags; the
ones whose names start with your words come first, and ready sounds before the
rest. The first menu beside the box keeps to one plugin's sounds, or to only
the ready sounds or only the sampled instruments, each with how many it has;
the second keeps to one kind (Bass, Pads...).

Return, a double click or **Add to this sound** puts the one chosen into the
sound you are editing: a ready sound as **Ready sound** opens it, anything
else as a new instrument playing it, which loads and then takes the sound. An
empty sound takes its name too. The window stays open, so you can add a layer
after it; take one out with its X.

**Favorites.** Each ready sound, your own in *My sounds* included, has a star
at the end of its line. Click it, or press **Ctrl+D** on the line chosen, to
make that sound a favorite; again to take it out. **Favorites**, at the top
right, shows only those, and typing searches just them. They are also first
under **+ Add instrument... ▸ Ready sound**, in a **Favorites** menu of their
own. A plugin's own presets have their stars in its **Presets...** instead
(see *A plugin's own presets*). A star belongs to the sound's file: rename or
move the file and it is lost.

The list fills in as it looks: what is quick to read at once, the plugins'
files a moment later. Some sounds are known only to the running plugin: its
built-in programs, and the sounds a CLAP plugin lists of its own (the
standard way a CLAP tells its host where its sounds are: Surge XT lists
nearly 3,000). So StageRig runs each plugin once, by
itself in the background, to ask: on its own, half a minute after it
starts and whenever a plugin is installed or updated, waiting while the rig
loads its sounds. Windows plugins come last, since each one starts Wine and
takes longer. The answers are kept in *Program names.json* beside the
settings, so Find a sound has them at once; opened while plugins are still
being read, the line under the list says whose, and their sounds come in as
each is done. A CLAP plugin's sounds are in its **Presets...** too. Plugin sounds
are not set to one loudness as ready sounds are: click **Match** beside the
instrument's level once it is in, and play for a few seconds.

Not every sound is listed. Some plugins give StageRig no way to see their
sounds: Kontakt's instruments and Serum 2's presets, for example, show only in
the plugin's own window. Add the plugin as an instrument and choose the sound
there; the sound you are editing keeps it.

### Find a plugin, and favorite plugins

With many plugins installed, the menus by maker get long. **+ Add effect... ▸
Find an effect...** lists every effect plugin on this computer in one window:
type and the list narrows to the ones with every word you typed in their
name, maker, format or kind ("reverb", "calf comp", "valhalla"), whichever
maker's menu they are in. Up and Down move through the list; Return or a
double click adds the one chosen to the effects the window was opened from,
and the window stays open for the next. **+ Add instrument... ▸ Plugin
instrument ▸ Find a plugin...** does the same for instruments.

Every line has a star at its end. A click on it, or Ctrl+D on the line
chosen, makes that plugin a favorite; the same again takes the star away.
Favorites come first in the menus, under **Favorites** above the makers, for
instruments, effects and MIDI effects alike, so the few you use most are one
click away. The window's **Favorites** button shows only those. A star is for
the plugin in one format: star Surge XT's VST3 and its CLAP stays where it was.

**Rating plugins for other players.** **Rate...** in this window (or a right
click on a line), and **Rate...** in the **Plugins** window for the plugin
selected there, rate a plugin from 1 to 5. The Plugins window's **Rating**
column shows each plugin's average, how many rated it and your own rating; a
click on its heading puts the best rated first. Ratings are shared through the
StageRig library, together with those given in VST Environment, one per
computer and without your name; take yours back the same way. How players rate
a plugin shows on its line here (*rated 4.3/5*) and after its name in the Add
menus; a long Add menu also lists up to eight of the best rated near its top,
under **Best rated by players** (3.5 or better, counting how many rated them). **Best rated**, beside the search box, puts the best rated first: a
plugin rated well by many players comes before one rated once, and one nobody
has rated sits in the middle, above those many found poor. Ratings go with the update check (Options ▸ StageRig): the library
takes them only from computers it has heard from, and StageRig fetches
everyone's ratings every few hours while the update check is on.

### Ready sounds

A ready sound is a whole sound in a file: its instruments, their splits
and layers and levels, its effects, its knob mappings. **+ Add instrument...
▸ Ready sound** lists the ones on this computer by kind of sound (Pianos &
Keys, Strings, Organs...), each with what makes it in parentheses: the
plugin, *Warm Pad (Surge XT)*, or *sampled* for sampled instruments. Pianos & Keys, the
longest, is laid out by instrument (Acoustic pianos, Electric pianos, Clavinets
and harpsichords), and a sound that comes in several variations has them in a
menu under its name. A sound with a panel of knobs made for it (the modelled
pianos, the Rhodes, the tonewheel organs) says *knobs* at the right, and **With
on-screen knobs**, at the top, lists just those. Choose one
and it becomes the sound you are on, named after it. From there it is an ordinary sound: change anything.

When the sound you are on already has instruments, StageRig asks which:

- **Add alongside** adds the ready sound's instruments to the ones already
  there, each on a row of its own, with their own effects, knob mappings and
  actions. This is how to layer: open the same ready sound twice and set one
  row's transpose to -12 for octaves, or put a pad under a piano, then balance
  the rows' levels. The sound keeps its name and its effects on the whole sound;
  the ready sound's own effects on its whole sound are left out (they would
  change yours too), and the status line says so.
- **Replace** puts the ready sound in its place: its instruments, effects and
  mappings go. There is no undo.

[StageRig Sounds](#free-sampled-instruments) comes with 88, made from its
instruments and all set to one loudness, so changing from one to the next
does not jump in level -- *Concert Grand*, *String Section* (violins, violas,
cellos and basses across the keyboard), *Rhodes with Bass Split*, *Brass
Section*, *Church Organ*. A few use instruments from two packs; until both are
installed, the menu says what the sound needs.

**Save this sound as a ready sound...** (in the same menu) keeps the sound you
are on as one of your own, in `My sounds` beside the settings, listed under
its kind from then on. **Open a sound file...** opens one from anywhere -- a
sound another player gave you, say.

A sound keeps each plugin's settings as they were when it was saved, so it
plays only where its plugins are installed. Opening one that needs something
missing says what: an instrument is kept, and plays once its plugin is
installed; an effect is left out. A sound made with a plugin you do not have
(another player's Kontakt instrument) cannot be made to play without it. The
reverbs in StageRig Sounds' ready sounds are Dragonfly's, and Calf's where a
Linux has no Dragonfly (Fedora): the `stagerig-sounds` package brings them.

When something is missing and it is one of the free plugins the
distributions package, the message has an **Install them** button: the system asks
for your password, StageRig installs the package, looks for the new plugin
itself, and opens the sound again, whole. A plugin that is not packaged for
your Linux (Surge XT on Debian, OB-Xf anywhere but Arch) is pointed to on its
maker's page; a paid plugin (someone's Kontakt instrument) is simply missing.

#### The community library

**+ Add instrument... ▸ Ready sound ▸ Community library...** opens the sounds
other players have shared -- at <https://stagerig.org/library> in a browser,
or in this window. Each says what it plays through and marks what this
computer does not have, before you fetch it. Near enough counts: a sampled
instrument the sound names that this computer has under another name -- a
Salamander piano, when the sounds package's Accurate-Salamander Grand Piano
is here -- plays in its place and the status line says so, and a plugin the
sound names by a path on the computer it was made on is found by its name.
A plugin the sound has in one version and this computer in another -- a
sound made with Dexed's VST3, played here by its LV2 -- plays the same sound,
carried over when the plugin keeps it the same way in each version, which
those made with JUCE do (Surge XT, Dexed, Vital and many more); one that does
not keeps its own default sound and the status line says so.

Sets of effects are shared in the same library: see
[Ready effects](#ready-effects-a-set-of-effects-kept-as-it-was-set).
Where nothing near enough is here, the sound still opens and asks: for each
instrument it named that this computer lacks, pick one of yours to play it
with -- your sampled instruments of its kind first, then every instrument
plugin -- or leave it out; the sound's levels, ranges and effects stay as
they were. Leave **Remember these choices** ticked and the pairing is kept
(`Stand-ins.json` beside the settings): the next sound that names the same
instrument opens with your choice, without asking, and the library shows it
as playable. A plugin is known by what identifies it wherever it is
installed -- a VST3's class id, a CLAP's id, an LV2's address -- so a sound
finds it under any file name, bridged from Windows or not. **Use in <sound>** puts it in
the sound you were on (and keeps it under Ready sound, in `My sounds/
Community`); **Keep for later** only keeps it. **Install what it needs** does
the same as above for its missing free plugins; a sound made with a Windows
plugin says so, and the button leads to VST Environment instead (see *Windows
plugins*).

**Notes on a sound.** Choose a sound in the library and what players wrote
about it shows on the right: how it plays, what it suits, what it wants
turned up. Anyone can read them. Signed in, type a line in the box under them
and press **Post**; a note is 500 letters at most, and shows with your first
name. Whoever shared the sound can **Answer** each note once -- it is not a
conversation, only a word back. **Remove** takes back a note of yours, and
**Report** tells the library's keepers about one that should not be there.
For talk about anything else -- requests, help, your own setups -- the
library's web page links to StageRig's discussions.

**Sample libraries a sound needs.** A sound made with a sampled instrument
carries its settings, never its recordings: you need the same sample library
on your computer. The library says which one -- *Felt Piano (from the
library "Quiet Felt": not installed)* -- and, when the sharer gave its web
page, **Get what it needs from its maker...** opens it. Download the library
there, then **Options ▸ Sounds and plugins ▸ Add a .zip file...** (or **Add a
folder...**), and the sound finds its instrument: by its name, and where two
of your libraries have an instrument of the same name, the one in the
library the sound was made with. Nothing has to go in a particular place.
An instrument from StageRig Sounds is found the same way and comes with
**Download sounds and plugins...**. Where the library is not here but you
have an instrument like it, the row says which will play instead.

The rig is often offline. Browse the library at home on a phone or a laptop,
download the sound file, carry it over, and open it with **Open a sound
file...**; or fetch it on the rig while it is online, and it stays under Ready
sound when it is not.

To share a sound of your own: **Sign in to share...** -- with your Google
account, in your browser, or with a six-digit code the library mails you,
for which no account is needed (browsing needs no sign-in at all) -- then
**Share this sound...** or **Share a sound file...**. Give it a name, a kind and a sentence, and tick the box:
everything in the library is given to everyone, public domain (CC0), so
anyone can use it, change it and pass it on. Your first name (and an initial, when you signed in by mailed code) goes
with it, nothing else. The settings of its plugins go with it; the plugins themselves
do not, so share sounds made with free plugins where you can. The controllers
you taught it stay with you, all but the wheel and pedals, since another
player's keyboard has others. The same
goes for a sampled instrument: its recordings stay on your computer, and
only the sound is shared. When it comes from a library of your own, not from
StageRig Sounds, the form names the library and asks **Where to get** it:
give its web page, and players who lack it are sent there. (This is also why
a sound made with a library you may not pass on, such as one from
Pianobook, can be shared: nothing of the library leaves your computer.) **Report...**
tells the library's keepers about a sound that should not be there; it needs
a sign-in, like sharing. The window's search box looks in names, kinds,
plugins and who shared a sound, the box beside it narrows to one kind, and
**Refresh** asks the library again. Signed in, the sign-in button reads
**Sign out**. Stars are given on the library's web page.

A sound you shared says *shared by you*. Pick it, signed in, and two buttons
take Report's place: **Update with this sound...** puts the sound you
are on in its place, for everyone, keeping its stars and downloads (the form
offers its name, kind and sentence, to keep or change), and **Remove it...**
takes it out of the library. Players who already fetched it keep their copy
either way. The same can be done at <https://stagerig.org/library>: **Edit**
on your sound changes its words, or replaces its file with one you saved.

### Grouping sounds

Each sound can carry a group: **Organs**, **Strings**, **Brass**, whatever
suits your show. Type it in the box under the sound name, or press the small
button beside it to pick a group already in use on that input.

A group is a label, not a folder: a sound's number is fixed, because that is
what your keyboard sends, so grouping never moves or renumbers anything. It
makes 128 sounds findable: the tablet's Sounds tab shows a row of group
buttons to filter by, and the printed list prints each group as its own
section. Groups belong to an input, so both keyboards can have their own
"Keys". Sounds with no group are never hidden: the tablet lists them under
**Ungrouped**, the printed list under *Other*.

## Instruments inside a sound

Each instrument is one lane of the sound (a slot, in plugin-host terms), and
the notes go through it in this order:

```
the instrument's notes -> [ MIDI chain ] -> the sound -> [ effects ] -> gain, pan
```

- **The sound** is a plugin instrument; a MIDI device -- a hardware synth or
  module, a lighting controller -- played through a MIDI port (see *MIDI
  devices*); the built-in **General MIDI player**; **another keyboard's
  sound**, which hands the notes to one of that input's sounds by name,
  or to whatever it is playing; or a **shared instrument**, one plugin
  loaded once and played from many sounds, each on its own channel (see
  *One plugin, many sounds* below).
- **The MIDI chain** works on the notes before the sound hears them: MIDI
  effects (an arpeggiator, a chord generator), and MIDI devices that should
  play along. See *An instrument's MIDI chain* below.
- **The effects** work on the sound -- see *Effects*.

The instrument's own controls come first: its key and velocity ranges,
transpose, curve and channels decide which notes enter at all. Left to right:

| Control | What it does |
|---|---|
| **Checkbox** | Turns the instrument on. Off is silent but stays loaded. |
| **Icon** | The plugin's own icon where it has one, otherwise a coloured badge with its initials. |
| **Name** | Plugin name and format, and the sound it was given with **Presets...** (`Super 8: Moon Harp`). Red means it failed to load; hover for the reason. |
| **Presets...** | The plugin's sounds, from wherever StageRig can find them, to try while you play and keep one in this sound (see *A plugin's own presets* below). Plugins only. |
| **Physical knobs** | What the keyboard's eight knobs turn on this plugin, shown as the eight knobs, and how its keys light. The same on any keyboard and in every sound with the plugin (see *Keyboards: knobs, buttons, screens and lights*). Plugins only. |
| **Window** | Opens the plugin's own window. Shows **Reload** instead if the plugin crashed and was left off (see *When something fails on stage*); a MIDI device has **Device...** here, the General MIDI player **Presets...**. |
| **X** | Removes the instrument, and asks first. |
| **LEVEL** | Level of this instrument, applied after its effects, from -60 to +12 dB. Double-click for 0 dB. A MIDI device shows it (with **PAN**, **TO OUTPUT** and its effects) only once its audio comes back on interface inputs (see *MIDI devices*). |
| **Match** | Beside the level: brings this instrument to the same loudness as your other sounds. Click it and play as you would in a song; after about five seconds of sound it is turned up or down, by up to 30 dB, and the level stays at 0 for you to set by taste. Lit once it is matched: click again to match it again or put it back as it came. A sampled instrument is matched by itself, from its files, a moment after you add it. Sounds saved before this are left as they are. |
| **PAN** | Stereo position, *centre*, `L 40`, `R 25`. Double-click for centre. |
| **TRANSPOSE** | Shifts this instrument's incoming notes in semitones, up to three octaves either way; `+12 st` is an octave up. (A song's **Transpose** is a different thing: it shifts every keyboard for that number. See *Making a song*.) |
| **FROM CHANNEL** | Which MIDI channels this instrument takes notes from: *All channels*, normally, or any set of them: the first channel you pick means that one alone, each pick after it adds or removes one, and unticking the last goes back to all. With the input on *All channels*, one sound can give each channel its own instruments -- see *Routing by channel* below. |
| **TO CHANNEL** | Which channel the instrument itself is on: *Same channel* as the notes came in on, normally. Set one for a hardware synth, or a multitimbral plugin such as Kontakt with a sound per channel. A shared instrument is always on a channel of its own. |
| **TO OUTPUT** | Shown when the setup has more than one output. Which output the instrument plays on: *The keyboard's*, normally, or one of its own -- the piano on 1-2 and the organ on 3-4 from one keyboard, so the desk balances them. On its own output it goes there straight after its own effects, level and pan: the sound's effects and the keyboard's input effects are not on it, though it still reaches the shared effects. |
| **KEY RANGE** | Two handles: the lowest and highest key that reach this instrument. The caption spells the range out. |
| **VELOCITY** | Two handles: the softest and loudest note-on that reach this instrument. |
| **VELOCITY CURVE** | Reshapes how hard your playing appears to the plugin, from *100 % softer* through *linear* to *+100 % louder*. **Draw...** beside it draws the curve by points (see below); the bar then bends that drawing, for a quick softer or harder, and its middle reads *drawn curve* instead of *linear*. |

### A plugin's own presets

**Presets...** on an instrument lists every preset StageRig can find for that
plugin, in one place, whoever made it:

- **Kept by you** -- presets you added with **Keep the preset playing now...**
  (below).
- **The plugin's own presets** -- the list a plugin gives its host, where it
  has a real one (LV2 plugins' presets, many synths).
- **VST3 presets** -- the standard preset files a plugin's maker installs
  (`VST3 Presets/<maker>/<plugin>`, on Linux and inside the Wine prefixes).
- **The maker's patch files** -- for Surge XT, its factory and third-party
  patches and the ones you saved in its own window (`Surge XT/Patches` under
  Documents), as the maker groups them; its CLAP version lists them too.
- **DX7 cartridges** -- for Dexed (below).
- **DW-8000 banks** -- for WJ-8000 (below).
- **The maker's NKS presets** -- for Native Instruments' plugins and the many
  labelled *NKS ready* (Super 8, Spitfire, Audio Modeling's SWAM and more),
  with their banks and kinds. StageRig finds these by itself, a minute or so
  after it starts.

A plugin whose maker gave it no NKS presets may still have a library someone
else made: players share them, free, in the *NKS User Library* on Native
Instruments' community site, and some are sold. Download one, unpack it into
the `Sounds` folder beside the settings (in a folder of any name), and start
StageRig again: its presets are listed like the maker's own. You need the
plugin itself. These libraries are made for a plugin's VST3 version; Surge
XT's also load into its CLAP and LV2 versions, and so do those of any plugin
that keeps its presets the same way in each. Where a plugin's other version
lists none, use its VST3 version.

A plugin with only a few presets shows them all. One with many shows them a
group at a time, as its maker groups them: a library (one Kontakt plays
several), then its banks, and a bank too long to read through by kind
(*Piano / Keys*, *Bass*). Click a group to go into it; the line at the top
(*<  All presets*) comes back out. Each group says how many presets it holds,
and the list opens in the group of the preset playing now.

Type to search every group at once (`pad warm`, `bass analog`); each preset
found says which group it is in. Click a preset, or walk the list with the
arrow keys, and the plugin plays it at once, so you can try presets while you
play. The sound keeps the last one chosen, and the instrument's row shows its
name (`Super 8: Moon Harp`). **The preset before** at the top puts back what
the plugin had when the list was opened.

**Favorites.** Click the star at the end of a preset's line (or right-click it,
or press **Ctrl+D** on the line chosen) to make it a favorite: its star is lit
wherever you meet it again, in any cartridge, bank or folder. **Favorites**,
beside the search box, shows only your favorites for that plugin, from every
group at once, each saying where it is; typing searches just those. Click the
star again to take one out. Favorites are kept a list per plugin, in the
settings. The tablet's sound list has the same stars and a **★ Favorites**
button: a star tapped on either one shows on the other.

**Keep the preset playing now...** is for a plugin whose presets StageRig
cannot list -- Kontakt's instruments, for one. Choose it in the plugin's own
**Window** as usual, then keep it under a name: from then on it is in that
plugin's list, for any sound. Right-click a kept preset to remove it. Kept
presets live in the `Sounds` folder beside the settings, a folder per plugin;
copy it to take them to another computer.

**DX7 cartridges.** For Dexed, **Presets...** lists every voice of every
cartridge (`.syx`, 32 voices each) by name, in StageRig's own list, without
opening Dexed's window. Cartridges of your own go in Dexed's cartridge folder
(`~/.local/share/DigitalSuburban/Dexed/Cartridges`, or under `$XDG_DATA_HOME`
when that is set; for the Windows Dexed,
`AppData/Roaming/DigitalSuburban/Dexed/Cartridges` in its Wine prefix), in
subfolders if you like, and are listed the next time you open **Presets...**.
Picking a voice gives Dexed that cartridge and voice, and the sound keeps it,
cartridge and all, so it plays the same on a computer without the file.

Some DX7 sounds are also ready sounds, under **+ Add instrument ▸ Ready
sound**: an electric piano, a bass, brass, bells and more.

**DW-8000 banks.** WJ-8000, a free copy of the Korg DW-8000, numbers its 64
programs (11 to 88) and gives them no names, so its own list is empty in
**Presets...**. Put DW-8000 bank files (`.syx`, 64 patches each) in
`~/.local/share/stagerig/DW-8000 banks` (under `$XDG_DATA_HOME` when that is
set), in subfolders if you like, and **Presets...** lists every patch under
**DW-8000 banks** by its bank and number -- *Bank A 11* to *Bank A 88* -- the
next time you open it; an empty slot is called *INIT*, which **Hide INIT presets**
leaves out. Picking a patch gives WJ-8000 that whole bank, in place of the 64
it had, with that patch playing, and the sound keeps it, so it plays the same
on a computer without the file.

A preset chosen here is the plugin's whole state, as if picked in its own
window: change it there afterwards and the sound keeps the change. VST3
presets load into the plugin's VST3 version; NKS presets into that one, and
into a CLAP or LV2 version that reads them the same way (Surge XT's do).

**The knobs follow the preset.** A plugin that holds many instruments --
Kontakt above all -- has no one set of knobs: each instrument inside it puts
its own controls on them. When a preset comes from the maker's list, the
keyboard's knobs, the Stage view and the tablet take that preset's own pages
(its maker's names, in its maker's order), so two sounds with two Kontakt
instruments each have the right knobs. An instrument chosen in the plugin's
own window and kept with **Keep...** has no such pages: StageRig picks from
the parameters the plugin shows, and **Physical knobs** on the instrument is where you
lay them out and name the layout (one per instrument inside the plugin,
chosen per sound).


**+ Add instrument...** asks which kind:

- **Plugin instrument** -- your instrument plugins, grouped by manufacturer.
- **MIDI device (hardware synth, module, lights)** -- the MIDI ports of the
  interfaces plugged in. With none connected it says so; plug one in and use
  **Options ▸ Inputs ▸ Rescan MIDI devices**.
- **General MIDI player (built in)** -- the standard 128 sounds and drum kits,
  and whatever more its soundfont has: GeneralUser GS adds 133 variations (a
  coupled harpsichord, a 12-string guitar, a mandolin, a full orchestra, organs
  that ignore how hard you play...) and 13 kits. **Presets...** on the
  instrument picks the one it plays -- a piano, strings, a variation listed
  under the instrument it varies, a kit on channel 10 -- or leaves it *as the
  notes say*, which lets sound
  changes in the notes choose: what a MIDI file's parts do (see *Backing
  tracks*). A quick sound with nothing to install. **Presets... ▸ Soundfont**
  chooses the file those sounds come from, for this player alone: the rig's
  usual one (**Options ▸ Sounds and plugins ▸ Choose a soundfont...**), any other soundfont on the
  computer, or a file you pick. So one sound can have GeneralUser's piano and
  another a drum kit from a different soundfont. Each different soundfont
  in use takes its own memory. Open the setup on a computer that lacks the
  file and the player uses the usual one, and says so.
- **Sampled instrument (built in)** -- a recorded instrument, such as a
  grand piano sampled note by note, played by StageRig itself with no plugin
  to install. The menu lists the sampled instruments on this computer by
  kind of sound -- Pianos & Keys, Organs, Strings, Woodwinds, Drums &
  Percussion and so on; pick one and it is added and plays. **Add a sample
  library** adds ones you downloaded, as a .zip file or as a folder, and
  **Choose an instrument file** takes a single SFZ or Decent Sampler file
  from anywhere. From there it is a plugin like any other: its controls are on
  **Physical knobs**, a pedal can be mapped to one, the tablet shows them as sliders,
  and **Presets...** keeps a setting of them under a name. It reads the
  start of every recording into memory and the rest from disk as you play,
  so a piano of two gigabytes costs a small part of that, and is ready in
  under a second. A setup remembers the instrument by name: on another
  computer it is found wherever it is installed there, and if it is not,
  its row shows **Reload** in red and says where to put it.

  Sampled instruments come as SFZ (a small `.sfz` file and a folder of
  recordings) or as Decent Sampler instruments (a `.dspreset` file and its
  recordings). See *Free sampled instruments* for where to get them, how to
  add them and how they are sorted. Keep them on a fast disk
  (an SSD).
- **Another keyboard's sound** -- the notes go to one of that input's
  sounds by name (*Upper: Big Strings*), kept loaded and playing beside
  whatever Upper itself is on; or to **whatever that keyboard is playing**.
  A layer from one keyboard on the other, or a MIDI file part. The notes
  arrive on that keyboard's own channel, as its keys would, when the row's
  output channel is *Same channel*; pick a channel there and they arrive on
  that one instead.

**+ Add...** under an instrument adds to it:

- **Effect on the sound** -- reverb, EQ, an amp: after the instrument.
- **MIDI effect on the notes** -- an arpeggiator, a chord generator: before it.
  Several are built in, under **Built in** at the top of that list, with
  nothing to install and nothing to open: **Arpeggiator** plays the notes you
  hold one at a time, in time with the rig's tempo (rate, pattern, octaves,
  note length and latch under **Settings...**); **Chord** makes every note a
  chord of the kind you pick; **Scale** moves any note off the scale down to
  the nearest note on it, so a wrong note is never wrong (the scales: major,
  natural, harmonic and melodic minor, the modes from dorian to locrian,
  lydian and phrygian dominant, double harmonic major and minor -- the
  Byzantine and gypsy scales -- major and minor pentatonic, blues, whole tone,
  and the two diminished); **Run** turns each
  key into a scale run, as a string section plays one: press the third and
  the notes climb the scale from it, in time, and the last one sits there
  while the key is held. A tap plays the whole run too: let go early and it
  still lands, the last note lifting a step later. Its settings are the key
  and scale; **Length** (a
  fifth, an octave, two octaves, or 3 to 16 notes); **Takes**, how long the whole
  run lasts at the song's tempo, from a quarter of a beat to a bar, with the
  last note landing exactly at the end, so *an octave in a beat* is two
  picks; **Starts on**, the key pressed or the 2nd to 7th above it in the
  scale, so pressing C can run from E; and whether it runs **up** or
  **down**, or **up to the key** or **down to the key** (begins below or above and
  lands on the note you pressed; **Starts on** has no say then). **Hold the
  last note while the key is held** can be switched off. A chord pressed is a run in every voice, harmonised in the
  scale. **Big band** makes each key the melody over the chord on that step
  of the key, as a sax section voices it: in C, the C plays C6, the D Dm7,
  the E Em7, the F F6, the G G7, the A Am7, the B Bm7b5, and a key between
  the steps a diminished 7th, so a chromatic passing note is harmonised too.
  **Settings... ▸ Chords...** on its row sets the notes of each of the twelve. Write a
  chord as notes with their octaves, the key pressed being octave 4, and
  each note lands exactly where you put it: *G3 C4 E4 A4* puts the G under
  the key, *E3 G3 A3 C4* puts the key on top with the section below it, and
  a voicing can spread over two octaves or more (up to eight notes). Bare
  notes climb from the key (*C E G A*), and a name does too (*C6*, *Dm7*,
  *G7*, *Bm7b5*, *C#dim7*, *Cmaj7*, *C6/9*; *C6/E* puts the E under).
  Leave a step blank and that key plays alone. A minor key's chords are its relative major's, so A minor
  plays Am7 on A and C6 on C. Scale, Run and Big band **follow the song's
  key** when the song has one (set with **Edit...** on the song), so one
  chain serves every song; picking a key on the row gives the effect its own
  instead. **Humanize** puts a player's unevenness back on notes that arrive
  too even -- from an arpeggiator, a chord, a run, or a keyboard with a hard
  action: each note lands a little late, by a different amount every time
  (**Timing**: on time, or tight, relaxed, lazy or sloppy, up to 5, 12, 25
  or 50 ms), and a little louder or softer (**Velocity**: as played, or up
  to 5, 10, 20 or 40 either way); a note's end moves with its start, so lengths are kept. Put it after
  the effect whose notes it should loosen. **Phrase** plays a short MIDI
  file from each key -- a lick, a fill, a riff, a drum pattern: **Load a MIDI
  file...** under **Settings...** reads the notes in (every track, from its
  first note), and the setup keeps them, so the file can go. The phrase
  **begins on the key pressed** -- its first note moves to the key, and the
  rest follow -- or plays **as written** with the key C4 (or C3, or C5) leaving it as it
  is and the others moving it, or **fixed**, every key playing it as
  written (drums). It runs at the rig's tempo and at the key's velocity (a
  key at 100 plays the file as recorded). A tap plays the whole of it;
  **Stop when the key is let go** cuts it instead, and **Repeat while the
  key is held** rounds again until the key lifts. **Built-in phrases**
  under **Settings...** has a few dozen to start from: **Licks** (trills,
  turns, a gliss, a blues lick, a horn stab, bass walks), **Comping** (stabs
  and rhythms on a chord, so one key plays a shuffle on the 7th) and
  **Drums** (rock, shuffle, swing, bossa, funk, a fill), the drums with the
  pitch fixed and repeating while the key is held. Licks and comping are
  written in C, so C4 plays them as they are and every other key moves
  them. They are MIDI files in `share/stagerig/phrases`; add your own to
  the folder and they are in the menu. **Voice** makes the instrument play
  one note of what you hold: the top note, the 2nd from the top, the 3rd,
  and so on down to the 8th, or the lowest. See *A section from one chord*
  below. **Lip trill** makes it slur to a key tapped and back, as a trumpet
  player's lips do; see *Lip trills* below. **Controller** turns one
  controller into another on its way to the instrument: **Listens for** the
  mod wheel, say, and **The instrument gets** the controller the instrument
  plays its vibrato from, so the wheel shakes the note. **At rest it sends**
  and **All the way up it sends** set the values it gives at the two ends
  (the first above the second turns it round). The controller it listens for
  no longer reaches the instrument as itself; everything else passes. The
  Modelled brass sounds use it: their mod wheel is the vibrato. Each shows
  its settings in words on its row.
  **Falls and shakes** gives a horn a player's falls and shakes on the pitch
  wheel; see *Falls and shakes* below.
- **Send to a MIDI device too** -- the instrument's notes go out of a MIDI port
  as well, so a hardware synth doubles the plugin, or a lighting controller
  follows the keys.

### A section from one chord

Four horns in one sound all play every note you press. Give each a **Voice**
(**+ Add... ▸ MIDI effect on the notes ▸ Built in ▸ Voice**) and a chord is
shared out among them, a note apiece:

| Instrument | Voice plays | In the chord C E G B |
|---|---|---|
| Trumpet | the top note | B |
| Alto sax | the 2nd note from the top | G |
| Tenor sax | the 3rd from the top | E |
| Baritone sax | the 4th from the top | C |

Add Voice to the instruments in order and they number themselves: the first
takes the top note, the next the one below. **Settings... ▸ Plays** changes
it; **The lowest note held** is for a bass part that should stay on the
bottom however many notes there are.

**With fewer notes held than that** says what a horn does when there is no
note for it -- three keys down, and the fourth horn:

- **Plays the lowest note held** (as it comes). One key, and every horn plays
  it: a unison line.
- **Plays the top note an octave down**, as a baritone doubles the lead.
- **Stays silent**, so the section thins out as you play fewer keys.

Fingers never land quite together, so Voice waits a moment before it shares
a chord out: 10 ms from the first key (**Tight**), or 25 ms (**Loose**, for
a chord that is rolled a little), and a few milliseconds more while fingers
are still landing. The notes sound that much later. **No wait** is for notes
that arrive exactly together: after **Big band** or **Chord** on the same
instrument, or on a backing track's MIDI part.

What to expect as you play:

- Move one finger a step while the rest of the chord is held, with the new
  key down before the old one is up: one horn moves, the others play on.
  Voice takes the new key to replace the old key nearest it, and puts that
  right if a different key comes up.
- Go from one chord to the next without lifting first and each horn goes to
  its note of the new chord at once, with no gap. The new note starts a
  moment before the old one ends, so an instrument that slurs overlapping
  notes slurs there.
- Add a note that is not a step from any key held and the horns are shared
  out again over all of them: one whose note has not changed plays on, the
  others move to their new note. The same happens when an old key is still
  down an eighth of a second after a new one: it is part of the chord.
- Let go of a key and the horn that was on it stops; the others hold. Lift
  the whole hand and each horn simply stops with its key, however unevenly
  the fingers come up. Keep the rest down for longer than a fifth of a
  second and that horn joins them again, on its note of what is left.
- The sustain pedal works as it does on any sound: what a horn was playing
  rings on until the pedal comes up. While it is down, a horn that has let
  go does not join the keys still held.

**Its range.** A sampled horn is silent outside the notes it was recorded
on, so a chord high on the keyboard can lose its trombone. **Settings... ▸
Its range** has the usual horns by name, or set its lowest and highest note:
a note outside it is played in the nearest octave that fits.

The **KEY RANGE** of each instrument is another thing, and comes first: a horn
hears only the keys in its range, and takes its note from those. For a
section, give every horn the whole range the chords are played in.

### Lip trills

A trumpet player can shake between two notes with the lips alone. **+ Add... ▸
MIDI effect on the notes ▸ Built in ▸ Lip trill** does it with the keys: hold
a key and tap a higher one. The trumpet slurs up with every tap and back to
the key you hold when you let the other go, as fast or as slow as you tap.

It is a setting of Voice, so a section has it too: **Settings... ▸ Lip
trill**.

- **By hand: hold a key and tap a higher one** is the one above. In a
  section, hold the chord and tap a key above it: the top horn trills and
  the others hold. Hold a single key and every horn is on that note, so they
  all trill together. Choosing it on one horn sets it on the rest of the sound's
  horns too.
- **By itself, whenever two keys are held** shakes between them until you let
  go of one, and is for a solo instrument.
- **While the mod wheel is up** is for a section: the chord is held as a
  chord, and the wheel makes the trumpet shake between its note and the next
  one down in the chord. Further up is faster, and the wheel goes no further
  than Voice, so it adds no vibrato.
- **While a key is pressed harder** does the same with aftertouch.
- **How fast** sets the speed of the last three.
- **How it is played** is what makes it sound like lips. **Two notes,
  slurred** starts the other note each time, and suits an instrument that
  slurs by itself, such as a modelled trumpet. **One note, its pitch
  flipped** keeps one note sounding and moves it to the other pitch and
  back, the way lips flip a note without starting it again. For StageRig
  Sounds' **Trumpet - Slurred** (Sounds 1.16 or later) choose it by name:
  trills up to a fifth, and your pitch wheel is left alone. For any other
  instrument it is done with the pitch wheel: choose how far the
  instrument's wheel bends. Most bend 2 semitones, enough for a trill of a
  whole step, and your own wheel still bends a whole step. A trill wider
  than that is played as two notes.

The two notes can be up to an octave apart. It sounds most like lips on an
instrument that slurs when notes overlap; one that starts every note afresh
tongues the trill.

### Falls and shakes

**+ Add... ▸ MIDI effect on the notes ▸ Built in ▸ Falls and shakes** puts two
things horn players do on the pitch wheel:

- **Pull it down and the note falls**: a quick slurred run down the
  semitones, dying away to nothing. One pull is one fall, all the way, even if
  you let go of the key as you pull. Let the wheel back up for the next.
- **Push it up and the note shakes** with a higher one until you let the wheel
  back. Further up is faster. Play the next note with the wheel still up and
  the shake moves to it.

In a section, put it after **Voice** on every horn, so each does it on its own
note of the chord. The horns are never exactly together, as players are not.
**Settings...** has how far the note falls, how far the shake goes, and the
horn's range: a fall stops at the bottom of it, and a shake at the very top
goes to the note below. The wheel then belongs to these two and no longer
bends the pitch. They need an instrument that slurs when notes overlap, such
as the modelled brass.

**Big band, a horn to each note.** Put **Big band** and then **Voice** on
each horn (Big band first, Voice set to **No wait**): one key plays the
whole harmonised chord, and each horn takes its own note of it.

### Routing by channel

A sound's instruments hear everything their input lets through, unless an
instrument takes notes **from** some channels only. Set the input's channel to
*All channels* and give each instrument its channel, and one sound sorts the
parts by itself:

| Instrument | From channel | Plays |
|---|---|---|
| Electric bass | Channel 2 | the left-hand zone of a keyboard that splits by channel, or a MIDI file's bass part |
| Pad | Channel 1 | the right hand, or the file's chords |

That is how a keyboard which sends its zones on different channels, or a
multi-part MIDI file on a backing track, plays several sounds from one
sound -- no extra inputs needed. To hear one of them from the on-screen
keyboard, click its row: the keys move to its channel.

### One plugin, many sounds: shared instruments

*On video:* [One Kontakt, Many Sounds](https://youtu.be/ZuyXexgpQEY) shares a Kontakt,
puts a second piano in it on channel 2, and plays it from a new sound.

A plugin such as Kontakt holds many instruments at once, one on each MIDI
channel. Any plugin that can (SampleTank, a General MIDI player and others
that call themselves multitimbral) is shared the same way. Rather than a copy of it in every sound, load it once and let each
sound play the channel it wants: one Kontakt with the piano on channel 1 and
the strings on channel 2 serves the piano sound, the strings sound and the
piano-and-strings sound, and changing between them loads nothing.

1. In a sound, **+ Add instrument... ▸ Shared instrument ▸ New shared
   instrument**, and pick the plugin. Or, for a plugin already in the sound,
   **Shared instrument ▸ Share one of this sound's instruments**: it becomes
   shared as it is, still playing, on the channel it sent to (channel 1 if it
   kept the incoming one).
2. Open its **Window** and put an instrument on each channel there. In
   Kontakt, press **+ Instrument** and pick one to add it beside the first.
   Kontakt starts every instrument on Omni, which hears every channel, so
   give each its own: right-click it in the list on the left, **Set MIDI
   Input ▸ Port A ▸ 1** for the first, **2** for the next, and so on.
3. In each other sound that wants one of them, **+ Add instrument... ▸
   Shared instrument ▸ Kontakt 8 ▸ Channel 2**. Each channel in that menu
   says which sounds already play it, so the piano on 1 is easy to find again.

The row reads *Kontakt 8  [shared, channel 2]*. Which notes reach it is the
row's own business, as on any instrument: key range, velocity range,
transpose, curve, from channel, its MIDI chain (an arpeggiator), and on or
off from a footswitch. **TO CHANNEL** is the channel it plays. What it
sounds like -- the instrument on each channel, its level, pan and effects --
belongs to the shared plugin and is set in its window, the same in every
sound; that is why a shared row's level and pan are greyed. Several sounds
can play the same channel: a piano on channel 1 can be in ten sounds and is
still loaded once. A note held through a change of sound rings on as usual.

Shared instruments stay loaded whatever **Free up memory** says, and play on
the first output. The keyboard's eight knobs work on a sound's own plugins,
not on a shared one: turn its controls in its window.

Separate copies still work as they always have: **Plugin instrument** adds a
plugin that belongs to that sound alone, and you can have as many as the
computer holds. A second shared copy of the same plugin is fine too
(`Kontakt 8 (2)`), to keep an orchestral setup apart from the keys, say.

Removing the last row that plays a shared instrument asks whether the shared
instrument goes too; keep it, and it stays in the menu for later.
**Shared instrument ▸ Remove one no sound plays** clears it then. A sound
saved as a ready sound, or shared to the community library, takes its own
copy of the plugin with it, on the same channel, so it plays the same
anywhere.

### MIDI devices

*On video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) plays a hardware synth,
sends notes out and recalls its patches.

A MIDI device is where a keyboard's notes come from; it can also be where an
instrument's notes go. An instrument can play a hardware synth, a sound
module, a lighting controller or another computer instead of a plugin: **+ Add
instrument... ▸ MIDI device**, then the port. Everything about an instrument
still applies -- key and velocity ranges, transpose, curves, listening to a
channel, holding notes across a program change -- and the notes leave through
the port, each timed to when StageRig's own audio is heard. **PANIC** sends
notes-off to it too. **Device...** on the instrument holds what is particular
to it:

- **MIDI port** -- which port, if it changes (a different USB socket, say).
  The instrument's row turns red while the port is missing and comes back by
  itself after **Options ▸ Inputs ▸ Rescan MIDI devices**.
- **Patch recall...** -- bank select (MSB, LSB) and a program number, sent to
  the instrument when the sound is selected, on the channel the instrument
  plays on. So a sound called *Montage Pad* also switches the Montage to its
  pad. Leave a box empty to send nothing.
- **Audio comes back on** -- the interface inputs the instrument's outputs are
  plugged into. Then what it plays joins the sound: its effects, gain, pan and
  output, like a plugin. *None* leaves it to go to the desk on its own.

Until its audio comes back, a MIDI device's row shows only what reaches the
device -- transpose, channels, key and velocity ranges, the velocity curve
and its MIDI chain, whose **+ Add...** then offers only a MIDI effect or a
send -- and a line saying its sound goes from the device to
your mixer. **LEVEL**, **PAN**, **TO OUTPUT** and its effects appear once
**Audio comes back on** names the inputs, because only then is there a sound
in StageRig for them to work on.

### A sound's actions: as it is chosen, and as it is left

**Actions...**, beside **+ Add instrument...**, is what happens as the sound
changes -- the same kind of list a song's part has (*On going to a part*),
in two parts:

- **When this sound is chosen** -- a pedal board's chorus switched on; a
  lighting cue; a hardware synth's volume (CC 7), sent after its patch so it
  lands on the new one.
- **When another sound takes over** -- what is sent as you leave the sound:
  the pedal board's chorus off again, a hardware layer told all notes off.

They happen however the sound changes: the keyboard's program change, a
footswitch, the tablet, a song or the set list. The sound left goes first,
then the sound chosen. Choosing the sound you are already on does its
*chosen* list again (as a patch is sent again), and nothing is left.

Instruments are what you play; actions are what happens when you switch. A
hardware synth you play is added as an instrument (**+ Add instrument... ▸
MIDI device**), and its patch is set on its row (**Device... ▸ Patch
recall...**). Actions are for the rest.

**+ Add... ▸ Send MIDI to a device** opens the MIDI editor, the same one a
song part's MIDI cue uses. It starts on a controller, as the patch of a synth
the sound plays is set on the instrument. It asks where to send it (**Send to**) and **What
to send**, and shows only the boxes that kind needs:

- **Choose a sound on it (program change)** -- the **Program** (1-128, as the
  device shows it) and, only if the device has banks, **Bank MSB** (CC 0)
  and **Bank LSB** (CC 32).
- **Set a knob, slider or switch (controller)** -- the **Controller** number
  (7 is volume, 64 sustain) and its **Value** (for a switch, 0 off, 127 on).
- **Play a note** -- the **Note** (60 is middle C) and its **Velocity**: a
  press, let go a tenth of a second later, for a pedal board or a lighting
  desk that takes notes.

The line under the boxes says exactly what will go out, and **Send now**
tries it on the device before you keep it. **Send to** lists the sound's own
MIDI instruments first (a MIDI device instrument, or a *Send to a MIDI
device too* on an instrument): a line to one of them goes on its port and
channel, follows them if you change them, and goes when the instrument is
removed. Then the other MIDI ports, each with a channel of your choosing; a
port the sound's instruments already play through is reached through the
instrument instead. **Send** on a line sends it again at any time; **Edit...**
changes it.

Lines to a sound's own instruments go with it into ready sounds and the
community library. Lines to other ports name a port on your computer, so
they stay with the sound in your setup and are left out of a ready sound or
a shared one. A sound can have actions and no instrument: an input that only
switches a pedal board.

### An instrument's MIDI chain

The blocks between the instrument's notes and its sound, shown above its
effects with a coloured line. Add them with the instrument's **+ Add...**:

- **MIDI effect on the notes** -- any plugin, run for the notes it plays: an
  arpeggiator, a chord generator, a harmoniser, a MIDI filter. Its output is
  what the next block hears; **Window** opens it like any plugin, and its
  parameters can be mapped to knobs. Every plugin is offered, because an
  arpeggiator is filed as an instrument as often as an effect; one that
  plays no MIDI simply passes nothing on.
- **Send to a MIDI device too** -- a copy of the notes at that point goes
  out of a MIDI port, and they carry on unchanged. **Device...** chooses the
  port, the channel it sends on (**On channel**, or *Same channel as it
  arrives*), and **Patch recall...**: the patch it is switched to when the
  sound is chosen (anything else it should be sent goes in the sound's
  **Actions...**, above). So one keyboard can play a
  plugin piano and double it on a hardware synth; with the send after an
  arpeggiator, the synth gets the arpeggio.

The blocks run top to bottom; **▲** and **▼** reorder them, the checkbox
bypasses one (the notes go past it), **X** removes it. A MIDI effect that is
still loading, or has crashed, is passed by the same way. **PANIC** reaches
everything after a MIDI effect even if the effect does not pass it on.

## Splits and layers

Key range and velocity range are how a live rig is built.

**A split** -- bass below middle C, piano above:

1. Add the bass. Set **KEY RANGE** from the lowest key to `B3`.
2. Add the piano. Set its **KEY RANGE** from `C4` up.

**A layer** -- piano everywhere, strings on top:

1. Add both with the full key range. Both sound together.
2. Set the strings' **LEVEL** lower so they sit under the piano.

**A velocity switch** -- soft playing gives a pad, hard playing gives a horn:

1. Add the pad, set **VELOCITY** from `1` to `80`.
2. Add the horn, set **VELOCITY** from `81` to `127`.

Notes outside an instrument's velocity range never reach it; note-offs always
pass, so nothing hangs when you change ranges while holding a chord.

**The velocity curve** fixes the mismatch between a controller's feel and a
library's programming. If a sound needs to be hammered to speak, move the curve
towards *louder*; if it blasts at the slightest touch, move it towards *softer*.
The extremes of your playing are untouched, only the feel in between changes.

*On video:* [Velocity Curves](https://youtu.be/poY9cXuzvSQ) makes a sound softer and louder with
the bar, draws a curve by points, types one, and bends it with the bar.

**A curve by points**, for when a bar is not enough -- a synth that reaches
full volume too soon, a keyboard that never sends above 110. **Draw...**
beside the bar opens a graph: what you play across, what is sent up. Press on
it and drag, and the bar's curve becomes points to move; double-click to add
a point or take one away. Or type the points, played then sent, in pairs:

    0,0;10,10;60,60;80,75;100,85;127,100

Between two points the velocity follows a straight line; before the first and
after the last it stays at their value. Two columns pasted from a
spreadsheet work too, a heading row and all. Every change is heard at once,
and the pointer on the graph shows what a velocity is sent as. While a curve
is drawn the button says **Drawn**, and the bar still works: it bends the
drawing softer or harder, for a quick change in a room where the keyboard
feels heavy, without redrawing anything. The graph then shows your points as
a dashed line and what is sent as a solid one. Starting a drawing takes in
the bar's bend and puts the bar back in the middle, so nothing you hear jumps.
**Remove the drawn curve** goes back to the bar alone. **Done**, Escape or a click outside
closes the graph. Each instrument has its own, an external
synth played over MIDI included, and it is saved with the sound.

## Effects

There are four places for effects:

- **Per instrument** -- **+ Add... ▸ Effect on the sound** under an instrument
  puts an effect after its sound. The order is the instrument, then its effects
  top to bottom, then its gain and pan.
- **Per sound** -- **EFFECTS ON THE WHOLE SOUND** works on the mix of every
  instrument in the sound.
- **Per input** -- **Input effects...** under the inputs list: effects that
  belong to the input, not to a sound, so changing sounds never touches them.
  See [Input effects](#input-effects-the-same-whatever-the-sound).
- **Shared by every sound** -- the **SHARED EFFECTS** row: a reverb or delay
  loaded once, that each sound uses as much of as it wants. See
  [Shared effects](#shared-effects-one-reverb-for-every-sound).

Each effect has a checkbox to bypass it, **▲** and **▼** to reorder, **Window**
and **X**. Effects receive the same MIDI as their instrument, so tempo-synced
and MIDI-controlled effects work.

### Harmony and Vocoder: a voice that follows the keys

Two effects for a singer are built into StageRig. Put one on a microphone's
audio input -- **+ Add effect > For a voice: Harmony, Vocoder** -- then, in
**Inputs**, set that input's **Follows** to the keyboard -- or the guitar's
audio input -- whose chords it should follow. Nothing else is needed: no plugin to install, and a
sound with them shared in the library opens on any computer.

What tells the voice which notes to sing can be any of three things:

- **A keyboard.** Any MIDI input: the keys held, chords or single notes,
  with its sustain pedal.
- **A guitar, or anything else plugged into an audio input.** StageRig
  listens to it and works out the chord: strummed, or picked a note at a
  time with **Gather arpeggios** on. See *Following a guitar* below.
- **A part of a song's MIDI file.** The backing track carries the harmony,
  and nobody plays it. See *Harmony from a song's MIDI file* below.

A keyboard and a MIDI part can both be heard at once.

**Harmony** sings with you: copies of your own voice, moved to other notes,
so they keep your vowels and words. Your voice goes through as it came, with
no delay; the copies come about 30 ms after it. Its settings:

- **Harmony notes** -- **The keys held** (one copy on each key, up to four),
  **Above and below my note** (the notes of the held chord just above and
  just below the one you sing), **Two above my note**, **Two below my note**,
  **One above my note**, **One below my note**. These work out the harmony
  from what you sing: hold a C chord and sing E, and **One above my note**
  sings G. A chord note sung a little sharp or flat, or reached with a scoop,
  counts as that note, and a copy is never put a second or less from you.
- **Harmony level** -- the copies, against your voice (-3 dB to start).
- **Dry voice** -- your own voice; all the way down, only the copies.
- **Spread** -- the copies in the middle, or spread left and right.
- **Hold the last chord** -- the copies stay on the last chord when the keys
  are let go, so you can play a chord, take your hands off and keep singing.
  Off, they fade 60 ms after the keys go up.
- **Gather arpeggios** -- for a chord played a note at a time. Each note
  played stays part of the chord after its key is let go, so C, E, G one
  after another is a C chord, as if all three were held. The chord is let
  go when a note comes that does not belong with it -- an F after C, E, G
  starts the next chord from that F -- or two seconds after the last note.
  On the first note of a new chord the copies keep those notes of the last
  chord that sound well with it, until the second note comes. Off to start: with it
  off, only the keys down (or held by the pedal) count.
- **Follow my voice** -- at 100 % each copy moves with you: your vibrato,
  scoops and small inflections, and where you sit on a note -- a touch sharp
  or flat, up to a third of a semitone -- so it stays a true interval from
  you and blends, as a second singer listening to you would. Further off
  than that, the copies stay with the band's note rather than yours. At 0 %
  every copy sits exactly on its note whatever you do -- the sound of pitch
  correction.
- **Humanize** -- each copy its own singer: a little late, by a different
  amount each word; into each word from just under its note; sliding to the
  next note in its own time; following your vibrato a moment behind you; its
  own slow wander in tuning and level; its own attack; and a voice of its
  own -- a copy above you a little lighter, one below a little darker, as
  higher and lower singers are. 0 % makes them all exactly alike.

In the "my note" choices the copies sing through the moment your hands are
off the keys between two chords, and when a chord changes just before you
move to its note they wait for you rather than leap.

It hears one voice at a time, from about F2 to B5. The consonants of your
words come through in the copies too; breath with no word near it does not.

**Vocoder** is the talking synth: a synth plays the keys held and your voice
shapes it, band by band, so the synth says your words. With no keys held it
is silent (only the hiss of "s" and "t" passes, by **Consonants**). Its
settings: **Vocoder level**, **Dry voice** (off to start), **Consonants**,
**Release** (how quickly it lets go when you stop singing), **Octave**
(the synth an octave or two down or up) and **Sound**, the synth's tone:
**Bright** (the buzzy classic), **Hollow** (reedy, like a clarinet),
**Strings** (thicker, an ensemble), **Organ** (pure and smooth)
and **Funk lead**, the talking synth line of 1980s funk: one note at a time
(the last key pressed), sliding from note to note, with a hard edge. The
pitch wheel bends it and the mod wheel adds vibrato, so
play it as a lead with one hand. The other sounds play every key held.

**Following a guitar.** Set **Follows** to the guitar's audio input and
the chords it strums are heard and played as if held on keys: major, minor,
7ths, maj7, m7, sus and diminished chords. A change of chord is heard 0.1
to 0.3 s after the strum, so the harmony comes in on the chord a moment
after the guitar; when the guitar is quiet for most of a second the chord is
let go (or kept, with **Hold the last chord**). It hears strummed chords
best, clean or lightly driven; single-note lines and heavy distortion
confuse it, and so would a bass on the same input.

**Harmony from a song's MIDI file.** A song with a backing track can carry
the harmonies itself, so nobody has to play them. In the song's **Parts and
backing track...** window, click the sound of one of the MIDI file's parts
and choose **The Harmony or Vocoder on *Vocal mic***. That part is then
silent, and its notes are what the Harmony or Vocoder on the microphone
hears, exactly as if a keyboard held them: written harmony lines with
**The keys held** (up to four notes at once), or plain chords with
**Above and below my note** and the like. The part can be one the file
came with or one you write with **Edit notes...**, and it follows the song
wherever the track goes -- a jump to another part, a vamp.
It is on the track's clock, so it suits songs played to the track. **Follows**
can stay on a keyboard as well: the voice then hears both.

Both answer the sustain pedal of the keyboard they hear. Their settings can
go on knobs and pedals like any effect's. Either works on a keyboard input
too, played by that input's own keys -- an instrument harmonised by itself.

### Sidechain: an effect that listens to something else

Some effects listen to a second signal besides the sound going through them:
a compressor that pushes the pads down each time the kick hits, a gate that
opens a synth only while the drums play, a vocoder's carrier. That second
signal is the *sidechain*. An effect that has one shows a **Side** button in
its row; press it and choose what it hears:

- **The backing track's audio files** -- the drums of the track can duck the
  pads you play over it;
- **another input** -- its whole sound, as it leaves for its output: a mic, a
  drum pad, the other keyboard.

The button then names the source (*< Kick*). **Nothing** gives it silence
again. Many plugins also have a switch of their own (*Sidechain*, *External*,
*SC*) that must be on before they listen; it is in the plugin's window. An
input that plays after the one being ducked is heard a block late -- a few
milliseconds, which a compressor does not notice. The choice is saved with the
sound.

### Ready effects: a set of effects, kept as it was set

When some effects sound right together -- an EQ into an exciter, a compressor
into a reverb -- keep them, and they can go anywhere else in one step.

*On video:* [Your Own Effects Rack](https://youtu.be/pmDhu2iIB2w) gives an EQ and an
exciter knobs of their own, keeps them, puts them on the main output and shares them.

- **To keep them:** **Keep...** beside the chain's **+ Add effect...** button,
  or **+ Add effect... ▸ Ready effects ▸ Keep these effects...** (an
  instrument's **+ Add... ▸ Ready effects**). Give them a
  name and a kind. What is kept is every effect plugin in that chain, in
  order, each as it is set now, and the knobs and pedals that are on them.
- **To use them:** **+ Add effect... ▸ Ready effects**, under the kind you
  chose. They are added after whatever the chain already holds; nothing is
  replaced. It works the same in all five places: an instrument, a whole
  sound, an input, a send and an output.

A knob or pedal that already has a job in that place keeps it; the status
line says so, and you can set another under **MIDI mappings**. A set whose
plugin is not on this computer is greyed out and names what it needs.

They are files, one each, in `~/.config/StageRig/My effects/`
(`*.stagerig-effects`). Copy one to another computer's folder and it is
there too.

**The quick way:** once a chain holds an effect, **Keep...** and **Share...**
sit beside **+ Add effect...**. Share signs you in if needed and opens the
share form for the effects in front of you.

**Sharing them, and using other players' sets.** **+ Add effect... ▸ Ready
effects ▸ Community library...** opens the community library on its sets of
effects, the same window the sounds have:

- **Add to these effects** fetches the chosen set and adds it where you
  opened the menu; **Keep for later** only files it under Ready effects.
- Each set lists the effects it uses. One you do not have is marked, and
  **Install what it needs** fetches the free ones.
- **Share these effects...** shares the effects you opened the menu on, as
  they are set and with their knobs. It needs a sign-in, a name, a kind and
  a tick that you give the set to everyone. **Share an effects file...**
  shares one you kept earlier.
- A set of yours can be updated or removed there later.

**Open an effects file...**, in the same menu, adds a `.stagerig-effects`
file from anywhere, such as one downloaded from the library's web page, and
files it under Ready effects.

### On-screen knobs for a sound and its effects

A sound, or any set of effects, can have its own small panel: knobs and switches that you
name, each turning one or more settings of the effects, or of
the sound's instruments, at once. One knob
called *Process* can raise an EQ's high shelf and an exciter's amount
together; one switch can turn both effects off.

**On-screen knobs...** beside the effects opens the window where they are made (also in
**+ Add effect... ▸ On-screen knobs...**). A sound has it as soon as it has a
plugin instrument, with or without effects:

1. **New knob** or **New switch**, and give it a name.
2. **+ Add a setting it turns...** and choose an instrument or an
   effect and one of its settings, or an effect's own **On / off**. Add as many as the knob should
   turn.
3. Set each setting's two ends: where the bottom of the knob leaves it, and
   where the top does. Drag a bar, or double-click it and type the value as
   the plugin shows it. Or **Open their windows**, put the plugin
   where an end should be and click **Low = now** or **High = now**. A high
   end below the low one turns that setting the other way.
4. **Physical knob or pedal** gives it a controller, so a real knob turns it
   too: press **Learn...** and move the control, or pick its number. On a sound's or an input's effects it is that input's controller; on
   an output's or a send's effects it works from any keyboard, as an output's
   volume does.
5. For a switch, **Each press switches it** is for a footswitch or a button
   that comes up again by itself: one press on, the next off. It ticks itself
   when you give a switch the sustain pedal (CC 64) or its neighbours. Without
   it the switch is on only while the controller is down, or past half way on a
   wheel. A pedal that turns one of these switches no longer sustains notes in
   that sound.

**Learn: giving anything a real knob, pedal or button.** It is the same
everywhere. **Right-click** an on-screen knob or switch, an instrument's level
or an output's volume and choose **Learn...**, or press **Learn...** beside a
pedal job or a song's part. A small window opens and waits: move the control
you want. The window says what it heard, and nothing changes until **OK**.

- **How far it reaches.** The window says so: this sound only, every sound on
  that input, everywhere, or while a song is up. When other sounds on the input
  have an on-screen knob of the same name, you choose: **In this sound only**, or
  in all of them at once.
- **When the control is busy.** The window says what it does already. Where both
  can work, choose whether it does both or only the new one. Where they cannot,
  it says what will stop.
- **When it cannot be used** (the pitch wheel, or a control on another
  keyboard), the window says why and goes on waiting.
- **One of the eight physical knobs** always turns the instrument you are
  playing. If your on-screen knob turns one setting of one instrument, a button
  offers to put that setting on the physical knob, in every sound with the
  instrument.
- **Forget** takes the control off again.

The control's number shows in the knob's corner.

A knob with a controller is also listed under **CONTROLS ▸ This sound**, after
the sound's mappings. Double-click its row to open the knob; **Remove** there
takes the controller off and leaves the knob.

Sharing a sound, a set of effects or a song in the community library leaves
out the controllers you gave its knobs, and its MIDI mappings on them, since
another player's keyboard has others. The mod wheel, breath, foot controller,
expression, pitch bend, pressure and the pedals go with it. Your own setup and
the sounds you keep have them all.

A switch that turns an effect on and off always shows how the effect is, also
when its own row or a pedal switched it. A knob on a setting with a few named
places shows the one it is at: an organ's vibrato knob says V1, C1, V2, C2, V3
or C3.

The knobs then sit in a box under the effects. Under each is what it turns,
the effect and the setting, and pointing at one lights up the effects it
turns. They are saved with your setup, and **Keep these effects...** keeps them with the effects, so a set
you add somewhere else arrives with its panel. (A knob that turns only an
instrument stays with the sound, as the set goes without its instruments.)

**setBfree** has no settings that a plugin host can normally see: it is played
by MIDI controllers alone. StageRig gives it 34 of its own: the drawbars of
both manuals and the pedals, the Leslie's speed, percussion, vibrato and
chorus, overdrive, reverb and the swell pedal. They are listed wherever other
plugins' settings are, so a keyboard's knobs can be its drawbars, and one
switch can turn its Leslie and another effect together.

A sound's panel knobs are on the tablet too: in **Sounds**, under the
keyboard's level, pan and page of knobs, headed **Effects** for the sound's
own effects or *<instrument> effects* for one instrument's. A switch is a
button there.

More of the stand's sliders come from the effects around the sound:

- **Shared effects.** Each has a slider beside level and pan, named for it
  (*Reverb amount*): how much of it this sound uses. A singer's "more reverb".
- **Input effects.** The knobs of an input's own effects (a vocal strip's Gate,
  Compress, De-ess) are under that input, headed **Input effects**, folded
  away until you tap the heading: they are set at the soundcheck and then left
  alone. Folded, the heading says how many of its switches are off, so nothing
  switched off hides unseen.
- **A shared effect's own knobs** (a reverb's length) are the whole band's, so they are
  listed once, under all the inputs, and only when you ask for them.

Any heading folds its knobs away with a tap, and each tablet remembers its own.
To keep a set of knobs off the tablets altogether, untick **Show these knobs on
the tablet** in the window where the knobs are made (**On-screen knobs...**). A sound's
and an input's start ticked; a shared effect's start unticked. An output's knobs are
never on the tablet: nobody should reach the master limiter from a music
stand.


### Input effects: the same whatever the sound

Some effects belong to what you plug in rather than to a sound: the noise gate
in front of a guitar amp, the compressor on a vocal mic, a rotary speaker you
switch with a footswitch whatever organ is playing. Select the input and press
**Input effects...** under the inputs list (the button shows how many there
are).

- **On an audio input** they come **first**: the signal goes through them, then
  through the sound you have chosen. Put the gate here, and the amp in the
  sounds.
- **On a keyboard** they come **last**: everything the keyboard plays, in any
  sound, goes through them.
- **A program change never touches them.** They stay loaded, an effect you
  switched off stays off, and a delay's repeats carry on into the next sound.

Each effect is a card, in the order the sound goes through them. Its tick
switches it on and off, **Open** shows the plugin's own window, and dragging
the card moves it up or down. Right-click it, or press **...**, for the rest.

To switch one with a pedal, choose **Switch it with a pedal or button:
Learn...** there and press the pedal: each press then turns the effect on or
off, and the card says which pedal does it. For a knob on one of its settings,
make an on-screen knob (**On-screen knobs...**) and right-click that for
**Learn...**. **Pedal ranges...** at the bottom has every pedal and knob on
these effects in a table, with how far each one moves its setting. What these
take is used up there (unless **Pass through** is ticked), so a pedal that
bypasses the gate does not also reach the sound.

### Shared effects: one reverb for every sound

*On video:* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) sets up one reverb for a guitar and a piano.

A reverb in every sound means a reverb loaded for every sound, and a reverb
that stops dead when you change sounds. A **shared effect** is loaded once for
the whole setup, and each sound says how much of it to use.

1. Under a sound's effects, the **SHARED EFFECTS** row has **+ Add a shared
   effect...**. Choose the effect: a reverb, a delay, or any other you have. It
   takes the effect's name.
2. **Shared effects...** on the same row (also under **Options ▸ Audio and
   sync**) has its settings, and more of them. StageRig sets the effect all wet
   (its dry level off, or its mix at 100%): the dry sound still comes from the
   sound itself, and a shared effect that passes it on only makes the sound
   louder. The line at the bottom of the window says so; where it says the
   plugin's dry level could not be found, set that in the plugin's **Window**.
   **Plays on** picks the one output it plays on; **Level** is how loud the
   effect is there, for every sound. Most reverbs keep their own effect level
   low, so with the dry part off StageRig starts **Level** at 12 dB to make up
   for it; turn it down if the effect is too much everywhere.
3. The sound you were on uses the new effect at once, so you hear it as soon as
   you play. No other sound does until you say so: in each sound, the **SHARED
   EFFECTS** row has a tick and a slider for each one. Tick the box and this
   sound uses it; the slider is how much. Untick it and the sound does without,
   and keeps the amount for next time.

No reverb on a sound? Look at its **SHARED EFFECTS** row first: an empty box
means this sound does not use it. Tick it. One with no plugin yet is not in the
row: it is in [the mixer](#the-mixer), with **Choose an effect** and
**Remove...**.

Changing sounds loads nothing, and the reverb's tail rings on under the next
sound. Up to eight shared effects -- a hall, a plate, a tempo delay.

To put it on an input whatever sound it is on -- a singer who always wants the
reverb -- turn up its knob on that input in [the mixer](#the-mixer).

A pedal or knob changes how much a sound uses from **CONTROLS ▸ This sound**:
the targets list has **Amount of Reverb**, with **On / off** for a pedal and
**Level** for a knob.

## MIDI mappings: knobs and pedals

*On video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) teaches a footswitch, an
expression pedal and knobs.

A mapping sends a controller message to one plugin parameter. A CC is a MIDI
controller number: what a pedal or knob sends, so "controller 74" means CC 74.
Mappings belong to the sound, so the same knob can do different things in
different sounds. The table's columns are **Controller**, **Instrument /
effect**, **Parameter**, **Min**, **Max** and **Pass through**.

**To make one:**

1. Choose the target in the first box (it lists the instruments and effects of
   this sound).
2. Choose the parameter. The list is searchable: type part of the name and use
   the arrow keys. See the note on Kontakt below.
3. Press **Learn MIDI** and move the control on your keyboard. The source
   appears next to the button.
4. Set **Min** and **Max** if you want to limit the range. Reversing them
   (min above max) inverts the control.
5. Tick **Pass through** to *also* send the original message to the plugin.
   Tick **Each press flips it** for a pad or footswitch on a switch-like
   setting -- an organ's overdrive, a chorus: each press (the controller
   going past half way) switches the setting between **Min** and **Max**,
   and letting go does nothing. Without it the setting follows the pad, so
   it goes back as soon as the pad is let go.
6. Press **Add**.

A knob or switch you made for the sound itself is taught where it is:
right-click it and choose **Learn**. See [On-screen knobs](#on-screen-knobs-for-a-sound-and-its-effects).

**Use last moved** is often faster: open the plugin's own window, move the knob
you care about, press the button, and StageRig selects that parameter.

**A pedal for a layer or an effect.** The parameter list begins with the
thing itself, before any plugin parameter: **On / off (pedal down = on)**,
**On / off, toggled by each press** and, for an instrument, **Level**. Map a
footswitch to the strings layer's *toggled* entry and each press brings the
strings in or takes them out; map an expression pedal to its *Level* and the
pedal is its fader. The same works for every effect, so a pedal can be the
delay's bypass. No plugin is needed, so a hardware synth or the General MIDI
player can be switched the same way.

**One knob, several things.** A controller may appear in as many rows as you
like, each with its own target and range: one knob that opens the filter on
the pad while it closes the one on the bass (reverse Min and Max on the
second row) is two rows with the same controller. That is a macro.

To change a mapping, select it in the table: **Min**, **Max** and **Pass
through** take effect as you change them; a different controller, target or
parameter takes **Update**. **Remove** deletes the selected one.

The line above the table, *Physical knobs 1-8: ...*, says what the
keyboard's own eight knobs turn in this sound, with a **Physical knobs** button to
change it. Those knobs follow the instrument's Physical knobs layout, so one of them
cannot be learned as a mapping: StageRig says so, and the table marks a row
*taken by physical knob N*.

**Suggest...** proposes a whole set at once. If you saved a template for that
plugin it offers that; otherwise it matches parameter names against the General
MIDI Level 2 controllers (74 cutoff, 71 resonance, 73/75/70/72 attack, decay,
sustain and release, 76/77 LFO rate and depth, 7 volume, 10 pan, 91 reverb,
93 chorus, 94 detune, 5 portamento, 12 drive, 13 delay mix). Untick anything
you do not want and press **Add selected**. **Save template** stores the current
mappings as that plugin's default for future sounds.

**A note on Kontakt and plugins like it.** Some plugins list hundreds of
`(ch 1) CC nn` entries first. Those are the MIDI controllers the plugin
listens to, one per channel; the picker shows the channel your input plays on
first and puts the other channels behind a toggle. Mapping one of them is the
same as sending that controller to the plugin. For a knob the plugin does not
list, use **Use last moved**, or Kontakt's own host automation (Automation ▸
Host Automation, drag one of Kontakt's own host-automation slots onto the
knob) and map to that `#NNN` parameter.

## Keyboards: knobs, buttons, screens and lights

A mapping (above) ties one controller to one parameter, in one sound. This
is the other way round: the keyboard's knobs follow whatever you are
playing. Eight knobs turn the parameters of the instrument in play, a button
steps to the next page of eight, another to the next instrument of the
sound, and two more step through the sounds. A keyboard with a screen
shows the sound and what each knob is; one with lights shows which keys
play what.

**The kinds of control, and what each is for:**

| Where | What it says | For |
|---|---|---|
| **CONTROLS ▸ Everywhere, and each keyboard** | A pedal or button's job; on a plain MIDI keyboard, which controller each knob is | The rig, or that keyboard, in every sound |
| An instrument's **Physical knobs** button | What the eight knobs turn on the plugin, in pages | The plugin, in every sound that has it, on any keyboard -- and the Stage view and the tablet show the same page |
| **CONTROLS ▸ This sound** | One pedal, wheel or slider to one parameter (a MIDI mapping), and the controllers taught to the sound's own knobs | This sound only |
| Right-click a knob in a sound's own box ▸ **Learn** | The controller that turns that knob or presses that switch (see [On-screen knobs](#on-screen-knobs-for-a-sound-and-its-effects)) | This sound, or every sound on the input with a knob of that name |

**What the knobs turn.** Each instrument has pages of eight knobs, worked
out from one of three places, tried in this order; the first that gives
pages wins:

1. **Your own layout.** A file in the `Knob layouts` folder beside
   StageRig's settings, chosen on the instrument (the Physical knobs window's
   **Layout: Yours: ...**): pages of eight knobs, each naming a parameter
   by its id (and by name, so a plugin that renumbers its parameters still
   matches) with an optional short label for the keyboard's screen. The
   automatic pages become one of these the moment you change anything in
   the Physical knobs window, so most of yours start as 2 or 3 and get edited.
2. **The maker's pages.** A plugin whose maker laid out its knobs for
   Native Instruments' keyboards ("NKS ready": Super 8, Spitfire's BBC
   Symphony Orchestra, Audio Modeling's SWAM instruments, Arturia, u-he and
   many more) has that layout inside the NKS preset files its installer
   put on disk. StageRig reads the pages from those files -- their names,
   parameters and labels -- and matches each knob to the running plugin's
   parameter by id, then by name. No Native Instruments software and no
   Komplete Kontrol keyboard are involved: any keyboard's knobs use them.
   StageRig looks for the presets when it starts (on Linux, inside the Wine
   prefixes the Windows plugins run in too), so a plugin installed later has
   its pages from the next start. A knob whose parameter cannot be found
   for certain is left out rather than guessed.
3. **Automatic.** Anything else gets a first page, *Front panel*, of the
   parameters a player reaches for, found by name in this order -- what
   defines the instrument first: drawbars (as many as fit), cutoff, filter
   freq, frequency, resonance, Leslie, rotary, percussion; then the
   envelope: attack, decay, sustain, release; then drive, reverb, delay,
   chorus, tone, bright, mix, vibrato, tremolo, rate, depth -- made up to
   eight with the plugin's first continuous parameters; then *Parameters 2,
   3...*: every other parameter that can be automated, eight at a time, up
   to sixteen pages. Anything called *bypass* and the per-controller
   stand-in parameters a VST3 publishes are left out of every page; switches
   and two-step parameters are left off the front panel and come on the
   pages after it, and so, from the search by name, are the knobs of a
   compressor, limiter, EQ or gate section: an effect's *attack* is not the
   envelope's, and turning it with the effect off changes nothing you hear.

The pages are the plugin's, not the sound's: the same in every sound
that has it, on any keyboard, and the Stage view and the tablet show the
page the keyboard's knobs are on. In a sound of several instruments the
knobs start on the one with a layout of yours, else one with the maker's
pages, else the first; **Next instrument** (or the Stage view's buttons)
moves them on.

A plugin that publishes useless parameter names -- some Windows plugins run
through Wine name every parameter `<unassigned>` -- gets automatic pages
of eight `<unassigned>` knobs, which is all its list allows. The cure is a
layout of your own: open its Physical knobs window, click a knob, press **Pick it in
the plugin's window** and move the control in the plugin's own window, and
give it a short name; once is enough, for every sound with that plugin.

**Your keyboards.** **Options ▸ Inputs ▸ Your keyboards...** lists every keyboard
your inputs play from, with how StageRig talks to it and what that gives:
names on its screen, its keys lit, its knobs working by themselves. StageRig
talks to a keyboard in the most standard way it answers to -- MIDI-CI, the
MIDI 2.0 standard, when it answers that; else its maker's protocol, where
StageRig knows it; else plain MIDI, which every keyboard is -- and nothing
is chosen. The choices here are about the keyboard, not a sound: **Plain
MIDI** -- its keys, pedals and taught knobs only, and StageRig sends it
nothing; tick it for a keyboard that misbehaves when StageRig talks to it
(a Komplete Kontrol MK1 starts plain, since StageRig talks to it in a way it
worked out itself) -- and, for one that speaks MIDI 2.0, **Hear as MIDI
1.0**. What its pedals, buttons and knobs do is not here: that is **Pedals
and buttons**, with the keyboard's own jobs under its name, and each
instrument's **Physical knobs** window. **Copy report** puts what StageRig knows
about your keyboards and MIDI ports, and what they have said to it lately,
on the clipboard, to paste into a message when something does not work.

**Teaching a keyboard's knobs.** Only a plain MIDI keyboard whose knobs send
controllers needs this; for one StageRig talks to, the knobs already work
and the Controls panel's Everywhere tab says so under the keyboard's name
instead. For the other kind, the keyboard's section there lists its eight
knobs above its button jobs. Press **Learn** and turn the knob. Tick **The knobs are
endless** for knobs that turn without stopping and send steps (around 64)
rather than a position. What you teach is kept with the input, in the setup
file. A taught knob no longer reaches the instruments as a controller, and
is never a MIDI mapping: **Learn MIDI** in the mappings says so if you turn
one.

**Everywhere, and each keyboard.** The Controls panel's second tab (also
**Options ▸ Inputs ▸ Pedals and buttons...** and **Pedals...** in the songs panel, which
go to it) is every pedal and button job in one list, each with **Learn**
and **Forget**: the set list's **Next song** and
**Previous song**; the song's **Next part, or end a vamp** and **Start / stop the
backing track**; **Tap tempo**; the loop's **Record, play,
stop** and **Clear the loop**; **Tuner on / off**; each output's volume; and, for each keyboard, **Next
sound**, **Previous sound**, **Next knob page**, **Previous knob page**,
**Next instrument**, **Next 8 sounds** and **Previous 8 sounds**. The
jobs of the rig work from a pedal on any keyboard, in every sound; a
keyboard's own jobs are per keyboard, and on a keyboard StageRig talks to
can be one of its own buttons. **Next sound** passes over empty sounds.
**Next 8 sounds** goes to the next eight (8–15 after 0–7) that have
anything in them, to the same place among them if that one has something,
else to the first that does: for a long set list.

**Learned.** The third tab is every knob, pedal, button and key that was given
something to do, with what it does and where. **Change...** gives that job to
another control, and **Forget** takes it off. A control that does the same in
several sounds is one row: **Show** opens it on the sounds.

**When a knob is not where the value is.** A knob or fader that sends
where it is (not an endless one) is often somewhere else than what it
turns: you changed sound or knob page, or moved the value on the screen or
the tablet. Turned as it is, it would make the value jump. **When a knob is
not where the value is**, under **Knobs and faders** in the same list,
says what happens instead:

- **Pickup** (the first choice, and what every rig has until you change it): nothing
  changes until the knob reaches the value or passes it; from then on it
  has it. While it waits, the knob's value reads **up to 64%** or **down
  to 64%** on the keyboard's screen, the Stage view and the tablet, and the
  Stage view's dial has an amber mark where the knob is.
- **Scale**: the knob works at once and the gap closes as you turn it, so
  knob and value meet at the end of its travel.
- **Jump**: the value goes wherever the knob is, as before.

Each keyboard can have its own choice (**When its knob is not where the
value is**, under its name), or follow the rig's. It covers a keyboard's
eight knobs, MIDI mappings from a knob or fader to a parameter, an
instrument's level or how much of a shared effect a sound uses, and an output's volume pedal. Switches
(a Leslie's slow and fast, an effect on or off), the wheels and aftertouch
always go straight through. The knobs and dials on the screen are never
held back. A knob that has the value lets go of it when something else
moves it, and waits again.

**The Physical knobs window.** The **Physical knobs** button on an instrument shows the
eight knobs as eight boxes, in the order they sit on any keyboard, each
with the parameter it turns, its value, and a bar of how far up it is; the
box of a knob you turn on the keyboard lights up. The layout belongs to the
plugin, so every sound with that plugin uses it. It takes a keyboard
StageRig can talk to: a Komplete Kontrol (S MK1, MK2, MK3, A or M), a
Launchkey MK4, any MIDI 2.0 keyboard, or one whose eight knobs you taught
in the Controls panel (**Everywhere, and each keyboard**); those with a screen show the names and values.

- **Layout** says what the knobs follow. **Automatic** is the maker's
  pages, for a plugin that has them, or else StageRig's picks (the front
  panel's knobs) and then every parameter, eight at a time. Change anything
  and the layout becomes **yours**, saved as you go, with Automatic still
  there to go back to. A plugin that holds many instruments (Kontakt) can
  have a layout per instrument, and each sound chooses the one it has
  loaded.
- **Pages**: tabs across the top, or a list when there are many. **+ Page**
  adds one; the name is what the keyboard's page buttons step to.
- **A knob**: click its box, then choose the parameter underneath -- the
  list is searchable -- or press **Pick it in the plugin's window** and move
  the control in the plugin's own window. Give it a short name for the
  screen if the plugin's own name is long. **Clear** empties it.
  **Make it a button** is for a control that is on or off rather than a
  range: it leaves the knobs and joins the instrument's buttons (below).
- **Buttons** (its own tab): the instrument's on/off controls, in the order
  they are shown, the ones you want most first. A button takes none of the
  keyboard's eight knobs. On the Stage view the buttons sit beside the
  instrument's name, green when on; on the tablet they are a row of large
  buttons above the knobs. Add one from the list of the plugin's controls,
  or press **Pick it in the plugin's window** and press it there -- the way
  to find a Kontakt instrument's buttons, which Kontakt gives as ranges.
  Name it, move it **Earlier** or **Later**, or **Remove** it. The same is
  a right-click away on the Stage view: on a knob, **Make it a button**; on
  a button, **Move earlier**, **Move later**, **Take it out of the buttons**.
- **Key colours** (the other tab): runs of keys with a colour and a name,
  such as keyswitches, a drum kit's pads, or the range a sampled instrument
  has. Notes are as the plugin hears them (**C1**, **F#2**, or a number),
  so they stay right whatever the instrument is transposed by.
- The line at the bottom says which keyboards show or turn these knobs, and
  which pedals this sound maps to the plugin, so the two kinds of control
  are never a mystery to each other.

**Sharing a layout.** **Share... ▸ Export this layout, to share...** writes the layout to a file
(`*.stagerig-controls`). Anyone with the same plugin can bring it in with
**Share... ▸ Import a layout someone shared...**. The same menu has
**Rename this layout...** and **Delete this layout**, which puts the knobs
back to automatic and has no undo. **Remove page** takes a page of knobs
away, and **+ Keys** on the key colours adds a range of keys. The file names the plugin's parameters as well as
their ids, so it works on another computer. Your layouts are files in the
`Knob layouts` folder beside StageRig's settings, and a file dropped in
there is a layout within a couple of seconds, no restart needed; one edited
by hand is read again the same way.

**The lights.** On a keyboard with a light guide, each instrument's keys are
lit dimly in its own colour: a split shows as two colours, and keys that
play nothing stay dark. A setup's runs of keys are lit at full strength on
top. With the song or live transpose on, the lights move with it, so they
always mark the keys to press.

**Keyboards StageRig talks to.** Any keyboard can be taught as above. These
are also driven directly, and are found when plugged in, also mid-show:

| Keyboard | What it does | Notes |
|---|---|---|
| Novation Launchkey MK4 (and Mini MK4) | Its encoders turn the knobs without teaching. Its screen shows the input, sound and page, and each knob's name and value as you turn it. Its buttons and pads can be taught. | Built from Novation's published programmer's guide. Found by itself; **Plain MIDI** in **Your keyboards** turns it off for one. |
| Native Instruments Komplete Kontrol S MK2 and MK3, A-series, M-series | StageRig is the DAW and each sound a track: the eight sounds the one in play is among (0–7, 8–15 and so on) are named across its screen, with the one in play selected. Its track buttons (and preset arrows) step to the next or previous sound, past empty ones, and choosing a track plays that sound. In the mixer view its bank arrows go to the next or previous eight sounds; in the plugin view they turn the knob page. Its knobs turn the instrument's knobs, named and valued in the plugin view; in the mixer view each knob's name and value show beneath the sound names. On an S MK3 the plugin view also lists the sound's plugins, and choosing one there gives it the knobs. Its other buttons can be taught. | Speaks Native Instruments' DAW protocol, as REAPER's ReaKontrol does. Found by itself; an MK3 that answers MIDI-CI is talked to that way instead, and **Plain MIDI** in **Your keyboards** turns it off for one. An MK3 has the port itself. For an MK2, an A or an M the port comes from NI's Host Integration, so it works on Windows and macOS with NI's software installed; on Linux these can only be taught. Checked byte for byte against ReaKontrol's source (the handshake, every message both ways, the port names), with tests pinning each; not yet tried on one of these keyboards: tell us how it goes. One known gap: on Windows and macOS, Host Integration gives an MK1 the same DAW port, where it speaks Mackie Control rather than this protocol, so StageRig would address an MK1 there in the wrong language; on Linux an MK1 is driven directly instead. |
| Any keyboard that speaks MIDI-CI Property Exchange (MIDI 2.0's standard way to share names), such as Korg's Keystage | Its screen shows the sound in play, and it can choose among the sounds with something in them. Its knobs are named and valued as the instrument's knobs; those not taught are told to send controllers 102 to 109, which then turn the knobs. | StageRig asks each keyboard an input plays from, once, when it finds it; one that does not speak MIDI-CI ignores the question, and a Komplete Kontrol MK1 is never asked. The standard, so it comes first: a keyboard that answers it is talked to this way even when StageRig also knows its maker's protocol. The knob names use Korg's own resources, which its Keystage reads. Built from the MIDI Association's published specifications and Korg's; not yet tried on a keyboard: tell us how it goes. |
| Native Instruments Komplete Kontrol S25/S49/S61/S88 MK1 | Its eight knobs turn the knobs without teaching, and its light guide shows the keys. Its nine small screens show the sound's name on the first and, over each knob, its name, its value and a bar of how far up it is; names too long for eight letters are shortened. Its buttons can be taught. | Linux only, and plain MIDI until **Plain MIDI** is unticked for it in **Your keyboards**. As plain MIDI only its keys, pedals, wheels and touch strip are heard: the knobs and buttons never reach its MIDI port (they speak only to Komplete Kontrol's own software), so they cannot be taught, and Learn waits in vain. Untick **Plain MIDI** and they work by themselves. Worked out from the keyboard, not a published guide. Tried on an S88: the lights, all eight knobs (turned and touched) and the buttons, and unplugging and plugging it back in, which StageRig picks up by itself. The screens were worked out with the help of shaduzlabs' cabl library. Plug it into a port on the computer itself: through a hub (an internal one counts) it has been seen to fail to start, and a full power-down at its switch brings it back. If it stops answering, StageRig says so and the keys still play. StageRig's package lets you reach it; built from source, install `Resources/70-stagerig-komplete-kontrol.rules` in `/etc/udev/rules.d` and plug it in again. The lights assume the keyboard's own Octave and Transpose buttons are left alone; use StageRig's transpose instead. |

The keys of every one of these are ordinary MIDI and play as any keyboard.
Other keyboards can be taught as above. The light guides of the Komplete
Kontrol MK2 and MK3 are not driven yet.

## Outputs and master effects

Everything an input makes -- and every shared effect -- lands on an **output**: a pair of the audio
interface's channels. A new setup has one, *Main*, on channels 1-2, and that is
all most rigs need. **Options ▸ Audio and sync ▸ Outputs and master effects...** is where there
can be more:

- **+ Add** makes an output on the next free pair -- *Output 2* on 3-4, say. If
  the interface has not opened those channels yet, open **Audio...** and tick
  them; the **Interface channels** list offers only channels that are open.
  **Name** renames the output; **- Remove** takes it away and moves its
  inputs to the first one. The last output cannot be removed.
- Each input has an **Output** chooser below the inputs list. Put the lower
  manual on its own output and the desk gets it on its own channels; put a
  click track on the in-ear pair.
- Each instrument in a sound can have an output of its own too: **TO OUTPUT**
  on its row (shown once there is a second output). Layer a piano and an
  organ on one keyboard, send the piano to 1-2 and the organ to 3-4, and the
  front-of-house engineer balances them apart, with no second keyboard input
  to set up. An instrument on its own output skips the sound's effects and the
  keyboard's input effects (its own effects, and the shared effects, still apply); put
  an effect it needs on the instrument itself. A ready sound brought in from
  elsewhere plays every instrument on its keyboard's output.
- Every output has a **Master volume** and **MASTER EFFECTS**, applied to
  everything that lands on it: a limiter or EQ on the way to the desk. These
  effects are not part of any sound, so a program change never restarts
  them.
- A pedal or knob can move that volume -- a master fader without touching a
  plugin: press **Learn...** beside the volume, or right-click the output's
  fader in the mixer, and move it. It works on any keyboard and channel, and any value counts
  (a fader is not a press). A fader taper: half way is -12 dB under the
  top. The top is 0 dB unless you choose more: once a pedal is taught, the
  box beside it (**Pedal up: 0 dB**) goes up to +12 dB, for a quiet room or
  an interface that needs the push. The pedal takes over the volume as the
  rig's **When a knob is not where the value is** says (Pickup unless you
  change it), so after a move of the volume on the screen it waits until
  it gets there.

The tablet's **GUI** chooser lists an output's master effects under every input
that lands on it, along with the input's own effects and the shared effects
its sound uses.

### Monitor mixes: each player's own mix for in-ears

An output can be a **monitor mix**: besides anything sent to it, it hears
every input, the backing track and each shared effect, each at a level of its
own in that mix. The first output stays the main mix and does not change,
so a player can turn themselves up in their ears without the room knowing.

1. Add an output on the channels the in-ears (or a wedge) are plugged into.
2. Select it and tick **A monitor mix (in-ears): it hears every input**. It
   starts as a copy of the main mix: everything at 0 dB, and each shared effect as
   loud as it is there.
3. **Open this mix** opens its levels: one bar for each input, one for the
   **Backing track** (with any shared instruments) and one for each shared
   effect, by its name. All the way down is off; a double-click is 0 dB. The output's
   own **Master volume** is how loud the whole mix is.

The levels are saved with the setup. Each needs a pair of channels of its
own, so an interface with four outputs gives the main mix and one monitor mix,
one with eight gives three. An instrument or a backing-track file sent
straight to the monitor output (a click only the drummer hears) still plays
there as before. On the tablet, a player picks the mix as their own and
moves these levels from the stand: see [The Mixer tab](#the-mixer-tab).

### More outputs than one interface has

StageRig plays through one audio interface, the one chosen in **Audio...**,
and every output is a pair of its channels (or one channel, for mono): up
to the first 64. If you need more outputs, get **one interface with enough
outputs** -- an 8-output interface gives four stereo pairs, and a digital
mixer that works as a USB interface often gives 16 or more.

Linux's sound system can join two interfaces into one device, and StageRig
would see all their channels. For a show, we advise against it:

- **Two interfaces keep two clocks**, and the clocks drift apart. The
  sound system keeps them in step by resampling one of them all the time,
  which adds delay on that interface and takes processor time the plugins
  could use.
- **Twice the things that can fail.** A USB lock-up or a loose cable on
  either interface can take the joined device down, and every output with
  it, not just the outputs on that interface.
- **StageRig is not tested this way**, so a problem on stage would be one
  nobody has seen before.

If you already have two interfaces that share a clock -- one set to follow
the other through a word clock or S/PDIF cable -- the drift goes away, but
the other two reasons remain.

### The mixer

*On video:* [Mix the Whole Band](https://youtu.be/utrDvdshOQQ) goes through the mixer in under three minutes, and
[Guitar and Vocals](https://youtu.be/382Ot36g-9M) shows a part that fades.

**Mixer** in the toolbar puts the mixer along the bottom of the main window,
as **Keys** does the keyboard. **Full size**, at its top right, gives it the
whole window, with the songs beside it; **Options ▸ Audio and sync ▸
Mixer...** opens it in a window of its own. It is the whole rig side by side,
every level with a meter.

**Whose mix it is** is the row along the top. The faders are one mix at a time,
and the line beside the tabs says which, and whether it is for every sound and
song:

- **Main** is what the audience hears: your first output, by the name it has
  under **Outputs**. It is where the mixer opens;
- after it, a tab for each monitor mix, by its name: the faders become what that
  player hears;
- **+ Add** puts something new on the mixer: an **input** (a keyboard, a
  microphone or an instrument), a **group**, a **shared effect**, for which you
  choose the plugin, or a **monitor mix** on two free outputs of the interface.

In a narrow window the tabs are one button with a menu.

**What is this?** Point at anything in the mixer, and the line along the bottom
says in a sentence what it does.

**The main mix** reads from left to right as the sound goes:

- **Inputs**, the same ones as in your INPUTS list. A strip belongs to the
  input, not to the sound, so it stays where you put it as sounds and songs
  change;
- **Groups**, the groups you have made (see below);
- **Click**, the level of the click and the count-in;
- **Shared effects**, such as one reverb that every input can use. **Used by:**
  names the inputs that use it now, by their own knob or by the sound they are
  on; under it is the effect itself; **Each input...** shows how much of it
  every input gets, side by side; then the fader, how loud the effect is; and at
  the bottom **To Main**, the output it plays on, which you press to choose
  another. The fader is its level there and nowhere else: every monitor mix
  hears the effect too, at a level of its own. One with no plugin yet has only
  **Choose an effect** and **Remove...**, and no input is offered it. Each has a
  colour, the same on every knob for it, and pointing at a knob lights up its
  strip;
- **Outputs**, each output's volume, with its master effects. Under its name is
  what it is for and the interface's channels it plays on: **Main mix**, the
  first one, is what the audience hears; a **Monitor mix** hears every input at
  levels of its own; an **Extra output** plays only what is sent to it. In
  amber, another output plays on the same channels and the two are heard
  together. The button at the bottom is **Open this mix** on a monitor mix,
  which goes to its tab, or **Output settings** for the output's channels, its
  volume pedal, and making it a monitor mix.

**An input's strip**, from the top down:

- **the sound it is playing.** Press it for that sound's instruments beside the
  input, each with a fader, an **On** switch and **Open** (and, for an audio
  input, its **Input level**). Press it again to put them away. These change
  with the sound;
- **INPUT EFFECTS** (*every sound*) and **SOUND EFFECTS** (*this sound*). The
  input's stay whatever sound it is on; the sound's belong to the sound that is
  playing and change with it. (A keyboard is heard through its sound's effects
  first and its own last, a microphone or a guitar through its own first.) With
  the sound's instruments shown, a sound's one instrument has the same list;
  where there are several, each lists its **INSTRUMENT EFFECTS** (*this one
  only*), which are also at the top of the sound's. Click a name to open the
  effect, and its light to bypass it. **+ Effect** adds one of your plugins.
  Right-click for the order, removing it, and all of them in one window, where a
  pedal can be taught to switch one;
- **SHARED EFFECTS**, a knob for each: how much of it this input gets. The
  effect itself is on its own strip (see below);
- **Groups**, the groups it is in, once there are any;
- **Pan**, where it sits from left to right. Double-click for the centre;
- **the fader**, how loud the input is in the main mix. Its shared effects
  follow it, so pulling a singer down pulls their reverb down too. The monitor
  mixes do not follow it: turning the guitar down out front leaves it where the
  drummer had it;
- **Mute**, for the main mix too: it silences the input out front, and its
  shared effects with it. The monitor mixes keep it, so a singer muted between
  songs still hears themselves;
- **Solo** (see below).

A low mixer has no room for all that, and puts the effects and the shared
effects behind a button each: press **Full size** to have them on the strips.

**An effect of its own, or a shared one?** An effect on the input is for that
input alone, and all of its sound goes through it: an EQ, a compressor, a gate.
A shared effect is one the whole band uses, a reverb or a delay: each input
takes as much of it as it wants, there is one to set instead of eight, and the
band sounds as if it were in one room.

**An input's shared effects.** Each input has a knob for every
[shared effect](#shared-effects-one-reverb-for-every-sound), with the effect's
name and how much of it there is. Drag it up or down; double-click for off. It
belongs to the input, so a singer keeps their reverb whatever sound they are on,
and what a sound uses under its own **SHARED EFFECTS** comes on top of it. It
follows the fader, so the reverb goes down with the singer, and it follows the
pan. Right-click it and choose **Fixed**, and the effect stays as it is when the
fader moves, in the centre; the knob then says *(fixed)*. **Mute** silences both
kinds. With no shared effect made yet, **+ Shared effect** asks which effect you
want, makes the first one and puts some of it on this input. One with no plugin
has no knob here and makes no sound; its strip under **Shared effects** is where
to give it one. Switching the effect off with its light silences it, and only
the inputs' own sound is left.

To set one effect for the whole band, press **Each input...** on its strip. The
first fader is how loud the effect is, and the others are how much of it each
input gets. The button under each says **Follows** while the effect goes down
with that input's fader; click it for **Fixed**. **Back to Main** returns to the
mix. The amounts are the same in every song.

**The monitor mixes on the faders.** Every output that is a monitor mix (see
[Monitor mixes](#monitor-mixes-each-players-own-mix-for-in-ears)) has a tab.
Press the drummer's and the faders become the drummer's ears: the mix's own
level first, then a fader for every input, the backing track, each shared effect
and the **Click** as they are heard there. Nothing moved in that view changes
the main mix. The click starts at off in every mix: bring it up for whoever
wants it, as loud as they want it. (The output a song already plays its click on
goes on getting it at the **Click** fader's level.) Each fader is the input's
level in those ears against how it sounds after its own effects and ahead of its
fader in the main mix: 0 dB is as it arrives. The meter beside it shows what
reaches the mix. A monitor mix is the same in every song.

**Hear the main mix**, under the monitor mix's own level, puts the main mix in
those ears: while it is on they play exactly what leaves the first output,
master effects and all, at their own volume, and not their mix. It is for
checking the sound out front from the stage, it is never saved, and switching it
off brings the mix back. A tablet with its own monitor mix has the same switch
at the top of **My mix**.

**Solo.** **Solo** on an input lets you hear it alone, and several can be soloed
at once. Where you hear it is under **More...**, at the bottom right, in
**Solo to**. Left at the main mix, every other input goes quiet there for as
long as the solo is on, which is for a soundcheck and not for a show. (The
backing track and the monitor mixes carry on.) Pointed at an output instead --
one you have made for your headphones -- that output plays the soloed inputs by
themselves, as they sound ahead of their faders, and the main mix does not
change at all; with nothing soloed it goes back to what it normally plays, and
**Solo to:** at the bottom says which output it is. **Clear solos** appears
while anything is soloed. Solos are never saved, so a setup cannot open with
half the band silent.

**Groups.** **+ Add**, beside the tabs, then **Group** makes one fader and one
**Mute** over several inputs: the vocals, the drums, everyone but the singer for
the talk between songs. It asks at once for a name and which inputs are in it.
Its strip lists them, and **Inputs...** there changes them; so does **Groups**
on each input. An input can be in several. A group's fader comes on top of the
inputs' own, and its mute silences all of them at once, in the main mix.
Right-click a group's name to remove it. There is room for eight.

**A song's own mix.** The main mix's faders and mutes are the same for the whole
show, until a song needs its own: someone else takes the lead, the acoustic
number wants the drums down. Choose the song, tick **This song's own mix**
beside the tabs, and set the inputs and groups for it. The line there then says
that the faders are for that song only. From then on the mixer goes there each
time that song is chosen, and returns to the show's mix at the next song without
one. What you move while the song is up is kept for that song alone; untick it
and the song plays on the show's mix again. Pans, the monitor mixes and the
click's level stay as they are for every song. A song shared as a file leaves
its mix behind, since it names this setup's inputs.

**More...**, at the bottom right, has what is needed only now and then:
**Solo to**, **Find feedback** and **Record each input too**. What is switched
on stands beside it, to see and to switch off.

**Find feedback**, under **More...**, listens to every microphone and audio input
for a ring: one steady, narrow tone standing clear of everything around it,
which is what feedback is as it starts. When it hears one, a red button says
where -- *Vocals rings at 2.51 kHz: cut it* -- and pressing it puts a narrow
12 dB cut at that frequency on that input, ahead of its effects, so the
main mix and every monitor mix are rid of it. If it still rings there, pressing
again makes the same cut 6 dB deeper. To ring out a room before the show,
switch it on and bring the microphones up slowly, cutting each ring as it is
named. **cuts...** lists the cuts made, each to take out again; an input
holds up to six, and they are saved with the setup. A held note from a
flute, a whistle or a pure synth can look like a ring: nothing is cut until
you press the button.

**Record each input too**, under **More...**, makes a recording a multitrack: see
[Recording the gig](#recording-the-gig).

The instruments' faders are the same levels as everywhere else, so nothing
there is new to learn: move a fader and the instrument's **Level** moves with it, and while a
song with parts is up the change is for the part, as it is in the main
window. The window follows you as you change sounds. Double-click a fader
for 0 dB, or type a number under it. A meter is green, amber from -9 dB and
red in the last decibel, with marks at -6, -12, -24 and -48 dB. A line holds
the loudest it has been for a second and a half, and the small light over
it comes on when it reaches the top and stays on until you click it, so an
input that clipped while you looked away still shows. A group's meter is
the loudest of its inputs.

## Songs and set lists

*On video:* [Songs Deep Dive](https://youtu.be/vR5yD0FFda8) shows this
chapter and the ones after it -- parts, charts, backing tracks and set lists
-- being played.

A **song** is the moment the band starts playing: one
sound on each keyboard, at the right tempo. A **set list** is the order the
songs come in. Without this layer, starting a number means picking Upper 002,
then Lower 001, then the tempo -- three actions, at the wrong moment.

The songs panel is at the far left: every song on top under **SONGS**, the
running order of the chosen set list below under **SET LIST**. **Songs** in
the toolbar hides and shows it.

Each song's row shows its name, then its tempo, a sound per keyboard
(*002 Rhodes   001 Bass*), *♪ chart* when it has one, or *(no sounds stored
yet: press Capture)*. While a song's backing track is being read in, the line
beside **Play** says *loading*.

### Making a song

Get it right first: pick the sound on each keyboard, set the tempo.
Then press **+ New song**. The dialog shows exactly what is about to be stored and
asks for a name.

That is the whole idea -- a song remembers what was loaded when you captured it,
rather than being filled in by hand. To change which sounds a song uses:
select the song, set each keyboard to the sound you want, press **Capture**.
It stores what each keyboard is playing now, plus the tempo and transpose
(a song whose transpose moves the chart keeps its own), and the status line
says what was stored. When the song being played has parts, the button reads
**Capture part** and stores into the part that is up, since the parts are what
the song plays. When the song selected is not the one being played, it asks
first.

A song holds a **program number per input**, not a copy of the plugins. So
editing sound 002 changes every song that uses it: one place to fix a sound.
An input the song does not name is left alone, which is what you want for a
keyboard you are not using in that number. **Edit...** sets that per
keyboard: pick **Leave it alone: keep whatever it is on**, and Capture keeps
it so.

- **Edit...** opens the song: **Name**, **Stage notes**, **Tempo**,
  **Transpose**, **Written in** and **Scale**, **The transpose moves**, and **Save**.
- **Stage notes** are free text shown under the song on the tablet while it is
  playing -- the key, a count-in, "watch the horn stabs": whatever you would
  write on a paper set list.
- A **Tempo** of blank means "leave the tempo alone", which is not the same as
  zero. Use it for a song where the tempo is whatever you last tapped.
- **Written in** and **Scale** are the song's key as it is written -- D
  major, A natural minor: the key of its chord chart and the parts you made.
  Selecting the song puts every **Scale** and **Run** effect that follows the
  song's key (they all do unless you pick a key on the row) into the key that
  sounds. A chord chart that names its key (`{key: G}`) is shown in the
  song's key. *None* leaves every effect on its own key and every chart as
  written.
- **Transpose** is how far from the written key the song is played tonight
  -- down a step for the singer: written in C, played in A#, -2. Selecting the
  song applies it. **The transpose moves** says what it moves:
  - **The keyboards** (as every song did before): the chart stays as written,
    you play the shapes you know, and the keyboards sound lower.
  - **The chart**: it is shown in the key played, A#, and the keyboards play
    as they are -- for a player who reads the chart rather than the hands.
    This needs a written key and a chord chart with a `{key:}` line; a song
    without them always moves the keyboards, by semitones.

  Either way the Scale and Run effects play in A#, and a backing track set to
  **Shift the files too** moves by the transpose.
- **Key...** beside **Chart...** does the same in a small box, for the song
  selected: the written key, the key to **play in** (or **-** and **+** a
  semitone at a time; **Back to written** clears it), and what the shift
  moves. Each change is made at once, so it is the quick way to move a song
  at the gig. Its button shows the key: *Key: A# (C -2)*.
- On the tablet the key shows under the playing song; **tap it** for the same
  choices from the stand -- the written key and scale, the key to play in,
  **-** and **+**, **Back to written**, and **The keyboards** or **The chart**
  when the song has a chart that can move. The effects and the chart follow
  at once, and so does the laptop.

  *On video:* [Play a Song in Another Key Tonight](https://youtu.be/_MVvn1iuYhE) moves a
  song to E flat from the tablet, moves the chart instead, and takes the backing tracks along.

- **Find a song** above the list narrows it as you type -- by name, by stage
  notes, or by what it loads ("kontakt", "002") -- for a list that has grown
  past scrolling. Escape clears it; the selection follows the song.
- **Delete...** deletes the selected song, after saying how many set lists it
  will be taken out of. It cannot be undone.
- **Right-click a song**, in either list, for a menu that does not play it:
  **Edit...**, **Duplicate song**, moving it to the top or the end of the set
  list, taking it out, and **Delete song...**. The arrow keys also choose a song without
  playing it; **Return** plays it.
- **▲ ▼** beside the songs list reorder it. Set lists keep playing their own
  order: they follow the song, not its position.
- **Chart...** is the song's sheet music: open one, **New chord chart...**,
  **Attach a file...** and **Remove** (see *Charts on the stand*).
  **Parts and backing track...** opens the song's own window: its parts --
  verse, chorus, solo -- and what every keyboard plays in each (see
  *Parts*), and below them its backing track, if it has one: the audio and
  MIDI files, with the parts on a timeline (see *Backing tracks*).

### Making a set list

**Set list...** is the menu for set lists: the ones you have are listed under
**Set lists** -- click one to make it the active set list -- then **New set
list...**, **Rename this set list...**, **Duplicate this set list**, **Move this set
list up**, **Move this set list down** and **Delete this set list...** (which
asks first; the songs themselves are kept).

**Drag a song** from **SONGS** to its place in the set list, or drag a row of
the set list to another place: a line shows where it will land. Or, with a
song selected, **Add to set list** puts it at the end, **▲ ▼** beside the set
list order it, and **Take out** takes it out of the set list without deleting
the song.

Set lists can be made, ordered, copied and deleted from the tablet too:
**Edit** beside its find box (see *Set list* under *The tablet*).

A song can appear in more than one set list, and more than once in the same one
-- encores happen.

### Playing a set list

Click a song to load it: every input it names, and its tempo, at once. A click
in **SET LIST** also moves the position the footswitches step from; a click in
**SONGS** loads the song without moving it. While a song from outside the set
list plays, the song that **Next song** goes to is marked **NEXT**. Taking the
song you are playing out of the set list does not lose your place either:
**Next song** goes on from where it was.

A click on the song that is playing already, with its backing track running,
does nothing, so a stray click cannot start it over: press **Stop** first.
**Previous song** and **Next song** above the set list step through it.

Loading a song is a program change on every input it names, so **Tail** and
held notes apply as they do when you change a sound by hand: nothing is cut
off mid-note. Changing a sound on a keyboard does not change the song.

Two footswitches do the same. **Pedals...** learns them: on
the **Next song** and **Previous song** rows press **Learn...**, then the pedal,
rather than looking up what it sends, and **OK** (**Forget** unlearns one). They work whatever is loaded and whatever input they arrive
on, and they say where you are ("2/8 Green Onions") in the status bar,
because a pedal gives no feedback of its own. Stepping stops at the end rather
than wrapping round to the first number. The same list learns pedals for
**Next part, or end a vamp**, **Start / stop the backing track**
and **Tap tempo**. The next-part pedal is the one a player lives on: it steps
the song's parts -- with a backing track, landing as the song sets (end of
the part, next bar or next beat) -- and releases a vamp.

On the tablet, the Set list tab is the same thing from the stand -- see *The
tablet*.

### Giving a song to another player

**Share...**, beside the find box in the songs panel, has **Save "..." as a
file to send...**, which keeps the selected song as one file: the sounds each keyboard plays, the song's parts, tempo, key and
notes, and every chart on it. Say something about it if you like, and which
keyboard carries the song. The dialog lists what goes in, and says what
cannot: the backing track's recordings, the setup's shared effects, an audio
input's sounds, and messages to your own MIDI devices.

**Share... ▸ Open a song file...** opens one, or drop the file on the songs
panel. It names any plugin that is missing here, and asks which of your
keyboards plays which part. Nothing you have is replaced: the sounds go into
empty places, the charts beside your own, and the song to the end of the
list. Put it in a set list as any other.

**When you have fewer keyboards than the song.** Put two parts on one
keyboard and choose how to play them:

- **Split the keyboard** -- both at once, one part under each hand. Choose
  which goes on the left and where the right side starts. A side that lands
  out of reach can be moved by octaves, and the sustain pedal can hold both
  sides or only one.
- **Play one part** -- the other is left out.
- **Take turns** -- every part of the song becomes two, one for each sound.
  **Next part**, on a button or a footswitch, goes from one to the other.

**Through the community library.** **Share... ▸ Find songs in the community
library...** lists the songs other players shared, with the tempo, key, parts
and charts of each; **Add to my songs...** opens one just as a
song file opens.
**Share... ▸ Share "..." in the community library...** puts the selected song
there for everyone. Say who it is by and what kind of song it is, and choose
whether its charts go too. Sharing needs the same sign-in as sharing a sound,
and you can take the song down again. The songs are on the website too, at
[stagerig.org](https://stagerig.org/library.html#songs), for anyone to look
through and download.

It is all ordinary StageRig afterwards: change the split, the levels or the
parts as you would in a song of your own. Whether the pedal holds an
instrument is in the menu of channels it listens to (**Held by the sustain
pedal**).

### Parts: the stretches of a song

A song is rarely one sound from start to finish: the verse wants the piano
alone, the chorus the pad under it, the solo a lead on top. In StageRig a
song has **parts**, and the song in play steps through them in order, from
**Next part** on the songs panel, a footswitch (**Controls ▸ Next part,
or end a vamp**), the numbered buttons under the panel's
transport, the keyboard's own buttons or the tablet. In a song played by
hand each change lands the moment you ask for it; in a song with a backing
track it lands where the song says -- at the end of the part, the next bar or
the next beat (see *When a part change lands*). Either way the keys you hold
keep sounding.

**Parts and backing track...** under the songs list opens them, at the top of the song's window. Building a song is done from
the keys: set every keyboard up for the first part, press **+ Add part**;
set them for the next part, add another. A part holds, for every keyboard,
its sound and each of that sound's instruments on or off and at its
level, and each of its effects on or bypassed, so one sound can carry the
whole song: put the piano, the pad and the strings in it, turn the pad off
and add the verse, turn it on and the piano down and add the chorus. A song
in ten parts takes one sound, not ten. The same goes for a sound you use
in many songs: one B3 sound with an amp simulator on it, the amp bypassed
in the songs that want it clean, on in the ones that want it driven, with
the part deciding. In the window each part has **Go** (go there now),
**Capture** (make it what is playing now, keeping its other actions; the
button then reads **Undo**, which puts back what the part held),
**Actions...** (a backing-track part muted, a cue to a lighting desk
or a hardware synth, or any instrument or effect by hand) and **▲** to move
it up (a part of a backing track has its time and a **Vamp** tick there
instead); click a name to rename it. Entering the song enters its first part,
and the part in play is lit.

**A key, pad or pedal for each part.** When you decide on the spot what comes
next, stepping through in order is no help. Click **Learn...** beside a part,
press what should take you there, then **OK**: a pad, a button, a footswitch -- or,
on a keyboard that has none to spare, a key you do not play in this song, the
lowest ones for instance. From then on it goes straight to that part, from
any other. It does only that while the song is up: a key given to a part
makes no sound, and a keyboard with lights shows it in amber, brightest for
the part in play. In every other song it is itself again. A keyboard's
program buttons can be learned too, whatever **Program changes pick** says.
The button shows what was learned; click it to learn another or forget it.
With no key to spare either, the tablet has a button for each part, by name.

**Fades.** A part normally puts each instrument where it belongs at once.
Pick a time in the part's **No fade** box (1, 2, 4, 8 or 16 seconds) and
the instruments glide there instead when the part is entered: one the part
switches on fades in, one it switches off fades out with the notes you were
holding still ringing, and a level that changes moves smoothly. A pad that
swells in under the last chorus, or strings that fade away through the
outro, is a part with a fade. It is the instruments' levels that fade;
effects and sounds still switch at once.

What a part does to an instrument or an effect is for the part only: the
sound as saved is never changed by playing it, and picking the sound any
other way -- from the list, a pedal, the keyboard's own buttons -- plays it
as saved. The instrument rows, the effect rows, the Stage panel and the
tablet show what plays now. Turning an instrument or an effect on or off, or
a level, while a song with parts is up is for that part too: the status line
says so, the sound as saved (and every other song that uses it) is
unchanged, and the part keeps it once you press its **Capture**, or **+ Add part** in
a song played by hand (on a backing track **+ Add part** marks a new part
where the track is, holding nothing until its **Capture** is pressed). With no song with parts up, the same switch changes the sound
itself. A part keeps what it was captured with until you press its
**Capture** again.

**Program changes pick the part**, under the parts in the song's window and
under **Options**, lets a keyboard's patch buttons step through parts instead
of sounds (or **Program changes pick the song**, through the set list); the next
section says exactly what a program change does with each.

A song with a backing track is on the track's clock: the same window shows
a timeline of the files above the parts, each part starts at a time on it
(see *Parts on the timeline, and vamps*), and a part asked for lands at the
end of the part in play, on the next bar or on the next beat, as the song's
**A part asked for starts** setting says (see *When a part change lands*).
Capture and Actions work the same as for a song played by hand.

### What a program change changes

*On video:* [Program Changes: a Sound, the Part, or the Song](https://youtu.be/IduFAPcfQls).

A MIDI Program Change is the number a keyboard sends when you press one of
its patch or program buttons (or step through them with its +/- buttons).
In StageRig it picks one of three things, and one choice decides which, for
the whole setup: **Program changes pick a sound**, **Program changes pick the
part** or **Program changes pick the song**. The choice is under **Options ▸
Inputs**, and the same one is under the parts in every song's window.
Whatever it picks, the status line says what it did -- *Keys, program
change 2 (3 on most devices): part 3, Chorus* -- so a device's own patch
number never leaves you guessing.

A program change can come from any input, not only a keyboard: a MIDI
foot controller's switches send them too, and picking songs from the floor
that way is common.

**A sound (the default): that keyboard's sound, 000-127.** Program 12 from
the top keyboard puts the top keyboard on its sound 012, exactly as choosing
012 in the SOUNDS list would. The other keyboards keep playing what they
play, the song and its part stay where they are, and a backing track plays
on. This is how a hardware synth behaves, and it is the right choice when
you think in sounds: each keyboard has 128, and you call them up by number.

**The part: the part of the song in play, on every keyboard.** Program 1
goes to the song's first part, 2 to the second, and so on -- on every
keyboard at once, since a part says what every keyboard plays. It does not
matter which keyboard sent it. The same patch buttons then mean intro,
verse, chorus in whatever song is up. With no song up, or a song without parts, a program change picks
a sound instead. In a song with a backing track, it asks for the part like
**Go** does, and the part lands as the song's **A part asked for starts**
says (see *When a part change lands*). It counts the song's parts as the
window numbers them: if the first part starts a little way into the track,
the stretch before it is not a part, and program 1 is still the first part.

**The song: the song in the set list.** Program 1 goes to the first song of
the set list being played, 2 to the second, and so on, from any keyboard --
the way many players run a show, with patch 5 meaning the fifth song. With
no set list chosen, the numbers count the song list instead; with no songs
at all, a program change picks a sound.

With the part or the song chosen, a number past the last one does nothing
at all, and the status line says so: a stray press cannot knock you off the
song.

**What a program change never does:** it never changes a sound as saved. A
part plays its sounds with its own instruments and effects on or off, and
picking the sound any other way plays it as saved.

**Which program changes count**, per keyboard, on its input (see *Inputs*):
**Respond to Program Change** unticked ignores them all from that keyboard;
**Arrive on** says which channel they come in on. A keyboard that sends a
program change when it is switched on, or when you pick one of its own
sounds, does the same thing as pressing a button -- untick **Respond to
Program Change** if that gets in the way. Program changes inside a backing
track's MIDI files are separate: they choose what each MIDI part plays (see
*MIDI files*), not your keyboards' sounds, the song's parts or the song.

**Keyboards that count from 1.** Many keyboards show their patches as 1-128
and send 0-127, so the button marked 7 sends 6: with sounds picked, that is
StageRig's sound 006, and with parts or songs picked it is the sixth -- the
status line shows which.

| You want | Set |
| --- | --- |
| The keyboard's buttons to call up sounds, one keyboard at a time | **Program changes pick a sound** |
| The keyboard's buttons to be intro, verse, chorus in every song | **Program changes pick the part**, and parts in each song |
| The keyboard's buttons to be the songs of the set | **Program changes pick the song**, and a set list |
| A keyboard whose program changes StageRig should ignore | **Respond to Program Change** off on its input |
| To step to the next song with a footswitch | a **Next song** pedal or button under **Controls** |

## Charts on the stand

*On video:* [A Chart for Every Player](https://youtu.be/4nIGup4UY14) puts a chord chart, a score and a
guitar tab on one song, gives the trumpet its own part, and moves all three to another key.

A song can carry its sheet music -- a lead sheet, a scan, a typed chord
chart -- and the tablet shows it. Press **Chart... ▸ Attach a file...** under
the songs list, or drop a file onto a song. PDF, PNG, JPEG, GIF and WebP are
accepted, plain text (`.txt`) is shown as it is in a monospace face, and a
ChordPro file (`.cho`, `.crd`, `.chopro`, `.chordpro`) has its chords set above the
words. A ChordPro chart that names its key (`{key: G}`) is shown in the
song's key when the song has one (**Key...** on the song) -- in the key it is
played in, when its transpose moves the chart: the chords are
moved, the words are not, and the file is left as written, so one chart
serves the song in any key. A chord outside the key's scale is spelt the
way players write it: G in the key of A becomes B♭ in C, not A♯. A song may have several; they appear as tabs. **Chart... ▸ Remove
<name>** takes one off the song.

**Written music that follows the key.** A MusicXML file (`.musicxml`, `.mxl`,
or `.xml`) -- what a notation program saves with **Export ▸ MusicXML** -- is
drawn as pages of notation, on the tablet and in the chart window, and turned
a page at a time like a PDF. When the song has a key, the pages are drawn in
it: the notes, the key signature and the chord symbols all move together, and
when you change the key, or play the song in another one tonight with the
transpose moving the chart, the stand shows the new key a moment later.
Nothing else needs installing, and the file is left as it was written. A page
holds what a printed page holds; a score of many instruments is drawn smaller,
as a printed full score is, so a line holds several bars. Use **+** on the
chart page to make the notes larger.

The music is moved from the key its first key signature shows to the key with
the song's signature -- for a song in a minor key, its relative major -- so a
tune written with one flat and played in a song set to D minor stays where it
is, and the same tune in a song set to E minor moves up a tone. It goes the
shorter way, up or down, never more than half an octave. A song with no
key shows the music as written. A PDF cannot do this: it is a picture of the
page, so if you want a chart that follows the key, export MusicXML from the
program that made it.

**One part out of a score.** A MusicXML file that holds several instruments --
a full score -- can be shown whole or one instrument at a time: buttons above
the page on a tablet (**Score**, then each instrument), a box above the page in
the chart window. So one export of the score serves the whole band; there is
no need to export every part. A part is drawn the first time somebody asks for
it, which takes a moment.

A part for a transposing instrument is drawn the way its player reads it: for a
song in C, a B flat trumpet's part is in D and an alto saxophone's in A, each
with its own key signature, and they follow the song's key from there. The
file must say how the instrument transposes, which notation programs do when
the score is exported at written pitch. What a part taken from a score does not
get is the tidying a notation program gives an exported part: long rests are
shown bar by bar.

**Guitar tabs that follow the key.** A Guitar Pro file (`.gp`, `.gpx`, `.gp5`,
`.gp4`, `.gp3`) is drawn as pages of notation with tablature under it, on the
tablets and in the chart window on the computer, like written music. It is
shown one part at a time: a file usually holds the whole band, so buttons above
the page choose the part on a tablet (each remembers its own), and a box above
the page chooses it in the chart window. When the song has a
key the chart is drawn in it, the same way as written music: the key
signature, the notes on the staff and the chord names always move, and the
tablature moves the way a guitarist would:

- **Up**, the fret numbers stay as written and the page says **Capo fret 2**
  (or 3, or 5): the shapes you know, a capo, the new key. Or choose **Move the
  frets** in **Going up**, beside **Written in**: then there is no capo and the
  fret numbers themselves go up, each note on its own string, an open string
  becoming a fretted one. That suits a lead line; a capo suits open chords. A
  part that would run past the 24th fret keeps the capo. The choice is the
  chart's, for every screen.
- **Down**, the fret numbers come down, a note moving to the next string when
  it would fall below the nut. When that cannot be done -- the part uses its
  lowest open string, or a chord would be spread out of reach -- the fret
  numbers stay as written and the page says how instead: a capo the rest of
  the way up the octave when that is the seventh fret or lower, and otherwise
  the strings tuned down, which it lists at the head of the page.

**Say what key the tab is written in.** A tab follows the song's key from the
key it is written in, and files from tab sites often name none. Such a file is
shown exactly as written until you say its key: choose it in **Written in**
(C / Am, G / Em and so on), above the tab on a tablet or in the chart window on
the computer. The page then shows
that key's signature, and moves from it to the song's key. A file that does
name its key is believed; choose a key in **Written in** when it names the
wrong one. The choice is kept with the setup and every tablet draws from it.

A part with no frets, a piano or a voice, simply has its notes moved; drums
are left alone. The pages are drawn by StageRig itself, the first time a key
is asked for, and kept beside the file: nothing to install, no browser and no
internet needed. A long tab with many parts takes a second or two the first
time.

**Larger and smaller.** A chart that is a picture -- a PDF's pages, an image,
written music, a tab -- has **-** and **+** at the top of the tablet's chart
page. Each tablet keeps its own size. Made larger than the screen, the page
scrolls sideways, and its pages are turned with a tap on the left or right
third of the page or with **Prev** and **Next**. The chart window on the
computer has its own **-**, **+** and **Fit**.

**A chart for each player.** A band reads from different pages: the cellist
wants the cello part, the trumpeter the trumpet's. Give each chart to its
stand and each tablet opens its own.

- **Say whose a chart is.** Open it in the chart window (**Chart... ▸ Open
  <name>...**) and choose in **For**, at the top right: pick a stand already
  in use, or type a new one -- Cello, Trumpet, Violin 1 -- and press Enter.
  **Everyone** takes it back. For a Guitar Pro tab or a MusicXML score, which
  hold the whole band in one file, **For** is for the part shown: choose the
  part in its box, then whose it is.
- **Say which stand a tablet is.** On the tablet's chart page, choose it in
  **I play...** in the bar at the top. The tablet remembers. It appears once a
  chart has been given to a stand.
- From then on **Chart** opens that player's chart, and with **Follow** on, when
  the set moves to the next song the page moves to that player's chart for it.
  Another chart's tab can still be tapped; it stays until the song changes.

A chart nobody has been named for is found by its name: a file called
`Superstition - Cello.pdf`, or a part named Cello in a tab or a score, is the
Cello stand's.
Say it in **For** when the names do not match (Vln 1, Violin I). When a song
has nothing for the tablet's stand, the first chart is shown and the title
says there is no chart for it.

A tablet can also be told its stand by its address: add `&stand=Cello` to the
link it opens StageRig with, and bookmark that.

The file is copied, not referred to: it goes into a folder beside the setup
named after it -- `MySetup.stagerig.json` keeps its charts in
`MySetup.stagerig.charts/` -- so the pair can be moved or backed up
together, and **Save As...** brings the folder along. Removing a chart from a
song leaves the file in the folder.

A PDF is turned into page images when it is attached, so every tablet turns
it a page at a time: tap the right third of the page or swipe left for the
next page, the left third or swipe right for the previous; **‹ Prev** and
**Next ›** do the same, with the page count between them, and **← StageRig**
goes back. This needs the
`poppler-utils` package; without it the tablet scrolls the PDF instead.

### Charts on the laptop

**Chart... ▸ Open <name>...** opens the chart in a window of its own on the
laptop, to look it over before the gig: a PDF a page at a time (**< Page**,
**Page >**, the arrow keys), an image, **-** / **+** / **Fit** for the size,
and **Open in the system app...** for anything else. A song with several
charts shows them as tabs.

A typed chart -- plain text or ChordPro -- opens with its text on the left
and the page as the stand will show it on the right, so a chord can be fixed
in the dressing room: edit, watch the page follow, press **Save** (Ctrl+S).
The tablet shows the saved version from then on. **Chart... ▸ New chord
chart...** starts one from a few lines that show the ChordPro way: chords in
square brackets before the syllable they fall on, `{title: ...}`,
`{subtitle: ...}` and `{comment: ...}` for the headings; a line without
brackets is just words.

**Chart... ▸ New chord chart from copied text** makes one from a chart typed
the way they are on the web, with the chords on a line of their own above the
words. Select the chords and words where you found them, copy, and choose it:
each chord goes into the words under it, a `[Verse]` heading becomes a
heading, and the chart opens in the editor. Its `{key: ...}` line is a guess
from the chords -- check it, since that is the key the chart is moved *from*
when the song is in another. A minor key and its relative major count as the
same place: a chart in F♯m is not moved for a song in A. If a chord sits a syllable off, the copied text
was spaced that way; move its bracket.

**Chart... ▸ Find chords on the web...** opens your browser on a search for
the song's chords. Pick the version you trust, select its chords and words,
and copy them. When you come back to StageRig it asks whether to make the
chart from what you copied: one press, and it is on the song. StageRig fetches
nothing by itself -- which version is right is your call.

Writing notation -- a score with staves -- is a job
for MuseScore or the like; export its PDF and attach that.

On the tablet, a song with a chart shows a **Chart** button on its row. It
opens the chart in its own tab, which **follows the set list**: when the song
changes -- from a footswitch or the tablet -- the tab moves to the new song's
chart, and says so when the new song has none. Press **Follow** to pin it to
the song you are looking at instead. A song's stage notes are still the place
for a key or a count-in; a chart is for what does not fit on one line.

## Backing tracks

*On video:* [Backing Tracks and Vamps](https://youtu.be/uqAeEp8-8nw) shows
this chapter being played: a MIDI file's parts, an audio track's tempo,
count-in and click, parts on the timeline, vamps and footswitches.

A song can bring a backing track: audio files that play together -- a full
mix, or drums, bass and pads on their own, plus a click and spoken cues for
your in-ears -- and MIDI files, whose parts play on instruments of your
choosing.

**Parts and backing track...** under the songs list opens the song's window;
the track is under **BACKING TRACK**, below the parts. **+ Add audio or
MIDI...** adds WAV, AIFF, FLAC, Ogg or MP3 files, or MIDI files (or drop them
on the song in the songs panel). Like charts, they are copied into the folder
beside the setup, so the setup and its tracks travel together. Adding a file
also selects the song, so **Play** plays it straight away.

![Backing track for one song: three audio stems on the main output, a MIDI file whose keys, bass and drums play on General MIDI and whose strings play Upper's Strings sound, and the parts on a timeline of waveforms and notes, with the intro marked as a vamp](images/backing-track.png)

### Audio files

- **Output** -- which output it plays on. Files go through that output's
  master effects and volume like everything else on it. Put the click and cue
  file on your in-ear output and nothing else there, and the audience never
  hears it.
- **Level** -- in dB, and it can be changed while the track plays.
- **X** takes the file off the song; it stays in the folder.

### MIDI files

A MIDI file is another player in the band: it plays **parts** -- the
channels it uses, each with the name the file gives it -- and you say what
each part plays on. Under the file, the window lists them:

```
demo.mid                                              [Edit notes...] [X]
   Ch 1   Piano     [Acoustic Grand Piano · General MIDI]    0.0 dB  [M]
   Ch 2   Bass      [Fingered Bass · General MIDI]           0.0 dB  [M]
   Ch 5   Strings   [Upper: Big Strings]                     0.0 dB  [M]  [Window]
   Ch 10  Drums     [Standard kit · General MIDI]            0.0 dB  [M]
```

1. **A new file plays on the General MIDI player** with the instruments it
   asks for: drums on channel 10, bass, strings, whatever each channel's
   program change says. Nothing to set up. The player's sounds come from a
   soundfont, a file of General MIDI sounds: GeneralUser GS, which comes with
   the free StageRig Plugins pack, or else the one your distribution installs.
   **Options ▸ Sounds and plugins ▸ Choose a soundfont...** swaps in another. Without a player or a soundfont the parts window says so,
   and the parts can play on your own instruments meanwhile.
2. **Click a part's sound to change it.** The menu offers: the General MIDI
   instrument the file asks for (the first entry); **Another General MIDI
   instrument** or kit; **your sounds**, keyboard by keyboard --
   ***Upper*'s sounds ▸ 003 Big Strings** -- and, at the end of each
   keyboard's list, **Whatever *Upper* is playing**; **A MIDI device** straight
   from its port (a hardware synth, a lighting controller); anything
   **Already in this song**; or **Nothing**, which silences the part while the
   file keeps it. With a microphone input there is also **The Harmony or
   Vocoder on *Vocal mic*** -- the part makes no sound of its own, and the
   voice sings its notes (see *Harmony from a song's MIDI file*). One instrument per part. Your sounds are where your sounds
   already are -- the plugin with its patch, the split and the layer -- so a
   part goes straight to one of them.
3. **Level** is the part's level: 0 dB is as the file has it, double-click
   goes back there. **M** mutes the part -- the one you will play yourself.
4. A part on one of your sounds plays that sound as it is, whatever the
   keyboard itself is on: the strings part can play *Upper: Big Strings*
   while you play the piano on Upper. The sound is kept loaded for as long
   as a part names it. To change what it plays, edit that sound, where you
   always do. A part on a plugin gets **Window**; a part on a MIDI device
   gets **Patch recall...** for the bank and program to send it.
5. **Edit notes...** opens a piano roll for the file's notes: move, resize,
   add (double-click), delete, change velocities. **+ Part** starts a new part
   on a channel the file does not use; **Snap** sets the grid; **Play** plays
   the song's track from the green marker -- the saved file, so press **Save**
   to hear your edits; **Undo** and **Redo** are there too. Closing with
   unsaved edits asks **Save** or **Discard**. The first version of the file
   is kept beside it as *.orig.mid*; to go back to it, replace the file with
   that copy by hand.

![The piano roll: the file's four parts listed at the top with what each plays on, the bass line's notes under the song's part markers, and their velocities below](images/piano-roll.png)

Notes follow the song's parts, vamps and jumps like the audio does, every note is let
go when the track stops or jumps, and starting from a part in the middle
sets the General MIDI player to what the file had chosen by then. Your own
instruments keep their patches whatever the file says.

On the tablet, the same parts appear under **Track instruments** on the Play bar, to mute one or open its plugin from the stand (see *The tablet*).

### The Backing track input's sound

To add effects to a MIDI file's instrument, or see all of them at once, choose
**+ Add ▸ Show the backing track's instruments here** under INPUTS and select
the **Backing track** row it adds. The row says which song it is playing for
and how many instruments that song has. INSTRUMENTS shows them, with their effects,
MIDI chains and everything else an instrument has. They are ordinary
instruments in a sound that StageRig makes for the song on that input --
you never choose its number, the song does. The parts window is the short way
to the same thing. To remove a part's instrument altogether, press its **X**
here. **- Remove** on the row, or the same menu line again, puts the row away;
nothing is deleted.

**Count-in** clicks a number of beats at the song's tempo before the files
start: **No count-in** or **1** to **8 beats**. **Click** adds a metronome
through the whole song, accented on beat 1 of every bar (**4 beats per bar**
unless you say otherwise), following the track through vamps and jumps. Both
are **Heard on** the output you choose -- usually the in-ears, where the
audience never hears them. A song with no files and a click is a plain
metronome: Play runs it at the song's tempo until Stop. The tablet's Play bar
has a **Click** button to turn it on or off from the stand.

When a recording does not start on the beat -- a breath, a lead-in -- set
**First beat** (see *Finding the tempo* below) and the click, the count-in
and the bar lines all line up with it: the count-in's last click lands one
beat before the music's first.

### Playing the files at another tempo, or in another key

Once a song knows the tempo its files were made at (**Files at**, which
**Find the tempo** fills in), its files follow the song's own tempo: set the
song to 110 where the files are 117.4 (**Edit...** on the song) and they play
stretched to 110, drums, bass and all, with the click and the bar lines
along. The window says so (*files stretched -6%*). **Shift the files too, by
the song's transpose** moves the files by the number of semitones the song is
transposed by (**Edit...** on the song): the audio's pitch, and the MIDI
files' notes (channel 10, the drums, aside), so one setting takes the whole
band down a step for the singer. Each file has a **Moves with the key** tick,
on unless you untick it: untick it for a file that must stay as it is -- drums
in a MIDI file on another channel, an audio drum loop, a sound effect, a part
already recorded in the new key. It is a shift from wherever the files are, so nothing needs
to know their key; with the song not transposed it does nothing, and says so. Either change re-reads the files, which takes a few seconds,
so make it at the sound check, not between the verse and the chorus.

The stretching is StageRig's own and needs nothing installed. It is made for
the changes a gig needs -- a few percent of tempo, a few semitones -- and a
track pushed far from its own speed starts to smear, as every such method
does. Blank **Files at** and the files play exactly as they are.

### Finding the tempo

Under **Tempo** the window says what tempo the song uses: its own, or
whatever the tempo is now when the song sets none (**Edit...** on the song
sets it by hand). **Find the tempo in the audio...** listens to the song's
longest audio file and comes back with its tempo and where the first beat of
a bar falls -- *123.4 bpm, with the first beat of a bar at 0:00.42* -- and
asks before using it. **Use it** sets the song's tempo and **First beat**,
and the click, the count-in and the bar lines on the timeline follow.

It works on recordings with a steady beat, which is nearly every backing
track. A track that speeds up, slows down or breathes gets the tempo it
mostly keeps, and the window says so (*a faint beat: check it against the
click*). Half or double is the one thing no detector can settle -- a
backbeat at 168 is also a slow 84 -- so if the band counts it twice or half
as fast, **x2** and **/2** fix the tempo in one press. If the accent lands on
the wrong beat of the bar -- the click says *one* where the band says
*three* -- **< beat** and **beat >** move the first beat a beat at a time.
**First beat** can also be typed. MIDI files bring their own tempo and need
none of this.

A song's files are read in when the song is selected, so they can jump and
loop without a gap; the line beside **Play** says *loading* until they are
ready, and a Play pressed before then starts the moment they are.

### Parts on the timeline, and vamps

Once a song has a backing track, its window draws the track along time, above the parts: each audio file as a
waveform, each MIDI file as its notes, with a ruler in minutes and seconds
and, when the song's tempo is known (a MIDI file brings its own; an audio
file uses the song's tempo), bar numbers too. The parts sit above it as
named blocks, each running to the next; whatever comes before the first is a
part of its own, *Start*.

- **Click** the timeline to put the green cue there; **Play** (or Space)
  plays the track from the cue, so you can listen for the spot. **Stop** is
  the same button.
- **Double-click** where a part starts to make one, and name it. Or press
  **+ Add part** while the track plays, at the moment the chorus
  lands; stopped, it marks the cue.
- **Drag** a part's flag to move it. It snaps to the nearest bar line
  when it is close; hold Alt to drag freely. The arrow keys nudge a selected
  part a tenth of a second (Shift: a second).
- **Double-click** a part to rename it. **Right-click** it for **Vamp**,
  **Go** and **Remove**; Delete removes the selected one. The list of parts under the
  timeline shows the same parts with their times, to type one exactly.
- **Ctrl+wheel** zooms around the mouse, the wheel scrolls, **-** / **+** /
  **Fit** do the same from the buttons.

#### What a part does when the song enters it

Each part can carry a cue sheet: right-click it on the timeline (or press
its **Actions...** button in the list) and **+ Add...** offers, in the setup's
own words:

- **Put a keyboard on a sound** -- Upper to *012 Big Strings* when the
  chorus arrives, so your hands never leave the keys.
- **Mute** or **unmute a part of the MIDI files** -- the piano part plays
  itself in the verse and is yours in the chorus.
- **Bypass an effect** or **turn an effect on** -- the delay only in the solo.
- **Turn an instrument off** or **on**, or **set an instrument's level**
  (typed in dB) -- the strings in for the chorus, a little under the piano.
- **Switch an instrument to one of its presets** -- the plugin's own list.
  It is for the part: the next part or song without one gives the plugin
  back the sound's own setting, and saving keeps the sound's.
- **Change the tempo** -- for delays and arpeggios; the parts without a
  tempo of their own go back to the song's.
- **Send MIDI to a device** -- a program change, controller or note to a
  lighting desk or a hardware synth: part 5 when the bridge starts. The
  editor is the same as a sound's actions use (*A sound's actions*);
  **Edit...** on the line changes it.

They fire the moment the song enters the part: at Play, at a jump, or by
playing into it. A vamp going round does not fire them again. In a song played by hand, **Go** on the
part does them all now, to hear or see them; on a backing track Go goes to
the part, and they fire when the track gets there; **Send** beside a MIDI cue sends
that one to its device, to check it answers. The part shows how many it has.
Removing a part removes its sheet.

A **Vamp** part repeats until it is released: the intro goes round while
the singer talks to the audience, then goes on into the verse -- at the end
of the pass you are in, or on the next bar or beat if the song is set so.
**Go** goes to a part, landing as the song says (see *When a part change
lands*); while the track plays, clicking a part on the timeline does the
same. While the track is stopped, Go sets where Play starts. Removing a part
never touches the music.

### When a part change lands

A song played by hand changes part the instant you ask: there is no music
playing that it has to stay in time with.

A song with a backing track keeps the track in time, so a change you ask for
-- **Next part**, **Go**, a part tapped on the tablet or clicked on the
timeline, a program change with **Program changes pick the part**
chosen -- waits for a musical moment. Which one is the song's **A part asked
for starts** setting, beside **+ Add part** in the song's window:

- **at the end of the part** (the default) -- the band finishes the part it
  is in, then the track goes to the part you asked for. Nothing is ever cut
  off mid-phrase. A vamp plays out the pass it is in. Since the track goes on
  into the next part by itself when a part ends, Next part here is mostly for
  leaving a vamp, and Go is for going somewhere else: back to the chorus,
  skipping a verse.
- **on the next bar** -- the jump happens at the next bar line, wherever the
  part is. The verse cuts to the chorus on the next downbeat; a vamp is left
  on the next bar instead of at the end of its pass. Next part becomes "move
  on now".
- **on the next beat** -- the same, on the next beat. Quickest, and the most
  likely to land mid-bar: best for parts that start on any beat, or a song
  without a steady bar.

The bars and beats are the song's own: its tempo, its **First beat** (where
beat 1 of a bar first falls in the files) and its beats per bar, all set in
the same window under **BACKING TRACK** -- the click uses the same grid, so if
the click is right, the jumps are. Set those first; with no tempo set, the
rig's tempo is used.

While a change is waiting, the songs panel shows where it is going
(*Verse 1:12 > Chorus*), the tablet outlines that part in amber marked
*next*, and asking for another part replaces it.
A part's actions (its sounds, a muted backing-track part, a lighting cue)
fire when the track actually enters it, not when you ask. When the track
reaches the end of a part with nothing asked for, it simply plays on into
the next part, whatever this setting says.

While the track is stopped, asking for a part sets where Play starts.

### Playing it

Play begins where the sound begins: silence at the head of a file is never
played, so a track exported with an empty bar in front starts the moment you
press Play. A lead-in that is not silent -- a quiet count-in recorded into
the file, a breath -- is yours to cut: right-click the timeline where the
song should begin and choose **Start the song here**, or type the time under
**Starts at** (blank goes back to the first sound). Parts before that
point are still there to go to, and the cue shows where Play will start.

Selecting a song makes its track ready but never starts it: starting is always
on purpose. Then any of these starts it, and the same again stops it with a
short fade:

- **Play** at the top of the songs panel (it reads **Stop** while playing),
  which also shows where the track is (*0:42 / 3:51*);
- the Play bar at the top of the tablet's Set list tab;
- a footswitch: **Controls ▸ Start / stop the backing track ▸ Learn**, then press
  the pedal. It works on any keyboard and channel, like the song pedals.

**Next part** beside Play does the job of one pedal: during a vamp it lets
the vamp go on (it reads **End vamp** then); otherwise it asks for the next
part, which lands as the song says -- at the end of the part, or on the next
bar or beat (see *When a part change lands*). The tablet shows the parts as
buttons under its Play bar -- tap one to go there -- with **End vamp ▸**
during a vamp, and a footswitch can do the same: **Controls ▸ Next part, or
end a vamp**. The panel shows the part you are in and the one asked for
(*Verse 1:12 > Chorus*), and under Play a numbered button for each
part: the one playing is lit, the one asked for is gold, and a tap asks for
that part, the same as on the tablet. For a song played by hand the tablet's big
button reads **Next part** too, and its row is the song's parts, which change
the moment they are tapped (see *Parts*).

Moving to another song stops the track that is playing. Without a backing
track playing, plugins are told the music is always running, from bar one at
the current tempo. When a backing track starts, the position jumps to its bar
one and follows it, so a tempo-synced delay or arpeggiator lands on the
track's beat -- set the song's tempo to the track's.

## Reading the stage display

**Stage** in the toolbar is the performance view, at the top of the window:
for each input, the program number and the sound's name, big enough to
read from a stand while you play. When you pick sounds by number on the
keyboard, this is your confirmation that the right sound loaded. A sound
still loading is marked *...loading*, which explains a keyboard that is
briefly silent, and an empty sound is greyed. An audio input shows its
level meter under the sound name.

Under the readout sits a **front panel** for the sound's instrument: a row
of knobs, as on a workstation, so the sound is shaped without opening its
window. **Level** and **Pan** are the instrument's own (double-click puts
them back to 0 dB and centre), and after them the eight knobs of the page
the keyboard's knobs are on -- the same names and values the keyboard's
screens show, from the instrument's one layout (*What the knobs turn*,
above), with the page name and arrows beside the instrument. There is one
answer to "which knobs am I looking at", on the laptop, the keyboard and
the tablet. A sound with several instruments shows a button for each
above the knobs; pressing one gives the knobs to that instrument everywhere.
Right-click a knob to change what the knobs turn: the instrument's Knobs
window. A two-state parameter -- a Leslie's slow/fast, percussion on/off --
is a switch here, on the tablet and on the keyboard's screen, flipped by a
click or a tap; on the keyboard's own knob it flips past the middle. When
the width will not hold them all, Level and Pan give way first. Moving a knob moves the parameter in the plugin at once; a parameter
moved in the plugin's own window moves the knob.

**Perform** in the toolbar is the Stage view with the editing panes out of
the way: the inputs, sounds, instruments and controls go, and the window
is the readout -- the sound in letters a foot high -- with one front
panel under it, across the whole width, grown to be read and reached from a
stand: level, pan and the page's eight knobs in a row (two rows of four,
without level and pan, on a narrow window). The panel is the chosen input's,
and so are the on-screen keys: click an input's readout to make it that one
-- it says *the on-screen keys play this one* -- since the Inputs list is
out of the way. Everything is still there under the
toolbar; **Perform** again brings the panes back.

## The tablet

**Tablet** in the toolbar opens the **Tablets** window, where **Tablet control**
is switched on. That starts a small web app on your network. Nothing is
installed on the tablet: it is a web page, and a laptop or phone on the same
network does the same job. It has four tabs: **Set list** (the running order
and the backing track), **Sounds** (every sound on every keyboard, with
what each keyboard is on now at the top, and its front panel),
**Controls** (what every pedal, knob and button does, in the laptop's
Controls panel's sections, to check from the stand; the jobs nothing is
taught for fold into one line per section, tapped to see them; teaching is
done at the laptop) and **Mixer** (every level, with meters, and the tuner).
**TAP TEMPO** and **PANIC** are in the header.

*On video:* [StageRig on a Tablet](https://youtu.be/C7c99W8Hcuc) connects a tablet, picks songs,
parts and sounds, moves the laptop's knobs from the tablet, uses the mixer, and adds a bookmark
for the monitor mixer.

The header's title is the setup's name. Tap it to **Save** the setup,
**Save as...** under a new name, or **open another** of the setups saved in
the same folder on the computer (the home folder for a setup never saved).
The setup that is open is in the list too, marked *open now*: tapping it
goes back to how it was last saved.
The tablet names a setup, never a place: for another folder, use **Open...**
on the computer. Opening stops the sound while the plugins load, so it asks
first; it is off when editing from the tablet is switched off in the Tablets
window.

![The tablet set list: the song you are on in large type, the running order, and a search](images/tablet-setlist.png)

The Tablets window shows the address and code to get here:

![The Tablets window](images/tablet-control.png)

The fast way in is the square code: point the tablet's camera at it and it
opens StageRig's page, with no address to type; a tablet that has not been
here before then asks for the six-character code, once. **Options ▸ The show ▸ Print the sound list...** puts the same code on the printed sheet. To type it instead, enter
the address once, then the six-character code. The tablet remembers the code,
and it does not change when StageRig restarts, so a home-screen shortcut keeps
working.

![Entering the code on the tablet](images/tablet-code.png)

Tablet control stays on across restarts, so a tablet on a stand keeps working
without anyone going back to the laptop. The **Tablet** button is lit while
it is on, and opens the Tablets window either way: tablet control is switched
off there. The same window has the wifi network, whether a tablet may edit,
and the bookmarks.

A change from the tablet is a real change to the setup, exactly like the same
change on the laptop, and it is saved like one: by the autosave within about a minute, or by
**Save** on the tablet or the computer.

Anyone on your network who has the code can change your sounds, which is the
right level of care for a stage tool and no more: do not expect it to be safe on
an untrusted network.

`?tab=songs`, `?tab=programs`, `?tab=controls` or `?tab=mixer` on the address opens the page on that tab,
for a home-screen shortcut straight to it.

### Set list

The tablet opens on the set list: the current song large, with what each
keyboard is playing and your stage notes, the rest of the running order
compact. Tap any song to jump to it, or use **← PREV SONG** and **NEXT SONG
→**. When there is more than one set list, a row of buttons at the top picks
the active one. With no set list yet, all your songs are listed.

Songs that are not in the current set list are listed underneath, under
**SONGS NOT IN THIS SET LIST**, A to Z. Tap one and it plays -- it lights up
there, with its key and notes -- while the set keeps its place, so the
footswitches go on from where they were. A song you have captured but not yet ordered
is still one you may want to play. Tapping one loads it without changing the
set list or where the footswitches step from.

**Edit**, beside the find box, is set lists from the stand. The row of set
lists gains **+ New set list**; the chosen one gets **Rename**, **Duplicate**
(last gig's set with three changes) and **Delete** (the songs are kept).
Every song in the set shows **▲ ▼ ✕** to move it or take it out, and every
song below shows **+ Add** to put it on the end -- type in the find box to
reach one in a long list. Each tap takes effect at once and every other tablet
follows. A row tapped in this mode never starts a song; **Done** goes back to
playing. The song being played keeps its place when the list changes around
it. In the same mode a song played by hand gains **+ Add part** and
**Capture this part** on its part row (a song with no parts yet has **+
First part** beside Rename, Duplicate and Delete instead), so a song is built from the keys
at rehearsal: set the sounds, add a part, set them again, add another.

The computer decides whether the stand may edit at all: **Allow editing from
the tablet** in the Tablets window, on by default. Off, the tablet still
picks songs, sounds, keys and parts, but **Edit** is gone and set lists,
parts and which sounds a song calls up cannot be changed, nor another setup
opened -- for a gig where the tablet
sits unlocked on a stand and an elbow should not rearrange the night. Knobs,
the song's key, the track and tempo are playing the show, not building it,
and always work.

The **Find a song** box matches the name, the stage notes, and the sounds --
so "piano" or "002" finds a song you cannot quite name.

With a song selected, the Play bar at the top says in one word what the
track is doing -- **STOPPED**, **COUNT-IN**, **PLAYING**, **REPEATING**
during a vamp, **LOADING** while the track is made ready (Play is grey until
it is), or **PARTS** for a song played by hand -- in that state's colour, beside the song's name and where it
is (*Verse · 1:12 / 3:40*). The big button says what a tap will do: **▶ Play**
or **■ Stop**. Under it a bar fills as the song plays, with a mark where each
part starts. The song's parts are buttons below, in song order, and the
line under them says what a tap does right now:

- **Stopped**: the outlined part is where Play starts. Tap another to
  start there instead.
- **Playing**: the green part is the one playing. Tap another to go
  there -- when this one ends, or on the next bar or beat, as the song is
  set (the line under the parts says which); it is outlined in amber, marked *next*, and the
  bar shows where it starts. Parts already played are dimmed.
- **Repeating**: a vamp part (↻) turns amber while it repeats, and **End
  vamp ▸** lets it through. That button keeps its place for a song with a
  vamp, so nothing moves under your finger mid-song.

**Click: on** / **Click: off** turns the song's metronome on or off (see
*Backing tracks*). **Track instruments** lists the MIDI files' parts --
*Piano: Acoustic Grand Piano · General MIDI*, *Strings: Upper: Big Strings*
-- each with **Mute** (for the part you will play yourself tonight) and, when a
plugin in the song's own sound plays it, **GUI** to open that plugin's
window on the tablet like any other. What plays each part is chosen on the
laptop, in the song's window (Parts and backing track...); the tablet reads it.

### The Sounds tab

**Sounds** shows every sound on every keyboard, with a row of group
buttons to filter by (**Ungrouped** for sounds with no group):

![The tablet showing the sounds of both keyboards, grouped by kind, with the Hammond's buttons and drawbars under the sound in play](images/tablet-app.png)

The current sound for each input is highlighted, and the big number at the top
of each block is what a keyboard would send as a Program Change. Tapping a
sound switches to it immediately, and the page follows along if you change
sounds at the laptop instead.

**Panel**, beside **GUI** in each keyboard's header, folds that keyboard's
front panel away, and back. Folded, four keyboards fit on one screen; the
tablet remembers it for each keyboard, across reloads.

When the sound in play has more than one instrument, each one is a switch
under the sound's name: lit while it plays, dim and struck through when it
is off. Tap one to switch it -- the organ under a piano in for the chorus
and out again. A tap changes what plays now, as a song part's switch does;
the saved sound is not changed, so choosing the sound again (or the next
song part) brings back what was saved. The switches stay when the panel is
folded, and every tablet and the computer follow them. The front panel's
own instrument buttons are different: they choose which instrument the
knobs control.

Under each keyboard's program list sits its **front panel**: the same knobs
the Stage view shows on the computer and the keyboard shows on its screens,
as sliders a thumb can work. The instrument the keyboard's knobs are on
(buttons when the sound has several: tapping one gives the knobs to it
everywhere), its **Level** and **Pan**, then the page of eight knobs they are
on, named as the instrument's layout names them, with the page arrows. A
slider moved on the stand moves the parameter at once; a parameter moved
anywhere else moves the slider once a second, unless a thumb is on it.

The button beside the instrument's name shows the sound it has now
(`♪ Crispy Pop Piano`), or **♪ Sounds…** when none was chosen. Tap it for that plugin's sounds, the
same list as **Presets...** on the computer: the ones you kept, the plugin's
own sounds, VST3 presets and the maker's sounds, in the same groups. Tap a
group to go into it, or type to search them all; tap a sound and the
instrument plays it at once: the list closes and the button shows its name. The sound keeps it. An instrument chosen inside a plugin's own window (a Kontakt
instrument not in the list) is still chosen there, through **GUI**.

The same button is there for the two built-in players. On a **General MIDI
player** it lists the 128 General MIDI instruments by family (Piano, Organ,
Strings...), the drum kits when the player takes channel 10, and *As the
notes say*, which hands the choice back to the program changes in the notes.
On a **sampled instrument** it lists the sampled instruments on the
computer, by kind of sound, the one playing opened on: tap one and it takes
the place of the one playing, keeping the row's level, effects and place in
the sound. Its controls are the new instrument's. An instrument recorded
in several playing styles (*Staccato*, *Sustain*, *Vibrato*) is a group of
its own, its styles inside. **Presets...** on the computer lists the same.

The page changes only what changed: picking a sound or a song relights
the button and rewrites the name where they stand, and nothing else on the
page moves.

### The Mixer tab

The **Mixer** tab is the laptop's [mixer](#the-mixer) on the stand, with its
strips side by side. Drag it sideways to see the rest of it. Each of your
**Inputs** has, from the top, the sound it is playing (tap it for that sound's
instruments beside the input, and an audio input's **Input level**), its
**INPUT EFFECTS** and **SOUND EFFECTS**, each to tap on and off, its **SHARED
EFFECTS** knobs, its **Pan**, the fader, and **Mute** and **Solo**. After the
inputs come the **Groups**, the **Click**, the **Shared effects** in the colours
of their knobs (each says which inputs use it and which output it plays on), and
the **Outputs**. Effects are added and opened, and groups made, at the laptop.

The faders are always on the screen. On a tall tablet the effects are over
them; where there is no room for both, **Effects** over the strips shows them in the faders' place, and a second tap brings the faders back.

A fader or a knob moves by as much as your finger does, and never jumps to it.
Two taps put a fader at 0 dB, a shared effect at off and a pan in the centre. The meter
beside a fader turns amber near the top and red when it is about to clip. These
are the same levels as on the laptop, so a move here is saved with the setup,
and an instrument's is for the part when a song with parts is up.

A tablet that has not been given a monitor mix of its own -- the engineer's --
has a row of buttons at the top that say whose mix the faders are: **Main**, and
one for each monitor mix. Tap a player's and the faders are that player's ears,
to set for them; tap **Main** to come back. **Each input...** on a shared effect
turns the faders into how much of it each input gets, and **Back to Main**
returns. The line under them says what you are changing. With a song up, **Give (the
song) its own mix** keeps the main mix's faders and mutes for that song, as **This
song's own mix** does at the laptop. **Find feedback** listens for a ring as the
laptop's does: the red button that appears cuts it, and each cut made is listed
beside it to tap away again. Where a solo is heard is chosen at the laptop.

**Your own inputs only.** With several players, each tablet can show only
its own: tap the setup's name at the top and, under **This tablet**, tick
your inputs. The Sounds tab and the mixer then show those and nothing else,
and the mixer leaves out the shared effects and the outputs, which are the
whole band's. With none ticked, the tablet shows every input. The choice is
kept on the tablet, so each player's can differ.

**My mix.** When the setup has a [monitor mix](#monitor-mixes-each-players-own-mix-for-in-ears),
the same place offers **Your monitor mix**. Pick yours and the Mixer tab opens
with **My mix**: **My level**, then a fader for every input as you hear it,
your own inputs first, then the **Backing track** and each shared effect.
Nothing here changes what the audience hears. The level bar along the top then
shows your mix instead of the main output.

A link can carry both choices, to set a tablet up in one go: add
`&mine=Upper,Vocal mic` and `&mix=Ears` (your inputs' and your mix's names) to
the address the tablet opens.

An audio input has a **Tuner** button. Tap it and play one string:
the note shows large, with a mark that sits in the middle and turns green
when the string is in tune. The input is silent while the tuner is open, so
the audience hears nothing; **Done** brings the sound back. If the tablet
goes to sleep or loses the network with the tuner open, StageRig puts the
tuner away by itself after a few seconds, so the input is never left silent.

### Showing a plugin's own window

**GUI** at the right of each input's header opens the current sound's
plugin window on the tablet, mirrored from the computer. It is level with the
sound name, so it needs no scrolling. If the sound is a split or a layer
with more than one instrument, **GUI** asks which one you meant. Sounds with
no plugins have no button at all.

![IK Multimedia's Hammond B-3X mirrored to the tablet: the real drawbars, the Leslie and the vibrato, drawn by the plugin itself](images/tablet-plugin-gui.png)

That is the plugin itself, not a drawing of it: pull those drawbars, kick the
Leslie from slow to fast, open a menu, load a different patch. What you see is
the plugin's own window, so what it shows is always true, and there is nothing
to set up for each plugin.

If the page is open in a browser on the computer itself, there is nothing to
mirror: **GUI** brings the plugin's real window up on that screen, above the
browser, and opens no tab. Close the window when you are done.

This needs `x11vnc`, `websockify`, `xdotool` and `novnc` installed; StageRig
says so if any are missing. Works on X11 and Wayland desktops. If the tablet
shows a black rectangle, install `xwayland` and log in again. Nothing extra to
open in a firewall.

The tab is named after the sound, so several open plugin windows are told
apart at a glance, and pressing **GUI** again for the same instrument brings its
existing tab forward rather than opening another.

A touch presses and holds for as long as your finger does, so a key on the
plugin's own keyboard sounds while you hold it, and a drawbar or knob drags.
One finger at a time, though: the mirror is a mouse, as far as the plugin
knows, so a second finger is ignored. Chords come from the keyboard.

**+** and **-** zoom a step at a time, and **Fit to screen** scales the whole
window onto the screen (the button then reads **Actual size**). **Move view**
hands the touches to the browser so you can pinch and drag the plugin around;
press it again (**Done moving**) to play. **Full screen** hides the browser's
address bar, and **Exit full screen** brings it back. iPhones and iPads do not offer that; on those,
add StageRig to the home screen (below) and open plugin windows from there.

**The plugin window has to be uncovered on the computer.** The tablet's taps
arrive on the computer's screen as real mouse clicks, and a click goes to
whatever window is on top at that spot. StageRig brings the plugin's window to
the front when you press **GUI** and keeps it above the other windows for as
long as a tablet is looking at it. If the clicks still seem to land elsewhere,
something is covering it all the same: move that aside.

The plugin's window is guarded by the same code as the rest: it opens from
the **GUI** button on a tablet that has the code, and not for anyone else on
the network.

It is for setting up and adjusting rather than playing: a window built for a
mouse, so expect to tap precisely and to miss sometimes.

### Bookmarks: the mixer one tap away

A bookmark is a web page a tablet opens with one tap, without leaving StageRig.
The usual one is the mixer: on a digital mixer you control from a browser,
each player can turn up their own monitor mix mid-song and be back on their
chart a moment later.

Each bookmark is a button beside the setup's name, at the top of the tablet's
page and of its chart page. A tap shows the page over StageRig, with a bar
above it: **◀ StageRig** comes back, and so does the tablet's own back
gesture. StageRig keeps going underneath, so you return to the same song and
the same place in the chart. The page stays loaded while it is hidden, so a
mixer does not have to reconnect each time.

**Adding one.** On the tablet, tap the setup's name and fill in **Bookmarks**
at the bottom: a name, such as *My in-ears*, and the page's address, as the
browser shows it when you open the mixer, such as `http://10.10.1.1`. Tap a
bookmark in the list to change it; the arrow moves it earlier. On the
computer, they are under **Bookmarks** in the Tablets window (**Tablet** in
the toolbar), and can be made there before tablet control is even on: each is
kept as soon as you leave the box you typed it in.

Bookmarks are saved with the setup, so every tablet the band uses has them.
They can be changed from a tablet only while **Allow editing from the
tablet** is on.

**A page that stays blank.** A few web pages refuse to be shown inside
another one. For those, tick **Opens in a tab of its own**: the button then
opens the page in a new browser tab, and you come back by switching tabs.
**Open in a tab**, in the bar above a page, does the same once.

To try bookmarks without a mixer, Soundcraft's online demo of the Ui24R's
page works: `https://www.soundcraft.com/ui24-software-demo/mixer.html`. The
**?** beside **Bookmarks** in the Tablets window explains them in short.

The tablet has to reach the page as well as StageRig: a mixer on a network of
its own is out of reach of a tablet on another one. Put the mixer, the computer
and the tablets on the same network.

### If the tablet cannot connect

The most common cause is a firewall on the computer. The symptom is
confusing, because the laptop's own browser opens the address perfectly well
while the tablet times out: only traffic from other machines is blocked.
StageRig warns about this when it can detect it. To allow the port from your
own networks only, and not from the internet:

```
sudo ufw allow from 192.168.0.0/16 to any port 7777 proto tcp
sudo ufw allow from 10.0.0.0/8 to any port 7777 proto tcp
sudo ufw allow from 172.16.0.0/12 to any port 7777 proto tcp
```

Those three ranges cover your home wifi, a venue's network and StageRig's own
hotspot. With a different firewall the principle is the same: open TCP 7777
for private networks.

### When the venue has no usable wifi

Guest networks often stop devices from seeing each other, and plenty of stages
have no wifi at all. **Create a wifi network** in the Tablets window makes this
computer serve its own network instead, so the tablet joins the laptop directly
and needs nothing from the venue.

![Serving our own wifi network](images/tablet-control-hotspot.png)

A computer with two or more wifi adapters is asked, the first time, which one
to use, and for the network's name and password; pick ones you are happy to
reuse. With one adapter nothing is asked: the network is called *StageRig*
and StageRig makes up a password. Either way the Tablets window and the status
line show the network's name and its password, and they stay the same from
then on, so the tablet reconnects on its own at the next gig. The tablet joins
it like any other wifi, and still has internet through whatever this computer
is connected to.

A computer with one wifi adapter leaves its current network while the hotspot
runs, which is normally what you want on stage. A cheap USB wifi adapter gives
you a second radio to keep both; the adapter list marks which is which. **Stop
the wifi network** in the same dialog returns this computer to its normal
network.

### Adding it to the home screen

On Android, use **Add to Home Screen** from Chrome's menu; on an iPhone or
iPad, **Share** then **Add to Home Screen** in Safari. The page then opens
fullscreen with its own icon, like an app, which is worth doing for the screen
space alone: an address bar costs a fifth of the height on a small screen, and
plugin windows want all of it. Browsers offer to install a page by themselves
only on an `https` address, and StageRig serves plain `http` on your own
network, so the menu route is the one to use.

## Tempo

Plugins with a tempo-synced delay, tremolo or arpeggiator ask StageRig what
the tempo is. The toolbar shows it, and **Tap** sets it: tap four times in
time and it follows. One tempo serves the whole rig, because a band plays a
song at a tempo rather than an instrument at one, and it is saved with the
setup. A song can carry its tempo, so loading the song sets it.

When you already know the tempo, type it: click the number beside **Tap** and it
becomes a text box. Type, press Return, and that is the tempo; Escape leaves it
alone. Anything outside 20 to 300 is pulled to the nearer end rather than
refused, and fractions are kept, so 97.5 stays 97.5.

A pedal or button can tap it, taught where every pedal is: **Pedals and
buttons ▸ Tap tempo ▸ Learn**, then press it -- easier than looking up what
your keyboard sends, and it works even if something is already assigned.
Right-click **Tap** for the short way there, which also shows the pedal it
has, and **Type a controller number...** for a pedal that is not to hand.

A footswitch is the usual choice; most send CC 64 or CC 80.
That controller works on any input and in any sound, so it taps the tempo
whatever you happen to be playing, and only the press counts, not the release.

The tablet shows the tempo and **TAP TEMPO** in its header, so you can set it
from the music stand. Tapping on the tablet is as accurate as on the laptop.

Taps more than two seconds apart start a fresh count, so you can stop, think,
and start again. Only the last eight taps count, so speeding up is followed
rather than averaged away.

Without a backing track playing, plugins are told the music is always running,
from bar one at the current tempo. When a backing track starts, the position
jumps to its bar one and follows it. If a plugin's delay still does not sync,
it may simply never ask the host for the tempo; set it in the plugin.

### Looping a passage

**Loop** beside Pedals... loops what you play on the selected keyboard: press it
and play; press it again and the passage goes round on its own, trimmed to
whole bars at the rig's tempo (the nearest; at least one), while you play
over it. Press again to stop it, again to start it from the top; right-click
for **Stop the loop** and **Clear the loop**. The button reads *Rec...*, then *2 bars*, then *Loop >*.

A footswitch is the way to do it with your hands on the keys: **Pedals...
▸ Record, play, stop**, and a second pedal for **Clear the loop**. The
pedal loops the keyboard it is pressed on. Press it on the *one*: the loop
starts the moment you press, and ends on the nearest bar line to your second
press, so a bar's passage played a little long or short still comes round
in time. The loop plays into whatever sound the keyboard is on, so a
program change changes its sound.

### Recording the gig

**Options ▸ The show ▸ Record the gig** writes every output to its own WAV file --
*Main.wav*, *In-ears.wav* -- exactly as it left for the desk, after the
master effects and volume, and everything the keyboards sent to
*keyboards.mid*, a track per input, timed to the clock. The status bar reads
**REC** with the time; **Options ▸ The show ▸ Stop recording the gig** finishes the files. A
take is a folder named by date and time inside `MySetup.stagerig.recordings/`
beside the setup, so it travels with it like the charts. Listen back to a
rehearsal, or keep the night that went well.

With **Record each input too** ticked in the mixer, a take also holds a file
for every input -- *Input - Vocals.wav*, *Input - Guitar.wav* -- as it sounded
after its own effects and before its fader in the mixer: a multitrack of the
night, to mix again at home. It takes effect from the next recording started.

### Ableton Link

**Options ▸ Audio and sync ▸ Ableton Link** shares the tempo and the beat over the network
with anything else that has Link: Live or Bitwig on another laptop, a loop
app on a phone, a DJ's software, a drum machine that speaks it. Nothing to
connect: they find each other on the wifi (StageRig's own hotspot works
too), and the tempo readout shows *Link · 2* for two others. From then on
the rig's tempo and theirs are one number, from whichever side set it last:
tap yours and they follow, let the drummer tap theirs and your click,
arpeggiators, delays and MIDI clock follow. **Play** on the backing track
waits for the next shared bar line, count-in included, so its bar one is
the band's. **Link also starts and stops the others** makes Play and Stop
go both ways; off, each side keeps its own transport. A venue network that
keeps devices apart gives *Link* with no number, and nothing else changes.

Link is Ableton's, open source, and is built in -- see *Licence* in the
README.

### OSC control

**Options ▸ Audio and sync ▸ OSC** lets anything that speaks OSC (Open Sound
Control) work the rig over the network: TouchOSC or Open Stage Control on a
tablet, a lighting desk, a show controller, a script. Tick **Take orders from
OSC**, then **Ports and addresses...** shows where to send: this computer's
address and the port StageRig listens on (9000 unless you change it). Put
both into the controller.

To have the controller show what is playing, type its own address into
**Send what is playing to**, and the port it listens on (9001 unless you
change it). StageRig then tells it the song, the part, every input's sound,
the tempo and whether the backing track plays, each time one changes.

Numbers are as StageRig shows them: songs, set lists, parts and inputs count
from 1, sounds from 000. Names work in place of numbers, in any case:
`/stagerig/song "Let It Be"`, `/stagerig/sound Upper 12`. A button that sends 1
when pressed and 0 when let go does its job on the press only. Faders can send
0 to 1 or MIDI's 0 to 127; both are understood.

| Address | What it does |
| --- | --- |
| `/stagerig/song <number or name>` | A song, by its place in the songs list |
| `/stagerig/song/next`, `/song/previous` | The next or previous song of the set list |
| `/stagerig/set <number or name>` | A set list |
| `/stagerig/set/song <number>` | A song by its place in the set list |
| `/stagerig/part <number or name>` | A part of the song in play |
| `/stagerig/part/next`, `/part/previous` | The next or previous part |
| `/stagerig/sound <input> <number or name>` | A sound on an input |
| `/stagerig/knob <input> <knob> <value>` | A knob or switch of the sound's own panel (*On-screen knobs*), by name or place |
| `/stagerig/cc <input> <controller> <value>` | A controller into an input, as if its keyboard had sent it: every MIDI mapping works from OSC this way |
| `/stagerig/note <input> <note> <velocity>` | A note into an input; velocity 0 lets it go |
| `/stagerig/play`, `/stop`, `/playstop` | The backing track |
| `/stagerig/tempo <bpm>`, `/stagerig/tap` | The tempo, or one tap of it |
| `/stagerig/transpose <semitones>` | The night's transpose |
| `/stagerig/panic` | Every note stopped, and the backing track |
| `/stagerig/refresh` | Everything below sent again |

Sent back: `/stagerig/song/number`, `/song/name`, `/part/number`, `/part/name`,
`/tempo`, `/playing`, `/transpose`, and for each input *n*
`/stagerig/input/n/name`, `/input/n/sound` and `/input/n/sound/name`.

**An example: Open Stage Control.** With StageRig on port 9000 and Open Stage
Control on the same computer:

1. In Open Stage Control's launcher, set **send** to `127.0.0.1:9000` and
   **osc-port** to `9001`, then start it. (From another computer, put
   StageRig's address in place of `127.0.0.1`.)
2. In StageRig's **Ports and addresses...**, type `127.0.0.1` into **Send what
   is playing to** (or the other computer's address), port 9001.
3. In Open Stage Control's editor, add a **button**, set its **address** to
   `/stagerig/part/next` and its **mode** to `tap`. Press it: the next part
   comes up.
4. Add a **text** widget with the address `/stagerig/part/name`: it shows the
   part's name whenever it changes. A button on `/stagerig/refresh` fills
   every such widget at once, after a layout is opened.

A layout to start from, with the song, the part and the tempo shown and
buttons for the songs, the parts, the backing track, tap tempo and panic, is
in StageRig's repository:
[docs/examples/open-stage-control/stagerig.json](https://github.com/dguedry/stagerig/blob/main/docs/examples/open-stage-control/stagerig.json).
Download it and open it with **Session ▸ Open**. Each of its widgets sends to
`127.0.0.1:9000`: with StageRig on another computer, change their **target**.

A button for one song has the address `/stagerig/song` and the song's number
or name in **preArgs**. A fader for a knob has the address `/stagerig/knob`,
the input and the knob in **preArgs** (`["Upper", "Brightness"]`) and a range
of 0 to 1. TouchOSC is set up the same way: StageRig's address and port 9000
as its host, its own address and port in StageRig for what comes back.

OSC has no password: anyone on the same network who knows the port can send.
On a venue's shared wifi, leave it off, or use StageRig's own hotspot.

### Following a MIDI clock

When a drum machine, a sequencer or a looper keeps the band's time, the rig
can take its tempo from it. **Options ▸ Audio and sync ▸ Follow a MIDI
clock** lists the MIDI devices on the computer; tick the one to follow. One
at most: ticking another moves the tick, and ticking the same one again
stops following.

While that device's clock runs, the rig's tempo is the clock's, and
everything that goes by the tempo goes with it: the plugins' synced delays
and arpeggiators, the looper, the clock sent on to other hardware. The tempo
readout says **Clock** beside the number. Turn the device's tempo and the
rig follows within about half a beat. A tempo tapped or typed here, or a
song's own tempo, lasts only until the clock's next beat -- the clock is the
master while it runs.

When the clock stops, the readout says **No clock** and the rig keeps the
last tempo; tapping and typing work again. If it says **No clock** while the
device is playing, the device is not sending its clock: look for *MIDI clock
out* or *Sync out* in its settings.

**Its Start and Stop also start and stop the backing track** does what it
says, for a song that has a backing track.

Two things to know. The rig follows the device's *speed*, not its bar
lines: a delay or an arpeggiator stays in tempo, but a long loop recorded
here is not locked to the device's bar one. (Ableton Link, above, shares the
bar as well.) And a device that is followed should not also be ticked under
*MIDI clock to hardware* if it passes on what it receives: the clock would
go round in a circle. The choice is saved with the setup, and a device that
was unplugged is followed again when it is back.

### MIDI clock to hardware

*On video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) shows a drum machine
following the tempo.

**Options ▸ Audio and sync ▸ MIDI clock to hardware** lists the MIDI devices on the computer; tick
one and StageRig sends it MIDI clock -- 24 ticks a beat at the rig's tempo --
so a drum machine, a hardware synth's arpeggiator or a delay pedal keeps time
with everything else. A tapped tempo reaches it at once. When the backing
track starts, the device gets **Start**, so its bar one is the track's; when
the track stops, **Stop**. Several devices can be ticked. The choice is saved
with the setup.

## Printing the sound list

**Options ▸ The show ▸ Print the sound list...** writes a sheet of
which program number plays which sound, and opens it in your browser; print it
from there. Only sounds you have filled in are listed, with each sound's
number, its name and the instruments in it, grouped by input with the MIDI
device and channel, and by group within the input. Tape it to the keyboard and
you never have to remember that the Rhodes is 001.

If tablet control is running when you print, the sheet also carries the square
code from the Tablets window, so the page on the keyboard doubles as the way onto
the tablet.

![The code as printed](images/qr-example.png)

## The on-screen keyboard

**Keys** in the toolbar opens an on-screen keyboard at the bottom of the
window with velocity, sustain, mod wheel, pitch bend and a free controller
number and value. It plays into the selected input on that input's channel,
through exactly the same path as a real keyboard, so it works for auditioning
sounds, checking splits and doing MIDI learn without a controller connected.

The keys follow the instrument you click: **click an instrument** in the
sound and the keys play that one, on its channel. A button beside *Playing
into* names the channel and the instrument (*ch 5 · Upper: Big Strings*) and
lists the others. This is how you hear one part of a Backing track sound, or
one instrument of a keyboard on *All channels* whose sound gives each
channel its own sound. An input with a channel of its own plays on it and
shows no choice.

Click the keys with the mouse, or focus the keyboard and use the computer
keyboard: `A S D F G H J K` for white keys, `W E T Y U` for sharps, `Z` and `X`
to shift octave.

## Audio settings and latency

The **buffer size** is how much audio the computer prepares at a time, in
samples. A smaller buffer means less delay between a key and the sound, and
less room for a slow plugin; 128 samples is 2.7 ms at 48 kHz and a good live
default. *Choosing a buffer size*, below, says which to pick and what to do
when the sound clicks.

**Audio...** has two parts. Every change in it takes effect at once and is
kept: there is nothing to apply or save. The top is StageRig's own **LEVEL AND
LATENCY** section:

- **Buffer size** (JACK only) -- the buffer StageRig asks the computer's
  sound system for. 128 is the live default; 64 if the machine is quiet and
  has realtime scheduling (see below). On ALSA it is hidden: StageRig has the
  interface to itself, and its buffer is **Audio buffer size** in the device
  chooser below.
- **Make the whole system use this buffer size while StageRig runs** (JACK
  only) -- on by default. Holds the whole audio system at that buffer size and
  at 48 kHz while StageRig runs, every other program's sound included, and
  puts the previous values back on quit or as soon as you untick it. Without
  it another app can force a big buffer and StageRig cannot get a small one.
- **Keep the processor at full speed while StageRig runs** -- on by default.
  Holds the computer in its performance power mode, so the processor does not
  slow down between notes and answer late, a common cause of crackle. It also
  keeps the processor out of deep sleep between buffers, which takes a little
  more power: on a laptop, play plugged in. The computer goes back to its usual mode when StageRig quits, or crashes. Needs
  the system's power-profiles service, which Ubuntu, Mint and Fedora have.
  Unticking it asks first. While it is off the status bar says *performance mode
  off* in orange, the pre-show check lists it as a problem, and the log notes
  it at every start.
- **Linux volume** (JACK only) -- Linux's own volume for the chosen interface: the same
  setting as the desktop's volume slider for that device. It is applied after
  StageRig's levels, to every program playing on that interface, so it is not
  StageRig's output level (that is **Options ▸ Audio and sync ▸ Outputs and
  master effects...**). A newly plugged-in USB device often starts well below
  full, which makes everything quiet. **100%** passes StageRig through
  untouched, which is best on stage: set loudness with StageRig and your
  amplifier. Turn your speakers down before you press it, as the jump can be
  large. An interface without a Linux volume of its own says so. On ALSA the row is
  not shown.

  StageRig never changes it by itself. The first time it plays into an
  interface that Linux has below 100%, it asks once: **Move it to StageRig**
  lowers StageRig's outputs by exactly what Linux was taking off (28% is about
  33 dB) and then sets the Linux volume to 100%, so the rig sounds just as
  loud as before and its level is where you will look for it. Other programs
  on that interface get louder. **Cancel** leaves it, and StageRig does not ask
  again for that interface.
- A status line shows the device, the buffer size actually delivered, the
  resulting latency, whether realtime scheduling is available, and warnings.

The lower part is the device chooser: device type, output device and
channels, sample rate and, for audio inputs, the input device and which of its
channels to open. Only open channels are offered to an audio input. On the
ALSA type only sound cards are offered as inputs: the system's default and
sound-server entries are left out, as reading from them can crash.

**An audio device switched off and on again** -- a keyboard with its own USB
audio, an interface that loses power -- is reconnected by itself, on the ALSA
type and the JACK type alike, usually within a few seconds of coming back;
the status bar says when it goes and when it is back, and the choice in
**Audio...** is kept meanwhile. The same happens after the computer's sound
system restarts.

**Reopen audio**, at the bottom, closes and reopens the audio device. Use it
when the sound has stopped, for example after the computer's sound system was
restarted or an audio device came back.

### Choosing a buffer size

There is one buffer size that counts, and where it is set depends on the
device type:

| Device type | The buffer that counts | Where |
|---|---|---|
| **ALSA** (StageRig has the interface to itself) | **Audio buffer size** | The device chooser, lower part of **Audio...** |
| **JACK** (through the computer's sound system) | **Buffer size** | **LEVEL AND LATENCY**, top of **Audio...** |

On ALSA the top one is hidden, so only the one that counts is shown.

| Buffer | One buffer at 48 kHz | Use it when |
|---|---|---|
| 64 | 1.3 ms | A quiet machine with light plugins, and you want the tightest feel. |
| **128** | 2.7 ms | The place to start. |
| **256** | 5.3 ms | Any clicking at 128: the safe choice for a USB interface, and for big sample libraries. |
| 512 | 10.7 ms | Heavy sounds on a slow machine. The delay starts to be felt under the fingers. |

The delay you feel is more than one buffer: the interface keeps a few of them
in hand, and its own electronics add a little. The status line at the top of
**Audio...** shows the real figure for the device as it is running (*output
latency*), which is the number to go by. On ALSA any size in between can be
chosen too (192, 224); the round ones above are the ones to try first.

**How to choose.** Start at 128 and play your heaviest sound, hard, for a
few minutes, watching the status bar at the bottom of the main window:

- Nothing appears: stay there, or try 64.
- ***N dropouts*** appears and climbs: a plugin is not answering within the
  buffer. Go up one step (128 to 256), or make that sound lighter.
- ***N underruns*** appears and climbs: the interface itself ran dry -- the
  computer did not get the next buffer to it in time. Go up one step; if it
  goes on at 256, see *When the sound clicks* below.

A few dropouts while a sound is loading are normal and are not heard.
Both counts start from zero each time StageRig starts, and each underrun is
written in the log with the time and the buffer size, to look at after a
show. Dropouts are written there too, with the name of the plugin that
answered late.

### When the sound clicks

Clicks on a fast computer are almost never the computer being too slow. In
order, the things that cause them:

1. **The buffer is too small for this sound.** One step up, as above.
2. **The audio is not running at realtime priority.** The sound has to be
   let ahead of everything else on the computer, or a busy moment anywhere
   -- a web page, a file being copied -- delays it. StageRig asks for this by
   itself, for its own audio and for each plugin's, every time the audio
   device starts, and raises the sound-making thread of each Windows plugin
   above that plugin's own background work (loading from disk, scanning its
   library). All it needs from you is permission: the status line in
   **Audio...** says *realtime scheduling available*, and warns in orange if
   not. If it warns, run `ulimit -r`; if that prints 0, add yourself to the
   `pipewire` group with `sudo usermod -aG pipewire $USER`, then log out and
   back in.
3. **An input on another device than the output.** Two devices are two
   clocks; see *One device for input and output* below. Choose no input if
   you use none.
4. **The processor slowing down between notes.** Keep **Keep the processor
   at full speed while StageRig runs** ticked.
5. **Another audio application.** A DAW such as Bitwig forces the whole
   sound system to its own buffer size every few seconds; on the JACK type
   StageRig then shows *clock held by another app* in the status bar and
   cannot get its own. Close it, or use the ALSA type, which other sounds
   cannot reach.
6. **Two USB audio devices on one group of sockets.** Older (USB 1.1) audio
   devices, a keyboard's own audio among them, share a small allowance per
   group of sockets; see *... has no room on its USB connection* under
   *When something fails on stage*.

For a computer used mostly as a rig, one more step is worth taking once:
start Linux with its low-latency scheduling on. Add `preempt=full threadirqs`
to the kernel's boot options (on Ubuntu and Mint: the `GRUB_CMDLINE_LINUX_DEFAULT`
line in `/etc/default/grub`, then `sudo update-grub` and restart). Nothing
else changes, and taking the words out again undoes it. A separate
"realtime" kernel is rarely needed on top of that, and can be at odds with
NVIDIA's graphics driver.

### Which device, and which device type

**One device for input and output.** An input on another device than the
output is a second clock that has to be kept in step, and a USB device,
a keyboard's own audio above all, crackles doing it at small buffers. The
status line warns about it: use one interface for both, or choose no input if
no audio input is used.

**A USB interface on the ALSA type** is driven by StageRig directly. A buffer
below 128 samples sounds like a broken cable there (256 is safe, 128 often
works), and the status line warns about it. A keyboard's built-in USB audio
is the least forgiving kind: start it at 256.

**JACK or ALSA?** Start with **JACK**. It plays through the
computer's sound system (PipeWire), which keeps little sound waiting to be
played and shares the interface with other apps. **ALSA** gives StageRig the
interface to itself, with nothing in between, so there is less that can go
wrong. How much sound it keeps waiting depends on the input. With an input
chosen on the same interface as the output, it is two buffers (three below 128
samples), and the delay stays within a millisecond all night: on the interface we measured,
from a microphone to the speakers, 17 ms at a buffer of 256 and 12 ms at 128, a
little less than through JACK. With no input chosen it is four buffers, about
10 ms more at 256. Use ALSA for microphones that need the least delay, or when
the sound system itself is the trouble. On ALSA the list shows each interface once by
a plain name (the SL73 is **SL — USB Audio**) and always opens it directly;
monitors' HDMI sound and digital S/PDIF sockets are left out, and a USB
interface comes first. When you switch to ALSA the input starts as none:
choose one on the same interface as the output, if it has one -- for the
shorter delay, even with nothing plugged into it. StageRig asks the desktop's sound system for the interface, which
lets go of it: other apps can't play through it while StageRig runs, and it is
handed back when you switch to JACK or quit. Either way a device switched
off and on is reconnected, and a choice saved under one of ALSA's older names
is moved to the new one by itself.

## Saving your setup

A setup is one `.stagerig.json` file holding every input, sound, plugin and
mapping, including each plugin's own state, and your songs and set lists.

- **Save** / **Save As...** write the file. The last file reopens next start.
  New saves use `.stagerig.json`; a `.performer.json` from before the rename
  opens as before and keeps its name.
- Plugin state is captured whenever you leave a sound, close a plugin's
  window, unload a sound or save, so tweaks made inside a plugin's own window
  persist.
- StageRig autosaves about once a minute after a change, and on quit. With a
  setup file open, the autosave writes that file itself (the save before it
  kept as `<name>.bak`), so closing StageRig never loses the last minutes --
  and there is no quitting without saving: to keep a setup as it was, **Save
  As...** under a new name before changing it. A setup never saved, or one
  made by a newer StageRig, goes to
  `~/.config/StageRig/autosave.stagerig.json` instead. If the autosave is
  newer than the setup you open, the status bar says so.
- A plugin can stop its sound for a moment while it is asked for its
  settings, so the autosave asks only when nothing has been playing for two
  seconds: no key or pedal down, no sound from a keyboard, no backing track.
  Until then it saves everything else. Inputs with a microphone or a guitar
  do not hold it back. **Save** does not wait: press it between songs, not
  mid-song.

- Every save keeps the save before it beside the file, as `<name>.bak`. A
  setup that cannot be read (a power cut or a full disk can cut a file short)
  is loaded from that copy instead, and a window says so. If neither reads,
  StageRig starts empty, says so, and puts the autosave on disk aside before
  writing a new one: nothing is deleted.
- Earlier versions of a setup are kept too, in a folder beside it named after
  the file with `.history` at the end: a dated copy at most every half hour
  that it is saved, the last thirty, or fewer when they come to more than
  500 MB. To go back to one, close StageRig, copy it over the setup under the
  setup's own name, and start StageRig again.

A setup file is plain text, so a copy is a backup.

## Playing live

**Options ▸ The show ▸ Pre-show check...** looks at everything that can be known before
the first song and lists it, worst first, with a red dot for what must be
fixed, amber for what to look at, and green for what is fine:

- the audio interface, its buffer, and whether the audio runs at realtime
  priority;
- audio blocks that were late in the last minute, and how busy the audio is;
- every keyboard's MIDI device, and the devices sent MIDI clock;
- every plugin in the setup: running, still loading, failed, or not
  installed on this computer -- and how many would load only when first
  chosen if preloading is off;
- any plugin that adds 3 ms or more of delay of its own (a limiter that looks
  ahead, a linear-phase equalizer), which you feel on top of the buffer;
- the backing-track files and charts of the songs in the set;
- what has happened tonight: plugins that crashed and were restarted, and
  how often the safety guard stepped in;
- the power supply (a laptop on battery), the disk space a recording needs,
  unsaved changes, and the tablet.

Fix the red ones, press **Check again**, and play. Then the rest of the
checklist:

- Leave **Options ▸ Inputs ▸ Free up memory** off and give StageRig time to load
  everything before the first song. A sound's count in the SOUNDS list is orange
  while it loads and green when it is ready.
- Check that the status bar shows the buffer size you expect and no *dropouts*
  or *underruns*.
- Leave **Let held notes ring through a program change** on and set the
  **Tail** long enough that program changes do not cut your release.
- Learn where **PANIC** is.
- Keep one input per keyboard in your setup, with program numbers matching the
  patch numbers on your keyboard, so you never touch the computer.

## When something fails on stage

StageRig is built so that no one failure stops the sound.

- **A plugin crashes.** Each plugin runs in its own process, so a crash
  takes only that plugin. It is started again by itself, with its saved
  state, on the sound it was in. The status bar names it
  (*Diva stopped (...). Restarting it...*), and nothing else stops. It is restarted up to three times in a minute; one that crashes again
  after that is left off rather than restarted for ever; **Reload** on it tries again.
- **A plugin hangs.** A plugin stuck inside its audio processing never
  crashes; it just goes silent. After five seconds without audio from it
  (twenty while its window is open) it is stopped and restarted the same
  way.
- **A plugin sends out garbage.** Every output passes a safety guard on its
  way to the interface. A sample that is not a number becomes silence, and
  anything louder than full scale is turned down to just under it at once,
  then let go over a tenth of a second. Below full scale it does nothing, so
  it never colours the sound. It is always on, for the PA and the in-ears
  alike.
- **StageRig itself stops.** StageRig runs under a small watchman process.
  If StageRig dies -- a crash, or the system running out of memory -- it is
  started again at once and comes back on the song, part and sounds it
  was on, with the tempo as it was. The backing track is ready but not
  started; press Play when the band comes back in. The status bar says it
  happened. A quit is a quit: closing the window, Ctrl+C or the desktop
  logging out ends both, and a StageRig that falls over while it is quitting
  stays closed. Five crashes in two minutes, or five runs in a row that each
  lasted under three minutes (a plugin that fails every time it loads),
  means something is wrong with the setup or the computer: the watchman
  stops trying, and says so in a window.

- **A keyboard or MIDI interface drops out.** Unplugged, switched off and
  on, or a USB hiccup of a fraction of a second: every note and sustain
  pedal it was holding is let go at once, so nothing hangs. When it comes
  back it is picked up by itself, by its name, whatever port number the
  computer gives it this time, and its knobs, screens and lights come back
  with it. Two keyboards of the same model stay on their own inputs. MIDI
  that StageRig sends out (clock, cues, an instrument's MIDI out) follows
  its device the same way. The status bar says when one goes and comes back.
- **An audio device drops out.** An interface that loses power, or a
  keyboard with its own USB audio switched off and on: StageRig keeps your
  choice in **Audio...** and reconnects to it within two or three seconds of
  its return, inputs included. Meanwhile it never saves a stand-in device
  over your choice. The same happens when the computer's sound system
  restarts. This works on both the ALSA and the JACK device type, and with
  the **Audio...** window left open: only while someone is clicking in that
  window does StageRig leave the device alone.
- **An audio input drops out.** A microphone's or line input's interface
  unplugged while the output is still there: the keyboards play on without
  it, the status bar says so, and the input is opened again when it is back.
- **The sound stops by itself.** If the audio stops arriving while the
  device still looks open, StageRig notices within three seconds and
  reopens it, trying again after 3, 3, 6, 6, 12 and 12 seconds and so on up
  to every 30. An input on a different device from the output that keeps
  stopping the sound is left out, so the output plays on; the status bar
  names it, and **Reopen audio** in **Audio...** tries it again (so does
  opening and closing that window). On the JACK
  type, if reopening three times has not helped, the computer's sound system
  itself has stopped running: StageRig restarts it (other sounds' sound
  blinks for a moment) and the sound is back in a few seconds. On the ALSA
  type, an interface that is connected and will not play after three tries
  needs switching off and on; the status bar says so, and StageRig keeps
  trying.
- **StageRig freezes.** If both the screen and the sound stand still for
  twenty seconds, the watchman ends StageRig and starts it again, as after a
  crash. A frozen screen with the sound still playing is left alone: the show
  goes on, and you can restart StageRig between songs. The watchman does not
  act in the first minute after a start, while plugins load.

The last line of defence is a second computer: the same setup on a second
laptop, through the same audio interface or a second one, ready to take
over. Save the setup to both before the show.

## How long loading takes

Sounds load several plugins at once, so a rig is ready in about the time its
slowest plugin takes: Hammond B-3X takes about seven seconds to start under
Wine whatever else is happening, so a sound using it is ready in about seven
seconds, and a rig of eight plugins is ready in about the same. Reopening a
plugin's window is instant.

How many load at once is half the machine's threads, between four and twelve;
`parallelLoads` in the settings file overrides it (see *Files StageRig uses*).

## Plugin formats

StageRig hosts **VST3**, **CLAP**, **LV2** and **LADSPA**. Windows VST3s and
CLAPs bridged with yabridge appear as ordinary plugins of that format.

Plugins are looked for where each format puts them (`~/.vst3`, `~/.lv2`,
`~/.clap`, and `/usr/lib` and `/usr/local/lib` with `vst3`, `lv2`, `clap`
and `ladspa` under them), where the distributions put them (Debian's and
Ubuntu's `/usr/lib/x86_64-linux-gnu/...`, where their Calf is; Fedora's
`/usr/lib64/...`), and in any folder added with **Scan folder...**.

**CLAP** plugins load like any other format. A `.clap` file can
hold several plugins -- Surge XT ships the synth and its effects rack in one
file -- so each entry in the Plugins window is one plugin, not one file.

Stepped parameters -- a waveform selector, say -- snap to their nearest step, so
the value a plugin reports back may differ slightly from what was sent while
naming the same setting. That is normal and not a sign of a lost setting.

## Good free plugins to start with

StageRig installs no plugins of its own beyond the General MIDI player, but
Linux has free ones good enough to gig with, and the distributions package
them. The `stagerig-sounds` package (see
[Free sampled instruments](#free-sampled-instruments)) brings most of them
(all of them on Arch). Or one line gets a working rig's worth; press
**Scan LV2** (and **Scan VST3**, **Scan CLAP** where a plugin ships them)
afterwards (ready sounds find theirs without a scan):

```sh
# Debian / Ubuntu / Mint
sudo apt install surge-xt setbfree zynaddsubfx-lv2 avldrums.lv2 \
                 dragonfly-reverb lsp-plugins-lv2 x42-plugins calf-plugins \
                 guitarix-lv2 zam-plugins
# Fedora
sudo dnf install setBfree zynaddsubfx lsp-plugins-lv2 lv2-calf-plugins guitarix zam-plugins
# Arch Linux
sudo pacman -S surge-xt ob-xf-lv2 setbfree dexed zynaddsubfx avldrums.lv2 dragonfly-reverb \
               lsp-plugins-lv2 x42-plugins-lv2 calf guitarix zam-plugins-lv2
```

Instruments:

- **Surge XT** -- a serious synth: pads, leads, basses, keys, with its own
  effects. The first thing to install. (Fedora: from the Surge site.)
- **OB-Xf** -- the Oberheim OB-X, OB-Xa and OB-8: the big brassy polysynth
  of the early 80s (Prince's *1999*, Van Halen's *Jump*). Packaged on Arch;
  elsewhere, its Linux download at
  <https://github.com/surge-synthesizer/OB-Xf/releases>. Kept up by the Surge
  team.
- **setBfree** -- a tonewheel organ with a Leslie, and a convincing one.
- **ZynAddSubFX** -- pads, strings, bells, choirs; thousands of presets.
- **AVL Drumkits** -- acoustic drums that sound like drums, and load fast.
- The built-in **General MIDI player** covers the piano, the bass and
  everything else until you have better.
- The built-in **sampler** plays recorded instruments -- a real grand piano
  first of all -- with nothing to install but the recordings: see *Free
  sampled instruments* below.

Effects:

- **Dragonfly Reverb** -- hall, room and plate reverbs; the one to put on the
  master effects.
- **LSP Plugins** -- a full studio: compressors, EQs, limiters, gates,
  de-essers. Where to look for any dynamics or EQ job.
- **x42** -- meters, a stereo tool, a limiter, an EQ, auto-tune.
- **Calf** -- chorus, vintage delay, phaser, a tube-ish saturator, and an
  organ and mono synth of their own.
- **Guitarix** -- amps, cabinets and pedals for a guitar on an audio input.
- **ZamAudio** -- ZamComp, ZamEQ2, ZamTube: simple and good.

Not packaged, worth fetching from their own sites, all native Linux: **Vital**
(free tier), **Odin 2** (a synth), **OB-Xf** (above; packaged
only on Arch), **Dexed** (the DX7), u-he's free
**Tyrell N6**, **Podolski** and **Zebralette**, **Neural Amp Modeler**
(amp captures), **Airwindows Consolidated** (hundreds of effects in one
plugin), **Cardinal** (a modular). Windows-only plugins go through yabridge;
see *Windows plugins*.

## Free sampled instruments

A sampled instrument is a set of recordings of a real one, note by note and
loud to soft. StageRig plays them itself, two ways, and neither needs a
plugin:

| The files you have | What plays them | Where to put them |
|---|---|---|
| **SFZ**: a small `.sfz` file and a folder of recordings (WAV, FLAC, AIFF or Ogg) | **Sampled instrument (built in)** | Anywhere: add the folder in **Options ▸ Sounds and plugins ▸ Your own sample libraries** |
| **Decent Sampler**: a `.dspreset` file and its recordings, or one packed `.dslibrary` file | **Sampled instrument (built in)** | The same: add the folder |
| **SF2** or **SF3**: one soundfont file | **General MIDI player (built in)**, with that file as its soundfont | `~/.config/StageRig/Soundfonts/`, or the system's `/usr/share/sounds/sf2/` |

Where a library comes both ways, take the SFZ: it keeps everything the
maker recorded, and the sampler reads it from disk as you play, so it is
ready in under a second and takes little memory. A soundfont is read whole
into memory.

**The quickest start: StageRig Sounds.** 103 free instruments in seven packs,
chosen and tested for playing live: pianos (a grand, an upright, a
honky-tonk), electric pianos (Rhodes, Wurlitzer, CP-80, Pianet, FM), bass,
guitar, alto sax, four drum kits on the General MIDI keys, an orchestra
(strings, brass, woodwinds, harp, timpani, a choir), organs, harpsichord,
mallets, harmonica and accordion, and world instruments and hand percussion
(congas, bongos, cajon, a percussion kit on the General MIDI keys, ukulele,
banjo, bagpipe, kalimba, folk harp and more). Each pack also has finished sounds made from its
instruments, and the Plugins pack (28 free plugins) has more made with its synths -- 196 in all, under **+ Add instrument ▸ Ready sound**: see
[Ready sounds](#ready-sounds). They are not part of StageRig; add them from
the same repository StageRig came from:

    sudo apt install stagerig-sounds        # Debian, Ubuntu, Mint
    sudo dnf install stagerig-sounds        # Fedora
    sudo pacman -S stagerig-sounds          # Arch

That downloads the seven packs (about 6.1 GB, plus 0.65 GB for the plugins) into
`/usr/share/stagerig/instruments`, where StageRig finds them with nothing to
add, checks each one, and brings the reverbs the ready sounds play through
(and the free plugins in
[Good free plugins to start with](#good-free-plugins-to-start-with)). If the
download stops -- no network, a full disk -- `sudo stagerig-sounds` tries again;
removing the package removes the packs. Updates come with the system's.

Without the package, **Options ▸ Sounds and plugins ▸ Download sounds and plugins...** fetches
the packs you tick into `~/.local/share/sounds/sfz` (the plugins into
`~/.local/share/stagerig`), and StageRig offers this itself the first time it
starts with none of them. The same, from a terminal:

    curl -fsSL https://github.com/dguedry/stagerig-sounds/releases/latest/download/install.sh | sh

They come from Salamander, FreePats, Karoryfer, Versilian
and others under CC0 and CC BY licences, free to use in your music; each
pack's `CREDITS.txt` names who made what.

**A grand piano: Salamander.** A Yamaha C5 recorded by Alexander Holm in
sixteen loudnesses, free to use and to share with credit (Creative Commons
Attribution 3.0). The FreePats project keeps it at
<https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html> in several
sizes:

| Download | Size | For |
|---|---|---|
| SFZ, 48 kHz 24-bit, FLAC | 707 MiB | The sampler, at full quality, in the least disk space |
| SFZ, 48 kHz 24-bit, WAV | 1.18 GiB | The sampler, at full quality |
| SFZ, 44.1 kHz 16-bit, WAV | 394 MiB | The sampler, on a small disk |
| SF2 | 296 MiB | The General MIDI player. Leaves out the pedal and key-release noises |

**A whole orchestra's worth: VCSL.** The Versilian Community Sample Library
has about a hundred instruments -- grand and upright pianos, harpsichords,
organs, harps, recorders, saxophones, marimba, vibraphone, bells, drums and
percussion -- free for anything, with no credit asked (Creative Commons
Zero). It is at <https://github.com/sgossner/VCSL> (6 GB unpacked).

To add a library -- either of these, or any other in SFZ or Decent Sampler:

1. Download it. Most libraries come as one `.zip` file.
2. In StageRig: **Options ▸ Sounds and plugins ▸ Add a .zip file...**, and choose it. StageRig unpacks it into a folder beside
   it (in Downloads, say) and adds that folder; once the instrument plays,
   the `.zip` can be deleted. Unpacked it yourself already? **Add a
   folder...** instead, and choose the folder it unpacked into. Either way
   nothing is copied: StageRig plays the instruments from that folder, so
   leave it where it is. (A Decent Sampler library that comes as one
   `.dslibrary` file is unpacked the same way.)
3. **Add instrument ▸ Sampled instrument (built in)**: its instruments are
   in the menu, sorted by kind of sound.

No restart is needed: the menu looks again each time it opens. **Options ▸ Sounds and plugins ▸ Your own sample libraries** lists each library with how many instruments were found
in it; **Remove** beside it takes it off the list and leaves the folder
alone. (A library's folder can also go in `~/.config/StageRig/Instruments/`,
or `/usr/share/stagerig/instruments/` for every user of the computer.)

**How they are sorted.** Libraries arrange their folders as their makers
like -- VCSL by a museum's system, its grand pianos under *Zithers* -- so
StageRig does not go by them. It reads each instrument's name and files it
by the first instrument word in it: *Grand Piano, Steinway B* under Pianos &
Keys, *Tenor Saxophone* under Woodwinds, *Conga* under Drums & Percussion.
The same rule for every library, so one you download next year is sorted
too. A name with no instrument word StageRig knows goes under **Other**;
rename its `.sfz` file (*Clav.sfz* to *Clavinet.sfz*) to move it.

An instrument recorded several ways comes as several files --
*Baroque Alto Recorder - Staccato*, *- Sustain*, *- Keyswitch*. The menu
lists it once, and picking it starts the plain one; its other styles are in
its **Presets...** list, together. A *keyswitch* file holds all the styles at
once, chosen by the lowest keys, and is listed last. Where a library has two
versions of one instrument (Salamander has a second, *Retuned*), each is
listed on its own, sharing the recordings.

**Decent Sampler instruments.** Decent Sampler is a free sampler many small
makers publish for; Pianobook (<https://www.pianobook.co.uk/>, a free
account) has hundreds of free instruments in it, many of them pianos,
keys, pads and textures recorded by musicians. StageRig plays them itself,
with nothing else to install: add the library's folder as above, and its
instruments are in the same menu, sorted the same way. A library that comes
both as SFZ and as Decent Sampler is listed once, as SFZ. Pianobook's
libraries are free to play but not to pass on: each player downloads them
from Pianobook, which is why they are not in StageRig Sounds. A sound you
make with one can still be shared -- see
[The community library](#the-community-library).

What carries over: the recordings and where they sit on the keys and
loudnesses, volumes, tuning, the attack and release, round robins, release
and pedal noises, and loops. The instrument's knobs start where its maker
set them, and the ones that change the sound's envelope or a volume --
*Release*, *Attack*, a *Room mic* -- are its controls in StageRig, on its
Knobs pages and the tablet like any other. What does not: its own screen,
its reverb and other effects (use StageRig's), buttons that switch parts of
it on and off (it plays as it starts), and background noise that plays with
no key down. An instrument made only of synthesizer sounds, with no
recordings, is not listed. One that needs the paid version of Decent Sampler
may be missing a part. For an instrument's own screen and effects, the
Decent Sampler plugin itself runs on Linux too (free, from
<https://www.decentsamples.com/>, VST3): add it as a plugin instrument.

To use the SF2 version instead: put the `.sf2` file in
`~/.config/StageRig/Soundfonts/`, add **General MIDI player (built in)**,
and choose it under **Presets... ▸ Soundfont**.

**Its controls.** Every sampled instrument has **Volume**, **Pan** and
**Expression**. Many have more that their maker named -- reverb, release,
the level of a second microphone -- and those appear by those names. All of
them are on the instrument's **Physical knobs** pages, so the knobs of your keyboard
turn them and its screens name them; a pedal or a fader is mapped to one in
the Controls panel like any plugin's parameter; and the tablet's instrument
panel has a slider for each. **Window** opens them as plain sliders on the
computer. A control moved by its own MIDI controller from the keyboard
moves the knob and the slider with it. Where each control stands is saved
with the sound. (Salamander has only the three; it is a piano and nothing
else.)

**More instruments.** Both of these list free ones by kind -- pianos, electric
pianos, organs, guitars, basses, strings, brass, woodwinds, drums:

- FreePats, <https://freepats.zenvoid.org/>: each instrument's page gives its
  formats, sizes and licence.
- SFZ Instruments, <https://sfzinstruments.github.io/>: a catalogue of SFZ
  libraries, free and paid.

Read each one's licence before you play it for money or pass it on; most
free ones ask only to be credited. And play a new instrument through before
the gig: SFZ is a loose standard, and a library made for one player now and
then uses something another does not have -- a missing release sound, a note
that does not respond. The row shows **Reload** in red, with the reason, if
an instrument cannot be read at all.

**On another computer.** A setup names the instrument, not the place it was.
Install the same instrument there, in `Instruments`, and the setup finds it.
Without it the row says the instrument is not on this computer and it does
not play; the rest of the sound plays as usual.

Sampled instruments belong on a fast disk (an SSD): the sampler reads each
note's recording from it while the note sounds.

## Free sounds from the big makers

Several of the big sample-library makers give away real libraries -- an
orchestra, pianos, organs, a whole synth -- for a free account. They run on
Windows, so on Linux they go through
[VST Environment](https://github.com/dguedry/vstenv): install it, add the
maker's app there, sign in, download, and the plugin appears in StageRig's
**Plugins** window like any other. Each one is yours to keep, with no time
limit; checked in November 2026.

| Free library | Maker | Good for | Installs with |
|---|---|---|---|
| **Berlin Free Orchestra** -- 34 instruments from the Berlin series: strings, brass, woodwinds, percussion | Orchestral Tools | Orchestral pads and lines, strings under a piano | SINE Player |
| **SINEfactory** -- add any one title and every one is yours: Ratio (grand piano), Roads (electric piano), Clutch (tonewheel organ), Crucible (church organ), Spindle (felt piano), Helix (strings), Rotary (big-band horns), Crux (electric basses) and more | Orchestral Tools | Keys, organ, horns | SINE Player |
| **Layers** -- a full orchestra playing chords from one key | Orchestral Tools | Big endings, swells | SINE Player |
| **BBC Symphony Orchestra Discover** -- 34 instruments, about 240 MB | Spitfire Audio | Orchestral layers on a small computer | Spitfire Audio app |
| **Spitfire Symphony Orchestra Discover** -- 44 instruments | Spitfire Audio | Orchestral layers | Kontakt Player (Native Access) |
| **Komplete Start** -- Kontakt Factory Selection 2, Analog Dreams, Massive X Player, Guitar Rig 7 Player and more, 2 to 17 GB | Native Instruments | Pads, synths, choir, guitar amps | Native Access |
| **The Free Orchestra** | ProjectSAM | Cinematic orchestra | Native Access (Kontakt Player) |
| **Analog Lab Play** -- 100 sounds from Arturia's V Collection, a grand, a B-3 and vintage synth keys among them | Arturia | One plugin with a little of everything | Arturia Software Center |
| **SampleTank 4 CS** -- 50 instruments, about 4 GB | IK Multimedia | Bread-and-butter keys, bass, drums, pads | IK Product Manager |
| **HALion Sonic** with Steinberg's free libraries, among them Taped Vibes (a Wurlitzer) | Steinberg | Electric piano, pianos | Steinberg Download Assistant |

How each maker's app does in VST Environment is in its
[compatibility table](https://github.com/dguedry/vstenv#what-works). SINE
Player works, but its sign-in fields do not show what you type: type
carefully, it is there. The Spitfire Audio app opens and browses, but
signing in and installing through it are not confirmed yet.

Three things to know before you start:

- **Kontakt Player or full Kontakt.** The free Kontakt Player plays only
  libraries made for it, the ones that install through Native Access (all
  of those above). Any other Kontakt library -- most free ones found on the
  web, Pianobook's Kontakt versions among them -- runs for 15 minutes and
  then stops, unless you own the full Kontakt. Where a free library also
  comes as **Decent Sampler** or **SFZ**, take that: StageRig plays it with
  nothing else to install (see *Free sampled instruments*).
- **Spitfire LABS is gone.** Spitfire stopped LABS on 31 October 2026: it
  can no longer be installed or downloaded again. Its sounds moved to
  Splice INSTRUMENT, which has not been tried in VST Environment yet.
- **Not for StageRig:** Muse Sounds play only inside MuseScore, and
  Pianoteq's free trial silences some notes and stops after 20 minutes.
  Pianoteq bought outright is a fine native Linux piano.

## Windows plugins

**Options ▸ Sounds and plugins ▸ Windows plugins...** is the way in (the same
button is in **Plugins...** as **Windows plugins (vstenv)...**). It opens
[VST Environment](https://github.com/dguedry/vstenv) (vstenv), a separate free
app that installs Windows plugins from their makers' own installers and apps
(Native Access, the IK Product Manager and the like), sets up the Windows
compatibility layer they run under, and bridges them for StageRig. If it is
not on the computer, the button offers to install it: a Flatpak, into your
home folder, with Flatpak itself first where it is missing (the system asks
your password for that step; the app's download is around a gigabyte).

Plugins installed there appear in StageRig by themselves, as any plugin
does: StageRig watches every folder plugins are installed in, waits for an
install to finish, looks at the new files, and the status line says *Ready to
add: ...* when they are in **+ Add instrument...**. On a computer where
StageRig has never scanned, it looks at everything once, starting a few seconds after
the first start and taking a few minutes. Only files it has never looked at start this; a plugin
rewritten in place, a bridge after an update, changes nothing, and **Scan** in
**Plugins...** is still there for that. A plugin that hangs while being looked at is listed
in **Plugins...** as switched off; one that will not load is named in the
scan's last line as *Not loadable* and tried again at the next scan, and
vstenv's Health tab usually knows why.

Nothing in StageRig depends on vstenv: any [yabridge](https://github.com/robbert-vdh/yabridge)
setup works, through the same folders, and other folders can be added with
**Scan folder...**. If you set Wine up yourself, StageRig uses the same Wine
your desktop session does, so a plugin that runs from a terminal also runs
from the launcher.

While a vendor's installer replaces a plugin, the bridged file is briefly
missing. StageRig reports *yabridge link points to a missing file* rather than
switching the plugin off; scan again once the install has finished.

## When something goes wrong

| What you see | What it means | What to do |
|---|---|---|
| *... stopped (...). Restarting it...* in the status bar | A plugin crashed or hung. Only that plugin is affected, and it is coming back by itself. | Nothing. If one keeps doing it, use a different plugin for that sound. |
| An instrument's row is red, with **Reload** instead of **Window** | That plugin was restarted three times in a minute, crashed again and was left off. | Press **Reload** to try again. |
| *StageRig stopped and restarted itself* | StageRig crashed and the watchman started it again, on the same song. | Press Play if a backing track was running. Note what you were doing and report it. |
| A plugin shows *Deactivated* in the Plugins window | It hung twice while being scanned, or you removed it. | Select it and press **Remove selected** to give it another chance; **Clear list** forgets every plugin, the switched-off ones included, for a scan from nothing. |
| A plugin puts up a dialog every time it is looked at (no licence, a demo that nags) | It is loaded whenever its folder is scanned. | Select it in **Plugins...** and press **Remove selected**: it is switched off and left alone by later scans, until you switch it back on the same way. |
| *N dropouts* or *N underruns* climbing while playing | The plugins, or the computer, are not keeping up with the buffer. | Raise the buffer size in **Audio...**, or check realtime scheduling. |
| *clock held by another app* | Another audio application forces the system's buffer size. | Close it, or set its buffer size to match. |
| *The computer's sound system has stopped running. StageRig is starting it again* | On the JACK type: the sound system (PipeWire) is there but has stopped moving sound, usually after a USB device's lock-up. | Nothing: StageRig restarts it and the sound is back in a few seconds (other sounds' sound blinks too). `restartSoundSystem` in the settings file turns this off. |
| *The input ... has gone, so StageRig plays on without it* | An audio input's interface was unplugged or switched off. | Nothing: the keyboards play on, and the input is opened again when it is back. |
| *... is connected but will not play. Switch it off and on* | An interface on the ALSA type that opens and gives no sound, three times running. | Switch it off and on, or unplug it for a few seconds. StageRig keeps trying, more slowly, so as not to lock a USB keyboard's audio up. |
| *... has no room on its USB connection for its sound* | Two USB 1.1 audio devices (an older interface, a keyboard's own audio) share one group of USB sockets, which has room for one of them. | Plug one into a socket of another group, or into a USB 2.0 hub with a lane per socket, or switch the other off; then **Reopen audio**. |
| *The computer's sound system has stopped answering* | A USB audio device has locked up (the kernel log says *usb_set_interface failed (-110)*), and PipeWire is stuck waiting for it. | Switch that device off and on, or unplug it for a few seconds. StageRig keeps running meanwhile and picks the device up again. |
| On ALSA, no sound, and the log says *sound card N still in use by another application* | Another application that ignores the desktop's sound-card sharing (an old JACK server, or an app talking to the card directly) has the interface open. | Close that application and press **Reopen audio**, or choose JACK. |
| Static or crackle on a USB interface under the ALSA type | The buffer is below 128 samples, or the input is on a different device from the output. | Set 256 (or 128) in **Audio...**, and the same interface for input and output; the status line says which it is. |
| Static for a moment after pressing **Save** while playing | A plugin stops its sound while it is asked for its settings. The autosave waits for two quiet seconds; **Save** does not. | Press **Save** between songs rather than mid-song. |
| No sound, plugin loaded | Instrument turned off, key or velocity range excludes what you play, gain at minimum, or wrong MIDI channel. | Check the instrument's controls; the on-screen keyboard rules out the controller. |
| *X has gone: plug it back in and it is picked up.* | A MIDI device disconnected. Anything it was holding has been let go. | Check its cable and power. It reconnects by itself, and *X is connected* says so. |
| *X reconnected.* | A USB device dropped out for a moment and came back. | Nothing: its ports were opened again. If it keeps happening, change the cable or plug it into a port on the computer itself rather than a hub. |
| *Audio: X has gone. Switch it back on: StageRig reconnects by itself.* | The audio device you chose disappeared. | Check its power and cable. *X is back: sound restored* follows within about two seconds of its return. |
| *Audio: X stopped playing. StageRig is reopening it.* | The sound stopped with the device still connected. | Usually nothing: *back* follows. If it repeats, see *No sound at all* below. |
| *Audio: the input X keeps stopping the sound, so StageRig plays on without it.* | That input device is stuck and was holding up the output. | Check it, then press **Reopen audio** in **Audio...**. A reboot clears a stuck device. |
| The keyboard is silent after plugging it in | The input is set to another device, often one shown as *(disconnected)*, or to the wrong channel. | Check the input's **MIDI device** and **Channel**. A keyboard can have several ports: play on the one for its keys (on a Studiologic SL, *SL CTRL*). **Options ▸ Inputs ▸ Rescan MIDI devices** is only a fallback. |
| A pad box, knob box or footswitch does nothing, and Learn MIDI does not hear it | StageRig listens only to the devices your inputs are on: a second device is not heard until it belongs to one. | Select the keyboard's input and press **Add a controller...** under its MIDI device, then tick the device. Its knobs can then be learned like the keyboard's own. |
| The **Learn** window goes on waiting | It does not hear the control: it is on a keyboard StageRig is not listening to, or it sends nothing. When it hears one that cannot do the job, it says why. | Check that the keyboard is an input's MIDI device; **Options ▸ Inputs ▸ MIDI monitor...** shows what arrives. |
| No sound at all, even from **Test** in **Audio...** | Linux's volume for that interface is down, or the sound system has stalled: a stuck input on the same device holds the output too. | Raise **Linux volume** in **Audio...**. If that is not it, press **Reopen audio**; if still silent, choose another input (or none) for StageRig. A reboot clears a stuck device. |
| A keyboard with its own USB audio keeps disconnecting every few seconds | Its digital (IEC958) output was chosen, which some keyboards cannot play. | Choose its analog output instead (for example *SL Analog Stereo*), in **Audio...** and in the system's sound settings. |
| Program changes from the keyboard do nothing | They arrive on a channel the input is not watching, or **Respond to Program Change** is off. | Set **Arrive on** to *Any channel*; tick **Respond to Program Change**. **Options ▸ Inputs ▸ MIDI monitor...** shows the channel each one came on and why it was ignored. |
| A program change changes every keyboard, the part or the song, instead of one sound | **Program changes pick the part** or **the song** is chosen. | Choose **Program changes pick a sound** (song window or **Options > Inputs**); the status line says what each press did. See *What a program change changes*. |
| **Next part** seems to do nothing while the backing track plays | The song's parts land **at the end of the part**: the change waits for the part in play to end (the panel shows *> Chorus*), and with nothing asked for the track goes on into the next part anyway. | Set **A part asked for starts** to *on the next bar* (song window) to move on straight away; see *When a part change lands*. |
| A jump lands off the beat | The song's tempo or **First beat** does not match the files. | Fix them under **BACKING TRACK** (Find the tempo, the beat buttons) until the click sits on the music. |
| A note hangs | A plugin missed a note-off. | Press **PANIC**. |
| *Made by a newer StageRig* when opening a setup | The file was saved by a newer version. What this version does not know -- a newer effect, a newer setting -- was not loaded. | Update StageRig. Meanwhile **Save** asks before writing over the file, quitting keeps your changes in the autosave instead, and **Save As...** keeps a separate copy. |
| The parameter list seems endless | A plugin that lists its MIDI controllers per channel. | Type in the search box; see *MIDI mappings*. |
| An empty plugin window that will not respond | A plugin made only for a DAW's audio-editing extension. | Use the plugin's ordinary version. |
| The tablet times out while the laptop's browser opens the page | The computer's firewall. | See *If the tablet cannot connect*. |
| The tablet shows a black rectangle instead of the plugin | The desktop session has no X display for the mirror. | Install `xwayland` and log in again. |
| The tablet's taps land somewhere else | Another window covers the plugin's window on the computer. | Move it aside; see *Showing a plugin's own window*. |
| A Spitfire plugin's window (BBC Symphony Orchestra, LABS, Originals) locks up or crashes the plugin the first time it opens | It draws with OpenGL, which faults under Wine. | In the Wine prefix, open `drive_c/users/<you>/AppData/Roaming/Spitfire Audio/Settings/<plugin>.settings`, change `defaultOpenGL` from `1` to `0`, then press **Reload**. It looks the same. |

### Step by step, on stage

**No sound at all.**

1. Play the on-screen keyboard. If that sounds, the problem is the keyboard
   or its input: go to *One keyboard is silent*.
2. Look at the status bar for an *Audio:* message, and wait two or three
   seconds: a device that dropped out is reconnected by itself.
3. Press **PANIC**: a plugin may be holding a muted or stuck state.
4. Open **Audio...**. Check the output device, and that **Linux volume**
   is up. Press **Test**.
5. Press **Reopen audio**.
6. Still nothing, and the device is plugged in and on: switch it off and on
   again; StageRig reconnects when it returns.
7. Last resort: quit and start StageRig again. It comes back on the same
   song and sounds.

**One keyboard is silent.**

1. Watch the input's meter in the Inputs list while you play: if it moves,
   the notes arrive and the problem is the sound (instrument off, range,
   level).
2. If not, check the input's **MIDI device** and **Channel**. A device shown
   as *(disconnected)* is not there: check its cable and power.
3. A keyboard with several ports must use the one for its keys (on a
   Studiologic SL, *SL CTRL*).
4. **Options ▸ Inputs ▸ Rescan MIDI devices**, as a fallback.

**A note hangs.** Press **PANIC**. A keyboard that disconnects lets go of
everything by itself; a hang that remains is a plugin that missed a note-off.

**Crackle, clicks or dropouts.**

1. The status line in **Audio...** names the usual causes: an input on
   another device than the output, a buffer that is too small, no realtime
   scheduling.
2. Raise the buffer one step (128 to 256). On the ALSA type that is **Audio
   buffer size** in the lower part of **Audio...**; on JACK, **Buffer size**
   at the top.
3. Keep **Keep the processor at full speed while StageRig runs** ticked.
4. Close other audio applications.
5. *N dropouts* climbing in the status bar is a plugin answering late;
   *N underruns* is the interface running dry. Either way: a bigger buffer,
   or a lighter sound.
6. If it began after an audio device dropped out and came back, restart
   StageRig once and update it: an older version lost the audio's realtime
   priority at the first reconnection.

*Choosing a buffer size* and *When the sound clicks*, under *Audio settings
and latency*, go through each of these.

**StageRig froze.** If the sound plays on, finish the song and restart
StageRig between songs. If both picture and sound stopped, it restarts by
itself within about twenty seconds (not in the first minute after a start).

### The log

Everything StageRig and its plugins report is written to
`~/.config/StageRig/stagerig.log`, however StageRig was started, so a
problem at a show can be looked into afterwards. The previous one is kept as
`stagerig.log.1` once it passes 10 MB. Each start begins with
`=== StageRig started <date> ===`. Lines worth looking for:

| Line | Meaning |
|---|---|
| `[audio-watch HH:MM:SS] Audio: ... has gone` / `... is back: sound restored` | An audio device went and came back, with the times. |
| `[audio-watch] reopening: out '...', in '...' (attempt N)` | StageRig reopened the audio; a high N means a device that would not open. |
| `[audio-watch ...] ... stopped playing` | The sound stopped with the device still connected. |
| `[audio-watch HH:MM:SS] N underruns on ...` | The audio interface ran dry N times (clicks or gaps), with the buffer size at the time. Many of these means a bigger buffer. |
| `[audio-watch ...] ... the computer's sound system has stopped running` | PipeWire had stopped moving sound; StageRig restarted it. |
| `[audio-watch ...] ... the input ... has gone` / `... is back` | An audio input's interface went and came back; the output played on. |
| `[watch] StageRig stopped (...); starting it again` | StageRig crashed and was restarted. |
| `[watch] ... not starting it again` | The watchman gave up after repeated failures at start. |
| `[watch] StageRig has stopped responding` | StageRig froze and was restarted. |
| `[audio] ...` at the top | The audio setup it started with. |

Lines starting with a time and a plugin's name in brackets come from that
plugin (Windows plugins say a lot; most of it is harmless). `scripts/stagerig-check`
in the source checks the machine without changing anything. When reporting a
problem, include the log and say what you were doing and when.

## Files StageRig uses

| Path | What it is |
|---|---|
| `~/.config/StageRig/stagerig.log` | The log: what happened, with times (see *The log*). |
| `~/.config/StageRig/StageRig.settings` | Window, audio device, scan folders, known plugins, tuning options. |
| `~/.config/StageRig/autosave.stagerig.json` | The rolling autosave. |
| `<name>.stagerig.json.bak`, `<name>.stagerig.json.history/` | Beside your setup file: the save before the last, and dated earlier versions. |
| `~/.config/StageRig/mapping-templates.json` | Your saved per-plugin mapping templates. |
| `~/.config/StageRig/Knob layouts/` | Your knob layouts, one `*.stagerig-controls` file each: import and export them from an instrument's **Physical knobs** button. |
| `~/.config/StageRig/icons/` | Cached plugin icons. |
| `~/.config/StageRig/Instruments/` | Sampled instruments for the built-in sampler: a folder each, with its `.sfz` file and recordings. |
| `~/.config/StageRig/Instrument levels.json` | How far each sampled instrument you have added is turned to match the others, so it is measured once. |
| `~/.config/StageRig/My sounds/` | Ready sounds you saved, one `.stagerig-sound` file each. |
| `~/.config/StageRig/My effects/` | Ready effects you kept, one `.stagerig-effects` file each. |
| `~/.config/StageRig/Sample libraries.txt` | The sample library folders added in **Options ▸ Sounds and plugins ▸ Your own sample libraries**, one a line. |
| `~/.config/StageRig/Looks/` | Colours of your own, if you want them: see below. |
| `~/.config/StageRig/RecentlyCrashedPluginsList` | The plugin being looked at, should StageRig itself stop during a scan. |
| `~/.config/StageRig/Plugins seen.json` | The plugin files StageRig has already looked at, so only new ones start a scan. |
| `~/.config/StageRig/Stand-ins.json` | The stand-in instruments you chose with **Remember these choices**. |
| `~/.config/StageRig/StageRig.settings.unreadable-<date>` | A settings file that could not be read (a power cut can cut one short), set aside; StageRig starts with fresh settings. |
| your `*.stagerig.json` | Your setup. Keep it wherever you like. |
| `<your setup>.charts/` beside it | The songs' charts and backing-track files, copied in when you add them, so the setup and its files travel together. An edited MIDI file keeps its first version here as `<name>.orig.mid`. |

The General MIDI player is FluidSynth (*libfluidsynth3*, Fedora's
*fluidsynth-libs*) with GeneralUser GS by S. Christian Collins, from the
StageRig Plugins pack (its `Soundfonts` folder); without the pack, the soundfont
your distribution installs (*fluid-soundfont-gm*).
**Options ▸ Sounds and plugins ▸ Choose a soundfont...** chooses another, and
that choice stays. The names in its menus are the soundfont's own. Its reverb
and chorus are set as GeneralUser's maker recommends (the notes' CC 91 and 93
send to them), and the GS and GM messages MIDI files begin with (reset, a part
made a drum part) reach it.

To make a look of your own, put a text file in the `Looks` folder, named as
it should appear under **Options ▸ StageRig ▸ Colours** (`Dusk.txt`), with a line for
each colour you change:

    from Vivid
    accent #35d0b5
    amber  #ffb000

`from` names the look to start from (Calm if left out). The colours are
`bgDark`, `bgPanel`, `bgRow`, `bgRaised`, `bgPane`, `bgPaneRow`, `border`,
`accent`, `accentDim`, `amber`, `amberDim`, `gold`, `text`, `textDim`,
`selected` (the row chosen in a list) and `heading`; `glow yes` puts the
soft light behind the tablet's header. A line StageRig cannot read is left
out, never an error.

Advanced options can be set in `StageRig.settings`: `parallelLoads` (how many
plugins load at once; default half the machine's threads, 4 to 12),
`parallelBridgedLoads`, `bridgedColdStartSolo`, `pipewireQuantum` (the buffer
size), `pipewireTakeover`, `restartSoundSystem` (set to `0` to stop
StageRig restarting a sound system that has stopped running; on by default),
`parallelScans` (how many plugins are looked at at once in a scan) and
`remotePort` (the tablet page's port, 7777 unless set).

From a terminal, `StageRig path/to/setup.stagerig.json` opens that setup
instead of the last one, and `StageRig --tempo song.mp3` prints a recording's
tempo and first beat and quits.

## Keyboard and mouse reference

| Action | Where |
|---|---|
| Double-click a level, pan, transpose or curve bar | Resets it to its neutral value. So do a master volume, a shared effect's level and an input trim (0 dB), the on-screen pitch wheel (centre) and how much of a shared effect a sound uses (-12 dB). |
| Click a bar without dragging | Opens its number for typing, a moment later (a second click in that moment is a double-click, which resets it instead). |
| Drag a range slider's handles | Sets the low and high ends of a key or velocity range. |
| Type in the parameter picker | Filters thousands of parameters; arrows and Page keys move, Return picks, Escape cancels. Return, Space or Down opens it from the keyboard. |
| `A S D F G H J K` / `W E T Y U` | White and black keys on the on-screen keyboard. |
| `Z` / `X` | Shift the on-screen keyboard down or up an octave. |
| Double-click a backing-track part's level in the song's window | Back to 0 dB: the part as the file has it. |
| The piano roll (**Edit notes...**) | Double-click adds a note (on a note: deletes it); drag its right edge to resize; Delete removes the selection; arrows move it a step (Shift: an octave); Shift-click adds to the selection and `Ctrl+A` selects all; Alt drags free of the grid; Ctrl+wheel zooms and Shift+wheel scrolls sideways; Space plays; `Ctrl+Z` and `Ctrl+Shift+Z` (or `Ctrl+Y`) undo and redo; `Ctrl+S` saves. |
| The chart window | Arrow keys, Space or Page Up / Page Down turn a PDF's pages; Ctrl+wheel zooms; `Ctrl+S` saves a typed chart. |
| The timeline in the song's window | Click sets the cue (Play starts there); double-click starts a part; drag a flag moves it (snaps to bars; Alt: free); double-click a part renames it; right-click: vamp, go, remove; Delete removes the selected one; arrows nudge it; Ctrl+wheel zooms; Space plays. |
| Click a part's name or time in the list under the timeline | Edits it exactly. |
| Escape | Closes a dialog. |

## Appendix: If you know Ableton Live

The pieces map, but the centre of gravity is different. Live is built
around tracks; StageRig is built around the keyboard in front of you and
the sound it is on, the way a stage piano's patches are.

| In Live | In StageRig | The difference |
|---|---|---|
| A **Set** (the file) | the **setup** file, `*.stagerig.json` | the whole rig: inputs, sounds, songs, set lists, plugin states |
| A MIDI **track** with *MIDI From* a device and channel | an **input**: a keyboard, or one channel of it | an input is not a sound; it is where the notes come from, and it holds 128 sounds |
| The track's **device chain** (Instrument Rack with chains, key and velocity zones, effects) | a **sound**: instruments with key and velocity ranges, each with its own MIDI chain and effects, and the sound's effects after them | a sound is one patch of your show; a Program Change from the keyboard switches to another, and only that keyboard's sound changes |
| Switching sounds: arm another track, or a Rack's chain selector | select another sound (keys, pedal, click, tablet) | nothing to arm; each keyboard changes independently |
| An audio track with effects | an **audio input** whose sounds are effects | the vocal's reverb steps with a footswitch like any sound |
| *Audio To* | the input's **output**, a pair of interface channels with master effects and a volume | |
| A **scene** per song, or a Set per song | a **song**: a sound per input, a tempo, notes, charts, a backing track | one place that says what every keyboard is on for this number |
| Locators in the arrangement; a looped clip | the song's **parts** on the backing track; a **vamp** | jumps land at the end of the current part, or on the next bar or beat (like launch quantization), in time |
| The arrangement's audio and MIDI clips | the song's **audio files** and **MIDI files**, each MIDI part playing on an instrument you pick | the MIDI files' instruments live in a sound on the *Backing track* input, which the song selects |
| MIDI Map mode | **MIDI mappings**, with Learn, in the sound | per sound, so a pedal does different things in different sounds |
| A **set list** in Live needs a plugin or a template | a **set list**: the songs in order, stepped from a pedal or the tablet | built in |

# StageRig-Benutzerhandbuch

StageRig ist ein Plugin-Host für Live-Auftritte unter Linux: Es lässt Ihre
Instrument- und Effekt-Plugins auf der Bühne laufen. Ihre Keyboards spielen
Instrumente; ein Mikrofon, eine Gitarre oder ein Hardware-Synth am
Audio-Interface läuft durch Effekte. Sie bauen für jeden Zweck einen Sound und
wechseln die Sounds beim Spielen vom Keyboard, mit einem Fußschalter oder auf
einem Tablet.

Dieses Handbuch behandelt den täglichen Gebrauch. Wie man StageRig aus dem
Quellcode baut und wie der Klang im Inneren entsteht, steht in der
[README](../README.md).

- [Die Idee in einer Minute](#die-idee-in-einer-minute)
- [Welchen Computer Sie brauchen](#welchen-computer-sie-brauchen)
- [Der erste Start](#der-erste-start)
- [Das Hauptfenster](#das-hauptfenster)
- [Eingänge: Keyboards und Audio](#eingänge-keyboards-und-audio)
  - [Audioeingänge](#audioeingänge)
  - [Das Stimmgerät](#das-stimmgerät)
- [Sounds](#sounds)
  - [Einen Sound suchen](#einen-sound-suchen)
  - [Ein Plugin suchen, und Lieblings-Plugins](#ein-plugin-suchen-und-lieblings-plugins)
  - [Fertige Sounds](#fertige-sounds)
  - [Sounds gruppieren](#sounds-gruppieren)
- [Instrumente in einem Sound](#instrumente-in-einem-sound)
  - [Ein Bläsersatz aus einem Akkord](#ein-bläsersatz-aus-einem-akkord)
  - [Nach Kanal verteilen](#nach-kanal-verteilen)
  - [MIDI-Geräte](#midi-geräte)
  - [Die MIDI-Kette eines Instruments](#die-midi-kette-eines-instruments)
- [Splits und Layer](#splits-und-layer)
- [Effekte](#effekte)
  - [Eingangseffekte: dieselben bei jedem Sound](#eingangseffekte-dieselben-bei-jedem-sound)
    - [Geteilte Effekte: ein Hall für alle Sounds](#geteilte-effekte-ein-hall-für-alle-sounds)
- [MIDI-Zuordnungen: Regler und Pedale](#midi-zuordnungen-regler-und-pedale)
- [Keyboards: Drehregler, Tasten, Displays und Lichter](#keyboards-drehregler-tasten-displays-und-lichter)
- [Ausgänge und Master-Effekte](#ausgänge-und-master-effekte)
  - [Mehr Ausgänge, als ein Interface hat](#mehr-ausgänge-als-ein-interface-hat)
  - [Der Mixer](#der-mixer)
- [Songs und Setlists](#songs-und-setlists)
  - [Einen Song anlegen](#einen-song-anlegen)
  - [Eine Setlist anlegen](#eine-setlist-anlegen)
  - [Eine Setlist spielen](#eine-setlist-spielen)
  - [Teile: die Abschnitte eines Songs](#teile-die-abschnitte-eines-songs)
  - [Was ein Programmwechsel ändert](#was-ein-programmwechsel-ändert)
- [Notenblätter auf dem Notenständer](#notenblätter-auf-dem-notenständer)
- [Backing-Tracks](#backing-tracks)
  - [Audiodateien](#audiodateien)
  - [MIDI-Dateien](#midi-dateien)
  - [Der Sound des Eingangs Backing-Track](#der-sound-des-eingangs-backing-track)
  - [Teile auf der Zeitleiste, und Vamps](#teile-auf-der-zeitleiste-und-vamps)
  - [Wann ein Teilwechsel greift](#wann-ein-teilwechsel-greift)
  - [Abspielen](#abspielen)
- [Die Bühnenanzeige lesen](#die-bühnenanzeige-lesen)
- [Das Tablet](#das-tablet)
  - [Setlist](#setlist)
  - [Der Tab Sounds](#der-tab-sounds)
  - [Der Tab Mixer](#der-tab-mixer)
  - [Das eigene Fenster eines Plugins zeigen](#das-eigene-fenster-eines-plugins-zeigen)
  - [Wenn das Tablet keine Verbindung bekommt](#wenn-das-tablet-keine-verbindung-bekommt)
  - [Wenn es vor Ort kein brauchbares WLAN gibt](#wenn-es-vor-ort-kein-brauchbares-wlan-gibt)
  - [Auf den Startbildschirm legen](#auf-den-startbildschirm-legen)
- [Tempo](#tempo)
- [Die Soundliste drucken](#die-soundliste-drucken)
- [Die Bildschirmtastatur](#die-bildschirmtastatur)
- [Audio-Einstellungen und Latenz](#audio-einstellungen-und-latenz)
- [Ihr Setup speichern](#ihr-setup-speichern)
- [Live spielen](#live-spielen)
- [Wenn auf der Bühne etwas ausfällt](#wenn-auf-der-bühne-etwas-ausfällt)
- [Wie lange das Laden dauert](#wie-lange-das-laden-dauert)
- [Plugin-Formate](#plugin-formate)
- [Gute kostenlose Plugins für den Anfang](#gute-kostenlose-plugins-für-den-anfang)
- [Kostenlose Sample-Instrumente](#kostenlose-sample-instrumente)
- [Kostenlose Sounds von den großen Herstellern](#kostenlose-sounds-von-den-großen-herstellern)
- [Windows-Plugins](#windows-plugins)
- [Wenn etwas schiefgeht](#wenn-etwas-schiefgeht)
- [Dateien, die StageRig benutzt](#dateien-die-stagerig-benutzt)
- [Tastatur und Maus im Überblick](#tastatur-und-maus-im-überblick)
- [Anhang: Wenn Sie Ableton Live kennen](#anhang-wenn-sie-ableton-live-kennen)

## Die Idee in einer Minute

Ein **Eingang** ist der Ort, von dem Noten oder Klang kommen, und davon gibt es
drei Arten:

- ein **Keyboard** -- ein MIDI-Gerät oder ein MIDI-Kanal davon --, das
  Instrumente spielt;
- ein **Audioeingang** -- ein oder zwei Eingangskanäle des Audio-Interface: ein
  Mikrofon, eine Gitarre, ein Hardware-Synth --, der durch Effekte läuft;
- der **Backing-Track** -- die MIDI-Dateien der Songs, die Instrumente genauso
  spielen, wie es ein Keyboard täte. Er erscheint, wenn Sie die erste
  MIDI-Datei hinzufügen.

Jeder Eingang enthält **128 Sounds**. Bei einem Keyboard ist ein Sound ein Patch
Ihrer Show, nummeriert wie sein Programmwechsel: ein oder mehrere
**Instrumente**, jedes mit eigenem Tastenbereich, Velocity-Bereich, eigener
Transponierung, eigenem Pegel, Panorama und eigenen Effekten. Ein Instrument ist
ein Plugin, ein MIDI-Gerät (ein Hardware-Synth, ein Lichtsteuergerät), der
eingebaute General-MIDI-Player oder der Sound eines anderen Keyboards. Bei einem
Audioeingang ist ein Sound eine Reihe von **Effekten** mit einem Eingangspegel
-- der trockene Gesang, der Gesang mit dem langen Hall, der Vocoder.

Sie wechseln die Sounds mit den Patch-Tasten des Keyboards selbst (einem
MIDI-Programmwechsel), mit einem Fußschalter, einem Klick am Laptop oder einem
Antippen auf dem Tablet. Jeder Eingang wechselt für sich: Die linke Hand kann
also auf einem Bass bleiben, während die rechte durch die Leads geht, und der
Gesang kann seinen Balladenhall bekommen, ohne dass sich an beiden etwas ändert.
Ein **Song** wählt die Sounds aller Eingänge auf einmal, dazu sein Tempo, und
kann einen Backing-Track mitbringen; eine **Setlist** ist die Songs der Reihe
nach.

```
Keyboard   ──> Eingang "Upper" (K 1)    ──> Programm 007 "Solo"    ──> Lead-Synth      C4-C8
                                                                   └─> Streicher-Pad   C4-C8, nur leise
Keyboard   ──> Eingang "Lower" (K 2)    ──> Programm 002 "Bass"    ──> E-Bass          C0-B3
Mikro      ──> Eingang "Vocal" (Ein 1)  ──> Programm 004 "Ballad"  ──> EQ ──> Plattenhall
MIDI-Datei ──> Eingang "Backing-Track"  ──> Programm "Oye Como Va" ──> General-MIDI-Player (Drums, Bass)
                                                                   └─> Upper: Big Strings (die Streicherstimme, Kanal 5)
```

Jeder Eingang landet auf einem **Ausgang** -- einem Paar von Ausgangskanälen des
Interface -- mit eigenen Master-Effekten und eigener Lautstärke, sodass die
Keyboards und der Gesang auf getrennten Kanälen zum Mischpult gehen können.

Alles hier -- Eingänge, Sounds, Songs, Setlists und die eigenen Einstellungen
jedes Plugins -- ist eine einzige Datei, das **Setup** (`*.stagerig.json`).
**Speichern unter...** gibt ihm einen Namen.

Wenn ein Satz reichen muss: *Ein Sound ist das, was ein Keyboard spielt --
Instrumente und Effekte; ein Song ist, auf welchem Sound jedes Keyboard steht,
in Teilen, die das ändern können; eine Setlist ist die Songs der Reihe nach.*
Wenn Sie Ableton Live kennen: Der [Anhang](#anhang-wenn-sie-ableton-live-kennen)
übersetzt dessen Begriffe in diese hier.

## Welchen Computer Sie brauchen

Sie brauchen einen PC mit einem 64-Bit-Prozessor von Intel oder AMD (x86-64).
Auf Computern mit ARM-Prozessor, etwa Macs mit Apple-Chip, Snapdragon-Notebooks
und dem Raspberry Pi, laufen die StageRig-Pakete nicht.

Das Mischen braucht sehr wenig; entscheidend sind die Instrumente, die Sie
laden. Die Tabelle zeigt ein einziges Rig, das wächst: Jeder Schritt enthält
alles, was darüber steht. Gehen Sie also bis zum Letzten hinunter, das Sie
benutzen, und lesen Sie diese Zeile.

| Ihr Rig, Schritt für Schritt | Das kommt dazu | Belegter Speicher | Passender Computer |
|---|---|---|---|
| **1. Das System und StageRig** | 2,3 GB | 2,3 GB | 2 Kerne, 4 GB Arbeitsspeicher |
| **2. + Eine fünfköpfige Band**, mit Effekten und je einem Monitormix | 0,2 GB | 2,5 GB | 4 Kerne, 8 GB Arbeitsspeicher |
| **3. + 10 Sounds aus der StageRig-Bibliothek** (Klaviere, Orgeln, Streicher usw.) | 2 GB | 4,5 GB | 4 Kerne, 8 GB Arbeitsspeicher |
| **4. + 10 Windows-Synthesizer** | 4 GB | 8,5 GB | 6 Kerne, 16 GB Arbeitsspeicher |
| **5. + 10 große Sample-Instrumente**, die mit riesigen Klangbibliotheken | 12,5 GB | 21 GB | 8 Kerne, 32 GB Arbeitsspeicher, SSD mit 1 TB |

Sie benutzen einen der Schritte nicht? Lassen Sie weg, was er hinzufügt.

Das sind Schätzungen. Plugins sind sehr verschieden; prüfen Sie die, die Sie am
meisten benutzen.

Jeder Stereo-Monitormix braucht außerdem zwei Ausgänge an Ihrem Audio-Interface.
Lassen Sie ein Notebook beim Spielen am Netz: Im Akkubetrieb wird es langsamer.

## Der erste Start

1. Starten Sie StageRig. Es öffnet sich mit zwei leeren Eingängen, **Upper** und
   **Lower**, und dem Bereich Songs auf der linken Seite.
2. Öffnen Sie **Audio...** und wählen Sie Ihren Ausgang. StageRig nimmt von sich
   aus den Gerätetyp JACK mit 48 kHz. Auf den meisten heutigen Linux-Desktops
   ist das Soundsystem PipeWire; es spricht JACK, und das ist der Weg mit der
   geringsten Latenz. Siehe
   [Audio-Einstellungen und Latenz](#audio-einstellungen-und-latenz).
3. Öffnen Sie **Plugins...** und drücken Sie **VST3 scannen**, **LV2 scannen**,
   **LADSPA scannen** oder **CLAP scannen** -- das sind die Formate, in denen
   es Linux-Plugins gibt; auf der Download-Seite eines Plugins steht, welche es
   mitbringt. **Ordner scannen...** sucht in einem Ordner Ihrer Wahl. Der Scan
   läuft im Hintergrund; Sie können das Fenster schließen und weiterarbeiten
   (auch noch wartende Scans laufen weiter), und ein Plugin, das beim
   Untersuchen abstürzt, kann den Scan nicht mitreißen. Noch keine Plugins? Siehe
   [Gute kostenlose Plugins für den Anfang](#gute-kostenlose-plugins-für-den-anfang).
4. Wählen Sie links **Upper** aus und dann sein **MIDI-Gerät** und seinen
   **Kanal**.
5. Klicken Sie in der mittleren Liste auf Sound **000** und drücken Sie
   **+ Instrument hinzufügen... ▸ Fertiger Sound** für einen fertigen Sound
   (siehe [Fertige Sounds](#fertige-sounds)) oder **▸ Instrument-Plugin**, um
   selbst einen zu bauen; geben Sie dem Sound einen Namen.
6. Spielen Sie. Drücken Sie **Speichern unter...**, wenn das Setup es wert ist,
   behalten zu werden.

**Hilfe** in der Symbolleiste öffnet dieses Handbuch in StageRig selbst, sodass
die Antwort auf „Warum verbindet sich das Tablet nicht“ auf der Bühne
erreichbar ist, ohne dass Sie einen Browser suchen müssen. Die Liste links
springt zu einem Abschnitt, und das Suchfeld grenzt auf den Abschnitt ein, der
Ihre Eingabe beantwortet. **Videos (auf Englisch)**, unter der Liste, öffnet die
zwölf kurzen Videos auf YouTube, der Reihe nach, vom ersten Sound bis zur Show
mit ganzer Band; das Handbuch selbst braucht keine Verbindung. Um etwas daraus
zu kopieren, klicken Sie auf einen Absatz, einen Schritt oder einen Befehl
(ziehen oder mit Umschalt klicken für mehrere) und drücken Sie Strg+C, oder
klicken Sie rechts für **Kopieren**, **Diesen ganzen Abschnitt kopieren** und **Alles
auswählen** (Strg+A).

## Das Hauptfenster

| Bereich | Was er tut |
|---|---|
| **Symbolleiste** (oben) | **Neu**, **Öffnen...**, **Speichern**, **Speichern unter...**, **Tablet**, **Hilfe**, **Audio...**, **Plugins...**, **Optionen**, der Pegel **Out**, das Tempo und **Tap**, **Ausklang** mit seinem Sekundenbalken, die Schalter **Songs**, **Auftritt**, **Bühne** und **Tasten**, **PANIK**. |
| **Songs** (ganz links, von Anfang an sichtbar) | Oben alle Songs, darunter die Reihenfolge der gewählten Setlist und **Play** für den Backing-Track. |
| **Eingänge** (links) | Ihre Keyboards und Audioeingänge. Wählen Sie einen aus, um seine Sounds zu bearbeiten; sein Name, sein Gerät, sein Kanal und seine Einstellungen für Programmwechsel stehen unter der Liste. |
| **Sounds** (Mitte) | Die 128 Sounds des ausgewählten Eingangs. Ein Klick macht einen Sound aktiv. Das Namensfeld, das Gruppenfeld, **Kopieren**, **Einfügen**, **Platz...** und **Leeren** sind darunter. |
| **Instrumente** (rechts oben) | Die Instrumente des aktuellen Sounds, jedes mit seinen Reglern, seiner MIDI-Kette und seinen Effekten, dann **EFFEKTE AUF DEM GANZEN SOUND** und **GETEILTE EFFEKTE**. |
| **Regler** (rechts unten) | Drei Tabs. **Dieser Sound**: Regler und Pedale, die in diesem Sound Plugin-Parametern zugeordnet sind, mit Lernen und Vorschlagen. **Überall, und jedes Keyboard**: alle Aufgaben für Pedale und Tasten und die Drehregler jedes Keyboards. **Gelernt**: alles, was ein Bedienelement zu tun bekam. |
| **Tasten** (unten, bei Bedarf) | Eine Bildschirmtastatur, um Sounds ohne Controller auszuprobieren. |
| **Statusleiste** | Aktuelle Datei, CPU, Abtastrate, Puffergröße und Latenz sowie Warnungen wie *N Aussetzer* (ein Plugin hat zu spät geantwortet), *N Unterläufe* (dem Audio-Interface gingen die Daten aus: ein Knacksen oder eine Lücke) oder *Takt von anderer App vorgegeben*. Steigt eine der beiden Zahlen, ist der Puffer für den Sound zu klein: Stellen Sie ihn in **Audio...** eine Stufe höher. |

**Neu** beginnt ein leeres Setup und fragt vorher nach, wenn das aktuelle nicht
gespeicherte Änderungen hat. **Öffnen...** öffnet eine Setup-Datei.

Ein leeres Setup zeigt anstelle der Instrumente **Drei Schritte bis zum ersten
Sound**: wählen, wo der Klang herauskommt, sagen, welches Keyboard Sie spielen
(oder die Tasten auf dem Bildschirm spielen), und einen Sound aussuchen. Jeder
Schritt wird abgehakt, sobald er erledigt ist, und mit dem ersten Sound
verschwinden sie.

**Optionen** öffnet ein Fenster mit den Dingen, die man einmal einstellt, in
fünf Tabs. Jede Zeile ist eine Schaltfläche oder ein Häkchen, und daneben steht,
was sie tut, sodass man nichts nachschlagen muss; erklärt wird jedes weiter
unten, dort, wo es wichtig ist.

| Tab | Was darin ist |
| --- | --- |
| **Sounds und Plugins** (damit öffnet es sich) | **Sounds und Plugins herunterladen...** (die kostenlosen Sounds und Plugins von StageRig), **Windows-Plugins...** (installiert oder öffnet VST Environment), **Demo öffnen**, **Melden, wenn StageRig Sounds neue Sounds hat**; Ihre eigenen Sample-Bibliotheken (**Zip-Datei hinzufügen...**, **Ordner hinzufügen...**, **Entfernen** bei jeder); **Plugins...**; die Soundfont des General-MIDI-Players (**Soundfont wählen...**) |
| **Eingänge** | **Ihre Keyboards...**, **Pedale und Tasten...**, **MIDI-Monitor...**, **MIDI-Geräte neu suchen**; wie Sounds wechseln: **Gehaltene Noten beim Programmwechsel ausklingen lassen**, was **Programmwechsel wählen** (einen Sound, den Teil oder den Song), **Speicher freigeben** |
| **Audio und Sync** | **Audio-Interface...**, **Ausgänge und Master-Effekte...**, **Mixer...**, **Geteilte Effekte...**, MIDI-Clock an jedes MIDI-Gerät, **Einer MIDI-Clock folgen**, **Ableton Link** |
| **Der Auftritt** | **Check vor dem Auftritt...**, **Soundliste drucken...**, **Gig aufnehmen** |
| **StageRig** | **StageRig beim Start des Computers starten**, **Größe**, **Sprache**, **Farben**, **Einmal am Tag nach Updates suchen** |

**Demo öffnen** öffnet eine Setlist mit Songs, die mit den kostenlosen Sounds
gemacht sind, zum Spielen und Auseinandernehmen; dafür brauchen Sie zuerst die
kostenlosen Plugins (**Sounds und Plugins herunterladen...**). Was Sie offen
haben, wird vorher gespeichert: ein Setup mit einer Datei in seine Datei, ein
noch nie gespeichertes als *Before the demo <date>* neben den Einstellungen von
StageRig. Die Demo ist jedes Mal eine frische Kopie, *StageRig Demo* im selben
Ordner, und nimmt das Keyboard, das gerade angeschlossen ist.

Drücken Sie noch einmal auf **Optionen**, kommt das Fenster nach vorn; Escape
schließt es, und es öffnet sich mit dem Tab, den Sie zuletzt benutzt haben.

Fertige Sounds kommen aus den Sound-Paketen, aus dem Paket der kostenlosen
Plugins (seine eigenen, mit den Plugins darin gemacht, in seinem Ordner
`Sounds`) und aus **My sounds** neben den Einstellungen.

**Optionen ▸ Sounds und Plugins ▸ Windows-Plugins...** ist der Weg zu Plugins,
die für Windows gemacht sind -- Kontakt, Pianoteq, Arturia, die meisten
kommerziellen Instrumente. Sie laufen über
[VST Environment](https://github.com/dguedry/vstenv) (vstenv), eine eigene
kostenlose App, die jedes mit dem Installationsprogramm seines Herstellers
installiert und die Brücke zu StageRig baut. Die Schaltfläche installiert VST
Environment beim ersten Mal (rund ein Gigabyte; StageRig arbeitet weiter) und
öffnet es danach. Was es installiert, erscheint kurz darauf von selbst in
StageRig und kann hinzugefügt werden; die Statuszeile sagt es. Siehe
*Windows-Plugins*.

**Optionen ▸ Sounds und Plugins ▸ Sounds und Plugins herunterladen...** ist
StageRig Sounds: die gesampelten Klaviere, E-Pianos, Band, Drums, Orchester und
Chor, Orgeln, Instrumente aus aller Welt und Handpercussion, dazu eine Reihe
kostenloser Synths und Effekte (Surge XT, Dexed, OB-Xf, ein Juno, eine
Pfeifenorgel, modellierte Klaviere, setBfree, Dragonfly und mehr). Jedes ist ein
Paket, das Sie ankreuzen, mit seiner Größe und der Angabe, ob es installiert,
aktuell oder veraltet ist. **Herunterladen** holt sie in Ihren persönlichen
Ordner und zeigt den Fortschritt. Sie müssen nicht darauf warten: **Im Hintergrund
fortsetzen** schließt das Fenster, und der Download läuft weiter, unauffällig
genug, um weiterzuspielen (aber nicht während eines Auftritts); die Zeile unten
in StageRig zeigt, wie weit er ist, und derselbe Menüpunkt zeigt ihn wieder, mit
**Stopp**. Ein angehaltener Download, oder einer, der beim Beenden von StageRig
lief, macht beim nächsten Mal mit den Paketen weiter, die noch nicht fertig sind.
Startet StageRig zum ersten Mal ohne eines davon, fragt es nach, mit
**Nicht jetzt** und **Nicht mehr fragen**. Hat StageRig Sounds neue oder
aktualisierte Pakete, erscheint unten im Fenster die Schaltfläche **Neue
Sounds**, einmal je Veröffentlichung: Sie öffnet dieselbe Liste, in der diese
schon angekreuzt sind. StageRig liest die Paketliste der Veröffentlichung einmal
je Start und danach täglich und sendet nichts; **Optionen ▸ Sounds und Plugins ▸
Melden, wenn StageRig Sounds neue Sounds hat** schaltet das ab. Dieselben Pakete
gibt es als Paket stagerig-sounds für alle an diesem Computer (siehe *Install*);
StageRig findet beides. Die kostenlosen Plugins daraus werden zuerst
gesucht, sodass ein damit gespeicherter Sound mit genau dieser Kopie spielt,
auch wenn die Distribution eine eigene hat.

**Optionen ▸ StageRig ▸ Einmal am Tag nach Updates suchen** ist an, solange Sie
es nicht abschalten; die Statuszeile sagt das einmal, vor der ersten Suche.
StageRig sieht einmal am Tag nach, und wenn eine neuere Version da ist, sagt es
eine Schaltfläche unten im Fenster. Drücken Sie darauf, bietet StageRig an, die
neue Version mit der Softwareinstallation des Computers zu installieren, die
nach Ihrem Passwort fragt; StageRig spielt währenddessen weiter und fragt, wenn
sie da ist, ob es jetzt oder später neu starten soll (Ihr Setup kommt so zurück,
wie es ist). Nichts wird installiert, bevor Sie auf diese Schaltfläche drücken;
das Aktualisieren bleibt also etwas, das Sie nach dem Auftritt tun. Wo StageRig
nicht aus seiner Paketquelle kam (siehe *Install*), und unter Arch, öffnet die
Schaltfläche stattdessen die Download-Seite. Gesendet werden die Version,
„linux“, der Name der Distribution (*ubuntu*, *fedora*), welche Pakete von
StageRig Sounds installiert sind (*pianos*, *orchestra*), und eine einmal für
diesen Computer erzeugte Zufallszahl, sonst nichts: kein Name, keine Setups,
keine anderen Plugins oder Sounds. Der Server der Bibliothek bewahrt für jeden
Tag eine unkenntlich gemachte Kopie dieser Zahl auf; daher weiß StageRig, wie viele
Leute es spielen und welche Pakete sie benutzen. Ist der Server nicht
erreichbar, antwortet stattdessen GitHub, und nichts wird gezählt.

**Optionen ▸ StageRig ▸ Größe** zeichnet alles größer oder kleiner: die Wörter,
die Schaltflächen, die Listen, in allen StageRig-Fenstern zugleich. Wählen Sie
110 %, 125 %, 150 % oder mehr, wenn der Bildschirm weit von Ihnen weg steht, oder
75 %, damit auf einen kleinen mehr passt; 100 % ist die Größe, für die es entworfen wurde. Angeboten werden nur
die Größen, für die Ihr Bildschirm Platz hat, sodass die Schaltflächen des
Fensters nie über den Rand geraten, und ein Fenster, das höher als der
Bildschirm wäre, wird in ihn hineingeholt. Größer heißt, dass weniger
hineinpasst: Bei 150 % zeigt ein Bildschirm mit 1920 x 1080 so viel wie einer
mit 1280 x 720 bei 100 %. Die eigenen Fenster der Plugins gehören den Plugins
und behalten ihre Größe. Die Wahl wird gemerkt.

**Optionen ▸ StageRig ▸ Sprache** ist die Sprache der StageRig-Fenster und des
Tablets: **Automatisch** (die des Computers, wenn StageRig sie hat),
**English**, **Français** oder **Deutsch**. Sie gilt sofort, auch in
diesem Handbuch, und was gerade spielt, spielt weiter. Nach noch nicht
gespeicherten Notenblättern oder Noten werden Sie vorher gefragt. Wenn Sie beim
Übersetzen helfen oder ein falsches Wort berichtigen möchten, lesen Sie
`Translations/README.md` im Quellcode von StageRig.

**Optionen ▸ StageRig ▸ StageRig beim Start des Computers starten** macht den
Computer zu einem Instrument, das Sie einschalten: StageRig öffnet sich von
selbst, sobald Sie angemeldet sind, mit dem Setup, das Sie offen hatten. Fragt
der Computer vorher nach einem Passwort, schalten Sie in den Einstellungen des
Systems die *automatische Anmeldung* ein (meist unter **Benutzer**); dann
brauchen Sie nur noch den Einschaltknopf. Nehmen Sie das Häkchen weg, um es
rückgängig zu machen; es ist eine kleine Datei in `~/.config/autostart`, so
starten Linux-Desktops Dinge bei der Anmeldung, und es braucht kein
Administratorpasswort.

**Optionen ▸ StageRig ▸ Farben** bestimmt, wie StageRig aussieht: **Ruhig** (fast
schwarz, sanftes Blau, Bernstein nur für das, was gerade live ist), **Lebhaft**
(tiefes Blau und leuchtendes Bernstein, wie auf dem StageRig-Bild) oder
**Klassisch** (schlichtes Dunkelgrau mit einem Blau). Die Fenster ändern sich
sofort; das Tablet übernimmt die neuen Farben, wenn seine Seite das nächste Mal
geöffnet wird.

Das Starten ist einfach: StageRig kommt mit demselben Song, Teil, denselben
Sounds, demselben Tempo, gewählten Eingang und derselben Reglerseite zurück, im
selben Fenster, und ein Keyboard, das spät eingeschaltet oder wieder eingesteckt
wird, wird von selbst erkannt und in der Statusleiste genannt;
**MIDI-Geräte neu suchen** ist nur für den Notfall. Ein Backing-Track kommt
startbereit zurück, nie laufend. [Das Boot-Playbook](BOOT_PLAYBOOK.md) enthält
die vollständige Checkliste.

Wo ein Bedienelement eingestellt wird, in einem Satz: Jedes Pedal, jedes Rad,
jeder Drehregler und jede Taste steht im Bereich **REGLER**, unter den
Instrumenten. Sein Tab **Dieser Sound** ist für ein Pedal, ein Rad oder einen
Schieberegler, der in diesem Sound einen Plugin-Parameter bewegt (eine
MIDI-Zuordnung); sein Tab **Überall, und jedes Keyboard** enthält die Aufgaben
des Rigs -- die Setlist, den Track, das Tempo, den Loop, die Lautstärke eines
Ausgangs -- und, unter dem Namen jedes Keyboards, dessen Sounds, Reglerseiten
und, bei einem einfachen MIDI-Keyboard, dessen Drehregler. Was die acht
Drehregler des Keyboards an einem Instrument drehen, steckt hinter dessen
Schaltfläche **Physische Regler**. Welche Keyboards angeschlossen sind und wie
StageRig mit jedem spricht, steht unter **Ihre Keyboards**.

**Out**, neben dem Tempo, ist der Pegel, der aus dem ersten Ausgang kommt, nach
dessen Effekten und dessen Pegelregler, in jeder Ansicht: grün bis -12 dB,
bernstein bis -3 dB, darüber rot, und die Marke am Ende leuchtet nach einer
Übersteuerung noch einen Moment weiter. Den Pegel selbst stellen Sie unter
**Optionen ▸ Audio und Sync ▸ Ausgänge und Master-Effekte...** ein. In einem
schmalen Fenster, wo die Symbolleiste keinen Platz hat, wird er weggelassen.
**Optionen ▸ Audio und Sync ▸ Ausgangspegel in der Symbolleiste anzeigen**
blendet ihn aus. Das Tablet zeigt denselben Pegel als zwei dünne Linien am
unteren Rand seiner oberen Leiste, nach einer Übersteuerung einen Moment lang
rot; tippen Sie dort auf den Namen des Setups und nehmen Sie das Häkchen bei
**Den Ausgangspegel in der oberen Leiste zeigen** weg, um ihn auf diesem Tablet
auszublenden.

**Ausklang** ist, wie viele Sekunden der vorige Sound nach einem Programmwechsel
weiterklingt, damit Release-Phasen und Hall verklingen, statt abgeschnitten zu
werden. Ziehen Sie den Balken neben dem Wort, von 0 bis 20 Sekunden in Schritten
von einer halben Sekunde; vier Sekunden sind ein guter Ausgangswert.

**PANIK** sendet All Notes Off an jedes Instrument und MIDI-Gerät und hält den
Backing-Track an. Benutzen Sie es, wenn eine Note hängt oder ein Song sofort
aufhören muss -- PANIK auf dem Tablet tut dasselbe.

Unter der Symbolleiste sagt eine Zeile, wo die Show steht: die Setlist und wie
weit sie ist, der Song, sein Teil und der Sound, auf dem jeder Eingang steht
(oder *Kein aktiver Song*).

Die Bereiche sind durch dünne Trennlinien getrennt (drei Punkte in der Lücke).
Ziehen Sie eine davon, um einem Bereich mehr Platz zu geben; die Breiten werden
gemerkt. Ziehen Sie die Trennlinie von Songs deutlich über die schmalste
Stellung hinaus, verschwindet der Bereich Songs; die Schaltfläche **Songs** in
der Symbolleiste holt ihn zurück. Ein schmales Fenster drückt die Bereiche
vorübergehend zusammen und breitet sie wieder aus, wenn es wächst.

## Eingänge: Keyboards und Audio

*Im Video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E) fügt einem Eingang Pads,
Pedale und einen Fußschalter hinzu.

Ein Eingang ist meistens ein Keyboard. **+ Hinzufügen** unter der Liste bietet
**Keyboard (MIDI)** und **Audioeingang (Mikrofon, Gitarre, Hardware-Synth)** an.

Die Sounds eines Audioeingangs sind Effekte -- es gibt kein Instrument zu laden,
das Signal ist das Instrument --, und in jeder anderen Hinsicht ist er ein
Eingang wie die anderen: Er hat 128 Sounds, wechselt sie per Fußschalter, durch
einen Song oder vom Tablet, seine Effekte nehmen MIDI-Zuordnungen an, und bei
einem Programmwechsel klingen die bisherigen Effekte für die Dauer des Ausklangs
aus. Siehe *Audioeingänge* weiter unten.

Die MIDI-Dateien der Songs spielen in einen eigenen Eingang, den
**Backing-Track**, den StageRig anlegt, wenn die erste MIDI-Datei zu einem Song
hinzukommt. Er hat kein Gerät und keinen Kanal und nichts, was Sie einstellen
müssten, deshalb hat er keine Zeile in der Liste: Was jede Stimme einer Datei
spielt, wählen Sie im Fenster **Teile und Backing-Track...** des Songs (siehe
*MIDI-Dateien* unter *Backing-Tracks*). **+ Hinzufügen ▸ Die Instrumente des
Backing-Tracks hier zeigen** gibt ihm eine Zeile, für die wenigen Dinge, die
jenes Fenster nicht hat.

Jeder Keyboard-Eingang hat unter der Liste:

- **Name** -- wie der Eingang überall heißt: in den Songs, auf dem Tablet, in
  der gedruckten Liste. Tippen Sie ihn in das Feld.
- **MIDI-Gerät** -- jedes MIDI-Gerät, das das System sieht (USB oder DIN).
  **Finden: Taste spielen...** darunter findet das Keyboard für Sie: Drücken Sie
  darauf und spielen Sie dann innerhalb von zwanzig Sekunden irgendeine Taste;
  das Gerät, von dem die Note kam, wird gewählt (klicken Sie noch einmal auf die
  Schaltfläche, um das Hören zu beenden). Benutzen Sie das, wenn ein Keyboard
  als mehrere Geräte erscheint (ein Studiologic SL als *SL CTRL*, *SL DAW* und
  *SL LINK*): Nur eines davon überträgt die Tasten.
  Ein Keyboard, das nach dem Start eingesteckt wird, wird von selbst erkannt.
  Ein Gerät ist an seinem Namen bekannt; fehlt ein gespeichertes Gerät, zeigt
  die Liste es daher als *(getrennt)* -- auch wenn inzwischen ein anderes
  Keyboard seinen Platz im System eingenommen hat --, und der Eingang verbindet
  sich wieder, wenn es zurückkommt. Um auf diesem Eingang ein anderes Keyboard
  zu spielen, wählen Sie es in der Liste.
- **Controller hinzufügen...** -- weitere MIDI-Geräte, die zu diesem Keyboard
  gehören: eine Pad- oder Reglerbox (ein Akai LPD8, ein Korg nanoKONTROL), ein
  MIDI-Fußschalter. Kreuzen Sie jedes in der Liste an. Was sie senden, kommt an,
  als hätte es das Keyboard gesendet, auf den Kanal des Keyboards verschoben,
  egal auf welchen Kanal die Box eingestellt ist; alles, was auf das Keyboard
  hört, hört also auch auf sie: **MIDI lernen** in den Zuordnungen, die im
  Bereich Regler angelernten Drehregler, die Pedalaufgaben (nächster Song,
  nächster Sound, Tap-Tempo) und der Soundwechsel. Die Pads einer Pad-Box
  spielen Noten wie Tasten. Auch ihre Programmwechsel werden auf den Kanal des
  Keyboards verschoben -- es sei denn, **Auf Kanal** nennt einen Kanal oder sagt
  *Jeder Kanal*: Dann behalten sie den Kanal, auf dem die Box sie sendet,
  sodass **Auf Kanal** *K 2* nur die Programmwechsel nimmt, die die Box auf
  Kanal 2 sendet. Die Schaltfläche nennt sie dann (**Auch: LPD8**); eines, das
  nicht eingesteckt ist, trägt den Vermerk *nicht angeschlossen* und macht
  wieder mit, sobald es das ist. Nehmen Sie in derselben Liste das Häkchen weg,
  um es zu entfernen.
- **Kanal** -- **Alle Kanäle** nimmt alles, was das Gerät sendet, oder wählen Sie
  einen. Zwei Eingänge können sich ein Keyboard teilen, indem sie verschiedene
  Kanäle nehmen; so steuert ein einziger Controller sowohl einen Sound für die
  linke als auch einen für die rechte Hand.
- **Auf Programmwechsel reagieren** -- nehmen Sie das Häkchen bei einem Eingang
  weg, dessen Sounds Sie nur von Hand wechseln wollen. Ein Programmwechsel, der
  durchkommt, wählt den Sound dieses Eingangs mit dieser Nummer oder -- wenn
  unter **Optionen > Eingänge** **Programmwechsel wählen den Teil** oder **den
  Song** gewählt ist -- den Teil des aktiven Songs oder den Song in der Setlist
  (siehe *Was ein Programmwechsel ändert*).
- **Auf Kanal** -- auf welchem Kanal die Programmwechsel dieses Eingangs
  ankommen. *Wie die Noten* ist voreingestellt und für die meisten Keyboards
  richtig. Manche Workstations senden Programmwechsel auf einem festen Kanal
  statt auf dem, auf dem sie spielen: Ein Roland Jupiter-50 sendet seine
  Registrierungswechsel auf Kanal 16, während seine Stimmen auf 1, 3 und 4
  spielen; mit **Auf Kanal** *K 16* können die Tasten auf seinem Bedienfeld
  also StageRig-Sounds wählen. *Jeder Kanal* nimmt Soundwechsel von überall auf
  diesem MIDI-Port an: die Einstellung zum Ausprobieren, wenn sie nicht
  durchkommen und Sie nicht wissen, was das Keyboard sendet.
  Ein genannter Kanal gilt auch für die hinzugefügten Controller des Keyboards:
  Nur Programmwechsel, die sie auf diesem Kanal senden, kommen durch.
- **In Bühne, Auftritt und Tablet ausblenden** -- für einen Eingang, an dem es
  auf der Bühne nichts zu lesen oder zu drehen gibt: etwa einen, der nur
  Programmwechsel an ein Pedalboard oder einen Switcher weiterreicht. Er
  arbeitet genau wie vorher; er fehlt nur in den Ansichten Bühne und Auftritt,
  in der Zeile oben im Fenster und auf dem Tablet. In der Liste der Eingänge
  steht bei ihm *nicht auf der Bühne*.
- **Noten stummschalten** (bei einem Keyboard-Eingang) -- die Noten des Keyboards
  werden nicht gespielt, für den Fall, dass Sie die eigenen Sounds des Keyboards
  benutzen und die von StageRig nicht darunter haben wollen. Was es gerade
  hielt, wird losgelassen. Seine Pedale, Drehregler und Programmwechsel arbeiten
  weiter, sodass sich auch im stummen Zustand ein Sound wählen lässt. In der
  Liste der Eingänge steht *stumm*, und das Setup merkt es sich. Das Tablet hat
  denselben Schalter: **Mute** neben dem Namen jedes Keyboards, rot und mit der
  Aufschrift **Stumm**, solange er an ist.
- **Ein Licht an jedem Eingang** in der Liste blinkt, sobald MIDI auf ihm
  ankommt, vom Keyboard oder von einem hinzugefügten Controller. Kein Blinken,
  wenn Sie spielen: Das Keyboard erreicht diesen Eingang nicht -- sehen Sie bei
  seinem **MIDI-Gerät** nach. Blinken, aber kein Klang: Es kommt an, und das
  Problem liegt weiter hinten (am **Kanal** oder an einem Sound, in dem nichts
  ist).
- **Der MIDI-Monitor** (**Optionen ▸ Eingänge ▸ MIDI-Monitor...**) listet jede
  Nachricht auf, die Ihre Eingänge hören, sobald sie ankommt: den Eingang, das
  Gerät, von dem sie kam, den Kanal, auf dem sie gesendet wurde, was es war
  (*Note on C3*, *Controller 64 = 127 Hold Pedal*, *Program change 5*) und was
  aus ihr wurde. Diese letzte Spalte ist die, auf die es ankommt, wenn etwas
  nicht reagiert: *auf Kan. 3 verschoben* bei der Nachricht eines hinzugefügten
  Controllers, die auf den Kanal des Keyboards gebracht wurde; *angenommen* bei
  einem Programmwechsel, der durchkam; *ignoriert: Auf Kanal erwartet Kan. 2*
  oder *ignoriert: Auf Programmwechsel reagieren ist aus* bei einem, der es
  nicht tat; *nicht der Kanal dieses Eingangs* bei allem anderen auf einem
  Kanal, auf den der Eingang nicht eingestellt ist. **Pause** hält die Liste zum
  Lesen an; **Leeren** leert sie. Sie zeigt nur Geräte, die zu einem Eingang
  gehören: Eines, das zu keinem gehört, wird gar nicht gehört.

  ![Der MIDI-Monitor](images/midi-monitor.png)

  *Ein Keyboard auf Kanal 1 mit einer hinzugefügten Pad-Box, und **Auf Kanal**
  steht auf K 2: Die Noten der Pads werden auf den Kanal des Keyboards
  verschoben, und nur der auf Kanal 2 gesendete Programmwechsel wird
  angenommen.*
- Ein Keyboard, das MIDI 2.0 spricht, wird von selbst als MIDI 2.0 gehört: Seine
  Drehregler, Pedale, sein Tastendruck und sein Pitch-Bend kommen in voller
  Auflösung an statt in den 128 Stufen von MIDI 1.0, sodass eine langsame
  Bewegung an einem zugeordneten Regler, einem Keyboard-Regler oder dem Fader
  eines Ausgangs gleichmäßig läuft statt in kleinen Sprüngen. Die Plugins
  bekommen weiterhin MIDI 1.0, das fast alle von ihnen verstehen; die Velocity
  erreicht sie also so oder so in 128 Stufen. **Als MIDI 1.0 hören**, in der
  Zeile des Keyboards unter **Ihre Keyboards**, ist für eines, das sich als
  MIDI 2.0 falsch verhält; es betrifft das Keyboard und gilt daher für jeden
  Eingang, der von ihm spielt. Unter Linux braucht das einen Kernel und ein
  ALSA, die neu genug sind, um MIDI 2.0 zu sprechen (Linux 6.5 und ALSA 1.2.10
  oder neuer); unter macOS und Windows hängt es von der MIDI-2.0-Unterstützung
  des Systems ab. Noch nicht mit einem echten MIDI-2.0-Keyboard ausprobiert:
  Sagen Sie uns, wie es läuft.
- **Ausgang** -- auf welchen Ausgang der Sound dieses Eingangs geht. Siehe
  *Ausgänge und Master-Effekte*.

**- Entfernen** nimmt einen Eingang mit all seinen Sounds weg und fragt vorher
nach. Es gibt keine feste Grenze von zwei; fügen Sie einen Eingang für ein
Pedalboard, ein zweites Manual oder ein Drum-Pad hinzu.

### Ein anderes Keyboard an seiner Stelle: seine Regler

**Regler...**, neben *Controller hinzufügen...* unter einem Eingang, listet jeden
Controller auf, dem das Setup auf diesem Keyboard eine Aufgabe gibt: die
Zuordnungen der Sounds, die Regler in den eigenen Bedienfeldern der Sounds, die
Drehregler und Tasten des Keyboards, die Pedalaufgaben, die Auslöser der Teile.
Bei jedem steht, was er tut („Cutoff in 12 Sounds; das Pedal Nächster Song“).
Geben Sie jedem einen Namen -- *Expression-Pedal*, *Sustain* --, und er ist
leichter wiederzufinden.

Wird das Keyboard gegen ein anderes getauscht -- ein geliehenes auf einem
Festival, ein neues zu Hause --, sendet dessen Pedal oder Regler vielleicht eine
andere Nummer. Statt jeden Sound zu ändern, drücken Sie **Anlernen** neben dem
Controller und bewegen dieses Bedienelement am neuen Keyboard: Von da an tut es,
was das alte tat, in jedem Sound und bei jeder Aufgabe. In der Zeile steht dann
*kommt von CC 4*; **Rückgängig** stellt es zurück, und **Jeden Controller wieder
hören, wie er ist** vergisst sie alle, für den Tag, an dem das alte Keyboard
wieder da ist. Ein Controller, der im Setup keine Aufgabe hat -- ein
Expression-Pedal, das direkt an die Plugins geht --, lässt sich mit **Einen
hinzufügen** ergänzen und genauso anlernen. Alles wird mit dem Setup
gespeichert.

### Audioeingänge

Ein Audioeingang hat anstelle der Instrumente:

- **Audiokanäle** -- auf welche Eingänge des Interface er hört: einen Kanal
  (mono, auf beide Seiten geschickt) oder ein Paar. Die Liste bietet die Kanäle
  an, die in **Audio...** offen sind; sagt sie, dass kein Eingang offen ist,
  wählen Sie dort zuerst ein Eingabegerät und kreuzen Sie seine Kanäle an.
- **Steuerndes MIDI-Gerät**, **Kanal** und die Einstellungen für Programmwechsel
  arbeiten wie bei einem Keyboard. Programmwechsel gehen durch die Sounds, wie
  sie es bei einem Keyboard tun; Controller steuern zugeordnete Effektparameter,
  das Tap-Pedal, die Fußschalter für Songs und die Lautstärke eines Ausgangs.
  Auch Noten werden an die Effekte weitergegeben -- ein Vocoder oder Harmonizer
  will sie haben --, obwohl hier kein Instrument ist, das sie spielt.
- **Folgt (für Harmonie, Vocoder)** -- ein Keyboard-Eingang, dessen Tasten dieser
  Eingang ebenfalls hört, oder ein anderer Audioeingang -- eine Gitarre --,
  dessen Akkorde er hört, sodass Harmonie oder Vocoder beim Gesang den dort
  gespielten Akkorden folgt (siehe *Harmonie und Vocoder: eine Stimme, die den
  Tasten folgt*, unter Effekte). Das Keyboard oder die Gitarre spielt weiterhin
  den eigenen Sound; beim Umbenennen bleibt die Verbindung erhalten. (keine)
  hört nur das MIDI-Gerät zum Steuern von oben.
- Jeder Sound hat einen **EINGANGSPEGEL** (in der Kopfzeile des Effektbereichs)
  und seine Effekte, die Sie mit **+ Effekt hinzufügen** ergänzen. Ein Sound
  ohne Effekte reicht das Signal mit seinem Eingangspegel direkt durch.
- Eine **Pegelanzeige** zeigt, was ankommt, vor dem Eingangspegel: in der Zeile
  des Eingangs, neben dem Eingangspegel, in der Bühnenanzeige und auf dem
  Tablet. Grün bis -12 dB, bernstein bis -3, darüber rot, und eine Marke, die
  zwei Sekunden weiterleuchtet, nachdem das Signal die Vollaussteuerung berührt
  hat. Stellen Sie die Verstärkung am Interface so ein, dass Ihr lautestes Spiel
  nicht ins Rote kommt; der Eingangspegel ist dazu da, Sounds aneinander
  anzugleichen, nicht um einen übersteuerten Eingang zu retten.

Die Schaltfläche **GUI** auf dem Tablet öffnet die Effekte eines Audioeingangs so,
wie sie die Instrumente eines Keyboards öffnet.

### Das Stimmgerät

*Im Video:* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) fügt eine Gitarre als Audioeingang hinzu,
stimmt sie, gibt ihr Sounds, Eingangseffekte und einen gemeinsamen Hall und
öffnet den Mixer.

Der Effektbereich eines Audioeingangs hat neben der Pegelanzeige die
Schaltfläche **Stimmgerät**. Spielen Sie eine Saite oder einen Ton: Das Fenster
zeigt die Note (A2, E4...), eine Nadel, die nach links ausschlägt, wenn Sie zu
tief sind, und nach rechts, wenn Sie zu hoch sind, dazu die Cent und Hertz.
Innerhalb von 3 Cent wird es grün. Es hört die tiefe H-Saite eines fünfsaitigen
Basses und reicht bis etwa 1,5 kHz hinauf.

Ein Fußschalter kann es öffnen und schließen: Unter **Pedale...** gibt es
**Stimmgerät an / aus**, angelernt wie jedes andere Pedal. Am eigenen Controller
eines Audioeingangs gedrückt, stimmt es diesen Eingang; irgendwo sonst gedrückt,
den ersten Audioeingang.

**Beim Stimmen stummschalten** (an, solange Sie das Häkchen nicht wegnehmen)
sorgt dafür, dass das Publikum Sie nicht stimmen hört: Solange das Fenster offen
ist, bekommt der Sound des Eingangs nichts -- ein Hall oder Delay klingt noch
aus --, und das Schließen des Fensters bringt ihn sofort zurück. Das Stimmgerät
hört nur zu, solange sein Fenster offen ist.

## Sounds

Die mittlere Spalte sind die 128 Sounds, nummeriert wie die Programmwechsel Ihres
Keyboards (000-127), und dieselben Nummern stehen überall, wo StageRig einen
Sound nennt. Einer in **Fettschrift mit einer Anzahl von Instrumenten** hat
etwas in sich: Die Zahl ist grün, wenn der Sound geladen ist, orange, solange
eines seiner Plugins lädt, und grau, wenn er nicht geladen ist. Beim Sound eines
Audioeingangs steht *direkt durch* oder wie viele Effekte er hat.

- **Klicken** Sie auf einen Sound, um ihn zum aktuellen zu machen und zu
  bearbeiten.
- **Benennen** Sie ihn im Feld unter der Liste. Die Namen erscheinen in der Liste
  und machen eine Setlist aus der Entfernung lesbar.
- **Kopieren** / **Einfügen** verdoppelt einen ganzen Sound samt dem Zustand der
  Plugins auf eine andere Nummer. So machen Sie am schnellsten eine Variante
  eines Sounds.
- **Platz...** setzt den Sound auf eine andere Nummer, um einen Satz Sounds zu
  ordnen. Wählen Sie die Nummer: Eine leere nimmt ihn auf, und ein dort schon
  vorhandener Sound tauscht mit ihm den Platz. Die Songs und ihre Teile gehen
  mit, sodass jeder Song weiterhin spielt, was er spielte, und das Keyboard
  bleibt auf dem Sound. Ein Programmwechsel von einem Keyboard oder einer
  Noten-App wählt nach Nummer; senden Sie also die neue Nummer, um ihn dort zu
  erreichen. Das Verschieben lädt beide Sounds neu, wie sie gespeichert sind:
  Ein Pegel, der nur für den aktiven Teil geändert wurde, geht auf den des
  Sounds selbst zurück.
- **Leeren** leert einen Sound und fragt vorher nach. **Einfügen** fragt nicht: Es
  ersetzt, was unter dieser Nummer war.

Jeder Sound, in dem etwas ist, wird beim Start geladen und bleibt geladen, sodass
Programmwechsel sofort greifen. Das kostet Speicher: Jedes Plugin ist eine volle
Kopie, außer es ist ein geteiltes Instrument (siehe *Ein Plugin, viele Sounds*).
Wird es im Computer eng -- weniger als etwa 1,5 GB übrig --, lädt StageRig nicht
weiter und sagt das; was geladen ist, bleibt, und der Rest lädt, wenn Sie ihn
wählen.

**Optionen ▸ Eingänge ▸ Speicher freigeben**
(zunächst aus) ist für einen Computer, in den nicht das ganze Set passt. Ein
Sound lädt dann, wenn Sie ihn wählen, was so lange dauert, wie seine Plugins
brauchen (bei Kontakt mehrere Sekunden), und wird entladen, sobald Sie zu einem
anderen wechseln.

**Optionen ▸ Eingänge ▸ Gehaltene Noten beim Programmwechsel ausklingen lassen**
(zunächst an) bedeutet, dass ein Programmwechsel das, was Sie gerade halten, dem
vorigen Sound lässt: Noch gedrückte Tasten und das Haltepedal klingen dort
weiter und folgen den Rädern und Pedalen, bis Sie loslassen. Neue Noten gehen ab
dem Moment des Wechsels an den neuen Sound. Schalten Sie es aus, wenn Sie beim
Wechsel einen sauberen Schnitt wollen -- bei perkussiven Sounds oder einem
Wechsel, der genau auf den Schlag kommen soll.

**Ausklang** (in der Symbolleiste) ist, wie lange der bisherige Sound danach noch
weiterklingt -- nach dem Loslassen, wenn die Option an ist, nach dem Wechsel,
wenn sie aus ist.

### Einen Sound suchen

**+ Instrument hinzufügen... ▸ Sound suchen...** durchsucht alle Sounds auf diesem
Computer auf einmal: die fertigen Sounds, die Sample-Instrumente, die eigenen
eingebauten Programme jedes Plugins und die Sounds, die Ihre Plugins in Dateien
haben -- die Patches von Surge XT und OB-Xf, die Presets von Odin 2, jede Stimme
der DX7-Cartridges von Dexed, die Bänke von WJ-8000, VST3-Presets, die
NKS-Sounds der Hersteller und die, die Sie unter **Presets...** eines
Instruments behalten haben. Tippen Sie Wörter aus dem Namen eines Sounds, ein
Plugin, seinen Hersteller, eine Sample-Bibliothek oder eine Art von Sound, in
beliebiger Reihenfolge: *warm pad*, *dx7 bass*, *surge keys*, *zynaddsubfx
strings*, *black and blue*. Jedes Wort muss irgendwo vorkommen: im Namen des
Sounds, in seinem Plugin oder Hersteller, seiner Art, der Bibliothek oder dem
Paket, in dem er ist, oder in den Gruppen und Tags des Herstellers; die, deren
Namen mit Ihren Wörtern beginnen, kommen zuerst, und fertige Sounds vor den
übrigen. Das erste Menü neben dem Feld beschränkt die Suche auf die Sounds eines
Plugins oder nur auf die fertigen Sounds oder nur auf die Sample-Instrumente,
jeweils mit ihrer Anzahl; das zweite beschränkt sie auf eine Art (Bass,
Pads...).

Die Eingabetaste, ein Doppelklick oder **Zu diesem Sound hinzufügen** setzt den
gewählten in den Sound, den Sie bearbeiten: einen fertigen Sound so, wie ihn
**Fertiger Sound** öffnet, alles andere als neues Instrument, das ihn spielt; es
lädt und übernimmt dann den Sound. Ein leerer Sound bekommt auch seinen Namen.
Das Fenster bleibt offen, sodass Sie danach einen Layer hinzufügen können; mit
seinem X nehmen Sie einen wieder heraus.

**Favoriten.** Jeder fertige Sound, auch Ihre eigenen in *My sounds*, hat am Ende
seiner Zeile einen Stern. Klicken Sie darauf oder drücken Sie **Strg+D** auf der
gewählten Zeile, um diesen Sound zum Favoriten zu machen; noch einmal, um ihn
wieder herauszunehmen. **Favoriten**, oben rechts, zeigt nur diese, und eine
Eingabe sucht dann nur in ihnen. Sie stehen auch an erster Stelle unter
**+ Instrument hinzufügen... ▸ Fertiger Sound**, in einem eigenen Menü
**Favoriten**. Die eigenen Presets eines Plugins haben ihre Sterne stattdessen
unter **Presets...** (siehe *Die eigenen Presets eines Plugins*). Ein Stern
gehört zur Datei des Sounds: Benennen Sie die Datei um oder verschieben Sie sie,
ist er verloren.

Die Liste füllt sich, während sie sucht: was schnell zu lesen ist, sofort, die
Dateien der Plugins einen Moment später. Manche Sounds kennt nur das laufende
Plugin: seine eingebauten Programme und die Sounds, die ein CLAP-Plugin selbst
auflistet (der übliche Weg, auf dem ein CLAP seinem Host sagt, wo seine Sounds
sind: Surge XT nennt fast 3.000). Deshalb startet StageRig jedes Plugin einmal,
für sich allein im Hintergrund, um es zu fragen: von selbst, eine halbe Minute
nach dem Start und immer, wenn ein Plugin installiert oder aktualisiert wird;
solange das Rig seine Sounds lädt, wartet es. Windows-Plugins kommen zuletzt,
weil jedes Wine startet und länger braucht. Die Antworten werden in
*Program names.json* neben den Einstellungen aufbewahrt, sodass Sound suchen sie
sofort hat; öffnen Sie es, während noch Plugins gelesen werden, sagt die Zeile
unter der Liste, welches gerade dran ist, und seine Sounds kommen hinzu, sobald
es fertig ist. Die Sounds eines CLAP-Plugins stehen auch unter seinem
**Presets...**. Plugin-Sounds sind nicht wie fertige Sounds auf eine gemeinsame
Lautheit gebracht: Klicken Sie auf **Abgleich** neben dem Pegel des Instruments,
sobald es da ist, und spielen Sie ein paar Sekunden.

Nicht jeder Sound ist aufgeführt. Manche Plugins geben StageRig keine
Möglichkeit, ihre Sounds zu sehen: Die Instrumente von Kontakt und die Presets
von Serum 2 zum Beispiel erscheinen nur im eigenen Fenster des Plugins. Fügen
Sie das Plugin als Instrument hinzu und wählen Sie den Sound dort; der Sound,
den Sie bearbeiten, behält ihn.

### Ein Plugin suchen, und Lieblings-Plugins

Sind viele Plugins installiert, werden die Menüs nach Hersteller lang.
**+ Effekt hinzufügen... ▸ Effekt suchen...** listet alle Effekt-Plugins auf
diesem Computer in einem Fenster auf: Tippen Sie, und die Liste schrumpft auf
die, bei denen jedes getippte Wort in Name, Hersteller, Format oder Art vorkommt
(„reverb“, „calf comp“, „valhalla“), egal im Menü welches Herstellers sie
stehen. Auf und Ab gehen durch die Liste; die Eingabetaste oder ein Doppelklick
fügt den gewählten Effekt dort hinzu, wo das Fenster geöffnet wurde, und das
Fenster bleibt für den nächsten offen. **+ Instrument hinzufügen... ▸
Instrument-Plugin ▸ Plugin suchen...** tut dasselbe für Instrumente.

Jede Zeile hat am Ende einen Stern. Ein Klick darauf oder Strg+D auf der
gewählten Zeile macht dieses Plugin zum Favoriten; dasselbe noch einmal nimmt
den Stern wieder weg. Favoriten stehen in den Menüs zuerst, unter **Favoriten**
über den Herstellern, bei Instrumenten, Effekten und MIDI-Effekten
gleichermaßen, sodass die wenigen, die Sie am meisten benutzen, einen Klick
entfernt sind. Die Schaltfläche **Favoriten** des Fensters zeigt nur diese. Ein
Stern gilt für das Plugin in einem Format: Geben Sie dem VST3 von Surge XT einen
Stern, bleibt sein CLAP, wo es war.

**Plugins für andere Musiker bewerten.** **Bewerten...** in diesem Fenster (oder
ein Rechtsklick auf eine Zeile) und **Bewerten...** im Fenster **Plugins** für
das dort ausgewählte Plugin bewerten ein Plugin von 1 bis 5. Die Spalte
**Bewertung** im Fenster Plugins zeigt den Durchschnitt jedes Plugins, wie viele
es bewertet haben und Ihre eigene Bewertung; ein Klick auf ihre Überschrift
setzt die bestbewerteten nach oben. Bewertungen werden über die
StageRig-Bibliothek geteilt, zusammen mit denen aus VST Environment, eine je
Computer und ohne Ihren Namen; auf demselben Weg nehmen Sie Ihre zurück. Wie
Musiker ein Plugin bewerten, steht hier in seiner Zeile (*bewertet mit 4.3/5*)
und hinter seinem Namen in den Menüs zum Hinzufügen; ein langes Menü zum
Hinzufügen nennt außerdem weit oben bis zu acht der bestbewerteten, unter **Von
Musikern am besten bewertet** (3,5 oder besser, wobei zählt, wie viele sie
bewertet haben). **Bestbewertet**, neben dem Suchfeld, setzt die bestbewerteten
nach oben: Ein von vielen gut bewertetes Plugin kommt vor einem, das einmal
bewertet wurde, und eines, das niemand bewertet hat, steht in der Mitte, über
denen, die viele schlecht fanden. Die Bewertungen gehören zur Suche nach Updates
(Optionen ▸ StageRig): Die Bibliothek nimmt sie nur von Computern an, von denen
sie schon gehört hat, und StageRig holt die Bewertungen aller alle paar Stunden,
solange die Suche nach Updates an ist.

### Fertige Sounds

Ein fertiger Sound ist ein ganzer Sound in einer Datei: seine Instrumente, ihre
Splits, Layer und Pegel, seine Effekte, seine Reglerzuordnungen. **+ Instrument
hinzufügen... ▸ Fertiger Sound** listet die auf diesem Computer nach Art auf
(Klaviere und Tasten, Streicher, Orgeln...), jeden mit dem, was ihn erzeugt, in
Klammern: das Plugin, *Warm Pad (Surge XT)*, oder *gesampelt* bei
Sample-Instrumenten. Klaviere und Tasten, die längste Art, ist nach Instrument
geordnet (Akustische Klaviere, E-Pianos, Clavinets und Cembali), und ein Sound,
den es in mehreren Varianten gibt, hat sie in einem Menü unter seinem Namen. Ein Sound mit einem eigens für ihn
gemachten Reglerfeld (die modellierten Klaviere, das Rhodes, die
Zugriegelorgeln) trägt rechts den Vermerk *Drehregler*, und **Mit
Bildschirm-Reglern**, ganz oben, listet nur diese. Wählen Sie einen, und er wird zu dem Sound, auf dem Sie
sind, und gibt ihm seinen Namen. Von da an ist es ein gewöhnlicher Sound: Ändern
Sie, was Sie wollen.

Hat der Sound, auf dem Sie sind, schon Instrumente, fragt StageRig, was Sie
wollen:

- **Dazunehmen** fügt die Instrumente des fertigen Sounds zu den vorhandenen
  hinzu, jedes in einer eigenen Zeile, mit ihren eigenen Effekten,
  Reglerzuordnungen und Aktionen. So schichten Sie Layer: Öffnen Sie denselben
  fertigen Sound zweimal und stellen Sie die Transponierung einer Zeile auf -12,
  für Oktaven, oder legen Sie ein Pad unter ein Klavier, und gleichen Sie dann
  die Pegel der Zeilen ab. Der Sound behält seinen Namen und seine Effekte auf
  dem ganzen Sound; die Effekte, die der fertige Sound auf seinem ganzen Sound
  hat, bleiben weg (sie würden auch Ihren verändern), und die Statuszeile sagt
  das.
- **Ersetzen** setzt den fertigen Sound an seine Stelle: Die bisherigen
  Instrumente, Effekte und Zuordnungen gehen verloren. Das lässt sich nicht
  rückgängig machen.

[StageRig Sounds](#kostenlose-sample-instrumente) bringt 88 mit, aus seinen
Instrumenten gemacht und alle auf eine gemeinsame Lautheit gebracht, sodass der
Pegel beim Wechsel vom einen zum nächsten nicht springt -- *Concert Grand*,
*String Section* (Violinen, Bratschen, Celli und Bässe über die Tastatur
verteilt), *Rhodes with Bass Split*, *Brass Section*, *Church Organ*. Einige
verwenden Instrumente aus zwei Paketen; bis beide installiert sind, sagt das
Menü, was der Sound braucht.

**Diesen Sound als fertigen Sound speichern...** (im selben Menü) behält den
Sound, auf dem Sie sind, als einen Ihrer eigenen, in `My sounds` neben den
Einstellungen; von da an steht er unter seiner Art. **Sound-Datei öffnen...**
öffnet einen von irgendwoher -- etwa einen Sound, den Ihnen jemand anderes
gegeben hat.

Ein Sound behält die Einstellungen jedes Plugins, wie sie beim Speichern waren,
und spielt daher nur dort, wo seine Plugins installiert sind. Öffnen Sie einen,
dem etwas fehlt, sagt StageRig, was: Ein Instrument bleibt erhalten und spielt,
sobald sein Plugin installiert ist; ein Effekt wird weggelassen. Ein Sound, der
mit einem Plugin gemacht ist, das Sie nicht haben (das Kontakt-Instrument von
jemand anderem), lässt sich ohne dieses nicht zum Spielen bringen. Der Hall in
den fertigen Sounds von StageRig Sounds kommt von Dragonfly, und von Calf, wo ein
Linux kein Dragonfly hat (Fedora): Das Paket `stagerig-sounds` bringt sie mit.

Fehlt etwas und ist es eines der kostenlosen Plugins, die die Distributionen als
Paket haben, hat die Meldung eine Schaltfläche **Installieren**: Das System
fragt nach Ihrem Passwort, StageRig installiert das Paket, sucht selbst nach dem
neuen Plugin und öffnet den Sound noch einmal, vollständig. Bei einem Plugin,
das es für Ihr Linux nicht als Paket gibt (Surge XT unter Debian, OB-Xf überall
außer unter Arch), werden Sie auf die Seite des Herstellers verwiesen; ein
kostenpflichtiges Plugin (das Kontakt-Instrument von jemandem) fehlt einfach.

#### Die Community-Bibliothek

**+ Instrument hinzufügen... ▸ Fertiger Sound ▸ Community-Bibliothek...** öffnet
die Sounds, die andere Musiker geteilt haben -- unter
<https://stagerig.org/library> in einem Browser oder in diesem Fenster. Jeder
sagt, womit er spielt, und zeigt, was diesem Computer fehlt, bevor Sie ihn
holen. Nah genug zählt: Ein Sample-Instrument, das der Sound nennt und das
dieser Computer unter einem anderen Namen hat -- ein Salamander-Flügel, wenn der
Accurate-Salamander Grand Piano aus dem Sounds-Paket hier ist --, spielt an
seiner Stelle, und die Statuszeile sagt es; und ein Plugin, das der Sound mit
einem Pfad auf dem Computer nennt, auf dem er gemacht wurde, wird an seinem
Namen gefunden. Ein Plugin, das der Sound in einer Version hat und dieser
Computer in einer anderen -- ein Sound, der mit dem VST3 von Dexed gemacht ist
und hier von dessen LV2 gespielt wird --, spielt denselben Sound; er wird
übertragen, wenn das Plugin ihn in jeder Version auf dieselbe Weise speichert,
was die mit JUCE gemachten tun (Surge XT, Dexed, Vital und viele mehr); eines,
das es nicht tut, behält seinen eigenen Standardklang, und die Statuszeile sagt
es.

Effektsätze werden in derselben Bibliothek geteilt: siehe
[Fertige Effekte](#fertige-effekte-ein-satz-effekte-behalten-wie-er-eingestellt-war).
Ist hier nichts nah genug, öffnet sich der Sound trotzdem und fragt: Wählen Sie
für jedes genannte Instrument, das diesem Computer fehlt, eines Ihrer eigenen
zum Spielen -- zuerst Ihre Sample-Instrumente derselben Art, dann alle
Instrument-Plugins -- oder lassen Sie es weg; Pegel, Bereiche und Effekte des
Sounds bleiben, wie sie waren. Lassen Sie **Diese Auswahl merken** angekreuzt,
und die Zuordnung wird behalten (`Stand-ins.json` neben den Einstellungen): Der
nächste Sound, der dasselbe Instrument nennt, öffnet sich mit Ihrer Wahl, ohne
zu fragen, und die Bibliothek zeigt ihn als spielbar. Ein Plugin wird an dem
erkannt, was es überall kennzeichnet, wo es installiert ist -- der Klassen-ID
eines VST3, der ID eines CLAP, der Adresse eines LV2 --, sodass ein Sound es
unter jedem Dateinamen findet, ob von Windows überbrückt oder nicht. **In
<sound> verwenden** setzt ihn in den Sound, auf dem Sie waren (und behält ihn
unter Fertiger Sound, in `My sounds/
Community`); **Für später behalten** behält ihn nur. **Benötigtes installieren**
tut für seine fehlenden kostenlosen Plugins dasselbe wie oben; ein mit einem
Windows-Plugin gemachter Sound sagt das, und die Schaltfläche führt stattdessen
zu VST Environment (siehe *Windows-Plugins*).

**Notizen zu einem Sound.** Wählen Sie in der Bibliothek einen Sound, und rechts
erscheint, was Musiker über ihn geschrieben haben: wie er sich spielt, wozu er
passt, was man aufdrehen sollte. Lesen kann sie jeder. Wenn Sie angemeldet sind,
tippen Sie eine Zeile in das Feld darunter und drücken Sie **Senden**; eine
Notiz hat höchstens 500 Zeichen und erscheint mit Ihrem Vornamen. Wer den Sound
geteilt hat, kann auf jede Notiz einmal **Antworten** -- es ist keine
Unterhaltung, nur ein Wort zurück. **Entfernen** nimmt eine Ihrer Notizen
zurück, und **Melden** weist die Betreuer der Bibliothek auf eine hin, die dort
nicht stehen sollte. Für Gespräche über alles andere -- Wünsche, Hilfe, Ihre
eigenen Setups -- verweist die Webseite der Bibliothek auf die Diskussionen von
StageRig.

**Sample-Bibliotheken, die ein Sound braucht.** Ein mit einem Sample-Instrument
gemachter Sound enthält dessen Einstellungen, niemals seine Aufnahmen: Sie
brauchen dieselbe Sample-Bibliothek auf Ihrem Computer. Die Bibliothek sagt,
welche -- *Felt Piano (from the library "Quiet Felt": not installed)* --, und
wenn beim Teilen deren Webseite angegeben wurde, öffnet **Beim Hersteller
holen...** diese. Laden Sie die Bibliothek dort herunter, dann **Optionen ▸
Sounds und Plugins ▸ Zip-Datei hinzufügen...** (oder **Ordner hinzufügen...**),
und der Sound findet sein Instrument: an seinem Namen, und wenn zwei Ihrer
Bibliotheken ein gleichnamiges Instrument haben, das in der Bibliothek, mit der
der Sound gemacht wurde. Nichts muss an einem bestimmten Ort liegen. Ein
Instrument aus StageRig Sounds wird genauso gefunden und kommt mit **Sounds und
Plugins herunterladen...**. Ist die Bibliothek nicht hier, Sie haben aber ein
ähnliches Instrument, sagt die Zeile, welches stattdessen spielen wird.

Das Rig ist oft offline. Stöbern Sie zu Hause am Telefon oder Laptop in der
Bibliothek, laden Sie die Sound-Datei herunter, bringen Sie sie mit und öffnen
Sie sie mit **Sound-Datei öffnen...**; oder holen Sie sie auf dem Rig, solange
es online ist, und sie bleibt unter Fertiger Sound, wenn es das nicht mehr ist.

Um einen eigenen Sound zu teilen: **Zum Teilen anmelden...** -- mit Ihrem
Google-Konto, in Ihrem Browser, oder mit einem sechsstelligen Code, den Ihnen
die Bibliothek per E-Mail schickt und für den Sie kein Konto brauchen (zum
Stöbern müssen Sie sich gar nicht anmelden) --, dann **Diesen Sound teilen...**
oder **Sound-Datei teilen...**. Geben Sie ihm einen Namen, eine Art und einen
Satz und kreuzen Sie das Kästchen an: Alles in der Bibliothek wird allen
gegeben, gemeinfrei (CC0), sodass jeder es benutzen, ändern und weitergeben
kann. Ihr Vorname (und ein Anfangsbuchstabe, wenn Sie sich mit einem
zugeschickten Code angemeldet haben) geht mit, sonst nichts. Die Einstellungen
seiner Plugins gehen mit; die Plugins selbst nicht, teilen Sie also nach
Möglichkeit Sounds, die mit kostenlosen Plugins gemacht sind. Die Controller,
die Sie ihm angelernt haben, bleiben bei Ihnen, alle außer dem Rad und den
Pedalen, weil das Keyboard anderer Musiker andere hat. Dasselbe gilt für ein
Sample-Instrument: Seine Aufnahmen bleiben auf Ihrem Computer, und nur der Sound
wird geteilt. Kommt es aus einer eigenen Bibliothek und nicht aus StageRig
Sounds, nennt das Formular die Bibliothek und fragt, **Wo man sie bekommt**:
Geben Sie ihre Webseite an, und wem sie fehlt, wird dorthin geschickt. (Deshalb
lässt sich auch ein Sound teilen, der mit einer Bibliothek gemacht ist, die Sie
nicht weitergeben dürfen, etwa einer von Pianobook: Nichts von der Bibliothek
verlässt Ihren Computer.) **Melden...** weist die Betreuer der Bibliothek auf
einen Sound hin, der dort nicht sein sollte; dafür müssen Sie sich anmelden, wie
zum Teilen. Das Suchfeld des Fensters sucht in Namen, Arten, Plugins und danach,
wer einen Sound geteilt hat, das Feld daneben grenzt auf eine Art ein, und
**Aktualisieren** fragt die Bibliothek noch einmal. Sind Sie angemeldet, steht
auf der Anmelde-Schaltfläche **Abmelden**. Sterne werden auf der Webseite der
Bibliothek vergeben.

Bei einem Sound, den Sie geteilt haben, steht *von Ihnen geteilt*. Wählen Sie ihn
aus, während Sie angemeldet sind, und zwei Schaltflächen treten an die Stelle
von Melden: **Durch diesen Sound ersetzen...** setzt den Sound, auf dem Sie
sind, an seine Stelle, für alle, und behält seine Sterne und Downloads (das
Formular bietet seinen Namen, seine Art und seinen Satz an, zum Behalten oder
Ändern), und **Entfernen...** nimmt ihn aus der Bibliothek. Wer ihn schon geholt
hat, behält in beiden Fällen seine Kopie. Dasselbe geht unter
<https://stagerig.org/library>: **Bearbeiten** bei Ihrem Sound ändert seine
Texte oder ersetzt seine Datei durch eine, die Sie gespeichert haben.

### Sounds gruppieren

Jeder Sound kann eine Gruppe haben: **Orgeln**, **Streicher**, **Blechbläser**,
was zu Ihrer Show passt. Tippen Sie sie in das Feld unter dem Soundnamen, oder
drücken Sie die kleine Schaltfläche daneben, um eine Gruppe zu wählen, die auf
diesem Eingang schon benutzt wird.

Eine Gruppe ist ein Etikett, kein Ordner: Die Nummer eines Sounds steht fest, denn
sie ist es, was Ihr Keyboard sendet; Gruppieren verschiebt also nie etwas und
nummeriert nie etwas um. Es macht 128 Sounds auffindbar: Der Tab Sounds auf dem
Tablet zeigt eine Reihe von Gruppen-Schaltflächen zum Filtern, und die gedruckte
Liste druckt jede Gruppe als eigenen Abschnitt. Gruppen gehören zu einem
Eingang, sodass beide Keyboards ihre eigenen „Keys“ haben können. Sounds ohne
Gruppe werden nie versteckt: Das Tablet führt sie unter **Ohne Gruppe** auf, die
gedruckte Liste unter *Andere*.

## Instrumente in einem Sound

Jedes Instrument ist eine Spur des Sounds (in der Sprache der Plugin-Hosts ein
Slot), und die Noten durchlaufen sie in dieser Reihenfolge:

```
die Noten des Instruments -> [ MIDI-Kette ] -> der Klang -> [ Effekte ] -> Pegel, Panorama
```

- **Der Klang** ist ein Instrument-Plugin; ein MIDI-Gerät -- ein Hardware-Synth
  oder -Modul, ein Lichtsteuergerät --, gespielt über einen MIDI-Port (siehe
  *MIDI-Geräte*); der eingebaute **General-MIDI-Player**; **der Sound eines
  anderen Keyboards**, der die Noten an einen namentlich gewählten Sound jenes
  Eingangs weitergibt oder an das, was er gerade spielt; oder ein **geteiltes
  Instrument**, ein Plugin, das einmal geladen und von vielen Sounds gespielt
  wird, von jedem auf einem eigenen Kanal (siehe *Ein Plugin, viele Sounds*
  weiter unten).
- **Die MIDI-Kette** bearbeitet die Noten, bevor der Klang sie hört: MIDI-Effekte
  (ein Arpeggiator, ein Akkordgenerator) und MIDI-Geräte, die mitspielen sollen.
  Siehe *Die MIDI-Kette eines Instruments* weiter unten.
- **Die Effekte** bearbeiten den Klang -- siehe *Effekte*.

Die eigenen Regler des Instruments kommen zuerst: Tasten- und Velocity-Bereich,
Transponierung, Kurve und Kanäle entscheiden, welche Noten überhaupt
hineinkommen. Von links nach rechts:

| Regler | Was er tut |
|---|---|
| **Kästchen** | Schaltet das Instrument ein. Aus heißt stumm, aber es bleibt geladen. |
| **Symbol** | Das eigene Symbol des Plugins, wo es eines hat, sonst ein farbiges Schild mit seinen Anfangsbuchstaben. |
| **Name** | Name und Format des Plugins und der Sound, den es mit **Presets...** bekommen hat (`Super 8: Moon Harp`). Rot heißt, dass es nicht geladen werden konnte; zeigen Sie mit der Maus darauf, um den Grund zu sehen. |
| **Presets...** | Die Sounds des Plugins, von überall, wo StageRig sie finden kann, zum Ausprobieren beim Spielen und um einen in diesem Sound zu behalten (siehe *Die eigenen Presets eines Plugins* weiter unten). Nur bei Plugins. |
| **Physische Regler** | Was die acht Drehregler des Keyboards an diesem Plugin drehen, als die acht Drehregler gezeigt, und wie seine Tasten leuchten. Gleich auf jedem Keyboard und in jedem Sound mit dem Plugin (siehe *Keyboards: Drehregler, Tasten, Displays und Lichter*). Nur bei Plugins. |
| **Fenster** | Öffnet das eigene Fenster des Plugins. Zeigt stattdessen **Neu laden**, wenn das Plugin abgestürzt ist und aus blieb (siehe *Wenn auf der Bühne etwas ausfällt*); ein MIDI-Gerät hat hier **Gerät...**, der General-MIDI-Player **Presets...**. |
| **X** | Entfernt das Instrument und fragt vorher nach. |
| **PEGEL** | Pegel dieses Instruments, nach seinen Effekten, von -60 bis +12 dB. Doppelklick für 0 dB. Ein MIDI-Gerät zeigt ihn (mit **PAN**, **ZU AUSGANG** und seinen Effekten) erst, wenn sein Klang über Eingänge des Interface zurückkommt (siehe *MIDI-Geräte*). |
| **Abgleich** | Neben dem Pegel: bringt dieses Instrument auf dieselbe Lautheit wie Ihre anderen Sounds. Klicken Sie darauf und spielen Sie wie in einem Song; nach etwa fünf Sekunden Klang wird es lauter oder leiser gestellt, um bis zu 30 dB, und der Pegel bleibt auf 0, damit Sie ihn nach Geschmack einstellen können. Leuchtet, sobald es abgeglichen ist: Klicken Sie noch einmal, um es neu abzugleichen oder zurückzustellen, wie es kam. Ein Sample-Instrument wird von selbst abgeglichen, anhand seiner Dateien, einen Moment nachdem Sie es hinzugefügt haben. Sounds, die vor dieser Funktion gespeichert wurden, bleiben, wie sie sind. |
| **PAN** | Position im Stereobild, *Mitte*, `L 40`, `R 25`. Doppelklick für die Mitte. |
| **TRANSP.** | Verschiebt die eingehenden Noten dieses Instruments in Halbtönen, bis zu drei Oktaven in beide Richtungen; `+12 st` ist eine Oktave höher. (Die **Transponierung** eines Songs ist etwas anderes: Sie verschiebt alle Keyboards für diese Nummer. Siehe *Einen Song anlegen*.) |
| **VON KANAL** | Von welchen MIDI-Kanälen dieses Instrument Noten nimmt: normalerweise *Alle Kanäle*, oder eine beliebige Auswahl davon: Der erste Kanal, den Sie wählen, bedeutet diesen allein, jede weitere Wahl fügt einen hinzu oder nimmt einen weg, und nehmen Sie beim letzten das Häkchen weg, gelten wieder alle. Steht der Eingang auf *Alle Kanäle*, kann ein Sound jedem Kanal eigene Instrumente geben -- siehe *Nach Kanal verteilen* weiter unten. |
| **ZU KANAL** | Auf welchem Kanal das Instrument selbst ist: normalerweise *Gleicher Kanal* wie der, auf dem die Noten hereinkamen. Stellen Sie einen für einen Hardware-Synth ein oder für ein multitimbrales Plugin wie Kontakt mit einem Sound je Kanal. Ein geteiltes Instrument ist immer auf einem eigenen Kanal. |
| **ZU AUSGANG** | Erscheint, wenn das Setup mehr als einen Ausgang hat. Auf welchem Ausgang das Instrument spielt: normalerweise *Der des Keyboards*, oder ein eigener -- das Klavier auf 1-2 und die Orgel auf 3-4 von einem Keyboard, sodass sie am Mischpult ausbalanciert werden. Auf einem eigenen Ausgang geht es direkt nach seinen eigenen Effekten, Pegel und Panorama dorthin: Die Effekte des Sounds und die Eingangseffekte des Keyboards liegen nicht darauf, die geteilten Effekte erreicht es aber weiterhin. |
| **TASTENBEREICH** | Zwei Anfasser: die tiefste und die höchste Taste, die dieses Instrument erreichen. Die Beschriftung nennt den Bereich. |
| **VELOCITY** | Zwei Anfasser: der leiseste und der lauteste Anschlag, der dieses Instrument erreicht. |
| **VELOCITY-KURVE** | Formt um, wie kräftig Ihr Spiel dem Plugin erscheint, von *100 % weicher* über *linear* bis *+100 % lauter*. **Zeichnen...** daneben zeichnet die Kurve Punkt für Punkt (siehe unten); der Balken biegt dann diese Zeichnung, für ein schnelles Weicher oder Härter, und in seiner Mitte steht *gezeichnete Kurve* statt *linear*. |

### Die eigenen Presets eines Plugins

**Presets...** an einem Instrument listet alle Presets auf, die StageRig für dieses
Plugin finden kann, an einem Ort, egal wer sie gemacht hat:

- **Von Ihnen behalten** -- Presets, die Sie mit **Aktuelles Preset behalten...**
  hinzugefügt haben (siehe unten).
- **Die eigenen Presets des Plugins** -- die Liste, die ein Plugin seinem Host
  gibt, wo es eine richtige hat (die Presets von LV2-Plugins, viele Synths).
- **VST3-Presets** -- die Standard-Presetdateien, die der Hersteller eines Plugins
  installiert (`VST3 Presets/<maker>/<plugin>`, unter Linux und in den
  Wine-Präfixen).
- **Die Patch-Dateien des Herstellers** -- bei Surge XT die Werks-Patches und die
  von Dritten und die, die Sie in seinem eigenen Fenster gespeichert haben
  (`Surge XT/Patches` unter Dokumente), so gruppiert wie beim Hersteller; seine
  CLAP-Version listet sie ebenfalls auf.
- **DX7-Cartridges** -- für Dexed (siehe unten).
- **DW-8000-Bänke** -- für WJ-8000 (siehe unten).
- **Die NKS-Presets des Herstellers** -- für die Plugins von Native Instruments
  und die vielen mit dem Etikett *NKS ready* (Super 8, Spitfire, SWAM von Audio
  Modeling und mehr), mit ihren Bänken und Arten. StageRig findet diese von
  selbst, etwa eine Minute nach dem Start.

Auch ein Plugin, dem sein Hersteller keine NKS-Presets mitgegeben hat, kann eine
Bibliothek haben, die jemand anderes gemacht hat: Musiker teilen sie kostenlos
in der *NKS User Library* auf der Community-Seite von Native Instruments, und
manche werden verkauft. Laden Sie eine herunter, entpacken Sie sie in den Ordner
`Sounds` neben den Einstellungen (in einen Ordner mit beliebigem Namen) und
starten Sie StageRig neu: Ihre Presets werden aufgelistet wie die des
Herstellers. Das Plugin selbst brauchen Sie. Diese Bibliotheken sind für die
VST3-Version eines Plugins gemacht; die von Surge XT laden auch in dessen CLAP-
und LV2-Version, ebenso die jedes Plugins, das seine Presets in allen Versionen
auf dieselbe Weise speichert. Wo die andere Version eines Plugins keine
auflistet, nehmen Sie seine VST3-Version.

Ein Plugin mit nur wenigen Presets zeigt sie alle. Eines mit vielen zeigt sie
gruppenweise, so wie sein Hersteller sie gruppiert: eine Bibliothek (ein Kontakt
spielt mehrere), dann ihre Bänke, und eine Bank, die zum Durchlesen zu lang ist,
nach Art (*Piano / Keys*, *Bass*). Klicken Sie auf eine Gruppe, um
hineinzugehen; die Zeile oben (*<  Alle Presets*) führt wieder heraus. Jede
Gruppe sagt, wie viele Presets sie enthält, und die Liste öffnet sich in der
Gruppe des Presets, das gerade spielt.

Tippen Sie, um alle Gruppen auf einmal zu durchsuchen (`pad warm`,
`bass analog`); bei jedem gefundenen Preset steht, in welcher Gruppe es ist.
Klicken Sie auf ein Preset oder gehen Sie mit den Pfeiltasten durch die Liste,
und das Plugin spielt es sofort, sodass Sie Presets beim Spielen ausprobieren
können. Der Sound behält das zuletzt gewählte, und die Zeile des Instruments
zeigt seinen Namen (`Super 8: Moon Harp`). **Das Preset von vorher** oben stellt
zurück, was das Plugin beim Öffnen der Liste hatte.

**Favoriten.** Klicken Sie auf den Stern am Ende der Zeile eines Presets (oder
klicken Sie es rechts an, oder drücken Sie **Strg+D** auf der gewählten Zeile),
um es zum Favoriten zu machen: Sein Stern leuchtet überall, wo Sie ihm wieder
begegnen, in jeder Cartridge, Bank oder jedem Ordner. **Favoriten**, neben dem
Suchfeld, zeigt nur Ihre Favoriten für dieses Plugin, aus allen Gruppen auf
einmal, jeden mit der Angabe, wo er ist; eine Eingabe sucht dann nur in ihnen.
Klicken Sie noch einmal auf den Stern, um einen herauszunehmen. Favoriten werden
als eine Liste je Plugin in den Einstellungen aufbewahrt. Die Soundliste auf dem
Tablet hat dieselben Sterne und eine Schaltfläche **★ Favoriten**: Ein Stern,
den Sie auf einem von beiden antippen, erscheint auch auf dem anderen.

**Aktuelles Preset behalten...** ist für ein Plugin, dessen Presets StageRig nicht
auflisten kann -- die Instrumente von Kontakt zum Beispiel. Wählen Sie es wie
gewohnt im eigenen **Fenster** des Plugins und behalten Sie es dann unter einem
Namen: Von da an steht es in der Liste dieses Plugins, für jeden Sound. Klicken
Sie ein behaltenes Preset rechts an, um es zu entfernen. Behaltene Presets
liegen im Ordner `Sounds` neben den Einstellungen, ein Ordner je Plugin;
kopieren Sie ihn, um sie auf einen anderen Computer mitzunehmen.

**DX7-Cartridges.** Für Dexed listet **Presets...** jede Stimme jeder Cartridge
(`.syx`, je 32 Stimmen) mit Namen auf, in StageRigs eigener Liste, ohne das
Fenster von Dexed zu öffnen. Ihre eigenen Cartridges kommen in den
Cartridge-Ordner von Dexed
(`~/.local/share/DigitalSuburban/Dexed/Cartridges`, oder unter `$XDG_DATA_HOME`,
wenn das gesetzt ist; beim Windows-Dexed
`AppData/Roaming/DigitalSuburban/Dexed/Cartridges` in seinem Wine-Präfix), auf
Wunsch in Unterordnern, und werden aufgelistet, wenn Sie **Presets...** das
nächste Mal öffnen. Wählen Sie eine Stimme, bekommt Dexed diese Cartridge und
Stimme, und der Sound behält sie mitsamt der Cartridge, sodass er auf einem
Computer ohne die Datei genauso spielt.

Einige DX7-Sounds sind auch fertige Sounds, unter **+ Instrument hinzufügen ▸
Fertiger Sound**: ein E-Piano, ein Bass, Blechbläser, Glocken und mehr.

**DW-8000-Bänke.** WJ-8000, ein kostenloser Nachbau des Korg DW-8000, nummeriert
seine 64 Programme (11 bis 88) und gibt ihnen keine Namen; seine eigene Liste
ist unter **Presets...** daher leer. Legen Sie DW-8000-Bankdateien (`.syx`, je
64 Patches) in `~/.local/share/stagerig/DW-8000 banks` (unter `$XDG_DATA_HOME`,
wenn das gesetzt ist), auf Wunsch in Unterordnern, und **Presets...** listet
beim nächsten Öffnen jeden Patch unter **DW-8000-Bänke** nach Bank und Nummer
auf -- *Bank A 11* bis *Bank A 88*; ein leerer Platz heißt *INIT*, und
**INIT-Presets ausblenden** lässt diese weg. Wählen Sie einen Patch, bekommt
WJ-8000 diese ganze Bank anstelle der 64, die es hatte, und spielt diesen Patch;
der Sound behält sie, sodass er auf einem Computer ohne die Datei genauso
spielt.

Ein hier gewähltes Preset ist der ganze Zustand des Plugins, als wäre es in
dessen eigenem Fenster gewählt: Ändern Sie es danach dort, behält der Sound die
Änderung. VST3-Presets laden in die VST3-Version des Plugins; NKS-Presets in
diese und in eine CLAP- oder LV2-Version, die sie auf dieselbe Weise liest (die
von Surge XT tun das).

**Die Drehregler folgen dem Preset.** Ein Plugin, das viele Instrumente enthält --
allen voran Kontakt --, hat keinen festen Satz Regler: Jedes Instrument darin
legt seine eigenen Bedienelemente darauf. Kommt ein Preset aus der Liste des
Herstellers, übernehmen die Drehregler des Keyboards, die Ansicht Bühne und das
Tablet die eigenen Seiten dieses Presets (mit den Namen des Herstellers, in der
Reihenfolge des Herstellers), sodass zwei Sounds mit zwei Kontakt-Instrumenten
jeweils die richtigen Regler haben. Ein Instrument, das im eigenen Fenster des
Plugins gewählt und mit **Behalten...** behalten wurde, hat keine solchen
Seiten: StageRig wählt unter den Parametern, die das Plugin zeigt, und
**Physische Regler** am Instrument ist der Ort, an dem Sie sie anordnen und der
Belegung einen Namen geben (eine je Instrument im Plugin, je Sound gewählt).


**+ Instrument hinzufügen...** fragt, welche Art:

- **Instrument-Plugin** -- Ihre Instrument-Plugins, nach Hersteller gruppiert.
- **MIDI-Gerät (Hardware-Synth, Modul, Licht)** -- die MIDI-Ports der
  angeschlossenen Interfaces. Ist keines angeschlossen, wird das gesagt; stecken
  Sie eines ein und benutzen Sie **Optionen ▸ Eingänge ▸ MIDI-Geräte neu
  suchen**.
- **General-MIDI-Player (eingebaut)** -- die 128 Standardsounds und Drumkits, und
  was seine Soundfont sonst noch hat: GeneralUser GS bringt 133 Variationen mit
  (ein gekoppeltes Cembalo, eine 12-saitige Gitarre, eine Mandoline, ein ganzes
  Orchester, Orgeln, denen egal ist, wie fest Sie spielen...) und 13 Kits.
  **Presets...** am Instrument wählt, was er spielt -- ein Klavier, Streicher,
  eine Variation, aufgeführt unter dem Instrument, das sie variiert, ein Kit auf
  Kanal 10 -- oder lässt es bei *wie die Noten es sagen*; dann wählen
  Soundwechsel in den Noten, wie es die Stimmen einer MIDI-Datei tun (siehe
  *Backing-Tracks*). Ein schneller Sound, für den nichts zu installieren ist.
  **Presets... ▸ Soundfont** wählt die Datei, aus der diese Sounds kommen, nur
  für diesen Player: die übliche des Rigs (**Optionen ▸ Sounds und Plugins ▸
  Soundfont wählen...**), irgendeine andere Soundfont auf dem Computer oder eine
  Datei, die Sie wählen. So kann ein Sound das Klavier von GeneralUser haben und
  ein anderer ein Drumkit aus einer anderen Soundfont. Jede Soundfont,
  die in Gebrauch ist, braucht eigenen Speicher. Öffnen Sie das Setup auf einem Computer,
  dem die Datei fehlt, nimmt der Player die übliche und sagt es.
- **Sample-Instrument (eingebaut)** -- ein aufgenommenes Instrument, etwa ein Ton
  für Ton gesampelter Flügel, das StageRig selbst spielt, ohne dass ein Plugin
  zu installieren ist. Das Menü listet die Sample-Instrumente auf diesem
  Computer nach Art auf -- Klaviere und Tasten, Orgeln, Streicher, Holzbläser,
  Drums und Percussion und so weiter; wählen Sie eines, und es wird hinzugefügt
  und spielt. **Sample-Library hinzufügen** ergänzt solche, die Sie
  heruntergeladen haben, als .zip-Datei oder als Ordner, und **Instrumentdatei
  wählen** nimmt eine einzelne SFZ- oder Decent-Sampler-Datei von irgendwo. Von
  da an ist es ein Plugin wie jedes andere: Seine Bedienelemente sind unter
  **Physische Regler**, ein Pedal lässt sich einem davon zuordnen, das Tablet zeigt
  sie als Schieberegler, und **Presets...** behält eine Einstellung davon unter
  einem Namen. Es liest den Anfang jeder Aufnahme in den Speicher und den Rest
  beim Spielen von der Festplatte; ein Klavier von zwei Gigabyte kostet also nur
  einen kleinen Teil davon und ist in weniger als einer Sekunde bereit. Ein
  Setup merkt sich das Instrument mit seinem Namen: Auf einem anderen Computer
  wird es dort gefunden, wo es installiert ist, und wenn nicht, zeigt seine
  Zeile **Neu laden** in Rot und sagt, wohin es gehört.

  Sample-Instrumente gibt es als SFZ (eine kleine `.sfz`-Datei und ein Ordner mit
  Aufnahmen) oder als Decent-Sampler-Instrumente (eine `.dspreset`-Datei und
  ihre Aufnahmen). Wo Sie sie bekommen, wie Sie sie hinzufügen und wie sie
  sortiert sind, steht unter *Kostenlose Sample-Instrumente*. Bewahren Sie sie
  auf einem schnellen Laufwerk auf (einer SSD).
- **Der Sound eines anderen Keyboards** -- die Noten gehen an einen namentlich
  gewählten Sound jenes Eingangs (*Upper: Big Strings*), der geladen bleibt und
  neben dem spielt, worauf Upper selbst gerade steht; oder an das, **was dieses
  Keyboard gerade spielt**. Ein Layer von einem Keyboard auf dem anderen oder
  die Stimme einer MIDI-Datei. Die Noten kommen auf dem eigenen Kanal jenes
  Keyboards an, wie es seine Tasten täten, wenn der Ausgangskanal der Zeile
  *Gleicher Kanal* ist; wählen Sie dort einen Kanal, und sie kommen stattdessen
  auf diesem an.

**+ Hinzufügen...** unter einem Instrument ergänzt es um:

- **Effekt auf den Klang** -- Hall, EQ, ein Amp: nach dem Instrument.
- **MIDI-Effekt auf die Noten** -- ein Arpeggiator, ein Akkordgenerator: davor.
  Mehrere sind eingebaut, unter **Eingebaut** ganz oben in dieser Liste; es gibt
  nichts zu installieren und nichts zu öffnen: **Arpeggiator** spielt die Noten,
  die Sie halten, einzeln nacheinander, im Tempo des Rigs (Rate, Muster,
  Oktaven, Notenlänge und Latch unter **Einstellungen...**); **Akkord** macht
  aus jeder Note einen Akkord der Art, die Sie wählen; **Skala** verschiebt jede
  Note, die nicht in der Skala liegt, hinunter auf die nächste, die darin liegt,
  sodass eine falsche Note nie falsch ist (die Skalen: Dur, natürlich,
  harmonisch und melodisch Moll, die Modi von dorisch bis lokrisch, lydisch und
  phrygisch dominant, doppelharmonisch Dur und Moll -- die byzantinische und die
  ungarische Skala --, Dur- und Moll-Pentatonik, Blues, Ganzton und die beiden
  verminderten); **Lauf** macht aus jeder Taste einen Skalenlauf, wie ihn
  Streicher spielen: Drücken Sie die Terz, und die Noten steigen von ihr aus die
  Skala hinauf, im Takt, und die letzte bleibt liegen, solange die Taste
  gehalten wird. Auch ein Antippen spielt den ganzen Lauf: Lassen Sie früh los,
  und er kommt trotzdem an, wobei die letzte Note einen Schritt später endet.
  Seine Einstellungen sind Tonart und Skala; **Länge** (eine Quinte, eine
  Oktave, zwei Oktaven oder 3 bis 16 Töne); **Dauert**, wie lange der ganze Lauf
  im Tempo des Songs braucht, von einem Viertelschlag bis zu einem Takt, wobei
  der letzte Ton genau am Ende landet, sodass *eine Oktave in einem Schlag* mit
  zwei Klicks gewählt ist; **Beginnt auf**, der gedrückten Taste oder dem 2.
  bis 7. Ton darüber in der Skala, sodass ein Druck auf C von E aus laufen kann; und
  ob er **aufwärts** oder **abwärts** läuft oder **aufwärts zur Taste** oder
  **abwärts zur Taste** (beginnt darunter oder darüber und landet auf der
  gedrückten Note; **Beginnt auf** spielt dann keine Rolle). **Letzten Ton
  halten, solange die Taste gehalten wird** lässt sich ausschalten. Ein
  gedrückter Akkord wird zu einem Lauf in jeder Stimme, in der Skala
  harmonisiert. **Big Band** macht jede Taste zur Melodie über dem Akkord auf
  dieser Stufe der Tonart, gesetzt wie für einen Saxophonsatz: In C spielt das C
  C6, das D Dm7, das E Em7, das F F6, das G G7, das A Am7, das B Bm7b5 und eine
  Taste zwischen den Stufen einen verminderten Septakkord, sodass auch ein
  chromatischer Durchgangston harmonisiert wird. **Einstellungen... ▸
  Akkorde...** in seiner Zeile legt die Töne jedes der zwölf fest. Schreiben Sie
  einen Akkord als Noten mit ihren Oktaven, wobei die gedrückte Taste in Oktave
  4 liegt, und jede Note landet genau dort, wo Sie sie hinsetzen: *G3 C4 E4 A4*
  setzt das G unter die Taste, *E3 G3 A3 C4* setzt die Taste nach oben und den
  Satz darunter, und eine Lage kann sich über zwei Oktaven oder mehr erstrecken
  (bis zu acht Noten). Bloße Noten steigen von der Taste aus auf (*C E G A*), und
  ein Name tut das auch (*C6*, *Dm7*, *G7*, *Bm7b5*, *C#dim7*, *Cmaj7*, *C6/9*;
  *C6/E* setzt das E darunter). Lassen Sie eine Stufe leer, und diese Taste
  spielt allein. Die Akkorde einer Molltonart sind die ihrer parallelen
  Durtonart, sodass a-Moll auf A Am7 spielt und auf C C6. Skala, Lauf und Big
  Band **folgen der Tonart des Songs**, wenn der Song eine hat (eingestellt mit
  **Bearbeiten...** am Song), sodass eine Kette für alle Songs reicht; wählen
  Sie in der Zeile eine Tonart, bekommt der Effekt stattdessen seine eigene.
  **Humanisieren** gibt Noten, die zu gleichmäßig ankommen -- von einem
  Arpeggiator, einem Akkord, einem Lauf oder einem Keyboard mit harter
  Tastatur --, die Ungleichmäßigkeit eines Menschen zurück: Jede Note kommt ein
  wenig zu spät, jedes Mal um einen anderen Betrag (**Timing**: genau im Takt
  oder eng, entspannt, lässig oder schlampig, bis zu 5, 12, 25 oder 50 ms), und
  ein wenig lauter oder leiser (**Velocity**: wie gespielt oder bis zu 5, 10, 20
  oder 40 in beide Richtungen); das Ende einer Note wandert mit ihrem Anfang,
  sodass die Längen erhalten bleiben. Setzen Sie es hinter den Effekt, dessen
  Noten es auflockern soll. **Phrase** spielt von jeder Taste eine kurze
  MIDI-Datei -- ein Lick, ein Fill, ein Riff, ein Drum-Pattern: **MIDI-Datei
  laden...** unter **Einstellungen...** liest die Noten ein (jede Spur, ab ihrer
  ersten Note), und das Setup behält sie, sodass die Datei wegkann. Die Phrase
  **beginnt auf der gedrückten Taste** -- ihre erste Note wandert auf die Taste,
  und die übrigen folgen -- oder spielt **wie notiert**, wobei die Taste C4
  (oder C3 oder C5) sie unverändert lässt und die anderen sie verschieben, oder
  **fest**, sodass jede Taste sie spielt, wie sie notiert ist (Drums). Sie läuft
  im Tempo des Rigs und mit der Velocity der Taste (eine Taste mit 100 spielt
  die Datei wie aufgenommen). Ein Antippen spielt sie ganz; **Anhalten, wenn die
  Taste losgelassen wird** bricht sie stattdessen ab, und **Wiederholen, solange
  die Taste gehalten wird** spielt sie immer wieder von vorn, bis die Taste
  hochkommt. **Eingebaute Phrasen** unter **Einstellungen...** hat einige
  Dutzend für den Anfang: **Licks** (Triller, Doppelschläge, ein Glissando, ein
  Blues-Lick, ein Bläser-Stab, Bassläufe), **Comping** (Stabs und Rhythmen auf
  einem Akkord, sodass eine Taste einen Shuffle auf dem Septakkord spielt) und
  **Drums** (Rock, Shuffle, Swing, Bossa, Funk, ein Fill), die Drums mit fester
  Tonhöhe und in Wiederholung, solange die Taste gehalten wird. Licks und
  Comping sind in C notiert, sodass C4 sie unverändert spielt und jede andere
  Taste sie verschiebt. Es sind MIDI-Dateien in `share/stagerig/phrases`; legen
  Sie Ihre eigenen in den Ordner, und sie stehen im Menü. **Stimme** lässt das
  Instrument einen Ton von dem spielen, was Sie halten: die oberste Note, die 2.
  von oben, die 3. und so weiter hinunter bis zur 8., oder die tiefste. Siehe
  *Ein Bläsersatz aus einem Akkord* weiter unten. **Lippentriller** lässt es zu
  einer angetippten Taste und zurück binden, wie es die Lippen beim
  Trompetespielen tun; siehe *Lippentriller* weiter unten. **Controller**
  verwandelt einen Controller auf dem Weg zum Instrument in einen anderen:
  **Hört auf** etwa das Modulationsrad, und **Das Instrument bekommt** den
  Controller, mit dem das Instrument sein Vibrato spielt, sodass das Rad den Ton
  beben lässt. **In Ruhe sendet er** und **Ganz oben sendet er** legen die Werte
  an den beiden Enden fest (liegt der erste über dem zweiten, kehrt sich die
  Richtung um). Der Controller, auf den er hört, erreicht das Instrument nicht
  mehr als er selbst; alles andere geht durch. Die modellierten
  Blechbläser-Sounds benutzen ihn: Ihr Modulationsrad ist das Vibrato. Jeder zeigt seine
  Einstellungen in Worten in seiner Zeile.
  **Falls und Shakes** gibt einem Blasinstrument auf dem Pitch-Rad die Falls und
  Shakes eines Bläsers; siehe *Falls und Shakes* weiter unten.
- **Auch an ein MIDI-Gerät senden** -- die Noten des Instruments gehen zusätzlich
  aus einem MIDI-Port hinaus, sodass ein Hardware-Synth das Plugin doppelt oder
  ein Lichtsteuergerät den Tasten folgt.

### Ein Bläsersatz aus einem Akkord

Vier Bläser in einem Sound spielen alle jede Note, die Sie drücken. Geben Sie
jedem eine **Stimme**
(**+ Hinzufügen... ▸ MIDI-Effekt auf die Noten ▸ Eingebaut ▸ Stimme**), und ein
Akkord wird unter ihnen aufgeteilt, je ein Ton:

| Instrument | Stimme spielt | Im Akkord C E G H |
|---|---|---|
| Trompete | die oberste Note | H |
| Altsaxophon | die 2. Note von oben | G |
| Tenorsaxophon | die 3. von oben | E |
| Baritonsaxophon | die 4. von oben | C |

Fügen Sie Stimme bei den Instrumenten der Reihe nach hinzu, und sie nummerieren
sich selbst: Das erste nimmt die oberste Note, das nächste die darunter.
**Einstellungen... ▸ Spielt** ändert das; **Der tiefste gehaltene Ton** ist für
eine Bassstimme, die unten bleiben soll, egal wie viele Töne es sind.

**Mit weniger gehaltenen Tönen als diesen** legt fest, was ein Bläser macht,
wenn für ihn kein Ton da ist -- drei Tasten gedrückt, und der vierte Bläser:

- **Spielt den tiefsten gehaltenen Ton** (so ist es anfangs eingestellt). Eine
  Taste, und jeder Bläser spielt sie: eine Unisono-Linie.
- **Spielt den obersten Ton eine Oktave tiefer**, wie ein Bariton die Melodie
  doppelt.
- **Bleibt still**, sodass der Satz dünner wird, je weniger Tasten Sie spielen.

Finger landen nie ganz gleichzeitig, deshalb wartet Stimme einen Moment, bevor
sie einen Akkord aufteilt: 10 ms ab der ersten Taste (**Eng**) oder 25 ms
(**Locker**, für einen leicht gebrochenen Akkord), und ein paar Millisekunden
länger, solange noch Finger landen. Um so viel später erklingen die Töne.
**Ohne Warten** ist für Noten, die exakt gleichzeitig ankommen: nach
**Big Band** oder **Akkord** auf demselben Instrument, oder auf der MIDI-Stimme
eines Backing-Tracks.

Was Sie beim Spielen erwartet:

- Bewegen Sie einen Finger um einen Schritt, während der Rest des Akkords
  gehalten wird und die neue Taste unten ist, bevor die alte oben ist: Ein
  Bläser bewegt sich, die anderen spielen weiter. Stimme nimmt an, dass die neue
  Taste die nächstgelegene alte ersetzt, und korrigiert das, wenn eine andere
  Taste losgelassen wird.
- Gehen Sie von einem Akkord zum nächsten, ohne vorher abzusetzen, und jeder
  Bläser geht sofort und ohne Lücke zu seinem Ton des neuen Akkords. Der neue
  Ton beginnt einen Moment, bevor der alte endet; ein Instrument, das
  überlappende Noten bindet, bindet also auch hier.
- Fügen Sie eine Note hinzu, die von keiner gehaltenen Taste nur einen Schritt
  entfernt ist, und die Bläser werden neu auf alle Töne verteilt: Wessen Ton
  gleich geblieben ist, spielt weiter, die anderen gehen zu ihrem neuen Ton.
  Dasselbe geschieht, wenn eine alte Taste eine Achtelsekunde nach einer neuen
  noch gedrückt ist: Dann gehört sie zum Akkord.
- Lassen Sie eine Taste los, und der Bläser, der darauf lag, hört auf; die
  anderen halten. Heben Sie die ganze Hand, und jeder Bläser hört einfach mit
  seiner Taste auf, wie ungleichmäßig die Finger auch hochkommen. Halten Sie die
  übrigen länger als eine Fünftelsekunde, und dieser Bläser kommt wieder dazu,
  auf seinem Ton von dem, was übrig ist.
- Das Haltepedal funktioniert wie bei jedem Sound: Was ein Bläser gespielt hat,
  klingt weiter, bis das Pedal hochkommt. Solange es unten ist, kommt ein
  Bläser, der losgelassen hat, nicht zu den noch gehaltenen Tasten dazu.

**Sein Tonumfang.** Ein gesampelter Bläser schweigt außerhalb der Töne, mit
denen er aufgenommen wurde; ein Akkord weit oben auf dem Keyboard kann also
seine Posaune verlieren. **Einstellungen... ▸ Sein Tonumfang** hat die üblichen
Bläser mit Namen, oder Sie stellen den tiefsten und höchsten Ton selbst ein: Ein
Ton außerhalb wird in der nächsten Oktave gespielt, die passt.

Der **TASTENBEREICH** jedes Instruments ist etwas anderes und kommt zuerst: Ein
Bläser hört nur die Tasten in seinem Bereich und nimmt seinen Ton aus diesen.
Geben Sie für einen Bläsersatz jedem Bläser den ganzen Bereich, in dem die
Akkorde gespielt werden.

### Lippentriller

Wer Trompete spielt, kann allein mit den Lippen zwischen zwei Tönen wechseln.
**+ Hinzufügen... ▸ MIDI-Effekt auf die Noten ▸ Eingebaut ▸ Lippentriller** macht
das mit den Tasten: Halten Sie eine Taste und tippen Sie eine höhere an. Die
Trompete bindet bei jedem Antippen nach oben und, wenn Sie die andere loslassen,
zurück zur gehaltenen Taste, so schnell oder langsam, wie Sie tippen.

Er ist eine Einstellung von Stimme, also hat ihn auch ein Bläsersatz:
**Einstellungen... ▸ Lippentriller**.

- **Von Hand: eine Taste halten und eine höhere antippen** ist der oben
  beschriebene. In einem Bläsersatz halten Sie den Akkord und tippen eine Taste
  darüber an: Der oberste Bläser trillert, die anderen halten. Halten Sie eine
  einzelne Taste, liegen alle Bläser auf diesem Ton und trillern gemeinsam.
  Wählen Sie es bei einem Bläser, gilt es auch für die übrigen Bläser des
  Sounds.
- **Von selbst, sobald zwei Tasten gehalten werden** wechselt zwischen beiden,
  bis Sie eine loslassen, und ist für ein Soloinstrument gedacht.
- **Solange das Modulationsrad oben ist** ist für einen Bläsersatz: Der Akkord
  wird als Akkord gehalten, und das Rad lässt die Trompete zwischen ihrem Ton
  und dem nächsttieferen im Akkord wechseln. Weiter oben ist schneller, und das
  Rad wirkt nur bis Stimme, es kommt also kein Vibrato dazu.
- **Solange eine Taste stärker gedrückt wird** macht dasselbe mit Aftertouch.
- **Wie schnell** stellt das Tempo der letzten drei ein.
- **Wie er gespielt wird** sorgt dafür, dass es nach Lippen klingt. **Zwei Töne,
  gebunden** startet den anderen Ton jedes Mal neu und passt zu einem
  Instrument, das von selbst bindet, etwa einer modellierten Trompete. **Ein
  Ton, dessen Höhe umspringt** lässt einen Ton klingen und versetzt ihn auf die
  andere Tonhöhe und zurück, so wie Lippen einen Ton umspringen lassen, ohne ihn
  neu anzustoßen. Für **Trumpet - Slurred** aus StageRig Sounds (Sounds 1.16
  oder neuer) wählen Sie es beim Namen: Triller bis zu einer Quinte, und Ihr
  Pitch-Rad bleibt unberührt. Bei jedem anderen Instrument geschieht es über das
  Pitch-Rad: Wählen Sie, wie weit das Rad des Instruments die Tonhöhe zieht. Bei
  den meisten sind es 2 Halbtöne, genug für einen Ganztontriller, und Ihr
  eigenes Rad zieht weiterhin einen Ganzton. Ein weiterer Triller wird als zwei
  Töne gespielt.

Die beiden Töne können bis zu einer Oktave auseinanderliegen. Am meisten nach
Lippen klingt es auf einem Instrument, das überlappende Noten bindet; eines, das
jeden Ton neu ansetzt, stößt den Triller mit der Zunge.

### Falls und Shakes

**+ Hinzufügen... ▸ MIDI-Effekt auf die Noten ▸ Eingebaut ▸ Falls und Shakes**
legt zwei Dinge, die Bläser gern machen, auf das Pitch-Rad:

- **Ziehen Sie es nach unten, und der Ton fällt**: ein schneller gebundener Lauf
  die Halbtöne hinab, der ins Nichts verklingt. Einmal ziehen ist ein Fall, bis
  ganz nach unten, auch wenn Sie die Taste beim Ziehen loslassen. Lassen Sie das
  Rad für den nächsten wieder hochkommen.
- **Drücken Sie es nach oben, und der Ton wechselt schnell** mit einem höheren,
  bis Sie das Rad zurücklassen. Weiter oben ist schneller. Spielen Sie den
  nächsten Ton mit noch gedrücktem Rad, und der Shake wandert dorthin.

In einem Bläsersatz setzen Sie es bei jedem Bläser hinter **Stimme**, dann macht
es jeder auf seinem eigenen Ton des Akkords. Die Bläser sind nie genau zusammen,
so wie echte auch nicht. Unter **Einstellungen...** steht, wie weit der Ton
fällt, wie weit der Shake geht und der Tonumfang des Bläsers: Ein Fall endet am
tiefsten Ton, und ein Shake ganz oben geht zum Ton darunter. Das Rad gehört dann
diesen beiden und zieht nicht mehr die Tonhöhe. Sie brauchen ein Instrument, das
überlappende Noten bindet, etwa die modellierten Blechbläser.

**Big Band, ein Bläser pro Ton.** Setzen Sie auf jeden Bläser **Big Band** und
dann **Stimme** (Big Band zuerst, Stimme auf **Ohne Warten**): Eine Taste spielt
den ganzen harmonisierten Akkord, und jeder Bläser nimmt seinen eigenen Ton
daraus.

### Nach Kanal verteilen

Die Instrumente eines Sounds hören alles, was ihr Eingang durchlässt, es sei
denn, ein Instrument nimmt Noten nur **von** bestimmten Kanälen. Stellen Sie den
Kanal des Eingangs auf *Alle Kanäle* und geben Sie jedem Instrument seinen
Kanal, dann sortiert ein einziger Sound die Stimmen von selbst:

| Instrument | Von Kanal | Spielt |
|---|---|---|
| E-Bass | Kanal 2 | die linke Zone eines Keyboards, das nach Kanälen teilt, oder die Bassstimme einer MIDI-Datei |
| Pad | Kanal 1 | die rechte Hand, oder die Akkorde der Datei |

So spielt ein Keyboard, das seine Zonen auf verschiedenen Kanälen sendet, oder
eine mehrstimmige MIDI-Datei auf einem Backing-Track mehrere Klänge aus einem
Sound -- ohne zusätzliche Eingänge. Um einen davon über die Bildschirmtastatur
zu hören, klicken Sie seine Zeile an: Die Tasten wechseln auf seinen Kanal.

### Ein Plugin, viele Sounds: geteilte Instrumente

*Im Video:* [One Kontakt, Many Sounds](https://youtu.be/ZuyXexgpQEY) teilt ein
Kontakt, setzt ein zweites Klavier auf Kanal 2 hinein und spielt es aus einem
neuen Sound.

Ein Plugin wie Kontakt enthält viele Instrumente zugleich, eines auf jedem
MIDI-Kanal. Jedes Plugin, das das kann (SampleTank, ein General-MIDI-Player und
andere, die sich multitimbral nennen), wird auf dieselbe Weise geteilt. Statt
eine Kopie davon in jeden Sound zu setzen, laden Sie es einmal und lassen jeden
Sound den Kanal spielen, den er braucht: Ein Kontakt mit dem Klavier auf Kanal 1
und den Streichern auf Kanal 2 bedient den Klaviersound, den Streichersound und
den Sound mit Klavier und Streichern, und beim Wechsel zwischen ihnen wird
nichts geladen.

1. In einem Sound **+ Instrument hinzufügen... ▸ Geteiltes Instrument ▸ Neues
   geteiltes Instrument**, dann das Plugin wählen. Oder, für ein Plugin, das
   schon im Sound ist, **Geteiltes Instrument ▸ Eines der Instrumente dieses
   Sounds teilen**: Es wird geteilt, so wie es ist, und spielt weiter, auf dem
   Kanal, an den es gesendet hat (Kanal 1, wenn es den ankommenden behielt).
2. Öffnen Sie sein **Fenster** und legen Sie dort auf jeden Kanal ein
   Instrument. In Kontakt drücken Sie **+ Instrument** und wählen eines, um es
   neben dem ersten hinzuzufügen. Kontakt startet jedes Instrument auf Omni, das
   jeden Kanal hört; geben Sie also jedem seinen eigenen: Rechtsklick in der
   Liste links, **Set MIDI Input ▸ Port A ▸ 1** für das erste, **2** für das
   nächste und so weiter.
3. In jedem anderen Sound, der eines davon haben will, **+ Instrument
   hinzufügen... ▸ Geteiltes Instrument ▸ Kontakt 8 ▸ Kanal 2**. Bei jedem Kanal
   in diesem Menü steht, welche Sounds ihn schon spielen; das Klavier auf 1 ist
   also leicht wiederzufinden.

In der Zeile steht *Kontakt 8  [geteilt, Kanal 2]*. Welche Noten es erreichen,
ist Sache der Zeile, wie bei jedem Instrument: Tastenbereich, Velocity-Bereich,
Transponierung, Kurve, Von Kanal, ihre MIDI-Kette (ein Arpeggiator) und an oder
aus per Fußschalter. **ZU KANAL** ist der Kanal, den sie spielt. Wie es klingt
-- das Instrument auf jedem Kanal, sein Pegel, Panorama und seine Effekte --
gehört zum geteilten Plugin und wird in dessen Fenster eingestellt, gleich für
jeden Sound; deshalb sind Pegel und Panorama einer geteilten Zeile ausgegraut.
Mehrere Sounds können denselben Kanal spielen: Ein Klavier auf Kanal 1 kann in
zehn Sounds sein und ist trotzdem nur einmal geladen. Eine Note, die über einen
Soundwechsel gehalten wird, klingt wie gewohnt weiter.

Geteilte Instrumente bleiben geladen, was auch immer **Speicher freigeben**
sagt, und spielen auf dem ersten Ausgang. Die acht Drehregler des Keyboards
wirken auf die eigenen Plugins eines Sounds, nicht auf ein geteiltes: Drehen Sie
dessen Regler in seinem Fenster.

Getrennte Kopien funktionieren wie immer: **Instrument-Plugin** fügt ein Plugin
hinzu, das nur diesem Sound gehört, und Sie können so viele haben, wie der
Computer verkraftet. Auch eine zweite geteilte Kopie desselben Plugins ist in
Ordnung (`Kontakt 8 (2)`), etwa um ein Orchester-Setup von den
Tasteninstrumenten zu trennen.

Entfernen Sie die letzte Zeile, die ein geteiltes Instrument spielt, fragt
StageRig, ob auch das geteilte Instrument weg soll; behalten Sie es, bleibt es
für später im Menü. **Geteiltes Instrument ▸ Eines entfernen, das kein Sound
spielt** räumt es dann auf. Ein Sound, der als fertiger Sound gespeichert oder
in der Community-Bibliothek geteilt wird, nimmt seine eigene Kopie des Plugins
mit, auf demselben Kanal, sodass er überall gleich spielt.

### MIDI-Geräte

*Im Video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E)
spielt einen Hardware-Synth, sendet Noten hinaus und ruft seine Patches ab.

Ein MIDI-Gerät ist das, woher die Noten eines Keyboards kommen; es kann auch das
sein, wohin die Noten eines Instruments gehen. Ein Instrument kann statt eines
Plugins einen Hardware-Synth, ein Soundmodul, eine Lichtsteuerung oder einen
anderen Computer spielen: **+ Instrument hinzufügen... ▸ MIDI-Gerät**, dann der
Port. Alles, was für ein Instrument gilt, gilt weiterhin -- Tasten- und
Velocity-Bereiche, Transponierung, Kurven, das Hören auf einen Kanal, das Halten
von Noten über einen Programmwechsel -- und die Noten gehen durch den Port
hinaus, jede zeitlich darauf abgestimmt, wann StageRigs eigener Ton zu hören
ist. **PANIK** sendet auch dorthin Note-Offs. **Gerät...** am Instrument enthält
das, was ihm eigen ist:

- **MIDI-Port** -- welcher Port, falls er sich ändert (eine andere USB-Buchse
  etwa). Die Zeile des Instruments wird rot, solange der Port fehlt, und kommt
  von selbst zurück nach **Optionen ▸ Eingänge ▸ MIDI-Geräte neu suchen**.
- **Patch-Abruf...** -- Bankwahl (MSB, LSB) und eine Programmnummer, an das
  Instrument gesendet, wenn der Sound gewählt wird, auf dem Kanal, auf dem das
  Instrument spielt. Ein Sound namens *Montage Pad* schaltet also auch den
  Montage auf sein Pad. Lassen Sie ein Feld leer, um nichts zu senden.
- **Audio kommt zurück auf** -- die Eingänge des Interfaces, in denen die
  Ausgänge des Instruments stecken. Dann gehört das, was es spielt, zum Sound:
  zu seinen Effekten, Gain, Panorama und Ausgang, wie ein Plugin. *Keine* lässt
  es für sich allein ans Mischpult gehen.

Solange sein Audio nicht zurückkommt, zeigt die Zeile eines MIDI-Geräts nur, was
das Gerät erreicht -- Transponierung, Kanäle, Tasten- und Velocity-Bereiche, die
Velocity-Kurve und seine MIDI-Kette, deren **+ Hinzufügen...** dann nur einen
MIDI-Effekt oder einen Send anbietet -- und eine Zeile, die sagt, dass sein
Klang vom Gerät zu Ihrem Mischpult geht. **PEGEL**, **PAN**, **ZU AUSGANG** und
seine Effekte erscheinen, sobald **Audio kommt zurück auf** die Eingänge nennt,
denn erst dann gibt es in StageRig einen Klang, auf den sie wirken können.

### Die Aktionen eines Sounds: wenn er gewählt und wenn er verlassen wird

**Aktionen...**, neben **+ Instrument hinzufügen...**, ist das, was beim Wechsel
des Sounds passiert -- dieselbe Art Liste, die ein Teil eines Songs hat (*Beim
Wechsel zu einem Teil*), in zwei Abschnitten:

- **Wenn dieser Sound gewählt wird** -- der Chorus eines Pedalboards
  eingeschaltet; ein Lichtcue; die Lautstärke eines Hardware-Synths (CC 7), nach
  seinem Patch gesendet, damit sie beim neuen ankommt.
- **Wenn ein anderer Sound übernimmt** -- was gesendet wird, wenn Sie den Sound
  verlassen: der Chorus des Pedalboards wieder aus, ein All Notes Off an einen
  Hardware-Layer.

Sie passieren, ganz gleich, wie der Sound wechselt: durch den Programmwechsel
des Keyboards, einen Fußschalter, das Tablet, einen Song oder die Setlist. Erst
kommt der verlassene Sound, dann der gewählte. Wählen Sie den Sound, auf dem Sie
schon sind, läuft seine *Gewählt*-Liste noch einmal (so wie auch ein Patch neu
gesendet wird), und nichts wird verlassen.

Instrumente sind das, was Sie spielen; Aktionen sind das, was beim Umschalten
passiert. Ein Hardware-Synth, den Sie spielen, wird als Instrument hinzugefügt
(**+ Instrument hinzufügen... ▸ MIDI-Gerät**), und sein Patch wird in seiner
Zeile eingestellt (**Gerät... ▸ Patch-Abruf...**). Aktionen sind für alles
Übrige.

**+ Hinzufügen... ▸ MIDI an ein Gerät senden** öffnet den MIDI-Editor, denselben,
den der MIDI-Cue eines Songteils benutzt. Er beginnt mit einem Controller, da
der Patch eines Synths, den der Sound spielt, am Instrument eingestellt wird. Er
fragt, wohin gesendet wird (**Senden an**) und **Was senden**, und zeigt nur die
Felder, die diese Art braucht:

- **Dort einen Sound wählen (Programmwechsel)** -- das **Programm** (1-128, wie
  das Gerät es anzeigt) und, nur wenn das Gerät Bänke hat, **Bank MSB** (CC 0)
  und **Bank LSB** (CC 32).
- **Einen Regler, Schieber oder Schalter setzen (Controller)** -- die Nummer des
  **Controller** (7 ist Lautstärke, 64 Haltepedal) und sein **Wert** (bei einem
  Schalter 0 aus, 127 an).
- **Eine Note spielen** -- die **Note** (60 ist das mittlere C) und ihre
  **Velocity**: ein Druck, eine Zehntelsekunde später losgelassen, für ein
  Pedalboard oder ein Lichtpult, das Noten annimmt.

Die Zeile unter den Feldern sagt genau, was hinausgeht, und **Jetzt senden**
probiert es am Gerät aus, bevor Sie es behalten. **Senden an** listet zuerst die
eigenen MIDI-Instrumente des Sounds (ein MIDI-Gerät als Instrument oder ein
*Auch an ein MIDI-Gerät senden* an einem Instrument): Eine Zeile an eines davon
geht über dessen Port und Kanal, folgt ihnen, wenn Sie sie ändern, und
verschwindet, wenn das Instrument entfernt wird. Dann kommen die anderen
MIDI-Ports, jeder mit einem Kanal Ihrer Wahl; ein Port, über den die Instrumente
des Sounds schon spielen, wird stattdessen über das Instrument erreicht.
**Senden** in einer Zeile sendet sie jederzeit erneut; **Bearbeiten...** ändert
sie.

Zeilen an die eigenen Instrumente eines Sounds gehen mit ihm in fertige Sounds
und in die Community-Bibliothek. Zeilen an andere Ports nennen einen Port an
Ihrem Computer; sie bleiben deshalb beim Sound in Ihrem Setup und werden bei
einem fertigen oder geteilten Sound weggelassen. Ein Sound kann Aktionen und
kein Instrument haben: ein Eingang, der nur ein Pedalboard umschaltet.

### Die MIDI-Kette eines Instruments

Die Blöcke zwischen den Noten des Instruments und seinem Klang, über seinen
Effekten mit einer farbigen Linie angezeigt. Hinzugefügt werden sie mit
**+ Hinzufügen...** am Instrument:

- **MIDI-Effekt auf die Noten** -- ein beliebiges Plugin, eingesetzt für die
  Noten, die es spielt: ein Arpeggiator, ein Akkordgenerator, ein Harmonizer,
  ein MIDI-Filter. Was es ausgibt, hört der nächste Block; **Fenster** öffnet es
  wie jedes Plugin, und seine Parameter lassen sich Reglern zuordnen. Jedes
  Plugin wird angeboten, weil ein Arpeggiator ebenso oft als Instrument wie als
  Effekt einsortiert ist; eines, das kein MIDI spielt, gibt einfach nichts
  weiter.
- **Auch an ein MIDI-Gerät senden** -- eine Kopie der Noten an dieser Stelle
  geht über einen MIDI-Port hinaus, und sie selbst laufen unverändert weiter.
  **Gerät...** wählt den Port, den Kanal, auf dem gesendet wird (**Auf Kanal**,
  oder *Gleicher Kanal wie bei der Ankunft*), und **Patch-Abruf...**: den Patch,
  auf den das Gerät geschaltet wird, wenn der Sound gewählt wird (alles andere,
  was ihm gesendet werden soll, gehört in die **Aktionen...** des Sounds, siehe
  oben). So kann ein Keyboard ein Plugin-Klavier spielen und es auf einem
  Hardware-Synth doppeln; mit dem Send hinter einem Arpeggiator bekommt der
  Synth das Arpeggio.

Die Blöcke laufen von oben nach unten; **▲** und **▼** ordnen sie um, das
Kontrollkästchen umgeht einen (die Noten gehen an ihm vorbei), **X** entfernt
ihn. Ein MIDI-Effekt, der noch lädt oder abgestürzt ist, wird auf dieselbe Weise
übergangen. **PANIK** erreicht alles hinter einem MIDI-Effekt, auch wenn der
Effekt es nicht weitergibt.

## Splits und Layer

Mit Tastenbereich und Velocity-Bereich wird ein Live-Rig gebaut.

**Ein Split** -- Bass unter dem mittleren C, Klavier darüber:

1. Fügen Sie den Bass hinzu. Stellen Sie den **TASTENBEREICH** von der tiefsten
   Taste bis `B3`.
2. Fügen Sie das Klavier hinzu. Stellen Sie seinen **TASTENBEREICH** ab `C4`
   aufwärts.

**Ein Layer** -- Klavier überall, Streicher obendrauf:

1. Fügen Sie beide mit dem vollen Tastenbereich hinzu. Beide klingen zusammen.
2. Stellen Sie den **PEGEL** der Streicher niedriger, sodass sie unter dem
   Klavier liegen.

**Ein Velocity-Wechsel** -- leises Spiel gibt ein Pad, kräftiges einen Bläser:

1. Fügen Sie das Pad hinzu, stellen Sie **VELOCITY** von `1` bis `80`.
2. Fügen Sie den Bläser hinzu, stellen Sie **VELOCITY** von `81` bis `127`.

Noten außerhalb des Velocity-Bereichs eines Instruments erreichen es nie;
Note-Offs kommen immer durch, es bleibt also nichts hängen, wenn Sie Bereiche
ändern, während Sie einen Akkord halten.

**Die Velocity-Kurve** behebt das Missverhältnis zwischen dem Spielgefühl eines
Controllers und der Programmierung einer Library. Muss man auf einen Sound
einhämmern, damit er anspricht, bewegen Sie die Kurve in Richtung *lauter*;
dröhnt er bei der leisesten Berührung los, in Richtung *weicher*. Die Extreme
Ihres Spiels bleiben unberührt, nur das Gefühl dazwischen ändert sich.

*Im Video:* [Velocity Curves](https://youtu.be/poY9cXuzvSQ) macht einen Sound
mit dem Balken weicher und lauter, zeichnet eine Kurve aus Punkten, tippt eine
ein und biegt sie mit dem Balken.

**Eine Kurve aus Punkten**, wenn ein Balken nicht reicht -- ein Synth, der zu
früh die volle Lautstärke erreicht, ein Keyboard, das nie über 110 sendet.
**Zeichnen...** neben dem Balken öffnet ein Diagramm: waagerecht, was Sie
spielen, senkrecht, was gesendet wird. Drücken Sie darauf und ziehen Sie, und
die Kurve des Balkens wird zu Punkten, die Sie bewegen können; ein Doppelklick
fügt einen Punkt hinzu oder nimmt einen weg. Oder tippen Sie die Punkte ein,
erst gespielt, dann gesendet, paarweise:

    0,0;10,10;60,60;80,75;100,85;127,100

Zwischen zwei Punkten folgt die Velocity einer geraden Linie; vor dem ersten und
nach dem letzten bleibt sie bei deren Wert. Auch zwei Spalten, aus einer
Tabellenkalkulation eingefügt, funktionieren, samt Kopfzeile. Jede Änderung ist
sofort zu hören, und der Zeiger auf dem Diagramm zeigt, als was eine Velocity
gesendet wird. Solange eine Kurve gezeichnet ist, steht auf der Taste
**Gezeichnet**, und der Balken funktioniert weiter: Er biegt die Zeichnung
weicher oder härter, für eine schnelle Änderung in einem Raum, in dem sich das
Keyboard schwer anfühlt, ohne etwas neu zu zeichnen. Das Diagramm zeigt dann
Ihre Punkte als gestrichelte Linie und das Gesendete als durchgezogene. Beginnen
Sie eine Zeichnung, übernimmt sie die Biegung des Balkens und stellt den Balken
zurück in die Mitte; nichts, was Sie hören, springt also. **Gezeichnete Kurve
entfernen** geht zurück zum Balken allein. **Fertig**, Escape oder ein Klick
außerhalb schließt das Diagramm. Jedes Instrument hat seine eigene Kurve, auch
ein externer Synth, der über MIDI gespielt wird, und sie wird mit dem Sound
gespeichert.

## Effekte

Für Effekte gibt es vier Plätze:

- **Pro Instrument** -- **+ Hinzufügen... ▸ Effekt auf den Klang** unter einem
  Instrument setzt einen Effekt hinter seinen Klang. Die Reihenfolge ist das
  Instrument, dann seine Effekte von oben nach unten, dann Gain und Panorama.
- **Pro Sound** -- **EFFEKTE AUF DEM GANZEN SOUND** wirkt auf die Mischung aller
  Instrumente im Sound.
- **Pro Eingang** -- **Eingangseffekte...** unter der Liste der Eingänge:
  Effekte, die zum Eingang gehören, nicht zu einem Sound; ein Soundwechsel rührt
  sie also nie an. Siehe
  [Eingangseffekte](#eingangseffekte-dieselben-bei-jedem-sound).
- **Von allen Sounds geteilt** -- die Zeile **GETEILTE EFFEKTE**: ein Hall
  oder Delay, einmal geladen, von dem jeder Sound so viel nutzt, wie er will. Siehe
  [Geteilte Effekte](#geteilte-effekte-ein-hall-für-alle-sounds).

Jeder Effekt hat ein Kontrollkästchen zum Umgehen, **▲** und **▼** zum Umordnen,
**Fenster** und **X**. Effekte empfangen dasselbe MIDI wie ihr Instrument,
temposynchrone und per MIDI gesteuerte Effekte funktionieren also.

### Harmonie und Vocoder: eine Stimme, die den Tasten folgt

Zwei Effekte für Gesang sind in StageRig eingebaut. Setzen Sie einen auf den
Audioeingang eines Mikrofons -- **+ Effekt hinzufügen > Für eine Stimme:
Harmonie, Vocoder** -- und stellen Sie dann unter **Eingänge** bei diesem
Eingang **Folgt** auf das Keyboard -- oder den Audioeingang der Gitarre --,
dessen Akkorden er folgen soll. Mehr braucht es nicht: kein Plugin, das zu
installieren wäre, und ein Sound mit ihnen, der in der Bibliothek geteilt ist,
öffnet sich auf jedem Computer.

Was der Stimme sagt, welche Töne sie singen soll, kann eines von drei Dingen
sein:

- **Ein Keyboard.** Jeder MIDI-Eingang: die gehaltenen Tasten, Akkorde oder
  einzelne Töne, mit seinem Haltepedal.
- **Eine Gitarre oder alles andere, was in einem Audioeingang steckt.** StageRig
  hört zu und ermittelt den Akkord: geschlagen, oder mit eingeschaltetem
  **Gather arpeggios** Ton für Ton gezupft. Siehe unten *Einer Gitarre folgen*.
- **Eine Stimme aus der MIDI-Datei eines Songs.** Der Backing-Track trägt die
  Harmonie, und niemand spielt sie. Siehe unten *Harmonie aus der MIDI-Datei
  eines Songs*.

Ein Keyboard und eine MIDI-Stimme können beide zugleich gehört werden.

**Harmonie** singt mit Ihnen: Kopien Ihrer eigenen Stimme, auf andere Töne
versetzt, sodass Ihre Vokale und Worte erhalten bleiben. Ihre Stimme geht so
durch, wie sie kam, ohne Verzögerung; die Kopien kommen etwa 30 ms danach. Die
Einstellungen:

- **Harmony notes** -- **The keys held** (eine Kopie auf jeder gehaltenen Taste,
  bis zu vier), **Above and below my note** (die Töne des gehaltenen Akkords
  direkt über und direkt unter dem, den Sie singen), **Two above my note**,
  **Two below my note**, **One above my note**, **One below my note**. Diese
  leiten die Harmonie aus dem ab, was Sie singen: Halten Sie einen C-Dur-Akkord
  und singen Sie E, dann singt **One above my note** G. Ein Akkordton, der etwas
  zu hoch oder zu tief gesungen oder von unten angeschliffen wird, zählt als
  dieser Ton, und eine Kopie wird nie eine Sekunde oder weniger von Ihnen
  entfernt gesetzt.
- **Harmony level** -- die Kopien im Verhältnis zu Ihrer Stimme (anfangs -3 dB).
- **Dry voice** -- Ihre eigene Stimme; ganz unten nur die Kopien.
- **Spread** -- die Kopien in der Mitte oder nach links und rechts verteilt.
- **Hold the last chord** -- die Kopien bleiben auf dem letzten Akkord, wenn die
  Tasten losgelassen werden; Sie können also einen Akkord spielen, die Hände
  wegnehmen und weitersingen. Ausgeschaltet blenden sie 60 ms nach dem Loslassen
  der Tasten aus.
- **Gather arpeggios** -- für einen Akkord, der Ton für Ton gespielt wird. Jeder
  gespielte Ton bleibt Teil des Akkords, nachdem seine Taste losgelassen wurde;
  C, E, G nacheinander sind also ein C-Dur-Akkord, als würden alle drei
  gehalten. Der Akkord wird losgelassen, wenn ein Ton kommt, der nicht dazu
  passt -- ein F nach C, E, G beginnt mit diesem F den nächsten Akkord -- oder
  zwei Sekunden nach dem letzten Ton. Beim ersten Ton eines neuen Akkords
  behalten die Kopien diejenigen Töne des letzten, die gut dazu klingen, bis der
  zweite Ton kommt. Anfangs aus: Dann zählen nur die gedrückten (oder vom Pedal
  gehaltenen) Tasten.
- **Follow my voice** -- bei 100 % bewegt sich jede Kopie mit Ihnen: mit Ihrem
  Vibrato, Anschleifen und kleinen Schwankungen und damit, wo Sie auf einem Ton
  sitzen -- eine Spur zu hoch oder zu tief, bis zu einem Drittel Halbton --,
  sodass sie im reinen Intervall zu Ihnen bleibt und sich mischt, wie es jemand
  täte, der die zweite Stimme singt und Ihnen dabei zuhört. Liegen Sie weiter
  daneben, bleiben die Kopien beim Ton der Band statt bei Ihrem. Bei 0 % sitzt
  jede Kopie genau auf ihrem Ton, egal was Sie tun -- der Klang einer
  Tonhöhenkorrektur.
- **Humanize** -- jede Kopie singt wie ein eigener Mensch: etwas später, bei
  jedem Wort um einen anderen Betrag; in jedes Wort von knapp unter dem Ton; mit
  eigenem Tempo zum nächsten Ton gleitend; Ihrem Vibrato einen Moment hinterher;
  mit eigenem langsamem Schwanken in Stimmung und Pegel; mit eigenem Ansatz; und
  mit einer eigenen Stimme -- eine Kopie über Ihnen etwas heller, eine darunter
  etwas dunkler, wie es höhere und tiefere Stimmen sind. 0 % macht sie alle
  genau gleich.

Bei den „my note“-Einstellungen singen die Kopien weiter durch, wenn Ihre Hände
zwischen zwei Akkorden kurz von den Tasten sind, und wenn ein Akkord wechselt,
kurz bevor Sie zu seinem Ton gehen, warten sie auf Sie, statt zu springen.

Sie hört eine Stimme auf einmal, von etwa F2 bis H5. Die Konsonanten Ihrer Worte
kommen auch in den Kopien durch; Atem, bei dem kein Wort in der Nähe ist, nicht.

**Vocoder** ist der sprechende Synth: Ein Synth spielt die gehaltenen Tasten,
und Ihre Stimme formt ihn, Band für Band, sodass der Synth Ihre Worte sagt. Ohne
gehaltene Tasten schweigt er (nur das Zischen von „s“ und „t“ kommt durch, je
nach **Consonants**). Die Einstellungen: **Vocoder level**, **Dry voice**
(anfangs aus), **Consonants**, **Release** (wie schnell er loslässt, wenn Sie
aufhören zu singen), **Octave** (der Synth eine oder zwei Oktaven tiefer oder
höher) und **Sound**, die Klangfarbe des Synths: **Bright** (der schnarrende
Klassiker), **Hollow** (näselnd wie eine Klarinette), **Strings** (dicker, ein
Ensemble), **Organ** (rein und weich) und **Funk lead**, die sprechende
Synth-Linie des Funk der 1980er: ein Ton auf einmal (die zuletzt gedrückte
Taste), von Ton zu Ton gleitend, mit harter Kante. Das Pitch-Rad zieht ihn, und
das Modulationsrad gibt Vibrato dazu; spielen Sie ihn also als Lead mit einer
Hand. Die anderen Klänge spielen jede gehaltene Taste.

**Einer Gitarre folgen.** Stellen Sie **Folgt** auf den Audioeingang der
Gitarre, und die Akkorde, die sie schlägt, werden erkannt und gespielt, als
würden sie auf Tasten gehalten: Dur, Moll, Septakkorde, maj7, m7, sus und
verminderte Akkorde. Ein Akkordwechsel wird 0,1 bis 0,3 s nach dem Anschlag
erkannt, die Harmonie setzt also einen Moment nach der Gitarre auf dem Akkord
ein; schweigt die Gitarre fast eine Sekunde lang, wird der Akkord losgelassen
(oder mit **Hold the last chord** behalten). Am besten hört StageRig geschlagene
Akkorde, clean oder leicht angezerrt; einstimmige Linien und starke Verzerrung
verwirren es, ebenso ein Bass auf demselben Eingang.

**Harmonie aus der MIDI-Datei eines Songs.** Ein Song mit Backing-Track kann die
Harmonien selbst mitbringen, sodass niemand sie spielen muss. Klicken Sie im
Fenster **Teile und Backing-Track...** des Songs auf den Sound einer Stimme der
MIDI-Datei und wählen Sie **Harmonie oder Vocoder auf *Vocal mic***. Diese
Stimme ist dann still, und ihre Noten sind das, was Harmonie oder Vocoder auf
dem Mikrofon hört, genau so, als würde ein Keyboard sie halten: ausgeschriebene
Harmoniestimmen mit **The keys held** (bis zu vier Töne zugleich) oder einfache
Akkorde mit **Above and below my note** und Ähnlichem. Die Stimme kann eine
sein, die in der Datei schon war, oder eine, die Sie mit **Noten
bearbeiten...** schreiben, und sie folgt dem Song, wohin der Track auch geht --
ein Sprung zu einem anderen Teil, ein Vamp. Sie läuft nach der Uhr des Tracks,
passt also zu Songs, die zum Track gespielt werden. **Folgt** kann auch
zusätzlich auf einem Keyboard bleiben: Dann hört die Stimme beide.

Beide reagieren auf das Haltepedal des Keyboards, das sie hören. Ihre
Einstellungen lassen sich wie die jedes Effekts auf Regler und Pedale legen.
Jeder von beiden funktioniert auch auf einem Keyboard-Eingang, gespielt von
dessen eigenen Tasten -- ein Instrument, das sich selbst harmonisiert.

### Sidechain: ein Effekt, der auf etwas anderes hört

Manche Effekte hören neben dem Klang, der durch sie läuft, auf ein zweites
Signal: ein Kompressor, der die Pads bei jedem Schlag der Kick hinunterdrückt,
ein Gate, das einen Synth nur öffnet, solange die Drums spielen, der Träger
eines Vocoders. Dieses zweite Signal ist der *Sidechain*. Ein Effekt, der einen
hat, zeigt in seiner Zeile die Taste **Side**; drücken Sie sie und wählen Sie,
was er hört:

- **Die Audiodateien des Backing-Tracks** -- die Drums des Tracks können die
  Pads absenken, die Sie darüber spielen;
- **ein anderer Eingang** -- sein ganzer Klang, so wie er zu seinem Ausgang
  geht: ein Mikrofon, ein Drumpad, das andere Keyboard.

Die Taste nennt dann die Quelle (*< Kick*). **Nichts** gibt ihm wieder Stille.
Viele Plugins haben außerdem einen eigenen Schalter (*Sidechain*, *External*,
*SC*), der an sein muss, bevor sie zuhören; er ist im Fenster des Plugins. Ein
Eingang, der nach dem abgesenkten spielt, wird einen Block später gehört -- ein
paar Millisekunden, die ein Kompressor nicht bemerkt. Die Wahl wird mit dem
Sound gespeichert.

### Fertige Effekte: ein Satz Effekte, behalten, wie er eingestellt war

Wenn einige Effekte zusammen gut klingen -- ein EQ in einen Exciter, ein
Kompressor in einen Hall --, behalten Sie sie, und sie können in einem Schritt
überall sonst hin.

*Im Video:* [Your Own Effects Rack](https://youtu.be/pmDhu2iIB2w) gibt einem EQ
und einem Exciter eigene Drehregler, behält sie, setzt sie auf den Hauptausgang
und teilt sie.

- **Behalten:** **Behalten...** neben der Taste **+ Effekt hinzufügen...** der
  Kette, oder **+ Effekt hinzufügen... ▸ Fertige Effekte ▸ Diese Effekte
  behalten...** (bei einem Instrument **+ Hinzufügen... ▸ Fertige Effekte**).
  Geben Sie ihnen einen Namen und eine Art. Behalten wird jedes Effekt-Plugin in
  dieser Kette, der Reihe nach, jedes so, wie es jetzt eingestellt ist, und die
  Regler und Pedale, die darauf liegen.
- **Verwenden:** **+ Effekt hinzufügen... ▸ Fertige Effekte**, unter der Art,
  die Sie gewählt haben. Sie werden hinter dem hinzugefügt, was die Kette schon
  enthält; nichts wird ersetzt. Das geht an allen fünf Plätzen gleich: bei einem
  Instrument, einem ganzen Sound, einem Eingang, einem geteilten
  Effekt und einem Ausgang.

Ein Regler oder Pedal, das an diesem Platz schon eine Aufgabe hat, behält sie;
die Statuszeile sagt es, und Sie können unter **MIDI-Zuordnungen** ein anderes
einstellen. Ein Satz, dessen Plugin nicht auf diesem Computer ist, ist
ausgegraut und nennt, was er braucht.

Es sind Dateien, je eine pro Satz, in `~/.config/StageRig/My effects/`
(`*.stagerig-effects`). Kopieren Sie eine in den Ordner eines anderen Computers,
und sie ist auch dort.

**Der schnelle Weg:** Sobald eine Kette einen Effekt enthält, stehen
**Behalten...** und **Teilen...** neben **+ Effekt hinzufügen...**. Teilen meldet
Sie bei Bedarf an und öffnet das Formular zum Teilen für die Effekte vor Ihnen.

**Teilen, und die Sätze anderer verwenden.** **+ Effekt hinzufügen... ▸ Fertige
Effekte ▸ Community-Bibliothek...** öffnet die Community-Bibliothek bei ihren
Effektsätzen, dasselbe Fenster, das die Sounds haben:

- **Zu diesen Effekten hinzufügen** holt den gewählten Satz und fügt ihn dort
  hinzu, wo Sie das Menü geöffnet haben; **Für später behalten** legt ihn nur
  unter Fertige Effekte ab.
- Jeder Satz listet die Effekte, die er benutzt. Einer, den Sie nicht haben, ist
  markiert, und **Benötigtes installieren** holt die kostenlosen.
- **Diese Effekte teilen...** teilt die Effekte, bei denen Sie das Menü geöffnet
  haben, wie sie eingestellt sind und mit ihren Reglern. Dazu gehören eine
  Anmeldung, ein Name, eine Art und ein Häkchen, dass Sie den Satz allen geben.
  **Effekte-Datei teilen...** teilt einen, den Sie früher behalten haben.
- Ein Satz von Ihnen lässt sich dort später aktualisieren oder entfernen.

**Effektdatei öffnen...**, im selben Menü, fügt eine
`.stagerig-effects`-Datei von irgendwoher hinzu, etwa eine von der Webseite der
Bibliothek heruntergeladene, und legt sie unter Fertige Effekte ab.

### Bildschirm-Regler für einen Sound und seine Effekte

Ein Sound oder ein beliebiger Satz Effekte kann sein eigenes kleines Bedienfeld
haben: Regler und Schalter, denen Sie Namen geben und die jeweils eine oder
mehrere Einstellungen der Effekte oder der Instrumente des Sounds zugleich
drehen. Ein Regler namens *Process* kann das High Shelf eines EQ und die Stärke
eines Exciters zusammen anheben; ein Schalter kann beide Effekte ausschalten.

**Bildschirm-Regler...** neben den Effekten öffnet das Fenster, in dem sie gemacht
werden (auch unter **+ Effekt hinzufügen... ▸ Bildschirm-Regler...**). Ein Sound
hat es, sobald er ein Instrument-Plugin hat, mit oder ohne Effekte:

1. **Neuer Regler** oder **Neuer Schalter**, und geben Sie ihm einen Namen.
2. **+ Einstellung hinzufügen, die er dreht...**, dann ein Instrument oder einen
   Effekt und eine seiner Einstellungen wählen, oder das eigene **An / aus**
   eines Effekts. Fügen Sie so viele hinzu, wie der Regler drehen soll.
3. Stellen Sie die beiden Enden jeder Einstellung ein: wo der Regler sie ganz
   unten lässt und wo ganz oben. Ziehen Sie einen Balken, oder doppelklicken Sie
   darauf und tippen Sie den Wert so ein, wie das Plugin ihn zeigt. Oder **Ihre
   Fenster öffnen**, das Plugin dorthin stellen, wo ein Ende sein soll, und
   **Unten = jetzt** oder **Oben = jetzt** anklicken. Liegt das obere Ende unter
   dem unteren, dreht er diese Einstellung andersherum.
4. **Physischer Regler oder Pedal** gibt ihm einen Controller, sodass auch ein
   echter Regler ihn dreht: Drücken Sie **Lernen...** und bewegen Sie das
   Bedienelement, oder wählen Sie seine Nummer. Bei den Effekten eines Sounds
   oder Eingangs ist es der Controller dieses Eingangs; bei den Effekten eines
   Ausgangs oder geteilten Effekts funktioniert er von jedem Keyboard aus, wie die
   Lautstärke eines Ausgangs.
5. Bei einem Schalter ist **Jeder Druck schaltet es um** für einen Fußschalter
   oder eine Taste, die von selbst wieder hochkommt: ein Druck an, der nächste
   aus. Es hakt sich selbst an, wenn Sie einem Schalter das Haltepedal (CC 64)
   oder dessen Nachbarn geben. Ohne es ist der Schalter nur an, solange der
   Controller unten ist, oder bei einem Rad über die Hälfte hinaus. Ein Pedal,
   das einen dieser Schalter betätigt, hält in diesem Sound keine Noten mehr.

**Lernen: allem einen echten Regler, ein Pedal oder eine Taste geben.** Es geht überall
gleich. **Rechtsklick** auf einen Bildschirm-Regler oder -Schalter, auf den Pegel eines Instruments
oder die Lautstärke eines Ausgangs und **Lernen...** wählen, oder **Lernen...** neben einer
Pedalaufgabe oder dem Teil eines Songs drücken. Ein kleines Fenster öffnet sich und wartet: Bewegen
Sie das gewünschte Bedienelement. Das Fenster sagt, was es gehört hat, und nichts ändert sich vor
**OK**.

- **Wie weit es reicht.** Das Fenster sagt es: nur dieser Sound, jeder Sound auf diesem Eingang,
  überall, oder solange ein Song aktiv ist. Haben andere Sounds des Eingangs einen
  Bildschirm-Regler mit demselben Namen, wählen Sie: **Nur in diesem Sound** oder in allen
  zugleich.
- **Wenn das Bedienelement schon etwas tut.** Das Fenster sagt, was. Wo beides geht, wählen Sie, ob
  es beides tut oder nur das Neue. Wo nicht, sagt es, was aufhört.
- **Wenn es nicht geht** (das Pitchrad oder etwas an einem anderen Keyboard), sagt das Fenster
  warum und wartet weiter.
- **Einer der acht physischen Regler** dreht immer das Instrument, das Sie spielen. Dreht Ihr
  Bildschirm-Regler genau eine Einstellung eines Instruments, bietet eine Schaltfläche an, sie auf
  den physischen Regler zu legen, in jedem Sound mit dem Instrument.
- **Vergessen** nimmt das Bedienelement wieder weg.

Die Nummer des Bedienelements steht in der Ecke des Reglers.

Ein Regler mit einem Controller steht auch unter **REGLER ▸ Dieser Sound**, nach
den Zuordnungen des Sounds. Doppelklicken Sie seine Zeile, um den Regler zu
öffnen; **Entfernen** nimmt dort den Controller weg und lässt den Regler.

Teilen Sie einen Sound, einen Satz Effekte oder einen Song in der
Community-Bibliothek, bleiben die Controller, die Sie seinen Reglern gegeben
haben, und seine MIDI-Zuordnungen darauf weg, denn das Keyboard anderer hat
andere. Modulationsrad, Breath, Foot Controller, Expression, Pitch Bend, Druck
und die Pedale gehen mit. Ihr eigenes Setup und die Sounds, die Sie behalten,
haben sie alle.

Ein Schalter, der einen Effekt ein- und ausschaltet, zeigt immer, wie es um den
Effekt steht, auch wenn ihn seine eigene Zeile oder ein Pedal umgeschaltet hat.
Ein Regler auf einer Einstellung mit wenigen benannten Stellungen zeigt, auf
welcher er steht: Der Vibratoregler einer Orgel sagt V1, C1, V2, C2, V3 oder C3.

Die Regler sitzen dann in einem Kasten unter den Effekten. Unter jedem steht,
was er dreht, der Effekt und die Einstellung, und zeigen Sie auf einen, leuchten
die Effekte auf, die er dreht. Sie werden mit Ihrem Setup gespeichert, und
**Diese Effekte behalten...** behält sie mit den Effekten, sodass ein Satz, den
Sie anderswo hinzufügen, mit seinem Bedienfeld ankommt. (Ein Regler, der nur ein
Instrument dreht, bleibt beim Sound, da der Satz ohne dessen Instrumente geht.)

**setBfree** hat keine Einstellungen, die ein Plugin-Host normalerweise sehen
kann: Es wird allein über MIDI-Controller gespielt. StageRig gibt ihm 34 eigene:
die Zugriegel beider Manuale und der Pedale, die Geschwindigkeit des Leslie,
Percussion, Vibrato und Chorus, Overdrive, Hall und das Schwellpedal. Sie stehen
überall, wo die Einstellungen anderer Plugins stehen; die Drehregler eines
Keyboards können also seine Zugriegel sein, und ein Schalter kann sein Leslie
und einen anderen Effekt zusammen schalten.

Die Regler im Bedienfeld eines Sounds sind auch auf dem Tablet: unter
**Sounds**, unter Pegel, Panorama und Reglerseite des Keyboards, mit der
Überschrift **Effekte** für die eigenen Effekte des Sounds oder *Effekte von
<Instrument>* für die eines Instruments. Ein Schalter ist dort eine Taste.

Weitere Schieber auf dem Notenständer kommen von den Effekten rund um den Sound:

- **Geteilte Effekte.** Jeder hat einen Schieber neben Pegel und Panorama, nach
  ihm benannt (*Anteil von Reverb*): wie viel dieser Sound davon nutzt. Das „mehr
  Hall“ beim Gesang.
- **Eingangseffekte.** Die Regler der eigenen Effekte eines Eingangs (Gate,
  Compress, De-ess eines Gesangskanals) stehen unter diesem Eingang, mit der
  Überschrift **Eingangseffekte**, eingeklappt, bis Sie auf die Überschrift
  tippen: Sie werden beim Soundcheck eingestellt und dann in Ruhe gelassen.
  Eingeklappt sagt die Überschrift, wie viele ihrer Schalter aus sind; so
  versteckt sich nichts Ausgeschaltetes unbemerkt.
- **Die eigenen Regler eines geteilten Effekts** (die Länge eines Halls) gehören der ganzen
  Band, deshalb stehen sie nur einmal da, unter allen Eingängen, und nur, wenn
  Sie es verlangen.

Jede Überschrift klappt ihre Regler mit einem Antippen weg, und jedes Tablet
merkt sich seinen eigenen Stand. Um einen Satz Regler ganz von den Tablets
fernzuhalten, entfernen Sie das Häkchen bei **Diese Regler auf dem Tablet
zeigen** in dem Fenster, in dem die Regler gemacht werden (**Bildschirm-Regler...**).
Bei einem Sound und einem Eingang ist es anfangs gesetzt, bei einem geteilten
Effekt nicht.
Die Regler eines Ausgangs sind nie auf dem Tablet: Niemand soll vom Notenständer
aus an den Master-Limiter kommen.


### Eingangseffekte: dieselben bei jedem Sound

Manche Effekte gehören zu dem, was Sie einstecken, und nicht zu einem Sound: das
Noise Gate vor einem Gitarrenamp, der Kompressor auf einem Gesangsmikrofon, ein
Rotary Speaker, den Sie per Fußschalter umschalten, welche Orgel auch spielt.
Wählen Sie den Eingang und drücken Sie **Eingangseffekte...** unter der Liste
der Eingänge (die Taste zeigt, wie viele es sind).

- **Auf einem Audioeingang** kommen sie **zuerst**: Das Signal läuft durch sie
  und dann durch den Sound, den Sie gewählt haben. Setzen Sie das Gate hierhin
  und den Amp in die Sounds.
- **Auf einem Keyboard** kommen sie **zuletzt**: Alles, was das Keyboard spielt,
  in jedem Sound, läuft durch sie.
- **Ein Programmwechsel rührt sie nie an.** Sie bleiben geladen, ein
  ausgeschalteter Effekt bleibt aus, und die Wiederholungen eines Delays laufen
  in den nächsten Sound hinein.

Jeder Effekt ist eine Karte, in der Reihenfolge, in der der Klang sie durchläuft.
Ihr Häkchen schaltet ihn ein und aus, **Öffnen** zeigt das Fenster des Plugins, und
Ziehen verschiebt die Karte nach oben oder unten. Rechtsklick darauf oder **...**
zeigt den Rest.

Um einen mit einem Pedal zu schalten, wählen Sie dort **Mit einem Pedal oder Taster
schalten: Lernen...** und treten auf das Pedal: Jeder Druck schaltet den Effekt dann
ein oder aus, und die Karte sagt, welches Pedal es tut. Für einen Regler auf einer
seiner Einstellungen legen Sie einen Bildschirm-Regler an (**Bildschirm-Regler...**)
und wählen per Rechtsklick darauf **Lernen...**. **Pedalbereiche...** unten zeigt alle
Pedale und Regler dieser Effekte in einer Tabelle, und wie weit jeder seine
Einstellung bewegt. Was diese aufnehmen, ist dort verbraucht (außer **Durchlassen** ist
angehakt); ein Pedal, das das Gate umgeht, erreicht also nicht auch noch den Sound.

### Geteilte Effekte: ein Hall für alle Sounds

*Im Video:* [Guitar and Vocals](https://youtu.be/382Ot36g-9M) richtet einen Hall
für eine Gitarre und ein Klavier ein.

Ein Hall in jedem Sound heißt: ein für jeden Sound geladener Hall, und einer,
der abrupt abbricht, wenn Sie den Sound wechseln. Ein **geteilter Effekt** wird
für das ganze Setup einmal geladen, und jeder Sound sagt, wie viel er davon nutzt.

1. Unter den Effekten eines Sounds hat die Zeile **GETEILTE EFFEKTE** den Eintrag
   **+ Geteilten Effekt hinzufügen...**. Wählen Sie den Effekt: einen Hall, ein
   Delay oder jeden anderen, den Sie haben. Er bekommt den Namen des Effekts.
2. **Geteilte Effekte...** in derselben Zeile (auch unter **Optionen ▸ Audio und
   Sync**) enthält seine Einstellungen und weitere davon. StageRig stellt den
   Effekt auf 100 % Effekt (seinen Dry-Pegel aus oder seinen Mix auf 100 %): Der
   trockene Klang kommt weiterhin vom Sound selbst, und ein geteilter Effekt, der
   ihn durchreicht, macht den Sound nur lauter. Die Zeile unten im Fenster sagt es;
   steht dort, dass der Dry-Pegel des Plugins nicht zu finden war, stellen Sie ihn
   im **Fenster** des Plugins ein. **Spielt auf** wählt den einen Ausgang, auf dem
   er spielt; **Pegel** ist, wie laut der Effekt dort ist, für alle Sounds. Die
   meisten Halleffekte halten ihren eigenen Effektpegel niedrig, deshalb beginnt
   StageRig bei ausgeschaltetem Dry-Anteil den **Pegel** bei 12 dB, um das
   auszugleichen; drehen Sie ihn herunter, wenn der Effekt überall zu viel ist.
3. Der Sound, auf dem Sie waren, nutzt den neuen Effekt sofort, Sie hören ihn also,
   sobald Sie spielen. Kein anderer Sound nutzt ihn, bis Sie es sagen: In jedem
   Sound hat die Zeile **GETEILTE EFFEKTE** für jeden ein Häkchen und einen
   Schieber. Haken Sie das Kästchen an, und dieser Sound nutzt ihn; der Schieber
   ist, wie viel. Ohne Häkchen kommt der Sound ohne ihn aus und behält die Menge
   fürs nächste Mal.

Kein Hall auf einem Sound? Sehen Sie zuerst in seine Zeile **GETEILTE EFFEKTE**:
Ein leeres Kästchen heißt, dass dieser Sound ihn nicht nutzt. Haken Sie es an.
Einer, der noch kein Plugin hat, steht nicht in der Zeile: Er ist im
[Mixer](#der-mixer), mit **Effekt wählen** und **Entfernen...**.

Beim Soundwechsel wird nichts geladen, und die Hallfahne klingt unter dem
nächsten Sound weiter. Bis zu acht geteilte Effekte -- ein Hall, eine Plate, ein
Tempo-Delay.

Soll er immer auf einem Eingang liegen, egal auf welchem Sound der ist -- eine
Stimme, die immer den Hall will --, drehen Sie seinen Regler an diesem Eingang im
[Mixer](#der-mixer) auf.

Ein Pedal oder Regler ändert über **REGLER ▸ Dieser Sound**, wie viel ein Sound
davon nutzt: In der Liste der Ziele steht **Anteil von Reverb**, mit **An / aus**
für ein Pedal und **Pegel** für einen Regler.

## MIDI-Zuordnungen: Regler und Pedale

*Im Video:* [More Inputs, Footswitches, Knobs and MIDI Out](https://youtu.be/2Etb9X7BH9E)
lernt einen Fußschalter, ein Expression-Pedal und Regler an.

Eine Zuordnung sendet eine Controller-Nachricht an einen Plugin-Parameter. Ein
CC ist eine MIDI-Controller-Nummer: das, was ein Pedal oder Regler sendet;
„Controller 74“ heißt also CC 74. Zuordnungen gehören zum Sound, derselbe Regler
kann also in verschiedenen Sounds Verschiedenes tun. Die Spalten der Tabelle
sind **Controller**, **Instrument / Effekt**, **Parameter**, **Min**, **Max**
und **Durchlassen**.

**So legen Sie eine an:**

1. Wählen Sie im ersten Feld das Ziel (es listet die Instrumente und Effekte
   dieses Sounds).
2. Wählen Sie den Parameter. Die Liste ist durchsuchbar: Tippen Sie einen Teil
   des Namens und benutzen Sie die Pfeiltasten. Siehe unten den Hinweis zu
   Kontakt.
3. Drücken Sie **MIDI lernen** und bewegen Sie das Bedienelement an Ihrem
   Keyboard. Die Quelle erscheint neben der Taste.
4. Stellen Sie **Min** und **Max** ein, wenn Sie den Bereich begrenzen wollen.
   Vertauscht (Min über Max) wirkt das Bedienelement umgekehrt.
5. Haken Sie **Durchlassen** an, um die ursprüngliche Nachricht *auch* an das
   Plugin zu senden. Haken Sie **Jeder Druck schaltet um** an für ein Pad oder
   einen Fußschalter auf einer schalterartigen Einstellung -- dem Overdrive
   einer Orgel, einem Chorus: Jeder Druck (der Controller geht über die Hälfte
   hinaus) schaltet die Einstellung zwischen **Min** und **Max** um, und das
   Loslassen tut nichts. Ohne das folgt die Einstellung dem Pad, geht also
   zurück, sobald das Pad losgelassen wird.
6. Drücken Sie **Hinzufügen**.

Ein Regler oder Schalter, den Sie für den Sound selbst gemacht haben, wird dort
angelernt, wo er ist: Rechtsklick darauf und **Lernen** wählen. Siehe
[Bildschirm-Regler](#bildschirm-regler-für-einen-sound-und-seine-effekte).

**Zuletzt bewegten nehmen** geht oft schneller: Öffnen Sie das eigene Fenster
des Plugins, bewegen Sie den Regler, um den es Ihnen geht, drücken Sie die
Taste, und StageRig wählt diesen Parameter.

**Ein Pedal für einen Layer oder einen Effekt.** Die Parameterliste beginnt mit
der Sache selbst, vor allen Plugin-Parametern: **An / aus (Pedal gedrückt =
an)**, **An / aus, bei jedem Druck umgeschaltet** und, bei einem Instrument,
**Pegel**. Ordnen Sie einen Fußschalter dem *umgeschalteten* Eintrag des
Streicher-Layers zu, und jeder Druck holt die Streicher herein oder nimmt sie
heraus; ordnen Sie ein Expression-Pedal seinem *Pegel* zu, und das Pedal ist
sein Fader. Dasselbe geht bei jedem Effekt, ein Pedal kann also den Bypass des
Delays sein. Dafür braucht es kein Plugin, auch ein Hardware-Synth oder der
General-MIDI-Player lässt sich so schalten.

**Ein Regler, mehrere Dinge.** Ein Controller darf in so vielen Zeilen stehen,
wie Sie wollen, jede mit eigenem Ziel und Bereich: Ein Regler, der das Filter
des Pads öffnet, während er das des Basses schließt (Min und Max in der zweiten
Zeile vertauschen), sind zwei Zeilen mit demselben Controller. Das ist ein
Makro.

Um eine Zuordnung zu ändern, wählen Sie sie in der Tabelle: **Min**, **Max** und
**Durchlassen** wirken, sobald Sie sie ändern; ein anderer Controller, ein
anderes Ziel oder ein anderer Parameter braucht **Aktualisieren**. **Entfernen**
löscht die gewählte.

Die Zeile über der Tabelle, *Physische Regler 1-8: ...*, sagt, was die acht
eigenen Drehregler des Keyboards in diesem Sound drehen, mit einer Taste
**Physische Regler**, um es zu ändern. Diese Regler folgen der Belegung der physischen Regler des
Instruments, deshalb kann keiner von ihnen als Zuordnung gelernt werden:
StageRig sagt es, und die Tabelle markiert eine Zeile mit *belegt durch
physischen Regler N*.

**Vorschlagen...** schlägt einen ganzen Satz auf einmal vor. Haben Sie für dieses
Plugin eine Vorlage gespeichert, bietet es diese an; sonst vergleicht es die
Parameternamen mit den Controllern von General MIDI Level 2 (74 Cutoff, 71
Resonanz, 73/75/70/72 Attack, Decay, Sustain und Release, 76/77 LFO-Rate und
-Tiefe, 7 Lautstärke, 10 Panorama, 91 Hall, 93 Chorus, 94 Detune, 5 Portamento,
12 Drive, 13 Delay-Mix). Entfernen Sie das Häkchen bei allem, was Sie nicht
wollen, und drücken Sie **Auswahl hinzufügen**. **Vorlage speichern** speichert
die aktuellen Zuordnungen als Standard dieses Plugins für künftige Sounds.

**Ein Hinweis zu Kontakt und ähnlichen Plugins.** Manche Plugins listen zuerst
Hunderte von `(ch 1) CC nn`-Einträgen. Das sind die MIDI-Controller, auf die das
Plugin hört, einer pro Kanal; die Auswahl zeigt den Kanal, auf dem Ihr Eingang
spielt, zuerst und legt die anderen Kanäle hinter einen Umschalter. Einen davon
zuzuordnen ist dasselbe, wie diesen Controller an das Plugin zu senden. Für
einen Regler, den das Plugin nicht auflistet, nehmen Sie **Zuletzt bewegten
nehmen** oder Kontakts eigene Host-Automation (Automation ▸ Host Automation,
einen von Kontakts eigenen Host-Automation-Slots auf den Regler ziehen) und
ordnen diesem `#NNN`-Parameter zu.

## Keyboards: Drehregler, Tasten, Displays und Lichter

Eine Zuordnung (oben) bindet einen Controller an einen Parameter, in einem
Sound. Hier ist es umgekehrt: Die Drehregler des Keyboards folgen dem, was Sie
gerade spielen. Acht Drehregler drehen die Parameter des gespielten Instruments,
eine Taste geht zur nächsten Achterseite, eine andere zum nächsten Instrument
des Sounds, und zwei weitere gehen durch die Sounds. Ein Keyboard mit Display
zeigt den Sound und was jeder Regler ist; eines mit Lichtern zeigt, welche
Tasten was spielen.

**Die Arten von Steuerung, und wofür jede da ist:**

| Wo | Was es festlegt | Wofür |
|---|---|---|
| **REGLER ▸ Überall, und jedes Keyboard** | Die Aufgabe eines Pedals oder einer Taste; bei einem einfachen MIDI-Keyboard, welcher Controller jeder Drehregler ist | Das Rig oder dieses Keyboard, in jedem Sound |
| Die Taste **Physische Regler** eines Instruments | Was die acht Drehregler am Plugin drehen, in Seiten | Das Plugin, in jedem Sound, der es hat, auf jedem Keyboard -- und Bühnenansicht und Tablet zeigen dieselbe Seite |
| **REGLER ▸ Dieser Sound** | Ein Pedal, Rad oder Schieber auf einen Parameter (eine MIDI-Zuordnung), und die Controller, die den eigenen Reglern des Sounds angelernt sind | Nur dieser Sound |
| Rechtsklick auf einen Regler im eigenen Kasten eines Sounds ▸ **Lernen** | Der Controller, der diesen Regler dreht oder diesen Schalter drückt (siehe [Bildschirm-Regler](#bildschirm-regler-für-einen-sound-und-seine-effekte)) | Dieser Sound, oder jeder Sound des Eingangs mit einem Regler dieses Namens |

**Was die Drehregler drehen.** Jedes Instrument hat Seiten mit acht Drehreglern,
ermittelt aus einer von drei Quellen, in dieser Reihenfolge versucht; die erste,
die Seiten liefert, gewinnt:

1. **Ihre eigene Belegung.** Eine Datei im Ordner `Knob layouts` neben den
   Einstellungen von StageRig, am Instrument gewählt (im Fenster Physische Regler
   **Belegung: Ihre: ...**): Seiten mit acht Drehreglern, von denen jeder einen
   Parameter mit seiner ID nennt (und mit seinem Namen, damit ein Plugin, das
   seine Parameter umnummeriert, trotzdem passt), mit einer optionalen kurzen
   Beschriftung für das Display des Keyboards. Die automatischen Seiten werden
   zu einer solchen, sobald Sie im Fenster Physische Regler etwas ändern; die meisten
   Ihrer Belegungen beginnen also als 2 oder 3 und werden bearbeitet.
2. **Die Seiten des Herstellers.** Ein Plugin, dessen Hersteller seine Regler
   für die Keyboards von Native Instruments angeordnet hat („NKS ready“:
   Super 8, das BBC Symphony Orchestra von Spitfire, die SWAM-Instrumente von
   Audio Modeling, Arturia, u-he und viele mehr), hat diese Belegung in den
   NKS-Preset-Dateien, die sein Installer auf die Festplatte gelegt hat.
   StageRig liest die Seiten aus diesen Dateien -- ihre Namen, Parameter und
   Beschriftungen -- und ordnet jeden Regler dem Parameter des laufenden Plugins
   zu, erst nach ID, dann nach Name. Weder Software von Native Instruments noch
   ein Komplete-Kontrol-Keyboard ist beteiligt: Die Drehregler jedes Keyboards
   nutzen sie. StageRig sucht die Presets beim Start (unter Linux auch in den
   Wine-Präfixen, in denen die Windows-Plugins laufen); ein später installiertes
   Plugin hat seine Seiten also ab dem nächsten Start. Ein Regler, dessen
   Parameter nicht sicher zu finden ist, wird weggelassen statt geraten.
3. **Automatisch.** Alles andere bekommt eine erste Seite, *Frontplatte*, mit
   den Parametern, nach denen man beim Spielen greift, in dieser Reihenfolge am
   Namen gefunden -- was das Instrument ausmacht, zuerst: Drawbars (so viele wie
   passen), Cutoff, Filter Freq, Frequency, Resonance, Leslie, Rotary,
   Percussion; dann die Hüllkurve: Attack, Decay, Sustain, Release; dann Drive,
   Reverb, Delay, Chorus, Tone, Bright, Mix, Vibrato, Tremolo, Rate, Depth --
   auf acht aufgefüllt mit den ersten stufenlosen Parametern des Plugins; dann
   *Parameter 2, 3...*: jeder weitere automatisierbare Parameter, je acht, bis
   zu sechzehn Seiten. Alles, was *bypass* heißt, und die
   Stellvertreter-Parameter pro Controller, die ein VST3 veröffentlicht, fehlen
   auf allen Seiten; Schalter und zweistufige Parameter bleiben der Frontplatte
   fern und kommen auf den Seiten danach, und ebenso, bei der Suche nach Namen,
   die Regler eines Kompressor-, Limiter-, EQ- oder Gate-Abschnitts: Das
   *Attack* eines Effekts ist nicht das der Hüllkurve, und es zu drehen, während
   der Effekt aus ist, ändert nichts Hörbares.

Die Seiten gehören zum Plugin, nicht zum Sound: gleich in jedem Sound, der es
hat, auf jedem Keyboard, und Bühnenansicht und Tablet zeigen die Seite, auf der
die Drehregler des Keyboards sind. In einem Sound mit mehreren Instrumenten
beginnen die Drehregler bei dem mit einer Belegung von Ihnen, sonst bei einem
mit den Seiten des Herstellers, sonst beim ersten; **Nächstes Instrument** (oder
die Tasten der Bühnenansicht) bringt sie weiter.

Ein Plugin, das unbrauchbare Parameternamen veröffentlicht -- manche
Windows-Plugins, die über Wine laufen, nennen jeden Parameter `<unassigned>` --,
bekommt automatische Seiten mit acht `<unassigned>`-Reglern; mehr gibt seine
Liste nicht her. Abhilfe schafft eine eigene Belegung: Öffnen Sie sein
Fenster Physische Regler, klicken Sie auf einen Regler, drücken Sie **Im Fenster des
Plugins wählen**, bewegen Sie das Bedienelement im eigenen Fenster des Plugins
und geben Sie ihm einen kurzen Namen; einmal reicht, für jeden Sound mit diesem
Plugin.

**Ihre Keyboards.** **Optionen ▸ Eingänge ▸ Ihre Keyboards...** listet jedes
Keyboard, von dem Ihre Eingänge spielen, mit der Art, wie StageRig mit ihm
spricht, und dem, was das bringt: Namen auf seinem Display, seine Tasten
beleuchtet, seine Regler funktionieren von selbst. StageRig spricht mit einem
Keyboard auf die standardnächste Art, auf die es antwortet -- MIDI-CI, der
MIDI-2.0-Standard, wenn es darauf antwortet; sonst das Protokoll seines
Herstellers, wo StageRig es kennt; sonst einfaches MIDI, das jedes Keyboard kann
-- und nichts muss gewählt werden. Die Einstellungen hier betreffen das
Keyboard, nicht einen Sound: **Einfaches MIDI** -- nur seine Tasten, Pedale und
angelernten Regler, und StageRig sendet ihm nichts; haken Sie es an für ein
Keyboard, das sich seltsam verhält, wenn StageRig mit ihm spricht (ein Komplete
Kontrol MK1 beginnt einfach, da StageRig mit ihm auf eine selbst ermittelte Art
spricht) -- und, bei einem, das MIDI 2.0 spricht, **Als MIDI 1.0 hören**. Was
seine Pedale, Tasten und Regler tun, steht nicht hier: Das steht unter **Pedale
und Tasten**, mit den eigenen Aufgaben des Keyboards unter seinem Namen, und im
Fenster **Physische Regler** jedes Instruments. **Bericht kopieren** legt das, was
StageRig über Ihre Keyboards und MIDI-Ports weiß und was sie ihm zuletzt gesagt
haben, in die Zwischenablage, zum Einfügen in eine Nachricht, wenn etwas nicht
funktioniert.

**Die Drehregler eines Keyboards anlernen.** Das braucht nur ein einfaches
MIDI-Keyboard, dessen Regler Controller senden; bei einem, mit dem StageRig
spricht, funktionieren die Regler schon, und der Tab Überall im Bereich Regler
sagt das stattdessen unter dem Namen des Keyboards. Bei der anderen Sorte listet
der Abschnitt des Keyboards dort seine acht Drehregler über den Aufgaben seiner
Tasten. Drücken Sie **Lernen** und drehen Sie den Regler. Haken Sie **Die Regler
sind endlos** an für Regler, die sich ohne Anschlag drehen und Schritte (um 64)
statt einer Stellung senden. Was Sie anlernen, wird beim Eingang aufbewahrt, in
der Setup-Datei. Ein angelernter Regler erreicht die Instrumente nicht mehr als
Controller und ist nie eine MIDI-Zuordnung: **MIDI lernen** bei den Zuordnungen
sagt es, wenn Sie einen drehen.

**Überall, und jedes Keyboard.** Der zweite Tab im Bereich Regler (auch
**Optionen ▸ Eingänge ▸ Pedale und Tasten...** und **Pedale...** im
Songs-Bereich, die dorthin führen) ist jede Pedal- und Tastenaufgabe in einer
Liste, jede mit **Lernen** und **Vergessen**: **Nächster Song** und **Voriger
Song** der Setlist; **Nächster Teil / Vamp-Ende** und **Backing-Track Start /
Stopp** des Songs; **Tempo tippen**; **Aufnahme, Play, Stopp** und **Loop
löschen** des Loops; **Stimmgerät an / aus**; die Lautstärke jedes Ausgangs;
und, für jedes Keyboard, **Nächster Sound**, **Voriger Sound**, **Nächste
Reglerseite**, **Vorige Reglerseite**, **Nächstes Instrument**, **Nächste 8
Sounds** und **Vorige 8 Sounds**. Die Aufgaben des Rigs funktionieren von einem
Pedal an jedem Keyboard, in jedem Sound; die eigenen Aufgaben eines Keyboards
gelten pro Keyboard und können bei einem, mit dem StageRig spricht, auf einer
seiner eigenen Tasten liegen. **Nächster Sound** übergeht leere Sounds.
**Nächste 8 Sounds** geht zu den nächsten acht (8–15 nach 0–7), in denen etwas
ist, an dieselbe Stelle unter ihnen, wenn dort etwas ist, sonst zum ersten mit
Inhalt: für eine lange Setlist.

**Gelernt.** Der dritte Tab zeigt jeden Regler, jedes Pedal, jeden Knopf und jede Taste mit einer
Aufgabe: was sie tun und wo. **Ändern...** gibt die Aufgabe einem anderen Bedienelement, und
**Vergessen** nimmt sie weg. Tut eines in mehreren Sounds dasselbe, ist das eine Zeile: **Zeigen**
öffnet sie mit den Sounds.

**Wenn ein Regler nicht beim Wert steht.** Ein Regler oder Fader, der sendet, wo
er steht (kein endloser), steht oft woanders als das, was er dreht: Sie haben
den Sound oder die Reglerseite gewechselt oder den Wert auf dem Bildschirm oder
dem Tablet bewegt. Einfach gedreht, ließe er den Wert springen. **Regler steht
nicht beim Wert**, unter **Regler und Fader** in derselben Liste, sagt, was
stattdessen passiert:

- **Abholen** (die erste Wahl, und was jedes Rig hat, bis Sie es ändern): Nichts
  ändert sich, bis der Regler den Wert erreicht oder überschreitet; von da an
  hat er ihn. Solange er wartet, steht als Wert des Reglers **hoch auf 64%**
  oder **runter auf 64%** auf dem Display des Keyboards, in der Bühnenansicht
  und auf dem Tablet, und der Drehregler in der Bühnenansicht hat eine
  bernsteinfarbene Marke dort, wo der Regler steht.
- **Skalieren**: Der Regler wirkt sofort, und der Abstand schließt sich, während
  Sie drehen, sodass sich Regler und Wert am Ende seines Wegs treffen.
- **Sprung**: Der Wert geht dorthin, wo der Regler ist, wie früher.

Jedes Keyboard kann seine eigene Einstellung haben (**Sein Regler steht nicht
beim Wert**, unter seinem Namen) oder der des Rigs folgen. Sie gilt für die acht
Drehregler eines Keyboards, für MIDI-Zuordnungen von einem Regler oder Fader zu
einem Parameter, dem Pegel eines Instruments oder der Menge eines geteilten
Effekts und für das Lautstärkepedal eines Ausgangs. Schalter (langsam und schnell eines Leslie,
ein Effekt an oder aus), die Räder und Aftertouch gehen immer direkt durch. Die
Regler und Drehknöpfe auf dem Bildschirm werden nie zurückgehalten. Ein Regler,
der den Wert hat, gibt ihn ab, wenn etwas anderes ihn bewegt, und wartet wieder.

**Das Fenster Physische Regler.** Die Taste **Physische Regler** an einem Instrument zeigt
die acht Drehregler als acht Kästen, in der Reihenfolge, in der sie an jedem
Keyboard sitzen, jeder mit dem Parameter, den er dreht, seinem Wert und einem
Balken, wie weit er aufgedreht ist; der Kasten eines Reglers, den Sie am
Keyboard drehen, leuchtet auf. Die Belegung gehört zum Plugin, jeder Sound mit
diesem Plugin benutzt sie also. Dafür braucht es ein Keyboard, mit dem StageRig
sprechen kann: ein Komplete Kontrol (S MK1, MK2, MK3, A oder M), ein Launchkey
MK4, ein beliebiges MIDI-2.0-Keyboard, oder eines, dessen acht Drehregler Sie im
Bereich Regler angelernt haben (**Überall, und jedes Keyboard**); die mit einem
Display zeigen die Namen und Werte.

- **Belegung** sagt, wem die Drehregler folgen. **Automatisch** sind die Seiten
  des Herstellers, bei einem Plugin, das sie hat, sonst StageRigs Auswahl (die
  Regler der Frontplatte) und dann jeder Parameter, je acht. Ändern Sie etwas,
  wird die Belegung zu **Ihrer**, laufend gespeichert, und Automatisch bleibt
  da, um dorthin zurückzugehen. Ein Plugin, das viele Instrumente enthält
  (Kontakt), kann eine Belegung pro Instrument haben, und jeder Sound wählt die
  für das, das er geladen hat.
- **Seiten**: Tabs quer über den oberen Rand, oder eine Liste, wenn es viele
  sind. **+ Seite** fügt eine hinzu; der Name ist das, wozu die Seitentasten des
  Keyboards schalten.
- **Ein Regler**: Klicken Sie seinen Kasten an und wählen Sie dann darunter den
  Parameter -- die Liste ist durchsuchbar -- oder drücken Sie **Im Fenster des
  Plugins wählen** und bewegen Sie das Bedienelement im eigenen Fenster des
  Plugins. Geben Sie ihm einen kurzen Namen für das Display, wenn der eigene
  Name des Plugins lang ist. **Leeren** räumt ihn aus. **Zur Taste machen** ist
  für ein Bedienelement, das an oder aus ist statt eines Bereichs: Es verlässt
  die Regler und kommt zu den Tasten des Instruments (unten).
- **Tasten** (ein eigener Tab): die An/Aus-Elemente des Instruments, in der
  Reihenfolge, in der sie gezeigt werden, die wichtigsten zuerst. Eine Taste
  belegt keinen der acht Drehregler des Keyboards. In der Bühnenansicht stehen
  die Tasten neben dem Namen des Instruments, grün, wenn an; auf dem Tablet sind
  sie eine Reihe großer Tasten über den Reglern. Fügen Sie eine aus der Liste
  der Bedienelemente des Plugins hinzu, oder drücken Sie **Im Fenster des
  Plugins wählen** und drücken Sie sie dort -- der Weg, um die Tasten eines
  Kontakt-Instruments zu finden, die Kontakt als Bereiche ausgibt. Benennen Sie
  sie, verschieben Sie sie mit **Früher** oder **Später**, oder **Entfernen**
  Sie sie. Dasselbe geht per Rechtsklick in der Bühnenansicht: auf einem Regler
  **Zur Taste machen**; auf einer Taste **Nach vorn**, **Nach hinten**, **Aus
  den Tasten nehmen**.
- **Tastenfarben** (der andere Tab): Tastenabschnitte mit einer Farbe und einem
  Namen, etwa Keyswitches, die Pads eines Drumkits oder der Bereich, den ein
  gesampeltes Instrument hat. Die Noten sind so, wie das Plugin sie hört
  (**C1**, **F#2** oder eine Nummer), sie bleiben also richtig, egal um wie viel
  das Instrument transponiert ist.
- Die Zeile unten sagt, welche Keyboards diese Regler zeigen oder drehen und
  welche Pedale dieser Sound dem Plugin zuordnet, damit die beiden Arten von
  Steuerung einander nie ein Rätsel sind.

**Eine Belegung teilen.** **Teilen... ▸ Diese Belegung zum Teilen
exportieren...** schreibt die Belegung in eine Datei (`*.stagerig-controls`).
Wer dasselbe Plugin hat, kann sie mit **Teilen... ▸ Eine geteilte Belegung
importieren...** hereinholen. Im selben Menü stehen **Diese Belegung
umbenennen...** und **Diese Belegung löschen**; Letzteres stellt die Regler
wieder auf automatisch und lässt sich nicht rückgängig machen. **Seite
entfernen** nimmt eine Seite mit Reglern weg, und **+ Tasten** bei den
Tastenfarben fügt einen Tastenabschnitt hinzu. Die Datei nennt die Parameter des
Plugins mit Namen ebenso wie mit ihren IDs, sie funktioniert also auf einem
anderen Computer. Ihre Belegungen sind Dateien im Ordner `Knob layouts` neben
den Einstellungen von StageRig, und eine dort abgelegte Datei ist innerhalb von
ein paar Sekunden eine Belegung, ohne Neustart; eine von Hand bearbeitete wird
ebenso neu gelesen.

**Die Lichter.** Auf einem Keyboard mit Light Guide leuchten die Tasten jedes
Instruments schwach in seiner eigenen Farbe: Ein Split erscheint in zwei Farben,
und Tasten, die nichts spielen, bleiben dunkel. Die Tastenabschnitte eines
Setups leuchten darüber mit voller Kraft. Ist die Song- oder die
Live-Transponierung an, wandern die Lichter mit; sie markieren also immer die
Tasten, die zu drücken sind.

**Keyboards, mit denen StageRig spricht.** Jedes Keyboard lässt sich wie oben
anlernen. Diese hier werden außerdem direkt angesteuert und beim Einstecken
gefunden, auch mitten in der Show:

| Keyboard | Was es tut | Hinweise |
|---|---|---|
| Novation Launchkey MK4 (und Mini MK4) | Seine Encoder drehen die Regler ohne Anlernen. Sein Display zeigt Eingang, Sound und Seite sowie Namen und Wert jedes Reglers, während Sie ihn drehen. Seine Tasten und Pads lassen sich anlernen. | Gebaut nach Novations veröffentlichtem Programmer's Guide. Wird von selbst gefunden; **Einfaches MIDI** unter **Ihre Keyboards** schaltet es für ein einzelnes aus. |
| Native Instruments Komplete Kontrol S MK2 und MK3, A-Serie, M-Serie | StageRig ist die DAW und jeder Sound eine Spur: Die acht Sounds, zu denen der gespielte gehört (0–7, 8–15 und so weiter), stehen mit Namen über sein Display verteilt, der gespielte ist ausgewählt. Seine Spurtasten (und Preset-Pfeile) gehen zum nächsten oder vorigen Sound, an leeren vorbei, und die Wahl einer Spur spielt diesen Sound. In der Mixer-Ansicht gehen seine Bank-Pfeile zu den nächsten oder vorigen acht Sounds; in der Plugin-Ansicht blättern sie die Reglerseite um. Seine Drehregler drehen die Regler des Instruments, mit Namen und Wert in der Plugin-Ansicht; in der Mixer-Ansicht stehen Name und Wert jedes Reglers unter den Soundnamen. Auf einem S MK3 listet die Plugin-Ansicht auch die Plugins des Sounds, und die Wahl eines davon gibt ihm die Drehregler. Seine übrigen Tasten lassen sich anlernen. | Spricht das DAW-Protokoll von Native Instruments, wie es ReaKontrol für REAPER tut. Wird von selbst gefunden; mit einem MK3, das auf MIDI-CI antwortet, wird stattdessen auf diese Art gesprochen, und **Einfaches MIDI** unter **Ihre Keyboards** schaltet es für ein einzelnes aus. Ein MK3 hat den Port selbst. Bei einem MK2, einem A oder einem M kommt der Port von NIs Host Integration; es funktioniert also unter Windows und macOS mit installierter NI-Software, unter Linux lassen sich diese nur anlernen. Byte für Byte gegen den Quellcode von ReaKontrol geprüft (der Handshake, jede Nachricht in beide Richtungen, die Portnamen), mit Tests, die jedes davon festhalten; noch nicht auf einem dieser Keyboards ausprobiert: Sagen Sie uns, wie es läuft. Eine bekannte Lücke: Unter Windows und macOS gibt Host Integration einem MK1 denselben DAW-Port, an dem es Mackie Control statt dieses Protokolls spricht, StageRig würde ein MK1 dort also in der falschen Sprache ansprechen; unter Linux wird ein MK1 stattdessen direkt angesteuert. |
| Jedes Keyboard, das MIDI-CI Property Exchange spricht (die Standardmethode von MIDI 2.0, Namen auszutauschen), etwa das Keystage von Korg | Sein Display zeigt den gespielten Sound, und es kann unter den Sounds wählen, in denen etwas ist. Seine Drehregler tragen Namen und Werte der Regler des Instruments; den nicht angelernten wird aufgetragen, die Controller 102 bis 109 zu senden, die dann die Regler drehen. | StageRig fragt jedes Keyboard, von dem ein Eingang spielt, einmal, wenn es gefunden wird; eines, das kein MIDI-CI spricht, ignoriert die Frage, und ein Komplete Kontrol MK1 wird nie gefragt. Der Standard, deshalb kommt er zuerst: Mit einem Keyboard, das darauf antwortet, wird auf diese Art gesprochen, auch wenn StageRig das Protokoll seines Herstellers ebenfalls kennt. Die Reglernamen verwenden Korgs eigene Ressourcen, die sein Keystage liest. Gebaut nach den veröffentlichten Spezifikationen der MIDI Association und denen von Korg; noch nicht auf einem Keyboard ausprobiert: Sagen Sie uns, wie es läuft. |
| Native Instruments Komplete Kontrol S25/S49/S61/S88 MK1 | Seine acht Drehregler drehen die Regler ohne Anlernen, und sein Light Guide zeigt die Tasten. Seine neun kleinen Displays zeigen auf dem ersten den Namen des Sounds und über jedem Drehregler dessen Namen, Wert und einen Balken, wie weit er aufgedreht ist; Namen, die für acht Buchstaben zu lang sind, werden gekürzt. Seine Tasten lassen sich anlernen. | Nur unter Linux, und einfaches MIDI, bis das Häkchen bei **Einfaches MIDI** dafür unter **Ihre Keyboards** entfernt wird. Als einfaches MIDI sind nur seine Tasten, Pedale, Räder und der Touchstrip zu hören: Die Drehregler und Bedientasten erreichen seinen MIDI-Port nie (sie sprechen nur mit der eigenen Software von Komplete Kontrol), lassen sich also nicht anlernen, und Lernen wartet vergeblich. Entfernen Sie das Häkchen bei **Einfaches MIDI**, und sie funktionieren von selbst. Am Keyboard selbst ermittelt, nicht nach einer veröffentlichten Anleitung. Ausprobiert auf einem S88: die Lichter, alle acht Drehregler (gedreht und berührt) und die Tasten sowie das Aus- und Wiedereinstecken, das StageRig von selbst bemerkt. Die Displays wurden mit Hilfe der Bibliothek cabl von shaduzlabs ermittelt. Stecken Sie es in einen Port am Computer selbst: Über einen Hub (auch ein interner zählt) ist es schon vorgekommen, dass es nicht startete, und ein vollständiges Ausschalten an seinem Schalter bringt es zurück. Antwortet es nicht mehr, sagt StageRig das, und die Tasten spielen weiter. Das Paket von StageRig gibt Ihnen den Zugriff darauf; wenn Sie aus dem Quellcode gebaut haben, installieren Sie `Resources/70-stagerig-komplete-kontrol.rules` in `/etc/udev/rules.d` und stecken es neu ein. Die Lichter setzen voraus, dass die eigenen Octave- und Transpose-Tasten des Keyboards unberührt bleiben; benutzen Sie stattdessen die Transponierung von StageRig. |

Die Tasten von allen diesen sind gewöhnliches MIDI und spielen wie die jedes
Keyboards. Andere Keyboards lassen sich wie oben anlernen. Die Light Guides der
Komplete Kontrol MK2 und MK3 werden noch nicht angesteuert.

## Ausgänge und Master-Effekte

Alles, was ein Eingang erzeugt -- und jeder geteilte Effekt --, landet auf einem
**Ausgang**: einem Kanalpaar des Audio-Interface. Ein neues Setup hat einen,
*Main*, auf den Kanälen 1-2, und mehr brauchen die meisten Rigs nicht. Unter
**Optionen ▸ Audio und Sync ▸ Ausgänge und Master-Effekte...** können es mehr
werden:

- **+ Hinzufügen** legt einen Ausgang auf dem nächsten freien Paar an -- etwa
  *Ausgang 2* auf 3-4. Hat das Interface diese Kanäle noch nicht geöffnet,
  öffnen Sie **Audio...** und haken Sie sie an; die Liste **Interface-Kanäle**
  bietet nur offene Kanäle an. **Name** benennt den Ausgang um; **- Entfernen**
  nimmt ihn weg und legt seine Eingänge auf den ersten. Der letzte Ausgang lässt
  sich nicht entfernen.
- Jeder Eingang hat unter der Liste der Eingänge eine Auswahl **Ausgang**. Legen
  Sie das Untermanual auf einen eigenen Ausgang, und das Mischpult bekommt es
  auf eigenen Kanälen; legen Sie einen Klick-Track auf das In-Ear-Paar.
- Auch jedes Instrument in einem Sound kann einen eigenen Ausgang haben: **ZU
  AUSGANG** in seiner Zeile (sichtbar, sobald es einen zweiten Ausgang gibt).
  Legen Sie auf einem Keyboard ein Klavier und eine Orgel übereinander, schicken
  Sie das Klavier auf 1-2 und die Orgel auf 3-4, und wer am Saalmischpult sitzt,
  regelt beide getrennt, ohne dass Sie einen zweiten Keyboard-Eingang einrichten
  müssen. Ein Instrument auf eigenem Ausgang umgeht die Effekte des Sounds und
  die Eingangseffekte des Keyboards (seine eigenen Effekte und die
  geteilten Effekte gelten weiterhin); setzen Sie einen Effekt, den es braucht, auf das Instrument
  selbst. Ein fertiger Sound, der von anderswo hereingeholt wurde, spielt jedes
  Instrument auf dem Ausgang seines Keyboards.
- Jeder Ausgang hat eine **Master-Lautstärke** und **MASTER-EFFEKTE**, die auf
  alles wirken, was auf ihm landet: ein Limiter oder EQ auf dem Weg zum
  Mischpult. Diese Effekte gehören zu keinem Sound, ein Programmwechsel startet
  sie also nie neu.
- Ein Pedal oder Drehregler kann diese Lautstärke bewegen -- ein Master-Fader,
  ohne ein Plugin anzufassen: **Lernen...** neben der Lautstärke drücken, oder Rechtsklick auf
  den Fader des Ausgangs im Mixer, und ihn bewegen. Das funktioniert auf jedem Keyboard und Kanal,
  und jeder Wert zählt (ein Fader ist kein Tastendruck). Die Kennlinie ist die
  eines Faders: Halber Weg liegt 12 dB unter dem Maximum. Das Maximum ist 0 dB,
  sofern Sie nicht mehr wählen: Sobald ein Pedal angelernt ist, geht das Feld
  daneben (**Pedal oben: 0 dB**) bis +12 dB, für einen leisen Raum oder ein
  Interface, das den Schub braucht. Das Pedal übernimmt die Lautstärke so, wie
  es **Regler steht nicht beim Wert** für das Rig festlegt (Abholen, sofern Sie
  es nicht ändern); nach einer Änderung der Lautstärke am Bildschirm wartet es
  also, bis es dort ankommt.

Die Auswahl **GUI** auf dem Tablet führt die Master-Effekte eines Ausgangs unter
jedem Eingang auf, der auf ihm landet, zusammen mit den eigenen Effekten des
Eingangs und den geteilten Effekten, die sein Sound nutzt.

### Monitormixe: für jeden der eigene Mix auf den In-Ears

Ein Ausgang kann ein **Monitormix** sein: Neben allem, was ihm geschickt wird,
hört er jeden Eingang, den Backing-Track und jeden geteilten Effekt, jeweils mit
einem eigenen Pegel in diesem Mix. Der erste Ausgang bleibt der Hauptmix und
ändert sich nicht; man kann sich also auf den eigenen Ohren lauter machen, ohne
dass das Publikum es merkt.

1. Fügen Sie einen Ausgang auf den Kanälen hinzu, an denen die In-Ears (oder ein
   Bodenmonitor) hängen.
2. Wählen Sie ihn aus und haken Sie **Ein Monitormix (In-Ears): Er hört jeden
   Eingang** an. Er beginnt als Kopie des Hauptmix: alles auf 0 dB, und
   jeder geteilte Effekt so laut wie dort.
3. **Mix öffnen** öffnet seine Pegel: ein Balken für jeden Eingang, einer für
   den **Backing-Track** (mit etwaigen geteilten Instrumenten) und einer für
   jeden geteilten Effekt, mit seinem Namen. Ganz unten ist aus; ein Doppelklick setzt auf 0 dB. Die
   eigene **Master-Lautstärke** des Ausgangs bestimmt, wie laut der ganze Mix
   ist.

Die Pegel werden mit dem Setup gespeichert. Jeder Mix braucht ein eigenes
Kanalpaar: Ein Interface mit vier Ausgängen reicht also für den Hauptmix
und einen Monitormix, eines mit acht für drei. Ein Instrument oder eine
Backing-Track-Datei, die direkt auf den Monitorausgang geht (ein Klick, den nur
das Schlagzeug hört), spielt dort wie bisher. Auf dem Tablet wählt man den Mix
als den eigenen aus und bewegt diese Pegel vom Notenständer aus: siehe [Der Tab
Mixer](#der-tab-mixer).

### Mehr Ausgänge, als ein Interface hat

StageRig spielt über ein Audio-Interface, das unter **Audio...** gewählte, und
jeder Ausgang ist ein Paar seiner Kanäle (oder ein einzelner Kanal, für Mono):
bis zu den ersten 64. Wenn Sie mehr Ausgänge brauchen, nehmen Sie **ein einziges
Interface mit genug Ausgängen** -- ein Interface mit 8 Ausgängen ergibt vier
Stereopaare, und ein Digitalmischpult, das als USB-Interface arbeitet, hat oft
16 oder mehr.

Das Soundsystem von Linux kann zwei Interfaces zu einem Gerät zusammenfassen,
und StageRig würde alle ihre Kanäle sehen. Für einen Auftritt raten wir davon
ab:

- **Zwei Interfaces haben zwei Taktgeber**, und die laufen auseinander. Das
  Soundsystem hält sie im Gleichschritt, indem es eines davon ständig umrechnet
  (Resampling); das bringt auf diesem Interface zusätzliche Verzögerung und
  kostet Rechenzeit, die die Plugins brauchen könnten.
- **Doppelt so viel, was ausfallen kann.** Ein USB-Hänger oder ein loses Kabel
  an einem der beiden Interfaces kann das zusammengefasste Gerät lahmlegen, und
  damit jeden Ausgang, nicht nur die Ausgänge dieses Interface.
- **StageRig ist so nicht getestet**, ein Problem auf der Bühne wäre also eines,
  das noch niemand gesehen hat.

Haben Sie bereits zwei Interfaces, die sich einen Takt teilen -- eines so
eingestellt, dass es dem anderen über ein Wordclock- oder S/PDIF-Kabel folgt --,
entfällt das Auseinanderlaufen, aber die beiden anderen Gründe bleiben.

### Der Mixer

*Im Video:* [Mix the Whole Band](https://youtu.be/utrDvdshOQQ) führt in knapp drei Minuten
durch den Mixer, und [Guitar and Vocals](https://youtu.be/382Ot36g-9M) zeigt einen Teil, der ein- und ausblendet.

**Mixer** in der Symbolleiste legt den Mixer an den unteren Rand des
Hauptfensters, so wie **Tasten** die Tastatur. **Volle Größe** oben rechts gibt
ihm das ganze Fenster, mit den Songs daneben; **Optionen ▸ Audio und Sync ▸
Mixer...** öffnet ihn in einem eigenen Fenster. Er zeigt das ganze Rig nebeneinander,
jeder Pegel mit einer Anzeige.

**Wessen Mix es ist**, steht in der Reihe ganz oben. Die Fader sind immer ein
Mix, und die Zeile neben den Reitern sagt, welcher, und ob er für jeden Sound
und Song gilt:

- **Main** ist, was das Publikum hört: Ihr erster Ausgang, mit dem Namen, den er
  unter **Ausgänge** hat. Damit öffnet sich der Mixer;
- danach ein Reiter für jeden Monitormix, mit seinem Namen: Die Fader werden zu
  dem, was diese Person hört;
- **+ Hinzufügen** bringt etwas Neues in den Mixer: einen **Eingang** (ein
  Keyboard, ein Mikrofon oder ein Instrument), eine **Gruppe**, einen **geteilten
  Effekt**, für den Sie das Plugin wählen, oder einen **Monitormix** auf zwei
  freien Ausgängen des Interfaces.

In einem schmalen Fenster sind die Reiter eine Schaltfläche mit einem Menü.

**Was ist das?** Zeigen Sie im Mixer auf etwas, und die Zeile ganz unten sagt in
einem Satz, was es tut.

**Der Hauptmix** liest sich von links nach rechts, so wie der Klang
hindurchgeht:

- **Eingänge**, dieselben wie in Ihrer Liste EINGÄNGE. Ein Kanalzug gehört zum
  Eingang, nicht zum Sound; er bleibt also, wo Sie ihn hinstellen, während Sounds
  und Songs wechseln;
- **Gruppen**, die Gruppen, die Sie angelegt haben (siehe unten);
- **Klick**, der Pegel des Klicks und des Einzählers;
- **Geteilte Effekte**, zum Beispiel ein Hall, den jeder Eingang nutzen kann.
  **Genutzt von:** nennt die Eingänge, die ihn gerade nutzen, über ihren eigenen
  Regler oder über den Sound, den sie spielen; darunter der Effekt selbst; **Je
  Eingang...** zeigt nebeneinander, wie viel jeder Eingang davon bekommt; dann
  der Fader, wie laut der Effekt ist; und ganz unten **Auf Main**, der Ausgang,
  auf dem er spielt: Drücken Sie ihn, um einen anderen zu wählen. Der Fader ist
  sein Pegel dort und sonst nirgends: Jeder Monitormix hört den Effekt auch, mit
  einem eigenen Pegel. Einer, der noch kein Plugin hat, zeigt nur **Effekt
  wählen** und **Entfernen...**, und kein Eingang bietet ihn an. Jeder hat eine
  Farbe, dieselbe an jedem Regler für ihn, und wer auf einen Regler zeigt, sieht
  dessen Kanalzug aufleuchten;
- **Ausgänge**, die Lautstärke jedes Ausgangs, mit seinen Master-Effekten. Unter
  seinem Namen steht, wofür er da ist und auf welchen Kanälen des Interfaces er
  spielt: **Hauptmix**, der erste, ist, was das Publikum hört; ein **Monitormix**
  hört jeden Eingang mit eigenen Pegeln; ein **Zusatzausgang** spielt nur, was an
  ihn geschickt wird. In Bernstein: Ein anderer Ausgang spielt auf denselben
  Kanälen, und man hört beide zusammen. Die Schaltfläche ganz unten ist **Mix
  öffnen** bei einem Monitormix, die zu seinem Reiter führt, oder **Einrichten** für die Kanäle des Ausgangs, sein Lautstärkepedal, und um ihn zu
  einem Monitormix zu machen.

**Der Kanalzug eines Eingangs**, von oben nach unten:

- **der Sound, den er spielt.** Drücken Sie darauf, und die Instrumente dieses
  Sounds stehen neben dem Eingang, jedes mit einem Fader, einem Schalter **An**
  und **Öffnen** (und bei einem Audioeingang sein **Eingangspegel**). Noch
  einmal drücken räumt sie weg. Sie wechseln mit dem Sound;
- **EINGANGSEFFEKTE** (*jeder Sound*) und **SOUND-EFFEKTE** (*dieser Sound*). Die
  des Eingangs bleiben auf jedem Sound; die des Sounds gehören zu dem, der gerade
  spielt, und wechseln mit ihm. (Ein Keyboard geht zuerst durch die Effekte
  seines Sounds und zuletzt durch seine eigenen, ein Mikrofon oder eine Gitarre
  zuerst durch die eigenen.) Werden die Instrumente des Sounds gezeigt, hat das
  einzige Instrument eines Sounds dieselbe Liste; bei mehreren zeigt jedes seine
  **INSTRUMENTEFFEKTE** (*nur dieses*), und die stehen auch oben bei denen des
  Sounds. Ein Klick auf den Namen öffnet den Effekt, ein Klick auf sein Licht
  umgeht ihn. **+ Effekt** fügt eines Ihrer Plugins hinzu. Ein Rechtsklick hat die
  Reihenfolge, das Entfernen und alle Effekte in einem Fenster, wo ein Pedal
  lernen kann, einen zu schalten;
- **GETEILTE EFFEKTE**, ein Regler für jeden: wie viel dieser Eingang davon
  bekommt. Der Effekt selbst sitzt auf seinem eigenen Kanalzug (siehe unten);
- **Gruppen**, in denen er ist, sobald es welche gibt;
- **Pan**, sein Platz von links nach rechts. Doppelklick für die Mitte;
- **der Fader**, wie laut der Eingang im Hauptmix ist. Seine geteilten Effekte
  folgen ihm: Wer eine Gesangsstimme herunterzieht, zieht also auch ihren Hall
  herunter. Die Monitormixe folgen ihm nicht: Die Gitarre für das Publikum leiser
  zu machen, lässt sie am Schlagzeug, wo sie war;
- **Mute**, ebenfalls für den Hauptmix: Es schaltet den Eingang dort stumm, und
  seine geteilten Effekte mit ihm. Die Monitormixe behalten ihn; wer singt und
  zwischen den Songs stummgeschaltet ist, hört sich also weiterhin;
- **Solo** (siehe unten).

Ein niedriger Mixer hat dafür keinen Platz und legt die Effekte und die geteilten
Effekte hinter je eine Schaltfläche: Drücken Sie **Volle Größe**, um sie an den
Kanalzügen zu haben.

**Ein eigener Effekt oder ein geteilter?** Ein Effekt am Eingang ist für diesen
allein, und sein ganzer Klang geht hindurch: ein EQ, ein Kompressor, ein Gate.
Einen geteilten Effekt nutzt die ganze Band, einen Hall oder ein Delay: Jeder
Eingang nimmt davon so viel, wie er will, es gibt einen einzustellen statt acht,
und die Band klingt, als wäre sie in einem Raum.

**Die geteilten Effekte eines Eingangs.** Jeder Eingang hat für jeden
[geteilten Effekt](#geteilte-effekte-ein-hall-für-alle-sounds) einen Regler, mit
dem Namen des Effekts und seiner Menge. Ziehen Sie ihn nach oben oder unten; ein
Doppelklick schaltet ihn aus. Er gehört zum Eingang, eine Stimme behält ihren
Hall also auf jedem Sound, und was ein Sound unter seinen eigenen **GETEILTEN
EFFEKTEN** nutzt, kommt dazu. Er folgt dem Fader, der Hall geht also mit der
Stimme herunter, und er folgt dem Panorama. Mit einem Rechtsklick wählen Sie
**Fest**: Dann bleibt der Effekt, wie er ist, wenn sich der Fader bewegt, in der
Mitte, und der Regler zeigt *(fest)*. **Mute** schaltet beide stumm. Gibt es noch
keinen geteilten Effekt, fragt **+ Geteilter Effekt**, welchen Effekt Sie wollen,
legt den ersten an und gibt diesem Eingang etwas davon. Einer ohne Plugin hat
hier keinen Regler und ist nicht zu hören; auf seinem Kanalzug unter **Geteilte
Effekte** geben Sie ihm eines. Schalten Sie den Effekt mit seinem Lämpchen aus,
verstummt er, und nur der eigene Klang der Eingänge bleibt.

Um einen Effekt für die ganze Band einzustellen, drücken Sie **Je Eingang...** auf
seinem Kanalzug. Der erste Fader ist, wie laut der Effekt ist, die anderen sind,
wie viel jeder Eingang davon bekommt. Der Knopf unter jedem zeigt **Folgt**,
solange der Effekt mit dem Fader dieses Eingangs leiser wird; ein Klick macht
daraus **Fest**. **Zurück zu Main** führt wieder zum Mix. Die Mengen sind in jedem
Song dieselben.

**Die Monitormixe auf den Fadern.** Jeder Ausgang, der ein Monitormix ist (siehe
[Monitormixe](#monitormixe-für-jeden-der-eigene-mix-auf-den-in-ears)), hat einen
Reiter. Drücken Sie den fürs Schlagzeug, und die Fader werden zu den Ohren am
Schlagzeug: zuerst der eigene Pegel des Mixes, dann ein Fader für jeden Eingang,
den Backing-Track, jeden geteilten Effekt und den **Klick**, so wie sie dort zu
hören sind. Nichts, was Sie in dieser Ansicht bewegen, ändert den Hauptmix. Der
Klick steht in jedem Mix anfangs auf aus: Ziehen Sie ihn für alle hoch, die ihn
wollen, so laut, wie sie ihn wollen. (Der Ausgang, auf dem ein Song seinen Klick
schon spielt, bekommt ihn weiterhin mit dem Pegel des Faders **Klick**.) Jeder
Fader ist der Pegel des Eingangs auf diesen Ohren, gemessen daran, wie er nach
seinen eigenen Effekten und vor seinem Fader im Hauptmix klingt: 0 dB heißt, so
wie er ankommt. Die Anzeige daneben zeigt, was den Mix erreicht. Ein Monitormix
ist in jedem Song derselbe.

**Hauptmix hören**, unter dem eigenen Pegel des Monitormixes, legt den Hauptmix
auf diese Ohren: Solange es an ist, spielen sie genau das, was den ersten Ausgang
verlässt, samt Master-Effekten, in ihrer eigenen Lautstärke, und nicht ihren Mix.
Damit prüfen Sie von der Bühne aus, was das Publikum hört; es wird nie
gespeichert, und Ausschalten bringt den Mix zurück. Ein Tablet mit eigenem
Monitormix hat denselben Schalter oben in **Mein Mix**.

**Solo.** Mit **Solo** an einem Eingang hören Sie ihn allein, und mehrere können
gleichzeitig auf Solo stehen. Wo Sie ihn hören, wählen Sie unter **Mehr...**
unten rechts, in **Solo auf**. Bleibt es beim Hauptmix, verstummt dort jeder
andere Eingang, solange das Solo an ist; das ist etwas für den Soundcheck und
nicht für einen Auftritt. (Der Backing-Track und die Monitormixe laufen weiter.)
Zeigt es stattdessen auf einen Ausgang -- einen, den Sie für Ihren Kopfhörer
angelegt haben --, spielt dieser Ausgang die Solo-Eingänge für sich, so wie sie
vor ihren Fadern klingen, und der Hauptmix ändert sich überhaupt nicht; steht
nichts auf Solo, spielt er wieder, was er normalerweise spielt, und **Solo auf:**
ganz unten sagt, welcher Ausgang es ist. **Solos aufheben** erscheint, solange
etwas auf Solo steht. Solos werden nie gespeichert, ein Setup kann sich also nicht
mit einer halb stummen Band öffnen.

**Gruppen.** **+ Hinzufügen** neben den Reitern, dann **Gruppe** legt einen Fader
und ein **Mute** über mehrere Eingänge: die Stimmen, das Schlagzeug, alle außer
dem Gesang für die Ansagen zwischen den Songs. Sie fragt gleich nach einem Namen
und welche Eingänge dazugehören. Ihr Kanalzug listet sie auf, und **Eingänge...**
dort ändert sie; ebenso **Gruppen** an jedem Eingang. Ein Eingang kann in mehreren
sein. Der Fader einer Gruppe kommt zu den eigenen der Eingänge hinzu, und ihr Mute
schaltet sie alle auf einmal stumm, im Hauptmix. Rechtsklick auf den Namen einer
Gruppe entfernt sie. Es ist Platz für acht.

**Der eigene Mix eines Songs.** Die Fader und Mutes des Hauptmix sind für den
ganzen Auftritt dieselben, bis ein Song eigene braucht: Jemand anderes singt die
Hauptstimme, die Akustiknummer braucht leisere Drums. Wählen Sie den Song, haken
Sie neben den Reitern **Eigener Mix dieses Songs** an und stellen Sie die Eingänge
und Gruppen dafür ein. Die Zeile dort sagt dann, dass die Fader nur für diesen
Song gelten. Von da an fährt der Mixer jedes Mal dorthin, wenn dieser Song gewählt
wird, und kehrt beim nächsten Song ohne eigenen Mix zum Mix des Auftritts zurück.
Was Sie bewegen, während der Song aktiv ist, wird nur für diesen Song behalten;
nehmen Sie das Häkchen weg, und der Song spielt wieder auf dem Mix des Auftritts.
Panorama, Monitormixe und der Pegel des Klicks bleiben für jeden Song, wie sie
sind. Ein als Datei geteilter Song lässt seinen Mix zurück, weil der die Eingänge
dieses Setups benennt.

**Mehr...** unten rechts enthält, was man nur ab und zu braucht: **Solo auf**,
**Rückkopplung suchen** und **Auch jeden Eingang aufnehmen**. Was eingeschaltet
ist, steht daneben, zum Sehen und zum Ausschalten.

**Rückkopplung suchen**, unter **Mehr...**, hört jedes Mikrofon und jeden Audioeingang
auf ein Pfeifen ab: einen gleichmäßigen, schmalen Ton, der sich klar von allem
ringsum abhebt -- denn so klingt eine Rückkopplung, wenn sie beginnt. Hört es
eine, sagt eine rote Schaltfläche, wo -- *Vocals pfeift bei 2.51 kHz: absenken* --,
und ein Druck darauf setzt an diesem Eingang eine schmale Absenkung von 12 dB
auf diese Frequenz, vor seinen Effekten, sodass der Hauptmix und jeder
Monitormix davon befreit sind. Pfeift es dort immer noch, macht ein weiterer Druck dieselbe
Absenkung 6 dB tiefer. Um einen Raum vor dem Auftritt einzupfeifen, schalten Sie
es ein, ziehen Sie die Mikrofone langsam hoch und senken Sie jedes Pfeifen ab,
sobald es gemeldet wird. **Absenkungen...** führt die gemachten Absenkungen auf,
jede lässt sich wieder zurücknehmen; ein Eingang fasst bis zu sechs, und sie
werden mit dem Setup gespeichert. Ein gehaltener Ton einer Flöte, ein Pfiff oder
ein reiner Synth-Ton kann wie eine Rückkopplung aussehen: Abgesenkt wird nichts,
bevor Sie die Schaltfläche drücken.

**Auch jeden Eingang aufnehmen**, unter **Mehr...**, macht aus einer Aufnahme eine
Mehrspuraufnahme: siehe [Den Gig aufnehmen](#den-gig-aufnehmen).

Die Fader der Instrumente sind dieselben Pegel wie überall sonst, es gibt dort
also nichts Neues zu lernen: Bewegen Sie einen Fader, und der **Pegel** des
Instruments bewegt sich mit, und solange ein Song mit Teilen aktiv ist, gilt die
Änderung für den Teil, wie im Hauptfenster. Das Fenster folgt Ihnen, wenn Sie
Sounds wechseln. Doppelklicken Sie auf einen Fader für 0 dB, oder tippen Sie
darunter eine Zahl ein. Eine Anzeige ist grün, ab -9 dB gelb und im letzten
Dezibel rot, mit Marken bei -6, -12, -24 und -48 dB. Ein Strich hält anderthalb
Sekunden lang den lautesten Wert, und das kleine Licht darüber geht an, wenn die
Anzeige oben anstößt, und bleibt an, bis Sie darauf klicken; ein Eingang, der
übersteuert hat, während Sie wegsahen, ist also noch zu erkennen. Die Anzeige
einer Gruppe ist der lauteste ihrer Eingänge.

## Songs und Setlists

*Im Video:* [Songs Deep Dive](https://youtu.be/vR5yD0FFda8) zeigt dieses Kapitel
und die folgenden -- Teile, Notenblätter, Backing-Tracks und Setlists -- im
Spiel.

Ein **Song** ist der Moment, in dem die Band zu spielen beginnt: ein Sound auf
jedem Keyboard, im richtigen Tempo. Eine **Setlist** ist die Reihenfolge, in der
die Songs kommen. Ohne diese Ebene heißt ein Stück beginnen: Upper 002 wählen,
dann Lower 001, dann das Tempo -- drei Handgriffe, im falschen Moment.

Der Songs-Bereich ist ganz links: oben alle Songs unter **SONGS**, darunter
unter **SETLIST** die Reihenfolge der gewählten Setlist. **Songs** in der
Symbolleiste blendet ihn aus und ein.

Die Zeile jedes Songs zeigt seinen Namen, dann sein Tempo, einen Sound je
Keyboard (*002 Rhodes   001 Bass*), *♪ Notenblatt*, wenn er eines hat, oder
*(noch keine Sounds gespeichert: Erfassen drücken)*. Während der Backing-Track
eines Songs eingelesen wird, steht in der Zeile neben **Play** *lädt*.

### Einen Song anlegen

Stellen Sie zuerst alles richtig ein: Wählen Sie den Sound auf jedem Keyboard,
stellen Sie das Tempo ein. Dann drücken Sie **+ Neuer Song**. Der Dialog zeigt genau, was
gleich gespeichert wird, und fragt nach einem Namen.

Das ist die ganze Idee -- ein Song merkt sich, was geladen war, als Sie ihn
erfasst haben, statt von Hand ausgefüllt zu werden. Um zu ändern, welche Sounds
ein Song benutzt: Wählen Sie den Song aus, stellen Sie jedes Keyboard auf den
gewünschten Sound, drücken Sie **Erfassen**. Gespeichert wird, was jedes
Keyboard gerade spielt, dazu Tempo und Transponierung (ein Song, dessen
Transponierung das Notenblatt bewegt, behält seine eigene), und die Statuszeile
sagt, was gespeichert wurde. Hat der gespielte Song Teile, heißt die
Schaltfläche **Teil erfassen** und speichert in den aktuellen Teil, denn der Song
spielt, was seine Teile enthalten. Ist der ausgewählte Song nicht der, der
gerade gespielt wird, fragt sie vorher nach.

Ein Song enthält eine **Programmnummer je Eingang**, keine Kopie der Plugins.
Wenn Sie also Sound 002 bearbeiten, ändert das jeden Song, der ihn benutzt: eine
einzige Stelle, um einen Sound zu verbessern. Ein Eingang, den der Song nicht
nennt, wird in Ruhe gelassen, und genau das wollen Sie für ein Keyboard, das Sie
in diesem Stück nicht benutzen. **Bearbeiten...** legt das je Keyboard fest:
Wählen Sie **In Ruhe lassen: behalten, was gerade gewählt ist**, und Erfassen
belässt es dabei.

- **Bearbeiten...** öffnet den Song: **Name**, **Bühnennotizen**, **Tempo**,
  **Transponierung**, **Notiert in** und **Skala**, **Die Transponierung
  bewegt** und **Speichern**.
- **Bühnennotizen** sind freier Text, der auf dem Tablet unter dem Song steht,
  während er gespielt wird -- die Tonart, ein Einzähler, „auf die Bläser-Stabs
  achten“: was immer Sie auf eine Setlist aus Papier schreiben würden.
- Ein leeres **Tempo** heißt „das Tempo in Ruhe lassen“, und das ist nicht
  dasselbe wie null. Nehmen Sie das für einen Song, dessen Tempo das ist, was
  Sie zuletzt getippt haben.
- **Notiert in** und **Skala** sind die Tonart des Songs, wie er notiert ist --
  D-Dur, natürliches a-Moll: die Tonart seines Akkordblatts und der Stimmen, die
  Sie gemacht haben. Wählen Sie den Song, kommt jeder Effekt **Skala** und
  **Lauf**, der der Tonart des Songs folgt (das tun alle, sofern Sie nicht in
  der Zeile eine Tonart wählen), in die Tonart, die erklingt. Ein Akkordblatt,
  das seine Tonart nennt (`{key: G}`), wird in der Tonart des Songs gezeigt.
  *Keine* lässt jeden Effekt in seiner eigenen Tonart und jedes Notenblatt wie
  notiert.
- **Transponierung** ist, wie weit von der notierten Tonart entfernt der Song
  heute Abend gespielt wird -- einen Ganzton tiefer für den Gesang: notiert in
  C, gespielt in A#, -2. Den Song zu wählen wendet sie an. **Die Transponierung
  bewegt** sagt, was sie bewegt:
  - **Die Keyboards** (wie früher bei jedem Song): Das Notenblatt bleibt wie
    notiert, Sie spielen die Griffe, die Sie kennen, und die Keyboards klingen
    tiefer.
  - **Das Notenblatt**: Es wird in der gespielten Tonart gezeigt, A#, und die
    Keyboards spielen, wie sie sind -- für alle, die vom Blatt spielen und nicht
    aus den Händen. Das braucht eine notierte Tonart und ein Akkordblatt mit
    einer Zeile `{key:}`; ein Song ohne beides bewegt immer die Keyboards, in
    Halbtönen.

  In beiden Fällen spielen die Effekte Skala und Lauf in A#, und ein
  Backing-Track, der auf **Dateien mittransponieren** steht, bewegt sich um die
  Transponierung mit.
- **Tonart...** neben **Noten...** macht dasselbe in einem kleinen Feld, für den
  ausgewählten Song: die notierte Tonart, die Tonart unter **spielen in** (oder **-**
  und **+**, je einen Halbton; **Zurück zur notierten Tonart** hebt sie auf) und
  was die Verschiebung bewegt. Jede Änderung gilt sofort, das ist also der
  schnelle Weg, einen Song beim Gig zu verschieben. Die Schaltfläche zeigt die
  Tonart: *Tonart: A# (C -2)*.
- Auf dem Tablet steht die Tonart unter dem laufenden Song; **tippen Sie sie
  an**, um vom Notenständer aus dasselbe zu wählen -- die notierte Tonart und
  Skala, die Tonart, in der gespielt wird, **-** und **+**, **Zurück zur
  notierten Tonart** und **Die Keyboards** oder **Das Notenblatt**, wenn der
  Song ein Notenblatt hat, das sich bewegen lässt. Effekte und Notenblatt folgen
  sofort, und der Laptop ebenso.

  *Im Video:* [Play a Song in Another Key Tonight](https://youtu.be/_MVvn1iuYhE)
  verschiebt einen Song vom Tablet aus nach Es, verschiebt stattdessen das
  Notenblatt und nimmt die Backing-Tracks mit.

- **Song suchen** über der Liste engt sie beim Tippen ein -- nach Name, nach
  Bühnennotizen oder nach dem, was der Song lädt („kontakt“, „002“) --, für eine
  Liste, die zum Scrollen zu lang geworden ist. Escape leert das Feld; die
  Auswahl folgt dem Song.
- **Löschen...** löscht den ausgewählten Song und sagt vorher, aus wie vielen
  Setlists er genommen wird. Das lässt sich nicht rückgängig machen.
- **Rechtsklick auf einen Song**, in beiden Listen, öffnet ein Menü, das ihn nicht
  spielt: **Bearbeiten...**, **Song duplizieren**, ihn an den Anfang oder ans Ende
  der Setlist setzen, ihn herausnehmen und **Song löschen...**. Auch die
  Pfeiltasten wählen einen Song, ohne ihn zu spielen; **Eingabe** spielt ihn.
- **▲ ▼** neben der Songliste ordnet sie um. Setlists spielen weiter ihre eigene
  Reihenfolge: Sie folgen dem Song, nicht seiner Position.
- **Noten...** sind die Notenblätter des Songs: eines öffnen, **Neues
  Akkordblatt...**, **Datei anhängen...** und **Entfernen** (siehe *Notenblätter auf dem Notenständer*). **Teile und Backing-Track...** öffnet das eigene Fenster
  des Songs: seine Teile -- Strophe, Refrain, Solo -- und was jedes Keyboard in
  jedem davon spielt (siehe *Teile*), und darunter seinen Backing-Track, falls
  er einen hat: die Audio- und MIDI-Dateien, mit den Teilen auf einer Zeitleiste
  (siehe *Backing-Tracks*).

### Eine Setlist anlegen

**Setlist...** ist das Menü für Setlists: Die vorhandenen stehen unter
**Setlists** -- klicken Sie eine an, um sie zur aktiven Setlist zu machen --,
dann kommen **Neue Setlist...**, **Diese Setlist umbenennen...**,
**Diese Setlist duplizieren**, **Diese Setlist nach oben**, **Diese Setlist nach
unten** und **Diese Setlist löschen...** (mit Rückfrage; die Songs selbst bleiben
erhalten).

**Ziehen Sie einen Song** aus **SONGS** an seinen Platz in der Setlist, oder eine
Zeile der Setlist an einen anderen Platz: Eine Linie zeigt, wo sie landet. Oder
wählen Sie einen Song aus: **Zur Setlist hinzufügen** setzt ihn ans Ende, **▲ ▼**
neben der Setlist ordnen sie, und **Herausnehmen** nimmt ihn aus der Setlist,
ohne den Song zu löschen.

Setlists lassen sich auch vom Tablet aus anlegen, ordnen, kopieren und löschen:
**Bearbeiten** neben seinem Suchfeld (siehe *Setlist* unter *Das Tablet*).

Ein Song kann in mehr als einer Setlist vorkommen, und in derselben mehr als
einmal -- Zugaben kommen vor.

### Eine Setlist spielen

Klicken Sie auf einen Song, um ihn zu laden: jeder Eingang, den er nennt, und
sein Tempo, alles auf einmal. Ein Klick in **SETLIST** verschiebt auch die
Position, von der aus die Fußschalter weiterschalten; ein Klick in **SONGS**
lädt den Song, ohne sie zu verschieben. Während ein Song von außerhalb der
Setlist spielt, ist der Song, zu dem **Nächster Song** führt, mit **NÄCHSTER**
markiert. Auch wenn Sie den gespielten Song aus der Setlist nehmen, bleibt Ihr
Platz erhalten: **Nächster Song** macht dort weiter, wo er stand.

Ein Klick auf den Song, der mit laufendem Backing-Track bereits spielt, bewirkt
nichts, damit ein versehentlicher Klick ihn nicht von vorn beginnt: Drücken Sie
zuerst **Stopp**. **Voriger Song** und **Nächster Song** über der Setlist
schalten durch sie.

Einen Song zu laden ist ein Programmwechsel auf jedem Eingang, den er nennt;
**Ausklang** und gehaltene Noten verhalten sich also so, wie wenn Sie einen
Sound von Hand wechseln: Nichts wird mitten im Ton abgeschnitten. Den Sound auf
einem Keyboard zu wechseln ändert den Song nicht.

Zwei Fußschalter tun dasselbe. **Pedale...** lernt sie an: Drücken
Sie in den Zeilen **Nächster Song** und **Voriger Song** auf **Lernen...**, dann
auf das Pedal, statt nachzuschlagen, was es sendet, und auf **OK**
(**Vergessen** löscht eine Zuordnung). Sie funktionieren unabhängig
davon, was geladen ist und auf welchem Eingang sie ankommen, und sie sagen in
der Statuszeile, wo Sie sind („2/8 Green Onions“), denn ein Pedal selbst gibt
keine Rückmeldung. Am Ende bleibt das Weiterschalten stehen, statt wieder beim
ersten Stück anzufangen. Dieselbe Liste lernt Pedale für **Nächster Teil /
Vamp-Ende**, **Backing-Track Start / Stopp** und **Tempo tippen**. Das Pedal für
den nächsten Teil ist das, von dem man beim Spielen lebt: Es schaltet durch die
Teile des Songs -- mit einem Backing-Track in dem Moment, den der Song festlegt
(Ende des Teils, nächster Takt oder nächster Schlag) -- und beendet einen Vamp.

Auf dem Tablet ist der Tab Setlist dasselbe vom Notenständer aus -- siehe *Das
Tablet*.

### Einen Song an jemand anderen weitergeben

**Teilen...** neben dem Suchfeld im Songs-Bereich enthält **„...“ als Datei zum
Verschicken speichern...**; das speichert den ausgewählten Song als eine einzige
Datei: die Sounds, die jedes Keyboard spielt, die Teile, das Tempo, die Tonart
und die Notizen des Songs und jedes Notenblatt darin. Schreiben Sie etwas dazu,
wenn Sie mögen, und welches Keyboard den Song trägt. Der Dialog führt auf, was
hineinkommt, und sagt, was nicht mitkann: die Aufnahmen des Backing-Tracks, die
geteilten Effekte des Setups, die Sounds eines Audioeingangs und Nachrichten an Ihre
eigenen MIDI-Geräte.

**Teilen... ▸ Song-Datei öffnen...** öffnet eine, oder ziehen Sie die Datei auf
den Songs-Bereich. StageRig nennt jedes Plugin, das hier fehlt, und fragt,
welches Ihrer Keyboards welche Stimme spielt. Nichts, was Sie haben, wird
ersetzt: Die Sounds kommen auf leere Plätze, die Notenblätter neben Ihre eigenen
und der Song ans Ende der Liste. Nehmen Sie ihn in eine Setlist auf wie jeden
anderen.

**Wenn Sie weniger Keyboards haben als der Song.** Legen Sie zwei Stimmen auf
ein Keyboard und wählen Sie, wie Sie sie spielen:

- **Keyboard teilen** -- beide zugleich, eine Stimme unter jeder Hand. Wählen
  Sie, welche nach links kommt und wo die rechte Seite beginnt. Eine Seite, die
  außer Reichweite landet, lässt sich um Oktaven verschieben, und das Haltepedal
  kann beide Seiten halten oder nur eine.
- **Eine Stimme spielen** -- die andere wird weggelassen.
- **Abwechseln** -- aus jedem Teil des Songs werden zwei, einer für jeden Sound.
  **Nächster Teil**, auf einer Schaltfläche oder einem Fußschalter, geht vom
  einen zum anderen.

**Über die Community-Bibliothek.** **Teilen... ▸ Songs in der
Community-Bibliothek suchen...** führt die Songs auf, die andere geteilt haben,
jeweils mit Tempo, Tonart, Teilen und Notenblättern; **Zu meinen Songs
hinzufügen...** öffnet einen genau so, wie eine Song-Datei sich öffnet.
**Teilen... ▸ „...“ in der Community-Bibliothek teilen...** stellt den
ausgewählten Song für alle dort ein. Geben Sie an, von wem er ist und was für
ein Song es ist, und wählen Sie, ob auch seine Notenblätter mitgehen. Zum Teilen
ist dieselbe Anmeldung nötig wie beim Teilen eines Sounds, und Sie können den
Song wieder herausnehmen. Die Songs stehen auch auf der Website, unter
[stagerig.org](https://stagerig.org/library.html#songs), wo alle sie durchsehen
und herunterladen können.

Danach ist es alles ganz normales StageRig: Ändern Sie den Split, die Pegel oder
die Teile wie in einem eigenen Song. Ob das Pedal ein Instrument hält, steht im
Menü der Kanäle, auf die es hört (**Vom Sustain-Pedal gehalten**).

### Teile: die Abschnitte eines Songs

Ein Song ist selten von Anfang bis Ende ein einziger Sound: Die Strophe will das
Klavier allein, der Refrain das Pad darunter, das Solo einen Lead darüber. In
StageRig hat ein Song **Teile**, und der aktive Song geht sie der Reihe nach
durch: über **Nächster Teil** im Songs-Bereich, einen Fußschalter (**Regler ▸
Nächster Teil / Vamp-Ende**), die nummerierten Schaltflächen unter der
Transportleiste des Bereichs, die Tasten am Keyboard selbst oder das Tablet. In
einem von Hand gespielten Song kommt jeder Wechsel in dem Moment, in dem Sie ihn
verlangen; in einem Song mit Backing-Track kommt er dort, wo der Song es sagt --
am Ende des Teils, beim nächsten Takt oder beim nächsten Schlag (siehe *Wann ein Teilwechsel greift*). So oder so klingen die Tasten, die Sie halten, weiter.

**Teile und Backing-Track...** unter der Songliste öffnet sie, oben im Fenster
des Songs. Aufgebaut wird ein Song von den Tasten aus: Stellen Sie jedes
Keyboard für den ersten Teil ein, drücken Sie **+ Teil hinzufügen**; stellen Sie
sie für den nächsten Teil ein, fügen Sie noch einen hinzu. Ein Teil enthält für
jedes Keyboard seinen Sound, jedes Instrument dieses Sounds an oder aus und mit
seinem Pegel und jeden seiner Effekte an oder umgangen; ein einziger Sound kann
also den ganzen Song tragen: Legen Sie Klavier, Pad und Streicher hinein,
schalten Sie das Pad aus und fügen Sie die Strophe hinzu, schalten Sie es ein,
nehmen Sie das Klavier zurück und fügen Sie den Refrain hinzu. Ein Song in zehn
Teilen braucht einen Sound, nicht zehn. Dasselbe gilt für einen Sound, den Sie
in vielen Songs benutzen: ein B3-Sound mit einem Amp-Simulator darauf, der Amp
umgangen in den Songs, die ihn clean wollen, an in denen, die ihn verzerrt
wollen, und der Teil entscheidet. Im Fenster hat jeder Teil **Los** (jetzt
dorthin gehen), **Erfassen** (ihn zu dem machen, was gerade spielt, seine
übrigen Aktionen behalten; danach heißt die Schaltfläche **Rückgängig** und
stellt wieder her, was der Teil enthielt), **Aktionen...** (eine Stimme des Backing-Tracks
stumm, ein Cue an ein Lichtpult oder einen Hardware-Synth, oder jedes Instrument
und jeder Effekt von Hand) und **▲**, um ihn nach oben zu schieben (ein Teil
eines Backing-Tracks hat dort stattdessen seine Zeit und ein Häkchen **Vamp**);
klicken Sie auf einen Namen, um ihn zu ändern. Wer den Song betritt, betritt
seinen ersten Teil, und der laufende Teil leuchtet.

**Eine Taste, ein Pad oder Pedal für jeden Teil.** Wenn Sie erst im Moment
entscheiden, was als Nächstes kommt, hilft das Durchschalten der Reihe nach
nicht. Klicken Sie neben einem Teil auf **Lernen...**, drücken Sie, was Sie
dorthin bringen soll, dann **OK**: ein Pad, einen Knopf, einen Fußschalter -- oder, auf einem
Keyboard, das nichts davon übrig hat, eine Taste, die Sie in diesem Song nicht
spielen, zum Beispiel die tiefsten. Von da an führt sie direkt zu diesem Teil,
aus jedem anderen. Das tut sie nur, solange der Song aktiv ist: Eine Taste, die
einem Teil gegeben wurde, klingt nicht, und ein Keyboard mit Lichtern zeigt sie
in Gelb, am hellsten für den laufenden Teil. In jedem anderen Song ist sie
wieder sie selbst. Auch die Programmtasten eines Keyboards lassen sich anlernen,
was immer unter **Programmwechsel wählen** eingestellt ist. Die Schaltfläche
zeigt, was gelernt wurde; klicken Sie darauf, um etwas anderes zu lernen oder es
zu vergessen. Ist auch keine Taste übrig, hat das Tablet eine Schaltfläche für
jeden Teil, mit Namen.

**Blenden.** Normalerweise setzt ein Teil jedes Instrument sofort dorthin, wo es
hingehört. Wählen Sie im Feld **Ohne Blende** des Teils eine Zeit (1, 2, 4, 8
oder 16 Sekunden), und die Instrumente gleiten beim Betreten des Teils dorthin:
Eines, das der Teil einschaltet, blendet ein, eines, das er ausschaltet, blendet
aus, wobei die gehaltenen Noten weiterklingen, und ein Pegel, der sich ändert,
bewegt sich weich. Ein Pad, das unter dem letzten Refrain anschwillt, oder
Streicher, die durch das Outro verklingen, sind ein Teil mit Blende. Es sind die
Pegel der Instrumente, die blenden; Effekte und Sounds schalten weiterhin sofort
um.

Was ein Teil mit einem Instrument oder Effekt macht, gilt nur für den Teil: Der
gespeicherte Sound wird durch das Spielen nie verändert, und wer den Sound auf
anderem Weg wählt -- aus der Liste, mit einem Pedal, mit den Tasten am Keyboard --,
spielt ihn wie gespeichert. Die Zeilen der Instrumente, die Zeilen der Effekte,
der Bereich Bühne und das Tablet zeigen, was gerade spielt. Ein Instrument oder
einen Effekt ein- oder auszuschalten oder einen Pegel zu ändern, während ein
Song mit Teilen aktiv ist, gilt ebenfalls für diesen Teil: Die Statuszeile sagt
das, der gespeicherte Sound (und jeder andere Song, der ihn benutzt) bleibt
unverändert, und der Teil behält es, sobald Sie sein **Erfassen** drücken, oder **+
Teil hinzufügen** in einem von Hand gespielten Song (bei einem Backing-Track
markiert **+ Teil hinzufügen** einen neuen Teil dort, wo der Track gerade ist,
und der enthält nichts, bis sein **Erfassen** gedrückt wird). Ist kein Song mit
Teilen aktiv, ändert derselbe Schalter den Sound selbst. Ein Teil behält, womit
er erfasst wurde, bis Sie wieder sein **Erfassen** drücken.

**Programmwechsel wählen den Teil**, unter den Teilen im Fenster des Songs und
unter **Optionen**, lässt die Patch-Tasten eines Keyboards durch Teile schalten
statt durch Sounds (oder **Programmwechsel wählen den Song** durch die Setlist);
der nächste Abschnitt sagt genau, was ein Programmwechsel jeweils bewirkt.

Ein Song mit Backing-Track läuft nach der Uhr des Tracks: Dasselbe Fenster zeigt
über den Teilen eine Zeitleiste der Dateien, jeder Teil beginnt an einer Zeit
darauf (siehe *Teile auf der Zeitleiste, und Vamps*), und ein verlangter Teil
kommt am Ende des laufenden Teils, beim nächsten Takt oder beim nächsten Schlag,
wie es die Einstellung **Ein gewählter Teil beginnt** des Songs sagt (siehe
*Wann ein Teilwechsel greift*). Erfassen und Aktionen funktionieren genauso wie
bei einem von Hand gespielten Song.

### Was ein Programmwechsel ändert

*Im Video:* [Program Changes: a Sound, the Part, or the
Song](https://youtu.be/IduFAPcfQls).

Ein MIDI-Programmwechsel (Program Change) ist die Nummer, die ein Keyboard
sendet, wenn Sie eine seiner Patch- oder Programmtasten drücken (oder mit seinen
Tasten +/- weiterschalten). In StageRig wählt er eines von drei Dingen, und eine
einzige Einstellung entscheidet, welches, für das ganze Setup: **Programmwechsel
wählen einen Sound**, **Programmwechsel wählen den Teil** oder **Programmwechsel
wählen den Song**. Die Einstellung steht unter **Optionen ▸ Eingänge**, und
dieselbe steht im Fenster jedes Songs unter den Teilen. Was immer er wählt, die
Statuszeile sagt, was er bewirkt hat -- *Keys, Programmwechsel 2 (3 auf den
meisten Geräten): Teil 3, Refrain* --, die eigene Patchnummer eines Geräts lässt
Sie also nie im Unklaren.

Ein Programmwechsel kann von jedem Eingang kommen, nicht nur von einem Keyboard:
Auch die Schalter eines MIDI-Fußcontrollers senden welche, und Songs auf diese
Weise vom Boden aus zu wählen ist üblich.

**Ein Sound (die Voreinstellung): der Sound dieses Keyboards, 000-127.**
Programm 12 vom oberen Keyboard stellt das obere Keyboard auf seinen Sound 012,
genau wie die Wahl von 012 in der Liste SOUNDS. Die anderen Keyboards spielen
weiter, was sie spielen, der Song und sein Teil bleiben, wo sie sind, und ein
Backing-Track läuft weiter. So verhält sich ein Hardware-Synth, und es ist die
richtige Wahl, wenn Sie in Sounds denken: Jedes Keyboard hat 128, und Sie rufen
sie mit der Nummer auf.

**Der Teil: der Teil des aktiven Songs, auf jedem Keyboard.** Programm 1 geht
zum ersten Teil des Songs, 2 zum zweiten und so weiter -- auf allen Keyboards
zugleich, denn ein Teil sagt, was jedes Keyboard spielt. Es spielt keine Rolle,
welches Keyboard ihn gesendet hat. Dieselben Patch-Tasten bedeuten dann Intro,
Strophe, Refrain in jedem Song, der gerade aktiv ist. Ist kein Song aktiv oder
hat er keine Teile, wählt ein Programmwechsel stattdessen einen Sound. In einem
Song mit Backing-Track verlangt er den Teil so, wie **Los** es tut, und der Teil
kommt, wie es **Ein gewählter Teil beginnt** des Songs sagt (siehe *Wann ein Teilwechsel greift*). Gezählt werden die Teile so, wie das Fenster sie
nummeriert: Beginnt der erste Teil ein Stück weit im Track, ist die Strecke
davor kein Teil, und Programm 1 ist trotzdem der erste Teil.

**Der Song: der Song in der Setlist.** Programm 1 geht zum ersten Song der
gespielten Setlist, 2 zum zweiten und so weiter, von jedem Keyboard aus -- so
fahren viele einen Auftritt, wobei Patch 5 den fünften Song meint. Ist keine
Setlist gewählt, zählen die Nummern stattdessen die Songliste; gibt es gar keine
Songs, wählt ein Programmwechsel einen Sound.

Ist der Teil oder der Song gewählt, bewirkt eine Nummer jenseits des letzten gar
nichts, und die Statuszeile sagt das: Ein versehentlicher Druck kann Sie nicht
aus dem Song werfen.

**Was ein Programmwechsel nie tut:** Er ändert nie einen gespeicherten Sound.
Ein Teil spielt seine Sounds mit den eigenen Instrumenten und Effekten an oder
aus, und wer den Sound auf anderem Weg wählt, spielt ihn wie gespeichert.

**Welche Programmwechsel zählen**, je Keyboard, an seinem Eingang (siehe
*Eingänge*): **Auf Programmwechsel reagieren** ohne Häkchen ignoriert alle von
diesem Keyboard; **Auf Kanal** sagt, auf welchem Kanal sie hereinkommen. Ein
Keyboard, das beim Einschalten oder beim Wählen eines seiner eigenen Sounds
einen Programmwechsel sendet, bewirkt dasselbe wie ein Tastendruck -- nehmen Sie
das Häkchen bei **Auf Programmwechsel reagieren** weg, wenn das stört.
Programmwechsel in den MIDI-Dateien eines Backing-Tracks sind etwas anderes: Sie
wählen, was jede MIDI-Stimme spielt (siehe *MIDI-Dateien*), nicht die Sounds
Ihrer Keyboards, die Teile des Songs oder den Song.

**Keyboards, die ab 1 zählen.** Viele Keyboards zeigen ihre Patches als 1-128
und senden 0-127, die Taste mit der Aufschrift 7 sendet also 6: Werden Sounds
gewählt, ist das der Sound 006 von StageRig, und werden Teile oder Songs
gewählt, ist es der sechste -- die Statuszeile zeigt, welcher.

| Sie wollen | Einstellung |
| --- | --- |
| Die Tasten des Keyboards rufen Sounds auf, je Keyboard für sich | **Programmwechsel wählen einen Sound** |
| Die Tasten des Keyboards sind in jedem Song Intro, Strophe, Refrain | **Programmwechsel wählen den Teil**, und Teile in jedem Song |
| Die Tasten des Keyboards sind die Songs des Sets | **Programmwechsel wählen den Song**, und eine Setlist |
| Ein Keyboard, dessen Programmwechsel StageRig ignorieren soll | **Auf Programmwechsel reagieren** aus an seinem Eingang |
| Mit einem Fußschalter zum nächsten Song schalten | ein Pedal oder Knopf für **Nächster Song** unter **Regler** |

## Notenblätter auf dem Notenständer

*Im Video:* [A Chart for Every Player](https://youtu.be/4nIGup4UY14) legt ein
Akkordblatt, eine Partitur und eine Gitarrentabulatur auf einen Song, gibt der
Trompete ihre eigene Stimme und verschiebt alle drei in eine andere Tonart.

Ein Song kann seine Noten mitbringen -- ein Leadsheet, einen Scan, ein getipptes
Akkordblatt --, und das Tablet zeigt sie. Drücken Sie **Noten... ▸ Datei
anhängen...** unter der Songliste, oder ziehen Sie eine Datei auf einen Song.
PDF, PNG, JPEG, GIF und WebP werden angenommen, reiner Text (`.txt`) wird
unverändert in einer Schrift mit fester Zeichenbreite gezeigt, und bei einer
ChordPro-Datei (`.cho`, `.crd`, `.chopro`, `.chordpro`) stehen die Akkorde über
den Wörtern. Ein ChordPro-Blatt, das seine Tonart nennt (`{key: G}`), wird in
der Tonart des Songs gezeigt, wenn der Song eine hat (**Tonart...** am Song) --
und in der Tonart, in der er gespielt wird, wenn seine Transponierung das
Notenblatt bewegt: Die Akkorde werden verschoben, die Wörter nicht, und die
Datei bleibt, wie sie geschrieben wurde; ein einziges Blatt dient dem Song also
in jeder Tonart. Ein Akkord außerhalb der Skala der Tonart wird so geschrieben,
wie Musiker ihn schreiben: Aus G in der Tonart A wird in C ein B♭, kein A♯. Ein
Song darf mehrere Notenblätter haben; sie erscheinen als Tabs. **Noten... ▸
<Name> entfernen** nimmt eines aus dem Song.

**Geschriebene Noten, die der Tonart folgen.** Eine MusicXML-Datei (`.musicxml`,
`.mxl` oder `.xml`) -- das, was ein Notensatzprogramm mit **Export ▸ MusicXML**
speichert -- wird als Notenseiten gezeichnet, auf dem Tablet und im
Notenfenster, und Seite für Seite umgeblättert wie ein PDF. Hat der Song eine
Tonart, werden die Seiten darin gezeichnet: Noten, Vorzeichen und Akkordsymbole
bewegen sich alle zusammen, und wenn Sie die Tonart ändern oder den Song heute
Abend in einer anderen spielen und die Transponierung das Notenblatt bewegt,
zeigt der Notenständer einen Moment später die neue Tonart. Sonst muss nichts
installiert werden, und die Datei bleibt, wie sie geschrieben wurde. Eine Seite
fasst, was eine gedruckte Seite fasst; eine Partitur mit vielen Instrumenten
wird kleiner gezeichnet, wie eine gedruckte Orchesterpartitur, sodass eine Zeile
mehrere Takte fasst. Mit **+** auf der Notenseite werden die Noten größer.

Die Musik wird von der Tonart, die ihre ersten Vorzeichen anzeigen, in die
Tonart mit den Vorzeichen des Songs verschoben -- bei einem Song in Moll in
dessen Paralleltonart in Dur --, ein Stück, das mit einem ♭ notiert ist und in
einem Song in d-Moll gespielt wird, bleibt also, wo es ist, und dasselbe Stück
in einem Song in e-Moll geht einen Ganzton nach oben. Es nimmt den kürzeren Weg,
nach oben oder unten, nie mehr als eine halbe Oktave. Ein Song ohne Tonart zeigt
die Noten wie notiert. Ein PDF kann das nicht: Es ist ein Bild der Seite; wenn
Sie also Noten wollen, die der Tonart folgen, exportieren Sie MusicXML aus dem
Programm, mit dem sie gemacht wurden.

**Eine Stimme aus einer Partitur.** Eine MusicXML-Datei, die mehrere Instrumente
enthält -- eine ganze Partitur --, lässt sich vollständig oder Instrument für
Instrument zeigen: mit Schaltflächen über der Seite auf dem Tablet
(**Partitur**, dann jedes Instrument), mit einem Feld über der Seite im
Notenfenster. Ein einziger Export der Partitur genügt also für die ganze Band;
Sie müssen nicht jede Stimme exportieren. Eine Stimme wird gezeichnet, wenn sie
zum ersten Mal verlangt wird, und das dauert einen Moment.

Die Stimme eines transponierenden Instruments wird so gezeichnet, wie sie dort
gelesen wird: Bei einem Song in C steht die Stimme einer B-Trompete in D und die
eines Altsaxofons in A, jede mit ihren eigenen Vorzeichen, und von dort folgen
sie der Tonart des Songs. Die Datei muss angeben, wie das Instrument
transponiert, und das tun Notensatzprogramme, wenn die Partitur in notierter
Tonhöhe exportiert wird. Was eine aus der Partitur genommene Stimme nicht
bekommt, ist der Feinschliff, den ein Notensatzprogramm einer exportierten
Stimme gibt: Lange Pausen werden Takt für Takt gezeigt.

**Gitarrentabulaturen, die der Tonart folgen.** Eine Guitar-Pro-Datei (`.gp`,
`.gpx`, `.gp5`, `.gp4`, `.gp3`) wird als Notenseiten mit der Tabulatur darunter
gezeichnet, auf den Tablets und im Notenfenster am Computer, wie geschriebene
Noten. Gezeigt wird immer eine Stimme: Eine Datei enthält meist die ganze Band,
also wählen auf dem Tablet Schaltflächen über der Seite die Stimme (jedes merkt
sich seine eigene), und im Notenfenster ein Feld über der Seite. Hat der Song
eine Tonart, wird das Blatt darin gezeichnet, genauso wie geschriebene Noten:
Vorzeichen, Noten im System und Akkordnamen bewegen sich immer, und die
Tabulatur bewegt sich so, wie man es an der Gitarre täte:

- **Aufwärts** bleiben die Bundzahlen wie notiert, und die Seite sagt **Capo
  fret 2** (oder 3 oder 5), also Kapodaster im 2. Bund: die Griffe, die Sie
  kennen, ein Kapo, die neue Tonart. Oder wählen Sie **Bünde verschieben** unter
  **Aufwärts**, neben **Notiert in**: Dann gibt es keinen Kapo, und die
  Bundzahlen selbst gehen nach oben, jede Note auf ihrer eigenen Saite, und aus
  einer Leersaite wird eine gegriffene. Das passt zu einer Leadlinie; ein Kapo
  passt zu offenen Akkorden. Eine Stimme, die über den 24. Bund hinausliefe,
  behält den Kapo. Die Wahl gehört zum Notenblatt, für jeden Bildschirm.
- **Abwärts** gehen die Bundzahlen nach unten, wobei eine Note auf die nächste
  Saite wechselt, wenn sie unter den Sattel fiele. Wenn das nicht geht -- die
  Stimme benutzt ihre tiefste Leersaite, oder ein Akkord würde außer Reichweite
  gespreizt --, bleiben die Bundzahlen wie notiert, und die Seite sagt
  stattdessen, wie es geht: ein Kapo für den Rest des Wegs zur Oktave hinauf,
  wenn das der siebte Bund oder tiefer ist, und sonst tiefer gestimmte Saiten,
  die sie am Kopf der Seite aufführt.

**Sagen Sie, in welcher Tonart die Tabulatur notiert ist.** Eine Tabulatur folgt
der Tonart des Songs von der Tonart aus, in der sie notiert ist, und Dateien von
Tabulatur-Websites nennen oft keine. Eine solche Datei wird genau wie notiert
gezeigt, bis Sie ihre Tonart angeben: Wählen Sie sie unter **Notiert in** (C /
Am, G / Em und so weiter), über der Tabulatur auf einem Tablet oder im
Notenfenster am Computer. Die Seite zeigt dann die Vorzeichen dieser Tonart und
bewegt sich von ihr zur Tonart des Songs. Einer Datei, die ihre Tonart nennt,
wird geglaubt; wählen Sie eine Tonart unter **Notiert in**, wenn sie die falsche
nennt. Die Wahl wird mit dem Setup gespeichert, und jedes Tablet zeichnet
danach.

Bei einer Stimme ohne Bünde, einem Klavier oder einer Gesangsstimme, werden
einfach die Noten verschoben; das Schlagzeug bleibt unangetastet. Die Seiten
zeichnet StageRig selbst, wenn eine Tonart zum ersten Mal verlangt wird, und
bewahrt sie neben der Datei auf: nichts zu installieren, kein Browser und kein
Internet nötig. Eine lange Tabulatur mit vielen Stimmen braucht beim ersten Mal
ein bis zwei Sekunden.

**Größer und kleiner.** Ein Notenblatt, das ein Bild ist -- die Seiten eines
PDF, ein Bild, geschriebene Noten, eine Tabulatur --, hat oben auf der
Notenseite des Tablets **-** und **+**. Jedes Tablet behält seine eigene Größe.
Ist die Seite größer als der Bildschirm, lässt sie sich seitlich scrollen, und
umgeblättert wird mit einem Tipp auf das linke oder rechte Drittel der Seite
oder mit **Zurück** und **Weiter**. Das Notenfenster am Computer hat eigene
Schaltflächen **-**, **+** und **Einpassen**.

**Für alle das eigene Notenblatt.** Eine Band liest von verschiedenen Seiten: Am
Cello braucht man die Cellostimme, an der Trompete die der Trompete. Geben Sie
jedes Notenblatt seinem Notenständer, und jedes Tablet öffnet sein eigenes.

- **Sagen Sie, für wen ein Notenblatt ist.** Öffnen Sie es im Notenfenster
  (**Noten... ▸ <Name> öffnen...**) und wählen Sie oben rechts unter **Für**:
  einen Notenständer, der schon benutzt wird, oder tippen Sie einen neuen ein --
  Cello, Trompete, Violine 1 -- und drücken Sie die Eingabetaste. **Alle** nimmt
  es zurück. Bei einer Guitar-Pro-Tabulatur oder einer MusicXML-Partitur, die
  die ganze Band in einer Datei enthält, gilt **Für** für die gezeigte Stimme:
  Wählen Sie die Stimme in ihrem Feld, dann, für wen sie ist.
- **Sagen Sie, welcher Notenständer ein Tablet ist.** Wählen Sie ihn auf der
  Notenseite des Tablets unter **Ich spiele…** in der Leiste oben. Das Tablet
  merkt es sich. Die Auswahl erscheint, sobald ein Notenblatt einem Notenständer
  gegeben wurde.
- Von da an öffnet **Noten** das Blatt dieses Notenständers, und wenn **Folgen**
  an ist und das Set zum nächsten Song geht, wechselt die Seite zu dessen
  Notenblatt für diesen Notenständer. Den Tab eines anderen Notenblatts können
  Sie weiterhin antippen; er bleibt, bis der Song wechselt.

Ein Notenblatt, dem niemand zugeteilt wurde, wird über seinen Namen gefunden:
Eine Datei namens `Superstition - Cello.pdf` oder eine Stimme namens Cello in
einer Tabulatur oder Partitur gehört dem Notenständer Cello. Geben Sie es unter
**Für** an, wenn die Namen nicht übereinstimmen (Vln 1, Violin I). Hat ein Song
nichts für den Notenständer des Tablets, wird das erste Notenblatt gezeigt, und
der Titel sagt, dass es keines dafür gibt.

Sie können einem Tablet seinen Notenständer auch über die Adresse mitteilen:
Hängen Sie `&stand=Cello` an den Link an, mit dem es StageRig öffnet, und setzen
Sie darauf ein Lesezeichen.

Die Datei wird kopiert, nicht nur verknüpft: Sie kommt in einen Ordner neben dem
Setup, der nach ihm benannt ist -- `MySetup.stagerig.json` bewahrt seine
Notenblätter in `MySetup.stagerig.charts/` auf --, sodass sich beide zusammen
verschieben oder sichern lassen, und **Speichern unter...** nimmt den Ordner
mit. Wenn Sie ein Notenblatt aus einem Song entfernen, bleibt die Datei im
Ordner.

Ein PDF wird beim Anhängen in Seitenbilder umgewandelt, sodass jedes Tablet
Seite für Seite umblättert: Tippen Sie auf das rechte Drittel der Seite oder
wischen Sie nach links für die nächste Seite, auf das linke Drittel oder nach
rechts für die vorige; **‹ Zurück** und **Weiter ›** tun dasselbe, mit der
Seitenzahl dazwischen, und **← StageRig** führt zurück. Dafür ist das Paket
`poppler-utils` nötig; ohne es scrollt das Tablet stattdessen durch das PDF.

### Noten auf dem Laptop

**Noten... ▸ <Name> öffnen...** öffnet das Notenblatt auf dem Laptop in einem
eigenen Fenster, um es vor dem Gig durchzusehen: ein PDF Seite für Seite (**<
Seite**, **Seite >**, die Pfeiltasten), ein Bild, **-** / **+** / **Einpassen**
für die Größe und **Extern öffnen...** für alles andere. Ein Song mit mehreren
Notenblättern zeigt sie als Tabs.

Ein getipptes Blatt -- reiner Text oder ChordPro -- öffnet sich mit seinem Text
links und der Seite, wie der Notenständer sie zeigen wird, rechts, sodass sich
ein Akkord noch in der Garderobe korrigieren lässt: bearbeiten, zusehen, wie die
Seite folgt, **Speichern** drücken (Strg+S). Von da an zeigt das Tablet die
gespeicherte Fassung. **Noten... ▸ Neues Akkordblatt...** beginnt eines mit ein
paar Zeilen, die zeigen, wie ChordPro geht: Akkorde in eckigen Klammern vor der
Silbe, auf die sie fallen, `{title: ...}`, `{subtitle: ...}` und
`{comment: ...}` für die Überschriften; eine Zeile ohne Klammern ist einfach
Text.

**Noten... ▸ Neues Akkordblatt aus kopiertem Text** macht eines aus einem Blatt,
das so getippt ist, wie man sie im Web findet, mit den Akkorden in einer eigenen
Zeile über den Wörtern. Markieren Sie Akkorde und Text dort, wo Sie sie gefunden
haben, kopieren Sie sie und wählen Sie diesen Eintrag: Jeder Akkord kommt in den
Text darunter, eine Überschrift wie `[Verse]` wird zur Überschrift, und das
Blatt öffnet sich im Editor. Seine Zeile `{key: ...}` ist aus den Akkorden
geraten -- prüfen Sie sie, denn das ist die Tonart, *von* der aus das Blatt
verschoben wird, wenn der Song in einer anderen steht. Eine Molltonart und ihre
Durparallele zählen als derselbe Ort: Ein Blatt in F♯m wird für einen Song in A
nicht verschoben. Sitzt ein Akkord eine Silbe daneben, war der kopierte Text so
ausgerichtet; verschieben Sie seine Klammer.

**Noten... ▸ Akkorde im Web suchen...** öffnet Ihren Browser mit einer Suche
nach den Akkorden des Songs. Wählen Sie die Fassung, der Sie trauen, markieren
Sie ihre Akkorde und ihren Text und kopieren Sie sie. Wenn Sie zu StageRig
zurückkommen, fragt es, ob es das Blatt aus dem Kopierten machen soll: ein
Druck, und es ist am Song. StageRig holt selbst nichts aus dem Netz -- welche
Fassung stimmt, entscheiden Sie.

Notensatz -- eine Partitur mit Notensystemen -- ist eine Aufgabe für MuseScore
oder Ähnliches; exportieren Sie das PDF daraus und hängen Sie es an.

Auf dem Tablet zeigt ein Song mit Notenblatt in seiner Zeile eine Schaltfläche
**Noten**. Sie öffnet das Notenblatt in einem eigenen Tab, der **der Setlist
folgt**: Wechselt der Song -- per Fußschalter oder vom Tablet aus --, geht der
Tab zum Notenblatt des neuen Songs und sagt es, wenn der neue Song keines hat.
Drücken Sie **Folgen**, um ihn stattdessen bei dem Song festzuhalten, den Sie
gerade ansehen. Die Bühnennotizen eines Songs sind weiterhin der Ort für eine
Tonart oder einen Einzähler; ein Notenblatt ist für das, was nicht in eine Zeile
passt.

## Backing-Tracks

*Im Video:* [Backing Tracks and Vamps](https://youtu.be/uqAeEp8-8nw) zeigt
dieses Kapitel im Spiel: die Stimmen einer MIDI-Datei, Tempo, Einzähler und
Klick einer Audiospur, Teile auf der Zeitleiste, Vamps und Fußschalter.

Ein Song kann einen Backing-Track mitbringen: Audiodateien, die zusammen laufen --
ein fertiger Mix oder Schlagzeug, Bass und Pads einzeln, dazu ein Klick und
gesprochene Cues für Ihre In-Ears --, und MIDI-Dateien, deren Stimmen auf
Instrumenten Ihrer Wahl spielen.

**Teile und Backing-Track...** unter der Songliste öffnet das Fenster des Songs;
der Track steht unter **BACKING-TRACK**, unterhalb der Teile. **+ Audio oder
MIDI hinzufügen...** fügt WAV-, AIFF-, FLAC-, Ogg- oder MP3-Dateien oder
MIDI-Dateien hinzu (oder ziehen Sie sie im Songs-Bereich auf den Song). Wie
Notenblätter werden sie in den Ordner neben dem Setup kopiert, sodass das Setup
und seine Tracks zusammen reisen. Eine Datei hinzuzufügen wählt auch den Song
aus, **Play** spielt sie also sofort.

![Backing-Track für einen Song: drei Audio-Stems auf dem Hauptausgang, eine MIDI-Datei, deren Keys, Bass und Schlagzeug auf General MIDI spielen und deren Streicher den Sound Strings von Upper spielen, und die Teile auf einer Zeitleiste aus Wellenformen und Noten, das Intro als Vamp markiert](images/backing-track.png)

### Audiodateien

- **Ausgang** -- auf welchem Ausgang sie spielt. Dateien laufen durch die
  Master-Effekte und die Lautstärke dieses Ausgangs wie alles andere darauf.
  Legen Sie die Datei mit Klick und Cues auf Ihren In-Ear-Ausgang und sonst
  nirgendwohin, und das Publikum hört sie nie.
- **Pegel** -- in dB, und er lässt sich ändern, während der Track läuft.
- **X** nimmt die Datei aus dem Song; im Ordner bleibt sie.

### MIDI-Dateien

Eine MIDI-Datei spielt in der Band mit wie ein weiteres Mitglied: Sie spielt
**Stimmen** -- die Kanäle, die sie benutzt, jeder mit dem Namen, den die Datei
ihm gibt --, und Sie sagen, worauf jede Stimme spielt. Das Fenster führt sie
unter der Datei auf:

```
demo.mid                                       [Noten bearbeiten...] [X]
   K 1    Piano     [Acoustic Grand Piano · General MIDI]    0.0 dB  [M]
   K 2    Bass      [Fingered Bass · General MIDI]           0.0 dB  [M]
   K 5    Strings   [Upper: Big Strings]                     0.0 dB  [M]  [Fenster]
   K 10   Drums     [Standard kit · General MIDI]            0.0 dB  [M]
```

1. **Eine neue Datei spielt auf dem General-MIDI-Player** mit den Instrumenten,
   die sie verlangt: Schlagzeug auf Kanal 10, Bass, Streicher, was immer der
   Programmwechsel jedes Kanals sagt. Es gibt nichts einzurichten. Die Sounds
   des Players kommen aus einem Soundfont, einer Datei mit General-MIDI-Sounds:
   GeneralUser GS, das mit dem kostenlosen Paket StageRig Plugins kommt, oder
   sonst das, das Ihre Distribution installiert. **Optionen ▸ Sounds und Plugins
   ▸ Soundfont wählen...** setzt ein anderes ein. Ohne Player oder Soundfont
   sagt das Fenster der Stimmen das, und die Stimmen können solange auf Ihren
   eigenen Instrumenten spielen.
2. **Klicken Sie auf den Sound einer Stimme, um ihn zu ändern.** Das Menü bietet
   an: das General-MIDI-Instrument, das die Datei verlangt (der erste Eintrag);
   **Ein anderes General-MIDI-Instrument** oder Kit; **Ihre Sounds**, Keyboard
   für Keyboard -- **Sounds von *Upper* ▸ 003 Big Strings** -- und, am Ende der
   Liste jedes Keyboards, **Was *Upper* gerade spielt**; **Ein MIDI-Gerät**
   direkt an seinem Port (ein Hardware-Synth, ein Lichtcontroller); alles, was
   **Schon in diesem Song** steht; oder **Nichts**, womit die Stimme schweigt,
   während die Datei sie behält. Mit einem Mikrofoneingang gibt es außerdem
   **Harmonie oder Vocoder auf *Vocal mic*** -- die Stimme klingt selbst nicht,
   und der Gesang singt ihre Noten (siehe *Harmonie aus der MIDI-Datei eines
   Songs*). Ein Instrument je Stimme. Ihre Sounds sind da, wo Ihre Sounds
   ohnehin sind -- das Plugin mit seinem Patch, der Split und der Layer --, eine
   Stimme geht also direkt auf einen davon.
3. **Pegel** ist der Pegel der Stimme: 0 dB ist wie in der Datei, ein
   Doppelklick führt dorthin zurück. **M** schaltet die Stimme stumm -- die, die
   Sie selbst spielen werden.
4. Eine Stimme auf einem Ihrer Sounds spielt diesen Sound, wie er ist, egal
   worauf das Keyboard selbst steht: Die Streicherstimme kann *Upper: Big
   Strings* spielen, während Sie auf Upper Klavier spielen. Der Sound bleibt
   geladen, solange eine Stimme ihn nennt. Um zu ändern, was er spielt,
   bearbeiten Sie diesen Sound, dort, wo Sie es immer tun. Eine Stimme auf einem
   Plugin bekommt **Fenster**; eine Stimme auf einem MIDI-Gerät bekommt
   **Patch-Abruf...** für Bank und Programm, die dorthin gesendet werden.
5. **Noten bearbeiten...** öffnet eine Pianorolle für die Noten der Datei:
   verschieben, Länge ändern, hinzufügen (Doppelklick), löschen, Velocity
   ändern. **+ Stimme** beginnt eine neue Stimme auf einem Kanal, den die Datei
   nicht benutzt; **Raster** stellt das Raster ein; **Play** spielt den Track
   des Songs ab der grünen Marke -- die gespeicherte Datei, drücken Sie also
   **Speichern**, um Ihre Änderungen zu hören; **Rückgängig** und
   **Wiederholen** gibt es auch. Beim Schließen mit ungespeicherten Änderungen
   kommt die Frage **Speichern** oder **Verwerfen**. Die erste Fassung der Datei
   wird neben ihr als *.orig.mid* aufbewahrt; um zu ihr zurückzukehren, ersetzen
   Sie die Datei von Hand durch diese Kopie.

![Die Pianorolle: oben die vier Stimmen der Datei, jeweils mit dem, worauf sie spielen, darunter die Noten der Basslinie unter den Teilmarken des Songs und ganz unten ihre Velocity](images/piano-roll.png)

Die Noten folgen den Teilen, Vamps und Sprüngen des Songs, wie es das Audio tut;
jede Note wird losgelassen, wenn der Track stoppt oder springt, und wenn Sie von
einem Teil in der Mitte aus starten, steht der General-MIDI-Player auf dem, was
die Datei bis dahin gewählt hatte. Ihre eigenen Instrumente behalten ihre
Patches, was immer die Datei sagt.

Auf dem Tablet erscheinen dieselben Stimmen unter **Track-Instrumente** in der
Play-Leiste,
um vom Notenständer aus eine stummzuschalten oder ihr Plugin zu öffnen (siehe
*Das Tablet*).

### Der Sound des Eingangs Backing-Track

Um dem Instrument einer MIDI-Datei Effekte zu geben oder alle auf einmal zu
sehen, wählen Sie unter EINGÄNGE **+ Hinzufügen ▸ Die Instrumente des
Backing-Tracks hier zeigen** und wählen die Zeile **Backing-Track** aus, die
dadurch entsteht. Die Zeile sagt, für welchen Song sie spielt und wie viele
Instrumente dieser Song hat. INSTRUMENTE zeigt sie, mit ihren Effekten,
MIDI-Ketten und allem anderen, was ein Instrument hat. Es sind gewöhnliche
Instrumente in einem Sound, den StageRig für den Song auf diesem Eingang anlegt --
seine Nummer wählen nie Sie, das tut der Song. Das Fenster der Stimmen ist der
kurze Weg zu demselben. Um das Instrument einer Stimme ganz zu entfernen,
drücken Sie hier sein **X**. **- Entfernen** an der Zeile, oder noch einmal
derselbe Menüeintrag, räumt die Zeile weg; gelöscht wird nichts.

**Einzähler** klickt eine Anzahl Schläge im Tempo des Songs, bevor die Dateien
beginnen: **Kein Einzähler** oder **1** bis **8 Schläge**. **Klick** gibt ein
Metronom durch den ganzen Song dazu, betont auf Schlag 1 jedes Takts (**4
Schläge pro Takt**, sofern Sie nichts anderes angeben), und es folgt dem Track
durch Vamps und Sprünge. Beide sind **Zu hören auf** dem Ausgang, den Sie wählen --
meist den In-Ears, wo das Publikum sie nie hört. Ein Song ohne Dateien und mit
Klick ist ein einfaches Metronom: Play lässt es im Tempo des Songs laufen, bis
Sie stoppen. Die Play-Leiste des Tablets hat eine Schaltfläche **Klick**, um ihn
vom Notenständer aus ein- oder auszuschalten.

Wenn eine Aufnahme nicht auf dem Schlag beginnt -- ein Atemzug, ein Vorlauf --,
stellen Sie **Erster Schlag** ein (siehe unten *Das Tempo finden*), und Klick,
Einzähler und Taktstriche richten sich alle danach aus: Der letzte Klick des
Einzählers kommt einen Schlag vor dem ersten der Musik.

### Die Dateien in einem anderen Tempo oder einer anderen Tonart spielen

Sobald ein Song weiß, in welchem Tempo seine Dateien gemacht wurden (**Dateien
bei**, was **Tempo im Audio finden** ausfüllt), folgen seine Dateien dem eigenen
Tempo des Songs: Stellen Sie den Song auf 110, wo die Dateien 117,4 haben
(**Bearbeiten...** am Song), und sie spielen auf 110 gedehnt, Schlagzeug, Bass
und alles, mitsamt Klick und Taktstrichen. Das Fenster sagt das (*Dateien
gedehnt um -6 %*). **Dateien mittransponieren, wie der Song** verschiebt die
Dateien um so viele Halbtöne, wie der Song transponiert ist (**Bearbeiten...**
am Song): die Tonhöhe des Audios und die Noten der MIDI-Dateien (außer Kanal 10,
dem Schlagzeug), eine einzige Einstellung nimmt also die ganze Band für den
Gesang einen Ganzton tiefer. Jede Datei hat ein Häkchen **Folgt der Tonart**,
das gesetzt ist, sofern Sie es nicht wegnehmen: Nehmen Sie es bei einer Datei
weg, die bleiben muss, wie sie ist -- Schlagzeug in einer MIDI-Datei auf einem
anderen Kanal, ein Drumloop als Audio, ein Soundeffekt, eine Stimme, die schon
in der neuen Tonart aufgenommen ist. Verschoben wird von dort aus, wo die
Dateien gerade sind, ihre Tonart muss also nichts und niemand kennen; ist der
Song nicht transponiert, bewirkt es nichts und sagt das auch. Bei beiden
Änderungen werden die Dateien neu eingelesen, was ein paar Sekunden dauert;
machen Sie das also beim Soundcheck, nicht zwischen Strophe und Refrain.

Das Dehnen erledigt StageRig selbst, es muss nichts installiert werden. Es ist
für die Änderungen gemacht, die ein Gig braucht -- ein paar Prozent Tempo, ein
paar Halbtöne --, und ein Track, der weit von seiner eigenen Geschwindigkeit
weggeschoben wird, beginnt zu verschmieren, wie bei jedem solchen Verfahren.
Lassen Sie **Dateien bei** leer, und die Dateien spielen genau so, wie sie sind.

### Das Tempo finden

Unter **Tempo** sagt das Fenster, welches Tempo der Song benutzt: sein eigenes,
oder das jeweils aktuelle, wenn der Song keines festlegt (**Bearbeiten...** am
Song stellt es von Hand ein). **Tempo im Audio finden...** hört sich die längste
Audiodatei des Songs an und meldet ihr Tempo und wo der erste Schlag eines Takts
liegt -- *123.4 bpm, mit dem ersten Schlag eines Takts bei 0:00.42* --, und
fragt, bevor es das benutzt. **Benutzen** setzt das Tempo des Songs und **Erster
Schlag**, und Klick, Einzähler und die Taktstriche auf der Zeitleiste folgen.

Es funktioniert bei Aufnahmen mit gleichmäßigem Beat, und das ist fast jeder
Backing-Track. Ein Track, der schneller oder langsamer wird oder atmet, bekommt
das Tempo, das er größtenteils hält, und das Fenster sagt das (*ein schwacher
Schlag: mit dem Klick prüfen*). Halb oder doppelt ist das Einzige, was kein
Erkennungsverfahren entscheiden kann -- ein Backbeat bei 168 ist auch ein
langsamer bei 84 --; zählt die Band also doppelt oder halb so schnell,
korrigieren **x2** und **/2** das Tempo mit einem Druck. Fällt die Betonung auf
den falschen Schlag des Takts -- der Klick sagt *eins*, wo die Band *drei* sagt --,
verschieben **< Schlag** und **Schlag >** den ersten Schlag um jeweils einen
Schlag. **Erster Schlag** lässt sich auch eintippen. MIDI-Dateien bringen ihr
eigenes Tempo mit und brauchen nichts davon.

Die Dateien eines Songs werden eingelesen, wenn der Song ausgewählt wird, damit
sie ohne Lücke springen und wiederholen können; in der Zeile neben **Play**
steht *lädt*, bis sie bereit sind, und ein vorher gedrücktes Play startet in dem
Moment, in dem sie es sind.

### Teile auf der Zeitleiste, und Vamps

Sobald ein Song einen Backing-Track hat, zeichnet sein Fenster den Track über
den Teilen entlang der Zeit: jede Audiodatei als Wellenform, jede MIDI-Datei als
ihre Noten, mit einem Lineal in Minuten und Sekunden und, wenn das Tempo des
Songs bekannt ist (eine MIDI-Datei bringt ihr eigenes mit; eine Audiodatei
benutzt das Tempo des Songs), auch mit Taktnummern. Die Teile liegen als
benannte Blöcke darüber, jeder reicht bis zum nächsten; was vor dem ersten
kommt, ist ein eigener Teil, *Anfang*.

- **Klicken** Sie auf die Zeitleiste, um die grüne Startmarke dorthin zu setzen;
  **Play** (oder die Leertaste) spielt den Track ab der Marke, Sie können die
  Stelle also mit dem Ohr suchen. **Stopp** ist dieselbe Schaltfläche.
- **Doppelklicken** Sie, wo ein Teil beginnt, um einen anzulegen, und benennen
  Sie ihn. Oder drücken Sie **+ Teil hinzufügen**, während der Track läuft, in
  dem Moment, in dem der Refrain einsetzt; bei gestopptem Track markiert es die
  Startmarke.
- **Ziehen** Sie die Flagge eines Teils, um ihn zu verschieben. Sie rastet am
  nächsten Taktstrich ein, wenn sie nahe daran ist; halten Sie Alt gedrückt, um
  frei zu ziehen. Die Pfeiltasten rücken einen ausgewählten Teil um eine
  Zehntelsekunde (mit Umschalt: um eine Sekunde).
- **Doppelklicken** Sie auf einen Teil, um ihn umzubenennen. **Rechtsklicken**
  Sie ihn für **Vamp**, **Los** und **Entfernen**; Entf entfernt den
  ausgewählten. Die Liste der Teile unter der Zeitleiste zeigt dieselben Teile
  mit ihren Zeiten, um eine genau einzutippen.
- **Strg+Mausrad** zoomt um den Mauszeiger, das Mausrad scrollt, **-** / **+** /
  **Einpassen** tun dasselbe über Schaltflächen.

#### Was ein Teil tut, wenn der Song ihn erreicht

Jeder Teil kann eine Cue-Liste tragen: Rechtsklicken Sie ihn auf der Zeitleiste
(oder drücken Sie seine Schaltfläche **Aktionen...** in der Liste), und **+
Hinzufügen...** bietet an, in den eigenen Namen des Setups:

- **Ein Keyboard auf einen Sound stellen** -- Upper auf *012 Big Strings*, wenn
  der Refrain kommt, damit Ihre Hände nie die Tasten verlassen.
- **Eine Stimme der MIDI-Dateien stummschalten** oder **Stummschaltung einer
  Stimme der MIDI-Dateien aufheben** -- die Klavierstimme spielt sich in der
  Strophe selbst und gehört im Refrain Ihnen.
- **Einen Effekt umgehen** oder **Einen Effekt einschalten** -- das Delay nur im
  Solo.
- **Ein Instrument ausschalten** oder **einschalten**, oder **Den Pegel eines
  Instruments setzen** (in dB eingetippt) -- die Streicher für den Refrain
  hinein, etwas unter dem Klavier.
- **Ein Instrument auf eines seiner Presets schalten** -- die eigene Liste des
  Plugins. Es gilt für den Teil: Der nächste Teil oder Song ohne ein solches
  Preset gibt dem Plugin die eigene Einstellung des Sounds zurück, und beim
  Speichern bleibt die des Sounds erhalten.
- **Tempo ändern** -- für Delays und Arpeggios; die Teile ohne eigenes Tempo
  kehren zu dem des Songs zurück.
- **MIDI an ein Gerät senden** -- ein Programmwechsel, Controller oder eine Note
  an ein Lichtpult oder einen Hardware-Synth: Part 5, wenn die Bridge beginnt.
  Der Editor ist derselbe, den die Aktionen eines Sounds benutzen (*Die Aktionen
  eines Sounds*); **Bearbeiten...** in der Zeile ändert sie.

Ausgelöst werden sie in dem Moment, in dem der Song den Teil erreicht: bei Play,
bei einem Sprung oder beim Hineinspielen. Ein Vamp, der sich wiederholt, löst
sie nicht noch einmal aus. In einem von Hand gespielten Song führt **Los** am
Teil sie alle sofort aus, zum Hören oder Sehen; bei einem Backing-Track geht Los
zum Teil, und sie werden ausgelöst, wenn der Track dort ankommt; **Senden**
neben einem MIDI-Cue sendet nur diesen einen an sein Gerät, um zu prüfen, ob es
antwortet. Der Teil zeigt, wie viele er hat. Mit einem Teil wird auch seine
Liste entfernt.

Ein Teil mit **Vamp** wiederholt sich, bis er freigegeben wird: Das Intro dreht
seine Runden, während vorn jemand mit dem Publikum spricht, und geht dann in die
Strophe über -- am Ende des laufenden Durchgangs oder, wenn der Song so
eingestellt ist, beim nächsten Takt oder Schlag. **Los** geht zu einem Teil und
kommt an, wie der Song es sagt (siehe *Wann ein Teilwechsel greift*); während der
Track läuft, tut ein Klick auf einen Teil der Zeitleiste dasselbe. Steht der
Track, legt Los fest, wo Play beginnt. Einen Teil zu entfernen rührt die Musik
nie an.

### Wann ein Teilwechsel greift

Ein von Hand gespielter Song wechselt den Teil in dem Augenblick, in dem Sie es
verlangen: Es läuft keine Musik, mit der er im Takt bleiben müsste.

Ein Song mit Backing-Track hält den Track im Takt; ein Wechsel, den Sie
verlangen -- **Nächster Teil**, **Los**, ein auf dem Tablet angetippter oder auf
der Zeitleiste angeklickter Teil, ein Programmwechsel, wenn **Programmwechsel
wählen den Teil** gewählt ist --, wartet also auf einen musikalischen Moment.
Auf welchen, legt der Song mit **Ein gewählter Teil beginnt** fest, neben **+
Teil hinzufügen** im Fenster des Songs:

- **am Ende des Teils** (die Voreinstellung) -- die Band spielt den laufenden
  Teil zu Ende, dann geht der Track zu dem Teil, den Sie verlangt haben. Nichts
  wird je mitten in einer Phrase abgeschnitten. Ein Vamp spielt den laufenden
  Durchgang zu Ende. Da der Track am Ende eines Teils von selbst in den nächsten
  übergeht, dient Nächster Teil hier vor allem dazu, einen Vamp zu verlassen,
  und Los dazu, woandershin zu gehen: zurück zum Refrain, unter Auslassung einer
  Strophe.
- **beim nächsten Takt** -- der Sprung kommt am nächsten Taktstrich, wo auch
  immer der Teil gerade ist. Die Strophe springt auf der nächsten Eins in den
  Refrain; ein Vamp wird beim nächsten Takt verlassen statt am Ende seines
  Durchgangs. Nächster Teil heißt dann „jetzt weiter“.
- **beim nächsten Schlag** -- dasselbe, beim nächsten Schlag. Am schnellsten,
  und am ehesten mitten im Takt: am besten für Teile, die auf einem beliebigen
  Schlag beginnen, oder einen Song ohne festen Takt.

Die Takte und Schläge sind die des Songs: sein Tempo, sein **Erster Schlag** (wo
Schlag 1 eines Takts in den Dateien zuerst liegt) und seine Schläge pro Takt,
alles im selben Fenster unter **BACKING-TRACK** eingestellt -- der Klick benutzt
dasselbe Raster; stimmt also der Klick, stimmen auch die Sprünge. Stellen Sie
diese zuerst ein; ist kein Tempo eingestellt, gilt das Tempo des Rigs.

Während ein Wechsel wartet, zeigt der Songs-Bereich, wohin es geht (*Strophe
1:12 > Refrain*), das Tablet umrandet diesen Teil gelb mit der Marke *nächster*, und
einen anderen Teil zu verlangen ersetzt ihn. Die Aktionen eines Teils (seine
Sounds, eine stummgeschaltete Stimme des Backing-Tracks, ein Licht-Cue) werden
ausgelöst, wenn der Track ihn tatsächlich erreicht, nicht, wenn Sie ihn
verlangen. Erreicht der Track das Ende eines Teils, ohne dass etwas verlangt
wurde, spielt er einfach in den nächsten Teil weiter, was immer diese
Einstellung sagt.

Steht der Track, legt das Verlangen eines Teils fest, wo Play beginnt.

### Abspielen

Play beginnt, wo der Klang beginnt: Stille am Anfang einer Datei wird nie
gespielt, ein mit einem leeren Takt davor exportierter Track startet also in dem
Moment, in dem Sie Play drücken. Einen Vorlauf, der nicht still ist -- ein
leiser Einzähler, der mit in die Datei aufgenommen wurde, ein Atemzug --,
schneiden Sie selbst weg: Rechtsklicken Sie die Zeitleiste dort, wo der Song
beginnen soll, und wählen Sie **Den Song hier beginnen**, oder tippen Sie die
Zeit unter **Beginnt bei** ein (leer führt zum ersten Klang zurück). Teile vor
dieser Stelle sind weiterhin erreichbar, und die Startmarke zeigt, wo Play
beginnen wird.

Einen Song auszuwählen macht seinen Track bereit, startet ihn aber nie:
Gestartet wird immer mit Absicht. Dann startet ihn jedes der folgenden, und
dasselbe noch einmal stoppt ihn mit einer kurzen Ausblendung:

- **Play** oben im Songs-Bereich (während des Spielens steht dort **Stopp**);
  daneben steht auch, wo der Track gerade ist (*0:42 / 3:51*);
- die Play-Leiste oben im Tab Setlist des Tablets;
- ein Fußschalter: **Regler ▸ Backing-Track Start / Stopp ▸ Lernen**, dann das
  Pedal drücken. Es funktioniert auf jedem Keyboard und Kanal, wie die
  Song-Pedale.

**Nächster Teil** neben Play erledigt die Arbeit eines Pedals: Während eines
Vamps lässt es den Vamp weitergehen (dann steht dort **Vamp beenden**); sonst
verlangt es den nächsten Teil, und der kommt, wie der Song es sagt -- am Ende
des Teils oder beim nächsten Takt oder Schlag (siehe *Wann ein Teilwechsel greift*). Das Tablet zeigt die Teile als Schaltflächen unter seiner Play-Leiste --
tippen Sie eine an, um dorthin zu gehen --, mit **Vamp beenden ▸** während eines
Vamps, und ein Fußschalter kann dasselbe: **Regler ▸ Nächster Teil /
Vamp-Ende**. Der Bereich zeigt den Teil, in dem Sie sind, und den verlangten
(*Strophe 1:12 > Refrain*), und unter Play eine nummerierte Schaltfläche für
jeden Teil: Der laufende leuchtet, der verlangte ist golden, und ein Tipp
verlangt diesen Teil, genau wie auf dem Tablet. Bei einem von Hand gespielten
Song steht auch auf der großen Schaltfläche des Tablets **Nächster Teil**, und
ihre Reihe sind die Teile des Songs, die im Moment des Antippens wechseln (siehe
*Teile*).

Zu einem anderen Song zu gehen stoppt den laufenden Track. Ohne laufenden
Backing-Track wird den Plugins gesagt, die Musik laufe ständig, ab Takt eins im
aktuellen Tempo. Wenn ein Backing-Track startet, springt die Position auf dessen
Takt eins und folgt ihm, sodass ein temposynchrones Delay oder ein Arpeggiator
auf dem Schlag des Tracks landet -- stellen Sie das Tempo des Songs auf das des
Tracks ein.

## Die Bühnenanzeige lesen

**Bühne** in der Werkzeugleiste ist die Ansicht für den Auftritt, oben im
Fenster: für jeden Eingang die Programmnummer und der Name des Sounds, groß
genug, um sie beim Spielen vom Notenständer abzulesen. Wenn Sie Sounds am
Keyboard über Nummern wählen, sehen Sie hier, dass der richtige geladen wurde.
Ein Sound, der noch lädt, ist mit *...lädt* gekennzeichnet, was ein kurz
stummes Keyboard erklärt, und ein leerer Sound ist ausgegraut. Ein
Audioeingang zeigt seine Pegelanzeige unter dem Namen des Sounds.

Unter der Anzeige sitzt eine **Frontplatte** für das Instrument des Sounds:
eine Reihe Drehregler wie an einer Workstation, sodass sich der Sound formen
lässt, ohne sein Fenster zu öffnen. **Pegel** und **Pan** gehören dem
Instrument selbst (ein Doppelklick setzt sie auf 0 dB und Mitte zurück), und
danach kommen die acht Regler der Seite, auf der die Regler des Keyboards
gerade stehen -- dieselben Namen und Werte, die die Displays des Keyboards
zeigen, aus der einen Belegung des Instruments (*Was die Regler drehen*, oben),
mit dem Namen der Seite und Pfeilen neben dem Instrument. Auf die Frage
„Welche Regler sehe ich gerade?“ gibt es damit nur eine Antwort, am Laptop, am
Keyboard und am Tablet. Ein Sound mit mehreren Instrumenten zeigt über den
Reglern für jedes eine Schaltfläche; ein Druck darauf gibt die Regler überall
diesem Instrument. Klicken Sie mit der rechten Maustaste auf einen Regler, um
zu ändern, was die Regler drehen: Es öffnet sich das Fenster Physische Regler des
Instruments. Ein Parameter mit zwei Zuständen -- langsam/schnell bei einem
Leslie, Percussion an/aus -- ist hier, auf dem Tablet und auf dem Display des
Keyboards ein Schalter, der mit einem Klick oder Tipp umspringt; am Drehregler
des Keyboards selbst springt er um, sobald die Mitte überschritten ist. Reicht
die Breite nicht für alle, weichen Pegel und Pan zuerst. Wenn Sie einen Regler
bewegen, bewegt sich der Parameter im Plugin sofort mit; ein Parameter, der im
Fenster des Plugins bewegt wird, bewegt den Regler.

**Auftritt** in der Werkzeugleiste ist die Bühnenansicht, bei der die
Bearbeitungsbereiche aus dem Weg sind: Eingänge, Sounds, Instrumente und Regler
verschwinden, und das Fenster besteht aus der Anzeige -- dem Sound in
riesigen Buchstaben -- mit einer Frontplatte darunter, über die ganze Breite
und so groß, dass sie sich vom Notenständer aus ablesen und erreichen lässt:
Pegel, Pan und die acht Regler der Seite in einer Reihe (in einem schmalen
Fenster zwei Reihen zu vier, ohne Pegel und Pan). Die Frontplatte gehört dem
gewählten Eingang, ebenso die Bildschirmtastatur: Klicken Sie auf die Anzeige
eines Eingangs, um ihn dazu zu machen -- dort steht dann *Die
Bildschirmtastatur spielt dieses* --, denn die Liste der Eingänge ist ja aus
dem Weg. Unter der Werkzeugleiste ist alles noch da; ein weiterer Druck auf
**Auftritt** holt die Bereiche zurück.

## Das Tablet

**Tablet** in der Werkzeugleiste öffnet das Fenster **Tablets**, in dem die
**Tablet-Steuerung** eingeschaltet wird. Das startet eine kleine Web-App in
Ihrem Netzwerk. Auf dem Tablet wird nichts installiert: Es ist eine Webseite,
und ein Laptop oder Telefon im selben Netzwerk leistet dasselbe. Sie hat vier
Tabs: **Setlist** (der Ablauf und der Backing-Track), **Sounds** (jeder Sound
auf jedem Keyboard, oben das, worauf jedes Keyboard gerade steht, samt seiner
Frontplatte), **Regler** (was jedes Pedal, jeder Regler und jede Taste tut, in
denselben Abschnitten wie im Bereich Regler am Laptop, zum Nachsehen vom
Notenständer aus; die Aufgaben, für die nichts gelernt ist, sind je Abschnitt
zu einer Zeile zusammengefaltet, die Sie zum Ansehen antippen; gelernt wird am
Laptop) und **Mixer** (jeder Pegel, mit Anzeigen, und das Stimmgerät).
**TAP TEMPO** und **PANIK** sind in der Kopfzeile.

*Im Video:* [StageRig auf einem Tablet](https://youtu.be/C7c99W8Hcuc) verbindet ein Tablet, wählt
Songs, Teile und Sounds, bewegt vom Tablet aus die Regler am Laptop, benutzt den Mixer und legt
ein Lesezeichen für den Monitormixer an.

Der Titel in der Kopfzeile ist der Name des Setups. Tippen Sie darauf: Mit
**Speichern** sichern Sie das Setup, mit **Speichern unter...** unter einem
neuen Namen, und mit **Anderes öffnen** holen Sie eines der Setups, die auf dem
Computer im selben Ordner liegen (bei einem nie gespeicherten Setup im
persönlichen Ordner). Das gerade offene Setup steht auch in der Liste, mit dem Vermerk
*jetzt offen*: Wenn Sie es antippen, kehrt es zum zuletzt gespeicherten Stand
zurück. Das Tablet nennt ein Setup, nie einen Ort: Für einen anderen Ordner
nehmen Sie **Öffnen...** am Computer. Beim Öffnen verstummt der Ton, während
die Plugins laden, deshalb wird vorher nachgefragt; es ist abgeschaltet, wenn
das Bearbeiten vom Tablet im Fenster Tablets ausgeschaltet ist.

![Die Setlist auf dem Tablet: der aktuelle Song in großer Schrift, der Ablauf und eine Suche](images/tablet-setlist.png)

Das Fenster Tablets zeigt die Adresse und den Code, mit denen Sie hierher kommen:

![Das Fenster Tablets](images/tablet-control.png)

Der schnelle Weg hinein ist der quadratische Code: Richten Sie die Kamera des
Tablets darauf, und es öffnet die Seite von StageRig, ohne dass eine Adresse
zu tippen ist; ein Tablet, das noch nie hier war, fragt danach einmal nach dem
sechsstelligen Code. **Optionen ▸ Der Auftritt ▸ Soundliste drucken...** setzt denselben Code auf das gedruckte Blatt. Wenn Sie
lieber tippen, geben Sie einmal die Adresse ein, dann den sechsstelligen Code.
Das Tablet merkt sich den Code, und er ändert sich nicht, wenn StageRig neu
startet, sodass eine Verknüpfung auf dem Startbildschirm weiter funktioniert.

![Eingabe des Codes auf dem Tablet](images/tablet-code.png)

Die Tablet-Steuerung bleibt über Neustarts hinweg an, sodass ein Tablet auf dem
Notenständer weiterarbeitet, ohne dass jemand zurück an den Laptop muss. Die
Schaltfläche **Tablet** leuchtet, solange sie an ist, und öffnet in jedem Fall
das Fenster Tablets: Dort wird die Tablet-Steuerung auch ausgeschaltet. Im
selben Fenster finden Sie das WLAN, die Einstellung, ob ein Tablet bearbeiten
darf, und die Lesezeichen.

Eine Änderung vom Tablet ist eine echte Änderung am Setup, genau wie dieselbe
Änderung am Laptop, und sie wird auch so gespeichert: vom automatischen
Speichern innerhalb von etwa einer Minute oder mit **Speichern** auf dem Tablet
oder am Computer.

Wer in Ihrem Netzwerk ist und den Code hat, kann Ihre Sounds ändern. Für ein
Bühnenwerkzeug ist das das richtige Maß an Vorsicht, aber mehr auch nicht:
Erwarten Sie nicht, dass es in einem nicht vertrauenswürdigen Netzwerk sicher
ist.

`?tab=songs`, `?tab=programs`, `?tab=controls` oder `?tab=mixer` an der Adresse öffnet die Seite auf
diesem Tab, für eine Verknüpfung auf dem Startbildschirm, die direkt dorthin führt.

### Setlist

Das Tablet öffnet sich mit der Setlist: der aktuelle Song groß, mit dem, was
jedes Keyboard spielt, und Ihren Bühnennotizen, der Rest des Ablaufs kompakt.
Tippen Sie einen beliebigen Song an, um zu ihm zu springen, oder nehmen Sie
**← VORIGER SONG** und **NÄCHSTER SONG →**. Gibt es mehr als eine Setlist,
wählen Sie die aktive mit einer Reihe von Schaltflächen ganz oben. Solange es
keine Setlist gibt, stehen dort alle Ihre Songs.

Songs, die nicht in der aktuellen Setlist sind, stehen darunter, unter
**SONGS, DIE NICHT IN DIESER SETLIST SIND**, von A bis Z. Tippen Sie einen an,
und er spielt -- er leuchtet dort auf, mit Tonart und Notizen --, während die
Setlist ihren Platz behält, sodass die Fußschalter dort weitermachen, wo sie
waren. Auch einen Song, den Sie erfasst, aber noch nicht einsortiert haben,
möchten Sie vielleicht spielen. Ihn anzutippen lädt ihn, ohne die Setlist zu
ändern oder die Stelle, von der aus die Fußschalter weiterschalten.

**Bearbeiten** neben dem Suchfeld heißt: Setlists vom Notenständer aus. Die
Reihe der Setlists bekommt **+ Neue Setlist**; die gewählte bekommt
**Umbenennen**, **Duplizieren** (die Setlist vom letzten Gig mit drei
Änderungen) und **Löschen** (die Songs bleiben erhalten). Jeder Song in der
Setlist zeigt **▲ ▼ ✕**, um ihn zu verschieben oder herauszunehmen, und jeder
Song darunter zeigt **+ Hinzufügen**, um ihn ans Ende zu setzen -- in einer
langen Liste finden Sie ihn, indem Sie in das Suchfeld tippen. Jeder Tipp
wirkt sofort, und alle anderen Tablets ziehen mit. In diesem Modus startet das
Antippen einer Zeile nie einen Song; **Fertig** führt zurück zum Spielen. Der
gerade gespielte Song behält seinen Platz, wenn sich die Liste um ihn herum
ändert. Im selben Modus bekommt ein von Hand gespielter Song in seiner
Teile-Zeile **+ Teil hinzufügen** und **Diesen Teil erfassen** (ein Song, der
noch keine Teile hat, bekommt stattdessen **+ Erster Teil** neben Umbenennen,
Duplizieren und Löschen), sodass ein Song bei der Probe von den Tasten aus
entsteht: Sounds einstellen, Teil hinzufügen, wieder einstellen, den nächsten
hinzufügen.

Ob vom Notenständer aus überhaupt bearbeitet werden darf, entscheidet der
Computer: **Bearbeiten vom Tablet erlauben** im Fenster Tablets, anfangs
eingeschaltet. Ist es aus, wählt das Tablet weiterhin Songs, Sounds, Tonarten
und Teile, aber **Bearbeiten** ist weg, und Setlists, Teile und die Sounds, die
ein Song aufruft, lassen sich nicht ändern, und auch kein anderes Setup lässt
sich öffnen -- für einen Gig, bei dem das Tablet ungesperrt auf dem Ständer
steht und kein Ellbogen den Abend umbauen soll. Regler, die Tonart des Songs,
der Track und das Tempo gehören zum Spielen der Show, nicht zum Aufbauen, und
funktionieren immer.

Das Feld **Song suchen** durchsucht den Namen, die Bühnennotizen und die Sounds
-- so findet „piano“ oder „002“ einen Song, dessen Name Ihnen gerade nicht
einfällt.

Ist ein Song gewählt, sagt die Play-Leiste ganz oben mit einem Wort, was der
Track tut -- **GESTOPPT**, **EINZÄHLER**, **LÄUFT**, **WIEDERHOLT** während
eines Vamps, **LÄDT**, während der Track vorbereitet wird (so lange ist Play
grau), oder **TEILE** bei einem von Hand gespielten Song -- in der Farbe dieses
Zustands, neben dem Namen des Songs und der Stelle, an der er ist (*Verse ·
1:12 / 3:40*). Die große Schaltfläche sagt, was ein Tipp bewirkt: **▶ Play**
oder **■ Stopp**. Darunter füllt sich ein Balken, während der Song spielt, mit
einer Marke dort, wo jeder Teil beginnt. Die Teile des Songs sind Schaltflächen
darunter, in der Reihenfolge des Songs, und die Zeile unter ihnen sagt, was ein
Tipp gerade bewirkt:

- **Gestoppt**: Der umrandete Teil ist der, an dem Play startet. Tippen Sie
  einen anderen an, um stattdessen dort zu starten.
- **Läuft**: Der grüne Teil ist der, der gerade spielt. Tippen Sie einen anderen
  an, um dorthin zu gehen -- wenn dieser endet oder beim nächsten Takt oder
  Schlag, je nachdem, wie der Song eingestellt ist (die Zeile unter den Teilen
  sagt, was davon gilt); er wird bernsteinfarben umrandet und mit *nächster*
  gekennzeichnet, und der Balken zeigt, wo er beginnt. Schon gespielte Teile
  sind abgedunkelt.
- **Wiederholt**: Ein Vamp-Teil (↻) wird bernsteinfarben, solange er sich
  wiederholt, und **Vamp beenden ▸** lässt ihn weiterlaufen. Diese Schaltfläche
  behält bei einem Song mit Vamp ihren Platz, sodass sich mitten im Song nichts
  unter Ihrem Finger verschiebt.

**Klick: an** / **Klick: aus** schaltet das Metronom des Songs ein oder aus
(siehe *Backing-Tracks*). **Track-Instrumente** listet die Stimmen der MIDI-Dateien auf
-- *Piano: Acoustic Grand Piano · General MIDI*, *Strings: Upper: Big Strings*
--, jede mit **Mute** (für die Stimme, die Sie heute Abend selbst spielen) und,
wenn ein Plugin im eigenen Sound des Songs sie spielt, mit **GUI**, um das
Fenster dieses Plugins wie jedes andere auf dem Tablet zu öffnen. Was welche
Stimme spielt, wird am Laptop gewählt, im Fenster des Songs (Teile und
Backing-Track...); das Tablet liest es nur.

### Der Tab Sounds

**Sounds** zeigt jeden Sound auf jedem Keyboard, mit einer Reihe von
Gruppen-Schaltflächen zum Filtern (**Ohne Gruppe** für Sounds, die in keiner
Gruppe sind):

![Das Tablet mit den Sounds beider Keyboards, nach Art gruppiert, mit den Tasten und Zugriegeln der Hammond unter dem gespielten Sound](images/tablet-app.png)

Der aktuelle Sound jedes Eingangs ist hervorgehoben, und die große Zahl oben in
jedem Block ist die, die ein Keyboard als Programmwechsel senden würde. Wenn Sie
einen Sound antippen, wird sofort zu ihm gewechselt, und die Seite zieht mit,
wenn Sie die Sounds stattdessen am Laptop wechseln.

**Bedienfeld**, neben **GUI** in der Kopfzeile jedes Keyboards, klappt die
Frontplatte dieses Keyboards weg und wieder auf. Zugeklappt passen vier
Keyboards auf einen Bildschirm; das Tablet merkt sich das für jedes Keyboard,
auch nach dem Neuladen der Seite.

Hat der gespielte Sound mehr als ein Instrument, ist jedes ein Schalter unter
dem Namen des Sounds: beleuchtet, solange es spielt, dunkel und
durchgestrichen, wenn es aus ist. Tippen Sie eines an, um es umzuschalten --
die Orgel unter dem Klavier zum Refrain dazu und danach wieder weg. Ein Tipp
ändert, was jetzt spielt, so wie es der Schalter eines Song-Teils tut; der
gespeicherte Sound bleibt unverändert, sodass das erneute Wählen des Sounds
(oder der nächste Teil des Songs) das Gespeicherte zurückbringt. Die Schalter
bleiben, wenn die Frontplatte zugeklappt ist, und alle Tablets und der Computer
folgen ihnen. Die Instrument-Schaltflächen der Frontplatte selbst sind etwas
anderes: Sie wählen, welches Instrument die Regler steuern.

Unter der Programmliste jedes Keyboards sitzt seine **Frontplatte**: dieselben
Regler, die die Bühnenansicht am Computer zeigt und das Keyboard auf seinen
Displays, als Schieber, die ein Daumen bedienen kann. Das Instrument, auf dem
die Regler des Keyboards stehen (Schaltflächen, wenn der Sound mehrere hat: ein
Tipp gibt die Regler überall diesem Instrument), sein **Pegel** und sein
**Pan**, dann die Seite mit den acht Reglern, auf der sie stehen, benannt wie in
der Belegung des Instruments, mit den Pfeilen für die Seiten. Ein Schieber, den
Sie am Notenständer bewegen, bewegt den Parameter sofort; ein Parameter, der
anderswo bewegt wird, bewegt den Schieber einmal pro Sekunde, sofern kein Daumen
darauf liegt.

Die Schaltfläche neben dem Namen des Instruments zeigt den Sound, den es gerade
hat (`♪ Crispy Pop Piano`), oder **♪ Sounds…**, wenn keiner gewählt wurde.
Tippen Sie darauf, um die Sounds dieses Plugins zu sehen, dieselbe Liste wie
unter **Presets...** am Computer: die von Ihnen behaltenen, die eigenen Sounds
des Plugins, VST3-Presets und die Sounds des Herstellers, in denselben Gruppen.
Tippen Sie eine Gruppe an, um hineinzugehen, oder tippen Sie Text ein, um alle zu
durchsuchen; tippen Sie einen Sound an, und das Instrument spielt ihn sofort:
Die Liste schließt sich, und die Schaltfläche zeigt seinen Namen. Der Sound
behält ihn. Ein Instrument, das im eigenen Fenster eines Plugins gewählt wird
(ein Kontakt-Instrument, das nicht in der Liste steht), wird weiterhin dort
gewählt, über **GUI**.

Dieselbe Schaltfläche gibt es für die beiden eingebauten Player. Bei einem
**General-MIDI-Player** listet sie die 128 General-MIDI-Instrumente nach
Familie auf (Piano, Organ, Strings...), die Drumkits, wenn der Player Kanal 10
übernimmt, und *Wie die Noten es sagen*, womit die Wahl wieder den
Programmwechseln in den Noten überlassen wird. Bei einem **Sample-Instrument**
listet sie die Sample-Instrumente auf dem Computer auf, nach Klangart, und ist
dort aufgeklappt, wo das gerade spielende steht: Tippen Sie eines an, und es
nimmt den Platz des spielenden ein und behält den Pegel, die Effekte und den
Platz der Zeile im Sound. Seine Regler sind die des neuen Instruments. Ein
Instrument, das in mehreren Spielweisen aufgenommen ist (*Staccato*, *Sustain*,
*Vibrato*), ist eine eigene Gruppe, mit seinen Spielweisen darin.
**Presets...** am Computer listet dasselbe auf.

Die Seite ändert nur, was sich geändert hat: Wenn Sie einen Sound oder Song
wählen, leuchtet die Schaltfläche auf, und der Name wird an Ort und Stelle neu
geschrieben; sonst bewegt sich auf der Seite nichts.

### Der Tab Mixer

Der Tab **Mixer** ist der [Mixer](#der-mixer) des Laptops auf dem Notenständer,
mit seinen Kanalzügen nebeneinander. Ziehen Sie ihn seitwärts, um den Rest zu
sehen. Jeder Ihrer **Eingänge** hat von oben den Sound, den er spielt (antippen,
und die Instrumente dieses Sounds stehen neben dem Eingang, bei einem Audioeingang
auch sein **Eingangspegel**), seine **EINGANGSEFFEKTE** und **SOUND-EFFEKTE**,
jeder mit einem Tipp an und aus, seine Regler **GETEILTE EFFEKTE**, sein **Pan**,
den Fader sowie **Mute** und **Solo**. Nach den Eingängen kommen die **Gruppen**,
der **Klick**, die **Geteilten Effekte** in den Farben ihrer Regler (jeder sagt,
welche Eingänge ihn nutzen und auf welchem Ausgang er spielt), und die
**Ausgänge**. Effekte hinzufügen und öffnen und Gruppen anlegen geht am Laptop.

Die Fader sind immer auf dem Bildschirm. Auf einem hochkant stehenden Tablet
sind die Effekte darüber; wo der Platz nicht für beides reicht, zeigt **Effekte**
über den Kanalzügen sie anstelle der Fader, und ein zweiter Tipp
holt die Fader zurück.

Ein Fader oder ein Regler bewegt sich so weit wie Ihr Finger und springt nie zu
ihm hin. Zweimal tippen stellt einen Fader auf 0 dB, einen geteilten Effekt auf aus und ein
Panorama in die Mitte. Die Anzeige neben einem Fader wird oben gelb und rot,
kurz bevor es übersteuert. Es sind dieselben Pegel wie am Laptop: Eine Bewegung
hier wird mit dem Setup gespeichert, und die eines Instruments gilt für den
Teil, wenn ein Song mit Teilen läuft.

Ein Tablet ohne eigenen Monitormix -- das der Person am Ton -- hat oben eine
Reihe von Schaltflächen, die sagen, wessen Mix die Fader sind: **Main** und eine
für jeden Monitormix. Tippen Sie auf die von jemandem aus der Band, und die Fader
sind diese Ohren, zum Einstellen; tippen Sie auf **Main**, um zurückzukommen.
**Je Eingang...** an einem geteilten Effekt macht aus den Fadern, wie viel jeder
Eingang davon bekommt, und **Zurück zu Main** führt wieder zum Mix. Die Zeile darunter sagt, was
Sie ändern. Läuft ein Song, behält **(Dem Song) einen eigenen Mix geben** die
Fader und Mutes des Hauptmix für diesen Song, wie **Eigener Mix dieses Songs** am
Laptop. **Rückkopplung suchen** horcht wie am Laptop auf ein Pfeifen: Die rote
Schaltfläche, die dann erscheint, senkt es ab, und jede Absenkung steht daneben,
zum Wegtippen. Wo ein Solo zu hören ist, wird am Laptop gewählt.

**Nur Ihre eigenen Eingänge.** Bei mehreren Musizierenden kann jedes Tablet nur
seine eigenen zeigen: Tippen Sie oben auf den Namen des Setups und haken Sie
unter **Dieses Tablet** Ihre Eingänge an. Der Tab Sounds und der Mixer zeigen
dann diese und sonst nichts, und der Mixer lässt die geteilten Effekte und die
Ausgänge weg, die der ganzen Band gehören. Ist keiner angehakt, zeigt das Tablet alle
Eingänge. Die Wahl bleibt auf dem Tablet gespeichert, sodass sie bei jedem
anders sein kann.

**Mein Mix.** Wenn das Setup einen [Monitormix](#monitormixe-für-jeden-der-eigene-mix-auf-den-in-ears) hat,
bietet dieselbe Stelle **Ihr Monitormix** an. Wählen Sie Ihren, und der Tab Mixer
öffnet sich mit **Mein Mix**: **Mein Pegel**, dann ein Schieber für jeden
Eingang, wie Sie ihn hören, Ihre eigenen Eingänge zuerst, dann der
**Backing-Track** und jeder geteilte Effekt. Nichts hier ändert, was das
Publikum hört. Die Pegelleiste ganz oben zeigt dann Ihren Mix statt des Hauptausgangs.

Ein Link kann beides mitbringen, um ein Tablet in einem Rutsch einzurichten:
Hängen Sie `&mine=Upper,Vocal mic` und `&mix=Ears` (die Namen Ihrer Eingänge und
Ihres Mix) an die Adresse an, die das Tablet öffnet.

Die Gruppe eines Audioeingangs hat eine Schaltfläche **Stimmgerät**. Tippen Sie
darauf und spielen Sie eine Saite an: Der Ton erscheint groß, mit einer Marke, die
in der Mitte steht und grün wird, wenn die Saite stimmt. Solange das Stimmgerät
offen ist, ist der Eingang stumm, das Publikum hört also nichts; **Fertig**
bringt den Ton zurück. Geht das Tablet mit offenem Stimmgerät schlafen oder
verliert es das Netzwerk, räumt StageRig das Stimmgerät nach ein paar Sekunden
selbst weg, sodass der Eingang nie stumm bleibt.

### Das eigene Fenster eines Plugins zeigen

**GUI** rechts in der Kopfzeile jedes Eingangs öffnet das Plugin-Fenster des
aktuellen Sounds auf dem Tablet, vom Computer gespiegelt. Es steht auf der Höhe
des Sound-Namens, Sie müssen also nicht scrollen. Ist der Sound ein Split oder
ein Layer mit mehr als einem Instrument, fragt **GUI**, welches Sie meinen.
Sounds ohne Plugins haben gar keine solche Schaltfläche.

![Die Hammond B-3X von IK Multimedia, auf das Tablet gespiegelt: die echten Zugriegel, das Leslie und das Vibrato, gezeichnet vom Plugin selbst](images/tablet-plugin-gui.png)

Das ist das Plugin selbst, keine Zeichnung davon: Ziehen Sie diese Zugriegel,
schalten Sie das Leslie von langsam auf schnell, öffnen Sie ein Menü, laden Sie
ein anderes Patch. Was Sie sehen, ist das eigene Fenster des Plugins, deshalb
stimmt immer, was es zeigt, und für die einzelnen Plugins ist nichts
einzurichten.

Ist die Seite in einem Browser auf dem Computer selbst offen, gibt es nichts zu
spiegeln: **GUI** holt das echte Fenster des Plugins auf diesen Bildschirm, über
den Browser, und öffnet keinen Tab. Schließen Sie das Fenster, wenn Sie fertig
sind.

Dafür müssen `x11vnc`, `websockify`, `xdotool` und `novnc` installiert sein;
StageRig sagt es, wenn etwas davon fehlt. Es funktioniert auf X11- und
Wayland-Desktops. Zeigt das Tablet ein schwarzes Rechteck, installieren Sie
`xwayland` und melden Sie sich neu an. In einer Firewall muss dafür nichts
zusätzlich geöffnet werden.

Der Tab ist nach dem Sound benannt, sodass sich mehrere offene Plugin-Fenster auf
einen Blick unterscheiden lassen, und ein erneuter Druck auf **GUI** für
dasselbe Instrument holt den vorhandenen Tab nach vorn, statt einen weiteren zu
öffnen.

Eine Berührung drückt und hält so lange wie Ihr Finger, sodass eine Taste auf
der eigenen Tastatur des Plugins klingt, solange Sie sie halten, und ein
Zugriegel oder Drehregler sich ziehen lässt. Allerdings nur ein Finger auf
einmal: Für das Plugin ist die Spiegelung eine Maus, ein zweiter Finger wird
also ignoriert. Akkorde kommen vom Keyboard.

**+** und **-** zoomen in Schritten, und **An Bildschirm anpassen** skaliert das
ganze Fenster auf den Bildschirm (die Schaltfläche heißt dann **Originalgröße**).
**Ansicht bewegen** gibt die Berührungen an den Browser, damit Sie mit zwei
Fingern zoomen und das Plugin verschieben können; drücken Sie erneut darauf
(**Fertig verschoben**), um zu spielen. **Vollbild** blendet die Adressleiste des
Browsers aus, und **Vollbild beenden** holt sie zurück. iPhones und iPads bieten
das nicht an; legen Sie dort StageRig auf den Home-Bildschirm (unten) und öffnen
Sie die Plugin-Fenster von dort.

**Das Plugin-Fenster darf auf dem Computer nicht verdeckt sein.** Die Tipps auf
dem Tablet kommen auf dem Bildschirm des Computers als echte Mausklicks an, und
ein Klick geht an das Fenster, das an dieser Stelle zuoberst liegt. StageRig holt
das Fenster des Plugins nach vorn, wenn Sie auf **GUI** drücken, und hält es über
den anderen Fenstern, solange ein Tablet es ansieht. Scheinen die Klicks trotzdem
woanders zu landen, verdeckt es doch etwas: Schieben Sie das beiseite.

Das Fenster des Plugins wird vom selben Code geschützt wie alles andere: Es öffnet
sich über die Schaltfläche **GUI** auf einem Tablet, das den Code hat, und für
niemanden sonst im Netzwerk.

Es ist zum Einrichten und Nachstellen gedacht, weniger zum Spielen: ein Fenster,
das für eine Maus gebaut wurde. Rechnen Sie also damit, genau tippen zu müssen
und manchmal daneben zu treffen.

### Lesezeichen: der Mixer, nur einen Tipp entfernt

Ein Lesezeichen ist eine Webseite, die ein Tablet mit einem Tipp öffnet, ohne
StageRig zu verlassen. Meistens ist es der Mixer: Bei einem digitalen Mischpult,
das Sie über den Browser bedienen, können alle mitten im Song ihren eigenen
Monitormix lauter stellen und sind einen Moment später wieder bei ihrem
Notenblatt.

Jedes Lesezeichen ist eine Schaltfläche neben dem Namen des Setups, oben auf der
Seite des Tablets und auf seiner Notenblatt-Seite. Ein Tipp zeigt die Seite über
StageRig, mit einer Leiste darüber: **◀ StageRig** führt zurück, ebenso die
Zurück-Geste des Tablets. StageRig läuft darunter weiter, sodass Sie zum selben
Song und zur selben Stelle im Notenblatt zurückkehren. Die Seite bleibt geladen,
während sie verborgen ist, sodass sich ein Mixer nicht jedes Mal neu verbinden
muss.

**Eines hinzufügen.** Tippen Sie auf dem Tablet auf den Namen des Setups und
füllen Sie unten **Lesezeichen** aus: einen Namen, etwa *Meine In-Ears*, und die
Adresse der Seite, wie der Browser sie zeigt, wenn Sie den Mixer öffnen, etwa
`http://10.10.1.1`. Tippen Sie ein Lesezeichen in der Liste an, um es zu ändern;
der Pfeil rückt es nach vorn. Am Computer stehen sie unter **Lesezeichen** im
Fenster Tablets (**Tablet** in der Werkzeugleiste) und lassen sich dort anlegen,
bevor die Tablet-Steuerung überhaupt an ist: Jedes ist gesichert, sobald Sie das
Feld verlassen, in das Sie es getippt haben.

Lesezeichen werden mit dem Setup gespeichert, sodass jedes Tablet der Band sie
hat. Von einem Tablet aus lassen sie sich nur ändern, solange **Bearbeiten vom
Tablet erlauben** an ist.

**Eine Seite, die leer bleibt.** Ein paar Webseiten lassen sich nicht innerhalb
einer anderen anzeigen. Haken Sie für diese **Öffnet in einem eigenen Tab** an:
Die Schaltfläche öffnet die Seite dann in einem neuen Browser-Tab, und Sie kommen
zurück, indem Sie den Tab wechseln. **In einem Tab öffnen** in der Leiste über
einer Seite tut dasselbe einmalig.

Um Lesezeichen ohne Mischpult auszuprobieren, geht die Online-Demo der Seite des
Ui24R von Soundcraft: `https://www.soundcraft.com/ui24-software-demo/mixer.html`.
Das **?** neben **Lesezeichen** im Fenster Tablets erklärt sie in Kürze.

Das Tablet muss die Seite ebenso erreichen wie StageRig: Ein Mischpult in einem
eigenen Netzwerk ist für ein Tablet in einem anderen nicht erreichbar. Bringen
Sie Mischpult, Computer und Tablets in dasselbe Netzwerk.

### Wenn das Tablet keine Verbindung bekommt

Die häufigste Ursache ist eine Firewall auf dem Computer. Das Bild ist
verwirrend, weil der Browser des Laptops selbst die Adresse anstandslos öffnet,
während das Tablet eine Zeitüberschreitung meldet: Blockiert wird nur der Verkehr
von anderen Geräten. StageRig warnt davor, wenn es das erkennen kann. So geben Sie
den Port nur für Ihre eigenen Netzwerke frei und nicht für das Internet:

```
sudo ufw allow from 192.168.0.0/16 to any port 7777 proto tcp
sudo ufw allow from 10.0.0.0/8 to any port 7777 proto tcp
sudo ufw allow from 172.16.0.0/12 to any port 7777 proto tcp
```

Diese drei Bereiche decken Ihr WLAN zu Hause, das Netzwerk eines Veranstaltungsorts
und den eigenen Hotspot von StageRig ab. Bei einer anderen Firewall gilt dasselbe
Prinzip: Öffnen Sie TCP 7777 für private Netzwerke.

### Wenn es vor Ort kein brauchbares WLAN gibt

Gastnetze verhindern oft, dass Geräte einander sehen, und viele Bühnen haben gar
kein WLAN. **WLAN erstellen** im Tablet-Fenster lässt diesen Computer stattdessen
ein eigenes Netzwerk bereitstellen, sodass sich das Tablet direkt mit dem Laptop
verbindet und vom Veranstaltungsort nichts braucht.

![Ein eigenes WLAN bereitstellen](images/tablet-control-hotspot.png)

Bei einem Computer mit zwei oder mehr WLAN-Adaptern wird beim ersten Mal gefragt,
welcher benutzt werden soll, und nach Name und Passwort des Netzwerks; wählen Sie
solche, die Sie gern wieder verwenden. Mit einem Adapter wird nichts gefragt: Das
Netzwerk heißt *StageRig*, und StageRig denkt sich ein Passwort aus. In beiden
Fällen zeigen das Fenster Tablets und die Statuszeile den Namen des Netzwerks und
sein Passwort, und beide bleiben von da an gleich, sodass sich das Tablet beim
nächsten Gig von selbst wieder verbindet. Das Tablet tritt ihm bei wie jedem
anderen WLAN und hat weiterhin Internet über das, womit dieser Computer verbunden
ist.

Ein Computer mit nur einem WLAN-Adapter verlässt sein bisheriges Netzwerk, solange
der Hotspot läuft, was auf der Bühne normalerweise genau das Gewünschte ist. Ein
billiger USB-WLAN-Adapter gibt Ihnen ein zweites Funkmodul, um beides zu behalten;
in der Adapterliste ist gekennzeichnet, welcher welcher ist. **WLAN beenden** im
selben Fenster bringt diesen Computer in sein normales Netzwerk zurück.

### Auf den Startbildschirm legen

Auf Android wählen Sie **Zum Startbildschirm hinzufügen** im Menü von Chrome; auf
einem iPhone oder iPad in Safari **Teilen** und dann **Zum Home-Bildschirm**. Die
Seite öffnet sich danach im Vollbild mit einem eigenen Symbol, wie eine App, was
sich schon wegen des Platzes lohnt: Eine Adressleiste kostet auf einem kleinen
Bildschirm ein Fünftel der Höhe, und Plugin-Fenster brauchen sie ganz. Browser
bieten nur bei einer `https`-Adresse von sich aus an, eine Seite zu installieren,
und StageRig liefert in Ihrem eigenen Netzwerk einfaches `http`, also ist der Weg
über das Menü der richtige.

## Tempo

Plugins mit einem temposynchronen Delay, Tremolo oder Arpeggiator fragen StageRig
nach dem Tempo. Die Werkzeugleiste zeigt es, und **Tap** setzt es: Tippen Sie
viermal im Takt, und es folgt. Ein Tempo gilt für das ganze Rig, weil eine Band
einen Song in einem Tempo spielt und nicht jedes Instrument in seinem eigenen, und
es wird mit dem Setup gespeichert. Ein Song kann sein Tempo mitbringen, sodass das
Laden des Songs es setzt.

Wenn Sie das Tempo schon kennen, tippen Sie es ein: Klicken Sie auf die Zahl neben
**Tap**, und sie wird zu einem Textfeld. Tippen Sie, drücken Sie die
Eingabetaste, und das ist das Tempo; Escape lässt es, wie es war. Alles außerhalb
von 20 bis 300 wird auf das nähere Ende gezogen, statt abgelehnt zu werden, und
Nachkommastellen bleiben erhalten, 97.5 bleibt also 97.5.

Ein Pedal oder eine Taste kann es tippen, gelernt dort, wo jedes Pedal gelernt
wird: **Pedale und Tasten ▸ Tempo tippen ▸ Lernen**, dann drücken -- das ist
einfacher, als nachzuschlagen, was Ihr Keyboard sendet, und es geht auch, wenn
schon etwas zugewiesen ist. Mit einem Rechtsklick auf **Tap** geht es am
schnellsten dorthin; dort sehen Sie auch das Pedal, das es hat, und
**Controller-Nummer eingeben...** für ein Pedal, das gerade nicht zur Hand ist.

Ein Fußschalter ist die übliche Wahl; die meisten senden CC 64 oder CC 80. Dieser
Controller wirkt an jedem Eingang und in jedem Sound, er tippt also das Tempo,
was immer Sie gerade spielen, und es zählt nur das Drücken, nicht das Loslassen.

Das Tablet zeigt das Tempo und **TAP TEMPO** in seiner Kopfzeile, sodass Sie es
vom Notenständer aus setzen können. Das Tippen auf dem Tablet ist genauso genau
wie am Laptop.

Liegen mehr als zwei Sekunden zwischen zwei Tipps, beginnt die Zählung neu, sodass
Sie aufhören, nachdenken und neu anfangen können. Es zählen nur die letzten acht
Tipps, sodass einem Schnellerwerden gefolgt wird, statt es wegzumitteln.

Solange kein Backing-Track spielt, bekommen Plugins gesagt, dass die Musik
durchgehend läuft, ab Takt eins im aktuellen Tempo. Startet ein Backing-Track,
springt die Position auf dessen Takt eins und folgt ihm. Synchronisiert sich das
Delay eines Plugins trotzdem nicht, fragt es den Host womöglich einfach nie nach
dem Tempo; stellen Sie es dann im Plugin ein.

### Eine Passage loopen

**Loop** neben Pedale... loopt, was Sie auf dem ausgewählten Keyboard spielen:
Drücken Sie darauf und spielen Sie; drücken Sie erneut, und die Passage läuft von
selbst im Kreis, auf ganze Takte im Tempo des Rigs zugeschnitten (die nächste
passende Zahl, mindestens einer), während Sie darüber spielen. Noch ein Druck
hält sie an, ein weiterer startet sie von vorn; ein Rechtsklick bietet **Loop
anhalten** und **Loop löschen**. Die Schaltfläche zeigt *Aufn...*, dann *2
Takte*, dann *Loop >*.

Mit den Händen auf den Tasten geht das per Fußschalter: **Pedale... ▸ Aufnahme,
Play, Stopp**, und ein zweites Pedal für **Loop löschen**. Das Pedal loopt das
Keyboard, an dem es gedrückt wird. Drücken Sie es auf die *Eins*: Der Loop beginnt
in dem Moment, in dem Sie drücken, und endet an dem Taktstrich, der Ihrem
zweiten Druck am nächsten liegt, sodass eine Passage von einem Takt auch dann im
Takt wiederkommt, wenn Sie etwas zu lang oder zu kurz spielen. Der Loop spielt in
den Sound hinein, auf dem das Keyboard gerade steht, ein Programmwechsel ändert
also seinen Sound.

### Den Gig aufnehmen

**Optionen ▸ Der Auftritt ▸ Gig aufnehmen** schreibt jeden Ausgang in eine eigene
WAV-Datei -- *Main.wav*, *In-ears.wav* --, genau so, wie er ans Mischpult ging,
nach den Master-Effekten und der Lautstärke, und alles, was die Keyboards
gesendet haben, in *keyboards.mid*, eine Spur pro Eingang, zeitlich an der Uhr
ausgerichtet. Die Statusleiste zeigt **REC** mit der Zeit; **Optionen ▸ Der
Auftritt ▸ Aufnahme des Gigs stoppen** schließt die Dateien ab. Eine Aufnahme ist
ein nach Datum und Uhrzeit benannter Ordner in `MySetup.stagerig.recordings/`
neben dem Setup, sie reist also mit ihm wie die Notenblätter. Hören Sie eine Probe
nach, oder behalten Sie den Abend, der gut lief.

Ist im Mixer **Auch jeden Eingang aufnehmen** angehakt, enthält eine Aufnahme
auch eine Datei für jeden Eingang -- *Input - Vocals.wav*, *Input - Guitar.wav*
--, so wie er nach seinen eigenen Effekten und vor seinem Fader im Mixer klang:
eine Mehrspuraufnahme des Abends, um sie zu Hause neu zu mischen. Das gilt ab der
nächsten gestarteten Aufnahme.

### Ableton Link

**Optionen ▸ Audio und Sync ▸ Ableton Link** teilt das Tempo und den Schlag über
das Netzwerk mit allem anderen, das Link hat: Live oder Bitwig auf einem anderen
Laptop, eine Loop-App auf dem Telefon, die Software von DJs, ein Drumcomputer, der
es versteht. Zu verbinden ist nichts: Sie finden einander im WLAN (der eigene
Hotspot von StageRig geht auch), und die Tempoanzeige zeigt *Link · 2* bei zwei
anderen. Von da an sind das Tempo des Rigs und ihres eine einzige Zahl, von
welcher Seite sie auch zuletzt gesetzt wurde: Tippen Sie Ihres, und sie folgen;
wird am Schlagzeug getippt, folgen Ihr Klick, Ihre Arpeggiatoren, Delays und die
MIDI-Clock. **Play** beim Backing-Track wartet auf den nächsten gemeinsamen
Taktstrich, Einzähler inbegriffen, sodass sein Takt eins der der Band ist. Mit
**Link startet und stoppt auch die anderen** wirken Play und Stopp in beide
Richtungen; ist es aus, behält jede Seite ihr eigenes Starten und Stoppen. Ein
Netzwerk am Veranstaltungsort, das die Geräte voneinander trennt, ergibt *Link*
ohne Zahl, und sonst ändert sich nichts.

Link stammt von Ableton, ist Open Source und eingebaut -- siehe *Licence* in der
README.

### OSC-Steuerung

**Optionen ▸ Audio und Sync ▸ OSC** lässt alles, was OSC (Open Sound Control)
spricht, das Rig über das Netzwerk bedienen: TouchOSC oder Open Stage Control auf
einem Tablet, ein Lichtpult, eine Showsteuerung, ein Skript. Haken Sie **Befehle
über OSC annehmen** an, dann zeigt **Ports und Adressen...**, wohin gesendet
werden muss: die Adresse dieses Computers und der Port, an dem StageRig lauscht
(9000, sofern Sie ihn nicht ändern). Tragen Sie beides im Controller ein.

Damit der Controller zeigt, was spielt, tippen Sie seine eigene Adresse in
**Senden, was spielt, an** ein und den Port, an dem er lauscht (9001, sofern Sie
ihn nicht ändern). StageRig teilt ihm dann den Song, den Teil, den Sound jedes
Eingangs, das Tempo und ob der Backing-Track spielt mit, jedes Mal, wenn sich
davon etwas ändert.

Zahlen sind so, wie StageRig sie zeigt: Songs, Setlists, Teile und Eingänge zählen
ab 1, Sounds ab 000. Statt Zahlen gehen auch Namen, Groß- oder Kleinschreibung
ist egal: `/stagerig/song "Let It Be"`, `/stagerig/sound Upper 12`. Eine Taste,
die beim Drücken 1 und beim Loslassen 0 sendet, tut ihre Arbeit nur beim Drücken.
Fader können 0 bis 1 senden oder die 0 bis 127 von MIDI; beides wird verstanden.

| Adresse | Was sie bewirkt |
| --- | --- |
| `/stagerig/song <number or name>` | Ein Song, nach seinem Platz in der Songliste |
| `/stagerig/song/next`, `/song/previous` | Der nächste oder vorige Song der Setlist |
| `/stagerig/set <number or name>` | Eine Setlist |
| `/stagerig/set/song <number>` | Ein Song nach seinem Platz in der Setlist |
| `/stagerig/part <number or name>` | Ein Teil des gespielten Songs |
| `/stagerig/part/next`, `/part/previous` | Der nächste oder vorige Teil |
| `/stagerig/sound <input> <number or name>` | Ein Sound an einem Eingang |
| `/stagerig/knob <input> <knob> <value>` | Ein Regler oder Schalter des eigenen Bedienfelds des Sounds (*Bildschirm-Regler*), nach Name oder Platz |
| `/stagerig/cc <input> <controller> <value>` | Ein Controller in einen Eingang, als hätte dessen Keyboard ihn gesendet: So funktioniert jede MIDI-Zuordnung auch über OSC |
| `/stagerig/note <input> <note> <velocity>` | Eine Note in einen Eingang; Velocity 0 lässt sie los |
| `/stagerig/play`, `/stop`, `/playstop` | Der Backing-Track |
| `/stagerig/tempo <bpm>`, `/stagerig/tap` | Das Tempo, oder ein Tipp davon |
| `/stagerig/transpose <semitones>` | Die Transponierung des Abends |
| `/stagerig/panic` | Alle Noten gestoppt, und der Backing-Track |
| `/stagerig/refresh` | Alles Folgende noch einmal gesendet |

Zurückgesendet werden: `/stagerig/song/number`, `/song/name`, `/part/number`,
`/part/name`, `/tempo`, `/playing`, `/transpose` und für jeden Eingang *n*
`/stagerig/input/n/name`, `/input/n/sound` und `/input/n/sound/name`.

**Ein Beispiel: Open Stage Control.** Mit StageRig auf Port 9000 und Open Stage
Control auf demselben Computer:

1. Setzen Sie im Startfenster von Open Stage Control **send** auf
   `127.0.0.1:9000` und **osc-port** auf `9001`, dann starten Sie es. (Von einem
   anderen Computer aus setzen Sie die Adresse von StageRig an die Stelle von
   `127.0.0.1`.)
2. Tippen Sie in StageRig unter **Ports und Adressen...** `127.0.0.1` in
   **Senden, was spielt, an** ein (oder die Adresse des anderen Computers), Port
   9001.
3. Fügen Sie im Editor von Open Stage Control einen **button** hinzu, setzen Sie
   seine **address** auf `/stagerig/part/next` und seinen **mode** auf `tap`.
   Drücken Sie ihn: Der nächste Teil kommt.
4. Fügen Sie ein **text**-Widget mit der Adresse `/stagerig/part/name` hinzu: Es
   zeigt den Namen des Teils, sobald er sich ändert. Ein Button auf
   `/stagerig/refresh` füllt alle solchen Widgets auf einmal, nachdem ein Layout
   geöffnet wurde.

Ein Layout als Ausgangspunkt, das den Song, den Teil und das Tempo zeigt und
Tasten für die Songs, die Teile, den Backing-Track, das Tempo-Tippen und Panik
hat, liegt im Repository von StageRig:
[docs/examples/open-stage-control/stagerig.json](https://github.com/dguedry/stagerig/blob/main/docs/examples/open-stage-control/stagerig.json).
Laden Sie es herunter und öffnen Sie es mit **Session ▸ Open**. Jedes seiner
Widgets sendet an `127.0.0.1:9000`: Läuft StageRig auf einem anderen Computer,
ändern Sie ihr **target**.

Eine Taste für einen bestimmten Song hat die Adresse `/stagerig/song` und die
Nummer oder den Namen des Songs in **preArgs**. Ein Fader für einen Regler hat die
Adresse `/stagerig/knob`, den Eingang und den Regler in **preArgs**
(`["Upper", "Brightness"]`) und einen Bereich von 0 bis 1. TouchOSC wird genauso
eingerichtet: die Adresse von StageRig und Port 9000 als Host, seine eigene
Adresse und sein Port in StageRig für das, was zurückkommt.

OSC hat kein Passwort: Wer im selben Netzwerk ist und den Port kennt, kann senden.
Lassen Sie es im gemeinsamen WLAN eines Veranstaltungsorts aus, oder benutzen Sie
den eigenen Hotspot von StageRig.

### Einer MIDI-Clock folgen

Wenn ein Drumcomputer, ein Sequenzer oder ein Looper der Band das Tempo vorgibt,
kann das Rig es von dort übernehmen. **Optionen ▸ Audio und Sync ▸ Einer
MIDI-Clock folgen** listet die MIDI-Geräte am Computer auf; haken Sie das an, dem
gefolgt werden soll. Höchstens eines: Haken Sie ein anderes an, wandert der
Haken, und haken Sie dasselbe noch einmal an, endet das Folgen.

Solange die Clock dieses Geräts läuft, ist das Tempo des Rigs das der Clock, und
alles, was nach dem Tempo geht, geht mit: die synchronen Delays und
Arpeggiatoren der Plugins, der Looper, die Clock, die an andere Hardware
weitergegeben wird. Die Tempoanzeige zeigt neben der Zahl **Clock**. Drehen Sie am
Tempo des Geräts, und das Rig folgt innerhalb von etwa einem halben Schlag. Ein
hier getipptes oder eingegebenes Tempo oder das eigene Tempo eines Songs hält nur
bis zum nächsten Schlag der Clock -- solange sie läuft, gibt die Clock den Ton an.

Stoppt die Clock, zeigt die Anzeige **Keine Clock**, und das Rig behält das letzte
Tempo; Tippen und Eingeben funktionieren wieder. Steht dort **Keine Clock**,
während das Gerät spielt, sendet das Gerät seine Clock nicht: Suchen Sie in seinen
Einstellungen nach *MIDI clock out* oder *Sync out*.

**Sein Start und Stop starten und stoppen auch den Backing-Track** tut, was es
sagt, bei einem Song, der einen Backing-Track hat.

Zwei Dinge sollten Sie wissen. Das Rig folgt der *Geschwindigkeit* des Geräts,
nicht seinen Taktstrichen: Ein Delay oder ein Arpeggiator bleibt im Tempo, aber
ein langer Loop, der hier aufgenommen wurde, ist nicht an Takt eins des Geräts
gekoppelt. (Ableton Link, oben, teilt auch den Takt.) Und ein Gerät, dem gefolgt
wird, sollte nicht zugleich unter *MIDI-Clock an Hardware* angehakt sein, wenn es
weitergibt, was es empfängt: Die Clock würde im Kreis laufen. Die Wahl wird mit
dem Setup gespeichert, und einem ausgesteckten Gerät wird wieder gefolgt, sobald
es zurück ist.

### MIDI-Clock an Hardware

*Im Video:* [Mehr Eingänge, Fußschalter, Regler und MIDI-Ausgabe](https://youtu.be/2Etb9X7BH9E) zeigt einen
Drumcomputer, der dem Tempo folgt.

**Optionen ▸ Audio und Sync ▸ MIDI-Clock an Hardware** listet die MIDI-Geräte am
Computer auf; haken Sie eines an, und StageRig sendet ihm MIDI-Clock -- 24 Ticks
pro Schlag im Tempo des Rigs --, sodass ein Drumcomputer, der Arpeggiator eines
Hardware-Synths oder ein Delay-Pedal mit allem anderen im Takt bleibt. Ein
getipptes Tempo erreicht es sofort. Startet der Backing-Track, bekommt das Gerät
**Start**, sodass sein Takt eins der des Tracks ist; stoppt der Track, bekommt es
**Stop**. Es lassen sich mehrere Geräte anhaken. Die Wahl wird mit dem Setup
gespeichert.

## Die Soundliste drucken

**Optionen ▸ Der Auftritt ▸ Soundliste drucken...** schreibt ein Blatt, auf dem
steht, welche Programmnummer welchen Sound spielt, und öffnet es in Ihrem
Browser; drucken Sie es von dort. Aufgeführt sind nur Sounds, die Sie gefüllt
haben, jeder mit seiner Nummer, seinem Namen und den Instrumenten darin, geordnet
nach Eingang mit MIDI-Gerät und Kanal, und innerhalb des Eingangs nach Gruppe.
Kleben Sie es ans Keyboard, und Sie müssen sich nie merken, dass das Rhodes auf 001
liegt.

Läuft beim Drucken die Tablet-Steuerung, trägt das Blatt auch den quadratischen
Code aus dem Tablet-Fenster, sodass das Blatt am Keyboard zugleich der Weg aufs
Tablet ist.

![Der Code, wie er gedruckt wird](images/qr-example.png)

## Die Bildschirmtastatur

**Tasten** in der Werkzeugleiste öffnet unten im Fenster eine Bildschirmtastatur
mit Velocity, Sustain, Modulationsrad, Pitch-Rad und einer frei wählbaren
Controller-Nummer samt Wert. Sie spielt in den ausgewählten Eingang, auf dessen
Kanal, auf genau demselben Weg wie ein echtes Keyboard, sodass Sie damit ohne
angeschlossenes Keyboard Sounds anhören, Splits prüfen und MIDI lernen können.

Die Tasten folgen dem Instrument, das Sie anklicken: **Klicken Sie ein Instrument
an**, und die Tasten spielen dieses, auf seinem Kanal. Eine Schaltfläche neben
*Spielt in* nennt den Kanal und das Instrument (*K 5 · Upper: Big Strings*) und
listet die anderen auf. So hören Sie eine einzelne Stimme eines
Backing-Track-Sounds oder ein Instrument eines Keyboards auf *Alle Kanäle*,
dessen Sound jedem Kanal einen eigenen Sound gibt. Ein Eingang mit eigenem Kanal
spielt auf diesem und bietet keine Wahl.

Klicken Sie die Tasten mit der Maus an, oder setzen Sie den Fokus auf die
Tastatur und benutzen Sie die Computertastatur: `A S D F G H J K` für die weißen
Tasten, `W E T Y U` für die schwarzen, `Z` und `X` zum Verschieben um eine Oktave.

## Audio-Einstellungen und Latenz

Die **Puffergröße** ist, wie viel Audio der Computer auf einmal vorbereitet, in
Samples. Ein kleinerer Puffer bedeutet weniger Verzögerung zwischen Taste und Ton
und weniger Spielraum für ein langsames Plugin; 128 Samples sind 2,7 ms bei 48 kHz
und ein guter Ausgangswert für live. *Eine Puffergröße wählen*, unten, sagt,
welche Sie nehmen sollten und was zu tun ist, wenn der Ton knackst.

**Audio...** hat zwei Teile. Jede Änderung darin wirkt sofort und bleibt
erhalten: Es gibt nichts zu übernehmen oder zu speichern. Oben ist der eigene
Abschnitt von StageRig, **PEGEL UND LATENZ**:

- **Puffergröße** (nur JACK) -- der Puffer, den StageRig vom Soundsystem des
  Computers anfordert. 128 ist der Ausgangswert für live; 64, wenn der Computer
  wenig zu tun hat und Echtzeitpriorität bekommt (siehe unten). Bei ALSA ist sie
  ausgeblendet: StageRig hat das Interface für sich allein, und sein Puffer ist
  die **Puffergröße** in der Geräteauswahl darunter.
- **Das ganze System diese Puffergröße verwenden lassen, solange StageRig läuft**
  (nur JACK) -- von Anfang an eingeschaltet. Hält das ganze Audiosystem auf dieser
  Puffergröße und auf 48 kHz, solange StageRig läuft, den Ton aller anderen
  Programme inbegriffen, und stellt die vorigen Werte beim Beenden wieder her oder
  sobald Sie den Haken wegnehmen. Ohne das kann eine andere App einen großen
  Puffer erzwingen, und StageRig bekommt keinen kleinen.
- **Prozessor auf voller Geschwindigkeit halten, solange StageRig läuft** -- von
  Anfang an eingeschaltet. Hält den Computer in seinem Leistungsmodus, damit der
  Prozessor zwischen den Tönen nicht langsamer wird und zu spät antwortet, eine
  häufige Ursache für Knistern. Hält den Prozessor außerdem zwischen den Puffern
  vom Tiefschlaf ab, was etwas mehr Strom braucht: Spielen Sie am Laptop mit
  Netzteil. Der Computer kehrt in seinen üblichen Modus
  zurück, wenn StageRig beendet wird oder abstürzt. Braucht den Dienst des Systems
  für Energieprofile, den Ubuntu, Mint und Fedora haben.
  Beim Abhaken wird erst nachgefragt. Solange er aus ist, zeigt die Statusleiste
  *Leistungsmodus aus* in Orange, die Prüfung vor dem Auftritt führt ihn als
  Problem auf, und das Protokoll vermerkt es bei jedem Start.
- **Linux-Lautstärke** (nur JACK) -- die Lautstärke von Linux selbst für das
  gewählte Interface: dieselbe Einstellung wie der Lautstärkeregler des Desktops
  für dieses Gerät. Sie wirkt nach den Pegeln von StageRig, auf jedes Programm, das
  über dieses Interface spielt, sie ist also nicht der Ausgangspegel von StageRig
  (der ist unter **Optionen ▸ Audio und Sync ▸ Ausgänge und Master-Effekte...**).
  Ein neu eingestecktes USB-Gerät beginnt oft weit unter dem Maximum, was alles
  leise macht. **100%** lässt StageRig unverändert durch, und das ist auf der
  Bühne am besten: Stellen Sie die Lautstärke mit StageRig und Ihrem Verstärker
  ein. Drehen Sie Ihre Lautsprecher herunter, bevor Sie darauf drücken, denn der
  Sprung kann groß sein. Ein Interface ohne eigene Linux-Lautstärke sagt das. Bei
  ALSA wird die Zeile nicht angezeigt.

  StageRig ändert sie nie von selbst. Wenn es zum ersten Mal in ein Interface
  spielt, das Linux unter 100 % hat, fragt es einmal nach: **In StageRig
  verlegen** senkt die Ausgänge von StageRig um genau das ab, was Linux wegnahm
  (28 % sind etwa 33 dB), und stellt dann die Linux-Lautstärke auf 100 %, sodass
  das Rig genauso laut klingt wie vorher und sein Pegel dort ist, wo Sie ihn suchen
  werden. Andere Programme an diesem Interface werden lauter. **Abbrechen** lässt
  sie, wie sie ist, und StageRig fragt für dieses Interface nicht noch einmal.
- Eine Statuszeile zeigt das Gerät, die tatsächlich gelieferte Puffergröße, die
  daraus folgende Latenz, ob Echtzeitpriorität verfügbar ist, und Warnungen.

Der untere Teil ist die Geräteauswahl: Gerätetyp, Ausgabegerät und Kanäle,
Abtastrate und, für Audioeingänge, das Eingabegerät und welche seiner Kanäle
geöffnet werden. Einem Audioeingang werden nur offene Kanäle angeboten. Beim
Gerätetyp ALSA werden nur Soundkarten als Eingänge angeboten: Die Einträge für den
Systemstandard und den Soundserver sind weggelassen, weil das Lesen von ihnen
einen Absturz auslösen kann.

**Ein Audiogerät, das aus- und wieder eingeschaltet wird** -- ein Keyboard mit
eigenem USB-Audio, ein Interface, dem der Strom ausfällt --, wird von selbst
wieder verbunden, beim Gerätetyp ALSA genauso wie bei JACK, meist wenige Sekunden,
nachdem es zurück ist; die Statusleiste sagt, wann es geht und wann es wieder da
ist, und die Wahl in **Audio...** bleibt in der Zwischenzeit erhalten. Dasselbe
geschieht, nachdem das Soundsystem des Computers neu gestartet wurde.

**Audio neu öffnen**, ganz unten, schließt das Audiogerät und öffnet es neu.
Benutzen Sie es, wenn der Ton ausgefallen ist, zum Beispiel nachdem das
Soundsystem des Computers neu gestartet wurde oder ein Audiogerät zurückgekommen
ist.

### Eine Puffergröße wählen

Es gibt eine Puffergröße, auf die es ankommt, und wo sie eingestellt wird, hängt
vom Gerätetyp ab:

| Gerätetyp | Der Puffer, auf den es ankommt | Wo |
|---|---|---|
| **ALSA** (StageRig hat das Interface für sich allein) | **Puffergröße** | Die Geräteauswahl, unterer Teil von **Audio...** |
| **JACK** (über das Soundsystem des Computers) | **Puffergröße** | **PEGEL UND LATENZ**, oben in **Audio...** |

Bei ALSA ist die obere ausgeblendet, sodass nur die angezeigt wird, auf die es
ankommt.

| Puffer | Ein Puffer bei 48 kHz | Wann Sie ihn nehmen |
|---|---|---|
| 64 | 1,3 ms | Ein wenig ausgelasteter Computer mit leichten Plugins, und Sie möchten das direkteste Spielgefühl. |
| **128** | 2,7 ms | Damit fangen Sie an. |
| **256** | 5,3 ms | Wenn es bei 128 knackst: die sichere Wahl für ein USB-Interface und für große Sample-Bibliotheken. |
| 512 | 10,7 ms | Schwere Sounds auf einem langsamen Computer. Die Verzögerung wird unter den Fingern allmählich spürbar. |

Die Verzögerung, die Sie spüren, ist mehr als ein Puffer: Das Interface hält ein
paar davon in Reserve, und seine eigene Elektronik kommt noch etwas dazu. Die
Statuszeile oben in **Audio...** zeigt den wirklichen Wert für das Gerät, wie es
gerade läuft (*Ausgangslatenz*), und nach dieser Zahl sollten Sie gehen. Bei ALSA
lässt sich auch jede Größe dazwischen wählen (192, 224); die runden Werte oben
sind die, die Sie zuerst versuchen sollten.

**So wählen Sie.** Beginnen Sie bei 128 und spielen Sie ein paar Minuten lang
Ihren schwersten Sound, kräftig, und beobachten Sie dabei die Statusleiste unten
im Hauptfenster:

- Es erscheint nichts: Bleiben Sie dabei, oder versuchen Sie 64.
- ***N Aussetzer*** erscheint und steigt: Ein Plugin antwortet nicht innerhalb des
  Puffers. Gehen Sie eine Stufe höher (von 128 auf 256), oder machen Sie diesen
  Sound leichter.
- ***N Unterläufe*** erscheint und steigt: Das Interface selbst ist leergelaufen
  -- der Computer hat ihm den nächsten Puffer nicht rechtzeitig geliefert. Gehen
  Sie eine Stufe höher; hört es bei 256 nicht auf, siehe *Wenn der Ton knackst*
  unten.

Ein paar Aussetzer, während ein Sound lädt, sind normal und nicht zu hören. Beide
Zähler beginnen bei jedem Start von StageRig bei null, und jeder Unterlauf wird
mit Uhrzeit und Puffergröße ins Protokoll geschrieben, zum Nachsehen nach einer
Show. Aussetzer stehen dort ebenfalls, mit dem Namen des Plugins, das zu spät
geantwortet hat.

### Wenn der Ton knackst

Knackser auf einem schnellen Computer liegen fast nie daran, dass der Computer zu
langsam wäre. Der Reihe nach das, was sie verursacht:

1. **Der Puffer ist zu klein für diesen Sound.** Eine Stufe höher, wie oben.
2. **Das Audio läuft nicht mit Echtzeitpriorität.** Der Ton muss vor allem anderen
   auf dem Computer drankommen, sonst verzögert ihn jeder Moment, in dem irgendwo
   viel los ist -- eine Webseite, eine Datei, die kopiert wird. StageRig fordert
   das von selbst an, für das eigene Audio und das jedes Plugins, bei jedem Start
   des Audiogeräts, und hebt den tonerzeugenden Thread jedes Windows-Plugins über
   die Hintergrundarbeit dieses Plugins (Laden von der Festplatte, Durchsuchen
   seiner Bibliothek). Alles, was es von Ihnen braucht, ist die Erlaubnis: Die
   Statuszeile in **Audio...** sagt *Echtzeitpriorität verfügbar* und warnt in
   Orange, wenn nicht. Wenn sie warnt, führen Sie `ulimit -r` aus; gibt das 0 aus,
   nehmen Sie sich mit `sudo usermod -aG pipewire $USER` in die Gruppe `pipewire`
   auf, melden Sie sich dann ab und wieder an.
3. **Ein Eingang an einem anderen Gerät als der Ausgang.** Zwei Geräte sind zwei
   Taktgeber; siehe *Ein Gerät für Ein- und Ausgang* unten. Wählen Sie keinen
   Eingang, wenn Sie keinen benutzen.
4. **Der Prozessor wird zwischen den Tönen langsamer.** Lassen Sie **Prozessor auf
   voller Geschwindigkeit halten, solange StageRig läuft** angehakt.
5. **Eine andere Audio-Anwendung.** Eine DAW wie Bitwig zwingt das ganze
   Soundsystem alle paar Sekunden auf ihre eigene Puffergröße; beim Gerätetyp JACK
   zeigt StageRig dann *Takt von anderer App vorgegeben* in der Statusleiste und
   bekommt seine eigene nicht. Schließen Sie sie, oder nehmen Sie den Gerätetyp
   ALSA, an den andere Klänge nicht herankommen.
6. **Zwei USB-Audiogeräte an einer Gruppe von Buchsen.** Ältere Audiogeräte (USB
   1.1), darunter das eigene Audio eines Keyboards, teilen sich pro Gruppe von
   Buchsen eine kleine Zuteilung; siehe *... hat an seinem USB-Anschluss keinen
   Platz* unter *Wenn auf der Bühne etwas ausfällt*.

Bei einem Computer, der vor allem als Rig dient, lohnt sich einmal ein weiterer
Schritt: Linux mit eingeschaltetem Scheduling für niedrige Latenz starten. Fügen
Sie den Bootoptionen des Kernels `preempt=full threadirqs` hinzu (auf Ubuntu und
Mint: die Zeile `GRUB_CMDLINE_LINUX_DEFAULT` in `/etc/default/grub`, dann
`sudo update-grub` und neu starten). Sonst ändert sich nichts, und wenn Sie die
Wörter wieder herausnehmen, ist es rückgängig gemacht. Ein eigener
„Realtime“-Kernel ist zusätzlich dazu selten nötig und kann sich mit dem
Grafiktreiber von NVIDIA schlecht vertragen.

### Welches Gerät, und welcher Gerätetyp

**Ein Gerät für Ein- und Ausgang.** Ein Eingang an einem anderen Gerät als der
Ausgang ist ein zweiter Taktgeber, der im Gleichschritt gehalten werden muss, und
ein USB-Gerät, allen voran das eigene Audio eines Keyboards, knistert dabei bei
kleinen Puffern. Die Statuszeile warnt davor: Nehmen Sie ein Interface für beides,
oder wählen Sie keinen Eingang, wenn kein Audioeingang benutzt wird.

**Ein USB-Interface beim Gerätetyp ALSA** wird direkt von StageRig angesteuert.
Ein Puffer unter 128 Samples klingt dort wie ein kaputtes Kabel (256 ist sicher,
128 geht oft), und die Statuszeile warnt davor. Das eingebaute USB-Audio eines
Keyboards ist die Sorte, die am wenigsten verzeiht: Fangen Sie dort bei 256 an.

**JACK oder ALSA?** Beginnen Sie mit **JACK**. Es spielt
über das Soundsystem des Computers (PipeWire), das wenig Ton auf Vorrat hält und
das Interface mit anderen Apps teilt. **ALSA** gibt StageRig das Interface ganz
für sich, ohne etwas dazwischen, es kann also weniger schiefgehen. Wie viel Ton es
auf Vorrat hält, hängt vom Eingang ab. Ist ein Eingang am selben Interface wie der
Ausgang gewählt, sind es zwei Puffer (drei unter 128 Samples), und die Verzögerung
ändert sich den ganzen Abend um höchstens eine Millisekunde: an dem Interface, das wir gemessen haben, vom
Mikrofon bis zu den Lautsprechern 17 ms bei einem Puffer von 256 und 12 ms bei 128,
etwas weniger als über JACK. Ohne gewählten Eingang sind es vier Puffer, bei 256
etwa 10 ms mehr. Nehmen Sie ALSA für Mikrofone, die die geringste Verzögerung
brauchen, oder wenn das Soundsystem selbst das Problem ist. Bei ALSA zeigt die Liste jedes Interface einmal unter einem klaren Namen
(das SL73 ist **SL — USB Audio**) und öffnet es immer direkt; der HDMI-Ton von
Monitoren und digitale S/PDIF-Buchsen sind weggelassen, und ein USB-Interface
steht zuerst. Wenn Sie auf ALSA umschalten, steht der Eingang zunächst auf keinem:
Wählen Sie einen am selben Interface wie den Ausgang, falls es einen hat -- für die
kürzere Verzögerung, auch wenn nichts daran angeschlossen ist. StageRig bittet das Soundsystem des Desktops
um das Interface, und dieses gibt es frei: Andere Apps können darüber nicht
spielen, solange StageRig läuft, und es wird zurückgegeben, wenn Sie auf JACK
umschalten oder StageRig beenden. In beiden Fällen wird ein aus- und wieder
eingeschaltetes Gerät neu verbunden, und eine Wahl, die unter einem der älteren
Namen von ALSA gespeichert ist, wird von selbst auf den neuen übertragen.

## Ihr Setup speichern

Ein Setup ist eine einzige `.stagerig.json`-Datei mit allen Eingängen, Sounds,
Plugins und Zuordnungen, samt dem eigenen Zustand jedes Plugins, dazu Ihre
Songs und Setlists.

- **Speichern** / **Speichern unter...** schreiben die Datei. Die letzte Datei
  öffnet sich beim nächsten Start wieder. Neue Speicherungen benutzen
  `.stagerig.json`; eine `.performer.json` aus der Zeit vor der Umbenennung
  öffnet sich wie bisher und behält ihren Namen.
- Der Zustand der Plugins wird jedes Mal festgehalten, wenn Sie einen Sound
  verlassen, das Fenster eines Plugins schließen, einen Sound entladen oder
  speichern. Was Sie im eigenen Fenster eines Plugins verstellen, bleibt also
  erhalten.
- StageRig speichert nach einer Änderung etwa einmal pro Minute automatisch,
  und beim Beenden. Ist eine Setup-Datei offen, schreibt die automatische
  Sicherung in genau diese Datei (der Stand davor bleibt als `<name>.bak`
  erhalten). Beim Schließen von StageRig gehen die letzten Minuten also nie
  verloren -- und Beenden ohne Speichern gibt es nicht: Soll ein Setup bleiben,
  wie es war, wählen Sie **Speichern unter...** mit einem neuen Namen, bevor Sie
  es ändern. Ein Setup, das nie gespeichert wurde, oder eines, das mit einem
  neueren StageRig erstellt wurde, geht stattdessen nach
  `~/.config/StageRig/autosave.stagerig.json`. Ist die automatische Sicherung
  neuer als das Setup, das Sie öffnen, sagt es die Statusleiste.
- Ein Plugin kann für einen Moment verstummen, während es nach seinen
  Einstellungen gefragt wird. Die automatische Sicherung fragt deshalb erst,
  wenn zwei Sekunden lang nichts gespielt hat: keine Taste und kein Pedal
  gedrückt, kein Klang von einem Keyboard, kein Backing-Track. Bis dahin sichert sie
  alles andere. Eingänge mit Mikrofon oder Gitarre halten sie nicht auf.
  **Speichern** wartet nicht: Drücken Sie es zwischen den Songs, nicht mitten
  im Song.

- Bei jedem Speichern bleibt der vorige Stand als `<name>.bak` neben der Datei
  liegen. Lässt sich ein Setup nicht lesen (ein Stromausfall oder eine volle
  Platte kann eine Datei abschneiden), wird stattdessen diese Kopie geladen, und
  ein Fenster sagt es Ihnen. Ist keine von beiden lesbar, startet StageRig leer,
  sagt es, und legt die automatische Sicherung auf der Platte beiseite, bevor
  es eine neue schreibt: Gelöscht wird nichts.
- Auch frühere Stände eines Setups bleiben erhalten, in einem Ordner daneben,
  der wie die Datei heißt, mit `.history` am Ende: eine Kopie mit Datum,
  höchstens jede halbe Stunde, in der gespeichert wird, die letzten dreißig,
  oder weniger, wenn sie zusammen mehr als 500 MB belegen. Um zu einem
  zurückzukehren, schließen Sie StageRig, kopieren Sie ihn unter dem Namen des
  Setups über das Setup, und starten Sie StageRig wieder.

Eine Setup-Datei ist reiner Text, eine Kopie davon ist also eine Sicherung.

## Live spielen

**Optionen ▸ Der Auftritt ▸ Check vor dem Auftritt...** sieht sich alles an, was
sich vor dem ersten Song wissen lässt, und listet es auf, das Schlimmste zuerst:
mit einem roten Punkt, was behoben werden muss, mit einem gelben, was Sie sich
ansehen sollten, und mit einem grünen, was in Ordnung ist:

- das Audio-Interface, sein Puffer, und ob das Audio mit Echtzeitpriorität
  läuft;
- Audioblöcke, die in der letzten Minute zu spät kamen, und wie ausgelastet das
  Audio ist;
- das MIDI-Gerät jedes Keyboards und die Geräte, die MIDI-Clock bekommen;
- jedes Plugin im Setup: läuft, lädt noch, fehlgeschlagen oder auf diesem
  Computer nicht installiert -- und wie viele erst beim ersten Anwählen laden
  würden, falls das Vorausladen ausgeschaltet ist;
- jedes Plugin, das 3 ms oder mehr eigene Verzögerung hinzufügt (ein
  vorausschauender Limiter, ein linearphasiger Equalizer): Sie spüren sie
  zusätzlich zum Puffer;
- die Backing-Track-Dateien und Notenblätter der Songs im Set;
- was heute Abend passiert ist: Plugins, die abgestürzt sind und neu gestartet
  wurden, und wie oft der Schutz eingegriffen hat;
- die Stromversorgung (ein Laptop im Akkubetrieb), der Speicherplatz, den eine
  Aufnahme braucht, nicht gespeicherte Änderungen und das Tablet.

Beheben Sie die roten Punkte, drücken Sie **Erneut prüfen**, und spielen Sie.
Dann der Rest der Checkliste:

- Lassen Sie **Optionen ▸ Eingänge ▸ Speicher freigeben** ausgeschaltet und geben
  Sie StageRig vor dem ersten Song Zeit, alles zu laden. Die Zahl bei einem Sound
  in der SOUNDS-Liste ist orange, solange er lädt, und grün, wenn er bereit ist.
- Prüfen Sie, dass die Statusleiste die erwartete Puffergröße zeigt und keine
  *Aussetzer* oder *Unterläufe*.
- Lassen Sie **Gehaltene Noten beim Programmwechsel ausklingen lassen**
  eingeschaltet und stellen Sie den **Ausklang** so lang ein, dass
  Programmwechsel Ihren Ausklang nicht abschneiden.
- Merken Sie sich, wo **PANIK** ist.
- Halten Sie in Ihrem Setup einen Eingang pro Keyboard, mit Programmnummern, die
  zu den Patch-Nummern auf Ihrem Keyboard passen. So müssen Sie den Computer nie
  anfassen.

## Wenn auf der Bühne etwas ausfällt

StageRig ist so gebaut, dass kein einzelner Ausfall den Ton stoppt.

- **Ein Plugin stürzt ab.** Jedes Plugin läuft in seinem eigenen Prozess, ein
  Absturz reißt also nur dieses Plugin mit. Es wird von selbst neu gestartet, mit
  seinem gespeicherten Zustand, auf dem Sound, in dem es war. Die Statusleiste
  nennt es (*Diva hat angehalten (...). Wird neu gestartet...*), und sonst hält
  nichts an. Es wird bis zu dreimal in einer Minute neu gestartet; stürzt es
  danach noch einmal ab, bleibt es aus, statt ewig neu gestartet zu werden;
  **Neu laden** an diesem Plugin versucht es noch einmal.
- **Ein Plugin hängt.** Ein Plugin, das in seiner Audioverarbeitung feststeckt,
  stürzt nie ab; es verstummt einfach. Kommt fünf Sekunden lang kein Audio von ihm
  (zwanzig, solange sein Fenster offen ist), wird es angehalten und genauso neu
  gestartet.
- **Ein Plugin gibt Müll aus.** Jeder Ausgang läuft auf dem Weg zum Interface
  durch einen Schutz. Ein Sample, das keine Zahl ist, wird zu
  Stille, und alles, was lauter als Vollaussteuerung ist, wird sofort bis knapp
  darunter abgesenkt und dann im Lauf einer Zehntelsekunde wieder losgelassen.
  Unterhalb der Vollaussteuerung tut er nichts, er färbt den Klang also nie. Er
  ist immer an, für die PA ebenso wie für die In-Ears.
- **StageRig selbst bleibt stehen.** StageRig läuft unter einem kleinen
  Wächterprozess. Stirbt StageRig -- durch einen Absturz oder weil dem System der
  Speicher ausgeht --, wird es sofort neu gestartet und kommt mit dem Song, dem
  Teil und den Sounds zurück, auf denen es war, im selben Tempo. Der Backing-Track
  ist bereit, aber nicht gestartet; drücken Sie Play, wenn die Band wieder
  einsetzt. Die Statusleiste sagt, dass es passiert ist. Beendet ist beendet: Wenn
  Sie das Fenster schließen, Strg+C drücken oder sich vom Desktop abmelden, enden
  beide, und ein StageRig, das beim Beenden abstürzt, bleibt geschlossen. Fünf
  Abstürze in zwei Minuten oder fünf Läufe hintereinander, die jeweils keine drei
  Minuten gedauert haben (ein Plugin, das bei jedem Laden scheitert), bedeuten,
  dass mit dem Setup oder dem Computer etwas nicht stimmt: Der Wächter versucht es
  dann nicht weiter und sagt es in einem Fenster.

- **Ein Keyboard oder MIDI-Interface fällt aus.** Abgezogen, aus- und
  eingeschaltet oder ein USB-Schluckauf von einem Sekundenbruchteil: Jede Note und
  jedes Haltepedal, das es gerade hielt, wird sofort losgelassen, damit nichts
  hängen bleibt. Kommt es zurück, wird es von selbst wieder erkannt, an seinem
  Namen, egal welche Portnummer der Computer ihm diesmal gibt, und seine Regler,
  Displays und Lichter kommen mit zurück. Zwei Keyboards desselben Modells bleiben
  auf ihren eigenen Eingängen. MIDI, das StageRig nach außen sendet (Clock, Cues,
  der MIDI-Ausgang eines Instruments), folgt seinem Gerät genauso. Die Statusleiste
  sagt, wenn eines verschwindet und wenn es zurückkommt.
- **Ein Audiogerät fällt aus.** Ein Interface verliert den Strom, oder ein
  Keyboard mit eigenem USB-Audio wird aus- und eingeschaltet: StageRig behält Ihre
  Wahl in **Audio...** bei und verbindet sich zwei bis drei Sekunden nach der
  Rückkehr wieder mit dem Gerät, Eingänge eingeschlossen. In der Zwischenzeit
  speichert es nie ein Ersatzgerät über Ihre Wahl. Dasselbe geschieht, wenn das
  Soundsystem des Computers neu startet. Das funktioniert mit beiden Gerätetypen,
  ALSA und JACK, und auch bei offenem Fenster **Audio...**: Nur solange jemand in
  diesem Fenster klickt, lässt StageRig das Gerät in Ruhe.
- **Ein Audioeingang fällt aus.** Das Interface eines Mikrofon- oder Line-Eingangs
  wird abgezogen, während der Ausgang noch da ist: Die Keyboards spielen ohne ihn
  weiter, die Statusleiste sagt es, und der Eingang wird wieder geöffnet, sobald er
  zurück ist.
- **Der Ton bleibt von selbst stehen.** Kommt kein Audio mehr an, obwohl das Gerät
  noch offen aussieht, merkt StageRig das innerhalb von drei Sekunden und öffnet es
  neu; weitere Versuche folgen nach 3, 3, 6, 6, 12 und 12 Sekunden und so weiter,
  bis zu alle 30. Ein Eingang auf einem anderen Gerät als der Ausgang, der den Ton
  immer wieder anhält, wird weggelassen, damit der Ausgang weiterspielt; die
  Statusleiste nennt ihn, und **Audio neu öffnen** in **Audio...** versucht es
  erneut mit ihm (das Öffnen und Schließen dieses Fensters ebenso). Hat beim
  Typ JACK dreimaliges Neuöffnen nicht geholfen, ist das Soundsystem des Computers
  selbst stehen geblieben: StageRig startet es neu (der Ton anderer Programme setzt
  kurz aus), und nach ein paar Sekunden ist der Ton zurück. Beim Typ ALSA muss ein
  Interface, das verbunden ist und nach drei Versuchen nicht spielt, aus- und
  wieder eingeschaltet werden; die Statusleiste sagt es, und StageRig versucht es
  weiter.
- **StageRig friert ein.** Stehen Bild und Ton beide zwanzig Sekunden lang still,
  beendet der Wächter StageRig und startet es neu, wie nach einem Absturz. Ein
  eingefrorenes Bild, bei dem der Ton weiterspielt, wird in Ruhe gelassen: Der
  Auftritt geht weiter, und Sie können StageRig zwischen zwei Songs neu starten.
  In der ersten Minute nach einem Start, während die Plugins laden, greift der
  Wächter nicht ein.

Die letzte Verteidigungslinie ist ein zweiter Computer: dasselbe Setup auf einem
zweiten Laptop, über dasselbe Audio-Interface oder ein zweites, bereit zum
Übernehmen. Speichern Sie das Setup vor dem Auftritt auf beiden.

## Wie lange das Laden dauert

Sounds laden mehrere Plugins gleichzeitig, ein Rig ist also etwa in der Zeit
bereit, die sein langsamstes Plugin braucht: Hammond B-3X braucht unter Wine rund
sieben Sekunden zum Starten, egal was sonst gerade geschieht. Ein Sound, der es
benutzt, ist also in etwa sieben Sekunden bereit, und ein Rig mit acht Plugins in
ungefähr derselben Zeit. Das Fenster eines Plugins wieder zu öffnen geht sofort.

Wie viele gleichzeitig laden, ist die Hälfte der Threads des Rechners, zwischen
vier und zwölf; `parallelLoads` in der Einstellungsdatei setzt einen anderen Wert
(siehe *Dateien, die StageRig benutzt*).

## Plugin-Formate

StageRig hostet **VST3**, **CLAP**, **LV2** und **LADSPA**. Windows-VST3s und
-CLAPs, die mit yabridge eingebunden sind, erscheinen als gewöhnliche Plugins
dieses Formats.

Gesucht werden Plugins dort, wo jedes Format sie ablegt (`~/.vst3`, `~/.lv2`,
`~/.clap` sowie `/usr/lib` und `/usr/local/lib` mit `vst3`, `lv2`, `clap`
und `ladspa` darunter), wo die Distributionen sie ablegen (bei Debian und
Ubuntu `/usr/lib/x86_64-linux-gnu/...`, wo deren Calf liegt; bei Fedora
`/usr/lib64/...`), und in jedem Ordner, den Sie mit **Ordner scannen...**
hinzufügen.

**CLAP**-Plugins laden wie jedes andere Format. Eine `.clap`-Datei kann mehrere
Plugins enthalten -- Surge XT liefert den Synthesizer und sein Effekt-Rack in
einer Datei --, daher ist jeder Eintrag im Fenster Plugins ein Plugin, nicht eine
Datei.

Gestufte Parameter -- etwa ein Wellenform-Wahlschalter -- rasten auf der nächsten
Stufe ein. Der Wert, den ein Plugin zurückmeldet, kann deshalb leicht von dem
gesendeten abweichen und trotzdem dieselbe Einstellung meinen. Das ist normal und
kein Zeichen für eine verlorene Einstellung.

## Gute kostenlose Plugins für den Anfang

StageRig installiert außer dem General-MIDI-Player keine eigenen Plugins, aber für
Linux gibt es kostenlose, die gut genug für Gigs sind, und die Distributionen
haben sie als Pakete. Das Paket `stagerig-sounds` (siehe
[Kostenlose Sample-Instrumente](#kostenlose-sample-instrumente)) bringt die meisten
davon mit (unter Arch alle). Oder eine einzige Zeile holt genug für ein
brauchbares Rig; drücken Sie danach **LV2 scannen** (und **VST3 scannen**,
**CLAP scannen**, wo ein Plugin diese Formate mitbringt; fertige Sounds finden
ihre Plugins ohne Scan):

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

Instrumente:

- **Surge XT** -- ein ernsthafter Synthesizer: Pads, Leads, Bässe, Keys, mit
  eigenen Effekten. Das Erste, was Sie installieren sollten. (Fedora: von der
  Surge-Website.)
- **OB-Xf** -- der Oberheim OB-X, OB-Xa und OB-8: der große, blechige Polysynth
  der frühen 80er (*1999* von Prince, *Jump* von Van Halen). Bei Arch als Paket;
  sonst als Linux-Download unter
  <https://github.com/surge-synthesizer/OB-Xf/releases>. Gepflegt vom
  Surge-Team.
- **setBfree** -- eine Tonewheel-Orgel mit Leslie, und eine überzeugende.
- **ZynAddSubFX** -- Pads, Streicher, Glocken, Chöre; Tausende von Presets.
- **AVL Drumkits** -- akustische Drums, die nach Drums klingen und schnell laden.
- Der eingebaute **General-MIDI-Player** übernimmt das Klavier, den Bass und alles
  andere, bis Sie etwas Besseres haben.
- Der eingebaute **Sampler** spielt aufgenommene Instrumente -- allen voran einen
  echten Flügel --, und zu installieren sind nur die Aufnahmen: siehe *Kostenlose
  Sample-Instrumente* weiter unten.

Effekte:

- **Dragonfly Reverb** -- Hall-, Room- und Plate-Reverbs; das Richtige für die
  Master-Effekte.
- **LSP Plugins** -- ein komplettes Studio: Kompressoren, EQs, Limiter, Gates,
  De-Esser. Die erste Adresse für alles, was mit Dynamik oder EQ zu tun hat.
- **x42** -- Pegelanzeigen, ein Stereo-Werkzeug, ein Limiter, ein EQ, Auto-Tune.
- **Calf** -- Chorus, Vintage-Delay, Phaser, ein röhrenartiger Saturator, dazu
  eine eigene Orgel und ein eigener Mono-Synth.
- **Guitarix** -- Amps, Boxen und Pedale für eine Gitarre an einem Audioeingang.
- **ZamAudio** -- ZamComp, ZamEQ2, ZamTube: einfach und gut.

Nicht als Paket erhältlich, aber den Download von der jeweiligen Website wert, alle
nativ für Linux: **Vital** (kostenlose Version), **Odin 2** (ein Synthesizer),
**OB-Xf** (siehe oben; nur bei Arch als Paket), **Dexed** (der DX7), die
kostenlosen **Tyrell N6**, **Podolski** und **Zebralette** von u-he, **Neural Amp
Modeler** (Aufnahmen echter Amps), **Airwindows Consolidated** (Hunderte Effekte in
einem Plugin), **Cardinal** (ein Modularsystem). Plugins, die es nur für Windows
gibt, laufen über yabridge; siehe *Windows-Plugins*.

## Kostenlose Sample-Instrumente

Ein Sample-Instrument ist ein Satz Aufnahmen eines echten Instruments, Note für
Note und von laut bis leise. StageRig spielt sie selbst, auf zwei Wegen, und
keiner davon braucht ein Plugin:

| Die Dateien, die Sie haben | Was sie spielt | Wohin damit |
|---|---|---|
| **SFZ**: eine kleine `.sfz`-Datei und ein Ordner mit Aufnahmen (WAV, FLAC, AIFF oder Ogg) | **Sample-Instrument (eingebaut)** | Beliebig: Fügen Sie den Ordner unter **Optionen ▸ Sounds und Plugins ▸ Ihre eigenen Sample-Bibliotheken** hinzu |
| **Decent Sampler**: eine `.dspreset`-Datei und ihre Aufnahmen oder eine einzelne gepackte `.dslibrary`-Datei | **Sample-Instrument (eingebaut)** | Genauso: Fügen Sie den Ordner hinzu |
| **SF2** oder **SF3**: eine einzelne Soundfont-Datei | **General-MIDI-Player (eingebaut)**, mit dieser Datei als Soundfont | `~/.config/StageRig/Soundfonts/` oder das `/usr/share/sounds/sf2/` des Systems |

Gibt es eine Bibliothek in beiden Formen, nehmen Sie die SFZ-Version: Sie behält
alles, was aufgenommen wurde, und der Sampler liest sie beim Spielen von der
Platte, daher ist sie in weniger als einer Sekunde bereit und braucht wenig
Speicher. Eine Soundfont wird komplett in den Speicher gelesen.

**Der schnellste Einstieg: StageRig Sounds.** 103 kostenlose Instrumente in sieben
Paketen, ausgesucht und getestet fürs Livespielen: Klaviere (ein Flügel, ein
Klavier, ein Honky-Tonk), E-Pianos (Rhodes, Wurlitzer, CP-80, Pianet, FM), Bass,
Gitarre, Altsaxofon, vier Drumkits auf den General-MIDI-Tasten, ein Orchester
(Streicher, Blech, Holzbläser, Harfe, Pauken, ein Chor), Orgeln, Cembalo,
Mallets, Mundharmonika und Akkordeon sowie Instrumente aus aller Welt und
Handpercussion (Congas, Bongos, Cajón, ein Percussion-Kit auf den
General-MIDI-Tasten, Ukulele, Banjo, Dudelsack, Kalimba, keltische Harfe und mehr).
Jedes Paket enthält außerdem fertige Sounds aus seinen Instrumenten, und das
Plugins-Paket (28 kostenlose Plugins) hat weitere, die mit seinen Synthesizern
gemacht sind -- insgesamt 196, alle unter **+ Instrument hinzufügen ▸ Fertiger
Sound**: siehe [Fertige Sounds](#fertige-sounds). Sie sind nicht Teil von StageRig;
holen Sie sie aus demselben Repository, aus dem StageRig kam:

    sudo apt install stagerig-sounds        # Debian, Ubuntu, Mint
    sudo dnf install stagerig-sounds        # Fedora
    sudo pacman -S stagerig-sounds          # Arch

Das lädt die sieben Pakete (etwa 6,1 GB, dazu 0,65 GB für die Plugins) nach
`/usr/share/stagerig/instruments` herunter, wo StageRig sie findet, ohne dass Sie
etwas hinzufügen müssen, prüft jedes einzelne und bringt die Reverbs mit, durch
die die fertigen Sounds spielen (und die kostenlosen Plugins aus
[Gute kostenlose Plugins für den Anfang](#gute-kostenlose-plugins-für-den-anfang)). Bricht
der Download ab -- kein Netz, eine volle Platte --, versucht es
`sudo stagerig-sounds` noch einmal; wird das Paket entfernt, sind auch die
Soundpakete weg. Updates kommen mit denen des Systems.

Ohne das Paket holt **Optionen ▸ Sounds und Plugins ▸ Sounds und Plugins
herunterladen...** die Pakete, die Sie ankreuzen, nach `~/.local/share/sounds/sfz`
(die Plugins nach `~/.local/share/stagerig`), und StageRig bietet das von selbst
an, wenn es zum ersten Mal ohne eines davon startet. Dasselbe im Terminal:

    curl -fsSL https://github.com/dguedry/stagerig-sounds/releases/latest/download/install.sh | sh

Sie stammen von Salamander, FreePats, Karoryfer, Versilian und anderen, unter
CC0- und CC-BY-Lizenzen, frei für Ihre Musik; in der `CREDITS.txt` jedes Pakets
steht, wer was gemacht hat.

**Ein Flügel: Salamander.** Ein Yamaha C5, von Alexander Holm in sechzehn
Lautstärken aufgenommen, frei zu benutzen und mit Namensnennung weiterzugeben
(Creative Commons Attribution 3.0). Das Projekt FreePats stellt ihn unter
<https://freepats.zenvoid.org/Piano/acoustic-grand-piano.html> in mehreren Größen
bereit:

| Download | Größe | Wofür |
|---|---|---|
| SFZ, 48 kHz 24 Bit, FLAC | 707 MiB | Der Sampler, in voller Qualität, mit dem geringsten Platzbedarf |
| SFZ, 48 kHz 24 Bit, WAV | 1,18 GiB | Der Sampler, in voller Qualität |
| SFZ, 44,1 kHz 16 Bit, WAV | 394 MiB | Der Sampler, auf einer kleinen Platte |
| SF2 | 296 MiB | Der General-MIDI-Player. Ohne die Geräusche des Pedals und beim Loslassen der Tasten |

**Gleich ein ganzes Orchester: VCSL.** Die Versilian Community Sample Library
hat rund hundert Instrumente -- Flügel und Klaviere, Cembali, Orgeln, Harfen,
Blockflöten, Saxofone, Marimba, Vibrafon, Glocken, Drums und Percussion --, frei
für jeden Zweck, ohne dass eine Namensnennung verlangt wird (Creative Commons
Zero). Sie liegt unter <https://github.com/sgossner/VCSL> (entpackt 6 GB).

So fügen Sie eine Bibliothek hinzu -- eine dieser beiden oder jede andere in SFZ
oder Decent Sampler:

1. Laden Sie sie herunter. Die meisten Bibliotheken kommen als eine `.zip`-Datei.
2. In StageRig: **Optionen ▸ Sounds und Plugins ▸ Zip-Datei hinzufügen...**, und
   wählen Sie sie aus. StageRig entpackt sie in einen Ordner daneben (zum Beispiel
   in Downloads) und fügt diesen Ordner hinzu; sobald das Instrument spielt, kann
   die `.zip` gelöscht werden. Sie haben sie schon selbst entpackt? Dann nehmen Sie
   **Ordner hinzufügen...** und wählen den Ordner, in den sie entpackt wurde. In
   beiden Fällen wird nichts kopiert: StageRig spielt die Instrumente aus diesem
   Ordner, lassen Sie ihn also, wo er ist. (Eine Decent-Sampler-Bibliothek, die als
   eine einzelne `.dslibrary`-Datei kommt, wird genauso entpackt.)
3. **Instrument hinzufügen ▸ Sample-Instrument (eingebaut)**: Ihre Instrumente
   stehen im Menü, nach Klangart sortiert.

Ein Neustart ist nicht nötig: Das Menü sieht bei jedem Öffnen neu nach. **Optionen ▸
Sounds und Plugins ▸ Ihre eigenen Sample-Bibliotheken** listet jede Bibliothek mit
der Zahl der darin gefundenen Instrumente auf; **Entfernen** daneben nimmt sie von
der Liste und lässt den Ordner in Ruhe. (Der Ordner einer Bibliothek kann auch in
`~/.config/StageRig/Instruments/` liegen oder, für alle, die den Computer benutzen,
in `/usr/share/stagerig/instruments/`.)

**Wie sie sortiert sind.** Wer eine Bibliothek macht, ordnet ihre Ordner nach
Belieben -- VCSL nach dem System eines Museums, die Flügel unter *Zithers* --,
deshalb richtet sich StageRig nicht danach. Es liest den Namen jedes Instruments
und ordnet es nach dem ersten Instrumentenwort darin ein: *Grand Piano, Steinway B*
unter Klaviere und Tasten, *Tenor Saxophone* unter Holzbläser, *Conga* unter Drums
und Percussion. Dieselbe Regel gilt für jede Bibliothek, also wird auch die
einsortiert, die Sie nächstes Jahr herunterladen. Ein Name ohne ein
Instrumentenwort, das StageRig kennt, kommt unter **Andere**; benennen Sie seine
`.sfz`-Datei um (*Clav.sfz* in *Clavinet.sfz*), um ihn zu verschieben.

Ein Instrument, das auf mehrere Arten aufgenommen wurde, kommt in mehreren
Dateien -- *Baroque Alto Recorder - Staccato*, *- Sustain*, *- Keyswitch*. Das Menü
führt es einmal auf, und wenn Sie es wählen, startet die schlichte Fassung; seine
anderen Spielweisen stehen zusammen in seiner Liste **Presets...**. Eine
*Keyswitch*-Datei enthält alle Spielweisen auf einmal, gewählt mit den tiefsten
Tasten, und steht am Ende der Liste. Hat eine Bibliothek zwei Fassungen eines
Instruments (Salamander hat eine zweite, *Retuned*), wird jede für sich aufgeführt,
und beide teilen sich die Aufnahmen.

**Decent-Sampler-Instrumente.** Decent Sampler ist ein kostenloser Sampler, für den
viele kleine Anbieter veröffentlichen; Pianobook (<https://www.pianobook.co.uk/>,
kostenloses Konto) hat Hunderte kostenloser Instrumente dafür, viele davon
Klaviere, Keys, Pads und Texturen, von Musikern aufgenommen. StageRig spielt sie
selbst, ohne dass Sie sonst etwas installieren müssen: Fügen Sie den Ordner der
Bibliothek wie oben hinzu, und ihre Instrumente stehen im selben Menü, genauso
sortiert. Eine Bibliothek, die es als SFZ und als Decent Sampler gibt, wird einmal
aufgeführt, als SFZ. Die Bibliotheken von Pianobook dürfen Sie frei spielen, aber
nicht weitergeben: Alle laden sie selbst bei Pianobook herunter, deshalb sind sie
nicht in StageRig Sounds. Einen Sound, den Sie mit einer davon machen, können Sie
trotzdem teilen -- siehe [Die Community-Bibliothek](#die-community-bibliothek).

Was übernommen wird: die Aufnahmen und wo sie auf Tasten und Lautstärken liegen,
Lautstärken, Stimmung, Attack und Release, Round Robins, Loslass- und
Pedalgeräusche und Loops. Die Regler des Instruments beginnen dort, wo sie beim
Erstellen eingestellt wurden, und die, die die Hüllkurve des Klangs oder eine
Lautstärke ändern -- *Release*, *Attack*, ein *Room mic* --, sind seine Regler in
StageRig, auf seinen Drehregler-Seiten und auf dem Tablet wie alle anderen. Was
nicht übernommen wird: seine eigene Oberfläche, sein Reverb und andere Effekte
(nehmen Sie die von StageRig), Knöpfe, die Teile davon ein- und ausschalten (es
spielt so, wie es startet), und Hintergrundgeräusche, die ohne gedrückte Taste
laufen. Ein Instrument, das nur aus Synthesizerklängen ohne Aufnahmen besteht,
wird nicht aufgeführt. Einem, das die Bezahlversion von Decent Sampler braucht,
kann etwas fehlen. Für die eigene Oberfläche und die Effekte eines Instruments
läuft auch das Decent-Sampler-Plugin selbst unter Linux (kostenlos, von
<https://www.decentsamples.com/>, VST3): Fügen Sie es als Plugin-Instrument hinzu.

Wenn Sie lieber die SF2-Version benutzen: Legen Sie die `.sf2`-Datei in
`~/.config/StageRig/Soundfonts/`, fügen Sie **General-MIDI-Player (eingebaut)**
hinzu, und wählen Sie sie unter **Presets... ▸ Soundfont**.

**Seine Regler.** Jedes Sample-Instrument hat **Volume**, **Pan** und
**Expression**. Viele haben weitere, die bei der Erstellung benannt wurden --
Reverb, Release, der Pegel eines zweiten Mikrofons --, und die erscheinen unter
diesen Namen. Alle liegen auf den **Physische Regler**-Seiten des Instruments, die Regler
Ihres Keyboards drehen sie also, und seine Displays zeigen ihre Namen; ein Pedal
oder ein Fader wird im Bereich Regler einem davon zugeordnet, wie bei jedem
Plugin-Parameter; und das Instrumentenfeld auf dem Tablet hat für jeden einen
Schieber. **Fenster** öffnet sie am Computer als einfache Schieber. Wird ein Regler
vom Keyboard aus mit seinem eigenen MIDI-Controller bewegt, gehen Drehregler und
Schieber mit. Wo jeder Regler steht, wird mit dem Sound gespeichert. (Salamander
hat nur die drei; er ist ein Klavier und sonst nichts.)

**Mehr Instrumente.** Beide hier listen kostenlose nach Art auf -- Klaviere,
E-Pianos, Orgeln, Gitarren, Bässe, Streicher, Blech, Holzbläser, Drums:

- FreePats, <https://freepats.zenvoid.org/>: Die Seite jedes Instruments nennt
  seine Formate, Größen und Lizenz.
- SFZ Instruments, <https://sfzinstruments.github.io/>: ein Katalog von
  SFZ-Bibliotheken, kostenlos und kostenpflichtig.

Lesen Sie die jeweilige Lizenz, bevor Sie ein Instrument gegen Geld spielen oder
weitergeben; die meisten kostenlosen verlangen nur die Namensnennung. Und spielen
Sie ein neues Instrument vor dem Gig einmal durch: SFZ ist ein lockerer Standard,
und eine Bibliothek, die für einen Player gemacht ist, benutzt hin und wieder
etwas, das ein anderer nicht hat -- ein fehlender Loslassklang, eine Note, die
nicht anspricht. Lässt sich ein Instrument gar nicht lesen, zeigt die Zeile
**Neu laden** in Rot, mit dem Grund.

**Auf einem anderen Computer.** Ein Setup nennt das Instrument, nicht den Ort, an
dem es lag. Installieren Sie dort dasselbe Instrument, in `Instruments`, und das
Setup findet es. Ohne es sagt die Zeile, dass das Instrument nicht auf diesem
Computer ist, und es spielt nicht; der Rest des Sounds spielt wie gewohnt.

Sample-Instrumente gehören auf eine schnelle Platte (eine SSD): Der Sampler liest
die Aufnahme jeder Note von dort, während die Note klingt.

## Kostenlose Sounds von den großen Herstellern

Mehrere der großen Hersteller von Sample-Bibliotheken verschenken echte
Bibliotheken -- ein Orchester, Klaviere, Orgeln, einen ganzen Synthesizer -- gegen
ein kostenloses Konto. Sie laufen unter Windows, unter Linux gehen sie also durch
[VST Environment](https://github.com/dguedry/vstenv): Installieren Sie es, fügen
Sie dort die App des Herstellers hinzu, melden Sie sich an, laden Sie herunter, und
das Plugin erscheint im Fenster **Plugins** von StageRig wie jedes andere. Alle
dürfen Sie behalten, ohne Zeitlimit; geprüft im November 2026.

| Kostenlose Bibliothek | Hersteller | Gut für | Wird installiert mit |
|---|---|---|---|
| **Berlin Free Orchestra** -- 34 Instrumente aus der Berlin-Reihe: Streicher, Blech, Holzbläser, Percussion | Orchestral Tools | Orchesterflächen und -linien, Streicher unter einem Klavier | SINE Player |
| **SINEfactory** -- fügen Sie einen beliebigen Titel hinzu, und alle gehören Ihnen: Ratio (Flügel), Roads (E-Piano), Clutch (Tonewheel-Orgel), Crucible (Kirchenorgel), Spindle (Filzklavier), Helix (Streicher), Rotary (Big-Band-Bläser), Crux (E-Bässe) und mehr | Orchestral Tools | Keys, Orgel, Bläser | SINE Player |
| **Layers** -- ein ganzes Orchester, das auf eine Taste Akkorde spielt | Orchestral Tools | Große Schlüsse, Schwelleffekte | SINE Player |
| **BBC Symphony Orchestra Discover** -- 34 Instrumente, etwa 240 MB | Spitfire Audio | Orchesterschichten auf einem kleinen Computer | Spitfire-Audio-App |
| **Spitfire Symphony Orchestra Discover** -- 44 Instrumente | Spitfire Audio | Orchesterschichten | Kontakt Player (Native Access) |
| **Komplete Start** -- Kontakt Factory Selection 2, Analog Dreams, Massive X Player, Guitar Rig 7 Player und mehr, 2 bis 17 GB | Native Instruments | Pads, Synthesizer, Chor, Gitarren-Amps | Native Access |
| **The Free Orchestra** | ProjectSAM | Filmorchester | Native Access (Kontakt Player) |
| **Analog Lab Play** -- 100 Sounds aus der V Collection von Arturia, darunter ein Flügel, eine B-3 und klassische Synth-Keys | Arturia | Ein Plugin mit ein wenig von allem | Arturia Software Center |
| **SampleTank 4 CS** -- 50 Instrumente, etwa 4 GB | IK Multimedia | Keys, Bass, Drums und Pads für den Alltag | IK Product Manager |
| **HALion Sonic** mit den kostenlosen Bibliotheken von Steinberg, darunter Taped Vibes (ein Wurlitzer) | Steinberg | E-Piano, Klaviere | Steinberg Download Assistant |

Wie sich die App jedes Herstellers in VST Environment verhält, steht in dessen
[Kompatibilitätstabelle](https://github.com/dguedry/vstenv#what-works). SINE
Player funktioniert, aber seine Anmeldefelder zeigen nicht, was Sie tippen: Tippen
Sie sorgfältig, es ist da. Die Spitfire-Audio-App öffnet sich und lässt sich
durchstöbern, aber dass Anmelden und Installieren damit klappen, ist noch nicht
bestätigt.

Drei Dinge sollten Sie vorher wissen:

- **Kontakt Player oder volles Kontakt.** Der kostenlose Kontakt Player spielt nur
  Bibliotheken, die für ihn gemacht sind, also die, die sich über Native Access
  installieren (alle oben genannten). Jede andere Kontakt-Bibliothek -- die
  meisten kostenlosen aus dem Netz, auch die Kontakt-Versionen von Pianobook --
  läuft 15 Minuten und hört dann auf, es sei denn, Sie besitzen das volle Kontakt.
  Gibt es eine kostenlose Bibliothek auch als **Decent Sampler** oder **SFZ**,
  nehmen Sie die: StageRig spielt sie, ohne dass Sie sonst etwas installieren
  müssen (siehe *Kostenlose Sample-Instrumente*).
- **Spitfire LABS gibt es nicht mehr.** Spitfire hat LABS am 31. Oktober 2026
  eingestellt: Es lässt sich nicht mehr installieren oder erneut herunterladen.
  Seine Sounds sind zu Splice INSTRUMENT umgezogen, das in VST Environment noch
  nicht ausprobiert wurde.
- **Nichts für StageRig:** Muse Sounds spielen nur in MuseScore, und die
  kostenlose Testversion von Pianoteq lässt einige Noten stumm und hört nach
  20 Minuten auf. Ein gekauftes Pianoteq ist ein hervorragendes natives
  Linux-Klavier.

## Windows-Plugins

**Optionen ▸ Sounds und Plugins ▸ Windows-Plugins...** ist der Einstieg (dieselbe
Schaltfläche gibt es in **Plugins...** als **Windows-Plugins (vstenv)...**). Sie
öffnet [VST Environment](https://github.com/dguedry/vstenv) (vstenv), eine eigene
kostenlose App, die Windows-Plugins mit den Installationsprogrammen und Apps ihrer
Hersteller installiert (Native Access, IK Product Manager und dergleichen), die
Windows-Kompatibilitätsschicht einrichtet, unter der sie laufen, und sie für
StageRig einbindet. Ist sie nicht auf dem Computer, bietet die Schaltfläche an, sie
zu installieren: als Flatpak, in Ihren persönlichen Ordner, und Flatpak selbst
zuerst, wo es fehlt (das System fragt für diesen Schritt nach Ihrem Passwort; der
Download der App ist rund ein Gigabyte groß).

Dort installierte Plugins erscheinen von selbst in StageRig, wie jedes Plugin:
StageRig beobachtet jeden Ordner, in dem Plugins installiert sind, wartet, bis eine
Installation fertig ist, sieht sich die neuen Dateien an, und die Statuszeile sagt
*Bereit zum Hinzufügen: ...*, wenn sie in **+ Instrument hinzufügen...** stehen.
Auf einem Computer, auf dem StageRig noch nie gescannt hat, sieht es sich alles
einmal an; das beginnt ein paar Sekunden nach dem ersten Start und dauert einige
Minuten. Nur Dateien, die es noch nie angesehen hat, lösen das aus; ein an Ort und
Stelle neu geschriebenes Plugin, etwa eine Brücke nach einem Update, ändert nichts,
und **Scannen** in **Plugins...** ist dafür weiterhin da. Ein Plugin, das beim
Ansehen hängt, wird in **Plugins...** als abgeschaltet aufgeführt; eines, das sich
nicht laden lässt, wird in der letzten Zeile des Scans unter *Nicht ladbar* genannt
und beim nächsten Scan erneut versucht, und der Health-Tab von vstenv weiß meist,
warum.

Nichts in StageRig hängt von vstenv ab: Jede
[yabridge](https://github.com/robbert-vdh/yabridge)-Einrichtung funktioniert, über
dieselben Ordner, und weitere Ordner lassen sich mit **Ordner scannen...**
hinzufügen. Wenn Sie Wine selbst einrichten, benutzt StageRig dasselbe Wine wie
Ihre Desktop-Sitzung; ein Plugin, das aus dem Terminal läuft, läuft also auch über
den Starter.

Während das Installationsprogramm eines Herstellers ein Plugin ersetzt, fehlt die
eingebundene Datei kurz. StageRig meldet dann *yabridge-Verknüpfung zeigt auf eine
fehlende Datei*, statt das Plugin abzuschalten; scannen Sie noch einmal, wenn die
Installation fertig ist.

## Wenn etwas schiefgeht

| Was Sie sehen | Was es bedeutet | Was zu tun ist |
|---|---|---|
| *... hat angehalten (...). Wird neu gestartet...* in der Statusleiste | Ein Plugin ist abgestürzt oder hängt. Nur dieses Plugin ist betroffen, und es kommt von selbst zurück. | Nichts. Wenn eines das immer wieder tut, nehmen Sie für diesen Sound ein anderes Plugin. |
| Die Zeile eines Instruments ist rot, mit **Neu laden** statt **Fenster** | Dieses Plugin wurde dreimal in einer Minute neu gestartet, ist noch einmal abgestürzt und blieb aus. | Drücken Sie **Neu laden**, um es noch einmal zu versuchen. |
| *StageRig ist abgebrochen und hat sich selbst neu gestartet* | StageRig ist abgestürzt, und der Wächter hat es neu gestartet, auf demselben Song. | Drücken Sie Play, falls ein Backing-Track lief. Notieren Sie, was Sie gerade getan haben, und melden Sie es. |
| Ein Plugin steht im Fenster Plugins als *Abgeschaltet* | Es ist beim Scannen zweimal hängen geblieben, oder Sie haben es entfernt. | Wählen Sie es aus und drücken Sie **Auswahl entfernen**, um ihm noch eine Chance zu geben; **Liste leeren** vergisst alle Plugins, auch die abgeschalteten, für einen Scan ganz von vorn. |
| Ein Plugin zeigt jedes Mal einen Dialog, wenn es angesehen wird (keine Lizenz, eine Demo, die nervt) | Es wird immer geladen, wenn sein Ordner gescannt wird. | Wählen Sie es in **Plugins...** aus und drücken Sie **Auswahl entfernen**: Es wird abgeschaltet und von späteren Scans in Ruhe gelassen, bis Sie es auf demselben Weg wieder einschalten. |
| *N Aussetzer* oder *N Unterläufe* steigt beim Spielen | Die Plugins oder der Computer kommen mit dem Puffer nicht mit. | Erhöhen Sie die Puffergröße in **Audio...**, oder prüfen Sie das Echtzeit-Scheduling. |
| *Takt von anderer App vorgegeben* | Eine andere Audioanwendung erzwingt die Puffergröße des Systems. | Schließen Sie sie, oder stellen Sie ihre Puffergröße passend ein. |
| *Das Soundsystem des Computers ist stehen geblieben. StageRig startet es neu* | Beim Typ JACK: Das Soundsystem (PipeWire) ist da, bewegt aber keinen Ton mehr, meist nachdem sich ein USB-Gerät aufgehängt hat. | Nichts: StageRig startet es neu, und in ein paar Sekunden ist der Ton zurück (auch der Ton anderer Programme setzt kurz aus). `restartSoundSystem` in der Einstellungsdatei schaltet das ab. |
| *Der Eingang ... ist weg. StageRig spielt ohne ihn weiter* | Das Interface eines Audioeingangs wurde abgezogen oder ausgeschaltet. | Nichts: Die Keyboards spielen weiter, und der Eingang wird wieder geöffnet, sobald er zurück ist. |
| *... ist verbunden, spielt aber nicht. Schalten Sie es aus und wieder ein* | Ein Interface beim Typ ALSA, das sich öffnen lässt und dreimal hintereinander keinen Ton gibt. | Schalten Sie es aus und wieder ein, oder ziehen Sie es für ein paar Sekunden ab. StageRig versucht es weiter, in größeren Abständen, damit sich das Audio eines USB-Keyboards nicht aufhängt. |
| *... hat an seinem USB-Anschluss keinen Platz für seinen Ton* | Zwei USB-1.1-Audiogeräte (ein älteres Interface, das eigene Audio eines Keyboards) teilen sich eine Gruppe von USB-Buchsen, die nur für eines davon Platz hat. | Stecken Sie eines in eine Buchse einer anderen Gruppe oder in einen USB-2.0-Hub mit einer eigenen Spur pro Buchse, oder schalten Sie das andere aus; dann **Audio neu öffnen**. |
| *Das Soundsystem des Computers antwortet nicht mehr* | Ein USB-Audiogerät hat sich aufgehängt (im Kernel-Log steht *usb_set_interface failed (-110)*), und PipeWire wartet vergeblich darauf. | Schalten Sie dieses Gerät aus und wieder ein, oder ziehen Sie es für ein paar Sekunden ab. StageRig läuft währenddessen weiter und nimmt das Gerät wieder auf. |
| Bei ALSA kein Ton, und im Log steht *sound card N still in use by another application* | Eine andere Anwendung, die sich nicht an die gemeinsame Nutzung der Soundkarte durch den Desktop hält (ein alter JACK-Server oder eine App, die direkt mit der Karte spricht), hat das Interface offen. | Schließen Sie diese Anwendung und drücken Sie **Audio neu öffnen**, oder wählen Sie JACK. |
| Rauschen oder Knistern an einem USB-Interface beim Typ ALSA | Der Puffer liegt unter 128 Samples, oder der Eingang ist auf einem anderen Gerät als der Ausgang. | Stellen Sie in **Audio...** 256 (oder 128) ein und dasselbe Interface für Eingang und Ausgang; die Statuszeile sagt, was von beidem es ist. |
| Ein kurzes Rauschen nach **Speichern** während des Spielens | Ein Plugin verstummt, während es nach seinen Einstellungen gefragt wird. Die automatische Sicherung wartet auf zwei ruhige Sekunden, **Speichern** nicht. | Drücken Sie **Speichern** zwischen den Songs statt mitten im Song. |
| Kein Ton, Plugin geladen | Das Instrument ist ausgeschaltet, der Tasten- oder Anschlagsbereich schließt aus, was Sie spielen, der Pegel steht auf Minimum, oder der MIDI-Kanal ist falsch. | Prüfen Sie die Regler des Instruments; mit der Bildschirmtastatur schließen Sie den Controller als Ursache aus. |
| *X ist weg: Stecken Sie es wieder ein, dann wird es wieder erkannt.* | Ein MIDI-Gerät hat die Verbindung verloren. Alles, was es hielt, wurde losgelassen. | Prüfen Sie Kabel und Strom. Es verbindet sich von selbst wieder, und *X ist verbunden* sagt es Ihnen. |
| *X wieder verbunden.* | Ein USB-Gerät war einen Moment weg und kam zurück. | Nichts: Seine Ports wurden wieder geöffnet. Passiert es öfter, tauschen Sie das Kabel, oder stecken Sie das Gerät an einen Anschluss am Computer selbst statt an einen Hub. |
| *Audio: X ist weg. Schalten Sie es wieder ein: StageRig verbindet sich von selbst neu.* | Das gewählte Audiogerät ist verschwunden. | Prüfen Sie Strom und Kabel. *X ist zurück: Der Ton ist wieder da* folgt innerhalb von etwa zwei Sekunden nach seiner Rückkehr. |
| *Audio: X spielt nicht mehr. StageRig öffnet es neu.* | Der Ton blieb stehen, obwohl das Gerät noch verbunden ist. | Meist nichts: *ist zurück* folgt. Wiederholt es sich, siehe *Überhaupt kein Ton* weiter unten. |
| *Audio: Der Eingang X hält immer wieder den Ton an, daher spielt StageRig ohne ihn weiter.* | Dieses Eingangsgerät klemmt und hielt den Ausgang auf. | Prüfen Sie es, dann drücken Sie **Audio neu öffnen** in **Audio...**. Ein Neustart des Computers löst ein klemmendes Gerät. |
| Das Keyboard ist nach dem Einstecken stumm | Der Eingang ist auf ein anderes Gerät eingestellt, oft eines, das als *(getrennt)* angezeigt wird, oder auf den falschen Kanal. | Prüfen Sie **MIDI-Gerät** und **Kanal** des Eingangs. Ein Keyboard kann mehrere Ports haben: Nehmen Sie den für seine Tasten (bei einem Studiologic SL *SL CTRL*). **Optionen ▸ Eingänge ▸ MIDI-Geräte neu suchen** ist nur eine Notlösung. |
| Eine Pad-Box, eine Reglerbox oder ein Fußschalter tut nichts, und MIDI lernen hört das Gerät nicht | StageRig hört nur auf die Geräte, auf denen Ihre Eingänge liegen: Ein zweites Gerät wird erst gehört, wenn es zu einem gehört. | Wählen Sie den Eingang des Keyboards, drücken Sie **Controller hinzufügen...** unter seinem MIDI-Gerät, und kreuzen Sie das Gerät an. Seine Regler lassen sich dann lernen wie die des Keyboards selbst. |
| Das Fenster **Lernen** wartet immer weiter | Es hört das Bedienelement nicht: Es sitzt an einem Keyboard, dem StageRig nicht zuhört, oder sendet nichts. Hört es eines, das nicht geht, sagt es warum. | Prüfen Sie, ob das Keyboard das MIDI-Gerät eines Eingangs ist; **Optionen ▸ Eingänge ▸ MIDI-Monitor...** zeigt, was ankommt. |
| Überhaupt kein Ton, auch nicht mit **Test** in **Audio...** | Die Linux-Lautstärke für dieses Interface ist heruntergeregelt, oder das Soundsystem steckt fest: Ein klemmender Eingang auf demselben Gerät hält auch den Ausgang auf. | Drehen Sie **Linux-Lautstärke** in **Audio...** auf. Liegt es nicht daran, drücken Sie **Audio neu öffnen**; bleibt es stumm, wählen Sie für StageRig einen anderen Eingang (oder keinen). Ein Neustart des Computers löst ein klemmendes Gerät. |
| Ein Keyboard mit eigenem USB-Audio trennt sich alle paar Sekunden | Sein digitaler Ausgang (IEC958) wurde gewählt, den manche Keyboards nicht spielen können. | Wählen Sie stattdessen seinen analogen Ausgang (zum Beispiel *SL Analog Stereo*), in **Audio...** und in den Klangeinstellungen des Systems. |
| Programmwechsel vom Keyboard bewirken nichts | Sie kommen auf einem Kanal an, auf den der Eingang nicht achtet, oder **Auf Programmwechsel reagieren** ist aus. | Stellen Sie **Auf Kanal** auf *Jeder Kanal*; kreuzen Sie **Auf Programmwechsel reagieren** an. **Optionen ▸ Eingänge ▸ MIDI-Monitor...** zeigt, auf welchem Kanal jeder ankam und warum er ignoriert wurde. |
| Ein Programmwechsel wechselt alle Keyboards, den Teil oder den Song statt eines einzelnen Sounds | **Programmwechsel wählen den Teil** oder **den Song** ist eingestellt. | Wählen Sie **Programmwechsel wählen einen Sound** (Song-Fenster oder **Optionen > Eingänge**); die Statuszeile sagt, was jeder Druck bewirkt hat. Siehe *Was ein Programmwechsel ändert*. |
| **Nächster Teil** scheint nichts zu tun, solange der Backing-Track läuft | Die Teile des Songs kommen **am Ende des Teils**: Der Wechsel wartet, bis der laufende Teil zu Ende ist (das Bedienfeld zeigt *> Chorus*), und ist nichts gewählt, läuft der Track ohnehin in den nächsten Teil weiter. | Stellen Sie **Ein gewählter Teil beginnt** auf *beim nächsten Takt* (Song-Fenster), um sofort weiterzugehen; siehe *Wann ein Teilwechsel greift*. |
| Ein Sprung landet neben dem Schlag | Das Tempo des Songs oder **Erster Schlag** passt nicht zu den Dateien. | Korrigieren Sie beides unter **BACKING-TRACK** (Tempo finden, die Schlag-Schaltflächen), bis der Klick auf der Musik sitzt. |
| Eine Note hängt | Ein Plugin hat ein Note-off verpasst. | Drücken Sie **PANIK**. |
| *Mit einem neueren StageRig erstellt* beim Öffnen eines Setups | Die Datei wurde mit einer neueren Version gespeichert. Was diese Version nicht kennt -- ein neuerer Effekt, eine neuere Einstellung --, wurde nicht geladen. | Aktualisieren Sie StageRig. Bis dahin fragt **Speichern** nach, bevor es die Datei überschreibt, beim Beenden bleiben Ihre Änderungen stattdessen in der automatischen Sicherung, und **Speichern unter...** legt eine eigene Kopie an. |
| Die Parameterliste scheint endlos | Ein Plugin, das seine MIDI-Controller für jeden Kanal einzeln auflistet. | Tippen Sie in das Suchfeld; siehe *MIDI-Zuordnungen*. |
| Ein leeres Plugin-Fenster, das nicht reagiert | Ein Plugin, das nur für die Audiobearbeitungs-Erweiterung einer DAW gemacht ist. | Nehmen Sie die gewöhnliche Version des Plugins. |
| Das Tablet meldet eine Zeitüberschreitung, während der Browser des Laptops die Seite öffnet | Die Firewall des Computers. | Siehe *Wenn das Tablet keine Verbindung bekommt*. |
| Das Tablet zeigt ein schwarzes Rechteck statt des Plugins | Die Desktop-Sitzung hat kein X-Display für die Spiegelung. | Installieren Sie `xwayland` und melden Sie sich neu an. |
| Das Tippen auf dem Tablet landet woanders | Ein anderes Fenster verdeckt das Fenster des Plugins am Computer. | Schieben Sie es beiseite; siehe *Das eigene Fenster eines Plugins zeigen*. |
| Das Fenster eines Spitfire-Plugins (BBC Symphony Orchestra, LABS, Originals) hängt sich auf oder lässt das Plugin abstürzen, wenn es zum ersten Mal geöffnet wird | Es zeichnet mit OpenGL, das unter Wine Fehler auslöst. | Öffnen Sie im Wine-Prefix `drive_c/users/<you>/AppData/Roaming/Spitfire Audio/Settings/<plugin>.settings`, ändern Sie `defaultOpenGL` von `1` auf `0`, und drücken Sie dann **Neu laden**. Es sieht genauso aus. |

### Schritt für Schritt, auf der Bühne

**Überhaupt kein Ton.**

1. Spielen Sie auf der Bildschirmtastatur. Klingt sie, liegt das Problem beim
   Keyboard oder seinem Eingang: Weiter bei *Ein Keyboard ist stumm*.
2. Suchen Sie in der Statusleiste nach einer Meldung mit *Audio:*, und warten Sie
   zwei oder drei Sekunden: Ein Gerät, das ausgefallen ist, wird von selbst wieder
   verbunden.
3. Drücken Sie **PANIK**: Vielleicht hängt ein Plugin in einem stummen oder
   verklemmten Zustand.
4. Öffnen Sie **Audio...**. Prüfen Sie das Ausgabegerät und dass
   **Linux-Lautstärke** aufgedreht ist. Drücken Sie **Test**.
5. Drücken Sie **Audio neu öffnen**.
6. Immer noch nichts, und das Gerät ist angeschlossen und an: Schalten Sie es aus
   und wieder ein; StageRig verbindet sich neu, wenn es zurückkommt.
7. Letzter Ausweg: Beenden Sie StageRig und starten Sie es neu. Es kommt mit
   demselben Song und denselben Sounds zurück.

**Ein Keyboard ist stumm.**

1. Beobachten Sie beim Spielen die Pegelanzeige des Eingangs in der Liste
   Eingänge: Bewegt sie sich, kommen die Noten an, und das Problem liegt beim
   Sound (Instrument aus, Bereich, Pegel).
2. Wenn nicht, prüfen Sie **MIDI-Gerät** und **Kanal** des Eingangs. Ein Gerät, das
   als *(getrennt)* angezeigt wird, ist nicht da: Prüfen Sie Kabel und Strom.
3. Ein Keyboard mit mehreren Ports muss den für seine Tasten benutzen (bei einem
   Studiologic SL *SL CTRL*).
4. **Optionen ▸ Eingänge ▸ MIDI-Geräte neu suchen**, als Notlösung.

**Eine Note hängt.** Drücken Sie **PANIK**. Ein Keyboard, das die Verbindung
verliert, lässt alles von selbst los; bleibt etwas hängen, hat ein Plugin ein
Note-off verpasst.

**Knistern, Klicken oder Aussetzer.**

1. Die Statuszeile in **Audio...** nennt die üblichen Ursachen: ein Eingang auf
   einem anderen Gerät als der Ausgang, ein zu kleiner Puffer, kein
   Echtzeit-Scheduling.
2. Erhöhen Sie den Puffer um eine Stufe (128 auf 256). Beim Typ ALSA ist das
   **Puffergröße** im unteren Teil von **Audio...**; bei JACK **Puffergröße**
   ganz oben.
3. Lassen Sie **Prozessor auf voller Geschwindigkeit halten, solange StageRig
   läuft** angekreuzt.
4. Schließen Sie andere Audioanwendungen.
5. Steigt in der Statusleiste *N Aussetzer*, antwortet ein Plugin zu spät;
   bei *N Unterläufe* läuft das Interface leer. In beiden Fällen: ein größerer
   Puffer oder ein leichterer Sound.
6. Fing es an, nachdem ein Audiogerät ausgefallen und zurückgekommen war, starten
   Sie StageRig einmal neu und aktualisieren Sie es: Eine ältere Version verlor
   beim ersten Wiederverbinden die Echtzeitpriorität des Audios.

*Eine Puffergröße wählen* und *Wenn der Ton knackst*, unter *Audio-Einstellungen
und Latenz*, gehen jeden dieser Punkte durch.

**StageRig ist eingefroren.** Spielt der Ton weiter, bringen Sie den Song zu Ende
und starten StageRig zwischen den Songs neu. Sind Bild und Ton beide stehen
geblieben, startet es innerhalb von etwa zwanzig Sekunden von selbst neu (nicht in
der ersten Minute nach einem Start).

### Das Log

Alles, was StageRig und seine Plugins melden, wird in
`~/.config/StageRig/stagerig.log` geschrieben, egal wie StageRig gestartet wurde.
So lässt sich ein Problem bei einem Auftritt hinterher untersuchen. Das vorige
bleibt als `stagerig.log.1` erhalten, sobald es 10 MB überschreitet. Jeder Start
beginnt mit `=== StageRig started <date> ===`. Zeilen, nach denen sich zu suchen
lohnt:

| Zeile | Bedeutung |
|---|---|
| `[audio-watch HH:MM:SS] Audio: ... has gone` / `... is back: sound restored` | Ein Audiogerät war weg und kam zurück, mit den Uhrzeiten. |
| `[audio-watch] reopening: out '...', in '...' (attempt N)` | StageRig hat das Audio neu geöffnet; ein hohes N heißt, dass sich ein Gerät nicht öffnen ließ. |
| `[audio-watch ...] ... stopped playing` | Der Ton blieb stehen, obwohl das Gerät noch verbunden war. |
| `[audio-watch HH:MM:SS] N underruns on ...` | Das Audio-Interface lief N-mal leer (Klicks oder Lücken), mit der Puffergröße zu diesem Zeitpunkt. Viele davon heißen: größerer Puffer. |
| `[audio-watch ...] ... the computer's sound system has stopped running` | PipeWire bewegte keinen Ton mehr; StageRig hat es neu gestartet. |
| `[audio-watch ...] ... the input ... has gone` / `... is back` | Das Interface eines Audioeingangs war weg und kam zurück; der Ausgang spielte weiter. |
| `[watch] StageRig stopped (...); starting it again` | StageRig ist abgestürzt und wurde neu gestartet. |
| `[watch] ... not starting it again` | Der Wächter hat nach wiederholten Fehlschlägen beim Start aufgegeben. |
| `[watch] StageRig has stopped responding` | StageRig ist eingefroren und wurde neu gestartet. |
| `[audio] ...` ganz oben | Die Audio-Einrichtung, mit der es gestartet ist. |

Zeilen, die mit einer Uhrzeit und dem Namen eines Plugins in Klammern beginnen,
stammen von diesem Plugin (Windows-Plugins sagen viel; das meiste ist harmlos).
`scripts/stagerig-check` im Quellcode prüft den Rechner, ohne etwas zu ändern. Wenn
Sie ein Problem melden, legen Sie das Log bei und schreiben Sie, was Sie gerade
getan haben und wann.

## Dateien, die StageRig benutzt

| Pfad | Was es ist |
|---|---|
| `~/.config/StageRig/stagerig.log` | Das Log: was passiert ist, mit Uhrzeiten (siehe *Das Log*). |
| `~/.config/StageRig/StageRig.settings` | Fenster, Audiogerät, Scan-Ordner, bekannte Plugins, Optionen zur Feinabstimmung. |
| `~/.config/StageRig/autosave.stagerig.json` | Die laufende automatische Sicherung. |
| `<name>.stagerig.json.bak`, `<name>.stagerig.json.history/` | Neben Ihrer Setup-Datei: der vorige Stand und frühere Stände mit Datum. |
| `~/.config/StageRig/mapping-templates.json` | Ihre gespeicherten Zuordnungsvorlagen für einzelne Plugins. |
| `~/.config/StageRig/Knob layouts/` | Ihre Reglerbelegungen, je eine `*.stagerig-controls`-Datei: Importieren und exportieren Sie sie über die Schaltfläche **Physische Regler** eines Instruments. |
| `~/.config/StageRig/icons/` | Zwischengespeicherte Plugin-Symbole. |
| `~/.config/StageRig/Instruments/` | Sample-Instrumente für den eingebauten Sampler: je ein Ordner mit seiner `.sfz`-Datei und den Aufnahmen. |
| `~/.config/StageRig/Instrument levels.json` | Wie weit jedes hinzugefügte Sample-Instrument angehoben oder abgesenkt wird, damit es zu den anderen passt; so wird es nur einmal gemessen. |
| `~/.config/StageRig/My sounds/` | Fertige Sounds, die Sie gespeichert haben, je eine `.stagerig-sound`-Datei. |
| `~/.config/StageRig/My effects/` | Fertige Effekte, die Sie behalten haben, je eine `.stagerig-effects`-Datei. |
| `~/.config/StageRig/Sample libraries.txt` | Die Ordner mit Sample-Bibliotheken, die Sie unter **Optionen ▸ Sounds und Plugins ▸ Ihre eigenen Sample-Bibliotheken** hinzugefügt haben, einer pro Zeile. |
| `~/.config/StageRig/Looks/` | Ihre eigenen Farben, wenn Sie welche möchten: siehe unten. |
| `~/.config/StageRig/RecentlyCrashedPluginsList` | Das Plugin, das gerade angesehen wird, falls StageRig selbst während eines Scans stehen bleibt. |
| `~/.config/StageRig/Plugins seen.json` | Die Plugin-Dateien, die StageRig schon angesehen hat, damit nur neue einen Scan auslösen. |
| `~/.config/StageRig/Stand-ins.json` | Die Ersatzinstrumente, die Sie mit **Diese Auswahl merken** gewählt haben. |
| `~/.config/StageRig/StageRig.settings.unreadable-<date>` | Eine Einstellungsdatei, die sich nicht lesen ließ (ein Stromausfall kann eine abschneiden), beiseitegelegt; StageRig startet mit frischen Einstellungen. |
| Ihre `*.stagerig.json` | Ihr Setup. Bewahren Sie es auf, wo Sie möchten. |
| `<your setup>.charts/` daneben | Die Notenblätter und Backing-Track-Dateien der Songs, beim Hinzufügen hineinkopiert, damit das Setup und seine Dateien zusammen reisen. Von einer bearbeiteten MIDI-Datei bleibt die erste Fassung hier als `<name>.orig.mid` erhalten. |

Der General-MIDI-Player ist FluidSynth (*libfluidsynth3*, bei Fedora
*fluidsynth-libs*) mit GeneralUser GS von S. Christian Collins, aus dem
Plugins-Paket von StageRig (dessen Ordner `Soundfonts`); ohne das Paket ist es die
Soundfont, die Ihre Distribution installiert (*fluid-soundfont-gm*).
**Optionen ▸ Sounds und Plugins ▸ Soundfont wählen...** nimmt eine andere, und
diese Wahl bleibt bestehen. Die Namen in seinen Menüs sind die der Soundfont
selbst. Sein Reverb und sein Chorus sind so eingestellt, wie es für GeneralUser
empfohlen wird (CC 91 und 93 der Noten schicken das Signal dorthin), und die GS-
und GM-Nachrichten, mit denen MIDI-Dateien beginnen (Reset, eine Stimme wird zur
Drum-Stimme), kommen bei ihm an.

Für ein eigenes Aussehen legen Sie eine Textdatei in den Ordner `Looks`, benannt
so, wie es unter **Optionen ▸ StageRig ▸ Farben** erscheinen soll (`Dusk.txt`), mit
einer Zeile für jede Farbe, die Sie ändern:

    from Vivid
    accent #35d0b5
    amber  #ffb000

`from` nennt das Aussehen, von dem Sie ausgehen (Calm, wenn es fehlt). Die Farben
sind `bgDark`, `bgPanel`, `bgRow`, `bgRaised`, `bgPane`, `bgPaneRow`, `border`,
`accent`, `accentDim`, `amber`, `amberDim`, `gold`, `text`, `textDim`,
`selected` (die gewählte Zeile in einer Liste) und `heading`; `glow yes` legt das
weiche Licht hinter die Kopfzeile des Tablets. Eine Zeile, die StageRig nicht lesen
kann, wird ausgelassen und ist nie ein Fehler.

Erweiterte Optionen lassen sich in `StageRig.settings` setzen: `parallelLoads` (wie
viele Plugins gleichzeitig laden; Vorgabe ist die Hälfte der Threads des Rechners,
4 bis 12), `parallelBridgedLoads`, `bridgedColdStartSolo`, `pipewireQuantum` (die
Puffergröße), `pipewireTakeover`, `restartSoundSystem` (auf `0` gesetzt, startet
StageRig ein stehen gebliebenes Soundsystem nicht mehr neu; normalerweise an),
`parallelScans` (wie viele Plugins bei einem Scan gleichzeitig angesehen werden)
und `remotePort` (der Port der Tablet-Seite, 7777, wenn nichts anderes gesetzt
ist).

Im Terminal öffnet `StageRig path/to/setup.stagerig.json` dieses Setup statt des
letzten, und `StageRig --tempo song.mp3` gibt Tempo und ersten Schlag einer
Aufnahme aus und beendet sich.

## Tastatur und Maus im Überblick

| Aktion | Wo |
|---|---|
| Doppelklick auf einen Balken für Pegel, Panorama, Transposition oder Kurve | Setzt ihn auf seinen neutralen Wert zurück. Ebenso eine Master-Lautstärke, den Pegel eines geteilten Effekts und einen Eingangspegel (0 dB), das Pitch-Rad auf dem Bildschirm (Mitte) und wie viel ein Sound von einem geteilten Effekt nutzt (-12 dB). |
| Klick auf einen Balken, ohne zu ziehen | Öffnet einen Moment später seine Zahl zum Eintippen (ein zweiter Klick in diesem Moment ist ein Doppelklick, der ihn stattdessen zurücksetzt). |
| Ziehen an den Griffen eines Bereichsschiebers | Legt das untere und obere Ende eines Tasten- oder Anschlagsbereichs fest. |
| Tippen in der Parameterauswahl | Filtert Tausende von Parametern; Pfeil- und Bildtasten bewegen, die Eingabetaste wählt, Escape bricht ab. Eingabetaste, Leertaste oder Pfeil nach unten öffnet sie von der Tastatur aus. |
| `A S D F G H J K` / `W E T Y U` | Weiße und schwarze Tasten auf der Bildschirmtastatur. |
| `Z` / `X` | Verschieben die Bildschirmtastatur eine Oktave nach unten oder oben. |
| Doppelklick auf den Pegel einer Backing-Track-Stimme im Fenster des Songs | Zurück auf 0 dB: die Stimme, wie sie in der Datei ist. |
| Die Pianorolle (**Noten bearbeiten...**) | Doppelklick fügt eine Note hinzu (auf einer Note: löscht sie); an ihrem rechten Rand ziehen ändert die Länge; Entf entfernt die Auswahl; Pfeile verschieben sie um einen Schritt (Umschalt: eine Oktave); Umschalt+Klick nimmt etwas zur Auswahl dazu, und `Ctrl+A` wählt alles aus; mit Alt ziehen Sie frei vom Raster; Strg+Mausrad zoomt, und Umschalt+Mausrad scrollt seitwärts; die Leertaste spielt ab; `Ctrl+Z` und `Ctrl+Shift+Z` (oder `Ctrl+Y`) machen rückgängig und wiederholen; `Ctrl+S` speichert. |
| Das Notenblatt-Fenster | Pfeiltasten, Leertaste oder Bild auf / Bild ab blättern in einer PDF; Strg+Mausrad zoomt; `Ctrl+S` speichert ein getipptes Notenblatt. |
| Die Zeitleiste im Fenster des Songs | Klick setzt die Marke (Play beginnt dort); Doppelklick beginnt einen Teil; Ziehen an einem Fähnchen verschiebt ihn (rastet auf Takten ein; Alt: frei); Doppelklick auf einen Teil benennt ihn um; Rechtsklick: Vamp, hingehen, entfernen; Entf entfernt den gewählten; Pfeile rücken ihn ein Stück; Strg+Mausrad zoomt; die Leertaste spielt ab. |
| Klick auf Name oder Zeit eines Teils in der Liste unter der Zeitleiste | Bearbeitet ihn genau. |
| Escape | Schließt einen Dialog. |

## Anhang: Wenn Sie Ableton Live kennen

Die Bausteine entsprechen sich, aber der Schwerpunkt liegt anders. Live ist um
Spuren herum gebaut; StageRig ist um das Keyboard vor Ihnen gebaut und um den
Sound, auf dem es steht, so wie die Patches eines Stagepianos.

| In Live | In StageRig | Der Unterschied |
|---|---|---|
| Ein **Set** (die Datei) | die **Setup**-Datei, `*.stagerig.json` | das ganze Rig: Eingänge, Sounds, Songs, Setlists, Plugin-Zustände |
| Eine MIDI-**Spur** mit *MIDI From* auf ein Gerät und einen Kanal | ein **Eingang**: ein Keyboard oder ein Kanal davon | ein Eingang ist kein Sound; er ist der Ort, von dem die Noten kommen, und enthält 128 Sounds |
| Die **Gerätekette** der Spur (Instrument Rack mit Chains, Key- und Velocity-Zonen, Effekte) | ein **Sound**: Instrumente mit Tasten- und Anschlagsbereichen, jedes mit eigener MIDI-Kette und eigenen Effekten, danach die Effekte des Sounds | ein Sound ist ein Patch Ihres Auftritts; ein Programmwechsel vom Keyboard schaltet auf einen anderen um, und nur der Sound dieses Keyboards ändert sich |
| Sounds umschalten: eine andere Spur scharf schalten oder der Chain Selector eines Racks | einen anderen Sound wählen (Tasten, Pedal, Klick, Tablet) | nichts scharf zu schalten; jedes Keyboard wechselt unabhängig |
| Eine Audiospur mit Effekten | ein **Audioeingang**, dessen Sounds Effekte sind | das Reverb auf dem Gesang schaltet per Fußschalter weiter wie jeder Sound |
| *Audio To* | der **Ausgang** des Eingangs, ein Paar Interface-Kanäle mit Master-Effekten und einer Lautstärke | |
| Eine **Szene** pro Song oder ein Set pro Song | ein **Song**: ein Sound pro Eingang, ein Tempo, Notizen, Notenblätter, ein Backing-Track | ein einziger Ort, der sagt, worauf jedes Keyboard bei dieser Nummer steht |
| Locators im Arrangement; ein geloopter Clip | die **Teile** des Songs auf dem Backing-Track; ein **Vamp** | Sprünge kommen am Ende des laufenden Teils oder auf dem nächsten Takt oder Schlag (wie die Startquantisierung), im Takt |
| Die Audio- und MIDI-Clips des Arrangements | die **Audiodateien** und **MIDI-Dateien** des Songs, wobei jede MIDI-Stimme auf einem Instrument Ihrer Wahl spielt | die Instrumente der MIDI-Dateien liegen in einem Sound auf dem Eingang *Backing-Track*, den der Song wählt |
| MIDI-Map-Modus | **MIDI-Zuordnungen**, mit Lernen, im Sound | pro Sound, ein Pedal tut also in verschiedenen Sounds Verschiedenes |
| Eine **Setlist** braucht in Live ein Plugin oder eine Vorlage | eine **Setlist**: die Songs der Reihe nach, mit einem Pedal oder dem Tablet weitergeschaltet | eingebaut |

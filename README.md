# WaveChip64 by Nuxman

An 8-bit sound-chip synth for Akai MPC standalone, with chip drums and a built-in three-voice tracker.

WaveChip64 is an **instrument** plugin. It is written from scratch in the style of a famous 1980s home-computer sound chip. It is not an emulator and uses no emulator code.

![MASTER page](images/master.png)

**[Download the latest version](../../releases/latest)**: take the file that ends in `-mpc.zip`.

The illustrated manual is [WaveChip64 Manual.pdf](WaveChip64%20Manual.pdf): every page, every control, and when the meters and the drummer move.

Deutsche Anleitung: [WaveChip64 Anleitung.pdf](WaveChip64%20Anleitung.pdf) und [README.de.md](README.de.md)

| TRACKER | DRUMS |
|---|---|
| ![TRACKER page](images/tracker.png) | ![DRUMS page](images/drums.png) |
| **OSC** | **INSTR** |
| ![OSC page](images/osc.png) | ![INSTR page](images/instr.png) |

## What you need

- MPC X, Live, Live II, Live III, One, One+, Key 37, Key 61, XL or Force. Tested on the Live III and the One+.
- MPC OS **3.10.1 or later**.
- It does **not** run on the MPC Sample, which only loads effects.

## Install

1. Unzip the download. Copy the folder `Nuxman - VST - WaveChip64` into a folder named exactly `VST2 Plugins` at the top level of a drive: internal storage, SD card or USB stick. Keep the folder name as it is.
2. On the MPC, open **Preferences > Enhancements (Beta)** and switch on **Enable Enhancements** and **External Plugin Support**.
3. Restart the MPC if the plugin does not appear. Press the **Sounds** button and choose **Plugins**: WaveChip64 is there with its own tile, in the group **External Plugins**. You also find it under **External Plugins** when you add a plugin track.

To update, delete the old folder and copy the new one. Keep your own tracker files in `WaveChip64 Patterns` (see below), not inside the plugin folder.

## Three ways to play it

1. **As a synthesizer:** play it on the pads like any other instrument. Start with *Init Pulse* and turn *Pulse Width* and *PWM Depth*, or browse the 77 presets. With *Arp Chord* a single pad plays a whole chord.
2. **As a drum machine:** load *Chip Drum Kit*. Every pad is a chip drum, and the DRUMS page shows which one. Turn *Kit Type* while your beat runs.
3. **With the tracker, the classic C64 way:** notes stand in a table that runs from top to bottom, one column per voice. A finished tune shows at once how it works: open the TRACKER page, pick **chip song instruments** under PATTERN FILE and tap **LOAD**. Make the MPC sequence 4 bars long, switch **TRACKER** to the green **ON** and press PLAY. You hear a melody, chords, bass, kick and snare from just three voices. Then tap a note, turn *Note* and listen to what changes.

On the TRACKER and INSTR pages, **?** switches on help: tap any button or column to see what it does.

## The pages

| Page | What is on it |
|---|---|
| MASTER | Waveform, Chip, Width, Decimate, level meters. The button at the top right opens the MPE page |
| OSC | Waveform, Pulse Width, PWM Depth and Rate, Coarse, Fine, Bend Range, Mod Tune, Ring Mod, Hard Sync, Volume, Width, Velocity, Voices |
| ENV+FLT | Attack, Decay, Sustain, Release, Cutoff, Resonance, Filter, Chip, Flt Env, Key Track, Bit Crush, Decimate |
| ARP+VIB | Arpeggiator, vibrato, Glide, rhythm gate, Chip Echo |
| DRUMS | Drum Kit on/off, Drum Tune, Drum Decay, Kit Type, key map of the kit |
| TRACKER | Patterns, songs, pattern files, help |
| INSTR | The 35 tracker instruments and the instrument library |

### Sound

- **Waveforms:** Triangle, Saw, Pulse, Noise, and the mixes Tri+Saw, Tri+Pulse, Saw+Pulse and Tri+Saw+Pulse, which sound thin and crooked as on the chip.
- **PWM** moves the pulse width with its own LFO.
- **Ring Mod** and **Hard Sync** work against a hidden second oscillator. *Mod Tune* sets its distance. Ring Mod only affects the triangle waveforms.
- **Envelope:** the chip's 16 fixed times for Attack, Decay and Release, and 16 Sustain levels.
- **Chip** switches the filter character: *6581* is dirty and driven, *8580* is clean.
- **Voices:** *3 Voice* steals the oldest note like the original, *Poly 8* plays eight notes.
- **Width:** one note sounds from the centre, chords spread left and right. At 0 everything is in the centre.
- **Arpeggiator:** *Arp Chord* plays a whole chord from one key. Set it to *Held* to play your own chords. *Arp Speed* runs in frames (1/50 s) or in time with the MPC.
- **Rhythm gate:** *Rhythm* chops held notes in time with the MPC, *Gate* sets the step length, *Swing* delays every second 1/16.
- **Chip Echo** follows the song tempo. *Ping-Pong* makes it jump between left and right.

### MPE (does not work properly yet)

**MPE is not reliable in this version. It is best to leave MPE On switched off.** Everything else works without it. This is how it is meant to work:

Open the MPE page from MASTER and switch on **MPE On**. Every note then has its own pitch bend, pressure (*Press*) and slide. Choose what Press and Slide control: Vibrato, Pulse Width, Cutoff, Volume or Resonance. Slide needs an MPE controller. Switching MPE on also locks these settings, so they stay while you change presets. Drums, tracker notes and tracker instruments do not use MPE.

## Presets

| No. | Folder | Sounds |
|---|---|---|
| 1-19 | Leads | Init Pulse, Classic Lead, Sync Lead, Dream Lead, Temple Sync, Chip Flute, Sync Scream, 8580 Combo Lead, Gem Lead, Racer Lead, Racer Harmony, Halfpipe Lead, Rock Reso Lead, Rock Buzz, Jungle Lead, Ring Lead, Echo Lead, Wah Lead, Hero Sync Lead |
| 20-34 | Bass | Pulse Bass, Bouncy Bass, Shadow Bass, Clean 8580 Bass, Octave Bass, 6581 Reso Bass, Gem Bass, Gem Bass 2, Racer Bass, Halfpipe Bass, Rock Bass, Rock Pulse Bass, March Bass, Reso Sweep Bass, Heavy Bass |
| 35-43 | Arps & Chords | Arp Chord, Bubble Arp, Power Arp, Chord goodness, Gem Chord, Racer Arp, Rock Arp, Star Arp, Power Chord |
| 44-50 | Pads & Keys | Chip Pad, Ninja Strings, Lo-Fi Pad, 8580 Tri Organ, Rock Keys, Nebula Pad, Fanfare Brass |
| 51-59 | Plucks, Hits & Guitars | Ring Bell, Coin Bell, Echo Bell, 6581 Grit Pluck, Halfpipe Pluck, Gem Hit, Rock Hit, Racer Guitar, Halfpipe Guitar |
| 60-64 | FX | Engine Drone, Laser Zap, Explosion, Gunfire, Warp Riser |
| 65-77 | Kits | Full Kit, Chip Drum Kit, Electro Kit, Arcade Kit, Crushed Kit, Game FX Kit, Gem Kit, Racer Kit, Halfpipe Kit, Rock Kit, Field Kit, Space Kit, Hero Kit |

Sounds that share a first name (Gem, Racer, Halfpipe, Rock) belong together. Put each on its own track to build a tune in that style. For the two guitars, play root, fifth and octave together.

## Drum kits

Switch **Drum Kit** on and every key is a chip drum. In every kit, C is the kick, D the snare, F# the closed hat and A# the open hat. The only exception is *Game FX*, which holds game noises instead of drums.

**Kit Type** picks the set: Classic, Full, Electro, Arcade, Game FX, Gem, Racer, Halfpipe, Rock or All. The DRUMS page shows what is on each key.

**All** holds all 120 drum sounds, one kit per octave. The preset *Full Kit* uses it:

| MIDI notes | Kit |
|---|---|
| 0-11 | Halfpipe |
| 12-23 | Rock |
| 24-35 | Classic |
| 36-59 | Full (two octaves) |
| 60-71 | Electro |
| 72-83 | Arcade |
| 84-95 | Game FX |
| 96-107 | Gem |
| 108-119 | Racer |
| 120-127 | Halfpipe (first 8 sounds) |

A pad bank has 16 pads and an octave 12 notes, so on the pads the kits run across the banks. On a keyboard they line up.

## The tracker

A pattern has **64 rows and 3 voices**. The tracker follows the MPC's tempo and song position. While it runs, notes you play live use voices 4 to 8.

Each cell holds:

| Column | Meaning |
|---|---|
| Note | `C-4`, `C#4` and so on. `===` stops the note, `---` is empty |
| Instrument (pink) | `1` to `9` and `A` to `Z` play a tracker instrument, `.` plays the loaded preset |
| Wave | `TRI SAW PUL NOI T+S T+P S+P TSP`, `...` keeps the current one |
| Effect | 1 Slide Up, 2 Slide Down, 3 Arpeggio, 4 Pulse Width, 5 Volume |
| Value | `00` to `FF`, hexadecimal |

Slides and arpeggio work on notes without an instrument.

**Hearing it:** set **TRACKER** at the bottom left to **ON** (green) and press PLAY on the MPC. While it shows a red **OFF**, the tracker stays silent.

**Entering notes:** tap a cell and turn the four knobs on the right, or switch **REC** on and play. *STEP* sets how far the cursor moves after each note. `===` writes a note off, `CLR` clears the cell.

**Rows per beat (R/B):** at 4, every row is a 1/16 note and a pattern lasts 4 bars.

### Songs

The tracker has 64 patterns (01 to 40, hexadecimal) and an order list with up to 64 positions. The controls are in the title bar:

| Display | Meaning |
|---|---|
| `PAT 01` | the pattern you see and edit |
| `48 BARS` | how long your MPC sequence has to be |
| `SONG -` or `POS 00` | song mode off, or the position you are editing |
| `=> 01` or `=> END` | the pattern at this position |

To build a song, step to `POS 00`, choose its pattern with `=>`, step to `POS 01`, and so on without gaps. `SONG -` loops the current pattern.

**If the song never gets past the first patterns, your MPC sequence is too short.** Set it to at least the number of bars shown. A plugin cannot change the sequence length for you.

### Pattern and song files

Files are plain text. Put your own in a folder named `WaveChip64 Patterns` at the top level of a USB stick, SD card or the drive the plugin is on. New files show up after about two seconds. Your own files come first in the list, then the ones that ship with the plugin. The last lines show what was found on each drive:

| Line | Meaning |
|---|---|
| `(STICK: 3 files)` | 3 files were found on the drive STICK |
| `(STICK: no folder)` | there is no `WaveChip64 Patterns` folder at the top level of this drive |
| `(STICK: 0 of 5 .txt)` | the folder is there, but none of its 5 files ends in `.txt` |
| `(no USB stick or card)` | the plugin sees no drive |

- **LOAD** asks first if there is already something in the tracker. A song file replaces the whole song. A pattern file goes into the pattern you are editing.
- **SAVE** writes a new file and never overwrites one. The frame around the file name shows the result: yellow is busy, green loaded, cyan saved, red an error.

Everything is also saved with your MPC project.

The plugin comes with ten files: `song template`, `chip song instruments`, `arp cascade`, `bass acid slide`, `demo arp groove`, `demo slide lead`, `drums kit groove`, `drums synth beat`, `melody a minor` and `melody waltz`.

**To write your own song on a computer, start with `song template.txt`** in the plugin folder under `Content/Patterns`. It is a small working song with comments that explain every line. Copy it, change it and save it under a new name.

### Tracker instruments

A tracker instrument always sounds the same, whatever preset is loaded. It has an envelope, a filter, a pulse width with sweep, ring and sync, and a table of up to 16 steps that changes waveform and pitch every few frames. That is how one voice can play a kick, a snare or a whole chord.

There are 35 instruments, `1` to `9` and `A` to `Z`. Every project starts with these 15, the others are plain pulses waiting for your own sounds:

| | | | | |
|---|---|---|---|---|
| 1 Kick | 2 Snare | 3 Closed hat | 4 Open hat | 5 Bass |
| 6 Saw lead | 7 Major arp | 8 Minor arp | 9 Flute | A Sync lead |
| B Ring bell | C Tom | D Crash | E Sweep bass | F Plain pulse |

**Sound banks:** at the top of the INSTR page, **PRESET** holds 36 ready instruments such as *Kick Punch*, *Bass Pluck* or *Lead Snazzy*, and **USER** holds the sounds you saved yourself. Pick one with the arrows and tap **LOAD**. It replaces the instrument you are editing. **TEST** plays it. Drums sound right around C-3.

**SAVE** stores the instrument you are editing as a new USER sound and never overwrites one. Every sound is a small text file in the folder `WaveChip64 Instruments` at the top level of the drive the plugin is on, so you can use it in every project, copy it to another MPC or share it. New sounds are called `USER 01`, `USER 02` and so on. To rename one, rename its file on a computer. **DEL** deletes the chosen USER sound after a question; instruments in your songs stay as they are.

### MIDI and SID converter

`Content/Converter/MIDI and SID to WaveChip64.html` turns a MIDI file or a SID music file into a song file for the tracker. Open it on a computer with a double click. It runs in your browser, needs no internet connection, and your music file stays on your computer.

1. Choose a file.
2. For MIDI, assign the tracks to the three voices. For SID, pick the tune.
3. Save the song file and copy it into `WaveChip64 Patterns`.
4. Set the MPC to the BPM and the number of bars shown.

Vibrato, fast slides and long filter moves are lost. Please convert and share only music you have the rights to.

## Good to know

- This is not a cycle-exact chip emulation. High notes alias, which is part of the lo-fi sound.
- Every voice has its own filter. The original chip had one for all voices.
- The oscilloscope on the OSC page rests while the tracker plays, to save processing power.
- The loop position of a song can only be set in the song file.
- Patterns cannot be copied or pasted on the MPC yet.
- Files can only be renamed or deleted on a computer.
- External plugins are a beta feature of the MPC. Save your work often.

## License

MIT, see `LICENSE.txt`. WaveChip64 is an independent plugin. It is not made, endorsed or supported by Akai Professional or inMusic.

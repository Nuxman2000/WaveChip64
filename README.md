# WaveChip64 by Nuxman

An 8-bit sound-chip synth for Akai MPC standalone, with chip drums and a built-in tracker: three voices and a column for 4-bit samples.

WaveChip64 is an **instrument** plugin. It is written from scratch in the style of a famous 1980s home-computer sound chip. It is not an emulator and uses no emulator code.

![TRACKER page while a song plays](images/tracker.png)

**[Download the latest version](../../releases/latest)**: take the file that ends in `-mpc.zip`.

The illustrated manual is [WaveChip64 Manual.pdf](WaveChip64%20Manual.pdf): every page, every control, and when the meters and the drummer move.

Deutsche Anleitung: [WaveChip64 Anleitung.pdf](WaveChip64%20Anleitung.pdf) und [README.de.md](README.de.md)

| MASTER | TRACKER with the mixer |
|---|---|
| ![MASTER page](images/master.png) | ![TRACKER page with the mixer](images/mixer.png) |
| **DRUMS** | **INSTR** |
| ![DRUMS page](images/drums.png) | ![INSTR page](images/instr.png) |
| **OSC** | |
| ![OSC page](images/osc.png) | |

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
3. **With the tracker, the classic C64 way:** notes stand in a table that runs from top to bottom, one column per voice. A finished tune shows at once how it works: open the TRACKER page, pick **chip song instruments** under PATTERN FILE and tap **LOAD**. Make the MPC sequence 4 bars long and press PLAY (**TRACKER** at the bottom left must be on the green **ON**, as it is in a new project). You hear a melody, chords, bass, kick and snare from just three voices. Then tap a note, turn *Note* and listen to what changes.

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

A pattern has **64 rows, 3 voices and a DIGI column** for samples (see below). The tracker follows the MPC's tempo and song position. While it runs, notes you play live use voices 4 to 8.

Each cell holds:

| Column | Meaning |
|---|---|
| Note | `C-4`, `C#4` and so on. `===` stops the note, `---` is empty |
| Instrument (pink) | `1` to `9` and `A` to `Z` play a tracker instrument, `.` plays the loaded preset |
| Wave | `TRI SAW PUL NOI T+S T+P S+P TSP`, `...` keeps the current one |
| Effect | 1 Slide Up, 2 Slide Down, 3 Arpeggio, 4 Pulse Width, 5 Volume |
| Value | `00` to `FF`, hexadecimal |

Slides and arpeggio work on notes without an instrument.

**Hearing it:** press PLAY on the MPC. **TRACKER** at the bottom left must be **ON** (green); since 2.8.1 it is on from the start, and loading a preset does not change it. While it shows a red **OFF**, the tracker stays silent. An empty tracker does nothing, so the arpeggiator and the rhythm gate work as usual.

**Entering notes:** tap a cell and turn the four knobs on the right, or switch **REC** on and play. With the MPC stopped, REC enters step by step: *STEP* sets how far the cursor moves after each note; with the MPC playing, REC records live: every note goes into the row playing at that moment (the nearest row), in the cursor's column, and the page follows the playing row. Holding a note past the next row writes `===` where you let go; short taps (drums) stay single cells. *STEP* it only matters while you enter notes, not for playback. When the page opens, the Q-Links work the four knobs on the right; tap the toolbar to turn R/B or STEP with them. Since 2.9 the toolbar has three fields: playing (TRACKER, R/B), entering notes (dark: REC to STEP) and files. `===` writes a note off, `CLR` clears the cell, `UNDO` takes back the last changes in the table one by one (up to 64; grey = nothing left). The MPC's own undo only knows knob moves, not the table. REC is one button: tap it on (red) and off. With an instrument chosen in the toolbar (or on the INSTR page), pads and keys play that instrument at their pitch, with or without REC; `--` plays the preset. Tap `CLR` twice quickly to clear more: *CLEAR THE GRID?* offers PATTERN (the pattern shown), SONG (all patterns and the order list) or NO; UNDO brings it back.

**Rows per beat (R/B):** at 4, every row is a 1/16 note and a pattern lasts 4 bars.

### Mixer: a volume for every column

Tap a column head (**VOICE 1**, **VOICE 2**, **VOICE 3** or **DIGI**): the four knobs on the right become a mixer with one volume per column, also on the four Q-Links. It works while the song plays. At *Off* the column is silent. Tap a cell to get the edit knobs back. The head always shows the volume. Since 2.9 the heads are big buttons with a frame in the column's colour and a bar for the volume; while the mixer is open their frames are white.

The volumes are on top of effect 5 of single notes, do not touch the notes you play live, and are saved in the MPC project and in song files (`mix 100 80 100 60`). Loading a sound preset leaves them alone.

### Digis: samples like on the old chip

Musicians of the 1980s made the sound chip play short 4-bit samples by changing its volume thousands of times a second: guitars, drums, speech. The fourth column, **DIGI**, does that. It plays one sound at a time, a new one cuts the old one.

1. Tap a cell in the DIGI column. The box at INSTRUMENT turns orange and shows the number and name of the sound.
2. Pick the sound with the arrows next to it, set the pitch with the *Note* knob. With **REC** on, the pads write digis while the cursor is in this column.
3. `===` stops a sound, `CLR` clears the cell. Effects 1, 2 and 5 (slide up, slide down, volume) work here too, *Cell Wave* has no function.

Eight sounds are built in: `1` Guitar, `2` Orch Hit, `3` Kick, `4` Snare, `5` to `7` Toms, `8` Wow. The guitar is in tune at `A-2`, the others play at their natural pitch at `C-4`. The pattern **chip song digi** shows them in a tune.

**Your own sounds:** put WAV files into the folder `WaveChip64 Digis` at the top level of a USB stick, SD card or the drive the plugin is on (the plugin creates it on its own drive). They are turned into 4-bit sounds, up to 5 seconds each, and get the numbers `9` and `A` to `Z`. The sounds are saved with your MPC project and inside song files, so a song stays complete without the WAV files. Please use only sounds you have the rights to.

### Songs

The tracker has 64 patterns (01 to 40, hexadecimal) and an order list with up to 64 positions. The controls are in the title bar:

| Display | Meaning |
|---|---|
| `PAT 01` | the pattern you see and edit |
| `48 BARS` | how long your MPC sequence has to be |
| `SONG -` or `POS 00` | song mode off, or the position you are editing |
| `=> 01` or `=> END` | the pattern at this position |
| `93.75 BPM` | the tempo the song was made for (see below) |

To build a song, step to `POS 00`, choose its pattern with `=>`, step to `POS 01`, and so on without gaps. `SONG -` loops the current pattern.

**If the song never gets past the first patterns, your MPC sequence is too short.** Set it to at least the number of bars shown. A plugin cannot change the sequence length for you.

**The frames tell you whether the MPC is set right.** Red frames blink softly.

| Frame | `BARS` | `BPM` |
|---|---|---|
| green | the sequence fits the song | the tempo matches (within 0.05) |
| yellow | nothing is missing, but the length differs, so the song starts again in the middle of a round | close (within 2 BPM, for example 94 for 93.75) |
| red | too short, later parts never play | far off |
| violet | not known yet: let the sequence play through once | `---`: the file names no tempo |

Set the tempo on the MPC, a plugin cannot change it. Song files converted with an older version show their tempo too.

### Pattern and song files

Files are plain text. Put your own in a folder named `WaveChip64 Patterns` at the top level of a USB stick, SD card or the drive the plugin is on. New files show up after about two seconds. Your own files come first in the list, then the ones that ship with the plugin. The last lines show what was found on each drive:

| Line | Meaning |
|---|---|
| `(STICK: 3 files)` | 3 files were found on the drive STICK |
| `(STICK: no folder)` | there is no `WaveChip64 Patterns` folder at the top level of this drive |
| `(STICK: 0 of 5 .txt)` | the folder is there, but none of its 5 files ends in `.txt` |
| `(no USB stick or card)` | the plugin sees no drive |

- **LOAD** asks first if there is already something in the tracker. A song file replaces the whole song. For a pattern file on top of a song you choose (since 2.8.2): **NEW** clears the tracker and loads only this pattern, **INSERT** puts it into the pattern shown and keeps the song, **NO** cancels.
- **SAVE** writes a new file and never overwrites one. The tempo of the MPC is written into it. The frame around the file name shows the result: yellow is busy, green loaded, cyan saved, red an error.
- **DEL** (since 2.9) deletes the chosen file after a question. It only works on your own files in a `WaveChip64 Patterns` folder; for the files that come with the plugin it is grey. What is in the tracker stays.

Everything is also saved with your MPC project. Since 2.8.3 the project also remembers which file was chosen. It is chosen again when the project is loaded, as soon as the file is found (a USB stick may take a few seconds after the start). If it is not there, the first file in the list is chosen.

The plugin comes with eleven files: `song template`, `chip song instruments`, `chip song digi`, `arp cascade`, `bass acid slide`, `demo arp groove`, `demo slide lead`, `drums kit groove`, `drums synth beat`, `melody a minor` and `melody waltz`.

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
4. Load it on the TRACKER page and set the MPC to the BPM and the number of bars shown in the title bar.

If a SID tune plays samples through the volume register, the converter takes them over: the sounds and their notes go into the DIGI column. Very fast chains of short samples are joined into longer sounds.

Vibrato, fast slides and long filter moves are lost. Samples made in other ways, for example with pulse width tricks, are not found. Please convert and share only music you have the rights to.

## Good to know

- This is not a cycle-exact chip emulation. High notes alias, which is part of the lo-fi sound.
- Every voice has its own filter. The original chip had one for all voices.
- The oscilloscope on the OSC page rests while the tracker plays, to save processing power.
- Digis are mono, 4 bit and about 8 kHz, on purpose. Songs with digis load in older versions too, but without the DIGI column.
- The loop position of a song can only be set in the song file.
- Patterns cannot be copied or pasted on the MPC yet.
- Files can only be renamed on a computer.
- External plugins are a beta feature of the MPC. Save your work often.

## License

MIT, see `LICENSE.txt`. WaveChip64 is an independent plugin. It is not made, endorsed or supported by Akai Professional or inMusic.

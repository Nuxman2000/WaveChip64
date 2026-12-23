// WaveChip64 - a synth in the style of an 8-bit home-computer sound chip.
// By Nuxman. Written from scratch for the MPC Plugin SDK (MIT); no code from
// existing chip emulators (reSID etc.) is used. Only publicly documented
// behaviour of the chip (oscillator bit layout, noise shift register taps,
// envelope rate table) served as reference.
//
// SIGNAL FLOW (per voice)
//
//   MIDI note ─► pitch (coarse, fine, bend, vibrato, arp step)
//                   │
//   modulator osc ──┼──► Hard Sync (resets the main oscillator)
//   (Mod Tune)      └──► Ring Mod  (flips the triangle, as on the chip)
//                   │
//   main oscillator: 24-bit phase accumulator, 12-bit outputs
//     Triangle / Saw / Pulse (PW + PWM LFO) / Noise (23-bit LFSR)
//     combined waveforms = bitwise AND of the outputs (chip-style)
//                   │
//   envelope: 8-bit counter with the chip's 16 rate steps and its
//             exponential decay/release curve (stepped, slightly gritty)
//                   │
//   filter: state-variable LP / BP / HP, cutoff from knob + key track
//           + envelope; "6581" = driven and dirty, "8580" = clean
//   Chip Char (1.8) blends in the rest of the chip difference: 6581 = bent
//           DAC, DC "plop", thin and quiet combined waveforms, dark filter
//           that never closes; 8580 = loud combined waves, whistling resonance.
//           0 % = exactly the sound of 1.0-1.7.
//                   │
//   pan (Width) ─► mix ─► DC blocker ─► Bit Crush / Decimate ─► Volume
//
// Drum Kit mode: every key plays a one-shot chip drum from a frame table
// (waveform + pitch switched every 1/50 s, see chip_drums.h), like the drum
// routines of classic 8-bit game music. Ring/sync/vibrato/arp are off there.
//
// Voice modes: "3 Voice" (like the original chip: 3 voices, oldest stolen)
// and "Poly 8". When the arpeggiator is on, one voice plays the arpeggio
// and only its pitch steps (gate stays open), the classic chord-arp trick.
//
// Tracker (2.0, TRACKER page, data and timing in tracker.h): one pattern of
// 64 rows x 3 voices plays voices 1-3 while "Tracker" is on and the MPC's
// transport runs, locked to the song position (rows per beat selectable).
// Meanwhile the arpeggiator and the rhythm gate are off and notes played live
// use voices 4-8. Cells are edited by tapping them and turning the Note / Cell
// Wave / Effect / Fx Value knobs, or with "Track Rec" from pads or a keyboard.
// The pattern is saved in the project. With "Tracker" off (the default)
// nothing of this runs and the plugin sounds as in 1.9.
// 2.1: LOAD / SAVE patterns as text files (pattern_file.h; the files are read
// and written on a worker thread, never in process()).
// 2.4: song mode: 64 patterns (16 until 2.4) and an order list of up to 64 positions with a
// loop position ("Pattern", "Song", "Pos Pattern", appended last). With Song on
// the song position picks the pattern; saved in the project ("WSNG" block after
// the instruments) and in song files.
// 2.7: the tempo a song was made for ("bpm" in the file, "WTMP" block in the project) is shown in
// the title bar; its frame compares it with the MPC's tempo. A plugin cannot set that tempo.
// 2.8: the DIGI column (digi.h): a fourth tracker column plays 4 bit samples at about 8 kHz, one at a
// time, as the volume register of the chip did. It is mixed after the filter, before lo-fi and echo.
// Its cells and the player's own sounds are saved in the project ("WDIG" block) and in song files.
// 2.10: the SID page (sid_page.inl): a .sid file from a drive becomes a tracker song. sid_worker.h runs the
// tune's own code on a thread of its own (sid_convert.h) and measures notes, instruments and samples.
// 2.2: instruments (INSTR page, instrument.h). A cell can name an instrument
// 1..F (2.5: 1..9, A..Z); its note then ignores the preset and plays the instrument's own
// envelope, filter, pulse width, ring/sync and wave table (waveform + pitch
// stepped every 1/50 s), so drums and chord arpeggios come from the chip itself.
//
// CPU: integer oscillators, one SVF per voice, control values recomputed
// every 16 samples. Expect a few percent of one core with 8 voices sounding.

// 2.4.7: 64-bit file sizes and numbers on 32-bit MPCs too (see pattern_file.h); before every include
#ifndef _FILE_OFFSET_BITS
  #define _FILE_OFFSET_BITS 64
#endif

#include "mpc_plugin.h"
#include "dsp/math.h"
#include "dsp/svf.h"
#include "dsp/mpe.h"        // 2.3: MPE (per-note bend, Press, Slide)
#include "chip_drums.h"
#include "tracker.h"
#include "instrument.h"
#include "pattern_file.h"
#include "ins_library.h"   // 2.4.3: named instruments for the INSTR page
#include "sid_worker.h"    // 2.10: SID files -> tracker songs
#include "sid_play.h"      // 2.10: PLAY, listening to a tune before CONVERT

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cctype>
#include <cstring>
#include <algorithm>
#include <initializer_list>
#include <utility>
#include <vector>

namespace {

// 2.2: pictures of a wave-table pitch: 0 = blank (after the end of the table), 1..97 = -48..+48
constexpr int kInsPitchFrames = 1 + trk::kPitchMax - trk::kPitchMin + 1;

// Parameter order is PERMANENT. Append new parameters at the end only.
enum ParamIndex
{
    kVolume = 0,   // dB, master output (param 0: harmless when nudged by the host)
    kWave,         // waveform choice, see kWaveBits
    kPulseWidth,   // %, pulse width
    kPwmDepth,     // %, LFO modulation of pulse width
    kPwmRate,      // Hz, PWM LFO speed
    kCoarse,       // semitones
    kFine,         // cents
    kBendRange,    // semitones for full pitch bend
    kModTune,      // semitones between main and modulator oscillator
    kRing,         // ring modulation (affects triangle waves)
    kSync,         // hard sync
    kAttack,       // 0..15, chip rate table
    kDecay,        // 0..15, chip rate table
    kSustain,      // 0..15, chip sustain level
    kRelease,      // 0..15, chip rate table
    kCutoff,       // Hz
    kResonance,    // %
    kFilterMode,   // Off / LP / BP / HP
    kChip,         // 6581 / 8580 filter character
    kFltEnv,       // %, envelope -> cutoff (+-5 octaves)
    kKeyTrack,     // %, keyboard -> cutoff
    kVibDepth,     // cents
    kVibRate,      // Hz
    kVibDelay,     // ms before vibrato fades in
    kVoiceMode,    // 3 Voice / Poly 8
    kArpMode,      // Off / Up / Down / Up-Down / Random
    kArpSpeed,     // frames (1/50 s) or tempo divisions
    kArpChord,     // Held notes or a chord built from one key
    kArpOctaves,   // 1..3
    kCrush,        // %, bit depth reduction
    kDecimate,     // %, sample-rate reduction
    kWidth,        // %, stereo spread of the voices
    kVelocity,     // %, velocity sensitivity
    // --- added in 1.1 (appended: order is permanent) ---
    kDrumKit,      // on = every key plays a chip drum (see kDrums)
    kDrumTune,     // semitones, shifts all drum pitches
    kDrumDecay,    // -4..+4 steps on the chip rate table, longer/shorter drums
    // --- added in 1.3: display-only VU meter values, written by the plugin ---
    kMeterL,       // lit boxes 0..16 (left)  -48..0 dB
    kMeterR,       // lit boxes 0..16 (right)
    kPeakL,        // peak-hold box 1..16, 0 = not shown
    kPeakR,
    kKitType,      // Classic / Full / Electro / Arcade drum sounds (chip_drums.h)
    // --- added in 1.5 (appended: order is permanent) ---
    kGlide,        // ms, pitch slides from the previous note to the new one
    kRhythm,       // 16-step rhythm gate pattern (Off = no gate), see kRhythms
    kGate,         // %, how long each rhythm step sounds
    kSwing,        // %, delays every second 1/16 step
    kEchoTime,     // tempo-synced echo time, see kEchoBeats
    kEchoFbk,      // %, echo repeats
    kEchoMix,      // %, echo level (0 = no echo)
    kEchoPong,     // %, 0 = echo in place, 100 = jumps left/right
    kRhythmStep,   // display only: running rhythm step 1..16 (0 = stopped), written by the plugin
    // --- added in 1.6: display only, ADSR picture on ENV+FLT (written by the plugin) ---
    kEnvViewD,     // decay curve picture: decay level 0..7 * 8 + sustain level 0..7
    kEnvViewR,     // release curve picture: release level 0..7 * 8 + sustain level 0..7
    // --- added in 1.8 (appended: order is permanent) ---
    kChipChar,     // %, how strongly the 6581/8580 character applies (0 = as in 1.7)
    // --- added in 1.9: display only, the animated drummer on DRUMS (written by the plugin) ---
    kDrumBody,     // 0 rest, 1-3 kick (nod), 4-6 hair sway, 7-9 yeah
    kDrumArmL,     // 0 rest, 1-3 tom, 4-6 crash, 7-9 yeah
    kDrumArmR,     // 0 rest, 1-3 snare, 4-6 hi-hat, 7-9 yeah
    kDrumFront,    // drum flashes: 1 kick + 2 snare + 4 tom
    kLogoShine,    // 1.9.2: NUXMAN logo on DRUMS, 0 rest, 1-11 shimmer sweep
    kWaveView,     // 1.9.3 waveform picture on OSC; unused since 1.9.4 (kept: parameter order is permanent)
    kScope0,       // 1.9.4: live dot oscilloscope on OSC, columns kScope0 .. kScope0 + 31 (see scopeTick);
                   // 1.9.5 appends columns 33..64 right after them, so the 64 columns stay contiguous
    kScopeLast = kScope0 + 63,
    kEngineL,      // 1.9.6: glow of the two left engine cores in the MASTER frame (follows Meter L)
    kEngineR,      // 1.9.6: glow of the two right engine cores (follows Meter R)
    // --- added in 2.0: the tracker (TRACKER page, tracker.h) ---
    kTrkOn,        // Off / On: the pattern plays while the MPC's transport runs
    kTrkRec,       // Off / On: notes from pads or a keyboard are written at the cursor
    kTrkSpeed,     // rows per beat: 2, 3, 4, 6, 8
    kTrkStep,      // 0..8, rows the cursor moves after a recorded note or note off
    kTrkRow,       // cursor row 00..3F
    kTrkVoice,     // cursor voice 1..3 (16 detent steps)
    kTrkNote,      // the cursor cell: note (--- empty, === note off, C-0 .. B-7)
    kTrkWave,      //                  waveform (--- keep)
    kTrkFx,        //                  effect
    kTrkVal,       //                  effect value 00..FF
    kTrkCell,      // touch: the cell tapped on screen (row * 3 + voice on the shown page)
    kTrkPage,      // touch and display: the page of 16 rows shown
    kTrkAction,    // touch: 1 = note off at the cursor, 2 = clear the cell (the plugin sets it back to 0)
    kTrkRowView,   // display only: row numbers (page * 5 + rows-per-beat choice)
    kTrkNote0,     // display only: 48 note pictures, then 48 waveform+effect pictures and
    kTrkWfx0 = kTrkNote0 + trk::kViewCells,   // the two digits of the 48 values
    kTrkHi0  = kTrkWfx0 + trk::kViewCells,
    kTrkLo0  = kTrkHi0 + trk::kViewCells,
    kTrkLoLast = kTrkLo0 + trk::kViewCells - 1,
    // --- added in 2.1: patterns as text files (pattern_file.h) ---
    kTrkFile,      // the selected pattern file (wraps around the list; its value text is the file name)
    kTrkFileAct,   // touch: 1 = LOAD the selected file, 2 = SAVE the pattern as a new file (set back to 0)
    kTrkFileMsg,   // display only: 0 nothing, 1 busy, 2 loaded, 3 saved, 4 load failed, 5 save failed
    kTrkFileStep,  // 2.1.1 touch: 1 = previous file, 2 = next file (the plugin sets it back to 0)
    // 2.1.3: the touch buttons flip their own parameter (0 <-> 1) on every press; any change is
    // one press. (The momentary values above were not always seen by the MPC after the plugin
    // set them back to 0, so a press was lost.) Order: note off, clear, load, save, prev, next.
    kTrkTog0,
    kTrkTogLast = kTrkTog0 + 5,
    // --- added in 2.2: instruments (INSTR page, instrument.h). The edit values below show and
    // change the instrument chosen with "Instrument"; the instruments themselves are saved with
    // the pattern in the project, not as parameters. ---
    kInsSel,       // the instrument shown on INSTR, 1..15
    kInsA, kInsD, kInsS, kInsR,   // its envelope, 0..15 on the chip's rate table
    kInsFlt,       // filter Off / LP / BP / HP (16 detent steps)
    kInsCut,       // cutoff 00..FF (30 Hz .. 12 kHz)
    kInsRes,       // resonance 0..F
    kInsCutSw,     // cutoff sweep per 1/50 s, -32..+31
    kInsPw,        // pulse width 00..FF
    kInsPwSw,      // pulse width sweep per 1/50 s, -32..+31
    kInsRing,      // Off / On (16 detent steps)
    kInsSync,      // Off / On (16 detent steps)
    kInsSpeed,     // frames (1/50 s) per table step, 1..4
    kInsLoop,      // table step to jump back to after the last one, 00..0F; 16 = off (stay)
    kInsStep,      // the cursor in the wave table, 00..0F (also set by tapping a table row)
    kInsStepWave,  // its waveform: --- end of table, ... keep, TRI, SAW, PUL, NOI, combined
    kInsStepPitch, // its pitch, semitones from the played note, -48..+48
    kInsEnvView,   // display only: envelope picture (attack, decay, sustain in 4 levels each)
    kInsFltView,   // display only: filter picture (type * 8 + cutoff level)
    kInsPwView,    // display only: pulse picture (8 widths)
    kInsW0,        // display only: 16 waveform pictures of the table (code * 8 + look, +4 = loop step)
    kInsP0 = kInsW0 + trk::kInsSteps,     // and 16 pitch pictures ((pitch + 49) * 4 + look; 0 = blank)
    kInsTog0 = kInsP0 + trk::kInsSteps,   // touch toggles (any change = one press): instrument back,
    kInsTogLast = kInsTog0 + 6,           // forward, speed, test, copy, paste, init
    kTrkIns,       // the cursor cell's instrument: . (preset sound), 1..F
    kTrkI0,        // display only: the instrument digits of the 48 shown cells
    kTrkILast = kTrkI0 + trk::kViewCells - 1,
    // --- added in 2.2.1: the current instrument, as in the trackers of the time. Every note
    // entered (Note knob, Track Rec) gets it; "--" = none (the preset plays). Tapping the pink
    // digit of a cell puts it into that cell. It follows the instrument chosen on INSTR. ---
    kTrkCurIns,    // 0 = --, 1..F
    kTrkCurTog0,   // touch toggles: current instrument back, forward
    kTrkCurTogLast = kTrkCurTog0 + 1,
    kTrkInsTap0,   // touch toggles: the pink digits of the 48 shown cells
    kTrkInsTapLast = kTrkInsTap0 + trk::kViewCells - 1,
    kTrkPageTog0,  // 2.2.1 touch toggles: arrow above the page column (previous page), below (next)
    kTrkPageTogLast = kTrkPageTog0 + 1,
    kTrkCellTap0,  // 2.2.1 touch toggles: the 48 shown cells (the cell area then has the data wheel,
    kTrkCellTapLast = kTrkCellTap0 + trk::kViewCells - 1,   // which turns its instrument)
    kNumParams
};

constexpr int kMaxVoices = 8;

// 2.4.9: letters of the file name display, in the order of art/tracker_page.py FILE_GLYPHS
constexpr char kFileGlyphs[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.,:()+&'!#/?";
constexpr int kNumFileGlyphs = (int)sizeof(kFileGlyphs) - 1, kFileLine = 15, kFileChars = 2 * kFileLine;

// 2.3: MPE Press/Slide destinations, in the order of MpeOptions::destinations
enum MpeDest { kMpeVibrato, kMpePulseWidth, kMpeCutoff, kMpeVolume, kMpeResonance };
constexpr int kWaveViewFrames = 71;   // 1.9.3 waveform picture (unused since 1.9.4)
constexpr int kScopeCols   = 64;     // art/wave_scope.py SCOPE_COLS (32 in 1.9.4, 64 since 1.9.5)
constexpr int kScopeLevels = 25;     // art/wave_scope.py SCOPE_LEVELS (12 = centre line; 17 in 1.9.4)
constexpr int kScopeRing   = 8192;   // 1.9.4: samples kept for the oscilloscope (power of two)
constexpr int kLogoShineFrames = 11;   // 1.9.2: logo shimmer frames after the rest frame
constexpr int kEngineFrames = 8;       // 1.9.6: art/master_frame.py ENGINE_FRAMES (0 = idle glow)
constexpr int kControlInterval = 16;   // samples between control updates

// VU meters (MASTER page): 16 boxes, -48..0 dB, sent ~25 times a second.
// The MPC redraws a control when the plugin changes the parameter itself
// (verified on the MPC Live III). The meters are drawn as film strips added
// to the skin by art/patch_tui.py.
constexpr int   kMeterBoxes   = 16;
constexpr float kMeterRangeDb = 48.0f;
constexpr float kMeterFallDb  = 96.0f;   // dB per second, meter and peak box
constexpr float kMeterHoldS   = 2.0f;    // the peak box stays this long
constexpr float kMeterRateHz  = 25.0f;

mpc::Param meterParam(const char* id, const char* name)
{
    mpc::Param p = mpc::intParam(id, name, 0, kMeterBoxes, 0);
    p.automatable = false;     // keep meter movements out of automation
    return p;
}

// Waveform choice -> bit mask (1 = triangle, 2 = saw, 4 = pulse, 8 = noise)
constexpr int kWaveBits[8] = { 1, 2, 4, 8, 3, 5, 6, 7 };

// Chip envelope rate table: attack time for the full range, in ms.
// Decay and release take about 3x as long because of the exponential curve.
constexpr float kAttackMs[16] = { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };

// Chord intervals for the arpeggiator (Held = use the notes you hold)
constexpr int kChordSize[7] = { 0, 3, 3, 4, 4, 2, 3 };
constexpr int kChords[7][4] = {
    { 0, 0, 0, 0 },     // Held
    { 0, 3, 7, 0 },     // Minor
    { 0, 4, 7, 0 },     // Major
    { 0, 3, 7, 10 },    // Min7
    { 0, 4, 7, 11 },    // Maj7
    { 0, 12, 0, 0 },    // Octave
    { 0, 7, 12, 0 },    // Power
};

// Chip drum tables (Classic, Full, Electro, Arcade): see chip_drums.h

// 1.5 rhythm gate: 16 steps of 1/16, 'X' = the held notes sound. Kept in sync
// with RHYTHMS in art/make_pixel_art.py (the pattern pictures on ARP+VIB).
constexpr int kNumRhythms = 11;
constexpr const char* kRhythms[kNumRhythms] = {
    "................",   // Off (no gate)
    "XXXXXXXXXXXXXXXX",   // Straight
    "X.X.X.X.X.X.X.X.",   // 8ths
    "..X...X...X...X.",   // Offbeat
    "X.XXX.XXX.XXX.XX",   // Gallop
    "X..X..X.X..X..X.",   // 3-3-2
    "X..X..X...X.X...",   // Clave
    "XX.XX.X.XX.XX.X.",   // Skip
    "XXXX....XX.XXX..",   // Stutter
    "X.X..X.X..X.X.XX",   // Broken
    "????????????????",   // Random (a new pattern every bar)
};
constexpr int kRhythmRandom = kNumRhythms - 1;

// 1.5 echo times in quarter notes: 1/16, 1/8, 3/16, 1/4, 3/8, 1/8T, 1/4T
constexpr float kEchoBeats[7] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 1.0f / 3.0f, 2.0f / 3.0f };
constexpr float kEchoMaxSeconds = 2.0f;

float noteHz(float note) { return 440.0f * std::exp2((note - 69.0f) * (1.0f / 12.0f)); }

// --------------------------------------------------------------------------
// Chip-style envelope: an 8-bit counter. Attack counts up linearly; decay and
// release count down with the chip's piecewise exponential slow-down.
// --------------------------------------------------------------------------
struct ChipEnvelope
{
    enum State { Attack, DecaySustain, Release };
    State state = Release;
    float counter = 0.0f;   // 0..255

    static float expDivider(float c)
    {
        if (c >= 93.0f) return 1.0f;
        if (c >= 54.0f) return 2.0f;
        if (c >= 26.0f) return 4.0f;
        if (c >= 14.0f) return 8.0f;
        if (c >= 6.0f)  return 16.0f;
        return 30.0f;
    }

    // step* = counter steps per sample for each stage
    inline float next(float stepA, float stepD, float stepR, float sustain)
    {
        switch (state)
        {
            case Attack:
                counter += stepA;
                if (counter >= 255.0f) { counter = 255.0f; state = DecaySustain; }
                break;
            case DecaySustain:
                if (counter > sustain)
                {
                    counter -= stepD / expDivider(counter);
                    if (counter < sustain) counter = sustain;
                }
                break;
            case Release:
                if (counter > 0.0f)
                {
                    counter -= stepR / expDivider(counter);
                    if (counter < 0.0f) counter = 0.0f;
                }
                break;
        }
        // The chip's envelope is an integer: keep the stepped character.
        return std::floor(counter) * (1.0f / 255.0f);
    }
};

struct Voice
{
    bool     gate = false;
    int      note = 60;        // note currently sounding (arp changes it)
    int      keyNote = 60;     // key that started the voice
    float    velGain = 1.0f;
    uint32_t order = 0;
    // 2.3 MPE: the note's own MIDI channel (-1 = no MPE: drums, tracker, MPE off), smoothed Press/Slide
    int      ch = -1;
    float    mpePress = 0.0f, mpeSlide = 64.0f / 127.0f;
    float    mpeGain = 1.0f;               // Press/Slide -> Volume

    uint32_t acc = 0, modAcc = 0;        // 24-bit phase accumulators
    uint32_t inc = 0, modInc = 0;
    uint32_t lfsr = 0x7FFFF8;            // 23-bit noise shift register
    uint32_t pw12 = 2048;                // pulse threshold, 12 bit
    float    envLevel = 0.0f;
    float    vibTime = 0.0f;             // seconds since note on
    float    glideNote = 60.0f;          // pitch that slides towards note (Glide)
    bool     rhClosed = false;           // released by the rhythm gate (fast release)
    float    panL = 0.7071f, panR = 0.7071f;
    int      mixCol = -1;   // 2.8: tracker column whose mixer volume applies (-1 = played live)
    bool     recPrev = false;   // 2.9: a key heard with the current instrument while entering notes
    int      panSlot = 0;   // 2.4.10: place in the stereo picture (0 = centre), see startVoice
    float    plopX = 0.0f, plopY = 0.0f;    // 1.8.1: 6581 envelope plop (high-passed DC step)
    ChipEnvelope env;
    mpc::dsp::SVF filter;

    // Drum playback (drum < 0: normal synth voice)
    int   drum = -1;
    int   drumStep = 0;
    int   drumCounter = 0;     // samples until the next frame
    int   drumWave = 0;
    float drumA = 1, drumD = 1;   // envelope steps per sample

    // 2.0 tracker: set on voices 1-3 while the pattern plays them
    bool  trk = false;            // started by the tracker
    int   trkWave = 0;            // 0 = Waveform knob, 1..8 = Waveform choice + 1
    float trkPitch = 0.0f;        // semitones from slides and arpeggio
    int   trkPw = -1;             // pulse width 0..255, -1 = Pulse Width knob

    // 2.2 tracker instrument (ins > 0): the voice is programmed by instrument `ins` instead of the
    // preset (envelope, filter, pulse, ring/sync and the wave table, see instrument.h)
    int   ins = 0;
    int   insStep = -1;           // table step playing
    int   insFrame = 0;           // frames spent on it
    int   insCount = 0;           // samples to the next frame (1/50 s)
    int   insAge = 0;             // frames since the note start, for the instrument's stop
    int   insWave = 0;            // waveform from the table, as trkWave (0 = Waveform knob)
    float insPitch = 0.0f;        // semitones from the table
    float insCut = 128.0f, insPw = 128.0f;   // swept per frame
    int   insPwDir = 1;                      // the width sweep swings back and forth
    float insA = 1, insD = 1, insR = 1, insS = 0, insReso = 0;
    int   insFMode = 0;
    bool  insRing = false, insSync = false, insNext = false;   // insNext: the voice next to it modulates

    bool active() const { return gate || env.counter > 0.0f; }
};

} // namespace

class WaveChip64 : public mpc::Plugin
{
public:
    // 1.9.7: "detent" switches. The MPC spreads a Q-Link's whole travel over a parameter's steps, so
    // a 2-way switch only flipped half-way round. These parameters therefore have 16 steps that repeat
    // their choices (Off, On, Off, On ... / Off, LP, BP, HP, Off ...): every 1/16 turn moves to the next
    // choice. Step k means choice k mod n, so the old indices 0..n-1 (and old projects, which are
    // loaded by their plain value) keep their meaning. The touch switches set the last n steps.
    static constexpr int kRastSteps = 16;
    static mpc::Param rastParam(const char* id, const char* name, std::vector<std::string> base, int def)
    {
        std::vector<std::string> labels;
        for (int k = 0; k < kRastSteps; ++k) labels.push_back(base[(size_t)k % base.size()]);
        return mpc::choiceParam(id, name, labels, def);
    }
    // 2.5.2: the step a preset or a screen button uses for choice c of n: spread over the whole range
    // (n = 2: 0, 15; 4: 0, 5, 10, 15; 3: 0, 7, 14). With neighbouring steps the MPC kept showing the old
    // choice when a preset was changed. The same rule is in art/make_pixel_art.py rast_step().
    static int rastStep(int c, int n)
    {
        const int want = n > 1 ? (c * (kRastSteps - 1) + (n - 1) / 2) / (n - 1) : 0;
        for (int d = 0; d < kRastSteps; ++d)
        {
            if (want - d >= 0 && (want - d) % n == c) return want - d;
            if (want + d < kRastSteps && (want + d) % n == c) return want + d;
        }
        return c;
    }
    int rast(int param, int n) const { return mpc::clamp(getInt(param), 0, kRastSteps - 1) % n; }

    WaveChip64() : mpc::Plugin(makeInfo())
    {
        addParam(mpc::floatParam ("volume",   "Volume",      -40.0f, 6.0f, -6.0f, "dB", 1));
        addParam(mpc::choiceParam("wave",     "Waveform",    { "Triangle", "Saw", "Pulse", "Noise", "Tri+Saw", "Tri+Pulse", "Saw+Pulse", "Tri+Saw+Pul" }, 2));
        addParam(mpc::floatParam ("pw",       "Pulse Width", 1.0f, 99.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam ("pwmdepth", "PWM Depth",   0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::logParam   ("pwmrate",  "PWM Rate",    0.05f, 10.0f, 1.0f, "Hz", 2));
        addParam(mpc::intParam   ("coarse",   "Coarse",      -24, 24, 0, "st"));
        addParam(mpc::floatParam ("fine",     "Fine",        -50.0f, 50.0f, 0.0f, "ct", 0));
        addParam(mpc::intParam   ("bend",     "Bend Range",  0, 12, 2, "st"));
        addParam(mpc::floatParam ("modtune",  "Mod Tune",    -24.0f, 36.0f, 12.0f, "st", 2));
        addParam(rastParam("ring",  "Ring Mod",  { "Off", "On" }, 0));     // 1.9.7: 16 detent steps, see rastParam
        addParam(rastParam("sync",  "Hard Sync", { "Off", "On" }, 0));
        addParam(mpc::intParam   ("attack",   "Attack",      0, 15, 0));
        addParam(mpc::intParam   ("decay",    "Decay",       0, 15, 9));
        addParam(mpc::intParam   ("sustain",  "Sustain",     0, 15, 10));
        addParam(mpc::intParam   ("release",  "Release",     0, 15, 8));
        addParam(mpc::logParam   ("cutoff",   "Cutoff",      30.0f, 12000.0f, 4000.0f, "Hz", 0));
        addParam(mpc::floatParam ("reso",     "Resonance",   0.0f, 100.0f, 30.0f, "%", 0));
        addParam(rastParam("fmode", "Filter",    { "Off", "LP", "BP", "HP" }, 1));
        addParam(rastParam("chip",  "Chip",      { "6581", "8580" }, 0));
        addParam(mpc::floatParam ("fltenv",   "Flt Env",     -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("keytrack", "Key Track",   0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam ("vibdepth", "Vib Depth",   0.0f, 100.0f, 0.0f, "ct", 0));
        addParam(mpc::logParam   ("vibrate",  "Vib Rate",    0.5f, 12.0f, 5.5f, "Hz", 1));
        addParam(mpc::floatParam ("vibdelay", "Vib Delay",   0.0f, 1000.0f, 250.0f, "ms", 0));
        addParam(rastParam("vmode", "Voices",    { "3 Voice", "Poly 8" }, 0));
        addParam(mpc::choiceParam("arpmode",  "Arp",         { "Off", "Up", "Down", "Up/Down", "Random" }, 0));
        addParam(mpc::choiceParam("arpspeed", "Arp Speed",   { "1 Frame", "2 Frames", "3 Frames", "4 Frames", "1/16", "1/32", "1/60 s" }, 1));
        addParam(mpc::choiceParam("arpchord", "Arp Chord",   { "Held", "Minor", "Major", "Min7", "Maj7", "Octave", "Power" }, 0));
        addParam(rastParam("arpoct", "Arp Octaves", { "3", "1", "2" }, 1));   // index = old value 1..3
        addParam(mpc::floatParam ("crush",    "Bit Crush",   0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("decimate", "Decimate",    0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("width",    "Width",       0.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam ("velsens",  "Velocity",    0.0f, 100.0f, 50.0f, "%", 0));
#ifdef WAVECHIP_TEST_DRUMS   // test builds only: start in drum mode so host_sim renders drums
        addParam(rastParam("drumkit", "Drum Kit", { "Off", "On" }, 1));
#else
        addParam(rastParam("drumkit", "Drum Kit", { "Off", "On" }, 0));
#endif
        addParam(mpc::intParam   ("drumtune", "Drum Tune",   -12, 12, 0, "st"));
        addParam(mpc::intParam   ("drumdecay","Drum Decay",  -4, 4, 0));
        // 1.3: VU meter values for the MASTER page (display only, not automatable)
        addParam(meterParam("meterl", "Meter L"));
        addParam(meterParam("meterr", "Meter R"));
        addParam(meterParam("peakl",  "Peak L"));
        addParam(meterParam("peakr",  "Peak R"));
        // 1.3: which drum sounds Drum Kit mode plays ("Classic" = the sound of 1.0-1.2)
        addParam(mpc::choiceParam("kittype", "Kit Type", { "Classic", "Full", "Electro", "Arcade", "Game FX", "Gem", "Racer", "Halfpipe", "Rock", "All" }, 0));
        // 1.5: glide, rhythm gate (GROOVE) and tempo echo (CHIP ECHO) on the ARP+VIB page
        addParam(mpc::floatParam ("glide",    "Glide",       0.0f, 1000.0f, 0.0f, "ms", 0));
        addParam(mpc::choiceParam("rhythm",   "Rhythm",      { "Off", "Straight", "8ths", "Offbeat", "Gallop", "3-3-2",
                                                               "Clave", "Skip", "Stutter", "Broken", "Random" }, 0));
        addParam(mpc::floatParam ("gate",     "Gate",        5.0f, 100.0f, 50.0f, "%", 0));
        addParam(mpc::floatParam ("swing",    "Swing",       0.0f, 75.0f, 0.0f, "%", 0));
        addParam(mpc::choiceParam("echotime", "Echo Time",   { "1/16", "1/8", "3/16", "1/4", "3/8", "1/8T", "1/4T" }, 2));
        addParam(mpc::floatParam ("echofbk",  "Feedback",    0.0f, 90.0f, 40.0f, "%", 0));
        addParam(mpc::floatParam ("echomix",  "Echo Mix",    0.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("echopong", "Ping-Pong",   0.0f, 100.0f, 0.0f, "%", 0));
        {
            mpc::Param st = mpc::intParam("rhstep", "Rhythm Step", 0, 16, 0);
            st.automatable = false;   // display only, like the meters
            addParam(st);
        }
        // 1.6: which decay / release curve the ADSR picture shows (display only)
        for (int k = 0; k < 2; ++k)
        {
            mpc::Param ev = mpc::intParam(k == 0 ? "envviewd" : "envviewr", k == 0 ? "Env View D" : "Env View R", 0, 63, 0);
            ev.automatable = false;
            addParam(ev);
        }
        // 1.8: strength of the chip model. Default 0 so projects and presets from before 1.8
        // (which do not store it) keep their sound.
        addParam(mpc::floatParam ("chipchar", "Chip Char",  0.0f, 100.0f, 0.0f, "%", 0));
        // 1.9: the drummer picture on DRUMS (display only, not automatable)
        {
            const char* ids[4]   = { "drumbody", "drumarml", "drumarmr", "drumfront" };
            const char* names[4] = { "Drummer Body", "Drummer L", "Drummer R", "Drummer Hits" };
            const int   maxv[4]  = { 9, 9, 9, 7 };   // body: 3 until 1.9.0, 9 since 1.9.1 (hair sway, yeah)
            for (int k = 0; k < 4; ++k)
            {
                mpc::Param dp = mpc::intParam(ids[k], names[k], 0, maxv[k], 0);
                dp.automatable = false;
                addParam(dp);
            }
        }
        // 1.9.2: shimmer frame of the NUXMAN logo on DRUMS (display only, not automatable)
        {
            mpc::Param lp = mpc::intParam("logoshine", "Logo Shine", 0, kLogoShineFrames, 0);
            lp.automatable = false;
            addParam(lp);
        }
        // 1.9.3: frame of the waveform picture on OSC (display only; unused since 1.9.4)
        {
            mpc::Param wp = mpc::intParam("waveview", "Wave View", 0, kWaveViewFrames - 1, 0);
            wp.automatable = false;
            addParam(wp);
        }
        // 1.9.4: the columns of the live dot oscilloscope on OSC (display only, not automatable);
        // 1-32 since 1.9.4, 33-64 appended in 1.9.5
        {
            static const char* const ids[kScopeCols]   = { "scope01", "scope02", "scope03", "scope04", "scope05", "scope06", "scope07", "scope08", "scope09", "scope10", "scope11", "scope12", "scope13", "scope14", "scope15", "scope16", "scope17", "scope18", "scope19", "scope20", "scope21", "scope22", "scope23", "scope24", "scope25", "scope26", "scope27", "scope28", "scope29", "scope30", "scope31", "scope32", "scope33", "scope34", "scope35", "scope36", "scope37", "scope38", "scope39", "scope40", "scope41", "scope42", "scope43", "scope44", "scope45", "scope46", "scope47", "scope48", "scope49", "scope50", "scope51", "scope52", "scope53", "scope54", "scope55", "scope56", "scope57", "scope58", "scope59", "scope60", "scope61", "scope62", "scope63", "scope64" };
            static const char* const names[kScopeCols] = { "Scope 1", "Scope 2", "Scope 3", "Scope 4", "Scope 5", "Scope 6", "Scope 7", "Scope 8", "Scope 9", "Scope 10", "Scope 11", "Scope 12", "Scope 13", "Scope 14", "Scope 15", "Scope 16", "Scope 17", "Scope 18", "Scope 19", "Scope 20", "Scope 21", "Scope 22", "Scope 23", "Scope 24", "Scope 25", "Scope 26", "Scope 27", "Scope 28", "Scope 29", "Scope 30", "Scope 31", "Scope 32", "Scope 33", "Scope 34", "Scope 35", "Scope 36", "Scope 37", "Scope 38", "Scope 39", "Scope 40", "Scope 41", "Scope 42", "Scope 43", "Scope 44", "Scope 45", "Scope 46", "Scope 47", "Scope 48", "Scope 49", "Scope 50", "Scope 51", "Scope 52", "Scope 53", "Scope 54", "Scope 55", "Scope 56", "Scope 57", "Scope 58", "Scope 59", "Scope 60", "Scope 61", "Scope 62", "Scope 63", "Scope 64" };
            for (int k = 0; k < kScopeCols; ++k)
            {
                mpc::Param sp = mpc::intParam(ids[k], names[k], 0, kScopeLevels - 1, kScopeLevels / 2);
                sp.automatable = false;
                addParam(sp);
            }
        }
        // 1.9.6: glow of the engine cores in the MASTER frame, left and right (display only)
        {
            mpc::Param el = mpc::intParam("enginel", "Engine L", 0, kEngineFrames - 1, 0);
            el.automatable = false;
            addParam(el);
            mpc::Param er = mpc::intParam("enginer", "Engine R", 0, kEngineFrames - 1, 0);
            er.automatable = false;
            addParam(er);
        }
        // 2.0: the tracker. Only "Tracker" and "Rows/Beat" can be automated; the editing controls
        // are kept out of automation so the MPC never records cursor moves or cell edits.
        {
            auto noAuto = [this](mpc::Param p) { p.automatable = false; addParam(p); };
            addParam(rastParam("trkon", "Tracker", { "Off", "On" }, kRastSteps - 1));   // 2.8.1: On from the start
            noAuto(rastParam("trkrec", "Track Rec", { "Off", "On" }, 0));
            addParam(mpc::choiceParam("trkspeed", "Rows/Beat", { "2", "3", "4", "6", "8" }, 2));
            noAuto(mpc::intParam("trkstep", "Edit Step", 0, 8, 1));
            noAuto(mpc::intParam("trkrow", "Edit Row", 0, trk::kRows - 1, 0));
            noAuto(rastParam("trkvoice", "Edit Voice", { "1", "2", "3", "Digi" }, 0));
            std::vector<std::string> notes = { "---", "===" };
            static const char* const names[12] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
            for (int k = 0; k < trk::kNumPitches; ++k)
            {
                const int m = trk::kMidiLow + k;
                notes.push_back(std::string(names[m % 12]) + std::to_string(m / 12 - 1));
            }
            noAuto(mpc::choiceParam("trknote", "Note", notes, 0));
            noAuto(mpc::choiceParam("trkwave", "Cell Wave", { "---", "Triangle", "Saw", "Pulse", "Noise", "Tri+Saw",
                                                              "Tri+Pulse", "Saw+Pulse", "Tri+Saw+Pul" }, 0));
            noAuto(mpc::choiceParam("trkfx", "Effect", { "---", "Slide Up", "Slide Down", "Arpeggio", "Pulse W", "Volume" }, 0));
            noAuto(mpc::intParam("trkval", "Fx Value", 0, 255, 0));
            noAuto(mpc::intParam("trkcell", "Trk Cell", 0, trk::kViewCells - 1, 0));
            noAuto(mpc::intParam("trkpage", "Trk Page", 0, trk::kPages - 1, 0));
            noAuto(mpc::intParam("trkaction", "Trk Action", 0, 2, 0));
            noAuto(mpc::intParam("trkrowview", "Trk Rows", 0, trk::kPages * trk::kNumSpeeds - 1, 2));
            // (four pictures per cell keep every film strip shorter than the knob strips the MPC already shows)
            const int top[4] = { trk::kNumNotes - 1, trk::kNumWaves * trk::kNumFx - 1, trk::kNumDigits - 1,
                                 trk::kNumDigits - 1 };   // 2.4.7: one look; bar and cursor are "Row Look"
            const int def[4] = { trk::kNoteEmpty, 0, trk::kNumDigits - 1, trk::kNumDigits - 1 };   // an empty cell
            const char* tag[4] = { "n", "w", "h", "l" };
            const char* nm[4]  = { "Trk N", "Trk W", "Trk H", "Trk L" };
            for (int part = 0; part < 4; ++part)
                for (int k = 0; k < trk::kViewCells; ++k)
                {
                    char id[16], name[16];
                    std::snprintf(id, sizeof(id), "trk%s%02d", tag[part], k + 1);
                    std::snprintf(name, sizeof(name), "%s%d", nm[part], k + 1);
                    noAuto(mpc::intParam(id, name, 0, top[part], def[part]));
                }
            // 2.1: pattern files
            noAuto(mpc::intParam("trkfile", "Pat File", 0, trk::FileWorker::kMaxFiles - 1, 0));
            noAuto(mpc::intParam("trkfileact", "File Action", 0, 2, 0));
            noAuto(mpc::intParam("trkfilemsg", "File Msg", 0, 5, 0));
            noAuto(mpc::intParam("trkfilestep", "File Step", 0, 2, 0));   // 2.1.1
            // 2.1.3: press toggles (see kTrkTog0)
            const char* togId[6]   = { "trktnoff", "trktclear", "trktload", "trktsave", "trktprev", "trktnext" };
            const char* togName[6] = { "Tap NoteOff", "Tap Clear", "Tap Load", "Tap Save", "Tap Prev", "Tap Next" };
            for (int i = 0; i < 6; ++i) noAuto(mpc::intParam(togId[i], togName[i], 0, 1, 0));
            // 2.2: instruments (see kInsSel)
            noAuto(mpc::intParam("inssel", "Instrument", 1, trk::kNumIns - 1, 1));
            noAuto(mpc::intParam("insa", "Ins Attack", 0, 15, 0));
            noAuto(mpc::intParam("insd", "Ins Decay", 0, 15, 9));
            noAuto(mpc::intParam("inss", "Ins Sustain", 0, 15, 10));
            noAuto(mpc::intParam("insr", "Ins Release", 0, 15, 8));
            noAuto(rastParam("insflt", "Ins Filter", { "Off", "LP", "BP", "HP" }, 0));
            noAuto(mpc::intParam("inscut", "Ins Cutoff", 0, 255, 128));
            noAuto(mpc::intParam("insres", "Ins Reso", 0, 15, 0));
            noAuto(mpc::intParam("inscutsw", "Ins Cut Swp", trk::kSweepMin, trk::kSweepMax, 0));
            noAuto(mpc::intParam("inspw", "Ins Width", 0, 255, 128));
            noAuto(mpc::intParam("inspwsw", "Ins PW Swp", trk::kSweepMin, trk::kSweepMax, 0));
            noAuto(rastParam("insring", "Ins Ring", { "Off", "On" }, 0));
            noAuto(rastParam("inssync", "Ins Sync", { "Off", "On" }, 0));
            noAuto(mpc::intParam("insspeed", "Ins Speed", 1, 4, 1));
            noAuto(mpc::intParam("insloop", "Table Loop", 0, trk::kLoopOff, trk::kLoopOff));
            noAuto(mpc::intParam("insstep", "Step", 0, trk::kInsSteps - 1, 0));
            noAuto(mpc::choiceParam("insstepw", "Step Wave", { "---", "...", "Triangle", "Saw", "Pulse", "Noise",
                                                               "Tri+Saw", "Tri+Pulse", "Saw+Pulse", "Tri+Saw+Pul" }, 4));
            noAuto(mpc::intParam("insstepp", "Step Pitch", trk::kPitchMin, trk::kPitchMax, 0, "st"));
            noAuto(mpc::intParam("insenvview", "Ins Env View", 0, 63, 0));
            noAuto(mpc::intParam("insfltview", "Ins Flt View", 0, 31, 0));
            noAuto(mpc::intParam("inspwview", "Ins PW View", 0, 7, 4));
            for (int part = 0; part < 2; ++part)
                for (int s = 0; s < trk::kInsSteps; ++s)
                {
                    char id[16], name[16];
                    std::snprintf(id, sizeof(id), "ins%s%02d", part ? "p" : "w", s + 1);
                    std::snprintf(name, sizeof(name), "%s%d", part ? "Ins P" : "Ins W", s + 1);
                    noAuto(mpc::intParam(id, name, 0, part ? kInsPitchFrames * 4 - 1 : trk::kNumStepWaves * 8 - 1, 0));
                }
            const char* itId[7]   = { "instprev", "instnext", "instspeed", "insttest", "instcopy", "instpaste", "instinit" };
            const char* itName[7] = { "Tap Ins Prev", "Tap Ins Next", "Tap Speed", "Tap Test", "Tap Copy", "Tap Paste",
                                      "Tap Init" };
            for (int i = 0; i < 7; ++i) noAuto(mpc::intParam(itId[i], itName[i], 0, 1, 0));
            noAuto(mpc::intParam("trkins", "Cell Instr", 0, trk::kNumIns - 1, 0));
            for (int k = 0; k < trk::kViewCells; ++k)
            {
                char id[16], name[16];
                std::snprintf(id, sizeof(id), "trki%02d", k + 1);
                std::snprintf(name, sizeof(name), "Trk I%d", k + 1);
                noAuto(mpc::intParam(id, name, 0, trk::kNumIns - 1, 0));
            }
            noAuto(mpc::intParam("trkcurins", "Cur Instr", 0, trk::kNumIns - 1, 0));                  // 2.2.1
            noAuto(mpc::intParam("trkcurprev", "Tap Cur Prev", 0, 1, 0));
            noAuto(mpc::intParam("trkcurnext", "Tap Cur Next", 0, 1, 0));
            for (int k = 0; k < trk::kViewCells; ++k)
            {
                char id[16], name[16];
                std::snprintf(id, sizeof(id), "trkit%02d", k + 1);
                std::snprintf(name, sizeof(name), "Tap I%d", k + 1);
                noAuto(mpc::intParam(id, name, 0, 1, 0));
            }
            noAuto(mpc::intParam("trkpageup", "Tap Page Up", 0, 1, 0));
            noAuto(mpc::intParam("trkpagedown", "Tap Page Down", 0, 1, 0));
            for (int k = 0; k < trk::kViewCells; ++k)
            {
                char id[16], name[16];
                std::snprintf(id, sizeof(id), "trkct%02d", k + 1);
                std::snprintf(name, sizeof(name), "Tap C%d", k + 1);
                noAuto(mpc::intParam(id, name, 0, 1, 0));
            }
        }
        // 2.3: MPE. Appended after every existing parameter (parameter order is permanent).
        // Each note gets its own pitch bend; Press and Slide go to a chosen destination
        // (default: Press -> Vibrato, Slide -> Pulse Width, the most "SID" expression).
        {
            mpc::MpeOptions o;
            o.destinations = { "Vibrato", "Pulse Width", "Cutoff", "Volume", "Resonance" };   // see MpeDest
            o.pressDest = kMpeVibrato;
            o.slideDest = kMpePulseWidth;
            enableMpe(o);
        }
        // 2.3: MPE monitor on the MPE page (display only, written by the plugin): what really
        // arrives from the MPC, read before the MPE handling, so it also shows with MPE off.
        //   MPE Mon Ch:    0 = no note, else the MIDI channel 1..16 of the last note-on
        //                  (1 = ordinary MIDI / master channel, 2..16 = an MPE note channel)
        //   MPE Mon Press: 0..16, the latest channel pressure or poly aftertouch
        //   MPE Mon Slide: 0 = no CC 74 seen, 1..16 the latest CC 74 value
        {
            auto mon = [this](const char* id, const char* name)
            {
                mpc::Param p = mpc::intParam(id, name, 0, 16, 0);
                p.automatable = false;
                return addParam(p);
            };
            monChIdx_    = mon("mpemonch", "MPE Mon Ch");
            monPressIdx_ = mon("mpemonpr", "MPE Mon Press");
            monSlideIdx_ = mon("mpemonsl", "MPE Mon Slide");
        }
        // 2.4: song mode on the TRACKER page (Q-Link column 3, under Pat File). Appended last.
        //   Pattern:     the pattern being edited and shown, 01..40 hex (64 patterns; 16 until 2.4)
        //   Song:        Off = the edited pattern loops (as before 2.4); Pos 00..3F = song mode on,
        //                and the position of the order list that "Pos Pattern" edits
        //   Pos Pattern: the pattern at that position, End = the song ends there (goes on at its loop)
        {
            auto ui = [this](const char* id, const char* name, int lo, int hi)
            {
                mpc::Param p = mpc::intParam(id, name, lo, hi, 0);
                p.automatable = false;
                return addParam(p);
            };
            patIdx_    = ui("trkpat", "Pattern", 0, trk::kSlots - 1);
            songIdx_   = ui("trksong", "Song", 0, trk::kOrderMax);
            posPatIdx_ = ui("trkpospat", "Pos Pattern", 0, trk::kSlots);
            // 2.4.1: arrows in the title bar (touch toggles, any change = one press): Pattern back /
            // forward, Song position back / forward, Pos Pattern back / forward
            const char* aId[6]   = { "trkpatprev", "trkpatnext", "trksongprev", "trksongnext", "trkposprev", "trkposnext" };
            const char* aName[6] = { "Tap Pat Prev", "Tap Pat Next", "Tap Song Prev", "Tap Song Next",
                                     "Tap PosPat Prev", "Tap PosPat Next" };
            for (int i = 0; i < 6; ++i) { const int k = ui(aId[i], aName[i], 0, 1); if (i == 0) songTog0_ = k; }
            // 2.4.1 display only: bars the MPC sequence needs for the song (or the pattern with Song off),
            // three digits 0..9, 10 = blank
            barsIdx0_ = ui("trkbarsh", "Bars H", 0, 10);
            ui("trkbarst", "Bars T", 0, 10);
            ui("trkbarso", "Bars O", 0, 10);
            // 2.4.2 display only: the keymap picture on DRUMS (the kits' pictures, 0..kKitAll-1): the Kit
            // Type, or with "All" the kit whose octave was played last
            keymapIdx_ = ui("keymapview", "Keymap View", 0, kKitAll - 1);
            // 2.4.3: HELP mode of the TRACKER page (art/help_page.py). "Help" shows the help layer,
            // "Tap Help" is the "?" button (toggle), "Help Topic" the explanation shown (0 = none; the
            // help tap areas set it). Saved with the project like every parameter.
            // 2.4.5: "Help" is a choice the "?" button flips itself (the skin shows the help layer with
            // IndexedEnabling on it, the only visibility rule the MPC follows); "Tap Help" is unused
            {
                mpc::Param p = mpc::choiceParam("help", "Help", { "Off", "On" }, 0);
                p.automatable = false;
                helpIdx_ = addParam(p);
            }
            helpTapIdx_   = ui("taphelp", "Tap Help", 0, 1);
            {   // a choice (with value names), because the help tap areas are a radio group on it
                std::vector<std::string> topics = { "Intro" };
                for (int k = 1; k < kHelpTopics; ++k) topics.push_back("Topic " + std::to_string(k));
                mpc::Param p = mpc::choiceParam("helptopic", "Help Topic", topics, 0);
                p.automatable = false;
                helpTopicIdx_ = addParam(p);
            }
            // 2.4.3: the instrument library (ins_library.h) in the INSTR title bar: pick a name with the
            // arrows, LOAD copies it into the instrument being edited
            {
                int n = 0;
                const trk::LibIns* lib = trk::insLibrary(n);
                std::vector<std::string> names;
                for (int k = 0; k < n; ++k) names.push_back(lib[k].name);
                mpc::Param p = mpc::choiceParam("inslib", "Ins Library", names, 0);
                p.automatable = false;
                libIdx_ = addParam(p);
                libTog0_ = ui("inslibprev", "Tap Lib Prev", 0, 1);
                ui("inslibnext", "Tap Lib Next", 0, 1);
                ui("inslibload", "Tap Lib Load", 0, 1);
            }
            // 2.4.3: LOAD asks first when the tracker holds anything. 2.4.5: "Load Ask" Off / Ask / Yes:
            // the plugin sets Ask, the skin's YES and NO buttons set Yes / Off themselves (so the question
            // hides at once); "Tap Load Yes" / "Tap Load No" are unused
            {
                mpc::Param p = mpc::choiceParam("loadask", "Load Ask", { "Off", "Ask", "Yes", "Ask Pattern", "Insert" }, 0);
                // 2.8.2: a pattern file on top of a song: "Ask Pattern" shows NEW (= Yes: everything else goes),
                // INSERT (into the pattern shown, the song stays) and NO
                p.automatable = false;
                loadAskIdx_ = addParam(p);
                loadTog0_ = ui("loadyes", "Tap Load Yes", 0, 1);
                ui("loadno", "Tap Load No", 0, 1);
            }
            // 2.4.6 display only: the playing row of the shown page (a choice: the skin shows one of 16
            // bars with IndexedEnabling on it)
            {
                std::vector<std::string> rows = { "-" };
                for (int k = 0; k < trk::kViewRows; ++k) rows.push_back("Row " + std::to_string(k + 1));
                mpc::Param p = mpc::choiceParam("trkplayrow", "Play Row", rows, 0);
                p.automatable = false;
                addParam(p);   // unused since 2.4.7 (Row Look); parameter order is permanent
            }
            // 2.4.7 display only: the background of each of the 16 rows: cursor (0 none, 1..3 = voice, 4 = DIGI since 2.8)
            // + 5 while the row plays. Before, every cell picture carried these looks itself.
            for (int k = 0; k < trk::kViewRows; ++k)
            {
                const std::string n = std::to_string(k + 1);
                const int i = ui(("trkrowlook" + n).c_str(), ("Row Look " + n).c_str(), 0, 9);
                if (k == 0) rowLook0_ = i;
            }
            // 2.4.9 display only: the selected file's name as 2 lines of 15 letters (kFileGlyphs). The MPC
            // keeps the text of a value and may show an old one; pictures always follow.
            for (int k = 0; k < kFileChars; ++k)
            {
                const std::string n = std::to_string(k + 1);
                const int i = ui(("trkfilech" + n).c_str(), ("File Char " + n).c_str(), 0, 2 * kNumFileGlyphs - 1);
                if (k == 0) fileChar0_ = i;
            }
            // 2.6: INSTR page: the light of the TEST button (0 = at rest, 1..7 = playing) and the topic of
            // its HELP mode (the "Help" switch is shared with TRACKER)
            testLightIdx_ = ui("testlight", "Test Light", 0, 7);
            {
                std::vector<std::string> topics = { "Intro" };
                for (int k = 1; k < kInsHelpTopics; ++k) topics.push_back("Topic " + std::to_string(k));
                mpc::Param p = mpc::choiceParam("inshelptopic", "Ins Help Topic", topics, 0);
                p.automatable = false;
                insHelpIdx_ = addParam(p);
            }
            // 2.6: USER bank of instruments (files, pattern_file.h): which bank the library shows, the file
            // chosen in it, SAVE, the colour of the name's frame (as "File Msg") and the name's letters
            {
                mpc::Param p = mpc::choiceParam("libbank", "Lib Bank", { "Preset", "User" }, 0);
                p.automatable = false;
                libBankIdx_ = addParam(p);
            }
            userIdx_    = ui("usersound", "User Sound", 0, trk::FileWorker::kMaxIns - 1);
            libSaveIdx_ = ui("taplibsave", "Tap Lib Save", 0, 1);
            libMsgIdx_  = ui("libmsg", "Lib Msg", 0, 5);
            for (int k = 0; k < kFileChars; ++k)
            {
                const std::string n = std::to_string(k + 1);
                const int i = ui(("liblch" + n).c_str(), ("Lib Char " + n).c_str(), 0, 2 * kNumFileGlyphs - 1);
                if (k == 0) libChar0_ = i;
            }
            // DEL of the USER bank asks first: Off / Ask / Yes like "Load Ask"
            libDelIdx_ = ui("taplibdel", "Tap Lib Del", 0, 1);
            {
                mpc::Param p = mpc::choiceParam("delask", "Del Ask", { "Off", "Ask", "Yes" }, 0);
                p.automatable = false;
                delAskIdx_ = addParam(p);
            }
            // 2.7 display only: the song's tempo, 6 pictures (0 blank, 1..10 digits 0..9, 11 point, 12 dash)
            // and the frame: 0 grey (no tempo known), 1 green (exact), 2 yellow (close), 3 red (off),
            // 4 dark red (3 blinks to it)
            bpmLookIdx_ = ui("bpmlook", "Bpm Look", 0, 4);
            for (int k = 0; k < kBpmChars; ++k)
            {
                const std::string n = std::to_string(k + 1);
                const int i = ui(("bpmch" + n).c_str(), ("Bpm Char " + n).c_str(), 0, 12);
                if (k == 0) bpmChar0_ = i;
            }
            // 2.7.1 display only: the frame of BARS, the same looks: the length of the MPC's sequence against
            // what the song needs (seqTick, barsLook)
            barsLookIdx_ = ui("barslook", "Bars Look", 0, 4);
            // 2.8: the DIGI column. Display only: the 16 shown cells in five pictures each (note, number,
            // effect, two value digits); touch toggles of the cells and of their numbers
            {
                const char* id[7]  = { "trkdn", "trkdi", "trkdf", "trkdh", "trkdl", "trkdt", "trkdj" };
                const char* nm[7]  = { "Digi N", "Digi I", "Digi F", "Digi H", "Digi L", "Tap D", "Tap DI" };
                const int   top[7] = { trk::kNumNotes - 1, trk::kNumDigis - 1, trk::kNumFx - 1, 16, 16, 1, 1 };
                for (int part = 0; part < 7; ++part)
                    for (int k = 0; k < trk::kViewRows; ++k)
                    {
                        const std::string n = std::to_string(k + 1);
                        const int i = ui((id[part] + n).c_str(), (nm[part] + n).c_str(), 0, top[part]);
                        if (k == 0) digi0_[part] = i;
                    }
            }
            // the sound new notes get (the arrows at INSTRUMENT while the cursor is in DIGI), and its box
            // there: shown or not, its number and the first 8 letters of its name
            curDigiIdx_ = ui("trkcurdigi", "Cur Digi", 0, trk::kNumDigis - 1);
            digiBoxIdx_ = ui("trkdigibox", "Digi Box", 0, 1);
            for (int k = 0; k <= kDigiChars; ++k)
            {
                const std::string n = std::to_string(k);
                const int i = ui(("trkdigich" + n).c_str(), ("Digi Char " + n).c_str(), 0, kNumFileGlyphs - 1);
                if (k == 0) digiChar0_ = i;
            }
            // 2.8 mixer: shown in place of the four editing knobs (a tap on a column head flips it), and the
            // volume of each tracker column in % (100 = as before). Keys played live are not touched.
            {
                mpc::Param p = mpc::choiceParam("trkmixer", "Mixer", { "Off", "On" }, 0);
                p.automatable = false;
                mixerIdx_ = addParam(p);
            }
            mix0_ = addParam(mpc::intParam("mixv1", "Vol Voice 1", 0, 100, 100));
            addParam(mpc::intParam("mixv2", "Vol Voice 2", 0, 100, 100));
            addParam(mpc::intParam("mixv3", "Vol Voice 3", 0, 100, 100));
            addParam(mpc::intParam("mixdigi", "Vol Digi", 0, 100, 100));
            // 2.9: DEL beside SAVE deletes the chosen file, if it is one of the player's own, after a question
            // ("File Del Ask" Off / Ask / Yes like "Del Ask"); "File Own" greys DEL out for the shipped files
            {
                mpc::Param p = mpc::intParam("tapfiledel", "Tap File Del", 0, 1, 0);
                p.automatable = false;
                fileDelIdx_ = addParam(p);
                mpc::Param q = mpc::choiceParam("filedelask", "File Del Ask", { "Off", "Ask", "Yes" }, 0);
                q.automatable = false;
                fileDelAskIdx_ = addParam(q);
                mpc::Param o = mpc::choiceParam("fileown", "File Own", { "No", "Yes" }, 0);
                o.automatable = false;
                fileOwnIdx_ = addParam(o);
            }
            // 2.9: UNDO beside CLR (a press flips "Tap Undo"; "Undo Avail" greys it out when there is nothing
            // to take back), and REC as one button: a press flips "Tap Rec", the plugin switches Track Rec
            {
                mpc::Param u = mpc::intParam("tapundo", "Tap Undo", 0, 1, 0);
                u.automatable = false;
                tapUndoIdx_ = addParam(u);
                mpc::Param v = mpc::choiceParam("undoavail", "Undo Avail", { "No", "Yes" }, 0);
                v.automatable = false;
                undoAvailIdx_ = addParam(v);
                mpc::Param r = mpc::intParam("taprec", "Tap Rec", 0, 1, 0);
                r.automatable = false;
                tapRecIdx_ = addParam(r);
            }
            // 2.9: CLR tapped twice quickly asks "CLEAR THE GRID?": PATTERN (2) clears the pattern shown,
            // SONG (3) all patterns and the order list, NO sets Off. The plugin sets Ask; the box shows
            // the pattern shown ("Clear Pat", 0 = PAT 01) and how many patterns hold notes ("Clear Used").
            {
                mpc::Param q = mpc::choiceParam("clearask", "Clear Ask", { "Off", "Ask", "Pattern", "Song" }, 0);
                q.automatable = false;
                clearAskIdx_ = addParam(q);
                mpc::Param p = mpc::intParam("clearpat", "Clear Pat", 0, trk::kSlots - 1, 0);
                p.automatable = false;
                clearPatIdx_ = addParam(p);
                mpc::Param u = mpc::intParam("clearused", "Clear Used", 0, trk::kSlots, 0);
                u.automatable = false;
                clearUsedIdx_ = addParam(u);
            }
        }
        sidAddParams();   // 2.10: the SID page and the file lists (sid_page.inl)
        clearSnap_.reset(new trk::SongData());   // 2.9: what UNDO brings back after CLEAR PATTERN / SONG
        for (int i = 0; i < kNumDrumDefs; ++i) drumMove_[i] = (uint8_t)drumMoveFor(kDrumBank[i].name);

        // Built-in programs (2.4.2: sorted by type, the same order and folders as the preset files;
        // program n = preset file n). Every program starts from the defaults and changes what matters.
        // The set sounds keep their set name (Gem, Racer, Halfpipe, Rock) and say where they come from.

        // ==== Leads ====
        preset("Init Pulse", {});
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        // 2.5.1: Pulse Width 15 -> 34: the PWM no longer closes the pulse (it stuttered)
        // 2.5.2: volume -6 -> -9 dB (louder since the pulse no longer closes)
        preset("Classic Lead",   { {kVolume, -9}, {kPwmDepth, 70}, {kPwmRate, 5}, {kVibDepth, 45}, {kVibDelay, 300}, {kDecay, 9},
                                   {kSustain, 11}, {kRelease, 7}, {kCutoff, 1500}, {kResonance, 70},
                                   {kVibRate, 6.5f}, {kFltEnv, 50}, {kPulseWidth, 34}, {kFilterMode, 1} });
        preset("Sync Lead",      { {kWave, 1}, {kSync, 1}, {kModTune, 19}, {kVibDepth, 30}, {kVibDelay, 200},
                                   {kAttack, 1}, {kDecay, 8}, {kSustain, 12}, {kRelease, 7}, {kFilterMode, 0} });
        preset("Dream Lead",     { {kPulseWidth, 25}, {kPwmDepth, 35}, {kPwmRate, 0.7f}, {kVibDepth, 25},
                                   {kVibRate, 6.5f}, {kVibDelay, 150}, {kDecay, 9}, {kSustain, 11}, {kRelease, 6},
                                   {kFilterMode, 0} });
        preset("Temple Sync",    { {kWave, 2}, {kSync, 1}, {kModTune, 24}, {kPulseWidth, 30}, {kVibDepth, 40},
                                   {kVibRate, 5}, {kVibDelay, 250}, {kAttack, 1}, {kDecay, 9}, {kSustain, 12},
                                   {kRelease, 7}, {kCutoff, 5000}, {kResonance, 30} });
        preset("Chip Flute",     { {kWave, 0}, {kAttack, 2}, {kDecay, 8}, {kSustain, 13}, {kRelease, 6},
                                   {kVibDepth, 30}, {kVibRate, 5.5f}, {kVibDelay, 350}, {kCutoff, 6000},
                                   {kResonance, 10}, {kChip, 1} });
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        // 1.3.3: one octave down; the bright sync formant made it sound an octave above the other leads
        // 2.5.1: volume -6 -> -1 dB, level with the other leads
        preset("Sync Scream",    { {kVolume, -1}, {kWave, 6}, {kSync, 1}, {kModTune, 31}, {kCoarse, -12}, {kCutoff, 1800},
                                   {kResonance, 75}, {kFltEnv, 50}, {kChip, 0}, {kVibDepth, 25}, {kVibDelay, 250},
                                   {kDecay, 9}, {kSustain, 12}, {kRelease, 6}, {kCrush, 25}, {kFilterMode, 2},
                                   {kGlide, 60} });
        // [Chip demo (1.8): Chip Char 100 %; switch Chip 6581 / 8580 to hear the difference]
        preset("8580 Combo Lead",{ {kWave, 6}, {kPulseWidth, 50}, {kFilterMode, 0}, {kChip, 1}, {kChipChar, 100},
                                   {kDecay, 0}, {kSustain, 15}, {kRelease, 4}, {kVibDepth, 20}, {kVibDelay, 300},
                                   {kVolume, -10} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Lead: narrow-ish pulse through the 6581 low-pass at full resonance; the filter
        // opens on every note and closes again, a little delayed vibrato.
        preset("Gem Lead",       { {kWave, 2}, {kPulseWidth, 53}, {kPwmDepth, 8}, {kPwmRate, 0.6f}, {kAttack, 0},
                                   {kDecay, 9}, {kSustain, 10}, {kRelease, 9}, {kFilterMode, 1}, {kChip, 0},
                                   {kCutoff, 450}, {kResonance, 85}, {kFltEnv, 55}, {kKeyTrack, 60}, {kVibDepth, 15},
                                   {kVibRate, 6}, {kVibDelay, 350}, {kWidth, 30} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // Lead: pulse width racing up again and again, quick shallow vibrato from the start.
        preset("Racer Lead",     { {kWave, 2}, {kPulseWidth, 73}, {kPwmDepth, 50}, {kPwmRate, 6}, {kDecay, 12},
                                   {kSustain, 0}, {kRelease, 3}, {kFilterMode, 0}, {kVibDepth, 14}, {kVibRate, 7.5f},
                                   {kVibDelay, 0}, {kVelocity, 100}, {kWidth, 20} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // Harmony: needle-thin pulse (about 4 %), plucked and fading, for broken chords.
        preset("Racer Harmony",  { {kWave, 2}, {kPulseWidth, 4}, {kPwmDepth, 4}, {kPwmRate, 10}, {kDecay, 10},
                                   {kSustain, 0}, {kRelease, 2}, {kFilterMode, 0}, {kVelocity, 100}, {kWidth, 40} });
        // [Halfpipe set (1.7): measured from a 1987 PAL skate-game loading tune]
        // Lead: the long high notes of the same voice, 25 % pulse with a late vibrato.
        preset("Halfpipe Lead",  { {kVolume, -4}, {kWave, 2}, {kPulseWidth, 25}, {kPwmDepth, 10}, {kPwmRate, 2},
                                   {kDecay, 10}, {kSustain, 13}, {kRelease, 9}, {kFilterMode, 0}, {kVibDepth, 12},
                                   {kVibRate, 6}, {kVibDelay, 250}, {kWidth, 25} });
        // [Rock set (2.3): second tune of the same game (93.75 BPM)]
        // Reso Lead: plucked pulse (decay 8 to almost nothing) whose width wobbles 44-62 % three
        // times a second, through the fully resonant 6581 low-pass that closes as it fades.
        preset("Rock Reso Lead", { {kWave, 2}, {kPulseWidth, 53}, {kPwmDepth, 18}, {kPwmRate, 3.1f}, {kDecay, 8},
                                   {kSustain, 1}, {kRelease, 3}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 900},
                                   {kResonance, 85}, {kFltEnv, 45}, {kKeyTrack, 50}, {kWidth, 25} });
        // [Rock set (2.3): second tune of the same game (93.75 BPM)]
        // Buzz: the tune flips every frame between the note (pulse) and a saw an octave up, the pulse
        // widening as it rings: here the octave arpeggio at 1 frame, decay 10 to zero.
        preset("Rock Buzz",      { {kWave, 6}, {kPulseWidth, 40}, {kPwmDepth, 40}, {kPwmRate, 0.6f}, {kArpMode, 1},
                                   {kArpSpeed, 0}, {kArpChord, 5}, {kArpOctaves, 1}, {kDecay, 10}, {kSustain, 0},
                                   {kRelease, 3}, {kFilterMode, 0}, {kWidth, 30} });
        // 2.4.2 (preset file since 2.3): Tri+Pulse with a fast vibrato and a little glide, an octave up (jungle / commando shooters)
        preset("Jungle Lead",    { {kPulseWidth, 50}, {kPwmDepth, 0}, {kPwmRate, 4}, {kVibDepth, 45}, {kVibRate, 8},
                                   {kVibDelay, 80}, {kDecay, 7}, {kSustain, 13}, {kRelease, 6}, {kFilterMode, 0},
                                   {kWave, 5}, {kGlide, 25}, {kCoarse, 12} });
        // 2.4.2 (preset file since 2.3): ring-modulated triangle a fifth apart, slight glide
        preset("Ring Lead",      { {kWave, 0}, {kRing, 1}, {kModTune, 7}, {kDecay, 10}, {kSustain, 10},
                                   {kRelease, 5}, {kVibDepth, 20}, {kFilterMode, 0}, {kGlide, 30} });
        // 2.4.2 (preset file since 2.3): pulse through a soft low-pass with a 3/16 ping-pong echo
        preset("Echo Lead",      { {kPulseWidth, 45}, {kPwmDepth, 20}, {kPwmRate, 1.5f}, {kEchoTime, 2},
                                   {kEchoFbk, 45}, {kEchoMix, 40}, {kEchoPong, 60}, {kDecay, 9}, {kSustain, 9},
                                   {kRelease, 5}, {kFilterMode, 1}, {kCutoff, 3500}, {kResonance, 20},
                                   {kVibDepth, 15} });
        // 2.4.2 (preset file since 2.3): saw through a resonant band-pass that opens on every note (space shooters)
        preset("Wah Lead",       { {kWave, 1}, {kFilterMode, 2}, {kCutoff, 600}, {kResonance, 80}, {kFltEnv, 70},
                                   {kKeyTrack, 60}, {kDecay, 9}, {kSustain, 6}, {kRelease, 5}, {kChip, 0},
                                   {kVibDepth, 12} });
        // 2.4.2 (preset file since 2.3): hard-sync saw, glide, late vibrato, resonant low-pass (big action platformers)
        preset("Hero Sync Lead", { {kWave, 1}, {kSync, 1}, {kModTune, 30}, {kGlide, 70}, {kVibDepth, 35},
                                   {kVibRate, 5.5f}, {kVibDelay, 200}, {kDecay, 9}, {kSustain, 12}, {kRelease, 6},
                                   {kFilterMode, 1}, {kCutoff, 2500}, {kResonance, 50}, {kEchoTime, 2},
                                   {kEchoMix, 20}, {kFltEnv, 60} });

        // ==== Bass ====
        preset("Pulse Bass",     { {kPulseWidth, 30}, {kCoarse, -12}, {kDecay, 6}, {kSustain, 5}, {kRelease, 3},
                                   {kCutoff, 500}, {kResonance, 55}, {kFltEnv, 60}, {kKeyTrack, 30} });
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        preset("Bouncy Bass",    { {kWave, 6}, {kCoarse, -12}, {kPulseWidth, 40}, {kDecay, 4}, {kSustain, 0},
                                   {kRelease, 2}, {kCutoff, 400}, {kResonance, 75}, {kFltEnv, 85}, {kKeyTrack, 40},
                                   {kGlide, 40} });
        preset("Shadow Bass",    { {kWave, 1}, {kCoarse, -12}, {kDecay, 7}, {kSustain, 3}, {kRelease, 4},
                                   {kCutoff, 350}, {kResonance, 75}, {kFltEnv, 70}, {kKeyTrack, 30}, {kChip, 0} });
        preset("Clean 8580 Bass",{ {kWave, 1}, {kCoarse, -12}, {kChip, 1}, {kCutoff, 700}, {kResonance, 35},
                                   {kFltEnv, 45}, {kKeyTrack, 40}, {kDecay, 7}, {kSustain, 6}, {kRelease, 3} });
        preset("Octave Bass",    { {kPulseWidth, 35}, {kCoarse, -12}, {kArpMode, 1}, {kArpSpeed, 1}, {kArpChord, 5},
                                   {kArpOctaves, 1}, {kDecay, 0}, {kSustain, 15}, {kRelease, 3}, {kCutoff, 1200},
                                   {kResonance, 40}, {kKeyTrack, 30} });
        // [Chip demo (1.8): Chip Char 100 %; switch Chip 6581 / 8580 to hear the difference]
        preset("6581 Reso Bass", { {kWave, 1}, {kFilterMode, 1}, {kChip, 0}, {kChipChar, 100}, {kCutoff, 250},
                                   {kResonance, 85}, {kFltEnv, 55}, {kDecay, 7}, {kSustain, 3}, {kRelease, 4} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Bass: 26 % pulse, same resonant low-pass, closing slowly with the envelope.
        preset("Gem Bass",       { {kWave, 2}, {kPulseWidth, 26}, {kPwmDepth, 10}, {kPwmRate, 0.5f}, {kDecay, 9},
                                   {kSustain, 9}, {kRelease, 9}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 350},
                                   {kResonance, 80}, {kFltEnv, 50}, {kKeyTrack, 40}, {kWidth, 0} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Bass 2: unfiltered thin pulse (19 %) that decays to half; pair it with the
        // "Click" (G#) of Gem Kit on the same beat for the clicky attack.
        preset("Gem Bass 2",     { {kWave, 2}, {kPulseWidth, 19}, {kPwmDepth, 6}, {kPwmRate, 0.4f}, {kDecay, 9},
                                   {kSustain, 5}, {kRelease, 8}, {kFilterMode, 0}, {kWidth, 0} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // Bass: half-wide pulse that holds until the next 1/16 (octave-jumping bass lines).
        // 1.6.2: harder - the width buzzes as fast as PWM Rate goes (10 Hz; the 20 written here until 2.4.1
        // was always clamped to 10), louder.
        // 2.5.1: volume 2 -> -7 dB, level with the other set basses
        preset("Racer Bass",     { {kVolume, -7}, {kWave, 2}, {kPulseWidth, 46}, {kPwmDepth, 10}, {kPwmRate, 10},
                                   {kDecay, 15}, {kSustain, 0}, {kRelease, 2}, {kFilterMode, 0}, {kWidth, 0} });
        // [Halfpipe set (1.7): measured from a 1987 PAL skate-game loading tune]
        // Bass: 75 % pulse, width creeping up while the note holds; decay 10 into sustain 13.
        preset("Halfpipe Bass",  { {kVolume, -5}, {kWave, 2}, {kPulseWidth, 75}, {kPwmDepth, 6}, {kPwmRate, 2.5f},
                                   {kDecay, 10}, {kSustain, 13}, {kRelease, 8}, {kFilterMode, 0}, {kWidth, 0} });
        // [Rock set (2.3): measured from a 1989 PAL rock tune (125 BPM)]
        // Bass: thin pulse (9 %) that widens while it holds, through the 6581 low-pass at full
        // resonance; the filter snaps shut on every 1/16.
        preset("Rock Bass",      { {kWave, 2}, {kPulseWidth, 30}, {kPwmDepth, 45}, {kPwmRate, 1.2f}, {kDecay, 5},
                                   {kSustain, 9}, {kRelease, 2}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 300},
                                   {kResonance, 85}, {kFltEnv, 75}, {kKeyTrack, 40}, {kWidth, 0} });
        // [Rock set (2.3): second tune of the same game (93.75 BPM)]
        // Pulse Bass: long low notes, width creeping from 23 to 46 %, through the resonant low-pass,
        // decay 10 to zero (no sustain, unlike Rock Bass).
        preset("Rock Pulse Bass",{ {kWave, 2}, {kPulseWidth, 35}, {kPwmDepth, 25}, {kPwmRate, 0.7f}, {kDecay, 10},
                                   {kSustain, 0}, {kRelease, 3}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 600},
                                   {kResonance, 80}, {kFltEnv, 30}, {kKeyTrack, 40}, {kWidth, 0} });
        // 2.4.2 (preset file since 2.3): short thin pulse bass an octave down, fast PWM buzz
        preset("March Bass",     { {kPulseWidth, 20}, {kCoarse, -12}, {kDecay, 6}, {kSustain, 0}, {kRelease, 1},
                                   {kFilterMode, 0}, {kPwmDepth, 10}, {kPwmRate, 8} });
        // 2.4.2 (preset file since 2.3): saw an octave down, fully resonant 6581 low-pass falling slowly, with glide
        preset("Reso Sweep Bass",{ {kWave, 1}, {kCoarse, -12}, {kFilterMode, 1}, {kCutoff, 120}, {kResonance, 95},
                                   {kFltEnv, 100}, {kDecay, 10}, {kSustain, 0}, {kRelease, 3}, {kChip, 0},
                                   {kChipChar, 60}, {kGlide, 80} });
        // 2.4.2 (preset file since 2.3): Saw+Pulse an octave down through the 6581 low-pass, a little crushed
        preset("Heavy Bass",     { {kWave, 6}, {kCoarse, -12}, {kFilterMode, 1}, {kCutoff, 700}, {kResonance, 70},
                                   {kFltEnv, 50}, {kChip, 0}, {kChipChar, 80}, {kDecay, 7}, {kSustain, 8},
                                   {kRelease, 3}, {kCrush, 15} });

        // ==== Arps & Chords ====
        preset("Arp Chord",      { {kArpMode, 1}, {kArpSpeed, 0}, {kArpChord, 1}, {kPwmDepth, 25}, {kPwmRate, 0.8f},
                                   {kDecay, 0}, {kSustain, 15}, {kRelease, 4}, {kCutoff, 5000} });
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        preset("Bubble Arp",     { {kArpMode, 1}, {kArpSpeed, 0}, {kArpChord, 2}, {kArpOctaves, 0},
                                   {kPulseWidth, 35}, {kPwmDepth, 20}, {kPwmRate, 1.5f}, {kDecay, 0}, {kSustain, 15},
                                   {kRelease, 3}, {kFilterMode, 0}, {kWave, 0}, {kChip, 1} });
        preset("Power Arp",      { {kWave, 1}, {kArpMode, 1}, {kArpSpeed, 0}, {kArpChord, 6}, {kArpOctaves, 2},
                                   {kDecay, 0}, {kSustain, 15}, {kRelease, 4}, {kCutoff, 3500}, {kResonance, 45},
                                   {kChip, 0}, {kCrush, 10} });
        // Tri+Pulse through a nearly self-oscillating high-pass, crushed, with a tempo echo.
        preset("Chord goodness", { {kVolume, -4.06f}, {kWave, 5}, {kPulseWidth, 33.92f}, {kPwmDepth, 18.75f},
                                   {kPwmRate, 3.32f}, {kCoarse, -8}, {kFine, 35.16f}, {kBendRange, 5}, {kDecay, 11},
                                   {kSustain, 9}, {kRelease, 11}, {kCutoff, 144.12f}, {kResonance, 94.84f},
                                   {kFilterMode, 3}, {kFltEnv, 45.31f}, {kKeyTrack, 35.16f}, {kVibRate, 0.5f},
                                   {kVibDelay, 0}, {kCrush, 35.16f}, {kGate, 30.98f}, {kEchoTime, 0},
                                   {kEchoFbk, 28.83f}, {kEchoMix, 51.56f} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Arp: hold a chord; one note every 1/60 s, downwards, thin pulse that widens and
        // narrows slowly; it fades out over about 1.5 s while you hold the chord.
        // 2.5.1: was Gem Arp (Held: one key played one note); now every key is a Maj7 chord
        preset("Gem Chord",      { {kWave, 2}, {kPulseWidth, 10}, {kPwmDepth, 16}, {kPwmRate, 0.8f}, {kArpMode, 2},
                                   {kArpSpeed, 6}, {kArpChord, 4}, {kArpOctaves, 1}, {kDecay, 11}, {kSustain, 0},
                                   {kRelease, 6}, {kFilterMode, 0} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        // Arp: hold two or three notes; one note every 1/60 s, thin pulse, slow fade.
        preset("Racer Arp",      { {kWave, 2}, {kPulseWidth, 10}, {kPwmDepth, 6}, {kPwmRate, 3}, {kArpMode, 1},
                                   {kArpSpeed, 0}, {kArpChord, 0}, {kArpOctaves, 2}, {kDecay, 12}, {kSustain, 0},
                                   {kRelease, 3}, {kFilterMode, 0}, {kVelocity, 100} });
        // [Rock set (2.3): measured from a 1989 PAL rock tune (125 BPM)]
        // Arp: hold two or three notes; a new note every 2 frames, pulse width running wide up and
        // down; a light 6581 low-pass keeps it apart from the Gem / Racer arps.
        preset("Rock Arp",       { {kWave, 2}, {kPulseWidth, 45}, {kPwmDepth, 90}, {kPwmRate, 0.7f}, {kArpMode, 1},
                                   {kArpSpeed, 1}, {kArpChord, 0}, {kArpOctaves, 1}, {kDecay, 5}, {kSustain, 5},
                                   {kRelease, 2}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 2500}, {kResonance, 50} });
        // 2.4.2 (preset file since 2.3): Min7 arpeggio up and down at 1 frame, long ping-pong echo
        preset("Star Arp",       { {kArpMode, 3}, {kArpSpeed, 0}, {kArpChord, 3}, {kArpOctaves, 1},
                                   {kPulseWidth, 20}, {kDecay, 0}, {kSustain, 15}, {kRelease, 4}, {kFilterMode, 0},
                                   {kEchoTime, 3}, {kEchoMix, 55}, {kEchoFbk, 35}, {kVolume, -10} });
        // 2.4.2 (preset file since 2.3): power-chord arpeggio at 1 frame, saw, crushed
        preset("Power Chord",    { {kWave, 1}, {kArpMode, 1}, {kArpSpeed, 0}, {kArpChord, 6}, {kArpOctaves, 1},
                                   {kCrush, 40}, {kDecimate, 20}, {kFilterMode, 1}, {kCutoff, 2500},
                                   {kResonance, 40}, {kDecay, 10}, {kSustain, 6}, {kRelease, 3}, {kCoarse, -12} });

        // ==== Pads & Keys ====
        preset("Chip Pad",       { {kWave, 4}, {kVoiceMode, 1}, {kAttack, 9}, {kDecay, 10}, {kSustain, 12},
                                   {kRelease, 11}, {kCutoff, 2000}, {kResonance, 20}, {kChip, 1}, {kPwmDepth, 30},
                                   {kVibDepth, 12}, {kWidth, 85} });
        preset("Ninja Strings",  { {kWave, 1}, {kVoiceMode, 1}, {kAttack, 6}, {kDecay, 9}, {kSustain, 12},
                                   {kRelease, 9}, {kCutoff, 1800}, {kResonance, 50}, {kVibDepth, 10},
                                   {kVibDelay, 400}, {kWidth, 80}, {kChip, 0} });
        // 2.4.2: the values of its 2.3 preset file (reworked to stand apart from a similar sound)
        preset("Lo-Fi Pad",      { {kWave, 4}, {kVoiceMode, 1}, {kAttack, 10}, {kDecay, 10}, {kSustain, 12},
                                   {kRelease, 11}, {kCutoff, 500}, {kResonance, 60}, {kChip, 1}, {kCrush, 75},
                                   {kDecimate, 70}, {kVibDepth, 25}, {kWidth, 100}, {kVibRate, 0.8f}, {kVibDelay, 0},
                                   {kFilterMode, 3} });
        // [Chip demo (1.8): Chip Char 100 %; switch Chip 6581 / 8580 to hear the difference]
        preset("8580 Tri Organ", { {kWave, 4}, {kFilterMode, 0}, {kChip, 1}, {kChipChar, 100}, {kVoiceMode, 1},
                                   {kDecay, 0}, {kSustain, 15}, {kRelease, 6}, {kVibDepth, 8}, {kWidth, 70},
                                   {kVolume, -12} });
        // [Rock set (2.3): measured from a 1989 PAL rock tune (125 BPM)]
        // Keys: narrow pulse (18 -> 32 %) whose low-pass slowly opens while the note fades to a third.
        preset("Rock Keys",      { {kWave, 2}, {kPulseWidth, 26}, {kPwmDepth, 15}, {kPwmRate, 1.5f}, {kDecay, 8},
                                   {kSustain, 4}, {kRelease, 4}, {kFilterMode, 1}, {kChip, 0}, {kCutoff, 2600},
                                   {kResonance, 70}, {kFltEnv, -25}, {kKeyTrack, 50}, {kVoiceMode, 1},
                                   {kWidth, 60} });
        // 2.4.2 (preset file since 2.3): Tri+Saw on the 8580 through a band-pass, slow attack, long echo, wide
        preset("Nebula Pad",     { {kWave, 4}, {kChip, 1}, {kAttack, 12}, {kDecay, 11}, {kSustain, 12},
                                   {kRelease, 12}, {kVoiceMode, 1}, {kPwmDepth, 40}, {kFilterMode, 2},
                                   {kCutoff, 1500}, {kResonance, 50}, {kVibDepth, 15}, {kVibRate, 0.7f},
                                   {kEchoTime, 4}, {kEchoMix, 35}, {kEchoFbk, 50}, {kWidth, 100}, {kVolume, 0} });
        // 2.4.2 (preset file since 2.3): needle pulse through a band-pass with an envelope sweep and glide, poly
        preset("Fanfare Brass",  { {kWave, 2}, {kAttack, 1}, {kDecay, 5}, {kSustain, 6}, {kRelease, 3},
                                   {kFilterMode, 2}, {kCutoff, 1200}, {kResonance, 60}, {kFltEnv, 60},
                                   {kVoiceMode, 1}, {kVibDepth, 0}, {kVibDelay, 300}, {kWidth, 70},
                                   {kPulseWidth, 12}, {kGlide, 40} });

        // ==== Plucks, Hits & Guitars ====
        preset("Ring Bell",      { {kWave, 0}, {kRing, 1}, {kModTune, 7.2f}, {kDecay, 10}, {kSustain, 0},
                                   {kRelease, 10}, {kFilterMode, 0}, {kVoiceMode, 1}, {kWidth, 70} });
        preset("Coin Bell",      { {kWave, 0}, {kRing, 1}, {kModTune, 19}, {kCoarse, 12}, {kDecay, 7}, {kSustain, 0},
                                   {kRelease, 7}, {kFilterMode, 0}, {kVoiceMode, 1} });
        // 2.4.2 (preset file since 2.3): ring-modulated triangle bell, poly, long ping-pong echo
        preset("Echo Bell",      { {kWave, 0}, {kRing, 1}, {kModTune, 24.5f}, {kDecay, 10}, {kSustain, 0},
                                   {kRelease, 10}, {kVoiceMode, 1}, {kEchoTime, 3}, {kEchoFbk, 55}, {kEchoMix, 45},
                                   {kEchoPong, 80}, {kFilterMode, 0}, {kVolume, -9} });
        // [Chip demo (1.8): Chip Char 100 %; switch Chip 6581 / 8580 to hear the difference]
        preset("6581 Grit Pluck",{ {kWave, 0}, {kFilterMode, 0}, {kChip, 0}, {kChipChar, 100}, {kVoiceMode, 1},
                                   {kDecay, 5}, {kSustain, 6}, {kRelease, 3}, {kWidth, 60} });
        // [Halfpipe set (1.7): measured from a 1987 PAL skate-game loading tune]
        // Pluck: the running 1/16 chord line - thin pulse whose width sweeps on every note.
        preset("Halfpipe Pluck", { {kVolume, -6}, {kWave, 2}, {kPulseWidth, 13}, {kPwmDepth, 40}, {kPwmRate, 10},
                                   {kDecay, 8}, {kSustain, 13}, {kRelease, 9}, {kFilterMode, 0}, {kWidth, 35} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Stab: short chord dabs, pulse width sweeping down, poly.
        // 2.5.1: was Gem Stab (a stab is a short, struck chord)
        preset("Gem Hit",        { {kWave, 2}, {kPulseWidth, 45}, {kPwmDepth, 30}, {kPwmRate, 1.5f}, {kDecay, 6},
                                   {kSustain, 6}, {kRelease, 10}, {kFilterMode, 0}, {kVoiceMode, 1}, {kWidth, 60} });
        // [Rock set (2.3): measured from a 1989 PAL rock tune (125 BPM)]
        // Stab: square-wave dabs that die within a 1/16 (decay 7 to zero).
        // 2.5.1: was Rock Stab
        preset("Rock Hit",       { {kWave, 2}, {kPulseWidth, 50}, {kPwmDepth, 0}, {kDecay, 7}, {kSustain, 0},
                                   {kRelease, 2}, {kFilterMode, 0}, {kVoiceMode, 1}, {kWidth, 50} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // Guitar (1.6.3): the tune's sampled power-chord "chug", as tuned by ear on the MPC
        // (from the user's 'Racer Guitar.xpl'): synced saw, heavily crushed and decimated.
        // 2.4.10: volume 6 -> -12 dB (it clipped and was far louder than the rest of its folder)
        preset("Racer Guitar",   { {kVolume, -12},{kWave, 1}, {kPulseWidth, 50}, {kPwmDepth, 69.4f},
                                   {kPwmRate, 0.45f}, {kCoarse, 8}, {kFine, 11.7f}, {kBendRange, 9},
                                   {kModTune, 0.72f}, {kSync, 1}, {kAttack, 2}, {kDecay, 0}, {kSustain, 15},
                                   {kRelease, 3}, {kFilterMode, 3}, {kCutoff, 32.9f}, {kResonance, 53.1f},
                                   {kChip, 0}, {kFltEnv, -42.2f}, {kKeyTrack, 100}, {kVibRate, 5.5f},
                                   {kVibDelay, 250}, {kCrush, 83.6f}, {kDecimate, 90.5f}, {kWidth, 100},
                                   {kVelocity, 56.25f} });
        // [Halfpipe set (1.7): measured from a 1987 PAL skate-game loading tune]
        // Guitar (1.7.1): the tune's sampled power chords - play root, fifth and octave together.
        // As tuned by ear on the MPC (the user's "Halfpipe Guitar.xpl"): saw+pulse, short hard
        // envelope, resonant 1.1 kHz high-pass, heavy crush and a 3/16 echo.
        // 2.4.10: volume 2.33 -> -1.7 dB
        preset("Halfpipe Guitar",{ {kVolume, -1.7f},{kWave, 6}, {kPulseWidth, 58.42f}, {kPwmDepth, 76.56f},
                                   {kPwmRate, 0.213f}, {kFine, 7.81f}, {kModTune, 12.91f}, {kAttack, 0}, {kDecay, 2},
                                   {kSustain, 5}, {kRelease, 0}, {kFilterMode, 3}, {kCutoff, 1102.6f},
                                   {kResonance, 68.75f}, {kChip, 0}, {kFltEnv, -20.31f}, {kKeyTrack, 84.38f},
                                   {kVibDepth, 5.47f}, {kVibRate, 0.589f}, {kVibDelay, 0}, {kArpOctaves, 3},
                                   {kCrush, 91.41f}, {kDecimate, 49.09f}, {kWidth, 100}, {kVelocity, 100},
                                   {kGate, 43.32f}, {kEchoTime, 3}, {kEchoFbk, 28.13f}, {kEchoMix, 32.81f} });

        // ==== FX ====
        // 1.3.4: gnarly engine drone: Saw+Pulse two octaves down, detuned hard sync for the
        // growl, fast vibrato as engine flutter, resonant dirty 6581 filter, crushed.
        // Higher keys = higher revs; pitch bend (12 st) revs the engine up.
        preset("Engine Drone",   { {kWave, 6}, {kPulseWidth, 30}, {kPwmDepth, 60}, {kPwmRate, 10}, {kCoarse, -24},
                                   {kSync, 1}, {kModTune, 7.3f}, {kVibDepth, 40}, {kVibRate, 12}, {kVibDelay, 0},
                                   {kAttack, 0}, {kDecay, 8}, {kSustain, 15}, {kRelease, 3}, {kFilterMode, 1},
                                   {kCutoff, 900}, {kResonance, 70}, {kChip, 0}, {kFltEnv, 20}, {kKeyTrack, 60},
                                   {kCrush, 30}, {kDecimate, 20}, {kBendRange, 12}, {kWidth, 0} });
        preset("Laser Zap",      { {kWave, 1}, {kFilterMode, 2}, {kCutoff, 400}, {kResonance, 85}, {kFltEnv, 90},
                                   {kKeyTrack, 30}, {kDecay, 5}, {kSustain, 0}, {kRelease, 5} });
        preset("Explosion",      { {kWave, 3}, {kCoarse, -12}, {kCutoff, 300}, {kResonance, 40}, {kFltEnv, 70},
                                   {kKeyTrack, 50}, {kChip, 0}, {kDecay, 11}, {kSustain, 0}, {kRelease, 11},
                                   {kVoiceMode, 1} });
        // 2.4.2 (preset file since 2.3): short band-passed noise burst, an octave up
        preset("Gunfire",        { {kWave, 3}, {kDecay, 4}, {kSustain, 0}, {kRelease, 3}, {kFilterMode, 2},
                                   {kCutoff, 2500}, {kResonance, 60}, {kFltEnv, -40}, {kCoarse, 12}, {kVoiceMode, 1},
                                   {kVolume, 0} });
        // 2.4.2 (preset file since 2.3): noise through a resonant high-pass, slow rise
        preset("Warp Riser",     { {kWave, 3}, {kFilterMode, 3}, {kCutoff, 300}, {kResonance, 80}, {kFltEnv, 90},
                                   {kAttack, 13}, {kDecay, 0}, {kSustain, 15}, {kRelease, 9}, {kVoiceMode, 1} });

        // ==== Kits ====
        // 2.4.2: Kit Type "All": every drum sound of the plugin, one kit per octave (see chip_drums.h)
        preset("Full Kit",       { {kDrumKit, 1}, {kKitType, 9}, {kVoiceMode, 1}, {kFilterMode, 0}, {kKeyTrack, 0},
                                   {kVelocity, 70}, {kWidth, 35} });
        preset("Chip Drum Kit",  { {kDrumKit, 1}, {kVoiceMode, 1}, {kFilterMode, 0}, {kKeyTrack, 0}, {kVelocity, 70},
                                   {kWidth, 30} });
        preset("Electro Kit",    { {kDrumKit, 1}, {kKitType, 2}, {kVoiceMode, 1}, {kFilterMode, 1}, {kCutoff, 9000},
                                   {kResonance, 20}, {kKeyTrack, 0}, {kChip, 1}, {kVelocity, 60}, {kWidth, 30} });
        preset("Arcade Kit",     { {kDrumKit, 1}, {kKitType, 3}, {kVoiceMode, 1}, {kFilterMode, 0}, {kKeyTrack, 0},
                                   {kCrush, 10}, {kVelocity, 50}, {kWidth, 45} });
        preset("Crushed Kit",    { {kDrumKit, 1}, {kVoiceMode, 1}, {kCutoff, 6000}, {kResonance, 30}, {kKeyTrack, 0},
                                   {kCrush, 55}, {kDecimate, 40}, {kDrumDecay, 1}, {kChip, 0}, {kVelocity, 60},
                                   {kWidth, 25}, {kVolume, -8} });
        // 1.3.4: game sounds on every key (Kit Type "Game FX"), replaces the single Noise Drum
        preset("Game FX Kit",    { {kDrumKit, 1}, {kKitType, 4}, {kVoiceMode, 1}, {kFilterMode, 0}, {kKeyTrack, 0},
                                   {kVelocity, 50}, {kWidth, 50} });
        // [Gem set (1.4): measured from a late-80s game tune]
        // Kit: Kit Type "Gem" (C kick, D snare, F# hat, G# bass click ...).
        preset("Gem Kit",        { {kDrumKit, 1}, {kKitType, 5}, {kVoiceMode, 1}, {kFilterMode, 0}, {kKeyTrack, 0},
                                   {kVelocity, 40}, {kWidth, 40} });
        // [Racer set (1.6): measured from a late-80s racing-game tune (NTSC, no filter)]
        // Kit (1.6.2): Kit Type "Racer" - imitations of the tune's loud 4-bit sampled drums
        // (kick and tom in several pitches, snare, "tsch") plus the SID noise flutter hat/roll.
        // 2.5.1: volume 6 -> -2 dB, closer to the other kits
        preset("Racer Kit",      { {kVolume, -2}, {kDrumKit, 1}, {kKitType, 6}, {kDrumTune, 0}, {kVoiceMode, 1},
                                   {kFilterMode, 0}, {kKeyTrack, 0}, {kVelocity, 40}, {kWidth, 30}, {kCrush, 60},
                                   {kDecimate, 40} });   // sample-like grit (turn Bit Crush / Decimate to taste)
        // [Halfpipe set (1.7): measured from a 1987 PAL skate-game loading tune]
        // Kit: Kit Type "Halfpipe" - C kick and D snare exactly as the tune's step tables.
        preset("Halfpipe Kit",   { {kVolume, 0}, {kDrumKit, 1}, {kKitType, 7}, {kDrumTune, 0}, {kVoiceMode, 1},
                                   {kFilterMode, 0}, {kKeyTrack, 0}, {kVelocity, 40}, {kWidth, 20} });
        // [Rock set (2.3): measured from a 1989 PAL rock tune (125 BPM)]
        // Kit: Kit Type "Rock" (C kick, D snare, F# click ...), through the nearly closed, fully
        // resonant 6581 low-pass the tune runs its drum/bass voice through.
        preset("Rock Kit",       { {kDrumKit, 1}, {kKitType, 8}, {kDrumTune, 0}, {kVoiceMode, 1}, {kFilterMode, 1},
                                   {kChip, 0}, {kCutoff, 800}, {kResonance, 90}, {kKeyTrack, 0}, {kVelocity, 40},
                                   {kWidth, 20} });
        // 2.4.2 (preset file since 2.3): Full kit tuned up, shorter, through a resonant high-pass, a little crushed
        preset("Field Kit",      { {kDrumKit, 1}, {kKitType, 1}, {kVoiceMode, 1}, {kFilterMode, 3}, {kKeyTrack, 0},
                                   {kVelocity, 70}, {kWidth, 35}, {kDrumTune, 2}, {kDrumDecay, -2}, {kCutoff, 180},
                                   {kResonance, 40}, {kCrush, 25} });
        // 2.4.2 (preset file since 2.3): Electro kit tuned down with a ping-pong echo
        preset("Space Kit",      { {kDrumKit, 1}, {kKitType, 2}, {kVoiceMode, 1}, {kFilterMode, 1}, {kCutoff, 9000},
                                   {kResonance, 20}, {kKeyTrack, 0}, {kChip, 1}, {kVelocity, 60}, {kWidth, 30},
                                   {kEchoTime, 1}, {kEchoMix, 30}, {kEchoFbk, 40}, {kEchoPong, 70},
                                   {kDrumTune, -3} });
        // 2.4.2 (preset file since 2.3): Racer kit with less grit, tuned down, through a low-pass
        preset("Hero Kit",       { {kVolume, -6}, {kDrumKit, 1}, {kKitType, 6}, {kDrumTune, -2}, {kVoiceMode, 1},
                                   {kFilterMode, 1}, {kKeyTrack, 0}, {kVelocity, 40}, {kWidth, 30}, {kCrush, 20},
                                   {kDecimate, 10}, {kCutoff, 5000}, {kResonance, 30} });

        files_.start(&pattern_, &bank_, &digis_);   // 2.1: finds the pattern files, then waits for LOAD / SAVE
        sid_.start();                               // 2.10: looks for SID files, then waits for CONVERT
        sidPlay_.start(&sid_);                      // 2.10: PLAY on the SID page
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sr_ = (float)sampleRate;
        sidPlay_.stop();
        sidPlay_.setSampleRate(sampleRate);
        for (int i = 0; i < 16; ++i)
            rateStep_[i] = 256.0f / (kAttackMs[i] * 0.001f * sr_);
        dcCoef_ = 1.0f - 2.0f * mpc::dsp::kPi * 10.0f / sr_;
        plopA_  = std::exp(-2.0f * mpc::dsp::kPi * 40.0f / sr_);   // 1.8.1 plop high-pass
        for (Voice& v : voices_) v.filter.setSampleRate(sampleRate);
        echoLen_ = (int)(kEchoMaxSeconds * sr_) + 4;
        echoL_.assign((size_t)echoLen_, 0.0f);
        echoR_.assign((size_t)echoLen_, 0.0f);
        reset();
    }

    void reset() override
    {
        // 2.8: the mixer belongs to the song: presets and programs (a state without tracker data) leave it alone
        const bool mixLoaded = mixFromState_.exchange(false, std::memory_order_acq_rel);
        for (int k = 0; k < trk::kCols; ++k)
        {
            if (!mixLoaded) setShown(mix0_ + k, mixKeep_[k]);
            mixKeep_[k] = getInt(mix0_ + k);
            colGain_[k] = (float)mixKeep_[k] * 0.01f;
        }
        // 2.8.1: so does the Tracker switch: a preset must not silence the song (nor start it)
        if (!trkStagePending_.load(std::memory_order_acquire) && rast(kTrkOn, 2) != trkKeep_) setShown(kTrkOn, trkKeep_ != 0 ? kRastSteps - 1 : 0);
        trkKeep_ = rast(kTrkOn, 2);
        // 2.8.3: and the chosen pattern file (a project with tracker data names its own, see trkFileSync)
        if (!trkStagePending_.load(std::memory_order_acquire) && uiFile_ >= 0 && getInt(kTrkFile) != uiFile_) setShown(kTrkFile, uiFile_);
        for (Voice& v : voices_)
        {
            v.gate = false; v.mixCol = -1; v.env = ChipEnvelope(); v.envLevel = 0.0f; v.drum = -1;
            v.acc = v.modAcc = 0; v.lfsr = 0x7FFFF8;
            v.filter.reset();
            v.trk = false; v.trkWave = 0; v.trkPitch = 0.0f; v.trkPw = -1;
            v.ins = 0; v.insStep = -1;
        }
        // 2.0 tracker: a loaded pattern comes in here (loadExtraState stages it on the UI thread);
        // the cursor and the editing knobs are taken over from the loaded parameters
        if (trkStagePending_.exchange(false, std::memory_order_acq_rel)) 
        {
            pattern_.loadSong(trkStage_);   // 2.4: all patterns
            songTempo_.store(trkStageTempo_, std::memory_order_relaxed);   // 2.7
            clearUndo();                    // 2.9: the old steps belong to another song
        }
        undoBase_ = true;                   // 2.9: loaded "Tap Undo" / "Tap Rec" values are no presses
        if (insStagePending_.exchange(false, std::memory_order_acq_rel)) bank_.loadRaw(insStage_);   // 2.2
        if (fileStagePending_.exchange(false, std::memory_order_acq_rel))   // 2.8.3: find the saved file again
        {
            std::memcpy(fileWant_, fileStage_, sizeof(fileWant_));
            fileWantLeft_ = (int)(kFileWaitSeconds * sr_);
        }
        hasMusic_ = !pattern_.blank(); blankRun_ = 0;   // 2.8.1
        insResync_ = true;
        testLeft_ = 0; testLight_ = 0;
        trkStopRuntime();
        digi_.reset();
        trkResync_ = true;
        togBaseline_ = true;   // 2.1.3: values loaded with a project / program are no presses
        insTogBaseline_ = true;
        fileBaseline_ = true;  //        and a loaded "Pat File" keeps the loaded "File Msg"
        fileDelBase_ = true;   // 2.9
        sidBase_ = true;       // 2.10: the SID page stays as it is
        trkMidiMoved_ = false;
        numHeld_ = 0; orderCounter_ = 0;
        arpPos_ = 0; arpCounter_ = 0; arpRandom_ = 12345u;
        pwmPhase_ = vibPhase_ = 0.0f;
        bend_ = 0.0f; modWheel_ = 0.0f;
        mpeIn_.reset();
        // 2.4: reset() also follows a project or preset load: its MPE On is the new starting point,
        // so loading never changes the Param Locks it was saved with (only a real switch does)
        if (mpeOnPrev_ != -1) mpeOnPrev_ = -2;
        for (float& p : polyAt_) p = 0.0f;
        dcX_[0] = dcX_[1] = dcY_[0] = dcY_[1] = 0.0f;
        holdL_ = holdR_ = 0.0f; holdCount_ = 0;
        controlTick_ = 0;
        gain_ = mpc::dsp::dbToGain(get(kVolume));
        for (int ch = 0; ch < 2; ++ch) { meterPeak_[ch] = 0.0f; meterHoldPos_[ch] = 0.0f; meterHoldLeft_[ch] = 0.0f; }
        // reset() also runs after a project/preset load: wait a quarter second
        // before the first meter update so freshly loaded values are not
        // overwritten at once (the meter parameters are display-only).
        meterCountdown_ = (int)(0.25f * sr_);
        dispPos_ = kDispItems;                                   // nothing to send until the first tick ...
        sidPos_ = kNumUiCh;
        for (int16_t& s : sidShown_) s = -1;
        for (int16_t& s : dispSent_) s = -1;                     // ... which then checks every value
        scopeSkip_ = kScopeEvery - 1;                            // the first tick draws the scope
        tellSwitches_ = true;                                    // ... and names the switches to the host
        std::fill(echoL_.begin(), echoL_.end(), 0.0f);
        std::fill(echoR_.begin(), echoR_.end(), 0.0f);
        echoPos_ = 0; echoDelay_ = -1.0f; echoLpL_ = echoLpR_ = 0.0f;
        rhPos_ = 0.0; rhStep_ = -1; rhOpen_ = true; lastNote_ = -1.0f;
        rhRandom_ = 0x2545F491u; rhRandomBits_ = 0xFFFF;
    }

    // 2.0 tracker pattern: saved with the project (and with presets saved on the MPC)
    // 2.2: followed by the instruments ("WINS" block, instrument.h)
    // 2.3: with an empty pattern and the factory instruments nothing is written. The framework then
    // never calls loadExtraState for that state, so loading a preset file (made from a fresh
    // instance) changes the sound only and leaves the player's tracker pattern and instruments alone.
    // 2.3: MPE monitor, ~25 times a second. The values stay while keys are held and for 1.5 s
    // after the last key is released and nothing new arrives, then the display clears.
    void mpeMonTick(float dt)
    {
        if (monChIdx_ < 0) return;
        if (numHeld_ == 0) monIdle_ += dt;
        if (monIdle_ > 1.5f) { monCh_ = 0; monPress_ = 0.0f; monSlide_ = -1.0f; }
        const int ch = mpc::clamp(monCh_, 0, 16);
        const int pr = (int)(mpc::clamp(monPress_, 0.0f, 1.0f) * 16.0f + 0.5f);
        const int sl = monSlide_ < 0.0f ? 0 : 1 + (int)(mpc::clamp(monSlide_, 0.0f, 1.0f) * 15.0f + 0.5f);
        if (getInt(monChIdx_) != ch)    { set(monChIdx_, (float)ch);    notifyHostParameterChanged(monChIdx_); }
        if (getInt(monPressIdx_) != pr) { set(monPressIdx_, (float)pr); notifyHostParameterChanged(monPressIdx_); }
        if (getInt(monSlideIdx_) != sl) { set(monSlideIdx_, (float)sl); notifyHostParameterChanged(monSlideIdx_); }
    }

    void saveExtraState(std::vector<uint8_t>& out) override
    {
        if (pattern_.blank() && bank_.isFactory())
        {   // 2.8: nothing in the tracker, but the mixer is set: only a mark that its values are to be loaded
            for (int k = 0; k < trk::kCols; ++k)
                if (getInt(mix0_ + k) != 100) { for (char ch : { 'W', 'M', 'I', 'X' }) out.push_back((uint8_t)ch); return; }
            return;
        }
        pattern_.save(out); bank_.save(out);
        if (pattern_.isSong()) pattern_.saveSong(out);   // 2.4: patterns 2.. and the order ("WSNG")
        if (pattern_.hasDigi())   // 2.8: the DIGI column and the sounds of the player it uses ("WDIG")
        {
            pattern_.saveDigi(out);
            digis_.save(out, pattern_.digisUsed());
        }
        // 2.8.3: the name of the chosen pattern file: "WFIL" | u8 length | the name (older versions skip it)
        {
            const std::string name = files_.nameFor(getInt(kTrkFile));
            const size_t len = std::min(name.size(), (size_t)trk::FileWorker::kNameLen - 1);
            if (len > 0 && name[0] != '(')
            {
                for (char c : { 'W', 'F', 'I', 'L' }) out.push_back((uint8_t)c);
                out.push_back((uint8_t)len);
                out.insert(out.end(), name.begin(), name.begin() + (std::ptrdiff_t)len);
            }
        }
        // 2.7, always the last 7 bytes: "WTMP" | u8 version 1 | u16 tempo in 1/100 BPM (older versions skip it)
        const int tempo = songTempo_.load(std::memory_order_relaxed);
        if (tempo > 0)
        {
            for (char c : { 'W', 'T', 'M', 'P' }) out.push_back((uint8_t)c);
            out.push_back(1); out.push_back((uint8_t)tempo); out.push_back((uint8_t)(tempo >> 8));
        }
    }
    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (size == 4 && std::memcmp(data, "WMIX", 4) == 0) { mixFromState_.store(true, std::memory_order_release); return; }   // 2.8
        size_t snd = 0;
        if (trk::Pattern::parse(data, size, trkStage_, trkStageEdit_, &snd))
        {
            std::vector<trk::DigiDef> digis;   // 2.8
            if (snd > 0) trk::DigiBank::parse(data + snd, size - snd, digis);
            digis_.setAll(digis);
            files_.digisReplaced();
            const uint8_t* t = data + size - 7;   // parse() has seen at least 7 bytes
            trkStageTempo_ = std::memcmp(t, "WTMP", 4) == 0 && t[4] == 1 ? t[5] | t[6] << 8 : 0;   // 2.7
            std::memset(fileStage_, 0, sizeof(fileStage_));   // 2.8.3: the last "WFIL" block names the chosen file
            for (size_t p = 0; p + 5 <= size; ++p)
                if (std::memcmp(data + p, "WFIL", 4) == 0 && data[p + 4] > 0 && data[p + 4] < trk::FileWorker::kNameLen && p + 5 + data[p + 4] <= size)
                {
                    std::memset(fileStage_, 0, sizeof(fileStage_));
                    std::memcpy(fileStage_, data + p + 5, data[p + 4]);
                }
            fileStagePending_.store(fileStage_[0] != 0, std::memory_order_release);
            mixFromState_.store(true, std::memory_order_release);   // 2.8
            trkStagePending_.store(true, std::memory_order_release);
        }
        // without a "WINS" block (projects from before 2.2): the factory instruments
        if (trk::InsBank::parse(data, size, insStage_)) insStagePending_.store(true, std::memory_order_release);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        if (mix0_ >= 0 && index >= mix0_ && index < mix0_ + trk::kCols)   // 2.8
        {
            const int iv = (int)std::lround(plain);
            out = iv <= 0 ? std::string("Off") : std::to_string(iv) + " %";
            return true;
        }
        if (sidFormat(index, plain, out)) return true;   // 2.10
        if (index == kTrkFile) { out = files_.nameFor((int)std::lround(plain)); return true; }
        if (index >= 0 && (index == patIdx_ || index == songIdx_ || index == posPatIdx_))   // 2.4
        {
            const int iv = (int)std::lround(plain);
            char buf[16];
            if (index == patIdx_) std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp(iv, 0, trk::kSlots - 1) + 1);
            else if (index == songIdx_)
            {
                if (iv <= 0) { out = "Off"; return true; }
                std::snprintf(buf, sizeof(buf), "Pos %02X", mpc::clamp(iv, 1, trk::kOrderMax) - 1);
            }
            else
            {
                if (iv <= 0) { out = "End"; return true; }
                std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp(iv, 1, trk::kSlots));
            }
            out = buf;
            return true;
        }
        {   // 2.2 instruments: tracker style numbers
            const int iv = (int)std::lround(plain);
            char buf[16];
            switch (index)
            {
                case kTrkCurIns:
                    if (iv <= 0) { out = "--"; return true; }
                    out = std::string(1, trk::insChar(iv)); return true;
                case kInsSel: case kTrkIns:
                    out = std::string(1, trk::insChar(iv)); return true;
                case kInsCut: case kInsPw:
                    std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp(iv, 0, 255)); out = buf; return true;
                case kInsA: case kInsD: case kInsS: case kInsR: case kInsRes:
                    std::snprintf(buf, sizeof(buf), "%X", mpc::clamp(iv, 0, 15)); out = buf; return true;
                case kInsCutSw: case kInsPwSw: case kInsStepPitch:
                    std::snprintf(buf, sizeof(buf), "%+d", iv); out = buf; return true;
                case kInsLoop:
                    if (iv >= trk::kLoopOff) { out = "Off"; return true; }
                    std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp(iv, 0, 15)); out = buf; return true;
                case kInsStep:
                    std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp(iv, 0, 15)); out = buf; return true;
                default: break;
            }
        }
        if (index == kTrkVal || index == kTrkRow)   // tracker style: hexadecimal
        {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%02X", mpc::clamp((int)std::lround(plain), 0, 255));
            out = buf;
            return true;
        }
        if (index != kAttack && index != kDecay && index != kRelease) return false;
        const int i = mpc::clamp((int)std::lround(plain), 0, 15);
        const float ms = kAttackMs[i] * (index == kAttack ? 1.0f : 3.0f);
        char buf[32];
        if (ms < 1000.0f) std::snprintf(buf, sizeof(buf), "%d ms", (int)ms);
        else              std::snprintf(buf, sizeof(buf), "%.1f s", ms * 0.001f);
        out = buf;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int numFrames = ctx.numFrames;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        digis_.beginBlock();   // 2.8
        digi_.beginBlock(digis_);

        // ---- read parameters once per block -----------------------------
        readParams(ctx);

        const float targetGain = mpc::dsp::dbToGain(get(kVolume));
        const float crush = get(kCrush) * 0.01f;
        const float quant = crush > 0.0f ? std::exp2(15.0f - crush * 12.0f) : 0.0f;   // 16 .. 4 bits
        const int   holdN = 1 + (int)(get(kDecimate) * 0.15f);                      // 1 .. 16 samples
        const float voiceScale = 0.3f;

        // 1.5 echo: tempo-synced time (smoothed), feedback through a dull low-pass
        const double bpm = (ctx.transport.tempoValid && ctx.transport.bpm > 20.0) ? ctx.transport.bpm : 120.0;
        const float echoTarget = echoLen_ <= 64 ? 16.0f : mpc::clamp((float)(60.0 / bpm) * kEchoBeats[mpc::clamp(getInt(kEchoTime), 0, 6)] * sr_,
                                            16.0f, (float)(echoLen_ - 4));
        if (echoDelay_ < 0.0f) echoDelay_ = echoTarget;
        hostTempo_ = ctx.transport.tempoValid && ctx.transport.bpm > 20.0 ? (float)ctx.transport.bpm * 100.0f : 0.0f;   // 2.7
        seqTick(ctx.transport, bpm / 60.0 * numFrames / (double)sr_);   // 2.7.1
        const float echoFbk  = get(kEchoFbk) * 0.01f;
        const float echoMix  = get(kEchoMix) * 0.01f;
        const float echoPong = get(kEchoPong) * 0.01f;
        const float echoLpK  = 1.0f - std::exp(-2.0f * mpc::dsp::kPi * 3500.0f / sr_);

        // 2.0 tracker: plays voices 1-3 while "Tracker" is on and the MPC's transport runs.
        // The row clock follows the song position, so rows start on their exact sample.
        // 2.8.1: only with something to play (or while notes are entered): an empty tracker leaves the
        // arpeggiator, the rhythm gate and all voices to the preset although the switch is on.
        musicTick();
        const bool trkWant = rast(kTrkOn, 2) == 1 && (hasMusic_ || rast(kTrkRec, 2) == 1) && ctx.transport.playing && ctx.transport.ppqValid;
        if (!trkWant && trkRunning_) trkStopRuntime(true);
        trkRunning_ = trkWant;
        if (trkRunning_) { p_.arpOn = false; p_.arpMode = 0; }   // the pattern owns voices 1-3
        trkBlockFrames_ = numFrames;
        {   // 2.4.2 DRUMS keymap: octave of the "All" kit -> that kit's picture (both Full octaves: Full)
            static constexpr int kOctaveKit[kAllOctaves] = { kKitClassic, kKitFull, kKitFull, kKitElectro, kKitArcade,
                                                             kKitGameFx, kKitGem, kKitRacer, kKitHalfpipe, kKitRock };
            setShown(keymapIdx_, p_.kitType == kKitAll ? kOctaveKit[mpc::clamp(allOctave_, 0, kAllOctaves - 1)]
                                                       : p_.kitType);
        }
        trkUiSync();
        insUiSync(numFrames);   // 2.2: INSTR page
        if (ctx.transport.playing && !hostPlayed_) sidPlay_.stop();   // 2.10: the MPC starts: the tune being tried out stops
        hostPlayed_ = ctx.transport.playing;
        swipeDt_ = (float)numFrames / sr_;
        sidUiSync();            // 2.10: SID page, file lists
        const bool sidSounds = !sidPlay_.idle();
        float mixTo[trk::kCols];   // 2.8 mixer, smoothed (about 5 ms) so turning a knob does not click
        for (int k = 0; k < trk::kCols; ++k)
        {
            mixTo[k] = (float)getInt(mix0_ + k) * 0.01f;
            if (std::fabs(colGain_[k] - mixTo[k]) < 1.0e-4f) colGain_[k] = mixTo[k];
        }
        const float mixK = 1.0f / (0.005f * sr_);
        int trkN = 0;
        if (trkRunning_)
        {
            const double rpb = (double)trk::kRowsPerBeat[mpc::clamp(getInt(kTrkSpeed), 0, trk::kNumSpeeds - 1)];
            trkN = clock_.begin(ctx.transport.ppqPos * rpb, bpm / 60.0 * rpb / (double)sr_, numFrames,
                                trkOffs_, trkRows_, kMaxTrkEvents);
            liveRowPos_ = ctx.transport.ppqPos * rpb;   // 2.9 live recording: row position of every sample
            liveRowInc_ = bpm / 60.0 * rpb / (double)sr_;
        }

        // 1.5 rhythm gate: position in 1/16 steps. Follows the song while the MPC
        // plays; otherwise it runs freely from the first key. Off while the tracker plays.
        const int rhythm = (p_.drumKit || trkRunning_) ? 0 : mpc::clamp(getInt(kRhythm), 0, kNumRhythms - 1);
        const double rhInc = bpm / 60.0 * 4.0 / (double)sr_;
        lastPlaying_ = ctx.transport.playing && ctx.transport.ppqValid;
        if (lastPlaying_) rhPos_ = ctx.transport.ppqPos * 4.0;
        const float swing = get(kSwing) * 0.01f;
        const float gateLen = get(kGate) * 0.01f;
        if (rhythm == 0 && !rhOpen_)   // pattern switched off while a step was closed: let held notes sound again
        {
            rhOpen_ = true;
            for (Voice& v : voices_)
                if (v.gate && v.drum < 0) { v.env.state = ChipEnvelope::Attack; v.rhClosed = false; }
        }
        const bool echoOn = echoLen_ > 64;

        // 2.3 MPE: when MPE is switched on (on the MPE page, or found on in the first block), both
        // Param Locks go on, so browsing programs and preset files keeps MPE and its Press / Slide
        // settings, as the MPC's own MPE synths do; switching MPE off unlocks again. The player can
        // still unlock by hand while MPE stays on.
        {
            const mpc::MpeParams& mp = mpeParams();
            const int onNow = getBool(mp.on) ? 1 : 0;
            if (mpeOnPrev_ == -2) mpeOnPrev_ = onNow;   // 2.4: a loaded state keeps its own locks
            if (onNow != mpeOnPrev_)
            {
                if (onNow == 1 || mpeOnPrev_ == 1)   // a real change (not the first block with MPE off)
                {
                    const float v = (float)onNow;
                    if (getBool(mp.lock) != (onNow == 1))     { set(mp.lock, v);     notifyHostParameterChanged(mp.lock); }
                    if (getBool(mp.perfLock) != (onNow == 1)) { set(mp.perfLock, v); notifyHostParameterChanged(mp.perfLock); }
                }
                mpeOnPrev_ = onNow;
            }
        }
        mpeIn_.setSettings(mpe());
        mpePerf_ = mpePerformance();

        int frame = 0, midiIndex = 0, trkIndex = 0;
        while (frame < numFrames)
        {
            while (trkIndex < trkN && trkOffs_[trkIndex] <= frame)
            {
                trkPlayRow(trkRows_[trkIndex], frame);
                ++trkIndex;
            }
            while (midiIndex < ctx.numMidiEvents && ctx.midi[midiIndex].sampleOffset <= frame)
            {
                midiFrame_ = frame;   // 2.9: where in the block (live recording)
                handleMidi(ctx.midi[midiIndex++]);
            }
            int segmentEnd = numFrames;
            if (midiIndex < ctx.numMidiEvents)
                segmentEnd = mpc::clamp(ctx.midi[midiIndex].sampleOffset, frame + 1, numFrames);
            if (trkIndex < trkN)
                segmentEnd = std::min(segmentEnd, mpc::clamp(trkOffs_[trkIndex], frame + 1, numFrames));

            for (int i = frame; i < segmentEnd; ++i)
            {
                if (trkRunning_ && --trkTickCount_ <= 0)   // tracker effects, 50 times a second from each row start
                {
                    trkTickCount_ = framePeriod_;
                    trkFxTick();
                }
                if (controlTick_ == 0) updateControl();
                if (++controlTick_ >= kControlInterval) controlTick_ = 0;

                if (p_.arpOn && numHeld_ > 0 && --arpCounter_ <= 0)
                {
                    arpCounter_ = arpPeriod_;
                    ++arpPos_;
                    arpApplyStep();
                }
                if (rhythm != 0) rhythmTick(rhythm, swing, gateLen);
                rhPos_ += rhInc;

                for (int k = 0; k < trk::kCols; ++k) colGain_[k] += mixK * (mixTo[k] - colGain_[k]);   // 2.8
                float l = 0.0f, r = 0.0f;
                for (Voice& v : voices_)
                {
                    if (!v.active()) continue;
                    const float s = renderVoice(v) * voiceScale * (v.mixCol < 0 ? 1.0f : colGain_[v.mixCol]);
                    l += s * v.panL;
                    r += s * v.panR;
                }
                if (digi_.active()) { const float d = digi_.next() * kDigiLevel * (trkRunning_ ? colGain_[trk::kDigi] : 1.0f); l += d; r += d; }   // 2.8

                // DC blocker (combined waveforms and the envelope carry DC)
                const float yl = mpc::dsp::flushDenormal(l - dcX_[0] + dcCoef_ * dcY_[0]); dcX_[0] = l; dcY_[0] = yl;
                const float yr = mpc::dsp::flushDenormal(r - dcX_[1] + dcCoef_ * dcY_[1]); dcX_[1] = r; dcY_[1] = yr;
                l = yl; r = yr;

                // Lo-fi: sample-rate reduction, then bit reduction
                if (holdN > 1)
                {
                    if (holdCount_ <= 0) { holdL_ = l; holdR_ = r; holdCount_ = holdN; }
                    --holdCount_;
                    l = holdL_; r = holdR_;
                }
                if (quant > 0.0f)
                {
                    l = std::floor(l * quant + 0.5f) / quant;
                    r = std::floor(r * quant + 0.5f) / quant;
                }

                // Echo (after the lo-fi, so the repeats carry the crunch)
                if (echoOn)
                {
                    echoDelay_ += 0.0005f * (echoTarget - echoDelay_);   // glides on tempo / time changes
                    float rp = (float)echoPos_ - echoDelay_;
                    if (rp < 0.0f) rp += (float)echoLen_;
                    const int   i0 = (int)rp;
                    const int   i1 = i0 + 1 >= echoLen_ ? 0 : i0 + 1;
                    const float fr = rp - (float)i0;
                    const float wl = echoL_[(size_t)i0] + fr * (echoL_[(size_t)i1] - echoL_[(size_t)i0]);
                    const float wr = echoR_[(size_t)i0] + fr * (echoR_[(size_t)i1] - echoR_[(size_t)i0]);
                    echoLpL_ = mpc::dsp::flushDenormal(echoLpL_ + echoLpK * (wl - echoLpL_));
                    echoLpR_ = mpc::dsp::flushDenormal(echoLpR_ + echoLpK * (wr - echoLpR_));
                    const float mono = 0.5f * (l + r);
                    const float fl = echoFbk * ((1.0f - echoPong) * echoLpL_ + echoPong * echoLpR_);
                    const float fR = echoFbk * ((1.0f - echoPong) * echoLpR_ + echoPong * echoLpL_);
                    echoL_[(size_t)echoPos_] = mpc::clamp(l * (1.0f - echoPong) + mono * echoPong + fl, -4.0f, 4.0f);
                    echoR_[(size_t)echoPos_] = mpc::clamp(r * (1.0f - echoPong) + fR, -4.0f, 4.0f);
                    if (++echoPos_ >= echoLen_) echoPos_ = 0;
                    l += echoMix * wl;
                    r += echoMix * wr;
                }

                if (sidSounds) { const float s = sidPlay_.next(); l += s; r += s; }   // 2.10: PLAY, past all effects
                gain_ += 0.002f * (targetGain - gain_);
                outL[i] = l * gain_;
                if (outR) outR[i] = r * gain_;
            }
            frame = segmentEnd;
        }

        updateMeters(outL, outR, numFrames);

        // Rhythm step display (ARP+VIB page): only tell the host when it changes
        const int shown = (rhythm != 0 && rhStep_ >= 0 && (numHeld_ > 0 || ctx.transport.playing)) ? rhStep_ + 1 : 0;
        if (getInt(kRhythmStep) != shown) { set(kRhythmStep, (float)shown); notifyHostParameterChanged(kRhythmStep); }

        // ADSR picture (ENV+FLT): decay and release curves also depend on the sustain level,
        // so the plugin combines them into two display values (8 x 8 pictures each).
        const int s8 = (mpc::clamp(getInt(kSustain), 0, 15) * 7 + 7) / 15;
        const int viewD = ((mpc::clamp(getInt(kDecay), 0, 15) * 7 + 7) / 15) * 8 + s8;
        const int viewR = ((mpc::clamp(getInt(kRelease), 0, 15) * 7 + 7) / 15) * 8 + s8;
        if (getInt(kEnvViewD) != viewD) { set(kEnvViewD, (float)viewD); notifyHostParameterChanged(kEnvViewD); }
        if (getInt(kEnvViewR) != viewR) { set(kEnvViewR, (float)viewR); notifyHostParameterChanged(kEnvViewR); }
    }

private:
    // Rhythm gate, once per sample while a pattern is chosen. Works out the
    // 1/16 step (every second one later by Swing) and whether its gate is open.
    // A step that opens restarts the envelope of every held synth voice; when
    // it closes they go to release, so the held notes play the pattern.
    void rhythmTick(int rhythm, float swing, float gateLen)
    {
        const double pos = rhPos_ < 0.0 ? 0.0 : rhPos_;
        const double pair = std::floor(pos * 0.5);
        const float u = (float)(pos - pair * 2.0);              // 0..2 inside a pair of steps
        const float second = 1.0f + swing * 0.5f;               // swung start of the second step
        int step; float frac;
        if (u < second) { step = 0; frac = u / second; }
        else            { step = 1; frac = (u - second) / (2.0f - second); }
        step = (int)(((long long)pair * 2 + step) & 15);

        if (step != rhStep_)
        {
            rhStep_ = step;
            if (step == 0 && rhythm == kRhythmRandom)            // new random bar
            {
                rhRandom_ = rhRandom_ * 1664525u + 1013904223u;
                rhRandomBits_ = (rhRandom_ >> 8) | 0x0101u;       // steps 1 and 9 always sound
            }
        }
        const bool on = rhythm == kRhythmRandom ? ((rhRandomBits_ >> step) & 1u) != 0
                                                : kRhythms[rhythm][step] == 'X';
        const bool open = on && frac < gateLen;
        if (open == rhOpen_) return;
        rhOpen_ = open;
        for (Voice& v : voices_)
        {
            if (!v.gate || v.drum >= 0) continue;
            v.env.state = open ? ChipEnvelope::Attack : ChipEnvelope::Release;
            v.rhClosed = !open;
        }
    }

    // VU meters: peak follower per channel, then about 25 updates a second of
    // the four display parameters (lit boxes + peak-hold box per side).
    void updateMeters(const float* outL, const float* outR, int n)
    {
        const float decay = std::pow(10.0f, -kMeterFallDb / 20.0f * (float)n / sr_);
        const float* outs[2] = { outL, outR ? outR : outL };
        for (int ch = 0; ch < 2; ++ch)
        {
            float pk = meterPeak_[ch] * decay;
            for (int i = 0; i < n; ++i)
            {
                const float a = std::fabs(outs[ch][i]);
                if (a > pk) pk = a;
            }
            meterPeak_[ch] = mpc::dsp::flushDenormal(pk);
        }

        // 1.9.4: keep the last kScopeRing output samples (mono) for the oscilloscope
        for (int i = 0; i < n; ++i)
        {
            scopeRing_[scopePos_] = 0.5f * (outs[0][i] + outs[1][i]);
            scopePos_ = (scopePos_ + 1) & (kScopeRing - 1);
        }

        dispFlush(n);   // 2.4.6
        meterCountdown_ -= n;
        if (meterCountdown_ > 0) return;
        const int period = (int)(sr_ / kMeterRateHz);
        meterCountdown_ += period;
        if (meterCountdown_ <= 0) meterCountdown_ = period;

        if (tellSwitches_)   // 2.5.2: once after a load, so the screen shows the loaded switches
        {
            tellSwitches_ = false;
            for (int i : { (int)kRing, (int)kSync, (int)kFilterMode, (int)kChip, (int)kVoiceMode, (int)kArpOctaves, (int)kDrumKit })
                notifyHostParameterChanged(i);
        }
        drummerTick();
        logoTick();
        scopeTick();
        trkViewTick();
        testLightTick();
        fileNameTick();
        sidViewTick();   // 2.10
        dispMark();
        const float dt = (float)period / sr_;
        mpeMonTick(dt);
        static const int levelIdx[2] = { kMeterL, kMeterR };
        static const int peakIdx[2]  = { kPeakL, kPeakR };
        for (int ch = 0; ch < 2; ++ch)
        {
            float boxes = 0.0f;
            if (meterPeak_[ch] > 1e-5f)
                boxes = mpc::clamp((20.0f * std::log10(meterPeak_[ch]) + kMeterRangeDb) / kMeterRangeDb
                                   * (float)kMeterBoxes, 0.0f, (float)kMeterBoxes);
            const int level = (int)(boxes + 0.5f);

            if (boxes >= meterHoldPos_[ch]) { meterHoldPos_[ch] = boxes; meterHoldLeft_[ch] = kMeterHoldS; }
            else if (meterHoldLeft_[ch] > 0.0f) meterHoldLeft_[ch] -= dt;
            else meterHoldPos_[ch] = std::fmax(boxes, meterHoldPos_[ch]
                                                - kMeterFallDb / (kMeterRangeDb / kMeterBoxes) * dt);
            const int hold = (int)(meterHoldPos_[ch] + 0.5f);
            const float peakVal = hold > level ? (float)hold : 0.0f;

            // Only tell the host when a value really changed (saves work on the MPC)
            if (getInt(levelIdx[ch]) != level) { set(levelIdx[ch], (float)level); notifyHostParameterChanged(levelIdx[ch]); }
            if ((float)getInt(peakIdx[ch]) != peakVal) { set(peakIdx[ch], peakVal); notifyHostParameterChanged(peakIdx[ch]); }
            // 1.9.6: the engine cores of this side glow with the meter level
            const int engineIdx = ch == 0 ? kEngineL : kEngineR;
            const int glow = (level * (kEngineFrames - 1) + kMeterBoxes / 2) / kMeterBoxes;
            if (getInt(engineIdx) != glow) { set(engineIdx, (float)glow); notifyHostParameterChanged(engineIdx); }
        }
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "WaveChip64";
        info.vendor       = "Nuxman";   // must match plugin.json "manufacturer"
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);   // must match plugin.json "uid"
        info.version      = 2601;   // 2.6.0 (2.6: INSTR help, TEST button, USER bank of instruments; 2.5.2: switches follow presets on the screen; 2.5.1: preset clean-up, chip shown right; 2.5: 35 tracker instruments, 64 patterns; 2.4.10: guitar presets quieter; 2.4.9: file name drawn by the plugin; 2.4.8: the file list names the drives it searched; 2.4.7: drive search on 32-bit MPCs; 2.4.6: far fewer display messages to the host; 2.4.5: help / LOAD question with IndexedEnabling; 2.4.4: LOAD asks)
        info.isInstrument = true;
        info.numInputs    = 0;
        info.numOutputs   = 2;
        info.tailSamples  = 0;
        return info;
    }

    static constexpr char kUid[5] = "NhHe";

    void preset(const char* name, std::initializer_list<std::pair<int, float>> changes)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (const auto& c : changes) v[(size_t)c.first] = c.second;
        // 2.5.2: the detent switches (Chip, Filter, Voices ...) repeat their n choices over 16 steps;
        // presets use the steps of rastStep()
        for (int i = 0; i <= kChipChar; ++i)
        {
            const std::vector<std::string>& ch = param(i).choices;
            if ((int)ch.size() != kRastSteps) continue;
            int n = 1;
            while (n < kRastSteps && ch[(size_t)n] != ch[0]) ++n;
            v[(size_t)i] = (float)rastStep(mpc::clamp((int)std::lround(v[(size_t)i]), 0, kRastSteps - 1) % n, n);
        }
        addProgram(name, std::move(v));
    }

    // ---------------------------------------------------------------------
    // Block-rate parameter snapshot
    // ---------------------------------------------------------------------
    struct Snapshot
    {
        int   waveBits = 4;
        bool  ring = false, sync = false;
        float pw = 50, pwmDepth = 0, pwmRate = 1;
        float tune = 0, bendRange = 2, modTune = 12;
        float stepA = 1, stepD = 1, stepR = 1, sustain = 0;
        float cutoff = 4000, reso = 0.3f, fltEnv = 0, keyTrack = 0.5f;
        int   filterMode = 1;
        bool  chip6581 = true;
        float chipChar = 0;    // 0..1
        float vibDepth = 0, vibRate = 5, vibDelay = 0.25f;
        int   maxVoices = 3;
        int   arpMode = 0, arpChord = 0, arpOctaves = 1;
        bool  arpOn = false;
        float width = 0.5f, velSens = 0.5f;
        bool  drumKit = false;
        int   drumTune = 0, drumDecay = 0, kitType = 0;
    } p_;

    void readParams(const mpc::ProcessContext& ctx)
    {
        p_.waveBits   = kWaveBits[mpc::clamp(getInt(kWave), 0, 7)];
        p_.ring       = rast(kRing, 2) == 1;
        p_.sync       = rast(kSync, 2) == 1;
        p_.pw         = get(kPulseWidth);
        p_.pwmDepth   = get(kPwmDepth);
        p_.pwmRate    = get(kPwmRate);
        p_.tune       = (float)getInt(kCoarse) + get(kFine) * 0.01f;
        p_.bendRange  = (float)getInt(kBendRange);
        p_.modTune    = get(kModTune);
        p_.stepA      = rateStep_[mpc::clamp(getInt(kAttack), 0, 15)];
        p_.stepD      = rateStep_[mpc::clamp(getInt(kDecay), 0, 15)];
        p_.stepR      = rateStep_[mpc::clamp(getInt(kRelease), 0, 15)];
        p_.sustain    = (float)(mpc::clamp(getInt(kSustain), 0, 15) * 17);
        p_.cutoff     = get(kCutoff);
        p_.reso       = get(kResonance) * 0.01f;
        p_.filterMode = rast(kFilterMode, 4);
        p_.chip6581   = rast(kChip, 2) == 0;
        p_.chipChar   = mpc::clamp(get(kChipChar) * 0.01f, 0.0f, 1.0f);
        p_.fltEnv     = get(kFltEnv) * 0.01f;
        p_.keyTrack   = get(kKeyTrack) * 0.01f;
        p_.vibDepth   = get(kVibDepth);
        p_.vibRate    = get(kVibRate);
        p_.vibDelay   = get(kVibDelay) * 0.001f;
        p_.maxVoices  = rast(kVoiceMode, 2) == 0 ? 3 : kMaxVoices;
        p_.arpMode    = getInt(kArpMode);
        p_.arpOn      = p_.arpMode != 0;
        p_.arpChord   = mpc::clamp(getInt(kArpChord), 0, 6);
        p_.arpOctaves = rast(kArpOctaves, 3) == 0 ? 3 : rast(kArpOctaves, 3);   // labels 3, 1, 2, 3, 1, ...
        p_.width      = get(kWidth) * 0.01f;
        p_.velSens    = get(kVelocity) * 0.01f;
        p_.drumKit    = rast(kDrumKit, 2) == 1;
        p_.drumTune   = getInt(kDrumTune);
        p_.drumDecay  = getInt(kDrumDecay);
        p_.kitType    = mpc::clamp(getInt(kKitType), 0, kNumKits - 1);
        if (p_.drumKit) { p_.arpOn = false; p_.arpMode = 0; }   // drums are one-shots, no arpeggio
        framePeriod_ = mpc::clamp((int)(sr_ / 50.0f), 16, 4096);
        const float glideS = get(kGlide) * 0.001f;
        glideK_ = glideS > 0.0005f ? 1.0f - std::exp(-(float)kControlInterval / (sr_ * glideS * 0.33f)) : 1.0f;

        // Arp step length: chip "frames" are 1/50 s (PAL video rate).
        const int speed = getInt(kArpSpeed);
        float seconds;
        if (speed <= 3) seconds = (float)(speed + 1) / 50.0f;
        else if (speed == 6) seconds = 1.0f / 60.0f;           // 1.4: one frame at the 60 Hz player rate
        else
        {
            const double bpm = (ctx.transport.tempoValid && ctx.transport.bpm > 20.0) ? ctx.transport.bpm : 120.0;
            seconds = (float)(60.0 / bpm) * (speed == 4 ? 0.25f : 0.125f);
        }
        arpPeriod_ = mpc::clamp((int)(seconds * sr_), 16, (int)(sr_ * 2.0f));
    }

    // ---------------------------------------------------------------------
    // Control rate (every 16 samples): LFOs, pitch, pulse width, filter
    // ---------------------------------------------------------------------
    void updateControl()
    {
        const float dt = (float)kControlInterval / sr_;
        pwmPhase_ = mpc::dsp::wrapPhase(pwmPhase_ + p_.pwmRate * dt);
        vibPhase_ = mpc::dsp::wrapPhase(vibPhase_ + p_.vibRate * dt);
        const float pwmLfo = 1.0f - 4.0f * std::fabs(pwmPhase_ - 0.5f);   // triangle -1..1
        const float vibLfo = mpc::dsp::fastSin01(vibPhase_);

        const float pwPct = mpc::clamp(p_.pw + p_.pwmDepth * 0.49f * pwmLfo, 1.0f, 99.0f);
        const uint32_t pw12 = (uint32_t)(pwPct * 40.95f);
        waveViewPw_ = pwPct;
        // MPE on: the zone-wide bend comes from the master channel (the per-note bend is added per voice)
        const float bendSemis = (mpeIn_.enabled() ? mpeIn_.masterBend() : bend_) * p_.bendRange;
        const float maxHz = 0.45f * sr_;
        const float cc = p_.chipChar;
        const float resoScale = p_.chip6581 ? 0.85f - 0.40f * cc : 0.95f + 0.20f * cc;
        const float resoMax   = 1.0f - 0.008f * cc;
        const float fcLow     = p_.chip6581 ? 120.0f + 200.0f * cc : 30.0f;
        const float fcHigh    = p_.chip6581 ? (0.35f - 0.15f * cc) * sr_ : maxHz;
        const float drive     = p_.chip6581 ? 2.2f + 3.3f * cc : 1.0f;

        for (int vi = 0; vi < kMaxVoices; ++vi)
        {
            Voice& v = voices_[vi];
            if (!v.active()) continue;
            v.vibTime += dt;

            // 2.3 MPE: per-note bend, and Press (0..1) / Slide (around its centre, -1..1) scaled by
            // their depth onto one of the MpeDest destinations. Only for key voices (v.ch >= 0).
            float mpeBend = 0.0f;
            float mpeAmt[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            v.mpeGain = 1.0f;
            if (v.ch >= 0)
            {
                constexpr float kMpeSmooth = 0.1f;   // per control tick (16 samples): ~4 ms
                mpeBend = mpeIn_.bendSemitones(v.ch);
                // Press: the note channel's pressure (MPE controller) or, from the MPC's own pads,
                // the poly aftertouch of the voice's key (the MPC sends its notes on channel 1)
                const float press = std::fmax(mpeIn_.pressure(v.ch), polyAt_[v.keyNote & 127]);
                v.mpePress += kMpeSmooth * (press - v.mpePress);
                v.mpeSlide += kMpeSmooth * (mpeIn_.slide(v.ch) - v.mpeSlide);
                if (mpePerf_.pressOn && mpePerf_.pressDest >= 0 && mpePerf_.pressDest < 5)
                    mpeAmt[mpePerf_.pressDest] += mpePerf_.pressDepth * v.mpePress;
                if (mpePerf_.slideOn && mpePerf_.slideDest >= 0 && mpePerf_.slideDest < 5)
                    mpeAmt[mpePerf_.slideDest] += mpePerf_.slideDepth * (v.mpeSlide * 2.0f - 1.0f);
                v.mpeGain = mpc::clamp(1.0f + 0.5f * mpeAmt[kMpeVolume], 0.0f, 1.5f);
            }

            if (v.drum >= 0)
            {
                // Drum frame: pitch straight from the drum table, no vibrato, no sync/ring.
                const float dn = (float)v.note + (float)p_.drumTune + p_.tune + bendSemis;
                v.inc = v.modInc = (uint32_t)(mpc::clamp(noteHz(dn), 1.0f, maxHz) * (16777216.0f / sr_));
                v.pw12 = 2048;
            }
            else if (v.ins > 0)
            {
                // 2.2 instrument: the chip programmed directly - pitch from the note, the table and
                // the tracker effects (no vibrato, no glide), its own pulse width, sync and filter
                const float base = (float)v.note + p_.tune + bendSemis + v.trkPitch + v.insPitch;
                // 2.10.2: Ring/Sync 2 = as in the chip: voice 1 is modulated by voice 3, 2 by 1, 3 by 2
                const Voice* by = v.insNext && vi < trk::kVoices ? &voices_[(vi + trk::kVoices - 1) % trk::kVoices] : nullptr;
                const float carNote = base + (v.insSync && by == nullptr ? p_.modTune : 0.0f);
                const float modNote = base + (v.insSync ? 0.0f : p_.modTune);
                v.inc    = (uint32_t)(mpc::clamp(noteHz(carNote), 1.0f, maxHz) * (16777216.0f / sr_));
                v.modInc = (uint32_t)(mpc::clamp(noteHz(modNote), 1.0f, maxHz) * (16777216.0f / sr_));
                if (by != nullptr) v.modInc = by->inc;
                v.pw12   = (uint32_t)(mpc::clamp(v.insPw * (100.0f / 255.0f), 1.0f, 99.0f) * 40.95f);
            }
            else
            {
                float vibAmt = p_.vibDepth;
                if (p_.vibDelay > 0.0f && v.vibTime < p_.vibDelay) vibAmt *= v.vibTime / p_.vibDelay;
                vibAmt += modWheel_ * 50.0f;   // mod wheel adds vibrato
                vibAmt = std::fmax(0.0f, vibAmt + mpeAmt[kMpeVibrato] * 100.0f);   // 2.3 MPE: up to 100 ct

                v.glideNote += glideK_ * ((float)v.note - v.glideNote);   // Glide (1.0 = jump)
                const float base = v.glideNote + p_.tune + bendSemis + mpeBend + vibLfo * vibAmt * 0.01f + v.trkPitch;
                // Sync: main osc moves, modulator keeps the pitch. Ring: modulator moves.
                const float carNote = base + (p_.sync ? p_.modTune : 0.0f);
                const float modNote = base + (p_.sync ? 0.0f : p_.modTune);
                v.inc    = (uint32_t)(mpc::clamp(noteHz(carNote), 1.0f, maxHz) * (16777216.0f / sr_));
                v.modInc = (uint32_t)(mpc::clamp(noteHz(modNote), 1.0f, maxHz) * (16777216.0f / sr_));
                v.pw12   = pw12;
                if (v.trkPw >= 0)   // 2.0 tracker "Pulse W": this voice's own width, the PWM LFO still moves it
                    v.pw12 = (uint32_t)(mpc::clamp((float)v.trkPw * (100.0f / 255.0f) + p_.pwmDepth * 0.49f * pwmLfo,
                                                   1.0f, 99.0f) * 40.95f);
                else if (mpeAmt[kMpePulseWidth] != 0.0f)   // 2.3 MPE: +/-45 % around the Pulse Width knob
                    v.pw12 = (uint32_t)(mpc::clamp(pwPct + mpeAmt[kMpePulseWidth] * 45.0f, 1.0f, 99.0f) * 40.95f);
            }

            if (v.ins > 0)
            {
                if (v.insFMode != 0)   // 2.2 instrument filter: cutoff byte, resonance 0..F, chip character
                {
                    float fc = trk::insCutHz(v.insCut);
                    if (p_.chip6581) fc += cc * (320.0f - 0.45f * fc);
                    fc = mpc::clamp(fc, fcLow, fcHigh);
                    v.filter.set(fc, mpc::clamp(v.insReso * resoScale, 0.0f, resoMax));
                    v.filter.setDrive(drive);
                }
            }
            else if (p_.filterMode != 0)
            {
                float fc = p_.cutoff
                         * std::exp2(p_.keyTrack * (float)(v.keyNote - 60) * (1.0f / 12.0f)
                                     + p_.fltEnv * v.envLevel * 5.0f
                                     + mpeAmt[kMpeCutoff] * 3.0f);   // 2.3 MPE: +/-3 octaves
                if (p_.chip6581) fc += cc * (320.0f - 0.45f * fc);   // dark curve that never closes
                fc = mpc::clamp(fc, fcLow, fcHigh);
                const float reso = p_.reso + mpeAmt[kMpeResonance] * 0.5f;   // 2.3 MPE
                v.filter.set(fc, mpc::clamp(reso * resoScale, 0.0f, resoMax));
                v.filter.setDrive(drive);
            }

            // Pan: spread voices across the stereo field (arp voice stays centred)
            float pan = 0.0f;
            int n = p_.arpOn ? 1 : p_.maxVoices;
            if (trkRunning_) n = vi < trk::kVoices ? trk::kVoices : 0;   // 2.0: pattern voices left, centre, right
            if (trkRunning_)
            {
                if (vi < n) pan = ((float)vi / (float)(n - 1) * 2.0f - 1.0f) * p_.width;
            }
            else if (n > 1)
            {   // 2.4.10: by place, not by voice number: one note alone sits in the centre, further held
                // notes left and right of it, outwards (before, the first note was always far left)
                static constexpr float kPan3[3] = { 0.0f, -1.0f, 1.0f };
                static constexpr float kPan8[kMaxVoices] = { 0.0f, -0.55f, 0.55f, -0.8f, 0.8f, -1.0f, 1.0f, 0.0f };
                const int slot = mpc::clamp(v.panSlot, 0, kMaxVoices - 1);
                pan = (n <= 3 ? kPan3[slot % 3] : kPan8[slot]) * p_.width;
            }
            mpc::dsp::equalPowerPan(pan, v.panL, v.panR);
        }
    }

    // ---------------------------------------------------------------------
    // One sample of one voice: oscillator bits, envelope, filter
    // ---------------------------------------------------------------------
    // Advance a drum voice to its next table frame (once per 1/50 s).
    void drumNextFrame(Voice& v)
    {
        const DrumDef& d = kDrumBank[v.drum];
        const int s = v.drumStep;
        if (s == d.gateFrames && v.gate)   // gate open for gateFrames frames, then release
        {
            v.gate = false;
            v.env.state = ChipEnvelope::Release;
        }
        if (s < d.numSteps)
        {
            v.drumWave = d.steps[s].wave;
            if (v.drumWave != 0) v.note = d.steps[s].note;
        }
        if (v.drumStep < 1000) ++v.drumStep;
        v.drumCounter = framePeriod_;
        controlTick_ = 0;   // new pitch on the next sample
    }

    // 1.8: the chip's 12-bit waveform DAC. The 6581's resistor ladder has no termination, so
    // bit k weighs about 1.85^k instead of 2^k (a bent, slightly gritty curve). Built once.
    struct ChipDac
    {
        float t[4096];
        ChipDac()
        {
            double w[12], sum = 0.0;
            for (int b = 0; b < 12; ++b) { w[b] = std::pow(1.7, b); sum += w[b]; }
            for (int x = 0; x < 4096; ++x)
            {
                double v = 0.0;
                for (int b = 0; b < 12; ++b) if (x >> b & 1) v += w[b];
                t[x] = (float)(v / sum * 2.0 - 1.0);
            }
        }
    };
    // 6581 combined-wave make-up gain per waveform bits (Tri+Saw, Tri+Pulse, Saw+Pulse, all three)
    static constexpr float kComboGain6581[8] = { 1, 1, 1, 13.5f, 1, 7.3f, 6.8f, 12.0f };
    static const ChipDac& dac6581() { static const ChipDac d; return d; }

    inline float renderVoice(Voice& v)
    {
        const bool isDrum = v.drum >= 0;
        if (isDrum && --v.drumCounter <= 0) drumNextFrame(v);
        const bool isIns = v.ins > 0;   // 2.2 tracker instrument
        if (isIns && --v.insCount <= 0) insNextFrame(v);
        const bool sync = (isIns ? v.insSync : p_.sync) && !isDrum;
        const bool ring = (isIns ? v.insRing : p_.ring) && !isDrum;
        const int  wsel = isIns && v.trkWave == 0 ? v.insWave : v.trkWave;
        const int  bits = isDrum ? v.drumWave : (wsel > 0 ? kWaveBits[wsel - 1] : p_.waveBits);

        const uint32_t prevMod = v.modAcc;
        v.modAcc = (v.modAcc + v.modInc) & 0xFFFFFFu;
        const bool modRise = !(prevMod & 0x800000u) && (v.modAcc & 0x800000u);

        const uint32_t prevAcc = v.acc;
        v.acc = (v.acc + v.inc) & 0xFFFFFFu;
        if (sync && modRise) v.acc = 0;
        else if (bits & 8)
        {
            // The noise register is clocked by bit 19 of the accumulator.
            uint32_t clocks = ((((v.acc + 0x80000u) >> 20) - ((prevAcc + 0x80000u) >> 20)) & 0xFu);
            if (clocks > 8) clocks = 8;
            while (clocks--)
            {
                const uint32_t bit = ((v.lfsr >> 22) ^ (v.lfsr >> 17)) & 1u;
                v.lfsr = ((v.lfsr << 1) | bit) & 0x7FFFFFu;
            }
        }

        uint32_t out = bits ? 0xFFFu : 0x800u;   // no waveform: silent (centre)
        if (bits & 1)
        {
            uint32_t msb = v.acc & 0x800000u;
            if (ring) msb ^= (v.modAcc & 0x800000u);
            out &= ((msb ? ~v.acc : v.acc) >> 11) & 0xFFFu;
        }
        if (bits & 2) out &= v.acc >> 12;
        if (bits & 4) out &= ((v.acc >> 12) >= v.pw12) ? 0xFFFu : 0u;
        if (bits & 8)
        {
            const uint32_t r = v.lfsr;
            out &= ((r >> 11) & 0x800u) | ((r >> 10) & 0x400u) | ((r >> 7) & 0x200u) | ((r >> 5) & 0x100u)
                 | ((r >> 4) & 0x080u) | ((r >> 1) & 0x040u) | ((r << 1) & 0x020u) | ((r << 2) & 0x010u);
        }

        float s = ((float)out - 2048.0f) * (1.0f / 2048.0f);
        const float cc = p_.chipChar;
        const bool combo = (bits & (bits - 1)) != 0 && !(bits & 8);   // combined waveform
        if (cc > 0.0f && bits)
        {
            // 1.8 chip model, blended in by Chip Char
            float m;
            if (p_.chip6581)
            {
                // combined waves pull each other's bits down: a sparse, buzzy, raspy wave; the DAC
                // is bent (gritty). 1.8.2: level matched to the clean wave, so Chip Char changes
                // the tone and not the loudness.
                uint32_t o = out;
                if (combo) o &= (o >> 1) & (o >> 2);
                m = dac6581().t[o & 0xFFFu];
                if (combo) m = (m + 1.0f) * kComboGain6581[bits & 7] - 1.0f;
            }
            else
                m = s;   // 8580: clean waveforms (its difference is the filter)
            s += cc * (m - s);
        }

        v.envLevel = isDrum ? v.env.next(v.drumA, v.drumD, v.drumD, 0.0f)
                   : isIns  ? v.env.next(v.insA, v.insD, v.insR, v.insS)
                            : v.env.next(p_.stepA, p_.stepD, v.rhClosed ? std::fmax(p_.stepR, rateStep_[3]) : p_.stepR,
                                         p_.sustain);
        s *= v.envLevel * v.velGain * v.mpeGain;

        switch (isIns ? v.insFMode : p_.filterMode)
        {
            case 1: s = v.filter.process(s, mpc::dsp::SVF::Mode::Lowpass);  break;
            case 2: s = v.filter.process(s, mpc::dsp::SVF::Mode::Bandpass); break;
            case 3: s = v.filter.process(s, mpc::dsp::SVF::Mode::Highpass); break;
            default: break;
        }

        if (cc > 0.0f && !isDrum)
        {
            if (p_.chip6581)
            {
                // 6581 output stage: asymmetric, compressing distortion (even harmonics, "dirt")
                constexpr float d = 3.0f, b = 0.3f;
                const float shaped = (mpc::dsp::fastTanh(d * (s + b)) - mpc::dsp::fastTanh(d * b)) * (1.0f / 1.46f);
                s += cc * (shaped - s);
            }
            // envelope plop: the waveform DAC's DC offset follows the envelope; every gate
            // change becomes a short "tock" (6581 loud, 8580 barely)
            const float dc = cc * (p_.chip6581 ? 1.0f : 0.04f) * v.envLevel * v.velGain;
            v.plopY = plopA_ * (v.plopY + dc - v.plopX);
            v.plopX = dc;
            s += v.plopY;
        }
        return s;
    }

    // ---------------------------------------------------------------------
    // MIDI, voices and arpeggiator
    // ---------------------------------------------------------------------
    void handleMidi(const mpc::MidiEvent& e)
    {
        // 2.3 MPE monitor: raw input, before anything else looks at it
        if (e.isNoteOn()) { monCh_ = e.channel() + 1; monIdle_ = 0.0f; }
        else if (e.isAftertouch()) { monPress_ = (float)e.data[1] / 127.0f; monIdle_ = 0.0f; }
        else if (e.status() == 0xA0)   // poly aftertouch: the MPC's pads send their pressure like this
        {
            monPress_ = (float)e.data[2] / 127.0f; monIdle_ = 0.0f;
            polyAt_[e.data[1] & 127] = (float)e.data[2] / 127.0f;
            return;
        }
        if (e.isNoteOff()) polyAt_[e.note() & 127] = 0.0f;
        else if (e.isController() && e.controller() == 74) { monSlide_ = (float)e.data[2] / 127.0f; monIdle_ = 0.0f; }
        if (mpeIn_.handle(e)) return;   // 2.3 MPE on: per-note / zone bend, pressure and CC74 are stored there
        const int ch = mpeIn_.enabled() ? e.channel() : -1;   // the note's MPE channel, -1 without MPE
        if (e.isNoteOn())
        {
            if (rast(kTrkRec, 2) == 1)   // 2.0: step entry, the note still sounds
            {
                const bool digi = curVoice_ == trk::kDigi;
                if (trkRunning_ && playRow_ >= 0) trkLiveNote(e.note());   // 2.9: the MPC plays: in time
                else trkRecordNote(e.note());                               // stopped: step by step
                if (digi) { digi_.start(digis_, curDigi(), (float)e.note(), sr_); return; }   // 2.8: the digi sounds instead
            }
            // 2.9: with an instrument chosen (TRACKER arrows or the INSTR page), keys and pads play it at
            // their pitch, as the tracker will (like TEST on the INSTR page), held until let go, with or
            // without REC. "--" plays the preset as before.
            const int curIns = mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1);
            if (curIns > 0)
            {
                addHeld(e.note());
                Voice& v = allocateVoice(e.note(), ch);
                startVoice(v, e.note(), 1.0f - p_.velSens + p_.velSens * (float)e.velocity() / 127.0f, ch);
                insStart(v, curIns);
                v.recPrev = true;
                return;
            }
            addHeld(e.note());
            const float vel = (float)e.velocity() / 127.0f;
            const float velGain = 1.0f - p_.velSens + p_.velSens * vel;
            if (p_.drumKit)
            {
                startDrum(e.note(), velGain);
            }
            else if (p_.arpOn)
            {
                Voice& v = voices_[0];
                if (numHeld_ == 1)   // first key: open the gate and restart the pattern
                {
                    startVoice(v, e.note(), velGain, ch);   // MPE: the arp follows the first key's expression
                    arpPos_ = 0;
                    arpCounter_ = arpPeriod_;
                    arpApplyStep();
                }
            }
            else
            {
                startVoice(allocateVoice(e.note(), ch), e.note(), velGain, ch);
            }
        }
        else if (e.isNoteOff())
        {
            removeHeld(e.note());
            trkLiveOff(e.note());   // 2.9 live recording: letting go writes ===
            for (Voice& v : voices_)   // 2.9: a note heard while entering with an instrument
                if (v.recPrev && v.gate && v.keyNote == e.note()) { v.gate = false; v.env.state = ChipEnvelope::Release; }
            if (p_.arpOn)
            {
                if (numHeld_ == 0) { voices_[0].gate = false; voices_[0].env.state = ChipEnvelope::Release; }
            }
            else
            {
                for (Voice& v : voices_)   // drums are one-shots: they close their own gate
                    if (v.gate && v.drum < 0 && v.keyNote == e.note() && (v.ch < 0 || v.ch == ch))
                    { v.gate = false; v.env.state = ChipEnvelope::Release; }
            }
        }
        else if (e.isAllNotesOff())
        {
            numHeld_ = 0;
            for (Voice& v : voices_) { v.gate = false; v.env.state = ChipEnvelope::Release; }
        }
        else if (e.isPitchBend())
        {
            bend_ = (float)e.pitchBend() / 8192.0f;
        }
        else if (e.isController() && e.controller() == 1)
        {
            modWheel_ = (float)e.controllerValue() / 127.0f;
        }
    }

    // ---------------------------------------------------------------------
    // 1.9: animated drummer on the DRUMS page. Each pad hit starts a short
    // move (wind-up, hit, bounce) on one picture layer: the body (kick), the
    // left arm (tom, crash) or the right arm (snare, hi-hat); other sounds
    // make him throw both sticks up. One step per meter update (1/25 s).
    // ---------------------------------------------------------------------
    enum DrumMove { kMoveKick, kMoveSnare, kMoveHat, kMoveTom, kMoveCrash, kMoveYeah };

    static int drumMoveFor(const char* name)
    {
        char low[32] = {};
        for (int i = 0; i < 31 && name[i]; ++i) low[i] = (char)std::tolower((unsigned char)name[i]);
        auto has = [&low](const char* w) { return std::strstr(low, w) != nullptr; };
        if (has("kick") || has("boom")) return kMoveKick;
        if (has("snare") || has("clap") || has("rim") || has("snap") || has("stick")) return kMoveSnare;
        if (has("cymbal") || has("crash") || has("ride")) return kMoveCrash;
        if (has("tom") || has("conga") || has("bongo") || has("roll")) return kMoveTom;
        if (has("hat") || has("shaker") || has("tambourine") || has("click") || has("tick") || has("cowbell")
            || has("clave") || has("agogo") || has("wood") || has("triangle")) return kMoveHat;
        return kMoveYeah;
    }

    // Frame sequences per layer (0 = rest afterwards)
    static constexpr int kSeqLen = 4;
    struct DrumAnim { const int* seq = nullptr; int step = 0; };

    void triggerDrummer(int move)
    {
        static const int kick[kSeqLen]  = { 1, 2, 3, 0 };
        static const int tom[kSeqLen]   = { 1, 2, 3, 0 };
        static const int crash[kSeqLen] = { 4, 5, 6, 0 };
        static const int snare[kSeqLen] = { 1, 2, 3, 0 };
        static const int hat[kSeqLen]   = { 4, 5, 6, 0 };
        static const int yeah[kSeqLen]  = { 7, 8, 9, 8 };
        // 1.9.1 body: the hair sways (4-6) with every hand hit, unless a kick nod is running
        static const int sway[kSeqLen]  = { 4, 5, 6, 0 };
        const bool kickRunning = anim_[0].seq == kick;
        switch (move)
        {
            case kMoveKick:  anim_[0] = { kick, 0 };  break;
            case kMoveTom:   anim_[1] = { tom, 0 };   break;
            case kMoveCrash: anim_[1] = { crash, 0 }; break;
            case kMoveSnare: anim_[2] = { snare, 0 }; break;
            case kMoveHat:   anim_[2] = { hat, 0 };   break;
            default:         anim_[1] = { yeah, 0 }; anim_[2] = { yeah, 0 }; anim_[0] = { yeah, 0 }; break;
        }
        if (move != kMoveKick && move != kMoveYeah && !kickRunning)
            anim_[0] = { sway, 0 };
    }

    // 1.9.2: the NUXMAN logo shimmers every kLogoShinePeriod meter ticks (25 per second):
    // frames 1..kLogoShineFrames once, then 0 (logo at rest) until the next time.
    static constexpr int kLogoShinePeriod = 100;   // 4 s
    void logoTick()
    {
        if (++logoCount_ >= kLogoShinePeriod) logoCount_ = 0;
        const int frame = logoCount_ < kLogoShineFrames ? logoCount_ + 1 : 0;
        if (getInt(kLogoShine) != frame) { set(kLogoShine, (float)frame); notifyHostParameterChanged(kLogoShine); }
    }

    // Live dot oscilloscope on OSC (art/wave_scope.py), 25 times a second (1.9.4, 1.9.5).
    // Window: two periods of the lowest sounding note (sync: the modulator sets the pitch), at most
    // 2 x 1024 samples. Trigger (1.9.5): locked to that voice's own oscillator phase - the window
    // always starts where its phase accumulator last wrapped, a whole number of periods back - so a
    // held note stands perfectly still whatever the waveform (the 1.9.4 zero-crossing trigger made
    // pulse waves jump). kScopeCols points (each the mean of its slice), centred, scaled to fill the
    // screen like a scope's auto-set; only a sound below a quarter of the recent level (the VU peak
    // follower) shrinks. Silence: a flat centre line. Only changed columns are sent to the host.
    void scopeTick()
    {
        const Voice* lead = nullptr;
        uint32_t minInc = 0;
        for (int vi = 0; vi < kMaxVoices; ++vi)
        {
            const Voice& v = voices_[vi];
            if (!v.active()) continue;
            const uint32_t inc = (p_.sync && v.drum < 0) ? v.modInc : v.inc;
            if (inc > 0 && (minInc == 0 || inc < minInc)) { minInc = inc; lead = &v; }
        }
        // 2.4.6: the scope was four fifths of all messages to the host, seen or not. It rests (flat
        // line) while the tracker plays and is drawn 12 times a second otherwise (32-bit MPCs: 8).
        if (!trkRunning_)
        {
            scopeSkip_ = (scopeSkip_ + 1) % kScopeEvery;
            if (scopeSkip_ != 0) return;
        }
        int lv[kScopeCols];
        const float recent = std::fmax(meterPeak_[0], meterPeak_[1]);
        if (trkRunning_ || lead == nullptr || recent < 1e-4f)
        {
            for (int k = 0; k < kScopeCols; ++k) lv[k] = kScopeLevels / 2;
        }
        else
        {
            const float T = mpc::clamp(16777216.0f / (float)minInc, 8.0f, 1024.0f);   // period in samples
            const float win = 2.0f * T;
            // samples since the lead oscillator's phase last wrapped (counted back from the newest sample)
            const uint32_t acc = (p_.sync && lead->drum < 0) ? lead->modAcc : lead->acc;
            float trig = (float)acc / (float)minInc + 1.0f;
            while (trig < win + 1.0f) trig += T;                          // whole periods back until the window fits
            auto at = [this](int back) { return scopeRing_[(scopePos_ - back) & (kScopeRing - 1)]; };
            float pts[kScopeCols], m = 0.0f, wmax = 0.0f;
            for (int k = 0; k < kScopeCols; ++k)
            {
                const int b0 = (int)(trig - (float)k * win / kScopeCols);
                const int b1 = (int)(trig - (float)(k + 1) * win / kScopeCols);
                float sum = 0.0f; int cnt = 0;
                for (int b = b0; b > b1 && b >= 1; --b) { sum += at(b); ++cnt; }
                pts[k] = cnt ? sum / (float)cnt : (b0 >= 1 ? at(b0) : 0.0f);
                m += pts[k];
            }
            m /= (float)kScopeCols;
            for (int k = 0; k < kScopeCols; ++k) { pts[k] -= m; wmax = std::fmax(wmax, std::fabs(pts[k])); }
            const float g = 0.9f / std::fmax(std::fmax(wmax, 0.25f * recent), 0.004f);
            for (int k = 0; k < kScopeCols; ++k)
            {
                const float v = mpc::clamp(pts[k] * g, -1.0f, 1.0f);
                lv[k] = mpc::clamp((int)std::lround((v * 0.5f + 0.5f) * (float)(kScopeLevels - 1)), 0, kScopeLevels - 1);
            }
        }
        for (int k = 0; k < kScopeCols; ++k) dispWant_[kDispCells + k] = (int16_t)lv[k];   // sent by dispFlush
    }

    void drummerTick()
    {
        int frame[3];
        for (int k = 0; k < 3; ++k)
        {
            DrumAnim& an = anim_[k];
            frame[k] = 0;
            if (an.seq != nullptr)
            {
                frame[k] = an.seq[an.step];
                if (++an.step >= kSeqLen) an = DrumAnim();
            }
        }
        const int front = (frame[0] == 2 ? 1 : 0) + (frame[2] == 2 ? 2 : 0) + (frame[1] == 2 ? 4 : 0);
        const int idx[4] = { kDrumBody, kDrumArmL, kDrumArmR, kDrumFront };
        const int val[4] = { frame[0], frame[1], frame[2], front };
        for (int k = 0; k < 4; ++k)
            if (getInt(idx[k]) != val[k]) { set(idx[k], (float)val[k]); notifyHostParameterChanged(idx[k]); }
    }

    void startDrum(int note, float velGain) { startDrumOn(allocateVoice(note), note, velGain); }

    // Plays a chip drum on the given voice (the tracker picks the voice of its column).
    void startDrumOn(Voice& v, int note, float velGain)
    {
        // Key position counted from MIDI note 36 (C = kick); Full repeats every 2 octaves.
        const int kit  = p_.kitType;
        const int size = kKitSize[kit];
        // 2.4.2 "All": shifted one octave, so the two octaves from note 36 are the old Full kit
        const int pos  = note - 36 + (kit == kKitAll ? 12 : 0);
        const int idx  = kKitBase[kit] + ((pos % size) + size) % size;
        if (kit == kKitAll) allOctave_ = idx / 12;   // 2.4.2: the keymap shows this octave's kit
        const DrumDef& d = kDrumBank[idx];
        if (d.hat == 1)   // closed / pedal hat chokes the open hats
            for (Voice& o : voices_)
                if (o.drum >= 0 && kDrumBank[o.drum].hat == 2 && o.active())
                {
                    o.gate = false;
                    o.env.state = ChipEnvelope::Release;
                    o.drumD = rateStep_[1];
                }

        triggerDrummer(drumMove_[idx]);
        startVoice(v, note, velGain);
        v.drum = idx;
        v.drumStep = 0;
        v.drumA = rateStep_[mpc::clamp((int)d.attack, 0, 15)];
        v.drumD = rateStep_[mpc::clamp((int)d.decay + p_.drumDecay, 0, 15)];
        v.env.counter = 0.0f;   // drums always start from silence for a clean hit
        v.acc = 0;
        drumNextFrame(v);       // first frame right away
    }

    void startVoice(Voice& v, int note, float velGain, int ch = -1)
    {
        // 2.4.10: the first place no other held note uses. Notes that are only ringing out do not count,
        // so the same pad pressed again and again stays in the centre.
        unsigned used = 0;
        for (const Voice& o : voices_) if (&o != &v && o.gate && o.active()) used |= 1u << (o.panSlot & 31);
        v.panSlot = 0;
        while (v.panSlot < kMaxVoices - 1 && (used >> v.panSlot & 1u)) ++v.panSlot;
        v.drum = -1;
        v.mixCol = -1;
        v.recPrev = false;
        v.gate = true;
        v.note = v.keyNote = note;
        v.velGain = velGain;
        // 2.3 MPE: start from the channel's current values (the MPC sends them just before the note-on)
        v.ch = ch;
        v.mpePress = mpeIn_.pressure(ch);
        v.mpeSlide = mpeIn_.slide(ch);
        v.mpeGain = 1.0f;
        v.order = ++orderCounter_;
        v.vibTime = 0.0f;
        v.trk = false; v.trkWave = 0; v.trkPitch = 0.0f; v.trkPw = -1;   // the tracker sets these after starting a note
        v.ins = 0; v.insStep = -1;                                        // 2.2: insStart() after this sets an instrument
        if (v.env.counter <= 0.0f) v.filter.reset();
        v.env.state = ChipEnvelope::Attack;   // chip behaviour: attack starts from the current level
        v.rhClosed = false;
        // Glide: slide in from the last note played (any voice)
        v.glideNote = (glideK_ < 1.0f && lastNote_ >= 0.0f) ? lastNote_ : (float)note;
        lastNote_ = (float)note;
        // Rhythm gate: a key pressed while the step is closed waits for the next open step
        if (getInt(kRhythm) != 0 && rast(kDrumKit, 2) == 0 && !trkRunning_)
        {
            if (numHeld_ <= 1 && !lastPlaying_) { rhPos_ = 0.0; rhStep_ = -1; rhOpen_ = true; }   // free-running: start here
            else if (!rhOpen_) { v.env.state = ChipEnvelope::Release; v.rhClosed = true; }
        }
        controlTick_ = 0;                     // recompute pitch on the next sample
    }

    Voice& allocateVoice(int note, int ch = -1)
    {
        // 2.0: while the tracker plays it owns voices 1-3; keys then use voices 4-8 (in both voice modes)
        const int first = trkRunning_ ? trk::kVoices : 0;
        const int n = trkRunning_ ? kMaxVoices : p_.maxVoices;
        for (int i = first; i < n; ++i)      // same key again (MPE: on the same channel): retrigger it
            if (voices_[i].gate && voices_[i].keyNote == note && (ch < 0 || voices_[i].ch == ch)) return voices_[i];
        for (int i = first; i < n; ++i)
            if (!voices_[i].active()) return voices_[i];
        Voice* best = nullptr;               // prefer stealing a released voice, then the oldest
        for (int i = first; i < n; ++i)
            if (!voices_[i].gate && (!best || voices_[i].env.counter < best->env.counter)) best = &voices_[i];
        if (best) return *best;
        best = &voices_[first];
        for (int i = first + 1; i < n; ++i)
            if (voices_[i].order < best->order) best = &voices_[i];
        return *best;
    }

    void addHeld(int note)
    {
        removeHeld(note);
        if (numHeld_ < kMaxHeld) held_[numHeld_++] = note;
    }
    void removeHeld(int note)
    {
        for (int i = 0; i < numHeld_; ++i)
            if (held_[i] == note)
            {
                for (int k = i; k + 1 < numHeld_; ++k) held_[k] = held_[k + 1];
                --numHeld_;
                return;
            }
    }

    // Build the note list for the arpeggio (sorted, with octaves) into arpNotes_.
    int buildArpNotes()
    {
        int base[kMaxHeld];
        int nb = 0;
        if (p_.arpChord == 0)
        {
            for (int i = 0; i < numHeld_; ++i) base[nb++] = held_[i];
            for (int i = 1; i < nb; ++i)       // insertion sort
            {
                const int k = base[i]; int j = i - 1;
                while (j >= 0 && base[j] > k) { base[j + 1] = base[j]; --j; }
                base[j + 1] = k;
            }
        }
        else if (numHeld_ > 0)
        {
            const int root = held_[numHeld_ - 1];
            for (int i = 0; i < kChordSize[p_.arpChord]; ++i) base[nb++] = root + kChords[p_.arpChord][i];
        }
        int n = 0;
        for (int o = 0; o < p_.arpOctaves; ++o)
            for (int i = 0; i < nb && n < kMaxArpNotes; ++i)
                arpNotes_[n++] = mpc::clamp(base[i] + 12 * o, 0, 127);
        return n;
    }

    void arpApplyStep()
    {
        const int n = buildArpNotes();
        if (n == 0) return;
        int idx = 0;
        switch (p_.arpMode)
        {
            case 1: idx = arpPos_ % n; break;
            case 2: idx = n - 1 - (arpPos_ % n); break;
            case 3:
                if (n > 1) { const int cycle = 2 * n - 2; const int p = arpPos_ % cycle; idx = p < n ? p : cycle - p; }
                break;
            default:
                arpRandom_ = arpRandom_ * 1664525u + 1013904223u;
                idx = (int)((arpRandom_ >> 16) % (uint32_t)n);
                break;
        }
        voices_[0].note = arpNotes_[idx];
        controlTick_ = 0;   // new pitch right away (gate stays open: classic chip arp)
    }

    // ---------------------------------------------------------------------
    // 2.0 tracker (data and row clock in tracker.h): rows, effects, editing, screen
    // ---------------------------------------------------------------------
    static constexpr int kMaxTrkEvents = 32;   // row starts per block (8 rows per beat at 300 BPM: < 1)

    // 2.8.1: is there any cell in the tracker? Looks at the pattern shown and one more per block, so it costs next to nothing.
    void musicTick()
    {
        blankAt_ = (blankAt_ + 1) % trk::kSlots;
        if (!pattern_.slotBlank(mpc::clamp(pattern_.edit(), 0, trk::kSlots - 1)) || !pattern_.slotBlank(blankAt_)) { hasMusic_ = true; blankRun_ = 0; }
        else if (blankRun_ < trk::kSlots) ++blankRun_;
        else hasMusic_ = false;
    }

    // Stops the pattern: forget the effects; optionally let its notes ring out (release).
    void trkStopRuntime(bool releaseVoices = false)
    {
        clock_.stop();
        trkRunning_ = false;
        playRow_ = -1;
        playSlot_ = playPos_ = -1;
        digi_.stop(); digiFx_ = 0; digiVal_ = 0; digiCol_ = 0; digiSlide_ = 0.0f;   // 2.8
        for (int c = 0; c < trk::kVoices; ++c)
        {
            colWave_[c] = 0; colPw_[c] = -1; fxType_[c] = trk::kFxNone; fxVal_[c] = 0; arpPhase_[c] = 0;
            slide_[c] = 0.0f; arpOff_[c] = 0;
        }
        if (releaseVoices)
            for (Voice& v : voices_)
                if (v.trk)
                {
                    if (v.gate && v.drum < 0) { v.gate = false; v.env.state = ChipEnvelope::Release; }
                    v.trk = false;
                }
    }

    // One row starts (at sample `frame` of the block): notes, note offs, waveforms and effects of voices 1-3.
    // 2.4: absRow = song row from the start; with Song on (and an order list) the order says which
    // pattern plays, otherwise the edited pattern loops.
    bool trkSongOn() const { return songIdx_ >= 0 && getInt(songIdx_) > 0 && pattern_.orderLength() > 0; }
    void trkPlayRow(long long absRow, int frame)
    {
        (void)frame;
        const int row = trk::patternRow(absRow);
#ifdef WAVECHIP_TEST_HOOKS
        if (dbgTrigN_ < 64) { dbgTrigFrame_[dbgTrigN_] = frame; dbgTrigRow_[dbgTrigN_] = row; ++dbgTrigN_; }
#endif
        int slot = pattern_.edit();
        playPos_ = -1;
        if (trkSongOn())
        {
            const int s = pattern_.slotForRow(absRow);
            if (s >= 0) { slot = s; playPos_ = pattern_.positionForRow(absRow); }
        }
        playSlot_ = slot;
        playRow_ = row;
        // 2.10.3: a row is rarely a whole number of ticks long. The rest of the last one still counts for the
        // slides, else every slide ended short of its note and by a different amount at each tempo.
        const float rest = trkRunning_ && framePeriod_ > 0 ? mpc::clamp(1.0f - (float)trkTickCount_ / (float)framePeriod_, 0.0f, 1.0f) : 0.0f;
        for (int c = 0; c < trk::kVoices; ++c)
        {
            if (!voices_[c].trk || (fxType_[c] != trk::kFxSlideUp && fxType_[c] != trk::kFxSlideDown)) continue;
            slide_[c] = mpc::clamp(slide_[c] + (fxType_[c] == trk::kFxSlideUp ? rest : -rest) * (float)fxVal_[c] * (1.0f / 32.0f), -48.0f, 48.0f);
        }
        trkTickCount_ = framePeriod_;   // effect ticks start with the row
        const int liveSkip = absRow == liveSkipRow_ ? liveSkipCol_ : -1;   // 2.9: played live just before
        liveSkipRow_ = -1;
        {   // 2.8: the DIGI column. A note without a number plays the column's last sound.
            const trk::Cell d = pattern_.getAt(slot, row, trk::kDigi);
            digiFx_ = d.fx; digiVal_ = d.val;
            if (d.ins > 0) digiCol_ = d.ins;
            if (d.note == trk::kNoteOff) digi_.stop();
            else if (d.note >= trk::kNoteFirst && liveSkip != trk::kDigi)
            {
                digiSlide_ = 0.0f;
                digi_.start(digis_, digiCol_ > 0 ? digiCol_ : 1, (float)trk::midiForNote(d.note), sr_);
            }
            if (d.fx == trk::kFxVolume) digi_.setGain((float)d.val / 255.0f);
        }
        for (int c = 0; c < trk::kVoices; ++c)
        {
            const trk::Cell cell = pattern_.getAt(slot, row, c);
            Voice& v = voices_[c];
            fxType_[c] = cell.fx;
            fxVal_[c] = cell.val;
            arpPhase_[c] = 0;
            if (cell.wave > 0) colWave_[c] = cell.wave;            // the column keeps its waveform
            if (cell.fx == trk::kFxPulse) colPw_[c] = cell.val;     // ... and its pulse width
            if (cell.note == trk::kNoteOff)
            {
                if (v.trk && v.gate && v.drum < 0) { v.gate = false; v.env.state = ChipEnvelope::Release; }
            }
            else if (cell.note >= trk::kNoteFirst && c != liveSkip)
            {
                const int m = trk::midiForNote(cell.note);
                // 2.10.4: a note with "Slide Up 00" is tied: the sounding instrument goes on at the new pitch, no new attack
                if (cell.ins > 0 && cell.fx == trk::kFxSlideUp && cell.val == 0 && v.trk && v.drum < 0 && v.ins == cell.ins && v.active())
                {
                    v.note = v.keyNote = m;
                    v.glideNote = lastNote_ = (float)m;
                }
                else if (cell.ins > 0) { startVoice(v, m, 1.0f); insStart(v, cell.ins); }   // 2.2: an instrument
                else if (p_.drumKit) startDrumOn(v, m, 1.0f);   // Drum Kit on: the column plays chip drums
                else                 startVoice(v, m, 1.0f);
                v.trk = true;
                v.mixCol = c;   // 2.8: keeps the column's volume until it has rung out
            }
            if (!v.trk) continue;
            if (cell.note >= trk::kNoteFirst) slide_[c] = 0.0f;   // a new note starts on its own pitch
            arpOff_[c] = 0;                                        // an arpeggio starts on the note itself
            v.trkPitch = slide_[c];
            if (v.ins > 0)
            {
                // 2.2: an instrument plays its own table; a waveform in the cell replaces it from that
                // row on (until the next note), "Pulse W" sets the instrument's width
                if (cell.note >= trk::kNoteFirst) v.trkWave = cell.wave;
                else if (cell.wave > 0) v.trkWave = cell.wave;
                if (cell.fx == trk::kFxPulse) v.insPw = (float)cell.val;
                if (cell.fx == trk::kFxVolume) v.velGain = (float)cell.val / 255.0f;
                controlTick_ = 0;
                continue;
            }
            v.trkWave = colWave_[c];
            v.trkPw = colPw_[c];
            if (cell.fx == trk::kFxVolume) v.velGain = (float)cell.val / 255.0f;
            controlTick_ = 0;
        }
    }

    // Effects, once per 1/50 s while the tracker plays (like the players of 8-bit game music).
    void trkFxTick()
    {
        if (digiFx_ == trk::kFxSlideUp || digiFx_ == trk::kFxSlideDown)   // 2.8
        {
            digiSlide_ += (digiFx_ == trk::kFxSlideUp ? 1.0f : -1.0f) * (float)digiVal_ * (1.0f / 32.0f);
            digiSlide_ = mpc::clamp(digiSlide_, -48.0f, 48.0f);
            digi_.setPitch(digiSlide_);
        }
        for (int c = 0; c < trk::kVoices; ++c)
        {
            Voice& v = voices_[c];
            if (!v.trk) continue;
            const int val = fxVal_[c];
            switch (fxType_[c])
            {
                // slides stay where they got to (until the next note); the arpeggio steps around that pitch
                case trk::kFxSlideUp:   slide_[c] = std::fmin(slide_[c] + (float)val * (1.0f / 32.0f), 48.0f);  break;
                case trk::kFxSlideDown: slide_[c] = std::fmax(slide_[c] - (float)val * (1.0f / 32.0f), -48.0f); break;
                case trk::kFxArp:
                    arpPhase_[c] = (arpPhase_[c] + 1) % 3;
                    arpOff_[c] = arpPhase_[c] == 0 ? 0 : arpPhase_[c] == 1 ? (val >> 4) : (val & 15);
                    break;
                default: break;
            }
            v.trkPitch = slide_[c] + (float)arpOff_[c];
        }
        controlTick_ = 0;
    }

    // Track Rec: a played note goes into the cursor cell, then the cursor moves Edit Step rows down.
    void trkRecordNote(int midiNote)
    {
        trk::Cell c = pattern_.get(curRow_, curVoice_);
        c.note = (uint8_t)trk::noteForMidi(midiNote);
        c.ins = (uint8_t)(curVoice_ == trk::kDigi ? curDigi() : mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1));   // 2.2.1
        editCell(curRow_, curVoice_, c);
        curRow_ = (curRow_ + mpc::clamp(getInt(kTrkStep), 0, 8)) % trk::kRows;
        trkMidiMoved_ = true;
    }

    // 2.9 live recording: REC on while the MPC plays. The note goes into the cursor's column, in the row
    // nearest to the moment it was played (a little early counts for the next row). If that row has not
    // started yet, the tracker leaves out this one note when it gets there: it already sounds.
    void trkLiveNote(int midiNote)
    {
        const double pos = liveRowPos_ + liveRowInc_ * (double)midiFrame_;
        const long long absRow = (long long)std::floor(pos + 0.5);
        const int row = trk::patternRow(absRow);
        const int edit = pattern_.edit();
        int slot = edit;
        if (trkSongOn()) { const int s = pattern_.slotForRow(absRow); if (s >= 0) slot = s; }
        if (slot != edit) pattern_.setEdit(slot);
        trk::Cell c = pattern_.get(row, curVoice_);
        c.note = (uint8_t)trk::noteForMidi(midiNote);
        c.ins = (uint8_t)(curVoice_ == trk::kDigi ? curDigi() : mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1));
        editCell(row, curVoice_, c);
        if (slot != edit) pattern_.setEdit(edit);
        if (absRow > clock_.lastRow) { liveSkipRow_ = absRow; liveSkipCol_ = curVoice_; }
        liveNote_ = midiNote; liveNoteCol_ = curVoice_; liveNoteRow_ = absRow;   // for the note off
        curRow_ = row;
        trkMidiMoved_ = true;
    }

    // 2.9: letting go of the note recorded live last writes a note off (===) into the nearest row.
    // A short tap (let go before the next row) writes nothing, so drum hits stay single cells; a note
    // already in that row is kept; a newer note in the column (legato) means no note off at all.
    void trkLiveOff(int midiNote)
    {
        if (midiNote != liveNote_) return;
        const int col = liveNoteCol_;
        const long long noteRow = liveNoteRow_;
        liveNote_ = -1;
        if (!trkRunning_ || playRow_ < 0 || rast(kTrkRec, 2) != 1) return;
        const double pos = liveRowPos_ + liveRowInc_ * (double)midiFrame_;
        const long long absRow = (long long)std::floor(pos + 0.5);
        if (absRow <= noteRow || absRow - noteRow >= trk::kRows) return;
        const int row = trk::patternRow(absRow);
        const int edit = pattern_.edit();
        int slot = edit;
        if (trkSongOn()) { const int s = pattern_.slotForRow(absRow); if (s >= 0) slot = s; }
        if (slot != edit) pattern_.setEdit(slot);
        trk::Cell c = pattern_.get(row, col);
        if (c.note == 0)
        {
            c.note = (uint8_t)trk::kNoteOff; c.ins = 0;
            editCell(row, col, c);
            trkMidiMoved_ = true;
        }
        if (slot != edit) pattern_.setEdit(edit);
    }

    // 2.9: every edit of a cell goes through here, so UNDO can take it back. knob: turned with a knob or
    // picked with the arrows; such edits of the same cell merge into one step until the cursor moves.
    void editCell(int row, int voice, const trk::Cell& c, bool knob = false)
    {
        const trk::Cell old = pattern_.get(row, voice);
        if (trk::pack(old) == trk::pack(c)) return;
        const int slot = pattern_.edit();
        const UndoStep& last = undo_[(undoNext_ + kUndoMax - 1) % kUndoMax];
        const bool merge = knob && undoMerge_ && undoCount_ > 0 && last.knob && last.slot == slot
                           && last.row == row && last.voice == voice;
        if (!merge)
        {
            UndoStep& s = undo_[undoNext_];
            s.slot = (uint8_t)slot; s.row = (uint8_t)row; s.voice = (uint8_t)voice; s.knob = knob ? 1 : 0; s.old = old;
            s.kind = kStepCell;
            undoNext_ = (undoNext_ + 1) % kUndoMax;
            if (undoCount_ < kUndoMax) ++undoCount_;
        }
        undoMerge_ = knob;
        pattern_.set(row, voice, c);
    }

    void clearUndo() { undoCount_ = 0; undoMerge_ = false; }

    // 2.9: CLEAR PATTERN (song = false: the pattern shown) or CLEAR SONG (all patterns and the order
    // list). The patterns before go into clearSnap_ (made in the constructor), so one UNDO brings them back.
    void clearGrid(bool song)
    {
        if (!song && pattern_.slotBlank(pattern_.edit())) return;
        if (song && pattern_.blank()) return;
        for (int k = 0; k < kUndoMax; ++k)   // one snapshot: older clears can no longer be undone
            if (undo_[k].kind == kStepPattern || undo_[k].kind == kStepSong) undo_[k].kind = kStepDead;
        trk::SongData& s = *clearSnap_;
        const int edit = pattern_.edit();
        if (song)
        {
            for (int k = 0; k < trk::kSlots; ++k) pattern_.copySlot(k, s.cells + k * trk::kSlotCells, s.digi + k * trk::kRows);
            for (int p = 0; p < trk::kOrderMax; ++p) s.order[p] = (uint8_t)pattern_.orderAt(p);
            s.loop = pattern_.loop();
            pattern_.clear();
            pattern_.setEdit(edit);
        }
        else
        {
            pattern_.copySlot(edit, s.cells + edit * trk::kSlotCells, s.digi + edit * trk::kRows);
            static const uint32_t zero[trk::kSlotCells] = {};
            pattern_.loadSlot(edit, zero, zero);
        }
        UndoStep& u = undo_[undoNext_];
        u.slot = (uint8_t)edit; u.row = (uint8_t)curRow_; u.voice = (uint8_t)curVoice_; u.knob = 0;
        u.kind = song ? kStepSong : kStepPattern;
        undoNext_ = (undoNext_ + 1) % kUndoMax;
        if (undoCount_ < kUndoMax) ++undoCount_;
        undoMerge_ = false;
    }

    int curDigi() const { const int i = getInt(curDigiIdx_); return i > 0 && digis_.get(i) != nullptr ? i : 1; }   // 2.8

    // Display and touch values: written by the plugin, sent to the host only when they change.
    void setShown(int idx, int value)
    {
        if (getInt(idx) != value) { set(idx, (float)value); notifyHostParameterChanged(idx); }
    }

    // Once per block: taps, knob turns and buttons arrive as parameter changes. Work out what the
    // user did (moved the cursor, edited the cell, pressed note off / clear), then write the cursor
    // back to all its parameters and load the cursor cell into the editing knobs.
    void trkUiSync()
    {
        // 2.1.3: which touch buttons were pressed since the last block (their value flipped)
        for (int i = 0; i < kNumTog; ++i)
        {
            const int t = getInt(kTrkTog0 + i);
            togPressed_[i] = !togBaseline_ && t != togLast_[i];
            togLast_[i] = t;
        }
        // 2.2.1: the current instrument (arrows) and the pink digits of the cells
        bool curPress[2];
        for (int i = 0; i < 2; ++i)
        {
            const int t = getInt(kTrkCurTog0 + i);
            curPress[i] = !togBaseline_ && t != curTogLast_[i];
            curTogLast_[i] = t;
        }
        bool pagePress[2];
        for (int i = 0; i < 2; ++i)
        {
            const int t = getInt(kTrkPageTog0 + i);
            pagePress[i] = !togBaseline_ && t != pageTogLast_[i];
            pageTogLast_[i] = t;
        }
        int insTap = -1;
        for (int k = 0; k < trk::kViewCells; ++k)
        {
            const int t = getInt(kTrkInsTap0 + k);
            if (!togBaseline_ && t != insTapLast_[k]) insTap = k;
            insTapLast_[k] = t;
        }
        int cellTap = -1;
        for (int k = 0; k < trk::kViewCells; ++k)
        {
            const int t = getInt(kTrkCellTap0 + k);
            if (!togBaseline_ && t != cellTapLast_[k]) cellTap = k;
            cellTapLast_[k] = t;
        }
        int digiTap = -1, digiNumTap = -1;   // 2.8
        for (int k = 0; k < trk::kViewRows; ++k)
        {
            const int t = getInt(digi0_[5] + k), j = getInt(digi0_[6] + k);
            if (!togBaseline_ && t != digiTapLast_[k]) digiTap = k;
            if (!togBaseline_ && j != digiNumLast_[k]) digiNumTap = k;
            digiTapLast_[k] = t; digiNumLast_[k] = j;
        }
        for (int i = 0; i < 6; ++i)   // 2.4.1: title bar arrows of the song mode
        {
            const int t = getInt(songTog0_ + i);
            songPress_[i] = !togBaseline_ && t != songTogLast_[i];
            songTogLast_[i] = t;
        }
        {   // 2.4.5 HELP: the "?" button flips "Help" itself; when help comes on, the intro is shown
            const int h = getInt(helpIdx_) != 0 ? 1 : 0;
            if (h == 1 && helpPrev_ == 0) { setShown(helpTopicIdx_, 0); setShown(insHelpIdx_, 0); }
            helpPrev_ = h;
        }
        bool undoPress = false;   // 2.9: UNDO and the one REC button (flips Track Rec)
        {
            const int u = getInt(tapUndoIdx_), r = getInt(tapRecIdx_);
            undoPress = !undoBase_ && u != undoTapLast_;
            const bool recPress = !undoBase_ && r != recTapLast_;
            undoTapLast_ = u; recTapLast_ = r;
            if (clearBase_) { setShown(clearAskIdx_, 0); clearBase_ = false; }   // like LOAD: no question at the start
            undoBase_ = false;
            if (recPress) setShown(kTrkRec, rast(kTrkRec, 2) == 1 ? 0 : kRastSteps - 1);
        }
        for (int k = 0; k < trk::kCols; ++k) mixKeep_[k] = getInt(mix0_ + k);   // 2.8
        trkKeep_ = rast(kTrkOn, 2);   // 2.8.1
        if (cellTap >= 0 || insTap >= 0 || digiTap >= 0 || digiNumTap >= 0) setShown(mixerIdx_, 0);   // back to EDIT CELL
        int digi = curDigi();
        bool digiPick = false;
        // 2.8: in DIGI the field INSTRUMENT picks the sound: heard at once, and the cell gets it. 2.10: with the
        // data wheel or the list ("Cur Digi" itself changes; numbers without a sound are skipped)
        const int digiNow = getInt(curDigiIdx_);
        const bool digiTurn = !togBaseline_ && uiDigi_ > 0 && digiNow != uiDigi_;
        if (curVoice_ == trk::kDigi && (curPress[0] || curPress[1] || digiTurn))
        {
            if (!digiTurn) digi = digis_.step(digi, curPress[0] ? -1 : 1);
            else if (digis_.get(digiNow) != nullptr) digi = digiNow;
            else digi = digis_.step(mpc::clamp(digiNow, 1, trk::kNumDigis - 1), digiNow < uiDigi_ ? -1 : 1);
            curPress[0] = curPress[1] = false;
            digiPick = true;
            const trk::DigiData* d = digis_.get(digi);
            if (!trkRunning_ && d != nullptr) digi_.start(digis_, digi, (float)d->root, sr_);
        }
        int cur = mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1);
        if (curPress[0]) cur = cur <= 0 ? trk::kNumIns - 1 : cur - 1;
        if (curPress[1]) cur = cur >= trk::kNumIns - 1 ? 0 : cur + 1;
        setShown(kTrkCurIns, cur);
        if (!togBaseline_ && cur != uiCurIns_ && cur > 0) setShown(kInsSel, cur);   // INSTR shows it too
        uiCurIns_ = cur;
        togBaseline_ = false;
        const int cell   = mpc::clamp(getInt(kTrkCell), 0, trk::kViewCells - 1);
        const int row    = mpc::clamp(getInt(kTrkRow), 0, trk::kRows - 1);
        const int voice  = rast(kTrkVoice, trk::kCols);
        int page = mpc::clamp(getInt(kTrkPage), 0, trk::kPages - 1);
        if (pagePress[0]) page = (viewPage_ + trk::kPages - 1) % trk::kPages;   // 2.2.1 arrows, round the 4 pages
        if (pagePress[1]) page = (viewPage_ + 1) % trk::kPages;
        const int note   = getInt(kTrkNote), wave = getInt(kTrkWave), fx = getInt(kTrkFx), val = getInt(kTrkVal);
        int action = togPressed_[0] ? 1 : togPressed_[1] ? 2 : getInt(kTrkAction);
        // 2.9: CLR twice within 0.8 s: the first tap's cell comes back and "CLEAR THE GRID?" opens
        bool clearOpen = false;
        if (clrAge_ < (1 << 30)) clrAge_ += trkBlockFrames_;
        if (togPressed_[1])
        {
            if (clrAge_ < (int)(0.8 * sr_))
            {
                action = 0;
                clearOpen = true;
                clrAge_ = 1 << 30;                // a third tap starts afresh
            }
            else clrAge_ = 0;
        }
        // while the pattern plays, the page follows the playing row
        // 2.9: with REC on too, since notes then go into the playing row (live recording)
        const bool follow = trkRunning_ && playRow_ >= 0;
        bool moved = false;
        // 2.4 song mode: Pattern picks the pattern shown and edited; Song moves the cursor in the
        // order list (Off = song mode off) and Pos Pattern sets the pattern at that position.
        // While the song plays (Track Rec off) all three follow the playing position.
        {
            // 2.4.1 arrows: they turn the three values like the Q-Links would
            if (songPress_[0] || songPress_[1])
                setShown(patIdx_, (mpc::clamp(getInt(patIdx_), 0, trk::kSlots - 1) + (songPress_[0] ? trk::kSlots - 1 : 1)) % trk::kSlots);
            if (songPress_[2] || songPress_[3])
                setShown(songIdx_, mpc::clamp(getInt(songIdx_) + (songPress_[2] ? -1 : 1), 0, trk::kOrderMax));
            if ((songPress_[4] || songPress_[5]) && getInt(songIdx_) > 0)
                setShown(posPatIdx_, (mpc::clamp(getInt(posPatIdx_), 0, trk::kSlots) + (songPress_[4] ? trk::kSlots : 1))
                                     % (trk::kSlots + 1));
            const int pat    = mpc::clamp(getInt(patIdx_), 0, trk::kSlots - 1);
            const int song   = mpc::clamp(getInt(songIdx_), 0, trk::kOrderMax);
            const int posPat = mpc::clamp(getInt(posPatIdx_), 0, trk::kSlots);
            if (trkResync_)
            {
                pattern_.setEdit(pat);
                if (song > 0) setShown(posPatIdx_, pattern_.orderAt(song - 1));
            }
            else
            {
                if (pat != uiPat_) { pattern_.setEdit(pat); moved = true; }
                if (song != uiSong_) { if (song > 0) setShown(posPatIdx_, pattern_.orderAt(song - 1)); }
                else if (posPat != uiPosPat_ && song > 0) pattern_.setOrder(song - 1, posPat);
            }
            if (follow && trkSongOn() && playSlot_ >= 0 && playPos_ >= 0)
            {
                if (playSlot_ != pattern_.edit()) { pattern_.setEdit(playSlot_); setShown(patIdx_, playSlot_); moved = true; }
                if (song != playPos_ + 1)
                {
                    setShown(songIdx_, playPos_ + 1);
                    setShown(posPatIdx_, pattern_.orderAt(playPos_));
                }
            }
            uiPat_ = getInt(patIdx_); uiSong_ = getInt(songIdx_); uiPosPat_ = getInt(posPatIdx_);
        }
        if (trkResync_)   // after a load: take the saved cursor, show its cell
        {
            curRow_ = row; curVoice_ = voice; moved = true;
            trkResync_ = false; trkMidiMoved_ = false;
        }
        else
        {
            if (cell != uiCell_)
            {
                curRow_ = viewPage_ * trk::kViewRows + cell / trk::kVoices; curVoice_ = cell % trk::kVoices; moved = true;
            }
            else if (row != uiRow_ || voice != uiVoice_) { curRow_ = row; curVoice_ = voice; moved = true; }
            else if (page != uiPage_ && !follow)
            {
                curRow_ = page * trk::kViewRows + curRow_ % trk::kViewRows; moved = true;
            }
            if (trkMidiMoved_) { moved = true; trkMidiMoved_ = false; }
            if (cellTap >= 0 && insTap < 0)   // 2.2.1: a cell tapped: the cursor goes there
            {
                curRow_ = viewPage_ * trk::kViewRows + cellTap / trk::kVoices; curVoice_ = cellTap % trk::kVoices;
                moved = true;
            }
            if (insTap >= 0)   // 2.2.1: a pink digit: the cursor goes there and the cell gets the current instrument
            {
                curRow_ = viewPage_ * trk::kViewRows + insTap / trk::kVoices; curVoice_ = insTap % trk::kVoices;
                trk::Cell c = pattern_.get(curRow_, curVoice_);
                c.ins = (uint8_t)cur;
                editCell(curRow_, curVoice_, c);
                moved = true;
            }
            if (digiTap >= 0 || digiNumTap >= 0)   // 2.8: the same in the DIGI column
            {
                curRow_ = viewPage_ * trk::kViewRows + (digiNumTap >= 0 ? digiNumTap : digiTap); curVoice_ = trk::kDigi;
                trk::Cell c = pattern_.get(curRow_, curVoice_);
                if (digiNumTap >= 0) { c.ins = (uint8_t)digi; editCell(curRow_, curVoice_, c); }
                else if (digis_.get(c.ins) != nullptr) digi = c.ins;   // the box shows the sound of the cell
                moved = true;
            }
            if (digiPick && !moved)
            {
                trk::Cell c = pattern_.get(curRow_, curVoice_);
                if (c.ins > 0) { c.ins = (uint8_t)digi; editCell(curRow_, curVoice_, c, true); moved = true; }
            }
            const int ins = getInt(kTrkIns);   // 2.2
            if (!moved && (note != uiNote_ || wave != uiWave_ || fx != uiFx_ || val != uiVal_ || ins != uiIns_))
            {
                trk::Cell c = pattern_.get(curRow_, curVoice_);
                if (note != uiNote_)   // 2.2.1: an entered note gets the current instrument
                {
                    c.note = (uint8_t)mpc::clamp(note, 0, trk::kNumNotes - 1);
                    c.ins = (uint8_t)(c.note < trk::kNoteFirst ? 0 : curVoice_ == trk::kDigi ? digi : cur);
                }
                if (wave != uiWave_) c.wave = (uint8_t)mpc::clamp(wave, 0, trk::kNumWaves - 1);
                if (fx != uiFx_)     c.fx   = (uint8_t)mpc::clamp(fx, 0, trk::kNumFx - 1);
                if (val != uiVal_)   c.val  = (uint8_t)mpc::clamp(val, 0, 255);
                if (ins != uiIns_)   c.ins  = (uint8_t)mpc::clamp(ins, 0, trk::kNumIns - 1);
                if (curVoice_ == trk::kDigi)   // 2.8: no waveform there
                {
                    if (c.wave != 0) { c.wave = 0; setShown(kTrkWave, 0); }
                    if (digis_.get(c.ins) != nullptr) digi = c.ins;
                }
                editCell(curRow_, curVoice_, c, true);
                setShown(kTrkIns, c.ins);
                setShown(mixerIdx_, 0);   // 2.8: the knob that was turned shows again
                uiNote_ = note; uiWave_ = getInt(kTrkWave); uiFx_ = fx; uiVal_ = val; uiIns_ = c.ins;
            }
            if (action == 1)        // note off, then on to the next row like a recorded note
            {
                trk::Cell c = pattern_.get(curRow_, curVoice_);
                c.note = trk::kNoteOff;
                editCell(curRow_, curVoice_, c);
                curRow_ = (curRow_ + mpc::clamp(getInt(kTrkStep), 0, 8)) % trk::kRows;
                moved = true;
            }
            else if (action == 2)   // clear the cell
            {
                const int before = undoCount_, next = undoNext_;
                editCell(curRow_, curVoice_, trk::Cell());
                clrPushed_ = undoNext_ != next || undoCount_ != before;
                clrCount_ = undoCount_;
                moved = true;
            }
            if (clearOpen)   // the second tap of a double tap
            {
                if (clrPushed_ && undoCount_ == clrCount_ && undoCount_ > 0) undoPress = true;   // the cell back
                clrPushed_ = false;
                if (getInt(loadAskIdx_) == 0 && getInt(fileDelAskIdx_) == 0)
                {
                    int used = 0;
                    for (int k = 0; k < trk::kSlots; ++k) if (!pattern_.slotBlank(k)) ++used;
                    setShown(clearPatIdx_, pattern_.edit());
                    setShown(clearUsedIdx_, used);
                    setShown(clearAskIdx_, 1);
                    clearAsked_ = true;
                }
            }
            {   // the answer: PATTERN (2), SONG (3); NO sets Off itself. Only to a question the plugin asked:
                // a value from elsewhere (a project, the host) never clears anything.
                const int ca = getInt(clearAskIdx_);
                if (ca == 0) clearAsked_ = false;
                if ((ca == 2 || ca == 3) && clearAsked_)
                {
                    clearAsked_ = false;
                    setShown(clearAskIdx_, 0);
                    clearGrid(ca == 3);
                    if (ca == 3) { setShown(songIdx_, 0); uiSong_ = 0; }   // no order list left: SONG -
                    moved = true;
                }
                else if (ca == 1 && clearAsked_ && (getInt(loadAskIdx_) != 0 || getInt(fileDelAskIdx_) != 0)) setShown(clearAskIdx_, 0);
            }
            if (undoPress)   // 2.9: the last edit back; the cursor goes to that cell
            {
                while (undoCount_ > 0 && undo_[(undoNext_ + kUndoMax - 1) % kUndoMax].kind == kStepDead)
                {
                    undoNext_ = (undoNext_ + kUndoMax - 1) % kUndoMax;
                    --undoCount_;
                }
            }
            if (undoPress && undoCount_ > 0)
            {
                undoNext_ = (undoNext_ + kUndoMax - 1) % kUndoMax;
                --undoCount_;
                const UndoStep& s = undo_[undoNext_];
                const trk::SongData& snap = *clearSnap_;
                if (s.kind == kStepSong)
                {
                    pattern_.loadSong(snap);
                }
                else if (s.kind == kStepPattern)
                    pattern_.loadSlot(s.slot, snap.cells + s.slot * trk::kSlotCells, snap.digi + s.slot * trk::kRows);
                if (s.slot != pattern_.edit())
                {
                    pattern_.setEdit(s.slot);
                    setShown(patIdx_, s.slot);
                    uiPat_ = s.slot;
                }
                if (s.kind == kStepCell) pattern_.set(s.row, s.voice, s.old);
                curRow_ = s.row; curVoice_ = s.voice;
                moved = true;
            }
        }
        if (getInt(kTrkAction) != 0) setShown(kTrkAction, 0);   // the old buttons are momentary
        if (trkFileSync()) moved = true;

        viewPage_ = (follow && playSlot_ == pattern_.edit() ? playRow_ : curRow_) / trk::kViewRows;
        setShown(kTrkRow, curRow_);
        if (voice != curVoice_) setShown(kTrkVoice, curVoice_);
        setShown(kTrkPage, viewPage_);
        setShown(curDigiIdx_, digi);   // 2.8
        uiDigi_ = digi;
        if (curRow_ / trk::kViewRows == viewPage_ && curVoice_ < trk::kVoices)
            setShown(kTrkCell, (curRow_ % trk::kViewRows) * trk::kVoices + curVoice_);
        if (moved)
        {
            const trk::Cell c = pattern_.get(curRow_, curVoice_);
            setShown(kTrkNote, c.note); setShown(kTrkWave, c.wave); setShown(kTrkFx, c.fx); setShown(kTrkVal, c.val);
            setShown(kTrkIns, c.ins);
            uiNote_ = c.note; uiWave_ = c.wave; uiFx_ = c.fx; uiVal_ = c.val; uiIns_ = c.ins;
        }
        uiCell_ = mpc::clamp(getInt(kTrkCell), 0, trk::kViewCells - 1);
        uiRow_ = curRow_; uiVoice_ = curVoice_; uiPage_ = viewPage_;
        if (moved) undoMerge_ = false;                       // 2.9: a knob turn on the next cell is a new step
        {   // a pure display: always what the history holds (a restored project value is corrected)
            const int av = undoCount_ > 0 ? 1 : 0;
            if (getInt(undoAvailIdx_) != av) setShown(undoAvailIdx_, av);
        }
    }

    // 2.1: LOAD / SAVE buttons and the answers of the file worker (pattern_file.h). The files
    // are read and written on the worker's thread; here only requests go out and results come
    // in (a loaded pattern is 192 numbers to copy). Returns true if a pattern was loaded.
    bool trkFileSync()
    {
        int file = getInt(kTrkFile);
        int act = togPressed_[2] ? 1 : togPressed_[3] ? 2 : getInt(kTrkFileAct);
        bool loaded = false;
        const int movedTo = files_.listMoved();   // the list changed: keep the same file selected
        if (movedTo >= 0)
        {
            file = movedTo;
            set(kTrkFile, (float)file); notifyHostParameterChanged(kTrkFile);   // the name may have changed
        }
        const int step = togPressed_[4] ? 1 : togPressed_[5] ? 2 : getInt(kTrkFileStep);   // the arrows
        // 2.8.3: after loading a project the file saved with it is chosen again once the list holds it
        // (a USB stick comes a few seconds after the start); not there in time: the first entry
        if (fileWantLeft_ > 0)
        {
            const int at = files_.indexOf(fileWant_);
            if (step != 0) fileWantLeft_ = 0;   // the player picks one himself
            else if (at >= 0 || (fileWantLeft_ -= std::max(1, trkBlockFrames_)) <= 0)
            {
                fileWantLeft_ = 0;
                const int to = at >= 0 ? at : 0;
                if (to != file) { file = to; set(kTrkFile, (float)file); notifyHostParameterChanged(kTrkFile); }
                uiFile_ = file;
            }
        }
        if (step != 0)
        {
            const int n = files_.count();
            if (n > 0)
            {
                file = (((file % n) + n) % n + (step == 1 ? n - 1 : 1)) % n;
                setShown(kTrkFile, file);
            }
            if (getInt(kTrkFileStep) != 0) setShown(kTrkFileStep, 0);
        }
        if (fileBaseline_) { uiFile_ = file; fileBaseline_ = false; setShown(loadAskIdx_, 0); }
        if (file != uiFile_ && !files_.busy() && fileMsgPending_ == 0) setShown(kTrkFileMsg, 0);
        // 2.4.3: LOAD replaces the pattern or the whole song, so it asks first when the tracker holds
        // anything; YES loads, NO (or picking another file) forgets the question
        int askAct = 0;
        const int ask = getInt(loadAskIdx_);   // 0 Off, 1 Ask (set here), 2 Yes (set by the YES button)
        if (ask == 2 || ask == 4) { askAct = ask == 2 ? 1 : 2; setShown(loadAskIdx_, 0); }
        else if ((ask == 1 || ask == 3) && file != uiFile_) setShown(loadAskIdx_, 0);
        uiFile_ = file;
        files_.setSelected(file);
        // 2.9: DEL asks first ("File Del Ask" 1); the question's DELETE sets 2, NO sets 0. Another file,
        // a changed list, LOAD or SAVE close it.
        {
            // 2.11: a folder chosen in the list ("dirSel_"): DEL means all its files ("Dir Del Ask")
            if (movedTo >= 0) dirSel_ = -1;
            if (dirSel_ >= 0 && act == 1) { act = 0; fileMsgPending_ = 4; }   // LOAD needs a file
            const int now = dirSel_ >= 0 ? dirSel_ : file;
            const bool own = files_.ownFile(now);
            if (getInt(fileOwnIdx_) != (own ? 1 : 0)) setShown(fileOwnIdx_, own ? 1 : 0);
            const int t = getInt(fileDelIdx_);
            const bool press = !fileDelBase_ && t != fileDelLast_;
            fileDelLast_ = t;
            // 2.11.1: one question for both ("File Del Ask"); "Dir Del Ask" only picks its picture (1 = folder).
            // The MPC stopped drawing the page half way when the folder had a second set of letters.
            const int dask = getInt(fileDelAskIdx_), kind = dirSel_ >= 0 ? 2 : 1;
            const bool valid = own && now == fileDelFile_ && fileDelOpen_ == kind;
            if (dask == 2)
            {
                setShown(fileDelAskIdx_, 0);
                if (valid && !fileDelBase_)
                {
                    if (kind == 1 ? files_.requestDelete(now) : files_.requestDeleteFolder(now))
                    { setShown(kTrkFileMsg, 1); fileMsgHold_ = (int)(0.4f * sr_); fileMsgPending_ = 0; }
                    else fileMsgPending_ = 4;
                }
            }
            else if (dask == 1 && (fileDelBase_ || movedTo >= 0 || !valid || act != 0 || getInt(loadAskIdx_) != 0))
                setShown(fileDelAskIdx_, 0);
            if (press && own && !files_.busy() && getInt(loadAskIdx_) == 0) { setShown(dirAskIdx_, kind - 1); setShown(fileDelAskIdx_, 1); fileDelFile_ = now; }
            fileDelOpen_ = getInt(fileDelAskIdx_) == 1 ? kind : 0;
            fileDelBase_ = false;
            if (fileDelOpen_ != 0) act = 0;
        }
        // 2.1.2: every press shows yellow for at least 0.4 s, then the result, so a press is
        // always visible (loading the same file again used to change nothing on screen)
        if (fileMsgHold_ > 0) fileMsgHold_ -= trkBlockFrames_;
        if (act == 1 && askAct == 0 && !pattern_.blank())   // something to lose: ask first
        {
            // 2.8.2: with a song in the tracker (or a later pattern shown) the question depends on the file
            if (pattern_.isSong() || pattern_.edit() != 0) { if (files_.requestPeek(file)) peekFile_ = file; }
            else setShown(loadAskIdx_, 1);
            act = 0;
        }
        if (askAct != 0) act = 1;
        if (act == 1 || act == 2)
        {
            bool sent;
            if (act == 1) { sent = files_.requestLoad(file, askAct == 1); if (sent) loadFresh_ = askAct == 1; }
            else sent = files_.requestSave(file, trk::kRowsPerBeat[mpc::clamp(getInt(kTrkSpeed), 0, trk::kNumSpeeds - 1)],
                                           rast(kChip, 2), saveTempo_ = tempoToSave(), mixKeep_);
            if (sent || files_.busy())
            {
                setShown(kTrkFileMsg, 1);
                fileMsgHold_ = (int)(0.4f * sr_);
                fileMsgPending_ = 0;
            }
            else fileMsgPending_ = act == 1 ? 4 : 5;   // nothing to load / no worker
        }
        if (getInt(kTrkFileAct) != 0) setShown(kTrkFileAct, 0);
        switch (files_.poll())
        {
        case trk::FileWorker::kLoaded:
            if (sidLoading_) loadFresh_ = true;   // 2.10: a song from the SID page
            if (files_.isSong())   // 2.4: a song file replaces the whole song and switches song mode on
            {
                pattern_.loadSong(files_.song());
                pattern_.setEdit(0);
                setShown(patIdx_, 0); setShown(songIdx_, 1); setShown(posPatIdx_, pattern_.orderAt(0));
                uiPat_ = 0; uiSong_ = 1; uiPosPat_ = pattern_.orderAt(0);
            }
            else if (loadFresh_)   // 2.8.2: one pattern instead of all there was: pattern 1, no order, Song off
            {
                pattern_.loadSong(files_.song());
                pattern_.setEdit(0);
                setShown(patIdx_, 0); setShown(songIdx_, 0); setShown(posPatIdx_, 0);
                uiPat_ = 0; uiSong_ = 0; uiPosPat_ = 0;
            }
            else pattern_.loadSlot(pattern_.edit(), files_.song().cells, files_.song().digi);   // a pattern: into the edited one
            for (int i = 1; i < trk::kNumIns; ++i)   // 2.2: the instruments and the chip the file names
                if (files_.insMask() >> i & (uint64_t)1) bank_.store(i, files_.ins(i));
            if (files_.chip() >= 0 && rast(kChip, 2) != files_.chip()) setShown(kChip, rastStep(files_.chip(), 2));
            insResync_ = true;
            for (int k = 0; k < trk::kNumSpeeds; ++k)
                if (trk::kRowsPerBeat[k] == files_.rowsPerBeat()) setShown(kTrkSpeed, k);
            // 2.7: the file's tempo. One pattern loaded into a song does not change what the song needs.
            if (files_.isSong() || loadFresh_ || !pattern_.isSong() || songTempo_.load(std::memory_order_relaxed) == 0)
                songTempo_.store(files_.tempo(), std::memory_order_relaxed);
            // 2.8: a song brings its mixer (100 % without a "mix" line); a pattern only into an empty song
            if (files_.isSong() || loadFresh_ || (files_.hasMix() && !pattern_.isSong()))
                for (int k = 0; k < trk::kCols; ++k) { setShown(mix0_ + k, files_.mix(k)); mixKeep_[k] = files_.mix(k); }
            if (sidLoading_)   // 2.10.1: the file the SID page saved is the chosen one now
            {
                sidLoaded(true);
                fileWantLeft_ = 0;
                if (files_.index() >= 0) { uiFile_ = files_.index(); set(kTrkFile, (float)uiFile_); notifyHostParameterChanged(kTrkFile); }
            }
            fileMsgPending_ = 2;
            loaded = true;
            clearUndo();   // 2.9
            break;
        case trk::FileWorker::kSaved:
            uiFile_ = files_.index();
            songTempo_.store(saveTempo_, std::memory_order_relaxed);   // 2.7: what the file now says
            set(kTrkFile, (float)uiFile_); notifyHostParameterChanged(kTrkFile);
            fileMsgPending_ = 3;
            break;
        case trk::FileWorker::kFoundSong:      // 2.8.2: LOAD was pressed with a song in the tracker: now ask
        case trk::FileWorker::kFoundPattern:
            if (file == peekFile_) setShown(loadAskIdx_, files_.foundPattern() ? 3 : 1);
            break;
        case trk::FileWorker::kDeleted:   // 2.9: the next file is chosen now
            uiFile_ = files_.index();
            set(kTrkFile, (float)uiFile_); notifyHostParameterChanged(kTrkFile);
            fileMsgPending_ = 6;   // the plain frame again
            break;
        case trk::FileWorker::kDeleteFailed: fileMsgPending_ = 4; break;
        case trk::FileWorker::kLoadFailed: if (sidLoading_) sidLoaded(false); else fileMsgPending_ = 4; break;
        case trk::FileWorker::kSaveFailed: fileMsgPending_ = 5; break;
        case trk::FileWorker::kInsLoaded:   // 2.6: USER bank
            bank_.store(mpc::clamp(libTarget_, 1, trk::kNumIns - 1), files_.insLoaded());
            insResync_ = true;
            libPend_ = 2;
            break;
        case trk::FileWorker::kInsLoadFailed: libPend_ = 4; break;
        case trk::FileWorker::kInsSaved:    // the USER bank opens on the new sound (insListMoved)
            setShown(libBankIdx_, 1); libBankLast_ = 1;
            libPend_ = 3;
            break;
        case trk::FileWorker::kInsSaveFailed: libPend_ = 5; break;
        case trk::FileWorker::kInsDeleted: libMsg(0, 0); break;
        case trk::FileWorker::kInsDeleteFailed: libPend_ = 5; break;
        default: break;
        }
        if (fileMsgPending_ != 0 && fileMsgHold_ <= 0)
        {
            setShown(kTrkFileMsg, fileMsgPending_ == 6 ? 0 : fileMsgPending_);
            fileMsgPending_ = 0;
        }
        return loaded;
    }

    // The 16 x 3 cells of the shown page (25 times a second): each cell is four pictures (note,
    // waveform + effect, two value digits), each in four looks (plain, playing row, cursor, both).
    void trkViewTick()
    {
        const int speed = mpc::clamp(getInt(kTrkSpeed), 0, trk::kNumSpeeds - 1);
        setShown(kTrkRowView, viewPage_ * trk::kNumSpeeds + speed);
        {   // 2.4.1: bars of 4 beats the MPC sequence needs: the whole song (Song on), else one pattern
            const int len  = getInt(songIdx_) > 0 ? pattern_.orderLength() : 0;
            const int rows = (len > 0 ? len : 1) * trk::kRows;
            const int rpb4 = trk::kRowsPerBeat[speed] * 4;
            const int bars = mpc::clamp((rows + rpb4 - 1) / rpb4, 0, 999);
            setShown(barsIdx0_,     bars >= 100 ? bars / 100 : 10);
            setShown(barsIdx0_ + 1, bars >= 10 ? bars / 10 % 10 : 10);
            setShown(barsIdx0_ + 2, bars % 10);
            // 2.7.1: red blinks softly: twice dark for 0.2 s, every 3 s
            blinkTick_ = (blinkTick_ + 1) % 75;
            blinkDark_ = blinkTick_ < 5 || (blinkTick_ >= 10 && blinkTick_ < 15);
            setShown(barsLookIdx_, blinking(barsLook(len, bars, (double)trk::kRowsPerBeat[speed])));
        }
        bpmTick();
        for (int r = 0; r < trk::kViewRows; ++r)
        {
            const int row = viewPage_ * trk::kViewRows + r;
            for (int c = 0; c < trk::kVoices; ++c)
            {
                const trk::Cell cell = pattern_.get(row, c);
                const int k = r * trk::kVoices + c;
                const bool blank = cell.fx == trk::kFxNone;
                int16_t* w = dispWant_ + k * kCellParts;   // sent by dispFlush, top row first
                w[0] = (int16_t)cell.note;
                w[1] = (int16_t)cell.ins;   // 2.2
                w[2] = (int16_t)(cell.wave * trk::kNumFx + cell.fx);
                w[3] = (int16_t)(blank ? trk::kNumDigits - 1 : cell.val >> 4);
                w[4] = (int16_t)(blank ? trk::kNumDigits - 1 : cell.val & 15);
            }
        }
        for (int r = 0; r < trk::kViewRows; ++r)   // 2.8: the DIGI column
        {
            const trk::Cell cell = pattern_.get(viewPage_ * trk::kViewRows + r, trk::kDigi);
            const bool blank = cell.fx == trk::kFxNone;
            int16_t* w = dispWant_ + kDispDigi + r * kDigiParts;
            w[0] = (int16_t)cell.note;
            w[1] = (int16_t)cell.ins;
            w[2] = (int16_t)cell.fx;
            w[3] = (int16_t)(blank ? trk::kNumDigits - 1 : cell.val >> 4);
            w[4] = (int16_t)(blank ? trk::kNumDigits - 1 : cell.val & 15);
        }
        digiBoxTick();
        // 2.4.6: bar of the playing row and cursor box lie behind the cells, one picture per row (2.4.7):
        // a step changes two values. (Until 2.4.5 every row changed 30 cell pictures.)
        const bool shown = trkRunning_ && playRow_ >= 0 && playSlot_ == pattern_.edit()
                           && playRow_ / trk::kViewRows == viewPage_;
        for (int r = 0; r < trk::kViewRows; ++r)
            setShown(rowLook0_ + r, (shown && playRow_ % trk::kViewRows == r ? 5 : 0)
                                  + (curRow_ == viewPage_ * trk::kViewRows + r ? curVoice_ + 1 : 0));
    }

    // 2.8: while the cursor is in DIGI the box at INSTRUMENT shows the sound: "DIGI 1" and "GUITAR"
    void digiBoxTick()
    {
        const bool on = curVoice_ == trk::kDigi;
        const int digi = curDigi();
        setShown(digiBoxIdx_, on ? 1 : 0);
        for (int k = 0; k <= kDigiChars; ++k)
        {
            const char c = on && k == 0 ? trk::insChar(digi) : ' ';   // 2.10: the name stands in the letters of sid_page.inl
            const char* at = std::strchr(kFileGlyphs, c);
            setShown(digiChar0_ + k, at && c ? (int)(at - kFileGlyphs) : kNumFileGlyphs - 1);
        }
    }

    int blinking(int look) const { return look == 3 && blinkDark_ ? 4 : look; }

    // 2.7.1: how long is the MPC's sequence, in quarter notes? Two sources: the loop range the host reports
    // (if it does), and what can be seen while it plays: the song position jumps back at the end. If the
    // position contradicts the reported range, the range is not used until it changes.
    void seqTick(const mpc::Transport& t, double blockPpq)
    {
        const double cyc = t.cycleEndPpq - t.cycleStartPpq;
        if (cyc != cycleLen_ || t.cycleEndPpq != cycleEnd_) { cycleLen_ = cyc; cycleEnd_ = t.cycleEndPpq; cycleBad_ = false; }
        if (!(t.valid && t.playing && t.ppqValid)) { seqRun_ = false; return; }
        const double pos = t.ppqPos, tol = blockPpq + 0.02;
        if (seqRun_ && seqExpect_ - pos > 0.5)
        {   // a jump back: the sequence's end if both sides lie on a beat (a locate hardly ever does)
            const double len = std::floor(seqExpect_ - pos + 0.5);
            if (len >= 1.0 && std::fabs(seqExpect_ - pos - len) < tol && std::fabs(pos - std::floor(pos + 0.5)) < tol)
            {
                seqLen_ = len; seqEnd_ = std::floor(pos + 0.5) + len;
                if (std::fabs(len - cycleLen_) > 0.01) cycleBad_ = true;
            }
        }
        if (seqLen_ > 0.0 && pos > seqEnd_ + 0.1) seqLen_ = 0.0;     // it is longer now
        if (pos > cycleEnd_ + 0.1) cycleBad_ = true;
        seqExpect_ = pos + blockPpq;
        seqRun_ = true;
    }
    // Green: it fits (or the song ends with it after some rounds). Yellow: all of it plays, but it
    // starts again in the middle of a round. Red: it is too short and something never plays.
    int barsLook(int songLen, int bars, double rpb) const
    {
        const double have = cycleLen_ > 0.0 && !cycleBad_ ? cycleLen_ : seqLen_;
        const int slot = pattern_.edit();
        if (have <= 0.0 || (songLen <= 0 && pattern_.slotBlank(slot))) return 0;
        const double need = (songLen > 0 ? songLen : 1) * (double)trk::kRows / rpb;
        if (have < need - 0.01)
        {
            if (songLen > 0) return 3;
            for (int r = (int)std::ceil(have * rpb - 0.01); r < trk::kRows; ++r)   // one pattern: only empty rows missing?
                for (int v = 0; v < trk::kCols; ++v)
                {
                    const trk::Cell c = pattern_.getAt(slot, r, v);
                    if (trk::pack(c) != 0u) return 3;
                }
            return 2;
        }
        if (std::fabs(have - bars * 4.0) < 0.01) return 1;
        int lp = songLen > 0 ? pattern_.loop() : 0;
        if (lp < 0 || lp >= songLen) lp = 0;
        const double round = (songLen > 0 ? songLen - lp : 1) * (double)trk::kRows / rpb;
        const double k = (have - need) / round;
        return std::fabs(k - std::floor(k + 0.5)) < 0.001 ? 1 : 2;
    }

    // 2.7: the song's tempo against the MPC's. "Exact" allows 0.05 BPM (an MPC set to 93.8 for 93.75),
    // "close" 2 BPM; beyond that the frame is red.
    int tempoLook() const
    {
        const int t = songTempo_.load(std::memory_order_relaxed);
        if (t <= 0 || hostTempo_ <= 0.0f) return 0;
        const float off = std::fabs(hostTempo_ - (float)t);
        return off <= 5.1f ? 1 : off <= 200.5f ? 2 : 3;
    }
    // SAVE writes the MPC's tempo; the song's own finer value stays if the MPC matches it
    int tempoToSave() const
    {
        const int t = songTempo_.load(std::memory_order_relaxed);
        return hostTempo_ <= 0.0f || tempoLook() == 1 ? t : mpc::clamp((int)(hostTempo_ + 0.5f), 2000, 40000);
    }
    void bpmTick()   // "93.75", " 125", "  ---", right-aligned before the word BPM
    {
        const int t = songTempo_.load(std::memory_order_relaxed);
        int g[kBpmChars] = {}, n = kBpmChars;
        if (t <= 0) { for (int k = 0; k < 3; ++k) g[--n] = 12; }
        else
        {
            const int frac = t % 100;
            if (frac % 10 != 0) g[--n] = 1 + frac % 10;
            if (frac != 0) { g[--n] = 1 + frac / 10; g[--n] = 11; }
            for (int v = t / 100; v > 0 && n > 0; v /= 10) g[--n] = 1 + v % 10;
        }
        setShown(bpmLookIdx_, blinking(tempoLook()));
        for (int k = 0; k < kBpmChars; ++k) setShown(bpmChar0_ + k, g[k]);
    }

    // 2.4.9: the file name in two centred lines, broken at a space if there is one
    void fileNameTick()
    {
        char name[trk::FileWorker::kNameLen] = {};
        files_.nameInto(getInt(kTrkFile), name);
        if (dirSel_ >= 0)   // 2.11: for the question: the folder and how many files it holds
        {
            const int n = files_.folderSize(dirSel_);
            std::snprintf(name, sizeof(name), "%.15s\n%d %s", files_.folderName(dirSel_), mpc::clamp(n, 0, 999), n == 1 ? "FILE" : "FILES");
        }
        layName(name, kDispFile);
        char lib[trk::FileWorker::kNameLen] = {};   // 2.6: PRESET: the built-in library, USER: the files
        if (getInt(libBankIdx_) != 0) files_.insNameInto(getInt(userIdx_), lib);
        else
        {
            int n = 0;
            const trk::LibIns* l = trk::insLibrary(n);
            std::snprintf(lib, sizeof(lib), "%s", l[mpc::clamp(getInt(libIdx_), 0, n - 1)].name);
        }
        layName(lib, kDispLib);
    }
    void layName(const char* name, int at0)
    {
        const int len = (int)std::strlen(name);
        int cut = len, next = len;
        if (const char* nl = std::strchr(name, '\n')) { cut = (int)(nl - name); next = cut + 1; }
        else if (len > kFileLine)
        {
            cut = next = kFileLine;
            for (int i = kFileLine; i > 0 && i >= len - kFileLine - 1; --i)
                if (name[i] == ' ') { cut = i; next = i + 1; break; }
        }
        const int down = next >= len ? kNumFileGlyphs : 0;   // 2.6.1: one line: the letters half a line lower
        const int from[2] = { 0, next }, to[2] = { cut, std::min(len, next + kFileLine) };
        for (int l = 0; l < 2; ++l)
        {
            const int n = to[l] - from[l], pad = (kFileLine - n) / 2;
            for (int i = 0; i < kFileLine; ++i)
            {
                int g = 0;
                if (i >= pad && i < pad + n)
                {
                    const char c = (char)std::toupper((unsigned char)name[from[l] + i - pad]);
                    const char* at = c ? std::strchr(kFileGlyphs, c) : nullptr;
                    g = at ? (int)(at - kFileGlyphs) : kNumFileGlyphs - 1;   // '?'
                    g += down;
                }
                dispWant_[at0 + l * kFileLine + i] = (int16_t)g;
            }
        }
    }

    // 2.4.6: the many display values (240 cell pictures, 64 scope columns) go to the host a few at a
    // time. Telling the host about a value costs time on the audio thread; up to 138 in one block and
    // 1800 a second made the MPC One+ crackle. The ticks above only write what should be shown
    // (dispWant_); every block sends at most what dispTokens_ allows.
    static constexpr int kCellParts = 5, kDispCells = trk::kViewCells * kCellParts;
    static constexpr int kDigiParts = 5, kDispDigi = kDispCells + kScopeCols;   // 2.8: then the DIGI column
    static constexpr int kDispFile = kDispDigi + trk::kViewRows * kDigiParts;   // 2.4.9: then the letters of the file name
    static constexpr int kDispLib = kDispFile + kFileChars;     // 2.6: ... and of the library name
    static constexpr int kDispItems = kDispLib + kFileChars;
    static constexpr float kDispPerSecond = 900.0f, kDispBurst = 4.0f;
    int dispParam(int item) const
    {
        if (item >= kDispLib) return libChar0_ + item - kDispLib;
        if (item >= kDispFile) return fileChar0_ + item - kDispFile;
        if (item >= kDispDigi) return digi0_[(item - kDispDigi) % kDigiParts] + (item - kDispDigi) / kDigiParts;
        if (item >= kDispCells) return kScope0 + item - kDispCells;
        static const int part0[kCellParts] = { kTrkNote0, kTrkI0, kTrkWfx0, kTrkHi0, kTrkLo0 };
        return part0[item % kCellParts] + item / kCellParts;
    }
    void dispMark()   // after the ticks: is anything to be sent? Start again at the top row.
    {
        // the file name at once (at most 30, and only when another file is picked)
        for (int i = kDispFile; i < kDispItems; ++i)
            if (dispWant_[i] != dispSent_[i]) { dispSent_[i] = dispWant_[i]; setShown(dispParam(i), dispWant_[i]); }
        dispPos_ = kDispItems;
        for (int i = 0; i < kDispFile; ++i)
            if (dispWant_[i] != dispSent_[i]) { dispPos_ = i; break; }
    }
    void dispFlush(int numFrames)
    {
        dispTokens_ = std::fmin(dispTokens_ + (float)numFrames * kDispPerSecond / sr_,
                                std::fmax(kDispBurst, (float)numFrames * kDispPerSecond / sr_));
        while (sidPos_ < kNumUiCh && dispTokens_ >= 1.0f)   // 2.10: the lists and the SID page first
        {
            const int i = sidPos_++, idx = sidChParam(i);
            sidShown_[i] = sidWant_[i];
            if (getInt(idx) == sidWant_[i]) continue;
            set(idx, (float)sidWant_[i]); notifyHostParameterChanged(idx);
            dispTokens_ -= 1.0f;
        }
        while (dispPos_ < kDispItems && dispTokens_ >= 1.0f)
        {
            const int i = dispPos_++;
            if (dispWant_[i] == dispSent_[i]) continue;
            dispSent_[i] = dispWant_[i];
            const int idx = dispParam(i);
            if (getInt(idx) == dispWant_[i]) continue;   // after a load it may be right already
            set(idx, (float)dispWant_[i]); notifyHostParameterChanged(idx);
            dispTokens_ -= 1.0f;
        }
    }

    // ---------------------------------------------------------------------
    // 2.2 instruments (data in instrument.h): playing a voice with one, and the INSTR page
    // ---------------------------------------------------------------------
    // The instrument's envelope, filter, ring and sync, read again every frame so edits are heard at once.
    void insLoadHeader(Voice& v)
    {
        const int i = v.ins;
        v.insA = rateStep_[bank_.get(i, trk::kIA) & 15];
        v.insD = rateStep_[bank_.get(i, trk::kID) & 15];
        v.insR = rateStep_[bank_.get(i, trk::kIR) & 15];
        v.insS = (float)((bank_.get(i, trk::kIS) & 15) * 17);
        v.insFMode = bank_.get(i, trk::kIFilter) & 3;
        v.insReso = (float)(bank_.get(i, trk::kIRes) & 15) * (1.0f / 15.0f);
        v.insRing = bank_.get(i, trk::kIRing) != 0;
        v.insSync = bank_.get(i, trk::kISync) != 0;
        v.insNext = v.trk && (bank_.get(i, trk::kIRing) == 2 || bank_.get(i, trk::kISync) == 2);
    }
    void insEnterStep(Voice& v, int s)
    {
        const int code = bank_.get(v.ins, trk::kISteps + 2 * s);
        if (code >= 2) v.insWave = code - 1;                // waveform choice + 1; code 1 keeps the waveform
        v.insPitch = (float)(bank_.get(v.ins, trk::kISteps + 2 * s + 1) - 64);
        v.insStep = s;
    }
    int insLength(int i) const
    {
        int n = 0;
        while (n < trk::kInsSteps && bank_.get(i, trk::kISteps + 2 * n) != 0) ++n;
        return n;
    }
    // After startVoice(): the voice plays instrument `ins` from its first table step.
    void insStart(Voice& v, int ins)
    {
        v.ins = mpc::clamp(ins, 1, trk::kNumIns - 1);
        insLoadHeader(v);
        v.insCut = (float)bank_.get(v.ins, trk::kICut);
        v.insPw = (float)bank_.get(v.ins, trk::kIPw);
        v.insPwDir = 1;
        v.insFrame = 0; v.insStep = -1; v.insWave = 0; v.insPitch = 0.0f; v.insAge = 0;
        if (insLength(v.ins) > 0) insEnterStep(v, 0);       // an empty table keeps the Waveform knob
        v.insCount = framePeriod_;
        v.glideNote = (float)v.note;
        controlTick_ = 0;
    }
    // Once per frame (1/50 s): sweeps, then the next table step every `speed` frames.
    void insNextFrame(Voice& v)
    {
        v.insCount = framePeriod_;
        const int i = v.ins;
        insLoadHeader(v);
        // 2.13.1: a drum that is over before the row is
        const int stop = bank_.get(i, trk::kIStop);
        if (v.insAge < 1000) ++v.insAge;
        if (stop > 0 && v.insAge >= stop)
        {
            v.gate = false;
            v.env.state = ChipEnvelope::Release;
            v.insR = rateStep_[0];
        }
        v.insCut = mpc::clamp(v.insCut + (float)(bank_.get(i, trk::kICutSweep) - 128), 0.0f, 255.0f);
        const int pwSweep = bank_.get(i, trk::kIPwSweep) - 128;
        if (pwSweep != 0)   // the width swings back and forth between 3 % and 97 %
        {
            v.insPw += (float)(pwSweep * v.insPwDir);
            if (v.insPw > 247.0f) { v.insPw = 494.0f - v.insPw; v.insPwDir = -v.insPwDir; }
            if (v.insPw < 8.0f)   { v.insPw = 16.0f - v.insPw;  v.insPwDir = -v.insPwDir; }
            v.insPw = mpc::clamp(v.insPw, 8.0f, 247.0f);
        }
        if (++v.insFrame >= mpc::clamp(bank_.get(i, trk::kISpeed), 1, 4))
        {
            v.insFrame = 0;
            if (v.insStep >= 0)
            {
                const int len = insLength(i);
                int next = v.insStep + 1;
                if (next >= len)
                {
                    const int loop = bank_.get(i, trk::kILoop);
                    next = loop < trk::kLoopOff && loop < len ? loop : -1;   // loop off: stay on the last step
                }
                if (next >= 0) insEnterStep(v, next);
            }
        }
        controlTick_ = 0;
    }

    // The INSTR page: the edit values show the chosen instrument; a turned value goes into it.
    struct InsEdit { int param, field, kind; };   // kind: 0 plain, 2/4 detent switch with n choices, 1 signed sweep
    static constexpr int kNumInsEdits = 14;
    static constexpr InsEdit kInsEdits[kNumInsEdits] = {
        { kInsA, trk::kIA, 0 }, { kInsD, trk::kID, 0 }, { kInsS, trk::kIS, 0 }, { kInsR, trk::kIR, 0 },
        { kInsFlt, trk::kIFilter, 4 }, { kInsCut, trk::kICut, 0 }, { kInsRes, trk::kIRes, 0 },
        { kInsCutSw, trk::kICutSweep, 1 }, { kInsPw, trk::kIPw, 0 }, { kInsPwSw, trk::kIPwSweep, 1 },
        { kInsRing, trk::kIRing, 2 }, { kInsSync, trk::kISync, 2 }, { kInsSpeed, trk::kISpeed, 0 },
        { kInsLoop, trk::kILoop, 0 } };
    static constexpr int kNumInsTog = kInsTogLast - kInsTog0 + 1;
    int insFieldOf(const InsEdit& e, int raw) const
    {
        if (e.kind == 1) return mpc::clamp(raw, trk::kSweepMin, trk::kSweepMax) + 128;
        if (e.kind >= 2) return ((raw % e.kind) + e.kind) % e.kind;
        const mpc::Param& p = param(e.param);
        return mpc::clamp(raw, (int)p.min, (int)p.max);
    }
    int insRawOf(const InsEdit& e, int field) const { return e.kind == 1 ? field - 128 : e.kind == 2 ? (field != 0 ? 1 : 0) : field; }

    void insUiSync(int numFrames)
    {
        bool press[kNumInsTog];
        for (int i = 0; i < kNumInsTog; ++i)
        {
            const int t = getInt(kInsTog0 + i);
            press[i] = !insTogBaseline_ && t != insTogLast_[i];
            insTogLast_[i] = t;
        }
        bool libPress[3];   // 2.4.3: library arrows and LOAD
        for (int i = 0; i < 3; ++i)
        {
            const int t = getInt(libTog0_ + i);
            libPress[i] = !insTogBaseline_ && t != libTogLast_[i];
            libTogLast_[i] = t;
        }
        int libCount = 0;
        const trk::LibIns* lib = trk::insLibrary(libCount);
        // 2.6: PRESET or USER bank
        const bool user = getInt(libBankIdx_) != 0;
        const int saveTog = getInt(libSaveIdx_);
        const bool savePress = !insTogBaseline_ && saveTog != libSaveLast_;
        libSaveLast_ = saveTog;
        const int delTog = getInt(libDelIdx_);
        const bool delPress = !insTogBaseline_ && delTog != libDelLast_;
        libDelLast_ = delTog;
        const int insMovedTo = files_.insListMoved();   // files came or went: the same one stays chosen,
        if (insMovedTo >= 0)                            // and an open question closes
        { setShown(userIdx_, insMovedTo); setShown(delAskIdx_, 0); delOpen_ = false; }
        const int delAsk = getInt(delAskIdx_);   // 0 Off, 1 Ask (set here), 2 Yes (set by the YES button)
        if (delAsk == 2)
        {
            setShown(delAskIdx_, 0);
            if (user && !insTogBaseline_ && delOpen_) libMsg(files_.requestInsDelete(getInt(userIdx_)) ? 0 : 5, 1);
        }
        else if (delAsk == 1 && (!user || insTogBaseline_ || libPress[0] || libPress[1] || libPress[2] || savePress)) setShown(delAskIdx_, 0);
        if (delPress && user && files_.insCount() > 0) setShown(delAskIdx_, 1);
        delOpen_ = getInt(delAskIdx_) == 1;
        if (libPress[0] || libPress[1] || (libBankLast_ >= 0 && libBankLast_ != (user ? 1 : 0) && libPend_ == 0 && libHold_ <= 0)) libMsg(0, 0);
        libBankLast_ = user ? 1 : 0;
        if (user && (libPress[0] || libPress[1]) && files_.insCount() > 0)
        {
            const int n = files_.insCount();
            setShown(userIdx_, (getInt(userIdx_) % n + (libPress[0] ? n - 1 : 1)) % n);
        }
        files_.setInsSelected(getInt(userIdx_));
        if (libHold_ > 0) libHold_ -= numFrames;
        if (libHold_ <= 0 && libPend_ != 0) { setShown(libMsgIdx_, libPend_); libPend_ = 0; }
        if (!user && (libPress[0] || libPress[1]))
            setShown(libIdx_, (mpc::clamp(getInt(libIdx_), 0, libCount - 1) + (libPress[0] ? libCount - 1 : 1)) % libCount);
        const bool firstAfterLoad = insTogBaseline_;
        insTogBaseline_ = false;

        int sel = mpc::clamp(getInt(kInsSel), 1, trk::kNumIns - 1);
        if (press[0]) sel = sel <= 1 ? trk::kNumIns - 1 : sel - 1;
        if (press[1]) sel = sel >= trk::kNumIns - 1 ? 1 : sel + 1;
        setShown(kInsSel, sel);
        // 2.2.1: an instrument chosen here becomes the tracker's current instrument (not after a load)
        if (!insResync_ && !firstAfterLoad && sel != uiSel_) { setShown(kTrkCurIns, sel); uiCurIns_ = sel; }
        const bool reload = insResync_ || sel != uiSel_;
        insResync_ = false;
        const int step = mpc::clamp(getInt(kInsStep), 0, trk::kInsSteps - 1);

        if (!reload)
        {
            for (int k = 0; k < kNumInsEdits; ++k)   // turned values go into the instrument
            {
                const InsEdit& e = kInsEdits[k];
                const int raw = getInt(e.param);
                if (raw != uiInsRaw_[k]) bank_.set(sel, e.field, insFieldOf(e, raw));
            }
            const int w = mpc::clamp(getInt(kInsStepWave), 0, trk::kNumStepWaves - 1);
            const int p = mpc::clamp(getInt(kInsStepPitch), trk::kPitchMin, trk::kPitchMax);
            if (step == uiStep_ && (w != uiStepW_ || p != uiStepP_))
            {
                // the table stays in one piece: "---" ends it there, a step past the end fills the gap with "..."
                const int len = insLength(sel);
                if (w == 0)
                    for (int s = step; s < trk::kInsSteps; ++s) { bank_.set(sel, trk::kISteps + 2 * s, 0); bank_.set(sel, trk::kISteps + 2 * s + 1, 64); }
                else
                {
                    for (int s = len; s < step; ++s) { bank_.set(sel, trk::kISteps + 2 * s, trk::kWKeep); bank_.set(sel, trk::kISteps + 2 * s + 1, 64); }
                    bank_.set(sel, trk::kISteps + 2 * step, w);
                    bank_.set(sel, trk::kISteps + 2 * step + 1, p + 64);
                }
            }
            if (press[2]) bank_.set(sel, trk::kISpeed, bank_.get(sel, trk::kISpeed) % 4 + 1);
            if (press[4]) { clip_ = bank_.load(sel); hasClip_ = true; }
            if (press[5] && hasClip_) bank_.store(sel, clip_);
            if (press[6]) bank_.store(sel, trk::initIns());
            if (savePress)     // 2.6: SAVE writes this instrument as a new file of the USER bank
                libMsg(files_.requestInsSave(bank_.load(sel)) ? 0 : 5, 1);
            if (libPress[2] && user)
            {
                libTarget_ = sel;
                libMsg(files_.requestInsLoad(getInt(userIdx_)) ? 0 : 4, 1);
            }
            if (libPress[2] && !user) libMsg(2, 1);
            if (libPress[2] && !user)   // 2.4.3: LOAD the library instrument into this one
                bank_.store(sel, trk::makeIns(lib[mpc::clamp(getInt(libIdx_), 0, libCount - 1)].def));
            if (press[3])   // TEST: C-4 for half a second
            {
                if (testLeft_ > 0) insTestRelease();
                Voice& v = allocateVoice(60);
                startVoice(v, 60, 1.0f);
                insStart(v, sel);
                testVoice_ = (int)(&v - voices_);
                testOrder_ = v.order;
                testLeft_ = (int)(0.5f * sr_);
                testLight_ = 1;   // 2.6: the button flashes (testLightTick)
            }
        }
        if (testLeft_ > 0 && (testLeft_ -= numFrames) <= 0) insTestRelease();

        // show the instrument (only what differs, so a detent switch keeps its place on the Q-Link)
        for (int k = 0; k < kNumInsEdits; ++k)
        {
            const InsEdit& e = kInsEdits[k];
            const int f = bank_.get(sel, e.field);
            if (insFieldOf(e, getInt(e.param)) != (e.kind == 2 && f > 1 ? 1 : f)) setShown(e.param, insRawOf(e, f));
            uiInsRaw_[k] = getInt(e.param);
        }
        const int len = insLength(sel);
        const int code = bank_.get(sel, trk::kISteps + 2 * step);
        const int pitch = bank_.get(sel, trk::kISteps + 2 * step + 1) - 64;
        setShown(kInsStepWave, code);
        setShown(kInsStepPitch, step < len ? pitch : 0);
        uiStep_ = step; uiStepW_ = getInt(kInsStepWave); uiStepP_ = getInt(kInsStepPitch); uiSel_ = sel;

        // pictures: envelope, filter, pulse, the table with the playing step, the cursor and the loop
        const int a = bank_.get(sel, trk::kIA), d = bank_.get(sel, trk::kID), su = bank_.get(sel, trk::kIS);
        setShown(kInsEnvView, (a >> 2) * 16 + (d >> 2) * 4 + (su >> 2));
        setShown(kInsFltView, (bank_.get(sel, trk::kIFilter) & 3) * 8 + (bank_.get(sel, trk::kICut) >> 5));
        setShown(kInsPwView, bank_.get(sel, trk::kIPw) >> 5);
        int playing = -1; uint32_t newest = 0;
        for (const Voice& v : voices_)
            if (v.ins == sel && v.active() && v.gate && v.order >= newest) { newest = v.order; playing = v.insStep; }   // held notes only
        const int loop = bank_.get(sel, trk::kILoop);
        for (int s = 0; s < trk::kInsSteps; ++s)
        {
            const int look = (s == playing ? 1 : 0) | (s == step ? 2 : 0);
            const bool on = s < len;
            setShown(kInsW0 + s, (on ? bank_.get(sel, trk::kISteps + 2 * s) : 0) * 8 + look + (on && s == loop ? 4 : 0));
            const int pf = on ? bank_.get(sel, trk::kISteps + 2 * s + 1) - 64 - trk::kPitchMin + 1 : 0;
            setShown(kInsP0 + s, pf * 4 + look);
        }
    }
    // 2.6: frame of the library name: 0 plain, 1 yellow (busy), 2 green (loaded), 3 cyan (saved), 4 / 5 red.
    // busy: yellow now for a moment, then `then` (0 = wait for the file worker's answer)
    void libMsg(int then, int busy)
    {
        setShown(libMsgIdx_, busy ? 1 : then);
        libHold_ = busy ? (int)(0.25f * sr_) : 0;
        libPend_ = busy ? then : 0;
    }
    // 2.6: 25 times a second: 1 = flash, 2..6 = waves while the note plays, 7 = fading, 0 = at rest
    void testLightTick()
    {
        setShown(testLightIdx_, testLight_);
        if (testLight_ == 0) return;
        if (testLight_ == 7) testLight_ = 0;
        else if (testLeft_ <= 0) testLight_ = 7;
        else testLight_ = testLight_ >= 6 ? 2 : testLight_ + 1;
    }
    void insTestRelease()
    {
        Voice& v = voices_[mpc::clamp(testVoice_, 0, kMaxVoices - 1)];
        if (v.order == testOrder_ && v.gate && v.drum < 0) { v.gate = false; v.env.state = ChipEnvelope::Release; }
        testLeft_ = 0;
    }

#include "sid_page.inl"   // 2.10: the SID page and the file lists

    trk::Pattern      pattern_;
    trk::InsBank      bank_;       // 2.2 instruments (before files_, whose thread reads them)
    trk::DigiBank     digis_;     // 2.8 sounds of the DIGI column (before files_ as well)
    trk::DigiVoice    digi_;
    static constexpr float kDigiLevel = 0.24f;
    int      mixerIdx_ = -1, mix0_ = -1;                   // 2.8 mixer: shown or not, four volumes in %
    int      mixKeep_[trk::kCols] = { 100, 100, 100, 100 };
    float    colGain_[trk::kCols] = { 1.0f, 1.0f, 1.0f, 1.0f };
    std::atomic<bool> mixFromState_{ false };              // the state just loaded has its own mixer values
    int      trkKeep_ = 1;                                // 2.8.1: the Tracker switch, kept when a preset is loaded
    bool     hasMusic_ = false;                            // 2.8.1: something in the tracker, see musicTick()
    int      blankAt_ = 0, blankRun_ = 0;
    static constexpr int kDigiChars = 8;
    int      digi0_[7] = {}, curDigiIdx_ = -1, uiDigi_ = -1, digiBoxIdx_ = -1, digiChar0_ = -1;
    int      digiFx_ = 0, digiVal_ = 0, digiCol_ = 0;      // effect of the playing row, the column's last sound
    float    digiSlide_ = 0.0f;
    int      digiTapLast_[trk::kViewRows] = {}, digiNumLast_[trk::kViewRows] = {};
    trk::SidWorker    sid_;       // 2.10: before files_, whose thread may still read a converted text
    trk::FileWorker   files_;     // 2.1: after pattern_, so its thread stops before the pattern goes
    int               uiFile_ = -1;
    int               fileMsgHold_ = 0, fileMsgPending_ = 0, trkBlockFrames_ = 0;   // 2.1.2
    int               fileDelIdx_ = -1, fileDelAskIdx_ = -1, fileOwnIdx_ = -1;          // 2.9: DEL of pattern files
    int               fileDelLast_ = 0, fileDelFile_ = -1;
    bool              fileDelBase_ = true;
    int               fileDelOpen_ = 0;                                                  // 1 file, 2 folder
    // 2.9: UNDO of the tracker cells (the MPC's own undo only knows parameters). A fixed ring of the last
    // kUndoMax edits: which pattern, row and column, and what the cell held before. Turning one knob on
    // one cell is one step (merged until the cursor moves). Cleared when a song or pattern is loaded.
    // kind: a cell, CLEAR PATTERN (slot, from clearSnap_), CLEAR SONG (from clearSnap_), or a clear whose
    // snapshot a later clear has overwritten (skipped by UNDO).
    enum { kStepCell = 0, kStepPattern, kStepSong, kStepDead };
    struct UndoStep { uint8_t slot = 0, row = 0, voice = 0, knob = 0, kind = kStepCell; trk::Cell old; };
    static constexpr int kUndoMax = 64;
    UndoStep          undo_[kUndoMax];
    int               undoNext_ = 0, undoCount_ = 0;
    bool              undoMerge_ = false;
    int               tapUndoIdx_ = -1, undoAvailIdx_ = -1, tapRecIdx_ = -1;
    int               clearAskIdx_ = -1, clearPatIdx_ = -1, clearUsedIdx_ = -1;          // 2.9: CLEAR THE GRID?
    std::unique_ptr<trk::SongData> clearSnap_;   // the patterns before the last CLEAR (one; older ones die)
    int               clrAge_ = 1 << 30;         // samples since the last CLR tap
    bool              clrPushed_ = false;        // that tap put a step on the UNDO list
    int               clrCount_ = 0;             // undoCount_ right after it
    bool              clearBase_ = true;
    bool              clearAsked_ = false;       // "Clear Ask" = 1 was set by the plugin (a double tap)
    // 2.9 live recording: row position at the block's first sample and per sample, the MIDI event's
    // sample, and a note played just before its row starts (the tracker leaves it out once)
    double            liveRowPos_ = 0.0, liveRowInc_ = 0.0;
    int               midiFrame_ = 0;
    long long         liveSkipRow_ = -1;
    int               liveSkipCol_ = -1;
    int               liveNote_ = -1, liveNoteCol_ = 0;   // the note recorded live last (for its note off)
    long long         liveNoteRow_ = 0;
    int               undoTapLast_ = 0, recTapLast_ = 0;
    bool              undoBase_ = true;
    static constexpr int kNumTog = kTrkTogLast - kTrkTog0 + 1;                     // 2.1.3
    int               togLast_[kNumTog] = {};
    bool              togPressed_[kNumTog] = {}, togBaseline_ = true, fileBaseline_ = true;
    trk::SongData     trkStage_;                // a loaded song (2.4; pattern 1 only before), waiting for reset()
    int               trkStageEdit_ = 0;
    std::atomic<bool> trkStagePending_{ false };
    static constexpr float kFileWaitSeconds = 6.0f;              // 2.8.3: the saved pattern file, see trkFileSync
    char              fileStage_[trk::FileWorker::kNameLen] = {}, fileWant_[trk::FileWorker::kNameLen] = {};
    std::atomic<bool> fileStagePending_{ false };
    int               fileWantLeft_ = 0;
    // 2.7: the tempo the song was made for, in 1/100 BPM, 0 = unknown (the project is saved on another thread)
    static constexpr int kBpmChars = 6;
    std::atomic<int> songTempo_{ 0 };
    int      trkStageTempo_ = 0, saveTempo_ = 0, bpmLookIdx_ = -1, bpmChar0_ = -1;
    float    hostTempo_ = 0.0f;                 // the MPC's, in 1/100 BPM, 0 = not told
    // 2.7.1: the length of the MPC's sequence (seqTick) and the blinking of red frames
    int      barsLookIdx_ = -1, blinkTick_ = 25;
    bool     blinkDark_ = false, seqRun_ = false, cycleBad_ = false;
    double   cycleLen_ = 0.0, cycleEnd_ = 0.0, seqLen_ = 0.0, seqEnd_ = 0.0, seqExpect_ = 0.0;
    // 2.4 song mode (parameters appended after the MPE monitor)
    int      patIdx_ = -1, songIdx_ = -1, posPatIdx_ = -1;
    int      uiPat_ = 0, uiSong_ = 0, uiPosPat_ = 0;
    int      playSlot_ = -1, playPos_ = -1;
    int      songTog0_ = -1, barsIdx0_ = -1;   // 2.4.1: 6 title bar arrows, 3 bar digits
    static constexpr int kHelpTopics = 23;     // art/help_page.py NUM_TOPICS (0 = intro, 1..22 topics; 2.7: BPM, 2.8: DIGI added last)
    static constexpr int kInsHelpTopics = 17;  // 2.6: art/instr_help.py NUM_TOPICS
    int      libBankIdx_ = -1, userIdx_ = -1, libSaveIdx_ = -1, libMsgIdx_ = -1, libChar0_ = -1;   // 2.6: USER bank
    int      libDelIdx_ = -1, delAskIdx_ = -1, libDelLast_ = 0;
    bool     delOpen_ = false;   // the question was on the screen
    int      libSaveLast_ = 0, libBankLast_ = -1, libTarget_ = 1, libPend_ = 0, libHold_ = 0;
    int      testLightIdx_ = -1, insHelpIdx_ = -1, testLight_ = 0;
    int      helpIdx_ = -1, helpTapIdx_ = -1, helpTopicIdx_ = -1, helpPrev_ = -1;
    int      peekFile_ = -1;                     // 2.8.2: the file LOAD asks about
    bool     loadFresh_ = false;                 //        the running LOAD replaces everything
    int      loadAskIdx_ = -1, loadTog0_ = -1;   // 2.4.3: "load this file?"
    int      libIdx_ = -1, libTog0_ = -1, libTogLast_[3] = {};   // 2.4.3: instrument library (prev, next, load)
    int      keymapIdx_ = -1, allOctave_ = 1;  // 2.4.2: DRUMS keymap page; octave of the "All" kit played last
                                               // (starts on 1 = Full, the kit at note 36)
    int      songTogLast_[6] = {};
    bool     songPress_[6] = {};
    trk::RowClock     clock_;
    bool     trkRunning_ = false, trkResync_ = true, trkMidiMoved_ = false;
    int      playRow_ = -1, trkTickCount_ = 0;
    int      curRow_ = 0, curVoice_ = 0, viewPage_ = 0;
    int      uiCell_ = 0, uiRow_ = 0, uiVoice_ = 0, uiPage_ = 0, uiNote_ = 0, uiWave_ = 0, uiFx_ = 0, uiVal_ = 0;
    int      uiIns_ = 0;                                            // 2.2
    int      uiCurIns_ = 0;                                         // 2.2.1
    int      curTogLast_[2] = {};
    int      pageTogLast_[2] = {};
    int      cellTapLast_[trk::kViewCells] = {};
    int      insTapLast_[trk::kViewCells] = {};
    uint8_t           insStage_[trk::kNumIns * trk::kInsBytes] = {};  // loaded instruments, waiting for reset()
    std::atomic<bool> insStagePending_{ false };
    bool     insResync_ = true, insTogBaseline_ = true, hasClip_ = false;
    int      insTogLast_[kInsTogLast - kInsTog0 + 1] = {};
    int      uiSel_ = -1, uiStep_ = -1, uiStepW_ = 0, uiStepP_ = 0, uiInsRaw_[14] = {};
    trk::InsData clip_;
    int      testLeft_ = 0, testVoice_ = 0;
    uint32_t testOrder_ = 0;
    int      colWave_[trk::kVoices] = {}, colPw_[trk::kVoices] = { -1, -1, -1 };
    int      fxType_[trk::kVoices] = {}, fxVal_[trk::kVoices] = {}, arpPhase_[trk::kVoices] = {}, arpOff_[trk::kVoices] = {};
    float    slide_[trk::kVoices] = {};   // semitones a slide has moved the column's note
    int      trkOffs_[kMaxTrkEvents] = {};
    long long trkRows_[kMaxTrkEvents] = {};
#ifdef WAVECHIP_TEST_HOOKS
    int      dbgTrigFrame_[64] = {}, dbgTrigRow_[64] = {}, dbgTrigN_ = 0;
#endif

    static constexpr int kMaxHeld = 16;
    static constexpr int kMaxArpNotes = 48;

    Voice    voices_[kMaxVoices];
    float    sr_ = 44100.0f;
    float    rateStep_[16] = {};
    float    gain_ = 0.5f;
    float    dcCoef_ = 0.9986f;
    float    plopA_  = 0.98f;
    uint8_t  drumMove_[kNumDrumDefs] = {};   // 1.9: drummer move per drum sound
    DrumAnim anim_[3];                        // 1.9: body, left arm, right arm
    int      logoCount_ = 0;                  // 1.9.2: meter ticks since the last logo shimmer
    float    waveViewPw_ = 50.0f;             // 1.9.3: pulse width incl. PWM, for the scope
    float    scopeRing_[kScopeRing] = {};     // 1.9.4: recent output for the oscilloscope
    int      scopePos_ = 0;
    float    dcX_[2] = {}, dcY_[2] = {};
    float    holdL_ = 0.0f, holdR_ = 0.0f;
    int      holdCount_ = 0;
    int      controlTick_ = 0;
    float    meterPeak_[2] = {}, meterHoldPos_[2] = {}, meterHoldLeft_[2] = {};
    int      meterCountdown_ = 0;
    // 2.4.6: display values wanted and sent (see dispFlush), the playing-row parameter
#if defined(__arm__)
    static constexpr int kScopeEvery = 3;
#else
    static constexpr int kScopeEvery = 2;
#endif
    int16_t  dispWant_[kDispItems] = {}, dispSent_[kDispItems] = {};
    bool     tellSwitches_ = true;   // 2.5.2
    int      dispPos_ = kDispItems, scopeSkip_ = 0, rowLook0_ = -1, fileChar0_ = -1;
    float    dispTokens_ = 0.0f;
    // 2.3 MPE monitor (display parameters appended after the MPE parameters)
    int      monChIdx_ = -1, monPressIdx_ = -1, monSlideIdx_ = -1;
    int      monCh_ = 0;
    float    monPress_ = 0.0f, monSlide_ = -1.0f, monIdle_ = 0.0f;
    int      mpeOnPrev_ = -1;     // 2.3: MPE On as seen in the last block (-1 = none yet)
    float    polyAt_[128] = {};   // 2.3: poly aftertouch per key, 0..1 (Press from the MPC's pads)
    float    pwmPhase_ = 0.0f, vibPhase_ = 0.0f;
    float    bend_ = 0.0f, modWheel_ = 0.0f;
    mpc::dsp::MpeInput  mpeIn_;      // 2.3: per-channel bend / Press / Slide
    mpc::MpePerformance mpePerf_;    // 2.3: Press/Slide routing, read once per block
    uint32_t orderCounter_ = 0;

    int      held_[kMaxHeld] = {};
    int      numHeld_ = 0;
    int      arpNotes_[kMaxArpNotes] = {};
    int      arpPos_ = 0;
    int      arpCounter_ = 0;
    int      arpPeriod_ = 882;
    int      framePeriod_ = 882;   // one chip "frame" (1/50 s) in samples
    uint32_t arpRandom_ = 12345u;

    // 1.5: glide, rhythm gate, echo
    float    glideK_ = 1.0f;       // per control tick, 1 = no glide
    float    lastNote_ = -1.0f;
    double   rhPos_ = 0.0;         // position in 1/16 steps
    int      rhStep_ = -1;
    bool     rhOpen_ = false;
    bool     lastPlaying_ = false;
    uint32_t rhRandom_ = 0x2545F491u, rhRandomBits_ = 0xFFFF;
    std::vector<float> echoL_, echoR_;
    int      echoLen_ = 0, echoPos_ = 0;
    float    echoDelay_ = -1.0f, echoLpL_ = 0.0f, echoLpR_ = 0.0f;
};

MPC_PLUGIN_ENTRY(WaveChip64)

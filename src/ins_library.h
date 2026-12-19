// ins_library.h - WaveChip64 2.4.3: a library of named tracker instruments (INSTR page, title bar:
// pick one with the arrows, LOAD puts it into the instrument being edited). By Nuxman, MIT.
// Own sounds; the "Rock" ones are the instruments measured for the Rock set (2.3), under plain names.
// Drums sound right around C-3, like the shipped bank (instrument.h factoryIns).
#ifndef WAVECHIP64_INS_LIBRARY_H
#define WAVECHIP64_INS_LIBRARY_H

#include "instrument.h"

namespace trk {

struct LibIns { const char* name; InsDef def; };

// InsDef: a d s r, filter (0 off 1 LP 2 BP 3 HP), cutoff 0-255, resonance 0-15, cutoff sweep,
// pulse width 0-255, width sweep, ring, sync, speed (frames per step), loop (step or kLoopOff),
// number of steps, waves, pitches (semitones from the played note)
inline const LibIns* insLibrary(int& count)
{
    static const LibIns k[] = {
        // ---- drums (play them around C-3)
        { "Kick",          { 0, 7, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 6, 7, { kWNoi, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri },
                             { 20, 0, -5, -9, -12, -14, -16 } } },
        { "Kick Punch",    { 0, 7, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 5, 6, { kWNoi, kWPul, kWPul, kWTri, kWTri, kWTri },
                             { 24, 0, -7, -12, -17, -20 } } },
        { "Kick Deep",     { 0, 9, 0, 0, 1, 90, 8, -4, 128, 0, 0, 0, 1, 6, 7, { kWNoi, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri },
                             { 12, 0, -4, -8, -12, -15, -18 } } },
        { "Kick Rock",     { 0, 8, 0, 0, 0, 128, 0, 0, 111, 0, 0, 0, 1, 3, 4, { kWNoi, kWPul, kWPul, kWNoi }, { 36, 0, -9, 48 } } },
        { "Snare",         { 0, 8, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 3, 4, { kWTri, kWNoi, kWNoi, kWNoi }, { 7, 36, 32, 30 } } },
        { "Snare Noise",   { 0, 8, 0, 0, 0, 128, 0, 0, 127, 0, 0, 0, 1, 3, 4, { kWNoi, kWPul, kWPul, kWNoi }, { 27, 0, -2, 26 } } },
        { "Snare Tight",   { 0, 6, 0, 0, 3, 140, 4, 0, 128, 0, 0, 0, 1, 2, 3, { kWPul, kWNoi, kWNoi }, { 5, 38, 34 } } },
        { "Clap",          { 0, 7, 0, 0, 2, 180, 6, 0, 128, 0, 0, 0, 1, 3, 4, { kWNoi, kWNoi, kWNoi, kWNoi }, { 36, 30, 36, 33 } } },
        { "Hat Closed",    { 0, 4, 0, 0, 3, 170, 2, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 48 } } },
        { "Hat Open",      { 0, 9, 0, 8, 3, 170, 2, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 48 } } },
        { "Tom",           { 0, 8, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 7, 8, { kWNoi, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri },
                             { 12, 7, 5, 3, 1, 0, -1, -2 } } },
        { "Crash",         { 0, 11, 0, 11, 3, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 40 } } },
        // ---- basses
        { "Bass PWM",      { 0, 9, 8, 3, 1, 110, 6, 0, 64, 2, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } } },
        { "Bass Pluck",    { 0, 10, 0, 2, 1, 120, 8, -3, 57, 4, 0, 0, 1, 1, 2, { kWNoi, kWPul }, { 48, 0 } } },
        { "Bass Sweep",    { 0, 9, 6, 4, 1, 200, 12, -6, 128, 0, 0, 0, 1, kLoopOff, 1, { kWSaw }, { 0 } } },
        { "Bass Reso",     { 0, 9, 4, 3, 1, 80, 14, -2, 128, 0, 0, 0, 1, kLoopOff, 1, { kWSaw }, { 0 } } },
        { "Bass Octave",   { 0, 9, 10, 3, 0, 128, 0, 0, 80, 1, 0, 0, 1, 0, 2, { kWPul, kWKeep }, { 0, 12 } } },
        // ---- leads
        { "Lead Saw",      { 1, 9, 10, 6, 1, 190, 4, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWSaw }, { 0 } } },
        { "Lead Sync",     { 0, 9, 10, 6, 1, 220, 2, 0, 128, 0, 0, 1, 1, kLoopOff, 1, { kWSaw }, { 0 } } },
        { "Lead Snazzy",   { 0, 8, 1, 0, 1, 142, 15, 0, 134, 0, 0, 0, 1, 2, 3, { kWNoi, kWTri, kWPul }, { 18, 12, 0 } } },
        { "Lead Bright",   { 0, 9, 11, 6, 0, 128, 0, 0, 40, 3, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } } },
        { "Lead Buzz",     { 0, 10, 0, 0, 0, 128, 0, 0, 57, 5, 0, 0, 1, 1, 3, { kWNoi, kWSaw, kWPul }, { 18, 12, 0 } } },
        { "Lead Trill",    { 0, 9, 10, 6, 0, 128, 0, 0, 100, 0, 0, 0, 2, 0, 2, { kWPul, kWKeep }, { 0, 2 } } },
        { "Flute",         { 6, 9, 12, 9, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWTri }, { 0 } } },
        { "Ring Bell",     { 0, 10, 0, 10, 0, 128, 0, 0, 128, 0, 1, 0, 1, kLoopOff, 1, { kWTri }, { 0 } } },
        // ---- chord arpeggios (hold the root note)
        { "Arp Major",     { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 4, 7, 12 } } },
        { "Arp Minor",     { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 3, 7, 12 } } },
        { "Arp Major 7",   { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 4, 7, 11 } } },
        { "Arp Minor 7",   { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 3, 7, 10 } } },
        { "Arp Power",     { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 3, { kWPul, kWKeep, kWKeep }, { 0, 7, 12 } } },
        { "Strum Minor",   { 0, 8, 0, 0, 0, 128, 0, 0, 96, 3, 0, 0, 1, 5, 6, { kWNoi, kWPul, kWPul, kWPul, kWPul, kWPul },
                             { 6, 0, -3, -7, 0, -3 } } },
        // ---- effects
        { "FX Laser",      { 0, 7, 0, 4, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 8,
                             { kWSaw, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep }, { 24, 20, 16, 12, 8, 4, 0, -4 } } },
        { "FX Coin",       { 0, 8, 0, 6, 0, 128, 0, 0, 64, 0, 0, 0, 3, kLoopOff, 2, { kWPul, kWKeep }, { 12, 17 } } },
        { "FX Jump",       { 0, 7, 0, 3, 0, 128, 0, 0, 40, 0, 0, 0, 1, kLoopOff, 8,
                             { kWPul, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep, kWKeep }, { 0, 2, 4, 6, 8, 10, 12, 14 } } },
        { "FX Explosion",  { 0, 11, 0, 11, 1, 160, 4, -3, 128, 0, 0, 0, 2, kLoopOff, 6,
                             { kWNoi, kWNoi, kWNoi, kWNoi, kWNoi, kWNoi }, { 10, 6, 2, -2, -6, -10 } } },
        { "Init",          { 0, 9, 10, 8, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } } },
    };
    count = (int)(sizeof(k) / sizeof(k[0]));
    return k;
}

} // namespace trk

#endif

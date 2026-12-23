// instrument.h - WaveChip64 2.2: tracker instruments (INSTR page).
// By Nuxman, MIT. Own code and own data layout; no tracker or player routine was copied.
//
// An instrument programs the chip directly, the way the instruments of 8-bit music trackers do:
// envelope (A D S R on the chip's 16 steps), filter (type, cutoff, resonance, cutoff sweep),
// pulse width (start, sweep), ring and sync, and a wave table of up to 16 steps. Every step sets a
// waveform and a pitch in semitones relative to the played note; the table moves on one step every
// `speed` frames (1 frame = 1/50 s) and jumps back to `loop` after its last step (or stays on the
// last step when loop is off). That is how drums, arpeggio chords and the like are made from the
// plain chip, whatever preset is loaded.
//
// A pattern cell names an instrument 1..9, A..Z ("." = 0 = the preset's sound, as before 2.2).
//
// Storage: 16 instruments (0 unused) x kInsBytes bytes, each byte a std::atomic<uint8_t>. They
// are edited on the audio thread (the INSTR page's parameters) and read by the file worker and
// saveExtraState on other threads, like the pattern cells.

#ifndef WAVECHIP64_INSTRUMENT_H
#define WAVECHIP64_INSTRUMENT_H

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace trk {

constexpr int kNumIns = 36;            // index 0 = "no instrument"; 1..35 can be used (2.5; 15 before)
constexpr int kNumFactoryIns = 16;     // the first 15 start as ready-made sounds, the rest as plain pulses

// 2.5: an instrument is written as one character: 1..9, A..Z (0 = none)
inline char insChar(int i) { return i <= 0 ? '.' : i < 10 ? (char)('0' + i) : (char)('A' + (i < kNumIns ? i : kNumIns - 1) - 10); }
inline int insFromChar(char c)   // -1 = not an instrument
{
    if (c >= '1' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
    return -1;
}
constexpr int kInsSteps = 16;
constexpr int kInsBytes = 48;
constexpr int kSweepMin = -32, kSweepMax = 31;
constexpr int kPitchMin = -48, kPitchMax = 48;
constexpr int kLoopOff = 16;
constexpr int kStopMax = 48;
constexpr int kNumStepWaves = 10;      // 0 = end of the table, 1 = keep the waveform, 2..9 = waveform choice 0..7

// byte offsets
enum InsField
{
    kIA, kID, kIS, kIR,                // 0..15
    kIFilter,                          // 0 off, 1 LP, 2 BP, 3 HP
    kICut,                             // 0..255 (30 Hz .. 12 kHz)
    kIRes,                             // 0..15
    kICutSweep,                        // signed, stored + 128: cutoff steps per frame
    kIPw,                              // 0..255 = 0..100 %
    kIPwSweep,                         // signed, stored + 128: width steps per frame
    kIRing, kISync,                    // 0 off, 1 on (Mod Tune), 2 on, driven by the voice next to it (2.10.2)
    kISpeed,                           // 1..4 frames per table step
    kILoop,                            // 0..15, 16 = off (stay on the last step)
    kIStop,                            // 2.13.1: silent after so many frames (1/50 s), 0 = as long as the note
    kIReserved2,
    kISteps                            // 16 x { wave code, pitch + 64 }
};

struct InsData
{
    uint8_t b[kInsBytes] = {};
    int  get(int f) const { return b[f]; }
    int  sweep(int f) const { return (int)b[f] - 128; }
    int  stepWave(int s) const { return b[kISteps + 2 * s]; }
    int  stepPitch(int s) const { return (int)b[kISteps + 2 * s + 1] - 64; }
    void setStep(int s, int wave, int pitch)
    {
        b[kISteps + 2 * s] = (uint8_t)wave;
        b[kISteps + 2 * s + 1] = (uint8_t)(pitch + 64);
    }
    int length() const
    {
        int n = 0;
        while (n < kInsSteps && stepWave(n) != 0) ++n;
        return n;
    }
};

// Keeps every field in range (loaded data may be damaged).
inline void sanitiseIns(InsData& d)
{
    auto lim = [&d](int f, int lo, int hi, int def) { if (d.b[f] < lo || d.b[f] > hi) d.b[f] = (uint8_t)def; };
    for (int f = kIA; f <= kIR; ++f) lim(f, 0, 15, 0);
    lim(kIFilter, 0, 3, 0); lim(kIRes, 0, 15, 0);
    lim(kICutSweep, 128 + kSweepMin, 128 + kSweepMax, 128);
    lim(kIPwSweep, 128 + kSweepMin, 128 + kSweepMax, 128);
    lim(kIRing, 0, 2, 0); lim(kISync, 0, 2, 0);
    lim(kISpeed, 1, 4, 1); lim(kILoop, 0, kLoopOff, kLoopOff);
    lim(kIStop, 0, kStopMax, 0);
    d.b[kIReserved2] = 0;
    for (int s = 0; s < kInsSteps; ++s)
    {
        uint8_t& w = d.b[kISteps + 2 * s];
        uint8_t& p = d.b[kISteps + 2 * s + 1];
        if (w >= kNumStepWaves) w = 0;
        if (p < 64 + kPitchMin || p > 64 + kPitchMax) p = 64;
    }
}

// wave codes for the factory instruments
enum { kWEnd = 0, kWKeep = 1, kWTri = 2, kWSaw = 3, kWPul = 4, kWNoi = 5, kWTS = 6, kWTP = 7, kWSP = 8, kWTSP = 9 };

struct InsDef
{
    int a, d, s, r, filter, cut, res, cutSweep, pw, pwSweep, ring, sync, speed, loop;
    int n; int wave[kInsSteps]; int pitch[kInsSteps];
};

inline InsData makeIns(const InsDef& x)
{
    InsData d;
    d.b[kIA] = (uint8_t)x.a; d.b[kID] = (uint8_t)x.d; d.b[kIS] = (uint8_t)x.s; d.b[kIR] = (uint8_t)x.r;
    d.b[kIFilter] = (uint8_t)x.filter; d.b[kICut] = (uint8_t)x.cut; d.b[kIRes] = (uint8_t)x.res;
    d.b[kICutSweep] = (uint8_t)(x.cutSweep + 128);
    d.b[kIPw] = (uint8_t)x.pw; d.b[kIPwSweep] = (uint8_t)(x.pwSweep + 128);
    d.b[kIRing] = (uint8_t)x.ring; d.b[kISync] = (uint8_t)x.sync;
    d.b[kISpeed] = (uint8_t)x.speed; d.b[kILoop] = (uint8_t)x.loop;
    for (int s = 0; s < kInsSteps; ++s) d.setStep(s, s < x.n ? x.wave[s] : kWEnd, s < x.n ? x.pitch[s] : 0);
    return d;
}

// INIT: a plain pulse with the default envelope
inline InsData initIns()
{
    return makeIns({ 0, 9, 10, 8, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } });
}

// The bank a new project starts with (and old projects, which have none): ready-made drums,
// basses, leads and chord arpeggios. Drums sound right around C-3.
inline InsData factoryIns(int i)
{
    if (i >= kNumFactoryIns) return initIns();
    static const InsDef k[kNumFactoryIns] = {
        { 0, 9, 10, 8, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } },                       // 0 (unused)
        // 1 Kick: a noise click, then a triangle falling in pitch
        { 0, 7, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 6, 7, { kWNoi, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri },
          { 20, 0, -5, -9, -12, -14, -16 } },
        // 2 Snare: a triangle knock, then high noise
        { 0, 8, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 3, 4, { kWTri, kWNoi, kWNoi, kWNoi }, { 7, 36, 32, 30 } },
        // 3 Closed hat: short high noise through the high pass
        { 0, 4, 0, 0, 3, 170, 2, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 48 } },
        // 4 Open hat
        { 0, 9, 0, 8, 3, 170, 2, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 48 } },
        // 5 Bass: pulse with a moving width through the low pass
        { 0, 9, 8, 3, 1, 110, 6, 0, 64, 2, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } },
        // 6 Lead: saw, a little filter
        { 1, 9, 10, 6, 1, 190, 4, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWSaw }, { 0 } },
        // 7 Major chord arpeggio (0, 4, 7, 12)
        { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 4, 7, 12 } },
        // 8 Minor chord arpeggio (0, 3, 7, 12)
        { 0, 9, 12, 5, 0, 128, 0, 0, 128, -1, 0, 0, 1, 0, 4, { kWPul, kWKeep, kWKeep, kWKeep }, { 0, 3, 7, 12 } },
        // 9 Flute: soft triangle
        { 6, 9, 12, 9, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWTri }, { 0 } },
        // A Sync lead
        { 0, 9, 10, 6, 1, 220, 2, 0, 128, 0, 0, 1, 1, kLoopOff, 1, { kWSaw }, { 0 } },
        // B Ring bell
        { 0, 10, 0, 10, 0, 128, 0, 0, 128, 0, 1, 0, 1, kLoopOff, 1, { kWTri }, { 0 } },
        // C Tom: a short click, then a triangle sinking slowly
        { 0, 8, 0, 0, 0, 128, 0, 0, 128, 0, 0, 0, 1, 7, 8, { kWNoi, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri, kWTri },
          { 12, 7, 5, 3, 1, 0, -1, -2 } },
        // D Crash: long noise through the high pass
        { 0, 11, 0, 11, 3, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWNoi }, { 40 } },
        // E Sweep bass: saw, resonant filter closing
        { 0, 9, 6, 4, 1, 200, 12, -6, 128, 0, 0, 0, 1, kLoopOff, 1, { kWSaw }, { 0 } },
        // F Init
        { 0, 9, 10, 8, 0, 128, 0, 0, 128, 0, 0, 0, 1, kLoopOff, 1, { kWPul }, { 0 } },
    };
    return makeIns(k[i >= 0 ? i : 0]);
}

class InsBank
{
public:
    InsBank() { factory(); }
    void factory() { for (int i = 0; i < kNumIns; ++i) store(i, factoryIns(i)); }
    // 2.3: true while every instrument is still the factory one
    bool isFactory() const
    {
        for (int i = 0; i < kNumIns; ++i)
        {
            const InsData f = factoryIns(i);
            for (int k = 0; k < kInsBytes; ++k) if (get(i, k) != f.b[k]) return false;
        }
        return true;
    }

    int  get(int i, int f) const { return b_[i][f].load(std::memory_order_relaxed); }
    void set(int i, int f, int v) { b_[i][f].store((uint8_t)v, std::memory_order_relaxed); }
    InsData load(int i) const
    {
        InsData d;
        for (int f = 0; f < kInsBytes; ++f) d.b[f] = (uint8_t)get(i, f);
        return d;
    }
    void store(int i, const InsData& d) { for (int f = 0; f < kInsBytes; ++f) set(i, f, d.b[f]); }

    // Saved form (after the pattern in the extra state): "WINS" | u8 version 1 | u8 count | u8 bytes |
    // count x bytes
    void save(std::vector<uint8_t>& out) const
    {
        out.push_back('W'); out.push_back('I'); out.push_back('N'); out.push_back('S');
        out.push_back(1); out.push_back((uint8_t)kNumIns); out.push_back((uint8_t)kInsBytes);
        for (int i = 0; i < kNumIns; ++i)
            for (int f = 0; f < kInsBytes; ++f) out.push_back((uint8_t)get(i, f));
    }
    // Finds the "WINS" block in d and parses it into dst (kNumIns * kInsBytes). Without one: the
    // factory bank (projects from before 2.2). Returns false if the block is damaged.
    static bool parse(const uint8_t* d, size_t n, uint8_t* dst)
    {
        for (int i = 0; i < kNumIns; ++i)
        {
            const InsData f = factoryIns(i);
            std::memcpy(dst + i * kInsBytes, f.b, kInsBytes);
        }
        if (d == nullptr) return true;
        for (size_t p = 0; p + 7 <= n; ++p)
        {
            if (std::memcmp(d + p, "WINS", 4) != 0) continue;
            const int count = d[p + 5], bytes = d[p + 6];
            if (d[p + 4] < 1 || bytes < 1 || p + 7 + (size_t)count * (size_t)bytes > n) return false;
            for (int i = 0; i < count && i < kNumIns; ++i)
            {
                InsData x = factoryIns(i);
                std::memcpy(x.b, d + p + 7 + (size_t)i * (size_t)bytes, (size_t)(bytes < kInsBytes ? bytes : kInsBytes));
                sanitiseIns(x);
                std::memcpy(dst + i * kInsBytes, x.b, kInsBytes);
            }
            return true;
        }
        return true;
    }
    void loadRaw(const uint8_t* src)
    {
        for (int i = 0; i < kNumIns; ++i)
            for (int f = 0; f < kInsBytes; ++f) set(i, f, src[i * kInsBytes + f]);
    }

private:
    std::atomic<uint8_t> b_[kNumIns][kInsBytes];
};

// 2.2: cutoff byte -> Hz (30 Hz .. 12 kHz, logarithmic)
inline float insCutHz(float cut) { return 30.0f * std::exp2(cut * (8.6439f / 255.0f)); }

} // namespace trk

#endif

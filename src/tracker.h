// tracker.h - WaveChip64 2.0: data and timing of the built-in tracker (TRACKER page).
// By Nuxman, MIT. Own code, no tracker or player routine was copied.
//
// One pattern of 64 rows x 3 voices. A cell holds a note (or "===" note off),
// a waveform (or "keep"), an effect and its value:
//   1 Slide Up xx    pitch rises xx/32 semitones per 1/50 s tick while the row plays,
//                    and stays there until the next note
//   2 Slide Down xx  pitch falls the same way
//   3 Arpeggio xy    every tick the next of: pitch, pitch + x, pitch + y semitones
//   4 Pulse W xx     pulse width xx/255 for this voice (stays until changed)
//   5 Volume xx      voice level xx/255 (until the next note)
//
// Thread safety: every cell is one std::atomic<uint32_t>. Cells are written on
// the audio thread only (edits arrive as parameter changes or MIDI there);
// saving reads them on the UI thread. Loading parses into a staging array on the
// UI thread; the plugin copies it in from reset() on the audio thread.
//
// Timing (RowClock): the row position is worked out again in every block from
// the host's song position (quarter notes x rows per beat), so it never drifts.
// Row starts inside a block get their exact sample offset; a jump of the song
// position (start, locate, loop) restarts at the row it lands in.

#ifndef WAVECHIP64_TRACKER_H
#define WAVECHIP64_TRACKER_H

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace trk {

constexpr int kRows = 64, kVoices = 3, kViewRows = 16, kPages = kRows / kViewRows;
// 2.4 song mode: 64 patterns (2.5; 16 before) and an order list of up to 64 positions (0 = end, 1..64 = pattern);
// after the last position the song goes on at the loop position.
constexpr int kSlots = 64, kOrderMax = 64;
constexpr int kSlotCells = kRows * kVoices;              // 192 packed cells per pattern
constexpr int kViewCells = kViewRows * kVoices;          // 48 cells on screen

constexpr int kNoteEmpty = 0, kNoteOff = 1, kNoteFirst = 2;
constexpr int kMidiLow = 12, kNumPitches = 96;           // C-0 (MIDI 12) .. B-7 (MIDI 107); C-4 = MIDI 60
constexpr int kNumNotes = kNoteFirst + kNumPitches;      // 98 note values
constexpr int kNumWaves = 9;                             // 0 = keep, 1..8 = Waveform choice 0..7
enum Fx { kFxNone, kFxSlideUp, kFxSlideDown, kFxArp, kFxPulse, kFxVolume, kNumFx };
constexpr int kNumDigits = 17;                           // display of a value digit: 0..F, 16 = blank (no effect)
constexpr int kNumSpeeds = 5;
constexpr int kRowsPerBeat[kNumSpeeds] = { 2, 3, 4, 6, 8 };

// 2.5: ins goes to 35; its upper two bits sit above the effect (bits 20-21), zero in older songs.
// 2.2: ins = instrument 1..15 (0 = the preset's sound). It shares the second byte with the
// waveform (wave in the low 4 bits, instrument in the high 4), so patterns from 2.0/2.1 load as
// "no instrument".
struct Cell { uint8_t note = 0, wave = 0, fx = 0, val = 0, ins = 0; };

inline uint32_t pack(const Cell& c)
{
    return (uint32_t)c.note | (uint32_t)((c.wave & 15) | (c.ins & 15) << 4) << 8
         | (uint32_t)((c.fx & 15) | (c.ins >> 4 & 3) << 4) << 16
         | (uint32_t)c.val << 24;
}
inline Cell unpack(uint32_t u)
{
    Cell c;
    c.note = (uint8_t)(u & 255u); c.wave = (uint8_t)(u >> 8 & 15u); c.ins = (uint8_t)((u >> 12 & 15u) | (u >> 20 & 3u) << 4);
    c.fx = (uint8_t)(u >> 16 & 15u); c.val = (uint8_t)(u >> 24);
    return c;
}
inline Cell sanitise(Cell c)
{
    if (c.note >= kNumNotes) c.note = kNoteEmpty;
    if (c.wave >= kNumWaves) c.wave = 0;
    if (c.fx >= kNumFx) c.fx = kFxNone;
    if (c.ins > 35) c.ins = 0;
    return c;
}

inline int noteForMidi(int m)
{
    if (m < kMidiLow) m = kMidiLow;
    if (m > kMidiLow + kNumPitches - 1) m = kMidiLow + kNumPitches - 1;
    return kNoteFirst + m - kMidiLow;
}
inline int midiForNote(int n) { return kMidiLow + n - kNoteFirst; }

// 2.4: everything of a song, as plain numbers (staging for loads; a song file parses into one)
struct SongData
{
    uint32_t cells[kSlots * kSlotCells] = {};
    uint8_t  order[kOrderMax] = {};     // 0 = end, 1..64 = pattern
    int      loop = 0;                  // position the song goes on at after its end
    void clear()                        // in place: 49 KB, too much for a temporary on a small stack
    {
        std::memset(cells, 0, sizeof(cells)); std::memset(order, 0, sizeof(order)); loop = 0;
    }
};

// The song: 64 patterns of 64 rows x 3 voices, the order list and its loop position.
// get / set work on the pattern being edited (edit slot); getAt reads any pattern (playback).
// Until 2.3 there was one pattern: it is pattern 1 (slot 0).
class Pattern
{
public:
    Pattern() { clear(); }
    Cell get(int row, int voice) const { return getAt(edit(), row, voice); }
    Cell getAt(int slot, int row, int voice) const
    {
        return unpack(cells_[slot][row][voice].load(std::memory_order_relaxed));
    }
    void set(int row, int voice, const Cell& c)
    {
        cells_[edit()][row][voice].store(pack(sanitise(c)), std::memory_order_relaxed);
    }
    int  edit() const { return edit_.load(std::memory_order_relaxed); }
    void setEdit(int slot) { edit_.store(slot < 0 ? 0 : slot >= kSlots ? kSlots - 1 : slot, std::memory_order_relaxed); }
    int  orderAt(int pos) const { return pos >= 0 && pos < kOrderMax ? order_[pos].load(std::memory_order_relaxed) : 0; }
    void setOrder(int pos, int pattern)
    {
        if (pos >= 0 && pos < kOrderMax)
            order_[pos].store((uint8_t)(pattern < 0 ? 0 : pattern > kSlots ? kSlots : pattern), std::memory_order_relaxed);
    }
    int  loop() const { return loop_.load(std::memory_order_relaxed); }
    // positions before the first end mark
    int  orderLength() const
    {
        int n = 0;
        while (n < kOrderMax && order_[n].load(std::memory_order_relaxed) != 0) ++n;
        return n;
    }
    // The pattern (slot) song row `absRow` plays, or -1 if the order list is empty.
    // After the end the song goes on at the loop position (start if the loop is past the end).
    int slotForRow(long long absRow) const
    {
        const int len = orderLength();
        if (len <= 0 || absRow < 0) return -1;
        long long pos = absRow / kRows;
        if (pos >= len)
        {
            int lp = loop();
            if (lp < 0 || lp >= len) lp = 0;
            pos = lp + (pos - len) % (long long)(len - lp);
        }
        return orderAt((int)pos) - 1;
    }
    // song position (order index) of song row absRow (same rule as slotForRow), -1 without a song
    int positionForRow(long long absRow) const
    {
        const int len = orderLength();
        if (len <= 0 || absRow < 0) return -1;
        long long pos = absRow / kRows;
        if (pos >= len)
        {
            int lp = loop();
            if (lp < 0 || lp >= len) lp = 0;
            pos = lp + (pos - len) % (long long)(len - lp);
        }
        return (int)pos;
    }
    void clear()
    {
        for (auto& s : cells_)
            for (auto& r : s)
                for (auto& c : r) c.store(0u, std::memory_order_relaxed);
        for (auto& o : order_) o.store(0, std::memory_order_relaxed);
        loop_.store(0, std::memory_order_relaxed);
    }
    bool slotBlank(int slot) const
    {
        for (const auto& r : cells_[slot])
            for (const auto& c : r) if (c.load(std::memory_order_relaxed) != 0u) return false;
        return true;
    }
    // 2.3: true while no cell holds anything (a new instance; nothing worth saving)
    bool blank() const
    {
        for (int s = 0; s < kSlots; ++s) if (!slotBlank(s)) return false;
        return orderLength() == 0;
    }
    // 2.4: more than pattern 1 is in use (save the song block, write song files)
    bool isSong() const
    {
        if (orderLength() > 0) return true;
        for (int s = 1; s < kSlots; ++s) if (!slotBlank(s)) return true;
        return false;
    }

    // Saved form: "WTRK" | u8 version (1) | u8 rows | u8 voices | rows x voices x { note, wave, fx, val }
    // (pattern 1; this is all a plugin before 2.4 reads)
    void save(std::vector<uint8_t>& out) const
    {
        out.push_back('W'); out.push_back('T'); out.push_back('R'); out.push_back('K');
        out.push_back(1); out.push_back((uint8_t)kRows); out.push_back((uint8_t)kVoices);
        putSlot(out, 0);
    }
    // 2.4, after the instruments: "WSNG" | u8 version 1 | u8 slots | u8 order length | u8 loop | u8 edit |
    // order bytes | patterns 2..slots, each rows x voices x 4 bytes (as above)
    // 2.5: slots = up to the last pattern in use, so a small song stays a small project
    void saveSong(std::vector<uint8_t>& out) const
    {
        int slots = kSlots;
        while (slots > 1 && slotBlank(slots - 1)) --slots;
        out.push_back('W'); out.push_back('S'); out.push_back('N'); out.push_back('G');
        out.push_back(1); out.push_back((uint8_t)slots); out.push_back((uint8_t)kOrderMax);
        out.push_back((uint8_t)loop()); out.push_back((uint8_t)edit());
        for (int p = 0; p < kOrderMax; ++p) out.push_back((uint8_t)orderAt(p));
        for (int s = 1; s < slots; ++s) putSlot(out, s);
    }
    // Parses a saved state into dst: pattern 1 from "WTRK", the rest from "WSNG" (if there is one;
    // without it the other patterns and the order are empty). Unknown or damaged data: false.
    static bool parse(const uint8_t* d, size_t n, SongData& dst, int& editSlot)
    {
        if (d == nullptr || n < 7 || std::memcmp(d, "WTRK", 4) != 0 || d[4] < 1) return false;
        const int rows = d[5], voices = d[6];
        if ((size_t)7 + (size_t)rows * (size_t)voices * 4u > n) return false;
        dst.clear();
        editSlot = 0;
        getSlot(d + 7, rows, voices, dst.cells);
        for (size_t p = 7 + (size_t)rows * (size_t)voices * 4u; p + 9 <= n; ++p)
        {
            if (std::memcmp(d + p, "WSNG", 4) != 0) continue;
            const int slots = d[p + 5], olen = d[p + 6];
            const size_t need = p + 9 + (size_t)olen + (size_t)(slots > 0 ? slots - 1 : 0) * kSlotCells * 4u;
            if (d[p + 4] < 1 || need > n) break;   // damaged: pattern 1 only
            dst.loop = d[p + 7] < kOrderMax ? d[p + 7] : 0;
            editSlot = d[p + 8] < kSlots ? d[p + 8] : 0;
            for (int k = 0; k < olen && k < kOrderMax; ++k) dst.order[k] = d[p + 9 + k] <= kSlots ? d[p + 9 + k] : 0;
            const uint8_t* q = d + p + 9 + olen;
            for (int s = 1; s < slots; ++s, q += kSlotCells * 4)
                if (s < kSlots) getSlot(q, kRows, kVoices, dst.cells + s * kSlotCells);
            break;
        }
        return true;
    }
    void loadSong(const SongData& s)
    {
        for (int k = 0; k < kSlots; ++k) loadSlot(k, s.cells + k * kSlotCells);
        for (int p = 0; p < kOrderMax; ++p) order_[p].store(s.order[p], std::memory_order_relaxed);
        loop_.store(s.loop, std::memory_order_relaxed);
    }
    void loadSlot(int slot, const uint32_t* src)
    {
        for (int r = 0; r < kRows; ++r)
            for (int v = 0; v < kVoices; ++v) cells_[slot][r][v].store(src[r * kVoices + v], std::memory_order_relaxed);
    }
    void copySlot(int slot, uint32_t* dst) const
    {
        for (int r = 0; r < kRows; ++r)
            for (int v = 0; v < kVoices; ++v) dst[r * kVoices + v] = cells_[slot][r][v].load(std::memory_order_relaxed);
    }

private:
    void putSlot(std::vector<uint8_t>& out, int s) const
    {
        for (int r = 0; r < kRows; ++r)
            for (int v = 0; v < kVoices; ++v)
            {
                const uint32_t u = cells_[s][r][v].load(std::memory_order_relaxed);   // byte 1: wave | ins << 4 (2.2)
                out.push_back((uint8_t)u); out.push_back((uint8_t)(u >> 8)); out.push_back((uint8_t)(u >> 16));
                out.push_back((uint8_t)(u >> 24));
            }
    }
    static void getSlot(const uint8_t* d, int rows, int voices, uint32_t* dst)
    {
        for (int r = 0; r < rows && r < kRows; ++r)
            for (int v = 0; v < voices && v < kVoices; ++v)
            {
                const uint8_t* p = d + ((size_t)r * (size_t)voices + (size_t)v) * 4u;
                dst[r * kVoices + v] = pack(sanitise(unpack((uint32_t)p[0] | (uint32_t)p[1] << 8
                                                            | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24)));
            }
    }

    std::atomic<uint32_t> cells_[kSlots][kRows][kVoices];
    std::atomic<uint8_t>  order_[kOrderMax];
    std::atomic<int>      loop_{ 0 }, edit_{ 0 };
};

// Works out where rows start inside one block. Absolute row k starts at song position
// k / rowsPerBeat quarter notes; the pattern row is k mod kRows.
struct RowClock
{
    bool      running = false;
    long long lastRow = 0;       // absolute row triggered last
    double    expected = 0.0;    // row position the next block should start at

    void stop() { running = false; }

    // rowPos: row position at the first sample of the block; rowsPerSample: speed.
    // Writes up to maxN (sample offset, absolute row) pairs, in order; returns how many.
    int begin(double rowPos, double rowsPerSample, int numFrames, int* offsets, long long* rows, int maxN)
    {
        int n = 0;
        if (!running || std::fabs(rowPos - expected) > 0.25)   // start, locate or loop: the row we are in plays now
        {
            lastRow = (long long)std::floor(rowPos + 1e-7);
            running = true;
            if (n < maxN) { offsets[n] = 0; rows[n] = lastRow; ++n; }
        }
        while (n < maxN)
        {
            const long long k = lastRow + 1;
            const double off = ((double)k - rowPos) / rowsPerSample;
            const int o = off <= 0.0 ? 0 : (int)std::ceil(off - 1e-6);
            if (o >= numFrames) break;
            offsets[n] = o; rows[n] = k; ++n;
            lastRow = k;
        }
        expected = rowPos + rowsPerSample * (double)numFrames;
        return n;
    }
};

inline int patternRow(long long absRow) { return (int)(((absRow % kRows) + kRows) % kRows); }

} // namespace trk

#endif

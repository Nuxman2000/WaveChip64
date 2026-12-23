// pattern_file.h - WaveChip64 2.1: tracker patterns as text files (import and export).
// By Nuxman, MIT. Own code and own file format.
//
// File format (plain text, one file = one pattern; written by SAVE, readable and editable
// in any text editor):
//
//   WaveChip64 pattern
//   rows/beat 4
//   # row | voice 1      | voice 2      | voice 3
//   00 | C-3 PUL 4 30 | C-4 SAW . .. | --- ... . ..
//   01 | --- ... . .. | === ... . .. | --- ... . ..
//
// A row line starts with the row number in hex (00..3F) and a '|', then one field per voice:
// note (C-0..B-7, C#3, === note off, --- empty), waveform (TRI SAW PUL NOI T+S T+P S+P TSP,
// ... keep), effect (1 Slide Up, 2 Slide Down, 3 Arpeggio, 4 Pulse W, 5 Volume, . none) and
// value (hex 00..FF, .. none). Fields may be cut short ("C-3" alone is fine), letters may be
// lower case, rows may be left out (they stay empty). Lines starting with '#' and anything
// else that is not a row are ignored. "rows/beat n" (2, 3, 4, 6 or 8) is optional.
//
// 2.2 adds an instrument to every field (after the note: 1..9, A..Z, '.' = none; a field of four
// words is read as before), the chip and the instruments:
//
//   chip 6581
//   instrument 1  adsr 0 7 0 0  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop 06
//                 table NOI+20 TRI+10 TRI+05 TRI+01        (all on one line)
//
// adsr: hex 0..F; filter: off/lp/bp/hp, cutoff hex 00..FF, resonance hex 0..F, sweep -32..+31;
// pulse: width hex 00..FF, sweep; loop: hex step or off; table: up to 16 steps WAVE+pitch
// (pitch in semitones -48..+48, WAVE as above, ... = keep). Missing parts keep the INIT values.
//
// 2.4 song files ("WaveChip64 song", written by SAVE when more than pattern 1 is in use):
//
//   order 01 01 02 03 02 03     (patterns in playing order, hex 01..40, up to 64)
//   loop 01                     (position the song goes on at after the last one)
//   bpm 93.75                   (2.7, also in pattern files: the tempo the MPC should be set to; only
//                               shown. Without it the converter's comment "# MPC: 93.75 BPM" is read)
//   mix 100 80 100 60           (2.8, also in pattern files: volumes of the voices 1-3 and DIGI in %; only
//                               written when one is not 100; older versions skip it)
//   pattern 01                  (the rows below belong to pattern 1, up to the next "pattern" line)
//   00 | C-3 1 PUL . .. | ...
//
// 2.8: a fourth field is the DIGI column: note, number of the sound (1-9, A-Z), effect (1 Slide Up,
// 2 Slide Down, 5 Volume), value. Older versions skip it. Its sounds 9, A-Z: see digi.h ("digi", "data").
//
//   00 | C-3 1 PUL . .. | ... | ... | A-2 1 . ..
//
// LOAD of a song file replaces all patterns and the order; a plain pattern file goes into the
// pattern being edited and leaves the rest of the song alone.
//
// Where the files are:
//   * "WaveChip64 Patterns" at the top of the drive the plugin is installed on
//     (next to "VST2 Plugins"); SAVE writes here, it survives plugin updates;
//   * "WaveChip64 Patterns" at the top of any other drive (USB stick, SD card): every folder in
//     /media and every drive mounted below /media, /run/media, /mnt or at /nvme is looked at
//     (2.4.7; capitals, spaces, '-' and '_' in the folder name do not matter);
//   * the examples that come with the plugin (Content/Patterns, read only: an update replaces them).
//
// 2.8: WAV files in "WaveChip64 Digis" at the top of a drive become the sounds 9, A, B ... of the DIGI
// column, in the order of their names; a sound keeps its number while the project is open.
//
// Threads: all file work runs on a worker thread the plugin owns (never on the audio thread).
// The audio thread posts a request (load file n / save) and later picks up the result from
// atomics; the screen thread reads the list of names for the value text of "Pat File".

#ifndef WAVECHIP64_PATTERN_FILE_H
#define WAVECHIP64_PATTERN_FILE_H

#include "tracker.h"
#include "instrument.h"
#include "digi.h"
#include "mpc_resources.h"
#include "dsp/wav.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
  #include <direct.h>
#else
  #include <dirent.h>
  #include <sys/stat.h>
  #include <sys/types.h>
  #include <unistd.h>
// 2.4.7: without this the 32-bit build (MPC One+ ...) uses the old readdir / stat, which fail with
// EOVERFLOW on drives with large file numbers: the list then shows only the shipped files.
static_assert(sizeof(off_t) == 8, "define _FILE_OFFSET_BITS 64 before the first include");
#endif

namespace trk {

// ---------------------------------------------------------------- text format

inline const char* waveTag(int w)
{
    static const char* const t[kNumWaves] = { "...", "TRI", "SAW", "PUL", "NOI", "T+S", "T+P", "S+P", "TSP" };
    return t[w >= 0 && w < kNumWaves ? w : 0];
}

inline std::string noteTag(int n)
{
    if (n == kNoteEmpty) return "---";
    if (n == kNoteOff) return "===";
    static const char* const k[12] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
    const int m = midiForNote(n);
    return std::string(k[m % 12]) + (char)('0' + m / 12 - 1);
}

// 2.2: one instrument as a text line (without the line end)
inline std::string insToText(int index, const InsData& d)
{
    static const char* const flt[4] = { "off", "lp", "bp", "hp" };
    char buf[160];
    const int loop = d.get(kILoop);
    char loopTxt[8];
    if (loop >= kLoopOff) std::snprintf(loopTxt, sizeof(loopTxt), "off");
    else std::snprintf(loopTxt, sizeof(loopTxt), "%02X", loop);
    std::snprintf(buf, sizeof(buf),
                  "instrument %c  adsr %X %X %X %X  filter %s %02X %X %+d  pulse %02X %+d  ring %d  sync %d  speed %d  loop %s  table",
                  insChar(index), d.get(kIA) & 15, d.get(kID) & 15, d.get(kIS) & 15, d.get(kIR) & 15, flt[d.get(kIFilter) & 3],
                  d.get(kICut), d.get(kIRes) & 15, d.sweep(kICutSweep), d.get(kIPw), d.sweep(kIPwSweep),
                  d.get(kIRing), d.get(kISync), d.get(kISpeed), loopTxt);
    std::string s = buf;
    if (d.get(kIStop) > 0) s.insert(s.size() - 5, "stop " + std::to_string(d.get(kIStop)) + "  ");     // before "table"
    for (int st = 0; st < kInsSteps && d.stepWave(st) != 0; ++st)
    {
        const int code = d.stepWave(st);
        std::snprintf(buf, sizeof(buf), " %s%+03d", code == 1 ? "..." : waveTag(code - 1), d.stepPitch(st));
        s += buf;
    }
    return s;
}

// 2.5: the instrument lines of a file; G..Z only if they were changed from the plain pulse
inline std::string bankToText(const InsBank& bank)
{
    std::string s;
    const InsData blank = initIns();
    for (int i = 1; i < kNumIns; ++i)
    {
        const InsData d = bank.load(i);
        if (i < kNumFactoryIns || std::memcmp(d.b, blank.b, kInsBytes) != 0) s += insToText(i, d) + "\n";
    }
    return s;
}

// rowsPerBeat: 2..8 or 0 (not written); bank: the instruments to write (2.2, may be null);
// chip: 0 = 6581, 1 = 8580, -1 = not written; tempo: 1/100 BPM, 0 = not written (2.7)
inline std::string tempoLine(int tempo)
{
    if (tempo <= 0) return std::string();
    char b[32];
    if (tempo % 100 == 0)     std::snprintf(b, sizeof(b), "bpm %d\n", tempo / 100);
    else if (tempo % 10 == 0) std::snprintf(b, sizeof(b), "bpm %d.%d\n", tempo / 100, tempo / 10 % 10);
    else                      std::snprintf(b, sizeof(b), "bpm %d.%02d\n", tempo / 100, tempo % 100);
    return b;
}
// 2.8: the mixer, nothing if every column is at 100 %
inline std::string mixLine(const int* mix)
{
    if (mix == nullptr || (mix[0] == 100 && mix[1] == 100 && mix[2] == 100 && mix[3] == 100)) return std::string();
    char b[48];
    std::snprintf(b, sizeof(b), "mix %d %d %d %d\n", mix[0], mix[1], mix[2], mix[3]);
    return b;
}
// "93.75 ..." from position i -> 9375 (rounded to 1/100 BPM), 0 if there is no sensible tempo.
// Own reading of the digits: std::atof follows the host's language settings.
inline int parseTempo(const std::string& t, size_t i)
{
    while (i < t.size() && std::isspace((unsigned char)t[i])) ++i;
    long v = 0;
    int digits = 0, frac = 0;
    for (; i < t.size() && t[i] >= '0' && t[i] <= '9'; ++i) if (++digits <= 4) v = v * 10 + (t[i] - '0');
    if (digits < 1 || digits > 3) return 0;
    if (i < t.size() && (t[i] == '.' || t[i] == ','))
        for (++i; i < t.size() && t[i] >= '0' && t[i] <= '9'; ++i) if (frac < 3) { v = v * 10 + (t[i] - '0'); ++frac; }
    for (; frac < 3; ++frac) v *= 10;
    v = (v + 5) / 10;
    return v >= 2000 && v <= 40000 ? (int)v : 0;
}

inline std::string patternToText(const uint32_t* cells, int rowsPerBeat, const InsBank* bank = nullptr, int chip = -1, int tempo = 0,
                                 const uint32_t* digi = nullptr, const DigiBank* digis = nullptr, const int* mix = nullptr)
{
    bool withDigi = false;
    uint64_t used = 0;
    if (digi != nullptr) for (int r = 0; r < kRows; ++r) if (digi[r] != 0u) { withDigi = true; used |= (uint64_t)1 << unpack(digi[r]).ins; }
    std::string s = "WaveChip64 pattern\n";
    s += tempoLine(tempo);
    s += mixLine(mix);
    if (rowsPerBeat > 0) s += "rows/beat " + std::to_string(rowsPerBeat) + "\n";
    if (chip >= 0) s += chip ? "chip 8580\n" : "chip 6581\n";
    s += "# row | voice 1        | voice 2        | voice 3\n";
    s += "# note: C-4, C#4 ... (=== note off, --- empty)  instrument: 1-9, A-Z (. none = preset sound)\n";
    s += "# wave: TRI SAW PUL NOI T+S T+P S+P TSP (... keep)\n";
    s += "# effect: 1 Slide Up, 2 Slide Down, 3 Arpeggio, 4 Pulse W, 5 Volume (. none)  value: hex 00-FF\n";
    char buf[32];
    for (int r = 0; r < kRows; ++r)
    {
        std::snprintf(buf, sizeof(buf), "%02X", r);
        s += buf;
        for (int v = 0; v < kVoices; ++v)
        {
            const Cell c = sanitise(unpack(cells[r * kVoices + v]));
            s += " | " + noteTag(c.note) + " ";
            s += insChar(c.ins);
            s += " " + std::string(waveTag(c.wave)) + " ";
            if (c.fx == kFxNone) s += ". ..";
            else { std::snprintf(buf, sizeof(buf), "%d %02X", c.fx, c.val); s += buf; }
        }
        if (withDigi)   // 2.8
        {
            const Cell c = sanitise(unpack(digi[r]));
            s += " | " + noteTag(c.note) + " ";
            s += insChar(c.ins);
            if (c.fx == kFxNone) s += " . ..";
            else { std::snprintf(buf, sizeof(buf), " %d %02X", c.fx, c.val); s += buf; }
        }
        s += "\n";
    }
    if (digis != nullptr) s += digis->toText(used);
    if (bank != nullptr)
    {
        s += "# instruments: adsr, filter type cutoff resonance sweep, pulse width sweep, table WAVE+pitch\n";
        s += bankToText(*bank);
    }
    return s;
}

// 2.4: a whole song: the order list, the loop and every pattern in use, each after a "pattern NN"
// line (rows as in a single pattern file)
inline std::string songToText(const Pattern& song, int rowsPerBeat, const InsBank* bank = nullptr, int chip = -1, int tempo = 0,
                              const DigiBank* digis = nullptr, const int* mix = nullptr)
{
    std::string s = "WaveChip64 song\n";
    s += tempoLine(tempo);
    s += mixLine(mix);
    if (rowsPerBeat > 0) s += "rows/beat " + std::to_string(rowsPerBeat) + "\n";
    if (chip >= 0) s += chip ? "chip 8580\n" : "chip 6581\n";
    s += "# order: the patterns in playing order (hex 01-40); after the last one the song goes on at loop\n";
    char buf[32];
    s += "order";
    const int len = song.orderLength();
    for (int p = 0; p < len; ++p) { std::snprintf(buf, sizeof(buf), " %02X", song.orderAt(p)); s += buf; }
    s += "\n";
    std::snprintf(buf, sizeof(buf), "loop %02X\n", song.loop());
    s += buf;
    s += "# row | voice 1        | voice 2        | voice 3\n";
    s += "# note: C-4, C#4 ... (=== note off, --- empty)  instrument: 1-9, A-Z (. none = preset sound)\n";
    s += "# wave: TRI SAW PUL NOI T+S T+P S+P TSP (... keep)\n";
    s += "# effect: 1 Slide Up, 2 Slide Down, 3 Arpeggio, 4 Pulse W, 5 Volume (. none)  value: hex 00-FF\n";
    if (song.hasDigi()) s += "# fourth field: DIGI column, note and number of the sound (1-8 built in, others: 'digi' lines)\n";
    uint32_t cells[kSlotCells], digi[kRows];
    for (int k = 0; k < kSlots; ++k)
    {
        if (song.slotBlank(k)) continue;
        std::snprintf(buf, sizeof(buf), "pattern %02X\n", k + 1);
        s += buf;
        song.copySlot(k, cells, digi);
        const std::string one = patternToText(cells, 0, nullptr, -1, 0, digi);
        size_t at = 0;                                // only the row lines of it
        while (at < one.size())
        {
            size_t e = one.find('\n', at);
            if (e == std::string::npos) e = one.size();
            const std::string line = one.substr(at, e - at);
            at = e + 1;
            if (line.size() > 3 && line[2] == ' ' && line[3] == '|') s += line + "\n";
        }
    }
    if (digis != nullptr) s += digis->toText(song.digisUsed());   // 2.8
    if (bank != nullptr)
    {
        s += "# instruments: adsr, filter type cutoff resonance sweep, pulse width sweep, table WAVE+pitch\n";
        s += bankToText(*bank);
    }
    return s;
}

namespace detail {

inline int hexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    c = (char)std::toupper((unsigned char)c);
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

inline std::string upper(std::string s)
{
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

inline std::vector<std::string> words(const std::string& s)
{
    std::vector<std::string> w;
    size_t i = 0;
    while (i < s.size())
    {
        while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
        size_t j = i;
        while (j < s.size() && !std::isspace((unsigned char)s[j])) ++j;
        if (j > i) w.push_back(s.substr(i, j - i));
        i = j;
    }
    return w;
}

// "C-4", "C#4", "c4", "===", "OFF", "---": the note value, or -1 if it is not a note
inline int parseNote(const std::string& t0)
{
    const std::string t = upper(t0);
    if (t.empty() || t == "---" || t == "..." || t == "-") return kNoteEmpty;
    if (t == "===" || t == "OFF" || t == "^^^") return kNoteOff;
    static const int base[7] = { 9, 11, 0, 2, 4, 5, 7 };   // A B C D E F G
    if (t[0] < 'A' || t[0] > 'G') return -1;
    int semi = base[t[0] - 'A'];
    size_t i = 1;
    if (i < t.size() && (t[i] == '#' || t[i] == '-')) { if (t[i] == '#') ++semi; ++i; }
    if (i + 1 != t.size() || t[i] < '0' || t[i] > '9') return -1;
    const int midi = (t[i] - '0' + 1) * 12 + semi;
    if (midi < kMidiLow || midi > kMidiLow + kNumPitches - 1) return -1;
    return noteForMidi(midi);
}

inline int parseWave(const std::string& t0)
{
    const std::string t = upper(t0);
    for (int w = 0; w < kNumWaves; ++w)
        if (t == waveTag(w)) return w;
    if (t == "---" || t == "." || t == "..") return 0;
    return -1;
}

inline bool parseHex(const std::string& t, int maxDigits, int& out)
{
    if (t.empty() || (int)t.size() > maxDigits) return false;
    int v = 0;
    for (char c : t) { const int d = hexDigit(c); if (d < 0) return false; v = v * 16 + d; }
    out = v;
    return true;
}
inline bool parseSigned(const std::string& t, int lo, int hi, int& out)
{
    if (t.empty()) return false;
    size_t i = (t[0] == '+' || t[0] == '-') ? 1 : 0;
    if (i >= t.size() || t.size() - i > 3) return false;
    int v = 0;
    for (; i < t.size(); ++i) { if (t[i] < '0' || t[i] > '9') return false; v = v * 10 + (t[i] - '0'); }
    if (t[0] == '-') v = -v;
    if (v < lo || v > hi) return false;
    out = v;
    return true;
}

// 2.2: "instrument 1  adsr ... table ..." (words in upper case) -> index 1..35 and its data, or 0
inline int parseInstrument(const std::vector<std::string>& w, InsData& d)
{
    if (w.size() < 2 || w[0] != "INSTRUMENT" || w[1].size() != 1) return 0;
    const int idx = insFromChar(w[1][0]);
    if (idx < 1) return 0;
    d = initIns();
    size_t i = 2;
    auto hexAt = [&w](size_t k, int digits, int lo, int hi, int& out) {
        int v; if (k < w.size() && parseHex(w[k], digits, v) && v >= lo && v <= hi) { out = v; return true; } return false; };
    int v = 0;
    while (i < w.size())
    {
        const std::string& key = w[i];
        if (key == "ADSR")
        {
            for (int k = 0; k < 4; ++k) if (hexAt(i + 1 + k, 1, 0, 15, v)) d.b[kIA + k] = (uint8_t)v;
            i += 5;
        }
        else if (key == "FILTER")
        {
            if (i + 1 < w.size())
            {
                const std::string& t = w[i + 1];
                d.b[kIFilter] = (uint8_t)(t == "LP" ? 1 : t == "BP" ? 2 : t == "HP" ? 3 : 0);
            }
            if (hexAt(i + 2, 2, 0, 255, v)) d.b[kICut] = (uint8_t)v;
            if (hexAt(i + 3, 1, 0, 15, v)) d.b[kIRes] = (uint8_t)v;
            if (i + 4 < w.size() && parseSigned(w[i + 4], kSweepMin, kSweepMax, v)) d.b[kICutSweep] = (uint8_t)(v + 128);
            i += 5;
        }
        else if (key == "PULSE")
        {
            if (hexAt(i + 1, 2, 0, 255, v)) d.b[kIPw] = (uint8_t)v;
            if (i + 2 < w.size() && parseSigned(w[i + 2], kSweepMin, kSweepMax, v)) d.b[kIPwSweep] = (uint8_t)(v + 128);
            i += 3;
        }
        else if (key == "RING" || key == "SYNC" || key == "SPEED")
        {
            const int f = key == "RING" ? kIRing : key == "SYNC" ? kISync : kISpeed;
            if (i + 1 < w.size() && parseSigned(w[i + 1], f == kISpeed ? 1 : 0, f == kISpeed ? 4 : 2, v)) d.b[f] = (uint8_t)v;
            i += 2;
        }
        else if (key == "STOP")         // 2.13.1; older versions pass over it
        {
            if (i + 1 < w.size() && parseSigned(w[i + 1], 0, kStopMax, v)) d.b[kIStop] = (uint8_t)v;
            i += 2;
        }
        else if (key == "LOOP")
        {
            if (i + 1 < w.size())
            {
                if (w[i + 1] == "OFF") d.b[kILoop] = (uint8_t)kLoopOff;
                else if (hexAt(i + 1, 2, 0, 15, v)) d.b[kILoop] = (uint8_t)v;
            }
            i += 2;
        }
        else if (key == "TABLE")
        {
            int st = 0;
            for (++i; i < w.size() && st < kInsSteps; ++i)
            {
                const std::string& t = w[i];
                if (t.size() < 5 || (t[3] != '+' && t[3] != '-')) break;
                const std::string tag = t.substr(0, 3);
                int code = -1;
                if (tag == "...") code = 1;
                else for (int x = 1; x < kNumWaves; ++x) if (tag == waveTag(x)) code = x + 1;
                int pitch = 0;
                if (code < 0 || !parseSigned(t.substr(3), kPitchMin, kPitchMax, pitch)) break;
                d.setStep(st++, code, pitch);
            }
            for (int s = st; s < kInsSteps; ++s) d.setStep(s, 0, 0);
        }
        else ++i;
    }
    sanitiseIns(d);
    return idx;
}

} // namespace detail

// Reads a pattern from text into cells (kRows * kVoices packed). rowsPerBeat gets the
// "rows/beat" value or 0. Returns false if the text holds no pattern at all (no header
// and no row line); single bad fields are skipped.
// 2.2: ins (kNumIns entries, may be null) gets the instruments the text defines, their bits are
// set in insMask; chip gets 0 (6581), 1 (8580) or -1 (not named).
// 2.4: song files. Rows before any "pattern NN" line go to pattern 1 (song.cells[0..191]);
// isSong is set when the text has "pattern" or "order" lines (a song file replaces the whole
// song, a plain pattern file only the pattern being edited).
inline bool textToSong(const std::string& text, SongData& song, int& rowsPerBeat, bool& isSong,
                       InsData* ins = nullptr, uint64_t* insMask = nullptr, int* chip = nullptr, int* tempo = nullptr,
                       std::vector<DigiDef>* digis = nullptr, int* mix = nullptr, bool* hasMix = nullptr)
{
    if (mix) for (int k = 0; k < 4; ++k) mix[k] = 100;   // 2.8
    if (hasMix) *hasMix = false;
    if (digis) digis->clear();   // 2.8
    int bpmLine = 0, bpmNote = 0;   // 2.7: the "bpm" line wins over the converter's comment
    if (tempo) *tempo = 0;
    song.clear();
    isSong = false;
    int slot = 0;
    uint32_t* cells = song.cells;
    rowsPerBeat = 0;
    if (insMask) *insMask = 0u;
    if (chip) *chip = -1;
    bool found = false;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t a = 0;
        while (a < line.size() && std::isspace((unsigned char)line[a])) ++a;
        if (a >= line.size()) continue;
        if (line[a] == '#')
        {   // 2.7: "# MPC: 93.75 BPM, ..." (files converted before 2.7)
            if (bpmNote == 0 && line.size() < 400)
            {
                const std::string c = detail::upper(line.substr(a));
                const size_t m = c.find("MPC:");
                if (m != std::string::npos && c.find("BPM", m) != std::string::npos) bpmNote = parseTempo(c, m + 4);
            }
            continue;
        }
        const std::string up = detail::upper(line.substr(a));
        if (up.compare(0, 3, "BPM") == 0 && up.find('|') == std::string::npos) { bpmLine = parseTempo(up, 3); continue; }   // 2.7
        if (up.compare(0, 4, "MIX ") == 0 && up.find('|') == std::string::npos)   // 2.8
        {
            const std::vector<std::string> w = detail::words(up);
            int v = 0;
            for (size_t k = 1; mix && k < w.size() && k <= 4; ++k)
                if (detail::parseSigned(w[k], 0, 100, v)) { mix[k - 1] = v; if (hasMix) *hasMix = true; }
            continue;
        }
        if (up.compare(0, 10, "WAVECHIP64") == 0) { found = true; continue; }
        if (up.compare(0, 9, "ROWS/BEAT") == 0)
        {
            const int n = std::atoi(up.c_str() + 9);
            for (int k = 0; k < kNumSpeeds; ++k)
                if (kRowsPerBeat[k] == n) rowsPerBeat = n;
            continue;
        }
        if (up.compare(0, 4, "CHIP") == 0)   // 2.2
        {
            if (chip && up.find("8580") != std::string::npos) *chip = 1;
            else if (chip && up.find("6581") != std::string::npos) *chip = 0;
            continue;
        }
        if (up.compare(0, 5, "DIGI ") == 0 && up.find('|') == std::string::npos)   // 2.8
        {
            const std::vector<std::string> w = detail::words(up);
            DigiDef x;
            if (w.size() >= 2 && w[1].size() == 1) x.slot = insFromChar(w[1][0]);
            for (size_t k = 2; k + 1 < w.size() && w[k] != "NAME"; ++k)
            {
                if (w[k] == "RATE") { const int v = std::atoi(w[k + 1].c_str()); if (v >= 500 && v <= 48000) x.d.rate = v; }
                if (w[k] == "NOTE") { const int v = detail::parseNote(w[k + 1]); if (v >= kNoteFirst) x.d.root = midiForNote(v); }
            }
            const size_t nm = up.find(" NAME ");
            x.d.name = digiName(nm == std::string::npos ? std::string("DIGI") + (w.size() >= 2 ? " " + w[1] : std::string()) : up.substr(nm + 6));
            if (digis && digis->size() < 64) digis->push_back(std::move(x));
            continue;
        }
        if (up.compare(0, 5, "DATA ") == 0 && up.find('|') == std::string::npos)
        {
            if (digis && !digis->empty())
                for (size_t k = 5; k < up.size() && (int)digis->back().d.s.size() < kDigiMaxLen; ++k)
                {
                    const int h = detail::hexDigit(up[k]);
                    if (h >= 0) digis->back().d.s.push_back((uint8_t)h);
                }
            continue;
        }
        if (up.compare(0, 10, "INSTRUMENT") == 0)   // 2.2
        {
            InsData d;
            const int idx = detail::parseInstrument(detail::words(up), d);
            if (idx > 0 && ins != nullptr) { ins[idx] = d; if (insMask) *insMask |= (uint64_t)1 << idx; }
            continue;
        }
        if (up.compare(0, 7, "PATTERN") == 0 && up.find('|') == std::string::npos)   // 2.4
        {
            const std::vector<std::string> w = detail::words(up);
            int n = 0;
            if (w.size() >= 2 && detail::parseHex(w[1], 2, n) && n >= 1 && n <= kSlots)
            {
                slot = n - 1;
                cells = song.cells + slot * kSlotCells;
                isSong = found = true;
            }
            continue;
        }
        if (up.compare(0, 5, "ORDER") == 0 && up.find('|') == std::string::npos)     // 2.4
        {
            const std::vector<std::string> w = detail::words(up);
            int pos = 0;
            for (size_t k = 1; k < w.size() && pos < kOrderMax; ++k)
            {
                int n = 0;
                if (!detail::parseHex(w[k], 2, n) || n < 1 || n > kSlots) break;
                song.order[pos++] = (uint8_t)n;
            }
            isSong = found = true;
            continue;
        }
        if (up.compare(0, 4, "LOOP") == 0 && up.find('|') == std::string::npos)      // 2.4
        {
            const std::vector<std::string> w = detail::words(up);
            int n = 0;
            if (w.size() >= 2 && detail::parseHex(w[1], 2, n) && n < kOrderMax) song.loop = n;
            continue;
        }
        const size_t bar = line.find('|', a);
        if (bar == std::string::npos) continue;
        const std::vector<std::string> head = detail::words(line.substr(a, bar - a));
        if (head.size() != 1 || head[0].size() > 2) continue;
        const int d0 = detail::hexDigit(head[0][0]);
        const int d1 = head[0].size() > 1 ? detail::hexDigit(head[0][1]) : 0;
        if (d0 < 0 || d1 < 0) continue;
        const int row = head[0].size() > 1 ? d0 * 16 + d1 : d0;
        if (row >= kRows) continue;
        found = true;
        size_t p = bar + 1;
        for (int v = 0; v < kCols && p <= line.size(); ++v)
        {
            size_t q = line.find('|', p);
            if (q == std::string::npos) q = line.size();
            std::vector<std::string> w = detail::words(line.substr(p, q - p));
            p = q + 1;
            Cell c;
            if (v == kDigi)   // 2.8: note, number, effect, value: the same order without a waveform
            {
                if (w.size() > 1 && w[1].size() == 1 && insFromChar(w[1][0]) >= 1) c.ins = (uint8_t)insFromChar(w[1][0]);
                if (w.size() > 1) w[1] = "...";
            }
            else
            // 2.2: "C-3 1 PUL 4 30" (5 words) or one character 1-9, A-Z after the note: the instrument
            if (w.size() >= 5 || (w.size() >= 2 && w[1].size() == 1 && insFromChar(w[1][0]) >= 1))
            {
                const int d = w[1].size() == 1 ? insFromChar(w[1][0]) : -1;
                if (d > 0) c.ins = (uint8_t)d;
                w.erase(w.begin() + 1);
            }
            if (w.size() > 0) { const int n = detail::parseNote(w[0]); if (n >= 0) c.note = (uint8_t)n; }
            if (w.size() > 1) { const int x = detail::parseWave(w[1]); if (x >= 0) c.wave = (uint8_t)x; }
            if (w.size() > 2 && w[2].size() == 1 && w[2][0] >= '1' && w[2][0] <= '0' + kNumFx - 1)
            {
                int val = 0;
                if (w.size() > 3 && w[3].size() <= 2)
                {
                    const int h = detail::hexDigit(w[3][0]);
                    const int l = w[3].size() > 1 ? detail::hexDigit(w[3][1]) : 0;
                    if (h >= 0 && l >= 0) val = w[3].size() > 1 ? h * 16 + l : h;
                }
                c.fx = (uint8_t)(w[2][0] - '0');
                c.val = (uint8_t)val;
            }
            if (v == kDigi) { c.wave = 0; song.digi[slot * kRows + row] = pack(sanitise(c)); }
            else cells[row * kVoices + v] = pack(sanitise(c));
        }
    }
    if (tempo) *tempo = bpmLine > 0 ? bpmLine : bpmNote;
    return found;
}

// 2.6: one instrument as a file of its own (the USER bank): a header and an "instrument" line. A song or
// pattern file works too: its first instrument is taken.
inline std::string instrumentToText(const InsData& d)
{
    return "WaveChip64 instrument\n# rename this file to rename the sound; the number after 'instrument' does not matter\n" + insToText(1, d) + "\n";
}
inline bool textToInstrument(const std::string& text, InsData& d)
{
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::vector<std::string> w = detail::words(detail::upper(text.substr(pos, end - pos)));
        pos = end + 1;
        if (!w.empty() && w[0] == "INSTRUMENT" && detail::parseInstrument(w, d) > 0) return true;
    }
    return false;
}

// ---------------------------------------------------------------- the worker

class FileWorker
{
public:
    static constexpr int kMaxFiles = 256, kNameLen = 32;   // 2.10: 256 (was 64)
    static constexpr int kMaxIns = 128;   // 2.6: files of the USER bank
    enum Result { kNone, kLoaded, kLoadFailed, kSaved, kSaveFailed, kInsLoaded, kInsLoadFailed, kInsSaved, kInsSaveFailed, kInsDeleted, kInsDeleteFailed,
                  kFoundSong, kFoundPattern, kDeleted, kDeleteFailed };   // 2.8.2, 2.9

    FileWorker() = default;
    FileWorker(const FileWorker&) = delete;
    FileWorker& operator=(const FileWorker&) = delete;
    ~FileWorker() { stop(); }

    // pattern: read by SAVE (its cells are atomics). Scans the folders once, then starts the thread.
    void start(const Pattern* pattern, const InsBank* bank = nullptr, DigiBank* digis = nullptr)
    {
        pattern_ = pattern;
        digis_ = digis;
        bank_ = bank;
        rescan(0);
        seenGen_ = gen_.load();   // the first list does not move the saved selection
        rescanIns(0);
        seenInsGen_ = insGen_.load();
        digiSaveFolder();
        quit_.store(false);
        try { thread_ = std::thread([this] { run(); }); }
        catch (...) { }   // no thread: the list stays, LOAD and SAVE answer "failed"
    }
    void stop()
    {
        quit_.store(true);
        if (thread_.joinable()) thread_.join();
    }

    // ---- screen thread: the name of entry `value` of the list (value wraps around)
    std::string nameFor(int value) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        if (l.count <= 0) return "(no files)";
        const int i = ((value % l.count) + l.count) % l.count;
        return std::string(l.names[i]);
    }

    // ---- audio thread (no allocation, no waiting)
    // 2.8.3: where the file `name` is in the list now (-1: not there, or only a drive's info line)
    int indexOf(const char* name) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        if (name == nullptr || name[0] == 0 || name[0] == '(') return -1;
        for (int i = 0; i < l.count; ++i)
            if (std::strncmp(l.names[i], name, kNameLen) == 0) return i;
        return -1;
    }
    // 2.9: entry `value` is a file of the player's own (in a "WaveChip64 Patterns" folder): DEL may delete it
    bool ownFile(int value) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        if (l.count <= 0) return false;
        return l.own[((value % l.count) + l.count) % l.count];
    }
    // 2.9: as requestInsDelete: the name and the list's number go along, so a list that changed meanwhile
    // deletes nothing. After kDeleted, index() is the entry selected now (the next file).
    bool requestDelete(int value)
    {
        const int n = count();
        if (busy_ || n <= 0 || !thread_.joinable() || !ownFile(value)) return false;
        reqIndex_ = ((value % n) + n) % n;
        nameInto(reqIndex_, reqName_);
        reqGen_ = seenGen_;
        busy_ = true;
        req_.store(7, std::memory_order_release);
        return true;
    }
    // 2.11: all files of the player's own folder whose first entry is `first`, then the folder itself
    bool requestDeleteFolder(int first)
    {
        if (busy_ || !thread_.joinable() || first < 0 || folderOf(first) != first || !ownFile(first)) return false;
        reqIndex_ = first;
        std::memcpy(reqName_, folderName(first), kNameLen);
        reqName_[kNameLen - 1] = 0;
        reqGen_ = seenGen_;
        busy_ = true;
        req_.store(9, std::memory_order_release);
        return true;
    }
    // 2.4.9: the same name as plain characters (at most kNameLen - 1 and a 0)
    void nameInto(int value, char* out) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        if (l.count <= 0) { std::memcpy(out, "(no files)", 11); return; }
        std::memcpy(out, l.names[((value % l.count) + l.count) % l.count], kNameLen);
        out[kNameLen - 1] = 0;
    }
    // 2.6: the USER bank: the same services for single instruments
    int insCount() const { return insLists_[insActive_.load(std::memory_order_acquire)].count; }
    void insNameInto(int value, char* out) const
    {
        const InsList& l = insLists_[insActive_.load(std::memory_order_acquire)];
        if (l.count <= 0) { std::memcpy(out, "(no sounds yet)", 16); return; }
        std::memcpy(out, l.names[((value % l.count) + l.count) % l.count], kNameLen);
        out[kNameLen - 1] = 0;
    }
    // 2.10: the USER sound with exactly this data names the instrument (TRACKER shows names)
    bool insNameFor(const InsData& d, char* out) const
    {
        const InsList& l = insLists_[insActive_.load(std::memory_order_acquire)];
        for (int i = 0; i < l.count; ++i)
            if (l.known[i] && std::memcmp(l.data[i].b, d.b, kInsBytes) == 0) { std::memcpy(out, l.names[i], kNameLen); out[kNameLen - 1] = 0; return true; }
        return false;
    }
    bool requestInsLoad(int value)
    {
        const int n = insCount();
        if (busy_ || n <= 0 || !thread_.joinable()) return false;
        reqIndex_ = ((value % n) + n) % n;
        busy_ = true;
        req_.store(3, std::memory_order_release);
        return true;
    }
    bool requestInsSave(const InsData& d)
    {
        if (busy_ || !thread_.joinable()) return false;
        reqIns_ = d;
        busy_ = true;
        req_.store(4, std::memory_order_release);
        return true;
    }
    // the list's number and the name go with the request: if the list changed since the caller last
    // looked (insListMoved), the index may mean another file, so nothing is deleted
    bool requestInsDelete(int value)
    {
        const int n = insCount();
        if (busy_ || n <= 0 || !thread_.joinable()) return false;
        reqIndex_ = ((value % n) + n) % n;
        insNameInto(reqIndex_, reqName_);
        reqGen_ = seenInsGen_;
        busy_ = true;
        req_.store(5, std::memory_order_release);
        return true;
    }
    const InsData& insLoaded() const { return resOneIns_; }   // after kInsLoaded
    int insListMoved()   // as listMoved
    {
        const unsigned g = insGen_.load(std::memory_order_acquire);
        if (g == seenInsGen_) return -1;
        seenInsGen_ = g;
        return insMoved_.load(std::memory_order_relaxed);
    }
    void setInsSelected(int value) { insSelected_.store(value, std::memory_order_relaxed); }
    int count() const { return lists_[active_.load(std::memory_order_acquire)].count; }
    bool busy() const { return busy_; }
    // value: "Pat File" (wraps around); returns false if a request is still running or there is nothing to load
    // 2.8.2: fresh: whatever the file holds becomes the only thing in the tracker (its digis too)
    bool requestLoad(int value, bool fresh = false)
    {
        const int n = count();
        if (busy_ || n <= 0 || !thread_.joinable()) return false;
        reqIndex_ = ((value % n) + n) % n;
        reqFresh_ = fresh;
        busy_ = true;
        req_.store(1, std::memory_order_release);
        return true;
    }
    // 2.10.1: loads a file that was just written (the SID page): looks for it first, so the list holds it.
    // After kLoaded, index() is its place in the list (-1: the list is full). *path must stay until poll() answers.
    bool requestLoadPath(const std::string* path)
    {
        if (busy_ || path == nullptr || path->empty() || !thread_.joinable()) return false;
        reqPath_ = path;
        reqFresh_ = true;
        busy_ = true;
        req_.store(8, std::memory_order_release);
        return true;
    }
    // 2.10, for the list on TRACKER: 0 = a drive's info line, 1 = came with the plugin, 2 = the player's own
    int kindOf(int value) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        if (value < 0 || value >= l.count || l.names[value][0] == '(') return 0;
        return l.own[value] ? 2 : 1;
    }
    // 2.10.1: folders inside a pattern folder. The first entry of the folder that entry `value` is in (-1: in none).
    int folderOf(int value) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        return value >= 0 && value < l.count ? l.first[value] : -1;
    }
    const char* folderName(int first) const { return lists_[active_.load(std::memory_order_acquire)].folder[first >= 0 && first < kMaxFiles ? first : 0]; }
    int folderSize(int first) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        int n = 0;
        for (int i = std::max(0, first); i < l.count && l.first[i] == first; ++i) ++n;
        return n;
    }
    // 2.8.2: only looks whether the file is a song or one pattern: kFoundSong, kFoundPattern or kLoadFailed
    bool requestPeek(int value)
    {
        const int n = count();
        if (busy_ || n <= 0 || !thread_.joinable()) return false;
        reqIndex_ = ((value % n) + n) % n;
        busy_ = true;
        req_.store(6, std::memory_order_release);
        return true;
    }
    bool requestSave(int value, int rowsPerBeat, int chip = -1, int tempo = 0, const int* mix = nullptr)
    {
        if (busy_ || !thread_.joinable()) return false;
        const int n = count();
        reqIndex_ = n > 0 ? ((value % n) + n) % n : -1;
        reqSpeed_ = rowsPerBeat;
        reqChip_ = chip;
        reqTempo_ = tempo;
        for (int k = 0; k < 4; ++k) reqMix_[k] = mix ? mix[k] : 100;   // 2.8
        busy_ = true;
        req_.store(2, std::memory_order_release);
        return true;
    }
    // A finished request (kNone while there is none). After kLoaded, song() and rowsPerBeat()
    // hold what was read (isSong(): a song file; else the pattern is song().cells[0..191]);
    // after kSaved, index() is the new file's place in the list.
    Result poll()
    {
        const int r = result_.exchange(kNone, std::memory_order_acq_rel);
        if (r != kNone) busy_ = false;
        if (r == kFoundSong || r == kFoundPattern) foundPattern_ = r == kFoundPattern;
        return (Result)r;
    }
    bool foundPattern() const { return foundPattern_; }   // 2.8.2: after requestPeek: one pattern, not a song
    const SongData& song() const { return song_; }
    bool isSong() const { return resIsSong_; }
    int rowsPerBeat() const { return resSpeed_; }
    // 2.2: after kLoaded, the instruments the file defines (bit i of insMask) and its chip (-1 = none)
    uint64_t insMask() const { return resInsMask_; }
    const InsData& ins(int i) const { return resIns_[i >= 0 && i < kNumIns ? i : 0]; }
    int chip() const { return resChip_; }
    int tempo() const { return resTempo_; }   // 2.7: 1/100 BPM, 0 = the file names none
    bool hasMix() const { return resHasMix_; }        // 2.8: the file names the mixer
    int mix(int k) const { return resMix_[k & 3]; }   // 100 where it does not
    int index() const { return resIndex_; }
    // The list changed (a drive came or went, a file was added): where the selected file is now.
    // Returns -1 if nothing changed since the last call.
    int listMoved()
    {
        const unsigned g = gen_.load(std::memory_order_acquire);
        if (g == seenGen_) return -1;
        seenGen_ = g;
        return movedIndex_.load(std::memory_order_relaxed);
    }
    // tell the worker which entry is selected (so a rescan can keep it selected)
    void setSelected(int value) { selected_.store(value, std::memory_order_relaxed); }

    // ---- folders (public for the test)
    static std::string userFolderName() { return "WaveChip64 Patterns"; }
    static std::string insFolderName() { return "WaveChip64 Instruments"; }   // 2.6
    static std::string digiFolderName() { return "WaveChip64 Digis"; }        // 2.8
    // 2.8, any thread: the bank got the sounds of a project; the WAV files fill the free numbers again
    void digisReplaced() { refill_.store(true); }
    // the top of the drive the plugin is on ("" if the plugin is not in a "VST2 Plugins" folder)
    static std::string driveRoot()
    {
        const std::string& pf = mpc::pluginFolder();
        if (pf.empty()) return std::string();
        const std::string vst = mpc::detail::parentOf(pf);
        if (mpc::detail::baseNameOf(vst) != "VST2 Plugins") return std::string();
        return mpc::detail::parentOf(vst);
    }
    static std::string saveFolder()
    {
        const std::string root = driveRoot();
        return root.empty() ? mpc::contentPath("Patterns") : root + "/" + userFolderName();
    }

private:
    friend class SidWorker;   // 2.10: the same drives and folders (sid_worker.h)
    struct List { int count = 0; char names[kMaxFiles][kNameLen] = {}; bool own[kMaxFiles] = {};
                  int16_t first[kMaxFiles] = {}; char folder[kMaxFiles][kNameLen] = {}; };   // folder: at its first entry
    struct InsList { int count = 0; char names[kMaxIns][kNameLen] = {}; InsData data[kMaxIns]; bool known[kMaxIns] = {}; };
    struct Entry { std::string name, path, folder, sub; };   // sub: the folder inside the pattern folder `folder`

    static bool sameText(const std::string& a, const std::string& b)
    {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
        return true;
    }
    static bool isTxt(const std::string& f)
    {
        return f.size() > 4 && f[0] != '.' && sameText(f.substr(f.size() - 4), ".txt");
    }

    static void listDir(const std::string& dir, std::vector<std::string>& files, bool dirsOnly)
    {
#if defined(_WIN32)
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA((dir + "/*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do
        {
            const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (isDir == dirsOnly && fd.cFileName[0] != '.') files.push_back(fd.cFileName);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
#else
        DIR* d = opendir(dir.c_str());
        if (d == nullptr) return;
        while (dirent* e = readdir(d))
        {
            if (e->d_name[0] == '.') continue;
            struct stat st;
            if (stat((dir + "/" + e->d_name).c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode) == dirsOnly) files.push_back(e->d_name);
        }
        closedir(d);
#endif
    }

    // by name, small = capital, numbers by value ("TETRIS 2" before "TETRIS 10")
    static int compareNames(const std::string& a, const std::string& b)
    {
        size_t i = 0, j = 0;
        while (i < a.size() && j < b.size())
        {
            if (std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j]))
            {
                while (i + 1 < a.size() && a[i] == '0' && std::isdigit((unsigned char)a[i + 1])) ++i;
                while (j + 1 < b.size() && b[j] == '0' && std::isdigit((unsigned char)b[j + 1])) ++j;
                size_t x = i, y = j;
                while (x < a.size() && std::isdigit((unsigned char)a[x])) ++x;
                while (y < b.size() && std::isdigit((unsigned char)b[y])) ++y;
                if (x - i != y - j) return x - i < y - j ? -1 : 1;
                const int c = a.compare(i, x - i, b, j, y - j);
                if (c != 0) return c;
                i = x; j = y;
                continue;
            }
            const int x = std::tolower((unsigned char)a[i++]), y = std::tolower((unsigned char)b[j++]);
            if (x != y) return x - y;
        }
        return a.size() - i == b.size() - j ? 0 : i < a.size() ? 1 : -1;
    }

    // 2.4.7: "WaveChip64 Patterns", "wavechip64_patterns" ... : letters and digits only, lower case
    static std::string plainName(const std::string& s)
    {
        std::string o;
        for (char c : s) if (std::isalnum((unsigned char)c)) o += (char)std::tolower((unsigned char)c);
        return o;
    }
#if !defined(_WIN32)
    static bool isDirectory(const std::string& p)
    {
        struct stat st;
        return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }
    // the pattern folders at the top of one drive
    static void patternDirs(const std::string& root, std::vector<std::string>& out, const std::string& folder = userFolderName())
    {
        const size_t before = out.size();
        if (DIR* d = opendir(root.c_str()))
        {
            const std::string want = plainName(folder);
            while (dirent* e = readdir(d))
            {
                const std::string name = e->d_name;
                if (name[0] == '.' || plainName(name) != want) continue;
                if (isDirectory(root + "/" + name)) out.push_back(root + "/" + name);
            }
            closedir(d);
        }
        // a drive that cannot be listed: try the name itself (not in addition: sticks do not tell
        // capitals apart, the folder would be found twice)
        const std::string exact = root + "/" + folder;
        if (out.size() == before && isDirectory(exact)) out.push_back(exact);
    }
    // where drives are mounted, from the text of /proc/mounts (spaces are written as \040)
    static void mountPoints(const std::string& text, std::vector<std::string>& out)
    {
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            const std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            const size_t a = line.find(' ');
            if (a == std::string::npos) continue;
            const size_t b = line.find(' ', a + 1);
            const std::string raw = line.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
            std::string p;
            for (size_t i = 0; i < raw.size(); ++i)
                if (raw[i] == '\\' && i + 3 < raw.size() && raw[i + 1] >= '0' && raw[i + 1] <= '3')
                {
                    p += (char)((raw[i + 1] - '0') * 64 + (raw[i + 2] - '0') * 8 + (raw[i + 3] - '0'));
                    i += 3;
                }
                else p += raw[i];
            if (p.compare(0, 7, "/media/") == 0 || p.compare(0, 11, "/run/media/") == 0
                || p.compare(0, 5, "/mnt/") == 0 || p == "/nvme") out.push_back(p);
        }
    }
#endif

#if !defined(_WIN32)
    static std::vector<std::string> allDrives()   // removable drives (USB sticks, SD cards) and the inner one
    {
        std::vector<std::string> drives, names;
        std::string mounts;
        if (readSmallFile("/proc/mounts", mounts)) mountPoints(mounts, drives);
        listDir("/media", names, true);
        for (const std::string& n : names) drives.push_back("/media/" + n);
        std::sort(drives.begin(), drives.end());
        drives.erase(std::unique(drives.begin(), drives.end()), drives.end());
        return drives;
    }
#endif

    // 2.4.8: what the search saw on a drive, as a line at the end of the list: "(STICK: 3 files)",
    // "(STICK: no folder)" ... so a player can see why a file is missing.
    static std::string driveInfo(const std::string& drive, int dirs, int txt, int other, int err)
    {
        std::string n = mpc::detail::baseNameOf(drive);
        if (n.size() > 12) n.resize(12);
        char b[64];
        if (err != 0)       std::snprintf(b, sizeof(b), "(%s: error %d)", n.c_str(), err);
        else if (dirs == 0) std::snprintf(b, sizeof(b), "(%s: no folder)", n.c_str());
        else if (txt == 0)  std::snprintf(b, sizeof(b), "(%s: 0 of %d .txt)", n.c_str(), other);
        else                std::snprintf(b, sizeof(b), "(%s: %d file%s)", n.c_str(), txt, txt == 1 ? "" : "s");
        return b;
    }

    // every folder that may hold patterns, the save folder first, the shipped files last; info gets
    // the drive lines (2.4.8)
    static std::vector<std::string> folders(std::vector<std::string>& info)
    {
        info.clear();
        std::vector<std::string> f;
        auto add = [&f](const std::string& d) {
            for (const std::string& x : f) if (x == d) return;
            f.push_back(d);
        };
        add(saveFolder());
#if !defined(_WIN32)
        const std::vector<std::string> drives = allDrives();
        for (const std::string& d : drives)
        {
            std::vector<std::string> dirs;
            int err = 0, txt = 0, other = 0;
            errno = 0;
            if (DIR* t = opendir(d.c_str())) { errno = 0; if (readdir(t) == nullptr) err = errno; closedir(t); }
            else err = errno;
            patternDirs(d, dirs);
            for (const std::string& p : dirs)
            {
                add(p);
                std::vector<std::string> files;
                listDir(p, files, false);
                for (const std::string& f : files) ++(isTxt(f) ? txt : other);
                std::vector<std::string> subs;
                listDir(p, subs, true);
                for (const std::string& s : subs)
                {
                    files.clear();
                    listDir(p + "/" + s, files, false);
                    for (const std::string& f : files) if (isTxt(f)) ++txt;
                }
            }
            const std::string n = mpc::detail::baseNameOf(d);   // the MPC's own system areas are no drives
            if (n.compare(0, 4, "acvs") == 0 || (n.compare(0, 4, "az01") == 0 && n.find("-sd") == std::string::npos)) continue;
            info.push_back(driveInfo(d, (int)dirs.size(), txt, other, dirs.empty() ? err : 0));
        }
        if (info.empty()) info.push_back("(no USB stick or card)");
#endif
        add(mpc::contentPath("Patterns"));
        return f;
    }

    // Builds the list again; keeps the entry `keepValue` selected if it is still there
    // (or selects the file selectPath).
    void rescan(int keepValue, const std::string& selectPath = std::string())
    {
        std::vector<Entry> found;
        std::vector<std::string> info;
        for (const std::string& dir : folders(info))
        {
            std::vector<std::string> files;
            listDir(dir, files, false);
            for (const std::string& f : files)
                if (isTxt(f) && (int)found.size() < kMaxFiles)
                    found.push_back(Entry{ f.substr(0, f.size() - 4), dir + "/" + f, dir, std::string() });
            std::vector<std::string> subs;                  // 2.10.1: one level of folders, e.g. one per SID file
            listDir(dir, subs, true);
            for (const std::string& s : subs)
            {
                files.clear();
                listDir(dir + "/" + s, files, false);
                for (const std::string& f : files)
                    if (isTxt(f) && (int)found.size() < kMaxFiles)
                        found.push_back(Entry{ f.substr(0, f.size() - 4), dir + "/" + s + "/" + f, dir, s });
            }
        }
        // 2.4.7: the player's own files first, then the shipped ones, each by name
        const std::string shipped = mpc::contentPath("Patterns");
        std::stable_sort(found.begin(), found.end(), [&shipped](const Entry& a, const Entry& b) {
            if ((a.folder == shipped) != (b.folder == shipped)) return b.folder == shipped;
            // a folder stands where its name belongs, its files together behind it
            if (const int c = compareNames(a.sub.empty() ? a.name : a.sub, b.sub.empty() ? b.name : b.sub)) return c < 0;
            if (a.sub.empty() != b.sub.empty()) return a.sub.empty();
            if (a.sub.empty()) return false;
            if (const int c = (a.folder + "/" + a.sub).compare(b.folder + "/" + b.sub)) return c < 0;   // the same name on two drives
            return compareNames(a.name, b.name) < 0;
        });
        for (const std::string& t : info)   // 2.4.8: not files; LOAD answers "failed" on them
        {
            if ((int)found.size() >= kMaxFiles) found.pop_back();
            found.push_back(Entry{ t, "info:" + t, std::string(), std::string() });
        }
        bool same = found.size() == entries_.size();
        for (size_t i = 0; same && i < found.size(); ++i) same = found[i].path == entries_[i].path;
        if (same && published_) return;

        std::string keepPath = selectPath;
        if (keepPath.empty() && !entries_.empty())
        {
            const int n = (int)entries_.size();
            keepPath = entries_[(size_t)(((keepValue % n) + n) % n)].path;
        }
        int keep = 0;
        for (size_t i = 0; i < found.size(); ++i)
            if (sameText(found[i].path, keepPath)) keep = (int)i;
        publish(found, keep);
    }

    // 2.9: only files in a "WaveChip64 Patterns" folder can be deleted (never the shipped ones, never info lines)
    static bool isOwn(const Entry& e)
    {
        return !e.folder.empty() && e.folder != mpc::contentPath("Patterns")
            && plainName(mpc::detail::baseNameOf(e.folder)) == plainName(userFolderName());
    }
    void doDelete()
    {
        const int i = reqIndex_, n = (int)entries_.size();
        bool ok = false;
        if (reqGen_ == gen_.load(std::memory_order_relaxed) && i >= 0 && i < n && isOwn(entries_[(size_t)i])
            && entries_[(size_t)i].name.substr(0, kNameLen - 1) == reqName_)
        {
            const std::string path = entries_[(size_t)i].path;
            std::string next = i + 1 < n ? entries_[(size_t)i + 1].path : i > 0 ? entries_[(size_t)i - 1].path : std::string();
            if (next.compare(0, 5, "info:") == 0 && i > 0) next = entries_[(size_t)i - 1].path;   // not a drive's line
            const std::string sub = entries_[(size_t)i].sub.empty() ? std::string() : entries_[(size_t)i].folder + "/" + entries_[(size_t)i].sub;
            ok = std::remove(path.c_str()) == 0;
            if (ok)
            {
                if (!sub.empty()) removeEmptyDir(sub);   // 2.10.1: the last file takes its folder along
                rescan(0, next);   // its neighbour becomes the selected one
                resIndex_ = 0;
                for (size_t k = 0; k < entries_.size(); ++k)
                    if (entries_[k].path == next) resIndex_ = (int)k;
            }
        }
        result_.store(ok ? kDeleted : kDeleteFailed, std::memory_order_release);
    }

    // 2.11: only the pattern files the list shows are deleted; the folder goes when nothing else is in it
    void doDeleteFolder()
    {
        const int i = reqIndex_, n = (int)entries_.size();
        bool ok = false;
        if (reqGen_ == gen_.load(std::memory_order_relaxed) && i >= 0 && i < n && isOwn(entries_[(size_t)i])
            && !entries_[(size_t)i].sub.empty() && entries_[(size_t)i].sub.substr(0, kNameLen - 1) == reqName_)
        {
            const std::string folder = entries_[(size_t)i].folder, sub = entries_[(size_t)i].sub;
            std::vector<std::string> paths;
            int end = i;
            for (; end < n && entries_[(size_t)end].folder == folder && entries_[(size_t)end].sub == sub; ++end) paths.push_back(entries_[(size_t)end].path);
            std::string next = end < n ? entries_[(size_t)end].path : i > 0 ? entries_[(size_t)i - 1].path : std::string();
            if (next.compare(0, 5, "info:") == 0 && i > 0) next = entries_[(size_t)i - 1].path;
            ok = true;
            for (const std::string& f : paths) if (std::remove(f.c_str()) != 0) ok = false;
            removeEmptyDir(folder + "/" + sub);
            rescan(0, next);
            resIndex_ = 0;
            for (size_t k = 0; k < entries_.size(); ++k)
                if (entries_[k].path == next) resIndex_ = (int)k;
        }
        result_.store(ok ? kDeleted : kDeleteFailed, std::memory_order_release);
    }

    void publish(const std::vector<Entry>& found, int selectIndex)
    {
        entries_ = found;
        const int next = 1 - active_.load(std::memory_order_relaxed);
        List& l = lists_[next];
        l.count = (int)found.size();
        for (int i = 0; i < l.count; ++i)
        {
            std::snprintf(l.names[i], kNameLen, "%s", found[(size_t)i].name.c_str());
            l.own[i] = isOwn(found[(size_t)i]);   // 2.9
            const Entry& e = found[(size_t)i];    // 2.10.1
            const bool goesOn = i > 0 && !e.sub.empty() && found[(size_t)i - 1].sub == e.sub && found[(size_t)i - 1].folder == e.folder;
            l.first[i] = (int16_t)(e.sub.empty() ? -1 : goesOn ? l.first[i - 1] : i);
            std::snprintf(l.folder[i], kNameLen, "%s", e.sub.c_str());
        }
        active_.store(next, std::memory_order_release);
        movedIndex_.store(selectIndex, std::memory_order_relaxed);
        gen_.fetch_add(1, std::memory_order_release);
        published_ = true;
    }

    // ---- 2.6: the USER bank. One .txt file per sound in "WaveChip64 Instruments" at the top of the
    // plugin's drive (SAVE) and of every other drive.
    static std::string insSaveFolder()
    {
        const std::string root = driveRoot();
        return root.empty() ? std::string() : root + "/" + insFolderName();   // no drive: SAVE answers "failed"
    }
    void rescanIns(int keepValue, const std::string& selectPath = std::string())
    {
        std::vector<std::string> dirs;
        auto add = [&dirs](const std::string& d) { if (!d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d); };
        add(insSaveFolder());
#if !defined(_WIN32)
        for (const std::string& d : allDrives())
        {
            std::vector<std::string> f;
            patternDirs(d, f, insFolderName());
            for (const std::string& x : f) add(x);
        }
#endif
        std::vector<Entry> found;
        for (const std::string& dir : dirs)
        {
            std::vector<std::string> files;
            listDir(dir, files, false);
            for (const std::string& f : files)
                if (isTxt(f) && (int)found.size() < kMaxIns) found.push_back(Entry{ f.substr(0, f.size() - 4), dir + "/" + f, dir });
        }
        std::stable_sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return detail::upper(a.name) < detail::upper(b.name); });
        bool same = found.size() == insEntries_.size();
        for (size_t i = 0; same && i < found.size(); ++i) same = found[i].path == insEntries_[i].path;
        if (same && selectPath.empty()) return;
        std::string keepPath = selectPath;
        if (keepPath.empty() && !insEntries_.empty())
        {
            const int n = (int)insEntries_.size();
            keepPath = insEntries_[(size_t)(((keepValue % n) + n) % n)].path;
        }
        int keep = 0;
        for (size_t i = 0; i < found.size(); ++i) if (found[i].path == keepPath) keep = (int)i;
        const InsList& was = insLists_[insActive_.load(std::memory_order_relaxed)];
        const int next = 1 - insActive_.load(std::memory_order_relaxed);
        InsList& l = insLists_[next];
        l.count = (int)found.size();
        for (int i = 0; i < l.count; ++i)
        {
            std::snprintf(l.names[i], kNameLen, "%s", found[(size_t)i].name.c_str());
            size_t k = 0;                                   // 2.10: the sound itself, read once per file
            while (k < insEntries_.size() && insEntries_[k].path != found[(size_t)i].path) ++k;
            if (k < insEntries_.size() && found[(size_t)i].path != selectPath) { l.data[i] = was.data[k]; l.known[i] = was.known[k]; continue; }
            std::string text;
            InsData d;
            l.known[i] = readSmallFile(found[(size_t)i].path, text) && textToInstrument(text, d);
            sanitiseIns(d);
            l.data[i] = d;
        }
        insEntries_ = found;
        insActive_.store(next, std::memory_order_release);
        insMoved_.store(keep, std::memory_order_relaxed);
        insGen_.fetch_add(1, std::memory_order_release);
    }
    void doInsLoad()
    {
        std::string text;
        InsData d;
        const int i = reqIndex_;
        const bool ok = i >= 0 && i < (int)insEntries_.size() && readSmallFile(insEntries_[(size_t)i].path, text) && textToInstrument(text, d);
        if (ok) resOneIns_ = d;
        result_.store(ok ? kInsLoaded : kInsLoadFailed, std::memory_order_release);
    }
    void doInsDelete()
    {
        const int i = reqIndex_, n = (int)insEntries_.size();
        bool ok = false;
        if (reqGen_ == insGen_.load(std::memory_order_relaxed) && i >= 0 && i < n && insEntries_[(size_t)i].name.substr(0, kNameLen - 1) == reqName_)
        {
            const std::string path = insEntries_[(size_t)i].path;
            const std::string next = i + 1 < n ? insEntries_[(size_t)i + 1].path : i > 0 ? insEntries_[(size_t)i - 1].path : std::string();
            ok = std::remove(path.c_str()) == 0;
            if (ok) rescanIns(0, next);   // its neighbour becomes the selected one
        }
        result_.store(ok ? kInsDeleted : kInsDeleteFailed, std::memory_order_release);
    }
    void doInsSave()
    {
        const std::string dir = insSaveFolder();
        std::string path;
        bool ok = false;
        if (!dir.empty())
        {
            makeDir(dir);
            for (int k = 1; k <= 999 && path.empty(); ++k)   // never overwrites: USER 01, USER 02 ...
            {
                char name[24];
                std::snprintf(name, sizeof(name), "/USER %02d.txt", k);
                if (!mpc::detail::fileExists(dir + name)) path = dir + name;
            }
            const std::string text = instrumentToText(reqIns_);
            if (std::FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "wb"))
            {
                ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
                ok = (std::fclose(f) == 0) && ok;
            }
        }
        if (ok) rescanIns(0, path);   // the new sound becomes the selected one
        result_.store(ok ? kInsSaved : kInsSaveFailed, std::memory_order_release);
    }

    void doPeek()   // 2.8.2
    {
        const int i = reqIndex_;
        std::string text;
        std::unique_ptr<SongData> tmp(new SongData());
        int rpb = 0;
        bool song = false;
        const bool ok = i >= 0 && i < (int)entries_.size() && readSmallFile(entries_[(size_t)i].path, text) && textToSong(text, *tmp, rpb, song);
        result_.store(!ok ? kLoadFailed : song ? kFoundSong : kFoundPattern, std::memory_order_release);
    }

    void doLoad()
    {
        const int i = reqIndex_;
        std::string text;
        std::vector<DigiDef> digis;
        bool read;
        if (reqPath_ != nullptr)   // 2.10.1
        {
            const std::string path = *reqPath_;
            reqPath_ = nullptr;
            read = readSmallFile(path, text);
            if (read) rescan(selected_.load(std::memory_order_relaxed), path);
            resIndex_ = -1;
            for (size_t k = 0; k < entries_.size(); ++k) if (sameText(entries_[k].path, path)) resIndex_ = (int)k;
        }
        else read = i >= 0 && i < (int)entries_.size() && readSmallFile(entries_[(size_t)i].path, text);
        if (!read || !textToSong(text, song_, resSpeed_, resIsSong_, resIns_, &resInsMask_, &resChip_, &resTempo_, &digis, resMix_, &resHasMix_))
        {
            result_.store(kLoadFailed, std::memory_order_release);
            return;
        }
        if (digis_ != nullptr)   // 2.8: a song brings its own sounds; a pattern's sounds are added
        {
            if (resIsSong_ || reqFresh_) { digis_->setAll(digis); refill_.store(true); }
            else
            {
                uint8_t map[kNumDigis];
                digis_->merge(digis, map);
                for (int r = 0; r < kRows; ++r)
                {
                    Cell c = unpack(song_.digi[r]);
                    if (c.ins < kNumDigis) c.ins = map[c.ins];
                    song_.digi[r] = pack(c);
                }
            }
        }
        result_.store(kLoaded, std::memory_order_release);
    }

    static bool readSmallFile(const std::string& path, std::string& out)
    {
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (f == nullptr) return false;
        char buf[4096];
        size_t n;
        bool ok = true;
        while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
        {
            out.append(buf, n);
            if (out.size() > 2048 * 1024) { ok = false; break; }   // not a pattern
        }
        if (std::ferror(f)) ok = false;
        std::fclose(f);
        return ok;
    }

    static void removeEmptyDir(const std::string& d)   // does nothing to a folder that holds anything
    {
#if defined(_WIN32)
        _rmdir(d.c_str());
#else
        rmdir(d.c_str());
#endif
    }
    static void makeDir(const std::string& d)
    {
#if defined(_WIN32)
        _mkdir(d.c_str());
#else
        mkdir(d.c_str(), 0777);
#endif
    }

    void doSave()
    {
        // the folder of the selected file if it is a user folder, else the plugin's drive
        std::string dir = saveFolder();
        const int i = reqIndex_;
        if (i >= 0 && i < (int)entries_.size()
            && mpc::detail::baseNameOf(entries_[(size_t)i].folder) == userFolderName())
            dir = entries_[(size_t)i].folder;
        makeDir(dir);
        // 2.4: a song (more than pattern 1 in use, or an order list) is written as a song file
        const bool song = pattern_->isSong();
        std::string text;
        if (song) text = songToText(*pattern_, reqSpeed_, bank_, reqChip_, reqTempo_, digis_, reqMix_);
        else
        {
            uint32_t cells[kSlotCells], digi[kRows];
            pattern_->copySlot(pattern_->edit(), cells, digi);
            text = patternToText(cells, reqSpeed_, bank_, reqChip_, reqTempo_, digi, digis_, reqMix_);
        }
        std::string path;
        for (int k = 1; k <= 999 && path.empty(); ++k)   // never overwrites: pattern_001.txt / song_001.txt ...
        {
            char name[32];
            std::snprintf(name, sizeof(name), song ? "/song_%03d.txt" : "/pattern_%03d.txt", k);
            if (!mpc::detail::fileExists(dir + name)) path = dir + name;
        }
        bool ok = !path.empty();
        if (ok)
        {
            std::FILE* f = std::fopen(path.c_str(), "wb");
            ok = f != nullptr;
            if (ok)
            {
                ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
                ok = (std::fclose(f) == 0) && ok;
            }
        }
        if (!ok) { result_.store(kSaveFailed, std::memory_order_release); return; }
        rescan(0, path);   // the new file becomes the selected one
        resIndex_ = 0;
        for (size_t k = 0; k < entries_.size(); ++k)
            if (entries_[k].path == path) resIndex_ = (int)k;
        result_.store(kSaved, std::memory_order_release);
    }

    // ---- 2.8: WAV files for the DIGI column. A file is read once; a new one is found within 2 seconds.
    static std::string digiSaveFolder()   // made at the start, so a player sees where the files go
    {
        const std::string root = driveRoot();
        if (root.empty()) return std::string();
        const std::string d = root + "/" + digiFolderName();
        makeDir(d);
        return d;
    }
    static bool isWav(const std::string& f) { return f.size() > 4 && f[0] != '.' && sameText(f.substr(f.size() - 4), ".wav"); }
    void scanDigis()
    {
        if (digis_ == nullptr) return;
        if (refill_.exchange(false)) digiTried_.clear();
        std::vector<std::string> dirs;
        auto add = [&dirs](const std::string& d) { if (!d.empty() && std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d); };
        const std::string root = driveRoot();
        if (!root.empty()) add(root + "/" + digiFolderName());
#if !defined(_WIN32)
        for (const std::string& d : allDrives())
        {
            std::vector<std::string> f;
            patternDirs(d, f, digiFolderName());
            for (const std::string& x : f) add(x);
        }
#endif
        std::vector<Entry> found;
        for (const std::string& dir : dirs)
        {
            std::vector<std::string> files;
            listDir(dir, files, false);
            for (const std::string& f : files)
                if (isWav(f) && found.size() < 256) found.push_back(Entry{ digiName(f.substr(0, f.size() - 4)), dir + "/" + f, dir });
        }
        std::stable_sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
        for (const Entry& e : found)
        {
            if (quit_.load() || req_.load() != 0) return;              // LOAD and SAVE come first
            if (std::find(digiTried_.begin(), digiTried_.end(), e.path) != digiTried_.end()) continue;
            digiTried_.push_back(e.path);
            if (digis_->find(e.name) != 0) continue;                   // the project has it already
            std::FILE* f = std::fopen(e.path.c_str(), "rb");
            if (f == nullptr) continue;
            std::fseek(f, 0, SEEK_END);
            const long size = std::ftell(f);
            std::fclose(f);
            dsp::WavData w;
            if (size <= 0 || size > 12 * 1024 * 1024 || !dsp::loadWav(e.path, w)) continue;
            const size_t most = (size_t)(w.sampleRate * 30.0);
            dg::Vec mono(std::min(w.numFrames(), most), 0.0f);
            for (const auto& ch : w.channels) for (size_t k = 0; k < mono.size(); ++k) mono[k] += ch[k];
            DigiData d;
            if (makeDigi(e.name, std::move(mono), w.sampleRate, d)) digis_->add(std::move(d));
        }
    }

    void run()
    {
        int idleMs = 1500;   // the WAV files soon after the start
        while (!quit_.load(std::memory_order_relaxed))
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            const int r = req_.exchange(0, std::memory_order_acq_rel);
            if (r == 1) doLoad();
            else if (r == 2) doSave();
            else if (r == 3) doInsLoad();
            else if (r == 4) doInsSave();
            else if (r == 5) doInsDelete();
            else if (r == 6) doPeek();
            else if (r == 7) doDelete();   // 2.9
            else if (r == 8) doLoad();     // 2.10.1: reqPath_
            else if (r == 9) doDeleteFolder();   // 2.11
            else if ((idleMs += 20) >= 2000)   // a stick plugged in, a file copied on: look again
            {
                idleMs = 0;
                rescan(selected_.load(std::memory_order_relaxed));
                rescanIns(insSelected_.load(std::memory_order_relaxed));
                scanDigis();
                if (digis_ != nullptr) digis_->freeOld();
            }
            else if (refill_.load()) scanDigis();
        }
    }

    const Pattern* pattern_ = nullptr;
    const InsBank* bank_ = nullptr;   // 2.2
    DigiBank* digis_ = nullptr;       // 2.8
    std::atomic<bool> refill_{ false };
    std::vector<std::string> digiTried_;   // worker only
    std::thread    thread_;
    std::atomic<bool> quit_{ false };
    // worker only
    std::vector<Entry> entries_;
    bool published_ = false;
    // shared
    List lists_[2];
    std::atomic<int> active_{ 0 };
    std::atomic<unsigned> gen_{ 0 };
    std::atomic<int> movedIndex_{ 0 }, selected_{ 0 };
    std::atomic<int> req_{ 0 }, result_{ kNone };
    int reqIndex_ = 0, reqSpeed_ = 0, reqChip_ = -1, reqTempo_ = 0;  // written by the audio thread before req_
    const std::string* reqPath_ = nullptr;            // 2.10
    SongData song_;                                   // written by the worker before result_ (2.4)
    bool resIsSong_ = false, reqFresh_ = false, foundPattern_ = false;
    int resSpeed_ = 0, resIndex_ = 0;
    InsData resIns_[kNumIns];                         // 2.2
    uint64_t resInsMask_ = 0;
    int resChip_ = -1, resTempo_ = 0;
    int reqMix_[4] = { 100, 100, 100, 100 }, resMix_[4] = { 100, 100, 100, 100 };   // 2.8
    bool resHasMix_ = false;
    // 2.6: USER bank
    std::vector<Entry> insEntries_;                   // worker only
    InsList insLists_[2];
    std::atomic<int> insActive_{ 0 }, insMoved_{ 0 }, insSelected_{ 0 };
    std::atomic<unsigned> insGen_{ 0 };
    InsData reqIns_, resOneIns_;
    char reqName_[kNameLen] = {};
    unsigned reqGen_ = 0;
    // audio thread only
    unsigned seenInsGen_ = 0;
    bool busy_ = false;
    unsigned seenGen_ = 0;
};

} // namespace trk

#endif

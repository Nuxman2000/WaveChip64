// midi_convert.h - WaveChip64 2.13: a MIDI file becomes a tracker song, on the device.
// By Nuxman, MIT. Own code. The same steps, in the same order, as "MIDI and SID to WaveChip64.html"
// (Content/Converter): both write the same text for the same file. Change both or neither.
//
//   parse()     the file -> notes with their pitch bends, tempos, tracks
//   sources()   one source per track and channel: how much it plays, chords, register, sound
//   assign()    which source plays on which of 3 or 6 voices, "+" = in the gaps
//   suggest()   how many rows per beat the notes fit on
//   convert()   notes -> rows -> voices -> drums and bass in one instrument -> gaps -> arpeggios -> text
//
// Runs on the worker's thread only (allocates, takes its time). Sizes that a broken file could blow up
// are limited: MIDI files come from anywhere.

#ifndef WAVECHIP64_MIDI_CONVERT_H
#define WAVECHIP64_MIDI_CONVERT_H

#include "sid_convert.h"

#include <cctype>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <set>

namespace midic {

using Bytes = std::vector<uint8_t>;
using Path = std::vector<double>;

inline double jsRound(double x) { return std::floor(x + 0.5); }

struct Note
{
    int track = 0, ch = 0, pitch = 0, prog = -1;
    int64_t start = 0, end = 0;
    std::shared_ptr<Path> path;           // the bend inside the note, semitones, eight values per beat
};
struct Tempo { int64_t tick; int us; };
struct Sig { int64_t tick; int num, den; };
struct Track { std::string name; bool kit[16] = {}; };
struct Song
{
    int ppq = 0;
    std::vector<Track> tracks;
    std::vector<Note> notes;
    std::vector<Tempo> tempos;
    std::vector<Sig> sigs;
    std::string error;
};

// ---- the file
class Reader
{
public:
    Reader(const uint8_t* d, size_t n) : d_(d), n_(n) { }
    size_t p = 0;
    bool bad = false;
    int u8() { if (p >= n_) { bad = true; return 0; } return d_[p++]; }
    int at(size_t i) const { return i < n_ ? d_[i] : 0; }
    uint32_t u32(size_t i) const { return ((uint32_t)at(i) << 24) | ((uint32_t)at(i + 1) << 16) | ((uint32_t)at(i + 2) << 8) | (uint32_t)at(i + 3); }
    int u16(size_t i) const { return (at(i) << 8) | at(i + 1); }
    bool tag(const char* t) const { return p + 4 <= n_ && std::memcmp(d_ + p, t, 4) == 0; }
    uint32_t vlq(size_t end) { uint32_t v = 0; int b; do { b = u8(); v = (v << 7) | (uint32_t)(b & 127); } while (!bad && (b & 128) && p < end); return v & 0x0FFFFFFF; }
    size_t size() const { return n_; }
private:
    const uint8_t* d_;
    size_t n_;
};

inline bool isMidi(const uint8_t* d, size_t n, int* tracks = nullptr)
{
    Reader r(d, n);
    if (r.tag("RIFF")) r.p = 20;
    if (!r.tag("MThd") || r.p + 14 > n) return false;
    if (tracks != nullptr) *tracks = r.u16(r.p + 10);
    return true;
}

inline std::string trimmed(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

inline Song parse(const Bytes& file, const std::function<bool()>& go)
{
    static constexpr size_t kMaxNotes = 200000;
    Song out;
    Reader r(file.data(), file.size());
    if (r.tag("RIFF")) r.p = 20;
    if (!r.tag("MThd") || r.p + 14 > file.size()) { out.error = "NOT A MIDI FILE"; return out; }
    const uint32_t hlen = r.u32(r.p + 4);
    const int ntrk = r.u16(r.p + 10), div = r.u16(r.p + 12);
    if ((div & 0x8000) != 0 || div == 0) { out.error = "THIS TIME BASE IS NOT SUPPORTED"; return out; }
    const int ppq = out.ppq = div;
    r.p += 8 + (size_t)std::min<uint32_t>(hlen, 1u << 24);
    struct Open { int64_t start; int prog; };
    struct Bend { int64_t tick; double v; };
    for (int t = 0; t < ntrk && r.p + 8 <= r.size(); ++t)
    {
        const bool mine = r.tag("MTrk");
        const size_t len = r.u32(r.p + 4);
        r.p += 8;
        const size_t end = std::min(r.p + len, r.size());
        if (!mine) { r.p = end; --t; continue; }
        Track tr;
        const int index = (int)out.tracks.size();
        const size_t first = out.notes.size();
        int64_t tick = 0;
        int run = 0, prg[16], rpn[16], range[16];
        for (int c = 0; c < 16; ++c) { prg[c] = rpn[c] = -1; range[c] = 2; }
        std::vector<Bend> bends[16];
        std::map<int, std::deque<Open>> open;           // key: channel x 128 + pitch
        auto add = [&](int key, const Open& o, int64_t e)
        {
            Note n;
            n.track = index; n.ch = key / 128; n.pitch = key % 128; n.prog = o.prog; n.start = o.start; n.end = e;
            out.notes.push_back(n);
        };
        while (r.p < end && !r.bad)
        {
            tick += r.vlq(end);
            int st = r.at(r.p);
            if (st & 0x80) ++r.p; else st = run;
            if (st == 0xFF)
            {
                const int type = r.u8();
                const size_t l = r.vlq(end), p = r.p;
                if (type == 0x03 && tr.name.empty() && p + l <= r.size()) tr.name = trimmed(std::string((const char*)file.data() + p, l));
                else if (type == 0x51 && l == 3) out.tempos.push_back({ tick, (r.at(p) << 16) | (r.at(p + 1) << 8) | r.at(p + 2) });
                else if (type == 0x58 && l >= 2) out.sigs.push_back({ tick, r.at(p), 1 << (r.at(p + 1) & 31 & 15) });
                r.p += l;
                if (type == 0x2F) break;
                continue;
            }
            if (st == 0xF0 || st == 0xF7) { const size_t l = r.vlq(end); r.p += l; continue; }
            run = st;
            const int hi = st & 0xF0, ch = st & 15;
            const int a = r.u8() & 127, b = hi == 0xC0 || hi == 0xD0 ? 0 : r.u8() & 127;
            if (r.bad) break;
            if (hi == 0x90 && b > 0) open[ch * 128 + a].push_back({ tick, prg[ch] });
            else if (hi == 0x80 || hi == 0x90)
            {
                auto q = open.find(ch * 128 + a);
                if (q != open.end() && !q->second.empty()) { const Open o = q->second.front(); q->second.pop_front(); add(ch * 128 + a, o, std::max(tick, o.start + 1)); }
            }
            else if (hi == 0xE0) bends[ch].push_back({ tick, (double)(((b << 7) | a) - 8192) / 8192 * range[ch] });
            else if (hi == 0xB0)
            {
                if (a == 0 && (b == 127 || b == 126 || b == 120)) tr.kit[ch] = true;      // a drum bank: another drum kit
                else if (a == 101) rpn[ch] = b << 7;
                else if (a == 100) rpn[ch] = (rpn[ch] & ~127) | b;
                else if (a == 98 || a == 99) rpn[ch] = -1;
                else if (a == 6 && rpn[ch] == 0 && b <= 24) range[ch] = b;
            }
            else if (hi == 0xC0) prg[ch] = a;
            if (out.notes.size() > kMaxNotes) { out.error = "TOO MANY NOTES"; return out; }
        }
        if (r.bad) { out.error = "THE FILE IS DAMAGED"; return out; }
        for (const auto& k : open) for (const Open& o : k.second) add(k.first, o, std::max(o.start + 1, std::min(tick, o.start + ppq * 4)));   // never let go: one bar
        // pitch bends: the note gets the pitch it settles on, the rest becomes slides
        for (size_t i = first; i < out.notes.size(); ++i)
        {
            Note& n = out.notes[i];
            const std::vector<Bend>& L = bends[n.ch];
            if (n.ch == 9 || tr.kit[n.ch] || L.empty()) continue;
            auto at = [&L](double t)
            {
                size_t lo = 0, up = L.size();
                while (lo < up) { const size_t m = (lo + up) >> 1; if ((double)L[m].tick <= t) lo = m + 1; else up = m; }
                return lo ? L[lo - 1].v : 0.0;
            };
            const double length = (double)(n.end - n.start), firstBend = jsRound(at((double)n.start + std::min(length / 2, (double)ppq / 6)));
            n.pitch = std::max(0, std::min(127, n.pitch + (int)firstBend));
            if (length * 8 / ppq > 4096) continue;       // 128 bars long: no music
            std::shared_ptr<Path> path(new Path());
            double most = 0;
            for (double x = 0; x <= length; x += (double)ppq / 8)
            {
                const double d = x > 0 ? at((double)n.start + x) - firstBend : 0;
                path->push_back(d);
                most = std::max(most, std::fabs(d));
            }
            if (most >= 0.5) n.path = path;
            if ((i & 1023) == 0 && !go()) { out.error = "STOPPED"; return out; }
        }
        out.tracks.push_back(tr);
        r.p = end;
    }
    std::stable_sort(out.tempos.begin(), out.tempos.end(), [](const Tempo& x, const Tempo& y) { return x.tick < y.tick; });
    std::stable_sort(out.sigs.begin(), out.sigs.end(), [](const Sig& x, const Sig& y) { return x.tick < y.tick; });
    std::stable_sort(out.notes.begin(), out.notes.end(), [](const Note& x, const Note& y) { return x.start != y.start ? x.start < y.start : x.pitch > y.pitch; });
    if (out.notes.empty()) out.error = "NO NOTES IN THIS FILE";
    return out;
}

// the tempo that lasts longest (a count-in often has one of its own)
inline double mainBpm(const Song& m)
{
    if (m.tempos.empty()) return 120;
    int64_t end = 1;
    for (const Note& n : m.notes) end = std::max(end, n.end);
    std::map<int, double> len;
    for (size_t i = 0; i < m.tempos.size(); ++i)
    {
        const Tempo& t = m.tempos[i];
        const int64_t e = i + 1 < m.tempos.size() ? m.tempos[i + 1].tick : std::max(end, t.tick + 1);
        len[t.us] += (double)(e - t.tick) / m.ppq;
    }
    int best = 500000;
    double most = -1;
    for (const auto& k : len) if (k.first > 0 && k.second > most) { most = k.second; best = k.first; }
    return 60000000.0 / best;
}

// ---- sources
enum Role { kRoleNone, kRoleMelody, kRoleBass, kRoleOther };
struct Source
{
    int track = 0, ch = 0, count = 0, prog = -1;
    double avg = 0, poly = 0, cover = 0;
    bool drums = false, twin = false;
    std::string name;
    // set by assign()
    int voice = 0;                       // 0 off, -1 = plays where a voice has a gap, 1..6
    char ins = 'F';                      // tracker instrument, 'G' = drums (each hit its own)
    int role = kRoleNone;
};

inline const char* progName(int p)
{
    static const char* const k[88] = { "Grand piano", "Bright piano", "Electric grand", "Honky-tonk", "E-piano 1", "E-piano 2", "Harpsichord", "Clavinet",
        "Celesta", "Glockenspiel", "Music box", "Vibraphone", "Marimba", "Xylophone", "Tubular bells", "Dulcimer",
        "Drawbar organ", "Percussive organ", "Rock organ", "Church organ", "Reed organ", "Accordion", "Harmonica", "Bandoneon",
        "Nylon guitar", "Steel guitar", "Jazz guitar", "Clean guitar", "Muted guitar", "Overdriven guitar", "Distorted guitar", "Guitar harmonics",
        "Acoustic bass", "Finger bass", "Pick bass", "Fretless bass", "Slap bass 1", "Slap bass 2", "Synth bass 1", "Synth bass 2",
        "Violin", "Viola", "Cello", "Contrabass", "Tremolo strings", "Pizzicato", "Harp", "Timpani",
        "Strings 1", "Strings 2", "Synth strings 1", "Synth strings 2", "Choir", "Voice", "Synth voice", "Orchestra hit",
        "Trumpet", "Trombone", "Tuba", "Muted trumpet", "French horn", "Brass", "Synth brass 1", "Synth brass 2",
        "Soprano sax", "Alto sax", "Tenor sax", "Baritone sax", "Oboe", "English horn", "Bassoon", "Clarinet",
        "Piccolo", "Flute", "Recorder", "Pan flute", "Bottle", "Shakuhachi", "Whistle", "Ocarina",
        "Square lead", "Saw lead", "Calliope", "Chiff lead", "Charang", "Voice lead", "Fifths lead", "Bass lead" };
    return p < 0 ? "" : p < 88 ? k[p] : p < 96 ? "Synth pad" : p < 104 ? "Synth effect" : p < 112 ? "World instrument" : p < 120 ? "Percussion" : "Sound effect";
}
inline std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
inline bool hasWord(const std::string& name, std::initializer_list<const char*> words)
{
    const std::string s = lower(name);
    for (const char* w : words) if (s.find(w) != std::string::npos) return true;
    return false;
}

inline std::vector<Source> sources(const Song& m)
{
    struct Work { Source s; std::vector<const Note*> notes; std::map<int, int> progs; int64_t sum = 0; };
    std::vector<Work> list;
    std::map<int, size_t> where;
    int64_t end = 1;
    for (const Note& n : m.notes)
    {
        const int id = n.track * 16 + n.ch;
        auto f = where.find(id);
        if (f == where.end()) { f = where.emplace(id, list.size()).first; list.emplace_back(); list.back().s.track = n.track; list.back().s.ch = n.ch; }
        Work& w = list[f->second];
        ++w.s.count; w.sum += n.pitch; w.notes.push_back(&n); ++w.progs[n.prog];
        end = std::max(end, n.end);
    }
    const double cell = (double)m.ppq / 4;
    for (Work& w : list)
    {
        Source& s = w.s;
        int ov = 0;
        for (size_t i = 1; i < w.notes.size(); ++i) if ((double)w.notes[i]->start < (double)w.notes[i - 1]->end - (double)m.ppq / 16) ++ov;
        s.poly = (double)ov / (double)w.notes.size();
        s.avg = (double)w.sum / s.count;
        double on = 0, last = -1;                            // cells it sounds in; the notes come in order of their start
        for (const Note* n : w.notes)
        {
            const double a = std::max(last + 1, std::floor((double)n->start / cell)), b = std::floor((double)(n->end - 1) / cell);
            if (b >= a) { on += b - a + 1; last = b; }
        }
        s.cover = on * cell / (double)end;
        int most = 0;                                        // lowest number first, "none" last
        for (const auto& p : w.progs) if (p.first >= 0 && p.second > most) { most = p.second; s.prog = p.first; }
        const auto none = w.progs.find(-1);
        if (none != w.progs.end() && none->second > most) s.prog = -1;
        const Track* tr = s.track < (int)m.tracks.size() ? &m.tracks[(size_t)s.track] : nullptr;
        s.name = tr != nullptr && !tr->name.empty() ? tr->name : "Track " + std::to_string(s.track + 1);
        std::set<int> kinds;
        for (const Note* n : w.notes) kinds.insert(n->pitch);
        bool kit = kinds.size() > 2 && kinds.count(36) && kinds.count(38) && kinds.count(42);
        static const std::set<int> kKit = { 35, 36, 37, 38, 39, 40, 42, 44, 46, 49, 51 };
        for (int p : kinds) kit = kit && kKit.count(p) != 0;
        s.drums = s.ch == 9 || (tr != nullptr && tr->kit[s.ch]) || kit || (hasWord(s.name, { "drum", "perc", "schlag", "beat", "kit" }) && s.prog < 0);
    }
    // names that say nothing (one name for all, or only a number): the sound is the better name
    std::map<std::string, int> names;
    for (const Work& w : list) ++names[w.s.name];
    for (Work& w : list)
    {
        const std::string sound = w.s.drums ? "Drums" : progName(w.s.prog);
        const bool number = w.s.name.find_first_not_of("0123456789") == std::string::npos;
        if (!sound.empty() && (number || names[w.s.name] > 1)) w.s.name = sound;
    }
    // tracks that only double another one (same notes, about the same register): they would waste a voice
    std::vector<Work*> big;
    for (Work& w : list) if (!w.s.drums) big.push_back(&w);
    std::stable_sort(big.begin(), big.end(), [](const Work* a, const Work* b) { return a->s.count > b->s.count; });
    std::vector<std::set<int64_t>> keys(big.size());
    auto key = [&m](const Note* n, int d) { return ((int64_t)jsRound((double)n->start / ((double)m.ppq / 8)) + d) * 12 + n->pitch % 12; };
    for (size_t i = 0; i < big.size(); ++i)
        for (size_t j = 0; j < i; ++j)
        {
            Work &s = *big[i], &t = *big[j];
            if (t.s.twin || std::fabs(t.s.avg - s.s.avg) > 9) continue;          // a bass under a guitar is no double
            if (keys[j].empty()) for (const Note* n : t.notes) keys[j].insert(key(n, 0));
            int same = 0;
            for (const Note* n : s.notes) if (keys[j].count(key(n, 0)) || keys[j].count(key(n, -1)) || keys[j].count(key(n, 1))) ++same;
            if (same >= s.s.count * 0.8) { s.s.twin = true; break; }
        }
    std::vector<Source> out;
    for (const Work& w : list) out.push_back(w.s);
    std::stable_sort(out.begin(), out.end(), [](const Source& a, const Source& b) { return a.track != b.track ? a.track < b.track : a.ch < b.ch; });
    return out;
}

// the instrument that suits a MIDI sound (6 saw lead, F plain pulse, 5 bass, 9 flute, B ring bell)
inline char insFor(const Source& s)
{
    const int p = s.prog;
    if (s.drums) return 'G';
    if (p >= 112 && p < 120) return 'C';
    if (s.avg < 47 || (p >= 32 && p < 40)) return '5';
    if (p >= 8 && p < 16) return 'B';
    if (p >= 72 && p < 80) return '9';
    if ((p >= 29 && p < 31) || (p >= 40 && p < 72) || (p >= 80 && p < 96)) return '6';
    return 'F';
}

inline void assign(std::vector<Source>& srcs, int nv)
{
    bool dr = false;
    std::vector<Source*> pool, all;
    for (Source& s : srcs)
    {
        s.voice = s.twin ? 0 : -1; s.ins = insFor(s); s.role = kRoleNone;
        dr = dr || s.drums;
        if (!s.drums && !s.twin) { all.push_back(&s); if (s.cover >= 0.05) pool.push_back(&s); }
    }
    if (pool.empty()) pool = all;
    auto take = [&pool](const std::function<double(const Source&)>& f) -> Source*
    {
        size_t b = 0;
        if (pool.empty()) return nullptr;
        for (size_t i = 1; i < pool.size(); ++i) if (f(*pool[i]) > f(*pool[b])) b = i;
        Source* s = pool[b];
        pool.erase(pool.begin() + (std::ptrdiff_t)b);
        return s;
    };
    auto isBass = [](const Source& s) { return (s.prog >= 32 && s.prog < 40) || s.avg < 50; };
    Source* bass = nullptr;
    if (pool.size() > 1 && std::any_of(pool.begin(), pool.end(), [&](const Source* s) { return isBass(*s); }))
        bass = take([&](const Source& s) { return (isBass(s) ? 1 : 0) + (s.prog >= 32 && s.prog < 40 ? 1 : 0) + s.cover; });
    // the tune: one note at a time, middle register, a sung or blown sound, plays much
    Source* lead = take([](const Source& s)
    {
        return std::sqrt(s.cover) * (s.avg >= 57 ? 1 : 0.5) * (s.poly < 0.2 ? 1 : 0.65) * (hasWord(s.name, { "melod", "vocal", "voice", "lead", "sing", "gesang", "right" }) ? 1.6 : 1)
            * ((s.prog >= 52 && s.prog < 55) || (s.prog >= 64 && s.prog < 80) ? 1.4 : s.prog >= 80 && s.prog < 88 ? 1.15 : 1);
    });
    if (lead != nullptr) { lead->voice = 1; lead->role = kRoleMelody; }
    const int bv = nv == 3 ? 3 : dr ? 5 : 6;
    if (bass != nullptr) { bass->voice = bv; bass->role = kRoleBass; }
    for (Source& s : srcs) if (s.drums) s.voice = nv == 3 ? 3 : 6;
    bool second = false;                                   // one second voice, then the band
    for (int v = 2; v < bv; ++v)
    {
        Source* s = take([&second](const Source& x)
        {
            return x.cover * (x.prog >= 52 && x.prog < 55 ? 1.5 : x.poly > 0.3 ? 1.3 : 1)
                * ((x.prog >= 48 && x.prog < 52) || (x.prog >= 88 && x.prog < 96) ? 0.6 : 1)       // carpets of strings and pads last
                * (!second && x.avg >= 57 && x.prog >= 64 && x.prog < 80 ? 2.4 : 1);               // second voices
        });
        if (s == nullptr) break;
        s->voice = v; s->role = kRoleOther;
        if (s->prog >= 64 && s->prog < 80) second = true;
    }
}

// what the page calls a voice (WHO PLAYS): the pictures of art/midi_page.py ROLES, in this order
enum Who { kWhoBlank, kWhoNone, kWhoMelody, kWhoBass, kWhoDrums, kWhoBassDrums, kWhoChords, kWhoFills, kWhoFamily, kWhoVoice = kWhoFamily + 16, kWhoOboe, kWhoOther, kNumWho };
inline int whoFor(const Source& s)
{
    if (s.role == kRoleMelody) return kWhoMelody;
    if (s.role == kRoleBass) return kWhoBass;
    if (s.prog < 0) return kWhoOther;
    if (s.prog >= 52 && s.prog < 55) return kWhoVoice;
    if (s.prog >= 68 && s.prog < 72) return kWhoOboe;
    return kWhoFamily + ((s.prog >> 3) & 15);
}

// ---- rows per beat: share of note starts near a row (after the best phase offset)
struct Fit { int rpb = 4; double off = 0, fit = 1, err = 0; };
inline Fit gridFit(const Song& m, int rpb)
{
    const double tpr = (double)m.ppq / rpb, count = (double)m.notes.size();
    auto measure = [&](double off)
    {
        double ok = 0, sum = 0;
        for (const Note& n : m.notes) { const double r = ((double)n.start - off) / tpr, e = std::fabs(r - jsRound(r)); sum += e; if (e <= 0.2) ++ok; }
        Fit f;
        f.rpb = rpb; f.off = off; f.fit = ok / count; f.err = sum / count;
        return f;
    };
    const Fit zero = measure(0);
    Fit best = zero;
    const double step = std::max(1.0, jsRound(tpr / 48));
    for (double off = step; off < tpr; off += step) { const Fit f = measure(off); if (f.err < best.err - 1e-9) best = f; }
    if (zero.fit >= best.fit - 0.005) best = zero;          // an offset that only shaves jitter is not worth it
    if (best.off > tpr / 2) best.off -= tpr;
    return best;
}
struct Grids { Fit f[5]; int rpb = 4; };                    // 2, 3, 4, 6, 8 rows, and the one that suits
inline Grids suggest(const Song& m, bool drums)
{
    static const int k[5] = { 2, 3, 4, 6, 8 };
    Grids g;
    for (int i = 0; i < 5; ++i) g.f[i] = gridFit(m, k[i]);
    const Fit& four = g.f[2];
    const Fit* best = &four;
    if (four.fit >= 0.92) { if (g.f[0].fit >= 0.98 && g.f[0].fit >= four.fit - 0.005) best = &g.f[0]; }
    else
    {
        bool found = false;
        for (const Fit& f : g.f) if (f.fit >= 0.92) { best = &f; found = true; break; }
        if (!found) for (const Fit& f : g.f) if (f.fit > best->fit + 0.02) best = &f;
    }
    g.rpb = best->rpb == 2 && drums ? 4 : best->rpb;        // drums and bass share a voice: they need rows to take turns
    return g;
}

// ---- conversion
struct Options
{
    int voices = 3, rpb = 4, fromBar = 1, toBar = 0;
    double offset = 0;
    bool arp = true, bends = true;
    std::string title;
};
struct Part { std::string text; int patterns = 0, positions = 0, instruments = 0; double bars = 0; std::string error; };
struct Result { std::vector<Part> parts; double heard = 1, bpm = 120; int who[6] = {}; std::string error; };

struct Ev
{
    int sr = 0, er = 0, prog = -1, base = 0, up = 0, pace = 1;
    char ins = 'F', src = 0, hit = 0;
    bool drum = false, soft = false, moved = false, bang = false, shape = false;
    int64_t t = 0, u = 0;
    std::vector<int> p, off;
    std::shared_ptr<Path> path;
    std::string key;
    int top() const { return p.back(); }
};

inline const char* shipped(char id)
{
    static const char* const k[15] = {
        "instrument 1  adsr 0 7 0 0  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop 06  table NOI+20 TRI+00 TRI-05 TRI-09 TRI-12 TRI-14 TRI-16",
        "instrument 2  adsr 0 8 0 0  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop 03  table TRI+07 NOI+36 NOI+32 NOI+30",
        "instrument 3  adsr 0 4 0 0  filter hp AA 2 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table NOI+48",
        "instrument 4  adsr 0 9 0 8  filter hp AA 2 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table NOI+48",
        "instrument 5  adsr 0 9 8 3  filter lp 6E 6 +0  pulse 40 +2  ring 0  sync 0  speed 1  loop off  table PUL+00",
        "instrument 6  adsr 1 9 A 6  filter lp BE 4 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table SAW+00",
        "instrument 7  adsr 0 9 C 5  filter off 80 0 +0  pulse 80 -1  ring 0  sync 0  speed 1  loop 00  table PUL+00 ...+04 ...+07 ...+12",
        "instrument 8  adsr 0 9 C 5  filter off 80 0 +0  pulse 80 -1  ring 0  sync 0  speed 1  loop 00  table PUL+00 ...+03 ...+07 ...+12",
        "instrument 9  adsr 6 9 C 9  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table TRI+00",
        "instrument A  adsr 0 9 A 6  filter lp DC 2 +0  pulse 80 +0  ring 0  sync 1  speed 1  loop off  table SAW+00",
        "instrument B  adsr 0 A 0 A  filter off 80 0 +0  pulse 80 +0  ring 1  sync 0  speed 1  loop off  table TRI+00",
        "instrument C  adsr 0 8 0 0  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop 07  table NOI+12 TRI+07 TRI+05 TRI+03 TRI+01 TRI+00 TRI-01 TRI-02",
        "instrument D  adsr 0 B 0 B  filter hp 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table NOI+40",
        "instrument E  adsr 0 9 6 4  filter lp C8 C -6  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table SAW+00",
        "instrument F  adsr 0 9 A 8  filter off 80 0 +0  pulse 80 +0  ring 0  sync 0  speed 1  loop off  table PUL+00" };
    return k[id >= '1' && id <= '9' ? id - '1' : id >= 'A' && id <= 'F' ? id - 'A' + 9 : 14];
}

// GM drums -> shipped instruments (1 kick, 2 snare, 3 closed hat, 4 open hat, C tom, D crash)
inline bool drumMap(int p, int& note, char& ins)
{
    auto is = [&](int n, char i) { note = n; ins = i; return true; };
    switch (p)
    {
        case 35: case 36: return is(48, '1');
        case 37: case 38: case 39: case 40: return is(50, '2');
        case 42: case 44: case 51: case 53: case 54: case 59: case 69: case 70: return is(54, '3');
        case 46: return is(58, '4');
        case 41: return is(43, 'C');
        case 43: return is(45, 'C');
        case 45: return is(48, 'C');
        case 47: return is(50, 'C');
        case 48: return is(52, 'C');
        case 50: return is(55, 'C');
        case 49: case 52: case 55: case 57: return is(48, 'D');
        default: return false;
    }
}

struct Cell { std::string note; char ins = '.'; };

// 64 rows each -> the text of a song file
inline Part assemble(const std::vector<Cell>* grid, const std::vector<int>* slides, int nPat, int rpb, double bpm, const std::string& title,
                     const std::vector<std::string>& ins, const std::string& comment)
{
    std::vector<std::string> uniq;
    std::vector<int> order;
    std::map<std::string, int> known;
    char b[96];
    for (int k = 0; k < nPat; ++k)
    {
        std::string s;
        for (int r = 0; r < 64; ++r)
        {
            const size_t R = (size_t)(k * 64 + r);
            bool any = false;
            for (int v = 0; v < 3; ++v) any = any || !grid[v][R].note.empty() || slides[v][R] != 0;
            if (!any) continue;
            s += sidc::hex2(r);
            for (int v = 0; v < 3; ++v)
            {
                const Cell& c = grid[v][R];
                const int fx = slides[v][R];
                s += " | ";
                if (c.note.empty()) s += "--- . ..."; else { s += c.note; s += ' '; s += c.ins; s += " ..."; }
                s += fx == 0 ? std::string(" . ..") : std::string(fx > 0 ? " 1 " : " 2 ") + sidc::hex2(std::abs(fx));
            }
            s += '\n';
        }
        auto f = known.find(s);
        if (f == known.end()) { uniq.push_back(s); f = known.emplace(s, (int)uniq.size()).first; }
        order.push_back(f->second);
    }
    Part out;
    out.patterns = (int)uniq.size(); out.positions = (int)order.size();
    out.bars = (double)order.size() * 64 / (rpb * 4);
    out.instruments = (int)ins.size();
    if (uniq.size() > 64) out.error = "TOO MANY PATTERNS: SET TO BAR";
    if (order.size() > 64) out.error = "SONG TOO LONG: SET TO BAR";
    if (!out.error.empty()) return out;
    std::string& t = out.text;
    t = "WaveChip64 song\n# " + title + " - converted from MIDI\n";
    std::snprintf(b, sizeof(b), " BPM, sequence at least %d bars (4/4)\n", (int)std::ceil(out.bars));
    t += "# MPC: " + sidc::num(bpm, 2) + b + "bpm " + sidc::num(bpm, 2) + "\nrows/beat " + std::to_string(rpb) + "\nchip 6581\norder";
    for (int o : order) t += " " + sidc::hex2(o);
    t += "\nloop 00\n# row | voice 1        | voice 2        | voice 3\n";
    for (size_t k = 0; k < uniq.size(); ++k) t += "pattern " + sidc::hex2((int)k + 1) + "\n" + uniq[k];
    t += "# instruments: " + comment + "\n";
    for (const std::string& l : ins) t += l + "\n";
    return out;
}

inline void replaceAt(std::string& s, const char* from, size_t len, const std::string& to)   // the len letters from the word `from` on
{
    const size_t i = s.find(from);
    if (i != std::string::npos) s.replace(i, len, to);
}

inline Result convert(const Song& m, const std::vector<Source>& srcs, const Options& o, const std::function<bool()>& go)
{
    Result res;
    const int ppq = m.ppq, rpb = o.rpb, nv = o.voices == 6 ? 6 : 3;
    const double tpr = (double)ppq / rpb;
    Sig sig = m.sigs.empty() ? Sig{ 0, 4, 4 } : m.sigs[0];
    if (sig.num <= 0 || sig.den > 64) sig = { 0, 4, 4 };
    const double ticksPerBar = (double)ppq * 4 * sig.num / sig.den, rowsPerBar = ticksPerBar / tpr;
    res.bpm = mainBpm(m);
    std::map<int, size_t> which;                                 // track x 16 + channel -> source that plays
    for (size_t i = 0; i < srcs.size(); ++i) if (srcs[i].voice != 0 && srcs[i].voice <= nv) which[srcs[i].track * 16 + srcs[i].ch] = i;
    struct In { const Note* n; size_t s; };
    std::vector<In> notes;
    for (const Note& n : m.notes) { const auto f = which.find(n.track * 16 + n.ch); if (f != which.end()) notes.push_back({ &n, f->second }); }
    if (notes.empty()) { res.error = "NO NOTES TO PLAY"; return res; }

    double startTick = std::max(0.0, (double)(std::max(1, o.fromBar) - 1) * ticksPerBar);
    if (o.fromBar <= 1) startTick = std::floor((double)notes[0].n->start / ticksPerBar) * ticksPerBar;
    const double endTick = o.toBar > 0 ? o.toBar * ticksPerBar : std::numeric_limits<double>::infinity();

    // scratches and ghost notes (a fraction of a row) of a track with mostly real notes: as rows they would be a wild run
    struct Onset { int64_t t; int r; bool bad; };
    std::vector<int> shortOnes(srcs.size(), 0), sum(srcs.size(), 0);
    std::vector<std::vector<Onset>> onsets(srcs.size());
    auto rowLen = [tpr](const Note& n) { return (double)(n.end - n.start) / tpr; };
    for (const In& x : notes) { ++sum[x.s]; if (rowLen(*x.n) < 0.2) ++shortOnes[x.s]; }
    auto scratch = [&](const In& x) { return rowLen(*x.n) < 0.2 && shortOnes[x.s] < sum[x.s] * 0.4; };
    auto fades = [](int p) { return (p >= 0 && p < 16) || (p >= 24 && p < 29) || (p >= 45 && p < 48); };     // piano, bells, plucked strings die away

    // 1) events per track
    std::deque<Ev> store;
    using List = std::vector<Ev*>;
    std::vector<List> byId(srcs.size());
    struct Start { int sr, pc; };
    std::vector<Start> all;
    int total = 0;
    for (const In& x : notes)
    {
        const Note& n = *x.n;
        const Source& s = srcs[x.s];
        if ((double)n.start < startTick - tpr / 2 || (double)n.start >= endTick) continue;
        const bool drum = s.ins == 'G';
        const double at = ((double)n.start - startTick - o.offset) / tpr;
        if (at > 1000000) { res.error = "SONG TOO LONG: SET TO BAR"; return res; }
        const int sr = (int)jsRound(at);
        if (!drum)
        {
            // every start of a note, and whether the rows can play it: no scratch, not in between, not two on one row
            std::vector<Onset>& L = onsets[x.s];
            const bool bad = scratch(x) || std::fabs(at - jsRound(at)) > 0.35;
            if (!L.empty() && (double)(n.start - L.back().t) <= (double)ppq / 12) L.back().bad = L.back().bad && bad;
            else L.push_back({ n.start, sr, bad || (!L.empty() && L.back().r == sr) });
            if (scratch(x)) continue;
        }
        int er = (int)std::min(1000000.0, jsRound((std::min((double)n.end, endTick) - startTick - o.offset) / tpr));
        if (er <= sr) er = sr + 1;
        if (sr < 0) continue;
        List& list = byId[x.s];
        if (drum)
        {
            int note; char ins;
            if (!drumMap(n.pitch, note, ins)) continue;
            store.emplace_back();
            Ev& e = store.back();
            e.sr = sr; e.er = sr + 1; e.p = { note }; e.ins = ins; e.drum = true;
            list.push_back(&e);
        }
        else
        {
            int p = n.pitch;
            while (p < 12) p += 12;
            while (p > 107) p -= 12;
            Ev* last = list.empty() ? nullptr : list.back();
            Ev e;
            e.sr = sr; e.er = er; e.p = { p }; e.ins = s.ins; e.t = n.start; e.u = n.end; e.prog = n.prog;
            if (o.bends) e.path = n.path;
            e.soft = s.ins == 'F' && fades(n.prog);
            auto push = [&](const Ev& v) { store.push_back(v); list.push_back(&store.back()); };
            if (last != nullptr && last->sr == sr && last->moved) { store.push_back(e); list.back() = &store.back(); }      // the row belongs to the note that is really there
            else if (last != nullptr && last->sr >= sr && ((double)(n.start - last->t) > (double)ppq / 12
                     || (double)(std::min(n.end, last->u) - n.start) < (double)std::min(n.end - n.start, last->u - last->t) * 0.5))
            {
                // two quick notes on one row are no chord: one of them takes the row beside it
                const Ev* before = list.size() > 1 ? list[list.size() - 2] : nullptr;
                const double raw = ((double)last->t - startTick - o.offset) / tpr;
                if (last->sr == sr && raw < sr && sr > 0 && !(before != nullptr && before->sr >= sr - 1)) { last->sr = sr - 1; last->er = sr; push(e); }
                else if (last->sr == sr && at >= sr) { e.sr = sr + 1; e.er = std::max(er, e.sr + 1); e.moved = true; last->er = std::min(last->er, e.sr); push(e); }
            }
            else if (last != nullptr && last->sr == sr)
            {
                if (std::find(last->p.begin(), last->p.end(), p) == last->p.end()) last->p.push_back(p);
                last->er = std::max(last->er, er); last->path.reset();
            }
            else push(e);
            all.push_back({ sr, p % 12 });
        }
        total = std::max(total, er + 1);
    }
    if (!go()) { res.error = "STOPPED"; return res; }
    for (List& l : byId) for (Ev* e : l)
    {
        std::sort(e->p.begin(), e->p.end());
        if (!o.arp || e->drum || e->p.size() < 2) continue;
        // semitones side by side are bent or passing notes, no chord: the upper one stays
        for (size_t i = e->p.size() - 1; i > 0; --i) if (e->p[i] - e->p[i - 1] < 2) e->p.erase(e->p.begin() + (std::ptrdiff_t)i - 1);
        // a power chord of a guitar is one note with colour: its root
        if (e->p.size() == 2 && e->prog >= 26 && e->prog < 32) { const int d = (e->p[1] - e->p[0]) % 12; e->p = { d == 7 || d == 0 ? e->p[0] : e->p[1] }; }
    }
    // Fast changes between low notes blur into noise. A track of low chords plays an octave higher.
    if (o.arp) for (size_t i = 0; i < srcs.size(); ++i)
    {
        const Source& s = srcs[i];
        if (byId[i].empty() || s.poly <= 0.3 || s.ins == 'G') continue;
        std::vector<int> low;
        for (const Ev* e : byId[i]) if (e->p.size() > 1) low.push_back(e->p[0]);
        if (low.empty()) continue;
        std::sort(low.begin(), low.end());
        if ((double)low.size() >= (double)byId[i].size() * 0.3 && low[low.size() >> 1] < 60 && s.avg < 62 && s.avg >= 47)
            for (Ev* e : byId[i]) for (int& p : e->p) p = std::min(107, p + 12);
    }
    if (o.toBar > 0) total = (int)std::min((double)total, jsRound((o.toBar - startTick / ticksPerBar) * rowsPerBar));
    const int nPat = std::max(1, (total + 63) / 64), rows = nPat * 64;
    if (nPat > 1024) { res.error = "SONG TOO LONG: SET TO BAR"; return res; }

    // 2) what every voice plays. A voice without a track takes notes out of the chords of another one.
    struct Lane { List mel, drums; };
    struct Split { size_t s; List list; int big; };
    std::vector<Lane> lanes((size_t)nv);
    std::vector<Split> splits;
    for (size_t i = 0; i < srcs.size(); ++i)
    {
        const Source& s = srcs[i];
        if (s.voice < 1 || s.voice > nv) continue;
        Lane& l = lanes[(size_t)s.voice - 1];
        List& to = s.ins == 'G' ? l.drums : l.mel;
        to.insert(to.end(), byId[i].begin(), byId[i].end());
        if (s.ins != 'G' && o.arp && s.poly > 0.3) splits.push_back({ i, byId[i], 0 });
    }
    if (o.arp) for (Lane& l : lanes)
    {
        if (!l.mel.empty() || !l.drums.empty()) continue;
        for (Split& x : splits) { x.big = 0; for (const Ev* e : x.list) x.big += (int)e->p.size() - 1; }
        std::stable_sort(splits.begin(), splits.end(), [](const Split& a, const Split& b) { return a.big > b.big; });
        if (splits.empty() || splits[0].big < 8) break;
        // the tune (or, in a bass, the lowest note) stays, the rest of the chord moves to the free voice
        List rest;
        const size_t src = splits[0].s;
        for (Ev* e : splits[0].list) if (e->p.size() > 1)
        {
            store.emplace_back();
            Ev& r = store.back();
            r.sr = e->sr; r.er = e->er; r.ins = e->ins;
            if (srcs[src].avg < 50) { r.p.assign(e->p.begin() + 1, e->p.end()); e->p.resize(1); }
            else { r.p.assign(e->p.begin(), e->p.end() - 1); e->p = { e->p.back() }; }
            rest.push_back(&r);
        }
        l.mel = rest;
        splits.push_back({ src, rest, 0 });
        res.who[&l - lanes.data()] = kWhoChords;
    }
    // what is still a chord that deep would only be mud as an arpeggio: the lowest note
    if (o.arp) for (Ev& e : store) if (!e.drum && e.p.size() > 1 && e.p[0] < 45) e.p.resize(1);
    // one event at a time, cut where the next one starts
    auto line = [&](List by)
    {
        std::vector<Ev> out;
        std::stable_sort(by.begin(), by.end(), [](const Ev* a, const Ev* b) { return a->sr != b->sr ? a->sr < b->sr : a->top() > b->top(); });
        for (const Ev* e0 : by)
        {
            if (!out.empty() && e0->sr == out.back().sr) continue;
            if (!out.empty() && e0->sr < out.back().er) out.back().er = e0->sr;
            if (e0->sr >= rows) break;
            out.push_back(*e0);
            if (!o.arp) out.back().p = { e0->top() };
        }
        return out;
    };
    std::vector<std::vector<Ev>> segs;
    for (const Lane& l : lanes) segs.push_back(line(l.mel));
    auto bySr = [](const Ev& a, const Ev& b) { return a.sr < b.sr; };

    // 3) drums. On a sounding note: note and hit become one instrument, so nothing moves and nothing is lost
    auto kind = [](char i) { return i == '1' || i == 'C' ? 'K' : i == '2' || i == 'D' ? 'S' : 'H'; };
    auto rank = [](char i) { return i == '2' ? 0 : i == '1' ? 1 : i == 'C' ? 2 : i == 'D' ? 3 : i == '4' ? 4 : 5; };
    auto loud = [](char i) { return i == '1' || i == '2' || i == 'D'; };
    for (int v = 0; v < nv; ++v)
    {
        std::map<int, Ev> hits;
        // several hits on one row: the snare is heard above the kick, a crash gets the kick (or snare) in front of it
        for (const Ev* d : lanes[(size_t)v].drums) if (d->sr < rows)
        {
            auto h = hits.find(d->sr);
            if (h == hits.end()) hits.emplace(d->sr, *d);
            else if ((d->ins == 'D') != (h->second.ins == 'D') && loud(d->ins) && loud(h->second.ins))
            {
                Ev e = *d;
                e.hit = kind(d->ins == 'D' ? h->second.ins : d->ins);
                e.p = { 48 }; e.ins = 'D'; e.bang = true;
                h->second = e;
            }
            else if (!h->second.bang && rank(d->ins) < rank(h->second.ins)) h->second = *d;
        }
        if (hits.empty()) continue;
        std::vector<Ev>& list = segs[(size_t)v];
        std::vector<Ev> out, cut;                                // cut: the notes, some of them in two
        size_t i = 0;
        cut.reserve(list.size() + hits.size());
        for (auto& h : hits)
        {
            const int r = h.first;
            Ev& d = h.second;
            while (i < list.size() && list[i].er <= r) cut.push_back(list[i++]);
            Ev* e = i < list.size() && list[i].sr <= r ? &list[i] : nullptr;
            if (e == nullptr) { d.er = r + 1; out.push_back(d); continue; }
            const char k = d.bang ? kind(d.hit == 'K' ? '1' : '2') : kind(d.ins);       // no room for the crash
            if (e->sr == r) e->hit = k;
            else if (k != 'H')                                   // a hat does not start a held note again
            {
                Ev a = *e;
                a.er = r;
                cut.push_back(a);
                e->sr = r; e->hit = k; e->path.reset();
            }
        }
        while (i < list.size()) cut.push_back(list[i++]);
        cut.insert(cut.end(), out.begin(), out.end());
        std::stable_sort(cut.begin(), cut.end(), bySr);
        list.swap(cut);
    }
    if (!go()) { res.error = "STOPPED"; return res; }

    // 4) the "+" tracks: a silent voice for a whole section (all of it, or 4 or 2 bars), never single notes in between
    std::vector<std::vector<uint8_t>> busy((size_t)nv, std::vector<uint8_t>((size_t)rows + 1, 0));
    std::vector<uint16_t> snd((size_t)rows, 0);
    auto hear = [&](const Ev& e) { if (!e.drum) for (int r = e.sr; r < std::min(rows, e.er); ++r) for (int p : e.p) snd[(size_t)r] |= (uint16_t)(1 << p % 12); };
    for (int v = 0; v < nv; ++v) for (const Ev& e : segs[(size_t)v])
    {
        for (int r = e.sr; r < std::min(rows, e.er); ++r) busy[(size_t)v][(size_t)r] = 1;
        hear(e);
    }
    auto tuneful = [&](size_t i) { const Source& s = srcs[i]; return s.cover * (s.poly < 0.2 ? 2 : 1) * (s.avg >= 57 ? 2 : 1); };
    std::vector<size_t> plus;
    for (size_t i = 0; i < srcs.size(); ++i) if (srcs[i].voice == -1 && srcs[i].ins != 'G') plus.push_back(i);
    std::stable_sort(plus.begin(), plus.end(), [&](size_t a, size_t b) { return tuneful(a) > tuneful(b); });
    const int bar = std::max(1, (int)jsRound(rowsPerBar)), rest = std::max(1, rpb >> 1), kAll = 1 << 30;
    for (size_t s : plus)
    {
        int home = -1;
        std::function<void(const std::vector<Ev>&, int)> place = [&](const std::vector<Ev>& list, int size)
        {
            if (list.size() < 3) return;
            const int a = list[0].sr, b = std::min(rows, list.back().er);
            // a phrase the rows cannot play is better left out
            int on = 0, bad = 0, fresh = 0;
            for (const Onset& q : onsets[s]) if (q.r >= a && q.r < b) { ++on; bad += q.bad ? 1 : 0; }
            const bool rough = bad > on * 0.2;
            if (rough && size <= bar * 4) return;
            for (const Ev& e : list) { bool f = false; for (int p : e.p) f = f || !(snd[(size_t)std::min(rows - 1, e.sr)] >> p % 12 & 1); fresh += f ? 1 : 0; }
            if (!rough && fresh >= (double)list.size() * 0.5)
                for (int k = 0; k < nv; ++k)
                {
                    const int v = home >= 0 ? (home + k) % nv : k;
                    if (!lanes[(size_t)v].drums.empty()) continue;           // hits would cut into it
                    bool room = true;
                    for (int r = std::max(0, a - rest); r < b && room; ++r) room = !busy[(size_t)v][(size_t)r];
                    if (!room) continue;
                    home = v;
                    for (const Ev& e : list)
                    {
                        Ev x = e;
                        x.er = std::min(rows, e.er);
                        if (x.er <= x.sr) continue;
                        for (int r = x.sr; r < x.er; ++r) busy[(size_t)v][(size_t)r] = 1;
                        hear(x);
                        segs[(size_t)v].push_back(x);
                    }
                    return;
                }
            if (size <= bar * 2) return;
            const int next = size > bar * 4 ? bar * 4 : bar * 2;
            for (size_t i = 0; i < list.size();)
            {
                std::vector<Ev> part;
                const int k = list[i].sr / next;
                while (i < list.size() && list[i].sr / next == k) part.push_back(list[i++]);
                place(part, next);
            }
        };
        const std::vector<Ev> one = line(byId[s]);
        for (size_t i = 0; i < one.size();)
        {
            size_t j = i + 1;
            while (j < one.size() && one[j].sr - one[j - 1].er < bar) ++j;
            place(std::vector<Ev>(one.begin() + (std::ptrdiff_t)i, one.begin() + (std::ptrdiff_t)j), kAll);
            i = j;
        }
    }
    for (std::vector<Ev>& l : segs) std::stable_sort(l.begin(), l.end(), bySr);

    for (int v = 0; v < nv; ++v)                                 // names for the page
    {
        int& w = res.who[v];
        for (const Source& s : srcs) if (s.voice == v + 1 && s.ins != 'G') w = whoFor(s);
        const bool dr = !lanes[(size_t)v].drums.empty();
        if (dr) w = w == kWhoBlank ? kWhoDrums : kWhoBassDrums;
        if (w == kWhoBlank) w = segs[(size_t)v].empty() ? kWhoNone : kWhoFills;
    }

    // 5) cells, chords as arpeggio instruments (own ones for each file)
    struct Shape { std::string key; char src, hit; std::vector<int> off; int up, pace, n; bool soft; char id; };
    for (int f = 0; f < nv / 3; ++f)
    {
        if (!go()) { res.error = "STOPPED"; return res; }
        std::vector<Shape> kept;
        std::map<std::string, size_t> known;
        std::set<char> used;
        for (int v = 0; v < 3; ++v) for (Ev& e : segs[(size_t)(f * 3 + v)])
        {
            used.insert(e.ins);
            if (!((!e.drum && e.p.size() > 1) || e.hit || e.soft)) continue;
            std::vector<int> p;
            int seen = 0;
            for (int x : e.p) seen |= 1 << x % 12;
            if ((seen & (seen - 1)) != 0)                        // no doubled octaves in a chord
            {
                seen = 0;
                for (int x : e.p) { if (!(seen >> x % 12 & 1)) p.push_back(x); seen |= 1 << x % 12; }
            }
            else p = e.p;
            while (p.size() > 4) p.erase(p.begin() + (std::ptrdiff_t)(p.size() >> 1));
            e.shape = true;
            e.base = p[0];
            e.off.clear();
            for (int x : p) { int d = x - p[0]; while (d > 48) d -= 12; e.off.push_back(d); }
            e.src = e.ins;
            e.up = e.hit && e.src != 'D' ? (p[0] < 60 ? 36 : 12) : 0;
            e.pace = p.size() < 2 || e.hit ? 1 : p[0] >= 58 ? 2 : 3;          // frames per note
            e.key = std::string(e.soft ? "s" : "") + std::to_string(e.pace) + "|" + std::to_string(e.up) + "|" + e.src + "|";
            for (int d : e.off) e.key += std::to_string(d) + ",";
            e.key += "|";
            if (e.hit) e.key += e.hit;
            auto k = known.find(e.key);
            if (k == known.end()) { k = known.emplace(e.key, kept.size()).first; kept.push_back({ e.key, e.src, e.hit, e.off, e.up, e.pace, 0, e.soft, '?' }); }
            kept[k->second].n += e.hit ? 3 : 1;
        }
        std::string ids = "GHIJKLMNOPQRSTUVWXYZ";
        for (const char* c = "123456789ABCDEF"; *c; ++c) if (!used.count(*c)) ids += *c;
        std::stable_sort(kept.begin(), kept.end(), [](const Shape& a, const Shape& b) { return a.n > b.n; });
        if (kept.size() > ids.size()) kept.resize(ids.size());
        for (size_t i = 0; i < kept.size(); ++i) kept[i].id = ids[i];
        std::vector<Cell> grid[3];
        std::vector<int> slides[3];
        for (int v = 0; v < 3; ++v)
        {
            grid[v].resize((size_t)rows);
            slides[v].assign((size_t)rows, 0);
            const std::vector<Ev>& l = segs[(size_t)(f * 3 + v)];
            for (size_t i = 0; i < l.size(); ++i)
            {
                const Ev& e = l[i];
                int note = e.top();
                char ins = e.ins;
                if (e.shape)
                {
                    const Shape* k = nullptr;
                    int base = e.base;
                    for (const Shape& x : kept) if (x.key == e.key) { k = &x; break; }
                    if (k == nullptr)                            // too many different chords: the kept one that has the most of its notes and no wrong one
                    {
                        int pc = 0;
                        for (int x : e.p) pc |= 1 << x % 12;
                        double best = 1;
                        for (const Shape& x : kept)
                            if (x.soft == e.soft && x.hit == e.hit && x.up == e.up)
                                for (int b : e.p)
                                {
                                    bool fits = true;
                                    for (int d : x.off) fits = fits && (pc >> (b + d) % 12 & 1);
                                    const double worth = (double)x.off.size() + (x.src == e.src ? 0.5 : 0);
                                    if (fits && worth > best) { best = worth; k = &x; base = b; }
                                }
                    }
                    if (k != nullptr) { note = base + k->up; ins = k->id; }
                }
                grid[v][(size_t)e.sr] = { sidc::noteText(note), ins };
                if (e.path && !e.hit && e.p.size() == 1)
                {
                    // slides: 1/32 semitones per 1/50 s, what a row cannot do exactly the next one makes up for
                    const Path& path = *e.path;
                    const double frames = 50.0 * 60 / res.bpm / rpb;
                    auto want = [&](int r) { return path[(size_t)std::min((double)path.size() - 1, jsRound((double)(r - e.sr) * 8 / rpb))]; };
                    double is = 0, to = 0;
                    for (int r = e.sr; r < std::min(rows, e.er); ++r)
                    {
                        if (std::fabs(want(r + 1) - to) > 0.25) to = want(r + 1);
                        const int val = (int)std::max(-255.0, std::min(255.0, jsRound((to - is) * 32 / frames)));
                        if (val) { slides[v][(size_t)r] = val; is += val * frames / 32; }
                    }
                }
                if (!e.drum && e.er < rows && (i + 1 >= l.size() || l[i + 1].sr > e.er)) grid[v][(size_t)e.er] = { "===", '.' };
            }
        }
        std::vector<std::string> own, ins;
        std::set<char> taken;
        for (const Shape& k : kept)
        {
            taken.insert(k.id);
            std::string y = shipped(k.src);
            const std::string wave = y.substr(y.find("table ") + 6, 3);
            std::vector<std::string> steps;                      // the hit first, then the note (or its arpeggio, which loops)
            if (k.up == 36) steps = k.hit == 'K' ? std::vector<std::string>{ "NOI+05", "TRI-15", "TRI-23" } : k.hit == 'S' ? std::vector<std::string>{ "TRI-06", "NOI+23", "NOI+18" } : std::vector<std::string>{ "NOI+38" };
            else if (k.up != 0) steps = k.hit == 'K' ? std::vector<std::string>{ "NOI-06", "TRI-26", "TRI-34" } : k.hit == 'S' ? std::vector<std::string>{ "TRI-17", "NOI+12", "NOI+07" } : std::vector<std::string>{ "NOI+27" };
            else if (k.hit == 'K') steps = { "NOI+20", "TRI+00", "TRI-09" };
            else if (k.hit == 'S') steps = { "TRI+07", "NOI+36", "NOI+32" };
            const size_t hit = steps.size();
            if (k.src == 'D') steps.push_back("NOI+40");
            else for (size_t i = 0; i < k.off.size(); ++i)
                for (int twice = hit > 0 && k.off.size() > 1 ? 2 : 1; twice > 0; --twice)
                {
                    char b[16];
                    const int d = k.off[i] - k.up;
                    std::snprintf(b, sizeof(b), "%c%02d", d < 0 ? '-' : '+', std::abs(d));
                    steps.push_back((steps.size() > hit ? std::string("...") : wave) + b);
                }
            y[11] = k.id;
            y.resize(y.find("speed "));
            y += "speed " + std::to_string(k.pace) + "  loop " + sidc::hex2((int)hit) + "  table ";
            for (size_t i = 0; i < steps.size(); ++i) y += (i ? " " : "") + steps[i];
            if (k.soft) replaceAt(y, "adsr ", 12, "adsr 0 D 0 7");
            if (k.hit == 'S' || k.hit == 'H') replaceAt(y, "filter lp ", 12, "filter lp B0");
            own.push_back(y);
        }
        for (const char* c = "123456789ABCDEF"; *c; ++c) if (!taken.count(*c)) ins.push_back(shipped(*c));
        ins.insert(ins.end(), own.begin(), own.end());
        std::string title = o.title;
        if (nv == 6) title += f == 0 ? " (A, voices 1-3)" : " (B, voices 4-6)";
        res.parts.push_back(assemble(grid, slides, nPat, rpb, res.bpm, title, ins,
            own.empty() ? std::string("the 15 shipped ones of WaveChip64") : std::to_string(own.size()) + " chords and drum hits and the shipped ones"));
        if (res.error.empty()) res.error = res.parts.back().error;
    }
    // how much of the music is there: is the note (in any octave) sounding when it should start?
    std::fill(snd.begin(), snd.end(), 0);
    for (const std::vector<Ev>& l : segs) for (const Ev& e : l) hear(e);
    int inside = 0, ok = 0;
    for (const Start& n : all) if (n.sr < rows) { ++inside; ok += snd[(size_t)n.sr] >> n.pc & 1; }
    res.heard = inside > 0 ? (double)ok / inside : 1;
    return res;
}

} // namespace midic

#endif

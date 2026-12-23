// digi.h - WaveChip64 2.8: the sounds of the tracker's DIGI column.
// By Nuxman, MIT. Own code; the built-in sounds are worked out here, nothing is sampled.
//
// Around 1985 musicians found out that the volume register of the sound chip clicks when it changes,
// and that 16 volume steps written thousands of times a second are a fourth voice: 4 bit samples.
// This is that voice: samples of 4 bit (values 0..15), about 8 kHz, one at a time.
//
// Numbers 1..8 are built in. 9, A..Z are the player's: WAV files from a folder "WaveChip64 Digis"
// at the top of a drive (pattern_file.h loads them), or sounds that came with a song file. A song
// file and a project carry every sound of their own that the DIGI column uses, so they stay complete
// when the WAV files are gone.
//
// In a song file:
//   digi 9  rate 5420  note C-4  name GUITAR      (rate: samples a second when played at "note")
//   data 8899AABB...                              (one hex digit per sample, as many lines as needed)
//
// Threads: the audio thread only reads pointers (no lock, no allocation). Everybody else changes the
// bank under a mutex: the pointer is swapped, and the old sound is freed once the audio thread has
// started two more blocks (beginBlock), because it looks at the pointers again in each of them.

#ifndef WAVECHIP64_DIGI_H
#define WAVECHIP64_DIGI_H

#include "tracker.h"
#include "instrument.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace trk {

constexpr int kNumDigis = kNumIns;                // 0 = none, 1..35 shown as 1..9, A..Z
constexpr int kNumFactoryDigis = 9;               // 1..8 are built in
constexpr int kDigiRate = 8000;
constexpr int kDigiMaxLen = 120000;               // longer sounds are cut (2.10.4, before: 40000)
constexpr int kDigiWavLen = 5 * kDigiRate;        // from a WAV file
constexpr int kDigiNameLen = 16;

struct DigiData
{
    std::string name;                             // capitals, at most kDigiNameLen
    int rate = kDigiRate;                         // samples a second ...
    int root = 60;                                // ... when this MIDI note is played
    std::vector<uint8_t> s;                       // 0..15
};

inline std::string digiName(const std::string& t)
{
    std::string n;
    for (char c : t)
        if ((int)n.size() < kDigiNameLen && (unsigned char)c >= 32 && (unsigned char)c < 127) n += (char)std::toupper((unsigned char)c);
    while (!n.empty() && n.back() == ' ') n.pop_back();
    return n.empty() ? std::string("DIGI") : n;
}

namespace dg {

using Vec = std::vector<float>;
constexpr float kPi2 = 6.2831853f;

inline void lowpass(Vec& v, float f, float sr, int times)
{
    const float a = 1.0f - std::exp(-kPi2 * f / sr);
    while (times-- > 0) { float y = 0.0f; for (float& x : v) { y += a * (x - y); x = y; } }
}
inline void highpass(Vec& v, float f, float sr)
{
    const float a = 1.0f - std::exp(-kPi2 * f / sr);
    float y = 0.0f;
    for (float& x : v) { y += a * (x - y); x -= y; }
}
inline void normalise(Vec& v, float peak)
{
    float m = 1e-9f;
    for (float x : v) m = std::max(m, std::fabs(x));
    for (float& x : v) x *= peak / m;
}
// Evens out the level before the cut to 4 bits, or quiet parts vanish (amount 0..1)
inline void compress(Vec& v, float sr, float amount)
{
    const float fall = std::exp(-1.0f / (0.03f * sr));
    float e = 0.0f, m = 1e-9f;
    Vec env(v.size());
    for (size_t i = 0; i < v.size(); ++i) { e = std::max(std::fabs(v[i]), e * fall); env[i] = e; m = std::max(m, e); }
    for (size_t i = 0; i < v.size(); ++i) v[i] *= std::pow(m / (env[i] + 0.03f * m), amount);
}
// To `to` samples a second with a windowed sinc (keeps what lies above half the new rate out)
inline Vec resample(const Vec& v, double from, double to)
{
    const double step = from / to;
    const double cut = std::min(1.0, to / from) * 0.92;
    const int half = (int)std::ceil(8.0 / cut);
    Vec o;
    o.reserve((size_t)((double)v.size() / step) + 1);
    for (size_t k = 0; (double)k * step < (double)v.size(); ++k)
    {
        const double p = (double)k * step;
        const int c = (int)p;
        double sum = 0.0, norm = 0.0;
        for (int i = c - half + 1; i <= c + half; ++i)
        {
            const double x = p - (double)i;
            const double w = 0.5 + 0.5 * std::cos(3.14159265 * x / (double)half);
            const double h = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(3.14159265 * cut * x) / (3.14159265 * cut * x)) * w;
            norm += h;
            if (i >= 0 && i < (int)v.size()) sum += h * v[(size_t)i];
        }
        o.push_back((float)(sum / norm));
    }
    return o;
}
inline std::vector<uint8_t> to4(const Vec& v)
{
    std::vector<uint8_t> d;
    d.reserve(v.size());
    for (float x : v) { const int q = (int)std::floor(x * 7.5f + 8.0f); d.push_back((uint8_t)(q < 0 ? 0 : q > 15 ? 15 : q)); }
    return d;
}

// ---- the built-in sounds
inline std::vector<uint8_t> guitar()   // a power chord on A-2: plucked strings into a loud amplifier
{
    const float sr = 32000.0f;
    Vec m((size_t)(1.8f * sr), 0.0f);
    uint32_t r = 1;
    for (float f : { 110.0f, 164.8f, 220.6f })
    {
        Vec s((size_t)(sr / f));
        for (float& x : s) { r = r * 1664525u + 1013904223u; x = (float)(r >> 8) / 8388608.0f - 1.0f; }
        lowpass(s, 5000.0f, sr, 1);
        size_t p = 0;
        for (float& x : m)
        {
            const size_t q = (p + 1) % s.size();
            x += s[p];
            s[p] = 0.998f * 0.5f * (s[p] + s[q]);
            p = q;
        }
    }
    highpass(m, 90.0f, sr);
    for (float& x : m) x = std::tanh(x * 9.0f + 0.4f);
    highpass(m, 80.0f, sr);
    lowpass(m, 3600.0f, sr, 2);
    normalise(m, 1.0f);
    compress(m, sr, 0.5f);
    Vec o = resample(m, sr, kDigiRate);
    normalise(o, 1.0f);
    for (size_t i = 0; i < o.size(); ++i) o[i] *= std::min(1.0f, (float)(o.size() - i) / 2400.0f);   // the end fades
    return to4(o);
}
inline std::vector<uint8_t> orchestra()   // a hit of strings, brass and a drum, C in five octaves and a G
{
    Vec m((size_t)(0.75f * kDigiRate), 0.0f);
    uint32_t r = 7;
    const float f[12] = { 65.4f, 65.8f, 130.8f, 131.7f, 196.0f, 197.3f, 261.6f, 263.4f, 311.1f, 392.0f, 523.3f, 526.0f };
    for (int k = 0; k < 12; ++k)
    {
        float ph = 0.07f * (float)k;
        for (size_t i = 0; i < m.size(); ++i)
        {
            ph += f[k] / (float)kDigiRate;
            ph -= std::floor(ph);
            const float t = (float)i / (float)kDigiRate;
            m[i] += (2.0f * ph - 1.0f) * std::exp(-t * 5.0f) * std::min(1.0f, t * 120.0f);
        }
    }
    lowpass(m, 2600.0f, (float)kDigiRate, 1);
    normalise(m, 1.0f);
    for (size_t i = 0; i < m.size(); ++i)
    {
        r = r * 1664525u + 1013904223u;
        const float t = (float)i / (float)kDigiRate;
        m[i] += 0.5f * ((float)(r >> 8) / 8388608.0f - 1.0f) * std::exp(-t * 40.0f);
        m[i] += 0.8f * std::sin(kPi2 * (60.0f * t + 1.2f * (1.0f - std::exp(-t * 30.0f)))) * std::exp(-t * 12.0f);
    }
    compress(m, (float)kDigiRate, 0.7f);
    normalise(m, 1.0f);
    return to4(m);
}
// Drums worked out by counters, shifts and a noise register, as a small program of the time could do it
// while the game was running
inline std::vector<uint8_t> kick()
{
    std::vector<uint8_t> d;
    int ph = 0, per = 48;
    for (int i = 0; i < 1500; ++i)
    {
        if (i % 12 == 11 && i < 700) ++per;
        if (++ph >= per) ph = 0;
        const int a = 7 - i / 215;
        d.push_back((uint8_t)(8 + (ph * 2 < per ? a : -a)));
    }
    return d;
}
inline std::vector<uint8_t> snare()
{
    std::vector<uint8_t> d;
    unsigned n = 0x5a5a5;
    int ph = 0;
    for (int i = 0; i < 1500; ++i)
    {
        n = (n << 1 | ((n >> 22 ^ n >> 17) & 1)) & 0x7fffff;
        const int a = 7 - i / 215;
        if (++ph >= 40) ph = 0;
        const int t = i < 500 ? (ph < 20 ? 3 : -3) : 0;
        const int v = 8 + (n & 1 ? a : -a) + t;
        d.push_back((uint8_t)(v < 0 ? 0 : v > 15 ? 15 : v));
    }
    return d;
}
inline std::vector<uint8_t> tom(int p0)
{
    std::vector<uint8_t> d;
    int ph = 0, per = p0;
    for (int i = 0; i < 2100; ++i)
    {
        if (i % 60 == 59) ++per;
        if (++ph >= per) ph = 0;
        const int a = 7 - i / 300;
        d.push_back((uint8_t)(8 + (ph * 2 < per ? a : ph * 4 < per * 3 ? -a : -a / 2)));
    }
    return d;
}
inline std::vector<uint8_t> wow()   // a machine says "wow": voice pulses through three moving resonances
{
    const float sr = (float)kDigiRate;
    Vec m((size_t)(0.8f * sr), 0.0f);
    float y1[3] = {}, y2[3] = {}, ph = 0.0f;
    for (size_t i = 0; i < m.size(); ++i)
    {
        const float t = (float)i / (float)m.size();
        const float open = 0.5f - 0.5f * std::cos(kPi2 * t);              // u - a - u
        const float f0 = 125.0f - 35.0f * t;
        ph += f0 / sr;
        float x = 0.0f;
        if (ph >= 1.0f) { ph -= 1.0f; x = 1.0f; }
        const float f[3] = { 290.0f + 460.0f * open, 720.0f + 480.0f * open, 2250.0f + 250.0f * open };
        const float bw[3] = { 70.0f, 90.0f, 140.0f }, g[3] = { 1.0f, 0.8f, 0.35f };
        float s = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            const float rr = std::exp(-0.5f * kPi2 * bw[k] / sr);
            const float y = x + 2.0f * rr * std::cos(kPi2 * f[k] / sr) * y1[k] - rr * rr * y2[k];
            y2[k] = y1[k]; y1[k] = y;
            s += g[k] * y * (k & 1 ? -1.0f : 1.0f);
        }
        m[i] = s * std::min(1.0f, std::min(t * 14.0f, (1.0f - t) * 7.0f));
    }
    highpass(m, 100.0f, sr);
    compress(m, sr, 0.6f);
    normalise(m, 1.1f);
    return to4(m);
}

} // namespace dg

inline const DigiData* factoryDigi(int i)   // 1..8; made once, shared by all instances, never freed
{
    static const std::vector<DigiData>& all = *[] {
        auto* v = new std::vector<DigiData>(kNumFactoryDigis);
        auto put = [v](int k, const char* name, int root, std::vector<uint8_t> s) {
            (*v)[(size_t)k].name = name; (*v)[(size_t)k].root = root; (*v)[(size_t)k].s = std::move(s); };
        put(1, "GUITAR",   45, dg::guitar());         // the note shown is the chord's root
        put(2, "ORCH HIT", 60, dg::orchestra());
        put(3, "KICK",     60, dg::kick());
        put(4, "SNARE",    60, dg::snare());
        put(5, "TOM HIGH", 60, dg::tom(26));
        put(6, "TOM MID",  60, dg::tom(38));
        put(7, "TOM LOW",  60, dg::tom(54));
        put(8, "WOW",      60, dg::wow());
        return v;
    }();
    return i >= 1 && i < kNumFactoryDigis ? &all[(size_t)i] : nullptr;
}

// A recording (mono, any rate) as a digi: silence at the start cut, level evened out, 8 kHz, 4 bit
inline bool makeDigi(const std::string& name, dg::Vec v, double rate, DigiData& out)
{
    if (v.empty() || rate < 1000.0 || rate > 400000.0) return false;
    float mx = 0.0f;
    for (float x : v) mx = std::max(mx, std::fabs(x));
    if (!(mx > 1e-4f) || mx > 1e6f) return false;       // silence or damaged
    size_t a = 0;
    while (a < v.size() && std::fabs(v[a]) < 0.02f * mx) ++a;
    const size_t back = (size_t)(0.001 * rate);
    v.erase(v.begin(), v.begin() + (std::ptrdiff_t)(a > back ? a - back : 0));
    const size_t most = (size_t)((double)kDigiWavLen / kDigiRate * rate);
    if (v.size() > most) v.resize(most);
    dg::highpass(v, 40.0f, (float)rate);
    v = rate > 6000.0 ? dg::resample(v, rate, rate > kDigiRate ? (double)kDigiRate : rate) : v;
    out.rate = rate > kDigiRate ? kDigiRate : (int)(rate + 0.5);
    dg::compress(v, (float)out.rate, 0.4f);
    dg::normalise(v, 1.05f);
    out.name = digiName(name);
    out.root = 60;
    out.s = dg::to4(v);
    while (out.s.size() > 8 && (out.s.back() == 8 || out.s.back() == 7)) out.s.pop_back();
    return true;
}

struct DigiDef { int slot = 0; DigiData d; };        // a sound as a song file or a project names it

class DigiBank
{
public:
    DigiBank() { for (int i = 0; i < kNumDigis; ++i) slot_[i].store(factoryDigi(i)); }
    DigiBank(const DigiBank&) = delete;
    DigiBank& operator=(const DigiBank&) = delete;
    ~DigiBank()
    {
        for (int i = kNumFactoryDigis; i < kNumDigis; ++i) delete slot_[i].load();
        for (const Old& o : old_) delete o.p;
    }

    // ---- audio thread
    void beginBlock() { epoch_.fetch_add(1); }
    const DigiData* get(int i) const { return i >= 1 && i < kNumDigis ? slot_[i].load() : nullptr; }   // valid in this block
    int step(int i, int dir) const      // the next number that has a sound
    {
        for (int k = 0; k < kNumDigis; ++k)
        {
            i += dir;
            if (i < 1) i = kNumDigis - 1;
            if (i >= kNumDigis) i = 1;
            if (get(i) != nullptr) return i;
        }
        return 1;
    }

    // ---- everybody else
    int find(const std::string& name) const
    {
        std::lock_guard<std::mutex> l(m_);
        return findLocked(name);
    }
    // The player's sound `name`: its own number again, else the first free one (0 = all taken)
    int add(DigiData&& d)
    {
        std::lock_guard<std::mutex> l(m_);
        int i = findLocked(d.name);
        if (i == 0) for (i = kNumFactoryDigis; i < kNumDigis && slot_[i].load() != nullptr; ) ++i;
        if (i < kNumFactoryDigis || i >= kNumDigis) return 0;
        swap(i, new DigiData(std::move(d)));
        return i;
    }
    void clearUser() { std::lock_guard<std::mutex> l(m_); clearLocked(); }
    void setAll(std::vector<DigiDef>& defs)           // a song or project: its sounds, nothing else
    {
        std::lock_guard<std::mutex> l(m_);
        clearLocked();
        for (DigiDef& x : defs)
            if (x.slot >= kNumFactoryDigis && x.slot < kNumDigis && !x.d.s.empty()) swap(x.slot, new DigiData(std::move(x.d)));
    }
    // A single pattern goes into a song that may use the same numbers for other sounds: `map` says
    // which number each of its sounds got.
    void merge(std::vector<DigiDef>& defs, uint8_t map[kNumDigis])
    {
        for (int i = 0; i < kNumDigis; ++i) map[i] = (uint8_t)i;
        std::lock_guard<std::mutex> l(m_);
        for (DigiDef& x : defs)
        {
            if (x.slot < kNumFactoryDigis || x.slot >= kNumDigis || x.d.s.empty()) continue;
            int i = findLocked(x.d.name);
            if (i >= kNumFactoryDigis && slot_[i].load()->s != x.d.s) i = 0;      // same name, other sound
            if (i == 0)
            {
                i = x.slot;
                if (slot_[i].load() != nullptr) for (i = kNumFactoryDigis; i < kNumDigis && slot_[i].load() != nullptr; ) ++i;
                if (i >= kNumDigis) { map[x.slot] = 0; continue; }
                swap(i, new DigiData(std::move(x.d)));
            }
            map[x.slot] = (uint8_t)i;
        }
    }
    void freeOld()
    {
        std::lock_guard<std::mutex> l(m_);
        freeLocked();
    }

    // Saved with a project, right after the cells of the DIGI column (Pattern::saveDigi):
    // u8 number of sounds | each: u8 number | u8 note | u16 rate | u32 samples | u8 name length |
    // name | samples, two per byte, high half first
    void save(std::vector<uint8_t>& out, uint64_t used) const
    {
        std::lock_guard<std::mutex> l(m_);
        const size_t at = out.size();
        out.push_back(0);
        for (int i = kNumFactoryDigis; i < kNumDigis; ++i)
        {
            const DigiData* d = slot_[i].load();
            if (d == nullptr || !(used >> i & (uint64_t)1)) continue;
            ++out[at];
            const uint32_t n = (uint32_t)d->s.size();
            out.push_back((uint8_t)i); out.push_back((uint8_t)d->root);
            out.push_back((uint8_t)d->rate); out.push_back((uint8_t)(d->rate >> 8));
            for (int b = 0; b < 4; ++b) out.push_back((uint8_t)(n >> (8 * b)));
            out.push_back((uint8_t)d->name.size());
            out.insert(out.end(), d->name.begin(), d->name.end());
            for (uint32_t k = 0; k < n; k += 2) out.push_back((uint8_t)(d->s[k] << 4 | (k + 1 < n ? d->s[k + 1] : 8)));
        }
    }
    static void parse(const uint8_t* p, size_t n, std::vector<DigiDef>& out)
    {
        out.clear();
        if (p == nullptr || n < 1) return;
        size_t at = 1;
        for (int c = p[0]; c > 0 && at + 9 <= n; --c)
        {
            DigiDef x;
            x.slot = p[at];
            x.d.root = p[at + 1] & 127;
            x.d.rate = p[at + 2] | p[at + 3] << 8;
            const uint32_t len = (uint32_t)p[at + 4] | (uint32_t)p[at + 5] << 8 | (uint32_t)p[at + 6] << 16 | (uint32_t)p[at + 7] << 24;
            const size_t nl = p[at + 8];
            at += 9;
            if (len > (uint32_t)kDigiMaxLen || x.d.rate < 500 || at + nl + (len + 1) / 2 > n) return;
            x.d.name = digiName(std::string((const char*)p + at, nl));
            at += nl;
            for (uint32_t k = 0; k < len; ++k) x.d.s.push_back(k & 1 ? p[at + k / 2] & 15 : p[at + k / 2] >> 4);
            at += (len + 1) / 2;
            out.push_back(std::move(x));
        }
    }
    std::string toText(uint64_t used) const           // the "digi" and "data" lines of a song file
    {
        std::lock_guard<std::mutex> l(m_);
        static const char* const kNote[12] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
        std::string t;
        for (int i = kNumFactoryDigis; i < kNumDigis; ++i)
        {
            const DigiData* d = slot_[i].load();
            if (d == nullptr || !(used >> i & (uint64_t)1)) continue;
            char b[64];
            std::snprintf(b, sizeof(b), "digi %c  rate %d  note %s%d  name ", insChar(i), d->rate, kNote[d->root % 12], d->root / 12 - 1);
            t += b + d->name + "\n";
            for (size_t k = 0; k < d->s.size(); k += 96)
            {
                t += "data ";
                for (size_t q = k; q < d->s.size() && q < k + 96; ++q) t += "0123456789ABCDEF"[d->s[q] & 15];
                t += "\n";
            }
        }
        return t;
    }

private:
    struct Old { const DigiData* p; uint64_t epoch; };
    int findLocked(const std::string& name) const
    {
        for (int i = kNumFactoryDigis; i < kNumDigis; ++i)   // a player's "GUITAR" is another sound than ours
        {
            const DigiData* d = slot_[i].load();
            if (d != nullptr && d->name == name) return i;
        }
        return 0;
    }
    void swap(int i, const DigiData* d)
    {
        const DigiData* was = slot_[i].exchange(d);
        if (was != nullptr) old_.push_back(Old{ was, epoch_.load() });
        freeLocked();
    }
    void clearLocked() { for (int i = kNumFactoryDigis; i < kNumDigis; ++i) if (slot_[i].load() != nullptr) swap(i, nullptr); }
    void freeLocked()
    {
        const uint64_t now = epoch_.load();
        for (size_t k = 0; k < old_.size();)
            if (now >= old_[k].epoch + 2) { delete old_[k].p; old_[k] = old_.back(); old_.pop_back(); }
            else ++k;
    }

    std::atomic<const DigiData*> slot_[kNumDigis];
    std::atomic<uint64_t> epoch_{ 0 };
    mutable std::mutex m_;
    std::vector<Old> old_;
};

// The voice: one sound at a time, a new one cuts the old. Samples are held, not smoothed (that is the
// sound); a sample step inside an output sample is averaged, so high notes do not whistle.
class DigiVoice
{
public:
    void start(const DigiBank& bank, int slot, float note, float sr)
    {
        const DigiData* d = bank.get(slot);
        if (d == nullptr || d->s.empty()) { stop(); return; }
        d_ = d; slot_ = slot; note_ = note; sr_ = sr; pos_ = 0.0; gain_ = 1.0f;
        setPitch(0.0f);
    }
    void stop() { d_ = nullptr; }
    void reset() { d_ = nullptr; out_ = 0.0f; }
    bool active() const { return d_ != nullptr || out_ > 1e-5f || out_ < -1e-5f; }
    void setGain(float g) { gain_ = g; }
    void setPitch(float semitones)
    {
        if (d_ == nullptr) return;
        const double hz = (double)d_->rate * std::pow(2.0, ((double)note_ + (double)semitones - (double)d_->root) / 12.0);
        inc_ = std::min(hz / (double)sr_, 16.0);
    }
    void beginBlock(const DigiBank& bank) { if (d_ != nullptr && bank.get(slot_) != d_) d_ = nullptr; }   // replaced
    inline float next()
    {
        if (d_ == nullptr) { out_ *= 0.99f; return out_; }          // a cut sound falls back to rest within 2 ms or so
        const size_t n = d_->s.size();
        size_t i = (size_t)pos_;
        const double end = pos_ + inc_;
        if (i >= n) { d_ = nullptr; return out_; }
        float v;
        if ((double)(i + 1) >= end) v = val(i);
        else
        {
            double at = pos_, sum = 0.0;
            for (; i < n && at < end; ++i) { const double e = std::min((double)(i + 1), end); sum += (e - at) * (double)val(i); at = e; }
            v = (float)(sum / inc_);
        }
        pos_ = end;
        out_ = v * gain_;
        return out_;
    }

private:
    float val(size_t i) const { return ((float)d_->s[i] - 7.5f) * (1.0f / 7.5f); }
    const DigiData* d_ = nullptr;
    int    slot_ = 0;
    float  note_ = 60.0f, sr_ = 44100.0f, gain_ = 1.0f, out_ = 0.0f;
    double pos_ = 0.0, inc_ = 0.1;
};

} // namespace trk

#endif

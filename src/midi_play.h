// midi_play.h - WaveChip64 2.13: the sound of PLAY for a MIDI file, before CONVERT. By Nuxman, MIT. Own code.
//
// The file is converted with the settings of the page (midi_convert.h); this small synth plays the text it
// makes, one song (3 voices) or two at once (6 voices), so PLAY sounds like the tracker will.
//
// Signal flow, per voice: rows -> note, instrument, slide -> once every 1/50 s: table step, sweeps ->
// oscillator at four times the sample rate -> filter -> envelope -> sum of all voices -> low pass, every
// 4th value -> DC blocker -> put(). Runs on the thread of sid_play.h.

#ifndef WAVECHIP64_MIDI_PLAY_H
#define WAVECHIP64_MIDI_PLAY_H

#include "midi_convert.h"
#include "pattern_file.h"

namespace trk {

class MidiSynth
{
public:
    explicit MidiSynth(double sampleRate) : rate_((float)sampleRate), sub_((float)sampleRate * kOver)
    {
        float sum = 0.0f;
        const float fc = std::min(17000.0f, rate_ * 0.4f) / sub_;
        for (int i = 0; i < kTaps; ++i)       // windowed sinc, just below the upper end of hearing
        {
            const float x = (float)i - (kTaps - 1) * 0.5f, w = 0.5f - 0.5f * std::cos(6.2832f * ((float)i + 0.5f) / kTaps);
            fir_[i] = w * std::sin(6.2832f * fc * x) / (3.14159f * x);
            sum += fir_[i];
        }
        for (float& f : fir_) f /= sum;
    }
    bool add(const std::string& text)         // a song of the converter; false: it cannot be read
    {
        std::unique_ptr<Part> p(new Part());
        for (int i = 0; i < kNumIns; ++i) p->ins[i] = factoryIns(i);
        bool song = false;
        uint64_t mask = 0;
        int chip = -1, tempo = 0;
        if (parts_.size() >= 2 || !textToSong(text, p->song, p->rpb, song, p->ins, &mask, &chip, &tempo) || tempo <= 0) return false;
        while (p->positions < kOrderMax && p->song.order[p->positions] != 0) ++p->positions;
        if (p->positions == 0) return false;
        rowSamples_ = (double)rate_ * 60.0 * 100.0 / ((double)tempo * p->rpb);
        parts_.push_back(std::move(p));
        return true;
    }

    // plays (and repeats) from `seconds` on; stale() ends it
    template <class Stale, class Put> void run(int seconds, Stale&& stale, Put&& put)
    {
        if (parts_.empty()) return;
        const float gain = parts_.size() > 1 ? 0.15f : 0.21f;
        const float block = 1.0f - 6.2832f * 8.0f / rate_;
        const int rows = parts_[0]->positions * kRows, frame = std::max(1, (int)(rate_ / 50.0f));
        int row = (int)((double)seconds * rate_ / rowSamples_) % rows;
        for (int r = std::max(0, row - kRows); r < row; ++r)      // in the middle: what sounds there already
        {
            step(r);
            for (auto& p : parts_) for (Voice& v : p->v) v.slide = mpc::clamp(v.slide + v.bend * (float)(rowSamples_ / frame), -48.0f, 48.0f);
        }
        double toRow = 0.0;
        while (true)
        {
            if (toRow <= 0.0)
            {
                if (stale()) return;
                step(row);
                row = (row + 1) % rows;
                toRow += rowSamples_;
            }
            toRow -= 1.0;
            for (auto& p : parts_) for (Voice& v : p->v)
            {
                if (--v.count <= 0) { v.count = frame; if (v.fresh) v.fresh = false; else next(p->ins[v.ins], v); set(p->ins[v.ins], v); }
                envelope(v);
            }
            for (int k = 0; k < kOver; ++k)
            {
                float s = 0.0f;
                for (auto& p : parts_) for (Voice& v : p->v) if (v.env > 0.0f) s += tick(v);
                hist_[at_] = hist_[at_ + kTaps] = s;
                at_ = at_ + 1 < kTaps ? at_ + 1 : 0;
            }
            float s = 0.0f;
            for (int i = 0; i < kTaps; ++i) s += fir_[i] * hist_[at_ + i];
            dc_ = s - last_ + block * dc_ + 1.0e-18f;
            last_ = s;
            put(mpc::clamp(dc_ * gain, -1.0f, 1.0f));
        }
    }

private:
    static constexpr int kOver = 4, kTaps = 32;
    struct Voice
    {
        int   note = 0, ins = 0, step = 0, frame = 0, wave = kWPul, count = 0, dir = 1;
        bool  gate = false, attack = false, fresh = false;
        float pitch = 0.0f, slide = 0.0f, bend = 0.0f, pw = 128.0f, cut = 128.0f, env = 0.0f;
        float up = 0.0f, down = 0.0f, off = 0.0f, hold = 0.0f;              // envelope steps per sample
        uint32_t ph = 0, inc = 0, mod = 0, width = 0x80000000u, lfsr = 0x7FFFF8;
        int   filter = 0;
        bool  ring = false;
        float k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, ic1 = 0.0f, ic2 = 0.0f, noise = 0.0f;
    };
    struct Part { SongData song; InsData ins[kNumIns]; int rpb = 4, positions = 0; Voice v[kVoices]; };

    void step(int row)       // a row of the pattern: notes, note offs, slides
    {
        for (auto& p : parts_)
        {
            const int slot = std::max(1, (int)p->song.order[row / kRows]) - 1;
            for (int k = 0; k < kVoices; ++k)
            {
                Voice& v = p->v[k];
                const Cell c = unpack(p->song.cells[slot * kSlotCells + (row % kRows) * kVoices + k]);
                v.bend = c.fx == kFxSlideUp ? (float)c.val / 32.0f : c.fx == kFxSlideDown ? (float)c.val / -32.0f : 0.0f;
                if (c.note == kNoteOff) { v.gate = false; continue; }
                if (c.note == kNoteEmpty) continue;
                if (c.ins != 0) v.ins = c.ins < kNumIns ? c.ins : 0;
                const InsData& d = p->ins[v.ins];
                v.note = midiForNote(c.note);
                v.slide = 0.0f; v.step = 0; v.frame = 0; v.dir = 1; v.count = 0;
                v.gate = v.attack = v.fresh = true;
                v.pw = (float)d.get(kIPw); v.cut = (float)d.get(kICut);
                enter(d, v);
                static const int kMs[16] = { 2, 8, 16, 24, 38, 56, 68, 80, 100, 250, 500, 800, 1000, 3000, 5000, 8000 };
                auto per = [&](int n) { return 1000.0f / ((float)kMs[n & 15] * rate_); };
                v.up = per(d.get(kIA)); v.down = per(d.get(kID)); v.off = per(d.get(kIR));
                v.hold = (float)d.get(kIS) / 15.0f;
            }
        }
    }
    static void enter(const InsData& d, Voice& v)
    {
        const int w = d.stepWave(v.step);
        if (w >= kWTri) v.wave = w;
        v.pitch = (float)d.stepPitch(v.step);
    }
    static void next(const InsData& d, Voice& v)      // every 1/50 s, as the engine does it (insNextFrame)
    {
        v.slide = mpc::clamp(v.slide + v.bend, -48.0f, 48.0f);
        v.cut = mpc::clamp(v.cut + (float)d.sweep(kICutSweep), 0.0f, 255.0f);
        if (d.sweep(kIPwSweep) != 0)
        {
            v.pw += (float)(d.sweep(kIPwSweep) * v.dir);
            if (v.pw > 247.0f) { v.pw = 494.0f - v.pw; v.dir = -v.dir; }
            if (v.pw < 8.0f) { v.pw = 16.0f - v.pw; v.dir = -v.dir; }
        }
        if (++v.frame < mpc::clamp(d.get(kISpeed), 1, 4)) return;
        v.frame = 0;
        const int len = d.length(), loop = d.get(kILoop);
        if (v.step + 1 < len) ++v.step; else if (loop < kLoopOff && loop < len) v.step = loop; else return;
        enter(d, v);
    }
    void set(const InsData& d, Voice& v) const        // pitch, width and filter of the next 1/50 s
    {
        const float hz = 440.0f * std::exp2(((float)v.note + v.pitch + v.slide - 69.0f) / 12.0f);
        v.inc = (uint32_t)(4294967296.0 * std::min((double)hz / sub_, 0.2));
        v.width = (uint32_t)(mpc::clamp(v.pw * (1.0f / 255.0f), 0.02f, 0.98f) * 4294967040.0f);
        v.ring = d.get(kIRing) != 0;
        v.filter = d.get(kIFilter);
        if (v.filter == 0) return;
        const float g = std::tan(3.14159f * std::min(insCutHz(v.cut), sub_ * 0.2f) / sub_);
        v.k = 1.4f - 1.0f * (float)d.get(kIRes) / 15.0f;
        v.a1 = 1.0f / (1.0f + g * (g + v.k)); v.a2 = g * v.a1; v.a3 = g * v.a2;
    }
    static void envelope(Voice& v)
    {
        if (v.gate && v.attack) { v.env += v.up; if (v.env >= 1.0f) { v.env = 1.0f; v.attack = false; } return; }
        const float to = v.gate ? v.hold : 0.0f, e = v.env;
        if (e <= to) return;
        // the chip's bent curve: slower and slower towards the end
        const float slow = e > 0.365f ? 1.0f : e > 0.212f ? 0.5f : e > 0.102f ? 0.25f : e > 0.055f ? 0.125f : e > 0.0235f ? 0.0625f : 0.0333f;
        v.env = std::max(to, e - (v.gate ? v.down : v.off) * slow);
    }
    static float tick(Voice& v)
    {
        const uint32_t old = v.ph;
        v.ph += v.inc;
        v.mod += v.inc * 2u;
        float x;
        switch (v.wave)
        {
            case kWTri: case kWTS: case kWTP:
            {
                const uint32_t p = v.ring && (v.mod & 0x80000000u) ? ~v.ph : v.ph;
                x = (float)((p & 0x80000000u) ? ~p : p) * (1.0f / 1073741824.0f) - 1.0f;
                break;
            }
            case kWSaw: case kWSP: x = (float)v.ph * (1.0f / 2147483648.0f) - 1.0f; break;
            case kWNoi:
                if (~old & v.ph & 0x08000000u)
                {
                    v.lfsr = ((v.lfsr << 1) | (((v.lfsr >> 22) ^ (v.lfsr >> 17)) & 1)) & 0x7FFFFF;
                    const uint32_t n = v.lfsr;
                    v.noise = (float)(((n >> 9) & 0x800) | ((n >> 8) & 0x400) | ((n >> 5) & 0x200) | ((n >> 3) & 0x100) | ((n >> 2) & 0x080)
                                    | ((n << 1) & 0x040) | ((n << 3) & 0x020) | ((n << 4) & 0x010)) * (1.0f / 2048.0f) - 1.0f;
                }
                x = v.noise;
                break;
            default: x = v.ph < v.width ? 1.0f : -1.0f; break;
        }
        if (v.filter != 0)
        {
            const float v3 = x - v.ic2, v1 = v.a1 * v.ic1 + v.a2 * v3, v2 = v.ic2 + v.a2 * v.ic1 + v.a3 * v3;
            v.ic1 = 2.0f * v1 - v.ic1 + 1.0e-18f;
            v.ic2 = 2.0f * v2 - v.ic2 + 1.0e-18f;
            x = v.filter == 1 ? v2 : v.filter == 2 ? v1 : x - v.k * v1 - v2;
        }
        return x * v.env;
    }

    std::vector<std::unique_ptr<Part>> parts_;
    float rate_, sub_, fir_[kTaps] = {}, hist_[2 * kTaps] = {}, dc_ = 0.0f, last_ = 0.0f;
    double rowSamples_ = 5512.5;
    int at_ = 0;
};

} // namespace trk

#endif

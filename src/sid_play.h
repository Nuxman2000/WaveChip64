// sid_play.h - WaveChip64 2.10: PLAY on the SID page, listening to a tune of a .sid file before CONVERT.
// By Nuxman, MIT. Own code.
//
//   Chip      three voices, envelopes, filter and volume register, enough to recognise a tune and judge it
//   Player    a thread that runs the tune's own code (sidc::Machine, sid_convert.h) a little ahead of time
//             and puts the sound into a ring buffer; the audio thread only takes it out
//
// Signal flow: Machine writes a register -> Chip renders up to that moment at four times the sample rate
// (so samples played through the volume register keep their timing) -> low pass, every 4th value ->
// DC blocker -> ring buffer -> Player::mix() on the audio thread (short fades at start and stop).
//
// It is a listening aid, no exact copy of the chip: mixed waveforms are a plain AND, the filter is clean.

#ifndef WAVECHIP64_SID_PLAY_H
#define WAVECHIP64_SID_PLAY_H

#include "sid_worker.h"
#include "midi_play.h"      // 2.13: MIDI files

namespace trk {

class SidChip
{
public:
    static constexpr int kOver = 4;

    void start(double clock, double sampleRate, bool c8580)
    {
        *this = SidChip();
        new8580_ = c8580;
        sub_ = (float)(sampleRate * kOver);
        step_ = clock / (sampleRate * kOver);
        block_ = 1.0f - 6.2832f * 8.0f / (float)sampleRate;
        // windowed sinc, just below the upper end of hearing
        float sum = 0.0f;
        const float fc = std::min(17000.0f, (float)sampleRate * 0.4f) / sub_;
        for (int i = 0; i < kTaps; ++i)
        {
            const float x = (float)i - (kTaps - 1) * 0.5f, w = 0.5f - 0.5f * std::cos(6.2832f * ((float)i + 0.5f) / kTaps);
            fir_[i] = w * std::sin(6.2832f * fc * x) / (3.14159f * x);      // kTaps is even: x is never 0
            sum += fir_[i];
        }
        for (float& f : fir_) f /= sum;
        cutoff();
    }
    void skipTo(int64_t cycle)      // no sound for the time that passed, and no bump from the volume it set
    {
        next_ = (double)cycle; now_ = cycle;
        last_ = tick(0);
        for (float& h : hist_) h = last_;
    }

    void write(int r, int v)
    {
        reg_[r] = (uint8_t)v;
        if (r < 21)
        {
            Voice& o = v_[r / 7];
            switch (r % 7)
            {
                case 0: o.freq = (o.freq & 0xFF00) | (uint32_t)v; break;
                case 1: o.freq = (o.freq & 0x00FF) | ((uint32_t)v << 8); break;
                case 2: o.pw = (o.pw & 0xF00) | v; break;
                case 3: o.pw = (o.pw & 0x0FF) | ((v & 15) << 8); break;
                case 4:
                    if ((v & 1) && !(o.ctrl & 1)) { o.state = kAttack; o.exp = 0; }
                    if (!(v & 1) && (o.ctrl & 1)) { o.state = kRelease; }
                    if (v & 8) { o.ph = 0; o.lfsr = 0x7FFFF8; }
                    o.ctrl = v;
                    break;
                case 5: o.ad = v; break;
                default: o.sr = v; break;
            }
        }
        else if (r < 24) cutoff();
    }
    int osc3() const { return (v_[2].out >> 4) & 255; }
    int env3() const { return v_[2].env; }

    // sound up to `cycle`; out(sample) for each finished one
    template <class F> void render(int64_t cycle, F&& out)
    {
        while (next_ <= (double)cycle)
        {
            next_ += step_;
            const int64_t t = (int64_t)next_;
            hist_[at_] = hist_[at_ + kTaps] = tick((int)(t - now_));
            now_ = t;
            at_ = at_ + 1 < kTaps ? at_ + 1 : 0;
            if (++phase_ < kOver) continue;
            phase_ = 0;
            float s = 0.0f;
            for (int i = 0; i < kTaps; ++i) s += fir_[i] * hist_[at_ + i];
            dc_ = s - last_ + block_ * dc_ + 1.0e-18f;
            last_ = s;
            out(std::max(-1.0f, std::min(1.0f, dc_ * 0.21f)));
        }
    }

private:
    static constexpr int kTaps = 32;
    enum { kAttack, kDecay, kRelease };
    struct Voice
    {
        uint32_t ph = 0, freq = 0, lfsr = 0x7FFFF8;
        int pw = 0, ctrl = 0, ad = 0, sr = 0, env = 0, state = kRelease, cnt = 0, exp = 0, out = 0x800;
        bool rose = false;
    };

    static void envelope(Voice& o, int dt)
    {
        // cycles between two steps of the envelope counter, for the 16 settings
        static const int kPeriod[16] = { 9, 32, 63, 95, 149, 220, 267, 313, 392, 977, 1954, 3126, 3907, 11720, 19532, 31251 };
        const int period = kPeriod[o.state == kAttack ? o.ad >> 4 : o.state == kDecay ? o.ad & 15 : o.sr & 15];
        int c = o.cnt + dt;
        // the counter runs on when a shorter time is set and has to go all the way round first. Many players
        // rely on that for their note starts.
        if (o.cnt < period && c >= period)
        {
            c -= period;
            if (o.state == kAttack) { if (++o.env >= 255) { o.env = 255; o.state = kDecay; o.exp = 0; } }
            else
            {
                const int e = o.env, slow = e > 93 ? 1 : e > 54 ? 2 : e > 26 ? 4 : e > 14 ? 8 : e > 6 ? 16 : 30;
                if (++o.exp >= slow)
                {
                    o.exp = 0;
                    if (e > 0 && (o.state == kRelease || e != (o.sr >> 4) * 17)) --o.env;
                }
            }
        }
        else if (c >= 0x8000) c -= 0x8000;
        o.cnt = c;
    }

    float tick(int dt)
    {
        for (Voice& o : v_)
        {
            const uint32_t old = o.ph;
            if (o.ctrl & 8) { o.rose = false; }
            else
            {
                o.ph = (old + o.freq * (uint32_t)dt) & 0xFFFFFF;
                o.rose = (~old & o.ph & 0x800000) != 0;
                if (~old & o.ph & 0x080000) o.lfsr = ((o.lfsr << 1) | (((o.lfsr >> 22) ^ (o.lfsr >> 17)) & 1)) & 0x7FFFFF;
            }
            envelope(o, dt);
        }
        for (int k = 0; k < 3; ++k) if ((v_[k].ctrl & 2) && v_[(k + 2) % 3].rose) v_[k].ph = 0;
        float direct = 0.0f, in = 0.0f;
        const int route = reg_[23], mode = reg_[24];
        for (int k = 0; k < 3; ++k)
        {
            Voice& o = v_[k];
            const int w = o.ctrl >> 4;
            if (w)      // no waveform: the last value stays
            {
                int x = 0xFFF;
                if (w & 1)
                {
                    const uint32_t up = (o.ctrl & 4) ? o.ph ^ v_[(k + 2) % 3].ph : o.ph;
                    x &= (int)(((up & 0x800000) ? ~o.ph : o.ph) >> 11) & 0xFFF;
                }
                if (w & 2) x &= (int)(o.ph >> 12);
                if (w & 4) x &= (o.ctrl & 8) || (int)(o.ph >> 12) >= o.pw ? 0xFFF : 0;
                if (w & 8)
                {
                    const uint32_t n = o.lfsr;
                    x &= (int)(((n >> 9) & 0x800) | ((n >> 8) & 0x400) | ((n >> 5) & 0x200) | ((n >> 3) & 0x100)
                             | ((n >> 2) & 0x080) | ((n << 1) & 0x040) | ((n << 3) & 0x020) | ((n << 4) & 0x010));
                }
                o.out = x;
            }
            const float s = (float)(o.out - 0x800) * (float)o.env * (1.0f / (2048.0f * 255.0f));
            if (route & (1 << k)) in += s;
            else if (k < 2 || !(mode & 0x80)) direct += s;
        }
        // state variable filter
        const float v3 = in - ic2_, v1 = a1_ * ic1_ + a2_ * v3, v2 = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = 2.0f * v1 - ic1_ + 1.0e-18f;
        ic2_ = 2.0f * v2 - ic2_ + 1.0e-18f;
        if (mode & 0x10) direct += v2;
        if (mode & 0x20) direct += v1;
        if (mode & 0x40) direct += in - k_ * v1 - v2;
        // the constant part is what makes samples through the volume register audible (weaker on the newer chip)
        return (direct + (new8580_ ? 0.6f : 1.2f)) * (float)(mode & 15) * (1.0f / 15.0f);
    }

    void cutoff()
    {
        const float f = (float)((reg_[21] & 7) | (reg_[22] << 3));
        float hz = new8580_ ? 30.0f + 5.9f * f : 200.0f + 15500.0f / (1.0f + std::exp((1180.0f - f) * (1.0f / 190.0f)));
        hz = std::min(hz, sub_ * 0.2f);
        const float g = std::tan(3.14159f * hz / sub_), res = (float)(reg_[23] >> 4) * (1.0f / 15.0f);
        k_ = 1.4f - (new8580_ ? 1.05f : 0.85f) * res;
        a1_ = 1.0f / (1.0f + g * (g + k_));
        a2_ = g * a1_;
        a3_ = g * a2_;
    }

    Voice v_[3];
    uint8_t reg_[32] = {};
    bool  new8580_ = false;
    double next_ = 0.0, step_ = 5.6;
    int64_t now_ = 0;
    float sub_ = 176400.0f, block_ = 0.999f, k_ = 1.4f, a1_ = 0.0f, a2_ = 0.0f, a3_ = 0.0f, ic1_ = 0.0f, ic2_ = 0.0f, dc_ = 0.0f, last_ = 0.0f;
    float fir_[kTaps] = {}, hist_[2 * kTaps] = {};
    int   at_ = 0, phase_ = 0;
};

class SidPlayer : private sidc::Tap
{
public:
    SidPlayer() : ring_(kRing, 0.0f) { }
    SidPlayer(const SidPlayer&) = delete;
    SidPlayer& operator=(const SidPlayer&) = delete;
    ~SidPlayer() { shutdown(); }

    void start(SidWorker* files)
    {
        files_ = files;
        quit_.store(false);
        try { thread_ = std::thread([this] { run(); }); } catch (...) { }
    }
    void shutdown()
    {
        quit_.store(true);
        if (thread_.joinable()) thread_.join();
    }
    void setSampleRate(double sr) { rate_.store((int)sr, std::memory_order_relaxed); }

    // ---- audio thread
    // tune from 0; replaces what plays now. A MIDI file: its settings, part 0 both, 1 A, 2 B, and where to start.
    void play(int file, const char* name, int tune, const SidSet& set = SidSet(), int part = 0, int from = 0)
    {
        if (!thread_.joinable()) return;
        Job& j = jobs_[(asked_ + 1) & 3];
        j.file = file; j.tune = tune; j.set = set; j.part = part; j.from = from;
        std::snprintf(j.name, sizeof(j.name), "%s", name);
        on_ = true;
        taken_ = (int64_t)from * rate_.load(std::memory_order_relaxed);
        want_.store(++asked_, std::memory_order_release);
    }
    void stop() { if (on_) { on_ = false; jobs_[(asked_ + 1) & 3].name[0] = 0; want_.store(++asked_, std::memory_order_release); } }
    bool playing() const { return on_; }
    // true once when the tune could not be played (or its code came to a halt)
    bool ended()
    {
        if (!on_ || ended_.load(std::memory_order_acquire) != asked_) return false;
        on_ = false;
        return true;
    }
    int seconds() const { return (int)(taken_ / (int64_t)std::max(1, rate_.load(std::memory_order_relaxed))); }

    float next()        // one sample; 0 while nothing plays
    {
        if (cur_ != asked_)
        {   // something else (or nothing) is wanted: fade out, then go to the new tune's first sample
            fade_ = std::max(0.0f, fade_ - kFade);
            if (fade_ <= 0.0f)
            {
                if (!on_) { cur_ = asked_; open_ = false; return 0.0f; }
                if (ready_.load(std::memory_order_acquire) != asked_) return 0.0f;
                read_.store(base_.load(std::memory_order_relaxed), std::memory_order_release);
                cur_ = asked_; open_ = true; filled_ = false; held_ = 0.0f;
            }
        }
        if (!open_) return 0.0f;
        const unsigned r = read_.load(std::memory_order_relaxed);
        const unsigned have = write_.load(std::memory_order_acquire) - r;
        if (!filled_ && have < kStart) return 0.0f;
        filled_ = true;
        if (cur_ == asked_ && fade_ < 1.0f) fade_ = std::min(1.0f, fade_ + kFade);
        if (have == 0) { held_ *= 0.999f; return held_ * fade_; }        // the thread was late: no click
        held_ = ring_[r & (kRing - 1)];
        read_.store(r + 1, std::memory_order_release);
        ++taken_;
        return held_ * fade_;
    }
    bool idle() const { return !on_ && cur_ == asked_; }

private:
    static constexpr unsigned kRing = 16384, kAhead = 11000, kStart = 2600;     // about 0.25 s ahead, starts with 0.06 s
    static constexpr float kFade = 1.0f / 300.0f;
    struct Job { int file = 0, tune = 0, part = 0, from = 0; char name[32] = {}; SidSet set; };

    bool stale() const { return want_.load(std::memory_order_acquire) != now_ || quit_.load(std::memory_order_relaxed); }

    void put(float x)
    {
        const unsigned w = write_.load(std::memory_order_relaxed);
        while (w - read_.load(std::memory_order_acquire) >= kAhead)
        {
            if (stale()) { off_ = true; return; }
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
        ring_[w & (kRing - 1)] = x;
        write_.store(w + 1, std::memory_order_release);
    }
    // what the machine tells while it runs (sidc::Tap)
    void to(int64_t c) { if (!off_) chip_.render(c, [this](float x) { if (!off_) put(x); }); }
    void write(int64_t c, int r, int v) override { if (sound_) to(c); chip_.write(r, v); }
    int  osc3(int64_t c) override { if (sound_) to(c); return chip_.osc3(); }
    int  env3(int64_t c) override { if (sound_) to(c); return chip_.env3(); }

    // 2.13: converted as CONVERT would do it, then played from the text (midi_play.h)
    void playMidi(const Job& job, const sidc::Bytes& file)
    {
        const std::function<bool()> go = [this] { return !stale(); };
        MidiFile m;
        if (!m.read(file, go)) return;
        SidSet s = job.set;
        midic::Result r = m.make(s, "PLAY", go);
        if (!r.error.empty() && go())       // too long for the tracker: what fits of it can still be heard
        {
            const int fits = kOrderMax * kRows / (m.rpb(s) * 4) - 1;
            s.to = s.to > 0 ? std::min(s.to, std::max(1, s.from) + fits - 1) : std::max(1, s.from) + fits - 1;
            r = m.make(s, "PLAY", go);
        }
        if (!r.error.empty() || stale()) return;
        std::unique_ptr<MidiSynth> synth(new MidiSynth((double)std::max(8000, rate_.load(std::memory_order_relaxed))));
        for (size_t k = 0; k < r.parts.size(); ++k)
            if ((r.parts.size() == 1 || job.part == 0 || job.part == (int)k + 1) && !synth->add(r.parts[k].text)) return;
        off_ = false;
        base_.store(write_.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ready_.store(now_, std::memory_order_release);
        synth->run(job.from, [this] { return off_ || stale(); }, [this](float x) { if (!off_) put(x); });
    }

    void playOne(const Job& job)
    {
        std::string path;
        sidc::Bytes file;
        if (files_ == nullptr || !files_->pathFor(job.file, job.name, job.set.midi, path) || !SidWorker::readBytes(path, file, 1024 * 1024)) return;
        if (job.set.midi) { playMidi(job, file); return; }
        const sidc::Header h = sidc::parseHeader(file.data(), file.size());
        if (!h.ok) return;
        const int sub = std::min(std::max(0, job.tune), h.songs - 1);
        chip_.start(h.ntsc ? 1022727.0 : 985248.0, (double)std::max(8000, rate_.load(std::memory_order_relaxed)), ((h.flags >> 4) & 3) == 2);
        std::unique_ptr<sidc::Machine> mp(new sidc::Machine(h));
        sidc::Machine& m = *mp;
        m.setTap(this);
        m.put(file.data() + h.dataAt, file.size() - h.dataAt, h.load);
        off_ = sound_ = false;
        base_.store(write_.load(std::memory_order_relaxed), std::memory_order_relaxed);
        ready_.store(now_, std::memory_order_release);
        // the same start as sidc::play()
        const int init = h.init ? h.init : h.load, frame = h.ntsc ? 17045 : 19656;
        if (!h.rsid && h.play)
        {
            const bool cia = ((h.speed >> std::min(sub, 31)) & 1) != 0;
            if (cia) m.setupRsidTimer(h.ntsc);
            m.setI(true);
            m.call(init, sub, 2000000, false);
            chip_.skipTo(m.cycles());
            sound_ = true;
            while (!m.killed() && !stale())
            {
                const int64_t start = m.cycles();
                const int period = m.callPeriod(cia, frame);
                m.call(h.play, 0, (int64_t)period * 4, false);
                const int64_t used = m.cycles() - start;
                if (used < period) m.pass((int)(period - used));
                to(m.cycles());
            }
        }
        else
        {
            sound_ = true;
            m.setupTimer(h, sub);
            m.setI(false);
            sidc::Progress pr;
            bool back = false;
            if (m.basic())
            {
                sound_ = false;                 // it gets ready first: not worth waiting for
                pr.tick = [this](float) { return !stale(); };
                m.toFirstNote(init, sub, pr);
                chip_.skipTo(m.cycles());
                sound_ = true;
            }
            else back = m.call(init, sub, 4000000, true);
            pr.tick = [this, &m](float) { to(m.cycles()); return !stale(); };
            while (!m.killed() && !pr.stopped) m.runFor(10 * 1000000, !back, pr);
        }
    }

    void run()
    {
#if !defined(_WIN32)
        // an ordinary thread below the MPC's screen: the buffer bridges a quarter of a second
        sched_param sp;
        std::memset(&sp, 0, sizeof(sp));
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 3);
#endif
        while (!quit_.load(std::memory_order_relaxed))
        {
            const unsigned n = want_.load(std::memory_order_acquire);
            if (n == now_) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); continue; }
            const Job job = jobs_[n & 3];
            now_ = n;
            if (stale() || job.name[0] == 0) continue;           // a stop, or another tune already
            try { playOne(job); } catch (...) { }
            if (!stale()) ended_.store(n, std::memory_order_release);
        }
    }

    SidWorker* files_ = nullptr;
    std::thread thread_;
    std::atomic<bool> quit_{ false };
    std::atomic<int> rate_{ 44100 };
    std::vector<float> ring_;
    std::atomic<unsigned> write_{ 0 }, read_{ 0 }, base_{ 0 }, want_{ 0 }, ready_{ 0 }, ended_{ 0 };
    Job jobs_[4];               // written before want_; a stop clears the name
    // this thread only
    SidChip chip_;
    unsigned now_ = 0;
    bool off_ = false, sound_ = false;
    // audio thread only
    unsigned asked_ = 0, cur_ = 0;
    bool  on_ = false, open_ = false, filled_ = false;
    float fade_ = 0.0f, held_ = 0.0f;
    int64_t taken_ = 0;
};

} // namespace trk

#endif

// sid_worker.h - WaveChip64 2.10: the thread behind the SID page.
//
// 2.13: MIDI files, too (midi_convert.h): the same list, the same buttons, one or two pattern files.
//
// Finds .sid files (folder "WaveChip64 SID" at the top of every drive, and the top of a stick or card),
// converts one tune or all tunes of a file (sid_convert.h), cuts a converted tune again when only a
// setting changed, and writes all converted tunes as pattern files.
//
// The audio thread only sends requests and reads finished results: request...() while !busy(), then
// poll() until it answers. What the worker writes while it is busy (tunes, texts) is not read before
// poll() has answered. It has its own thread, so LOAD and SAVE on TRACKER work during a long conversion.

#ifndef WAVECHIP64_SID_WORKER_H
#define WAVECHIP64_SID_WORKER_H

#include "mpc_plugin.h"
#include "pattern_file.h"
#include "sid_convert.h"
#include "midi_convert.h"

#include <mutex>

#if !defined(_WIN32)
  #include <pthread.h>
  #include <sched.h>
  #include <sys/resource.h>
  #include <sys/syscall.h>
  #include <unistd.h>
#endif

namespace trk {

// one file of the list
struct SidItem
{
    char name[32] = {};              // the file name without .sid, "_" as space
    char author[24] = {};
    int  songs = 1, start = 1;
    bool rsid = false, ntsc = false, c8580 = false;
    bool midi = false;               // 2.13
    int  tracks = 0;
};

// the settings of the page that do not need the tune to be played again
struct SidSet
{
    int  rpb = 0;                    // 0 = as measured
    int  speed = 0;                  // 1/100 frames per row, 0 = as measured
    bool loopAuto = true;
    int  loop = 0;
    int  from = 1, to = 0;           // bars; to 0 = the end
    bool trim = true, offs = true, c8580 = false;
    bool voice[4] = { true, true, true, true };   // the fourth: the digis
    // 2.13: a MIDI file (it uses rpb, from and to as well)
    bool midi = false, arp = true, fill = true, drums = true, bends = true;
    int  voices = 3;
    bool operator==(const SidSet& b) const
    {
        for (int k = 0; k < 4; ++k) if (voice[k] != b.voice[k]) return false;
        return rpb == b.rpb && speed == b.speed && loopAuto == b.loopAuto && loop == b.loop && from == b.from && to == b.to
            && trim == b.trim && offs == b.offs && c8580 == b.c8580
            && midi == b.midi && arp == b.arp && fill == b.fill && drums == b.drums && bends == b.bends && voices == b.voices;
    }
};

// what became of one tune
struct SidTune
{
    enum { kNone, kOk, kFailed, kSkipped };
    int  state = kNone;
    int  patterns = 0, bars = 0, bpm100 = 0, instruments = 0, digis = 0, loop = 0;
    int  rpb0 = 0, speed0 = 0;       // as measured (speed in 1/100 frames per row)
    char error[32] = {};
    int  notes = 0, heard = 0;       // 2.13, MIDI: notes in the file, percent of them in the result
    int  who[6] = {};                // midic::Who of each voice
};

// 2.13: a MIDI file that has been read: what CONVERT, a changed setting and PLAY need
struct MidiFile
{
    midic::Song song;
    std::vector<midic::Source> sources;
    midic::Grids grids;
    bool read(const midic::Bytes& file, const std::function<bool()>& go)
    {
        song = midic::parse(file, go);
        if (!song.error.empty()) return false;
        sources = midic::sources(song);
        grids = midic::suggest(song, std::any_of(sources.begin(), sources.end(), [](const midic::Source& s) { return s.drums; }));
        return true;
    }
    int rpb(const SidSet& s) const { return s.rpb > 0 ? s.rpb : grids.rpb; }
    midic::Result make(const SidSet& s, const char* title, const std::function<bool()>& go) const
    {
        std::vector<midic::Source> src = sources;
        midic::assign(src, s.voices);
        for (midic::Source& x : src) if ((!s.fill && x.voice < 0) || (!s.drums && x.drums)) x.voice = 0;
        midic::Options o;
        o.voices = s.voices; o.rpb = rpb(s); o.fromBar = std::max(1, s.from); o.toBar = s.to > 0 ? std::max(s.to, o.fromBar) : 0;
        o.arp = s.arp; o.bends = s.bends; o.title = title;
        for (const midic::Fit& f : grids.f) if (f.rpb == o.rpb) o.offset = f.off;
        return midic::convert(song, src, o, go);
    }
};

class SidWorker
{
public:
    static constexpr int kMaxFiles = 256, kMaxTunes = 64;
    static constexpr double kEffectSeconds = 6.0;   // "all": a tune that ends before this is a sound effect
    enum Result { kIdle, kConverted, kConvertedAll, kRecut, kSaved, kFailed, kStopped };

    SidWorker() = default;
    SidWorker(const SidWorker&) = delete;
    SidWorker& operator=(const SidWorker&) = delete;
    ~SidWorker() { stop(); }

    void start()
    {
        quit_.store(false);
        try { thread_ = std::thread([this] { run(); }); } catch (...) { }
    }
    void stop()
    {
        quit_.store(true);
        cancel_.store(true);
        if (thread_.joinable()) thread_.join();
    }
    static std::string folderName() { return "WaveChip64 SID"; }

    // ---- audio thread: the list
    int count() const { return lists_[active_.load(std::memory_order_acquire)].count; }
    const SidItem& item(int i) const
    {
        const List& l = lists_[active_.load(std::memory_order_acquire)];
        return l.items[i >= 0 && i < l.count ? i : 0];
    }
    // true when the list changed: `at` is where the selected file is now (-1: it is gone)
    bool listMoved(int& at)
    {
        const unsigned g = gen_.load(std::memory_order_acquire);
        if (g == seenGen_) return false;
        seenGen_ = g;
        at = moved_.load(std::memory_order_relaxed);
        return true;
    }
    // ---- PLAY's thread (sid_play.h): where the file is; found again by its name if the list changed
    bool pathFor(int file, const char* name, bool midi, std::string& path)
    {
        std::lock_guard<std::mutex> l(entriesLock_);
        for (size_t k = 0; k <= entries_.size(); ++k)
        {
            const size_t i = k == 0 ? (size_t)std::max(0, file) : k - 1;
            if (i < entries_.size() && entries_[i].item.midi == midi && std::strcmp(entries_[i].item.name, name) == 0) { path = entries_[i].path; return true; }
        }
        return false;
    }
    void setSelected(int i) { selected_.store(i, std::memory_order_relaxed); }   // -1 = none

    // ---- audio thread: requests (false: still busy, or nothing to do)
    bool busy() const { return busy_; }
    bool requestConvert(int file, int tune, bool all, int seconds, const SidSet& set)
    {
        if (busy_ || !thread_.joinable() || file < 0 || file >= count()) return false;
        job_.file = file; job_.tune = tune; job_.seconds = seconds; job_.set = set;
        std::memcpy(job_.name, item(file).name, sizeof(job_.name));
        return send(all ? 2 : 1);
    }
    bool requestRecut(const SidSet& set)     // after kConverted: the same tune with other settings
    {
        if (busy_ || !thread_.joinable()) return false;
        job_.set = set;
        return send(3);
    }
    bool requestSaveAll() { return !busy_ && thread_.joinable() && send(4); }
    void cancel() { cancel_.store(true); }
    Result poll()
    {
        const int r = result_.exchange(kIdle, std::memory_order_acq_rel);
        if (r != kIdle) busy_ = false;
        return (Result)r;
    }
    // ---- while busy
    int percent() const { return percent_.load(std::memory_order_relaxed); }
    int nowTune() const { return nowTune_.load(std::memory_order_relaxed); }
    // ---- after poll()
    const SidTune& tune(int t) const { return tunes_[t >= 0 && t < kMaxTunes ? t : 0]; }   // t from 0
    const std::string& text(int t) const { return texts_[t >= 0 && t < kMaxTunes ? t : 0]; }
    const std::string& savedPath(int t) const { return paths_[t >= 0 && t < kMaxTunes ? t : 0]; }   // "" = not saved
    void savedName(int t, char* out, size_t size) const   // "TETRIS 1"
    {
        const std::string& p = savedPath(t);
        const size_t a = p.rfind('/') + 1;
        std::snprintf(out, size, "%.*s", (int)std::max((size_t)4, p.size() - a) - 4, p.c_str() + a);
    }
    int converted() const { return converted_; }     // how many tunes are ready
    int saved() const { return saved_; }
    bool pair() const { return midiParts_ == 2; }    // 2.13: tunes 0 and 1 are the parts A and B of one MIDI file
    const char* error() const { return error_; }

private:
    friend class SidPlayer;
    struct List { int count = 0; SidItem items[kMaxFiles]; };
    struct Entry { std::string path; SidItem item; };
    struct Job { int file = 0, tune = 0, seconds = 0; char name[32] = {}; SidSet set; };

    bool send(int what)
    {
        busy_ = true;
        cancel_.store(false);
        percent_.store(0, std::memory_order_relaxed);
        req_.store(what, std::memory_order_release);
        return true;
    }

    // letters with accents (Latin-1) as plain ones: the pixel font has no others
    static void plain(const std::string& in, char* out, size_t size)
    {
        static const char* const k = "AAAAAAACEEEEIIIIDNOOOOOXOUUUUYTSAAAAAAACEEEEIIIIDNOOOOO-OUUUUYTY";
        size_t n = 0;
        for (char ch : in)
        {
            const uint8_t c = (uint8_t)ch;
            if (n + 1 >= size) break;
            out[n++] = c >= 0xC0 ? k[c - 0xC0] : c == '_' ? ' ' : c >= 32 && c < 127 ? ch : '?';
        }
        out[n] = 0;
    }
    static bool isSid(const std::string& f)
    {
        return f.size() > 4 && f[0] != '.' && FileWorker::sameText(f.substr(f.size() - 4), ".sid");
    }
    static bool isMidi(const std::string& f)
    {
        return f[0] != '.' && ((f.size() > 4 && FileWorker::sameText(f.substr(f.size() - 4), ".mid")) || (f.size() > 5 && FileWorker::sameText(f.substr(f.size() - 5), ".midi")));
    }
    static bool readBytes(const std::string& path, sidc::Bytes& out, size_t most)
    {
        out.clear();
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (f == nullptr) return false;
        uint8_t buf[4096];
        size_t n;
        while (out.size() < most && (n = std::fread(buf, 1, std::min(sizeof(buf), most - out.size()), f)) > 0) out.insert(out.end(), buf, buf + n);
        const bool ok = std::ferror(f) == 0;
        std::fclose(f);
        return ok;
    }

    void makeFolder()   // on the plugin's drive, so a player sees where the files go
    {
        const std::string root = FileWorker::driveRoot();
        if (!root.empty()) FileWorker::makeDir(root + "/" + folderName());
    }
    void scan()
    {
        std::vector<std::string> dirs;
        auto add = [&dirs](const std::string& d) { if (std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d); };
        const std::string root = FileWorker::driveRoot();
        if (!root.empty()) { add(root + "/" + folderName()); add(root); }
#if !defined(_WIN32)
        for (const std::string& d : FileWorker::allDrives())
        {
            std::vector<std::string> f;
            FileWorker::patternDirs(d, f, folderName());
            for (const std::string& x : f) add(x);
            add(d);
        }
#endif
        std::vector<Entry> found;
        for (const std::string& dir : dirs)
        {
            std::vector<std::string> files;
            FileWorker::listDir(dir, files, false);
            for (const std::string& f : files)
            {
                if (quit_.load()) return;
                const bool midi = isMidi(f);
                if ((!midi && !isSid(f)) || (int)found.size() >= kMaxFiles) continue;
                Entry e;
                e.path = dir + "/" + f;
                const auto known = std::find_if(entries_.begin(), entries_.end(), [&e](const Entry& x) { return x.path == e.path; });
                if (known != entries_.end()) { found.push_back(*known); continue; }
                sidc::Bytes head;                       // a new file: its header names the author and the tunes
                if (!readBytes(e.path, head, 1024)) continue;
                if (midi)
                {
                    if (!midic::isMidi(head.data(), head.size(), &e.item.tracks)) continue;
                    e.item.midi = true;
                    plain(f.substr(0, f.rfind('.')), e.item.name, sizeof(e.item.name));
                    found.push_back(e);
                    continue;
                }
                const sidc::Header h = sidc::parseHeader(head.data(), head.size());
                if (!h.ok) continue;                    // not a SID file, or still being copied: looked at again
                plain(f.substr(0, f.size() - 4), e.item.name, sizeof(e.item.name));
                plain(h.author, e.item.author, sizeof(e.item.author));
                e.item.songs = std::min(h.songs, kMaxTunes);
                e.item.start = std::min(h.start, e.item.songs);
                e.item.rsid = h.rsid; e.item.ntsc = h.ntsc; e.item.c8580 = ((h.flags >> 4) & 3) == 2;
                found.push_back(e);
            }
        }
        std::stable_sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return detail::upper(a.item.name) < detail::upper(b.item.name); });
        bool same = found.size() == entries_.size();
        for (size_t i = 0; same && i < found.size(); ++i) same = found[i].path == entries_[i].path;
        if (same) return;
        const int sel = selected_.load(std::memory_order_relaxed);
        int at = -1;
        for (size_t i = 0; i < found.size(); ++i)
            if (sel >= 0 && sel < (int)entries_.size() && found[i].path == entries_[(size_t)sel].path) at = (int)i;
        { std::lock_guard<std::mutex> lk(entriesLock_); entries_ = found; }
        const int next = 1 - active_.load(std::memory_order_relaxed);
        List& l = lists_[next];
        l.count = (int)found.size();
        for (int i = 0; i < l.count; ++i) l.items[i] = found[(size_t)i].item;
        active_.store(next, std::memory_order_release);
        moved_.store(at, std::memory_order_relaxed);
        gen_.fetch_add(1, std::memory_order_release);
    }

    void fail(const char* text) { std::snprintf(error_, sizeof(error_), "%s", text); }

    // the file the request meant: by its place, or by its name if the list changed meanwhile
    const Entry* wanted() const
    {
        const size_t i = (size_t)std::max(0, job_.file);
        auto is = [this](const Entry& e) { return e.item.midi == job_.set.midi && std::strcmp(e.item.name, job_.name) == 0; };
        if (i < entries_.size() && is(entries_[i])) return &entries_[i];
        for (const Entry& e : entries_) if (is(e)) return &e;
        return nullptr;
    }
    sidc::Progress progress(float from, float span)
    {
        sidc::Progress p;
        p.tick = [this, from, span](float f)
        {
            if (f >= 0.0f) percent_.store((int)(100.0f * (from + span * std::min(1.0f, f))), std::memory_order_relaxed);
#if !defined(_WIN32)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));   // leaves room for the MPC's own work
#endif
            return !cancel_.load(std::memory_order_relaxed) && !quit_.load(std::memory_order_relaxed);
        };
        return p;
    }
    static sidc::Options options(const SidSet& s, const char* title)
    {
        sidc::Options o;
        o.rpb = s.rpb; o.speed = s.speed * 0.01; o.loopDetect = s.loopAuto; o.loop = s.loop; o.fromBar = std::max(1, s.from);
        o.toBar = s.to > 0 ? std::max(s.to, o.fromBar) : 0;
        o.trimStart = s.trim; o.noteOffs = s.offs; o.chip8580 = s.c8580;
        for (int k = 0; k < 4; ++k) o.voiceOn[k] = s.voice[k];
        o.title = title;
        return o;
    }
    static double lastSound(const sidc::Analysis& an)
    {
        double t = an.seconds;
        for (const sidc::Event& e : an.dg.events) t = std::max(t, e.end);
        return t;
    }
    // analysis -> text and numbers of tune t; false when it cannot be used (or was stopped)
    bool cut(int t, const char* title, sidc::Progress& pr)
    {
        SidTune& r = tunes_[t];
        sidc::Result res = sidc::convert(*an_, options(job_.set, title), pr);
        if (pr.stopped) return false;
        r.patterns = res.patterns; r.bars = (int)std::ceil(res.bars - 1.0e-6); r.bpm100 = sidc::iround(res.bpm * 100.0);
        r.instruments = res.instruments; r.digis = res.digis; r.loop = res.loop;
        r.rpb0 = sidc::defaultRpb(*an_); r.speed0 = sidc::iround(an_->sp.s * 100.0);
        std::snprintf(r.error, sizeof(r.error), "%s", res.error.c_str());
        r.state = res.error.empty() ? SidTune::kOk : SidTune::kFailed;
        texts_[t].swap(res.text);
        return res.error.empty();
    }
    // plays and analyses tune t (from 0) into an_; false: error_ says why
    bool listen(const sidc::Bytes& file, int t, sidc::Progress& pr)
    {
        an_.reset(new sidc::Analysis());
        sidc::play(file, t + 1, job_.seconds, an_->info, pr);
        if (!an_->info.error.empty()) { fail(an_->info.error.c_str()); return false; }
        sidc::analyse(*an_, pr);
        if (pr.stopped) { fail("STOPPED"); return false; }
        return true;
    }
    void clearTunes()
    {
        for (SidTune& t : tunes_) t = SidTune();
        for (std::string& s : texts_) std::string().swap(s);
        for (std::string& s : paths_) s.clear();
        converted_ = midiParts_ = 0;
        error_[0] = 0;
    }

    // ---- 2.13: MIDI. Part A (or the whole song of 3 voices) is tune 0, part B tune 1.
    std::function<bool()> patience()
    {
        return [this]
        {
#if !defined(_WIN32)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif
            return !cancel_.load(std::memory_order_relaxed) && !quit_.load(std::memory_order_relaxed);
        };
    }
    Result cutMidi(Result good)
    {
        clearTunes();
        const std::function<bool()> go = patience();
        midic::Result res = midi_->make(job_.set, title_, go);
        if (!go()) return kStopped;
        SidTune& a = tunes_[0];
        a.notes = (int)midi_->song.notes.size();
        a.heard = mpc::clamp((int)(res.heard * 100.0 + 0.5), 0, 100);
        a.rpb0 = midi_->grids.rpb;
        a.bpm100 = sidc::iround(res.bpm * 100.0);
        for (int k = 0; k < 6; ++k) a.who[k] = res.who[k];
        for (const midic::Part& p : res.parts)
        {
            a.patterns = std::max(a.patterns, p.patterns);
            a.instruments = std::max(a.instruments, p.instruments);
            a.bars = (int)std::ceil(p.bars - 1.0e-6);
        }
        a.state = res.error.empty() ? SidTune::kOk : SidTune::kFailed;
        std::snprintf(a.error, sizeof(a.error), "%s", res.error.c_str());
        if (!res.error.empty()) { fail(a.error); return kFailed; }
        midiParts_ = converted_ = (int)res.parts.size();
        if (converted_ > 1) tunes_[1] = a;
        for (int k = 0; k < converted_; ++k) texts_[k].swap(res.parts[(size_t)k].text);
        return good;
    }
    Result convertMidi(const Entry& e)
    {
        sidc::Bytes file;
        midi_.reset();
        std::snprintf(title_, sizeof(title_), "%s", e.item.name);
        if (!readBytes(e.path, file, 1024 * 1024)) { fail("FILE NOT FOUND"); return kFailed; }
        nowTune_.store(1);
        const std::function<bool()> go = patience();
        midi_.reset(new MidiFile());
        const bool ok = midi_->read(file, go);
        if (!go()) { midi_.reset(); return kStopped; }
        if (!ok) { fail(midi_->song.error.c_str()); midi_.reset(); return kFailed; }
        return cutMidi(kConverted);
    }

    Result doConvert(bool all)
    {
        clearTunes();
        an_.reset();
        const Entry* e = wanted();
        sidc::Bytes file;
        if (e != nullptr && e->item.midi) return convertMidi(*e);
        midi_.reset();
        if (e == nullptr || !readBytes(e->path, file, 1024 * 1024)) { fail("FILE NOT FOUND"); return kFailed; }
        std::snprintf(title_, sizeof(title_), "%s", e->item.name);
        const int songs = e->item.songs;
        if (!all)
        {
            const int t = std::min(std::max(0, job_.tune), songs - 1);
            nowTune_.store(t + 1);
            sidc::Progress pr = progress(0.0f, 0.95f);
            const bool ok = listen(file, t, pr) && cut(t, tuneTitle(t).c_str(), pr);
            if (pr.stopped) { an_.reset(); return kStopped; }
            if (!ok)
            {
                if (tunes_[t].error[0]) fail(tunes_[t].error);
                else an_.reset();                   // nothing to cut again
                return kFailed;
            }
            converted_ = 1;
            return kConverted;
        }
        for (int t = 0; t < songs; ++t)
        {
            nowTune_.store(t + 1);
            sidc::Progress pr = progress((float)t / (float)songs, 1.0f / (float)songs);
            const std::string title = tuneTitle(t);
            const bool heard = listen(file, t, pr);
            if (pr.stopped) { an_.reset(); clearTunes(); return kStopped; }
            if (!heard || lastSound(*an_) < kEffectSeconds) { tunes_[t].state = SidTune::kSkipped; continue; }
            if (cut(t, title.c_str(), pr)) ++converted_;
            if (pr.stopped) { an_.reset(); clearTunes(); return kStopped; }
        }
        an_.reset();
        if (converted_ == 0) { fail("ONLY SHORT SOUNDS IN THE FILE"); return kFailed; }
        error_[0] = 0;
        return kConvertedAll;
    }
    Result doRecut()
    {
        if (job_.set.midi && midi_) return cutMidi(kRecut);
        if (!an_) { fail("PRESS CONVERT AGAIN"); return kFailed; }
        const int t = an_->info.subtune - 1;
        if (t < 0 || t >= kMaxTunes) { fail("PRESS CONVERT AGAIN"); return kFailed; }
        sidc::Progress pr = progress(1.0f, 0.0f);
        error_[0] = 0;
        paths_[t].clear();
        const bool ok = cut(t, tuneTitle(t).c_str(), pr);
        if (pr.stopped) return kStopped;
        converted_ = ok ? 1 : 0;
        if (!ok) { fail(tunes_[t].error); return kFailed; }
        return kRecut;
    }
    std::string tuneTitle(int t) const { return std::string(title_) + " " + std::to_string(t + 1); }
    static bool writeText(const std::string& path, const std::string& text)
    {
        std::FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "wb");
        if (f == nullptr) return false;
        bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        ok = std::fclose(f) == 0 && ok;
        if (!ok) std::remove(path.c_str());
        return ok;
    }
    // "NIGHT DRIVE.txt", or "NIGHT DRIVE A.txt" and "NIGHT DRIVE B.txt". Files that are there already stay: both
    // new ones get the same number ("NIGHT DRIVE A2", "B2"), so a pair is always seen as one.
    Result saveMidi(const std::string& name)
    {
        for (int k = 1; k <= 99; ++k)
        {
            std::string p[2];
            bool there[2] = { false, false }, fits = true;
            for (int t = 0; t < midiParts_; ++t)
            {
                p[t] = name + (midiParts_ == 2 ? (t == 0 ? " A" : " B") : k > 1 ? " " : "") + (k > 1 ? std::to_string(k) : std::string()) + ".txt";
                if (!mpc::detail::fileExists(p[t])) continue;
                std::string old;
                there[t] = FileWorker::readSmallFile(p[t], old) && old == texts_[t];
                fits = fits && there[t];
            }
            if (!fits) continue;
            for (int t = 0; t < midiParts_; ++t)
            {
                if (!there[t] && !writeText(p[t], texts_[t])) { fail("COULD NOT SAVE"); return kFailed; }
                paths_[t] = p[t];
                ++saved_;
            }
            return kSaved;
        }
        fail("COULD NOT SAVE");
        return kFailed;
    }
    // One folder per SID file, one pattern file per tune: "GRAND PRIX/GRAND PRIX 1.txt" ... (the one tune, or all that
    // were converted). A file that is there already stays: the new one gets a letter.
    Result doSaveAll()
    {
        std::string base = title_;
        for (char& c : base) if (std::strchr("\\/:*?\"<>|", c) != nullptr) c = '-';   // not allowed in names on sticks
        if (base.size() > 24) base.resize(24);
        while (!base.empty() && (base.back() == ' ' || base.back() == '.')) base.pop_back();
        while (!base.empty() && (base[0] == ' ' || base[0] == '.')) base.erase(0, 1);
        if (base.empty()) base = "SID";
        const std::string dir = FileWorker::saveFolder() + "/" + base;
        FileWorker::makeDir(FileWorker::saveFolder());
        FileWorker::makeDir(dir);
        saved_ = 0;
        if (midiParts_ > 0) return saveMidi(dir + "/" + base);
        for (int t = 0; t < kMaxTunes; ++t)
        {
            if (tunes_[t].state != SidTune::kOk) continue;
            const std::string name = dir + "/" + base + " " + std::to_string(t + 1);
            std::string path;
            bool there = false;
            for (int k = 0; k <= 26 && path.empty() && !there; ++k)
            {
                const std::string p = name + (k == 0 ? std::string() : std::string(1, (char)('A' + k - 1))) + ".txt";
                if (!mpc::detail::fileExists(p)) { path = p; break; }
                std::string old;
                there = FileWorker::readSmallFile(p, old) && old == texts_[t];   // saved before, unchanged
                if (there) paths_[t] = p;
            }
            if (there) { ++saved_; continue; }
            if (!writeText(path, texts_[t])) { fail("COULD NOT SAVE"); return kFailed; }
            paths_[t] = path;
            ++saved_;
        }
        return kSaved;
    }

    void run()
    {
#if !defined(_WIN32)
        // an ordinary, patient thread: the audio and the MPC's screen always come first
        sched_param sp;
        std::memset(&sp, 0, sizeof(sp));
        pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
        makeFolder();
        int idleMs = 100000;
        while (!quit_.load(std::memory_order_relaxed))
        {
            const int r = req_.exchange(0, std::memory_order_acq_rel);
            if (r != 0)
            {
                Result res = kFailed;
                try { res = r == 1 ? doConvert(false) : r == 2 ? doConvert(true) : r == 3 ? doRecut() : doSaveAll(); }
                catch (...) { an_.reset(); midi_.reset(); clearTunes(); fail("NOT ENOUGH MEMORY"); res = kFailed; }
                result_.store(res, std::memory_order_release);
                continue;
            }
            if (idleMs >= 2500) { idleMs = 0; try { scan(); } catch (...) { } }   // a stick plugged in, a file copied on
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            idleMs += 20;
        }
    }

    std::thread thread_;
    std::atomic<bool> quit_{ false }, cancel_{ false };
    std::atomic<int> req_{ 0 }, result_{ kIdle }, percent_{ 0 }, nowTune_{ 0 };
    // worker only
    std::vector<Entry> entries_;     // changed under entriesLock_: PLAY's thread looks up paths
    std::mutex entriesLock_;
    std::unique_ptr<sidc::Analysis> an_;
    std::unique_ptr<MidiFile> midi_;
    char title_[32] = {};
    // the list
    List lists_[2];
    std::atomic<int> active_{ 0 }, moved_{ -1 }, selected_{ -1 };
    std::atomic<unsigned> gen_{ 0 };
    // written by the audio thread before req_
    Job job_;
    // written by the worker before result_
    SidTune tunes_[kMaxTunes];
    std::string texts_[kMaxTunes], paths_[kMaxTunes];
    int converted_ = 0, saved_ = 0, midiParts_ = 0;
    char error_[32] = {};
    // audio thread only
    bool busy_ = false;
    unsigned seenGen_ = 0;
};

} // namespace trk

#endif

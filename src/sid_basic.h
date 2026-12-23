// sid_basic.h - WaveChip64 2.12: runs SID files that are BASIC programs (POKE, READ, DATA, FOR ... NEXT).
// By Nuxman, MIT. Own code, written from the language's description; contains nothing of the original ROM.
//
// The program lies in the machine's memory as in the file. step() carries out one statement and says how many
// cycles it takes; the machine (sid_convert.h) lets that time pass, with its interrupts, and then asks for the
// next one. The times are estimates per kind of work (kCost), tuned on the playing times the HVSC lists.
// A POKE is handed back (poke()) and written when its time has passed.
//
// The PC converter in Content/Converter has the same code in JavaScript. Change both or neither.

#ifndef WAVECHIP64_SID_BASIC_H
#define WAVECHIP64_SID_BASIC_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sidc {

class Basic
{
public:
    enum Work { wStatement, wChar, wDigit, wVar, wVarStep, wAdd, wMul, wDiv, wCompare, wLogic, wPower, wFunc, wPoke, wNext, wFor,
                wLineStep, wRead, wSkip, wArray, wLet, wString, wRnd, wPrint, kNumWork };
    static const int* costs()
    {
        static const int c[kNumWork] = { 236, 40, 1072, 183, 35, 750, 2140, 2011, 42, 383, 10000, 38, 673, 830, 1307, 5, 51, 21, 982, 105, 852, 1637, 225 };
        return c;
    }
    std::function<int(int)> peek;
    std::function<void(int, int)> ram;       // writes the memory below the I/O area at once
    int64_t work[kNumWork] = {};

    void start()
    {
        vars_.clear(); arrays_.clear(); fns_.clear(); frames_.clear();
        base_ = 0x0801; data_ = base_ - 1; line_ = -1; pokeAt_ = -1; sys_ = -1; on_ = true;
        nextLine(base_);
    }
    bool running() const { return on_; }
    // after step(): what is to happen when its time is over
    bool takePoke(int& a, int& v) { if (pokeAt_ < 0) return false; a = pokeAt_; v = pokeV_; pokeAt_ = -1; return true; }
    int  takeSys() { const int a = sys_; sys_ = -1; return a; }

    // one statement; the cycles it takes
    int step()
    {
        for (int k = 0; k < kNumWork; ++k) now_[k] = 0;
        ++now_[wStatement];
        bad_ = false; depth_ = 0;
        statement();
        if (bad_) on_ = false;
        const int* c = costs();
        int64_t n = 0;
        for (int k = 0; k < kNumWork; ++k) { work[k] += now_[k]; n += (int64_t)now_[k] * c[k]; }
        return (int)std::min<int64_t>(std::max<int64_t>(n, 50), 2000000);
    }

private:
    enum Tok { END = 128, FOR, NEXT, DATA, INPUTN, INPUT, DIM, READ, LET, GOTO, RUN, IF, RESTORE, GOSUB, RETURN, REM, STOP, ON, WAIT, LOAD,
               SAVE, VERIFY, DEF, POKE, PRINTN, PRINT, CONT, LIST, CLR, CMD, SYS, OPEN, CLOSE, GET, NEW, TAB, TO, FN, SPC, THEN, NOT, STEP,
               PLUS, MINUS, MUL, DIV, POW, AND, OR, GREATER, EQUAL, LESS, SGN, INT, ABS, USR, FRE, POS, SQR, RND, LOG, EXP, COS, SIN, TAN,
               ATN, PEEK, LEN, STRS, VAL, ASC, CHRS, LEFTS, RIGHTS, MIDS, GO, PI = 255 };
    struct Val { bool str = false; double n = 0; std::string s; };
    struct Var { int name = 0; Val v; };
    struct Arr { int name = 0; std::vector<int> dim; std::vector<Val> v; };
    struct Fun { int name = 0, at = 0; int arg = 0; };
    struct Frame { bool loop = false; int name = 0; double to = 0, step = 1; int at = 0, line = 0; };

    std::vector<Var> vars_; std::vector<Arr> arrays_; std::vector<Fun> fns_; std::vector<Frame> frames_;
    int now_[kNumWork] = {};
    int base_ = 0x0801, p_ = 0, line_ = -1, data_ = 0, pokeAt_ = -1, pokeV_ = 0, sys_ = -1, depth_ = 0;
    bool on_ = false, bad_ = false;
    uint32_t seed_ = 0x2545F491;

    void fail() { bad_ = true; }
    int  raw(int a) const { return a >= 0 && a < 65536 ? peek(a) : 0; }
    int  word(int a) const { return raw(a) | (raw(a + 1) << 8); }
    // text pointer: at a character that is no space
    int  cur() { while (raw(p_) == 32) { ++p_; ++now_[wChar]; } return raw(p_); }
    int  take() { const int c = cur(); if (c) { ++p_; ++now_[wChar]; } return c; }
    bool eat(int c) { if (cur() != c) return false; take(); return true; }
    void need(int c) { if (!eat(c)) fail(); }
    bool ended() { const int c = cur(); return c == 0 || c == ':'; }
    static bool letter(int c) { return c >= 'A' && c <= 'Z'; }
    static bool digit(int c) { return c >= '0' && c <= '9'; }

    void nextLine(int a)                    // a: address of a line's link
    {
        if (word(a) < 256) { on_ = false; return; }
        line_ = a; p_ = a + 4;
    }
    void skipStatement() { bool q = false; for (;; ++p_) { const int c = raw(p_); if (!c || (c == ':' && !q)) return; if (c == '"') q = !q; ++now_[wSkip]; } }
    void skipLine() { while (raw(p_)) { ++p_; ++now_[wSkip]; } }
    int  number() { int n = 0; while (digit(cur()) && n < 64000) n = n * 10 + take() - '0'; return n; }
    void jump(int n)
    {
        int a = base_;
        if (line_ >= 0 && n > word(line_ + 2)) a = word(line_);     // forward: from the next line on
        for (int k = 0; k < 20000 && word(a) >= 256; ++k) { ++now_[wLineStep]; const int l = word(a + 2); if (l == n) { line_ = a; p_ = a + 4; return; } if (l > n) break; a = word(a); }
        fail();
    }

    // ------------------------------------------------------------ variables
    int name()                              // two letters, the kind ($ %) and whether an array follows
    {
        if (!letter(cur())) { fail(); return 0; }
        int n = take(), second = 0;
        while (letter(cur()) || digit(cur())) { const int c = take(); if (!second) second = c; }
        n = n * 256 + second;
        if (eat('$')) n |= 1 << 16; else if (eat('%')) n |= 1 << 17;
        return n;
    }
    static bool isStr(int n) { return (n >> 16 & 1) != 0; }
    Val& var(int n)
    {
        ++now_[wVar];
        for (size_t i = 0; i < vars_.size(); ++i) { ++now_[wVarStep]; if (vars_[i].name == n) return vars_[i].v; }
        Var v; v.name = n; v.v.str = isStr(n);
        vars_.push_back(v);
        return vars_.back().v;
    }
    static Val none() { Val v; v.str = false; return v; }
    Arr* array(int n) { for (Arr& a : arrays_) if (a.name == n) return &a; return nullptr; }
    void dim(int n, const std::vector<int>& d)
    {
        size_t k = 1;
        for (int x : d) { if (x < 0 || x > 32767 || k > 65536) { fail(); return; } k *= (size_t)(x + 1); }
        if (k > 65536 || arrays_.size() > 500) { fail(); return; }
        Arr a; a.name = n; a.dim = d; a.v.resize(k); for (Val& v : a.v) v.str = isStr(n);
        arrays_.push_back(a);
    }
    std::vector<int> indexes() { std::vector<int> d; need('('); do { d.push_back((int)std::floor(num())); } while (!bad_ && eat(',')); need(')'); return d; }
    // where a value lives; array element or plain variable
    Val* place(int& n)
    {
        n = name();
        if (bad_) return nullptr;
        if (cur() != '(') return &var(n);
        const std::vector<int> d = indexes();
        if (bad_) return nullptr;
        ++now_[wArray];
        if (array(n) == nullptr) dim(n, std::vector<int>(d.size(), 10));
        Arr* a = array(n);
        if (a == nullptr || a->dim.size() != d.size()) { fail(); return nullptr; }
        size_t k = 0;
        for (size_t i = d.size(); i-- > 0;) { if (d[i] < 0 || d[i] > a->dim[i]) { fail(); return nullptr; } k = k * (size_t)(a->dim[i] + 1) + (size_t)d[i]; }
        return &a->v[k];
    }
    void store(Val* to, int n, const Val& v)
    {
        if (bad_ || to == nullptr) return;
        if (v.str != isStr(n)) { fail(); return; }
        *to = v;
        if (n >> 17 & 1) to->n = std::floor(v.n);
    }

    // ------------------------------------------------------------ expressions
    double num() { const Val v = expr(0); if (v.str) fail(); return v.n; }
    int    integer(int lo, int hi) { const double x = num(); if (!(x > lo - 1.0 && x < hi + 1.0)) { fail(); return 0; } return (int)x; }
    static Val val(double x) { Val v; v.n = x; return v; }
    static Val val(const std::string& s) { Val v; v.str = true; v.s = s.substr(0, 255); return v; }
    double constant()
    {
        double n = 0, f = 0.1; bool dot = false;
        for (;;)
        {
            const int c = cur();
            if (digit(c)) { take(); ++now_[wDigit]; if (dot) { n += (c - '0') * f; f *= 0.1; } else n = n * 10 + (c - '0'); }
            else if (c == '.' && !dot) { take(); dot = true; }
            else if (c == 'E')
            {
                take();
                bool minus = false;
                if (eat(MINUS) || eat('-')) minus = true; else if (!eat(PLUS)) eat('+');
                int e = 0; while (digit(cur()) && e < 100) e = e * 10 + take() - '0';
                return n * std::pow(10.0, minus ? -e : e);
            }
            else return n;
        }
    }
    Val expr(int level)                     // 0 OR, 1 AND, 2 NOT, 3 compare, 4 + -, 5 * /, 6 sign, 7 power
    {
        if (bad_ || depth_ > 200) { fail(); return none(); }
        struct Deep { int& d; explicit Deep(int& x) : d(x) { ++d; } ~Deep() { --d; } } deep(depth_);
        if (level == 2) { if (eat(NOT)) { ++now_[wLogic]; const Val v = expr(2); if (v.str) fail(); return val(-std::floor(v.n) - 1); } return expr(3); }
        if (level == 6) { if (eat(MINUS)) { const Val v = expr(6); if (v.str) fail(); return val(-v.n); } if (eat(PLUS)) return expr(6); return expr(7); }
        if (level == 7)
        {
            Val a = atom();
            while (!bad_ && eat(POW)) { ++now_[wPower]; const Val b = cur() == MINUS ? expr(6) : atom(); if (a.str || b.str) { fail(); break; } a.n = std::pow(a.n, b.n); if (!std::isfinite(a.n)) fail(); }
            return a;
        }
        Val a = expr(level + 1);
        while (!bad_)
        {
            const int c = cur();
            if (level <= 1)
            {
                if (c != (level ? AND : OR)) break;
                take(); ++now_[wLogic];
                const Val b = expr(level + 1);
                if (a.str || b.str || std::fabs(a.n) > 32768 || std::fabs(b.n) > 32768) { fail(); break; }
                const int x = (int)std::floor(a.n), y = (int)std::floor(b.n);
                a = val((double)(level ? x & y : x | y));
            }
            else if (level == 3)
            {
                int m = 0;
                for (int k = cur(); k >= GREATER && k <= LESS; k = cur()) { m |= k == GREATER ? 1 : k == EQUAL ? 2 : 4; take(); }
                if (!m) break;
                ++now_[wCompare];
                const Val b = expr(4);
                if (a.str != b.str) { fail(); break; }
                const int r = a.str ? (a.s > b.s ? 1 : a.s == b.s ? 2 : 4) : (a.n > b.n ? 1 : a.n == b.n ? 2 : 4);
                a = val(m & r ? -1.0 : 0.0);
            }
            else if (level == 4)
            {
                if (c != PLUS && c != MINUS) break;
                take();
                const Val b = expr(5);
                if (a.str != b.str || (a.str && c == MINUS)) { fail(); break; }
                if (a.str) { ++now_[wString]; a = val(a.s + b.s); }
                else { ++now_[wAdd]; a = val(c == PLUS ? a.n + b.n : a.n - b.n); }
            }
            else
            {
                if (c != MUL && c != DIV) break;
                take(); ++now_[c == MUL ? wMul : wDiv];
                const Val b = expr(6);
                if (a.str || b.str || (c == DIV && b.n == 0)) { fail(); break; }
                a = val(c == MUL ? a.n * b.n : a.n / b.n);
                if (!std::isfinite(a.n)) fail();
            }
        }
        return a;
    }
    Val atom()
    {
        const int c = cur();
        if (digit(c) || c == '.') return val(constant());
        if (c == '"')
        {
            std::string s;
            ++p_;
            while (raw(p_) && raw(p_) != '"') { s += (char)raw(p_++); ++now_[wSkip]; }
            if (raw(p_)) ++p_;
            ++now_[wString];
            return val(s);
        }
        if (c == '(') { take(); const Val v = expr(0); need(')'); return v; }
        if (c == PI) { take(); return val(3.14159265); }
        if (letter(c))
        {
            const int at = p_, chars = now_[wChar], n = name();
            if (cur() != '(')
            {
                const int two = n & 0xFFFF;
                if (two == 'T' * 256 + 'I') { const double t = raw(0xA0) * 65536.0 + raw(0xA1) * 256 + raw(0xA2); ++now_[wFunc]; return isStr(n) ? val(clock(t)) : val(t); }
                if (two == 'S' * 256 + 'T' && !isStr(n)) return val(0.0);
                return var(n);
            }
            p_ = at; now_[wChar] = chars;
            int k = 0;
            const Val* v = place(k);
            return v ? *v : none();
        }
        if (c == FN) { take(); return call(); }
        if (c < SGN || c > MIDS) { fail(); return none(); }
        take(); ++now_[wFunc];
        need('(');
        const Val a = expr(0);
        if (c >= LEFTS)
        {
            ++now_[wString];
            need(',');
            const int n = integer(0, 255);
            int m = 255;
            if (c == MIDS && eat(',')) m = integer(0, 255);
            need(')');
            if (!a.str) fail();
            if (bad_) return none();
            const int len = (int)a.s.size();
            if (c == LEFTS) return val(a.s.substr(0, (size_t)n));
            if (c == RIGHTS) return val(a.s.substr((size_t)std::max(0, len - n)));
            if (n < 1) { fail(); return none(); }
            return val(n > len ? std::string() : a.s.substr((size_t)(n - 1), (size_t)m));
        }
        need(')');
        const bool wantsStr = c == LEN || c == VAL || c == ASC;
        if (c != FRE && c != POS && a.str != wantsStr) fail();
        if (bad_) return none();
        const double x = a.n;
        switch (c)
        {
            case SGN: return val(x > 0 ? 1.0 : x < 0 ? -1.0 : 0.0);
            case INT: return val(std::floor(x));
            case ABS: return val(std::fabs(x));
            case FRE: return val(30000.0);
            case POS: case USR: return val(0.0);
            case SQR: ++now_[wPower]; if (x < 0) fail(); return val(x < 0 ? 0 : std::sqrt(x));
            case RND: ++now_[wRnd]; if (x < 0) seed_ = (uint32_t)(int64_t)(x * 1000) | 1; seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5; return val(seed_ / 4294967296.0);
            case LOG: ++now_[wPower]; if (x <= 0) { fail(); return none(); } return val(std::log(x));
            case EXP: ++now_[wPower]; if (x > 88) { fail(); return none(); } return val(std::exp(x));
            case COS: ++now_[wPower]; return val(std::cos(x));
            case SIN: ++now_[wPower]; return val(std::sin(x));
            case TAN: ++now_[wPower]; return val(std::tan(x));
            case ATN: ++now_[wPower]; return val(std::atan(x));
            case PEEK: if (!(x >= 0 && x < 65536)) { fail(); return none(); } return val((double)raw((int)x));
            case LEN: return val((double)a.s.size());
            case ASC: if (a.s.empty()) { fail(); return none(); } return val((double)(uint8_t)a.s[0]);
            case CHRS: ++now_[wString]; if (!(x >= 0 && x < 256)) { fail(); return none(); } return val(std::string(1, (char)(int)x));
            case STRS: ++now_[wString]; return val(text(x));
            case VAL: ++now_[wString]; return val(value(a.s));
            default: fail(); return none();
        }
    }
    static std::string text(double x)
    {
        const std::string sign = x < 0 ? "-" : " ";
        x = std::fabs(x);
        if (x >= 1e9 || x != std::floor(x)) { x = std::floor(x * 1e6 + 0.5); std::string s = std::to_string((int64_t)std::min(x, 9e17)); while (s.size() < 7) s = "0" + s; std::string r = s.substr(0, s.size() - 6), f = s.substr(s.size() - 6); while (!f.empty() && f.back() == '0') f.pop_back(); if (r == "0") r.clear(); return sign + r + (f.empty() ? "" : "." + f); }
        return sign + std::to_string((int64_t)x);
    }
    static double value(const std::string& s)
    {
        double n = 0, f = 0.1; bool dot = false, minus = false, any = false;
        for (char ch : s)
        {
            if (ch == ' ') continue;
            if (!any && (ch == '-' || ch == '+')) { minus = ch == '-'; any = true; continue; }
            any = true;
            if (digit(ch)) { if (dot) { n += (ch - '0') * f; f *= 0.1; } else n = n * 10 + (ch - '0'); }
            else if (ch == '.' && !dot) dot = true;
            else break;
        }
        return minus ? -n : n;
    }
    static std::string clock(double t)
    {
        const int s = (int)(t / 60), v[3] = { s / 3600 % 24, s / 60 % 60, s % 60 };
        std::string r;
        for (int x : v) { r += (char)('0' + x / 10); r += (char)('0' + x % 10); }
        return r;
    }
    Val call()                              // FN name(argument)
    {
        const int n = name();
        need('(');
        const Val a = expr(0);
        need(')');
        const Fun* f = nullptr;
        for (const Fun& x : fns_) if (x.name == n) f = &x;
        if (f == nullptr || a.str) fail();
        if (bad_) return none();
        const int arg = f->arg, back = p_;
        const Val old = var(arg);
        var(arg) = a;
        p_ = f->at;
        const Val r = expr(0);
        p_ = back;
        var(arg) = old;
        return r;
    }

    // ------------------------------------------------------------ statements
    void let()
    {
        int n = 0;
        const int at = p_, chars = now_[wChar];
        n = name();
        if (cur() == '(') { p_ = at; now_[wChar] = chars; Val* to = place(n); need(EQUAL); if (bad_) return; const Val v = expr(0); ++now_[wLet]; store(to, n, v); return; }
        need(EQUAL);
        if (bad_) return;
        const Val v = expr(0);
        ++now_[wLet];
        if (bad_) return;
        if ((n & 0xFFFF) == 'T' * 256 + 'I')
        {
            if (!isStr(n) || !v.str || v.s.size() != 6) { fail(); return; }
            const double s = value(v.s.substr(0, 2)) * 3600 + value(v.s.substr(2, 2)) * 60 + value(v.s.substr(4, 2));
            const int t = (int)(s * 60);
            ram(0xA0, t >> 16 & 255); ram(0xA1, t >> 8 & 255); ram(0xA2, t & 255);
            return;
        }
        store(&var(n), n, v);
    }
    // the next item of the DATA lines, as text
    bool item(std::string& s, bool& quoted)
    {
        s.clear(); quoted = false;
        int a = data_, link = dataLine_;
        if (a < base_) { a = base_ + 4; link = base_; if (word(base_) < 256) return false; }
        else if (raw(a) == ',') { ++a; return readItem(a, link, s, quoted); }
        for (int guard = 0; guard < 70000; ++guard)          // look for the next DATA
        {
            int c = raw(a);
            while (c == 32 || c == ':') c = raw(++a);
            if (c == 0) { link = word(link); if (word(link) < 256) return false; a = link + 4; now_[wSkip] += 4; continue; }
            if (c == DATA) { ++a; return readItem(a, link, s, quoted); }
            bool q = false;
            for (;; ++a) { c = raw(a); if (!c || (c == ':' && !q)) break; if (c == '"') q = !q; ++now_[wSkip]; }
        }
        return false;
    }
    int dataLine_ = 0;
    bool readItem(int a, int link, std::string& s, bool& quoted)
    {
        while (raw(a) == 32) ++a;
        if (raw(a) == '"') { quoted = true; ++a; while (raw(a) && raw(a) != '"') { s += (char)raw(a++); ++now_[wSkip]; } if (raw(a)) ++a; while (raw(a) == 32) ++a; }
        else while (raw(a) && raw(a) != ',' && raw(a) != ':') { s += (char)raw(a++); ++now_[wChar]; }
        data_ = a; dataLine_ = link;
        return true;
    }
    void read()
    {
        do
        {
            int n = 0;
            Val* to = place(n);
            if (bad_) return;
            std::string s; bool quoted = false;
            ++now_[wRead];
            if (!item(s, quoted)) { fail(); return; }
            if (isStr(n)) { store(to, n, val(s)); continue; }
            // a number: the text of the item goes through the same reader as the program
            for (char& ch : s) { if ((uint8_t)ch == MINUS) ch = '-'; if ((uint8_t)ch == PLUS) ch = '+'; now_[wDigit] += digit(ch); }
            double x = value(s);
            const size_t e = s.find('E');
            if (e != std::string::npos) x *= std::pow(10.0, value(s.substr(e + 1)));
            for (char ch : s) if (!digit(ch) && ch != ' ' && ch != '.' && ch != '-' && ch != '+' && ch != 'E') { fail(); return; }
            store(to, n, val(x));
        } while (!bad_ && eat(','));
    }
    void loopStart()
    {
        const int n = name();
        need(EQUAL);
        Frame f;
        f.loop = true; f.name = n;
        const double from = num();
        need(TO);
        f.to = num();
        if (eat(STEP)) f.step = num();
        if (bad_ || isStr(n)) { fail(); return; }
        ++now_[wFor];
        var(n).n = from;
        for (size_t i = frames_.size(); i-- > 0 && frames_[i].loop;) if (frames_[i].name == n) { frames_.resize(i); break; }
        if (frames_.size() > 40) { fail(); return; }
        f.at = p_; f.line = line_;
        frames_.push_back(f);
    }
    void loopNext()
    {
        do
        {
            const int n = ended() ? 0 : name();
            if (bad_) return;
            if (n) var(n);
            while (!frames_.empty() && frames_.back().loop && n && frames_.back().name != n) frames_.pop_back();
            if (frames_.empty() || !frames_.back().loop) { fail(); return; }
            const Frame f = frames_.back();
            ++now_[wNext];
            const int seen = now_[wVar], steps = now_[wVarStep];
            double& x = var(f.name).n;             // its place is remembered: no search
            now_[wVar] = seen; now_[wVarStep] = steps;
            x += f.step;
            const bool over = f.step > 0 ? x > f.to : f.step < 0 ? x < f.to : x == f.to;
            if (!over) { p_ = f.at; line_ = f.line; return; }
            frames_.pop_back();
        } while (eat(','));
    }
    void gosub(int line, int back) { if (frames_.size() > 60) { fail(); return; } Frame f; f.at = back; f.line = line_; frames_.push_back(f); jump(line); }
    void statement()
    {
        // on to the next statement
        while (raw(p_) == 32 || raw(p_) == ':') ++p_;
        if (raw(p_) == 0) { nextLine(word(line_)); return; }
        const int c = cur();
        if (letter(c)) { let(); finish(); return; }
        take();
        switch (c)
        {
            case LET: let(); break;
            case END: case STOP: case NEW: case LOAD: case CONT: on_ = false; return;
            case FOR: loopStart(); break;
            case NEXT: loopNext(); break;
            case DATA: skipStatement(); return;
            case REM: skipLine(); return;
            case READ: read(); break;
            case RESTORE: data_ = base_ - 1; break;
            case POKE:
            {
                const int a = integer(0, 65535);
                need(',');
                const int v = integer(0, 255);
                ++now_[wPoke];
                if (!bad_) { pokeAt_ = a; pokeV_ = v; }
                break;
            }
            case GOTO: jump(number()); return;
            case GO: need(TO); jump(number()); return;
            case GOSUB: { const int n = number(); skipStatement(); gosub(n, p_); return; }
            case RETURN:
                while (!frames_.empty() && frames_.back().loop) frames_.pop_back();
                if (frames_.empty()) { fail(); return; }
                p_ = frames_.back().at; line_ = frames_.back().line;
                frames_.pop_back();
                return;
            case IF:
            {
                const Val v = expr(0);
                if (bad_) return;
                if (cur() != GOTO) need(THEN);
                if (v.str ? v.s.empty() : v.n == 0) { skipLine(); return; }
                if (eat(GOTO) || digit(cur())) jump(number());
                return;                     // what follows is the next statement
            }
            case ON:
            {
                const int k = integer(0, 255), what = take();
                if (what != GOTO && what != GOSUB) { fail(); return; }
                int hit = -1, i = 0;
                do { const int n = number(); if (++i == k) hit = n; } while (eat(','));
                if (bad_ || hit < 0) break;
                if (what == GOTO) jump(hit); else gosub(hit, p_);
                return;
            }
            case DIM:
                do { const int n = name(); if (cur() == '(') { const std::vector<int> d = indexes(); if (!bad_) { if (array(n)) fail(); else dim(n, d); } } else var(n); } while (!bad_ && eat(','));
                break;
            case DEF:
            {
                need(FN);
                Fun f; f.name = name();
                need('('); f.arg = name(); need(')'); need(EQUAL);
                if (bad_) return;
                f.at = p_;
                for (size_t i = 0; i < fns_.size(); ++i) if (fns_[i].name == f.name) { fns_.erase(fns_.begin() + (long)i); break; }
                fns_.push_back(f);
                skipStatement();
                return;
            }
            case WAIT:
            {
                const int back = p_ - 1, a = integer(0, 65535);
                need(',');
                const int m = integer(0, 255), x = eat(',') ? integer(0, 255) : 0;
                if (!bad_ && ((raw(a) ^ x) & m) == 0) { p_ = back; return; }     // not yet: the same statement again
                break;
            }
            case SYS: { const int a = integer(0, 65535); if (!bad_) sys_ = a; skipStatement(); return; }
            case GET:                       // nobody presses a key
                if (cur() == '#') { skipStatement(); return; }
                do { int n = 0; Val* to = place(n); if (!bad_) store(to, n, isStr(n) ? val(std::string()) : val(0.0)); } while (!bad_ && eat(','));
                break;
            case PRINT: case '?': case PRINTN: case CMD:
                while (!ended() && !bad_)
                {
                    const int k = cur();
                    if (k == ';' || k == ',' || k == '#') { take(); continue; }
                    if (k == TAB || k == SPC) { take(); num(); need(')'); continue; }
                    const Val v = expr(0);
                    now_[wPrint] += (int)(v.str ? v.s.size() : 4);
                }
                ++now_[wPrint];
                break;
            case RUN: { const bool line = digit(cur()); const int n = line ? number() : 0; vars_.clear(); arrays_.clear(); fns_.clear(); frames_.clear(); data_ = base_ - 1; line_ = -1; if (line) jump(n); else nextLine(base_); return; }
            case CLR: vars_.clear(); arrays_.clear(); fns_.clear(); frames_.clear(); data_ = base_ - 1; break;
            case INPUT: case INPUTN: case OPEN: case CLOSE: case SAVE: case VERIFY: case LIST: skipStatement(); return;
            default: fail(); return;
        }
        finish();
    }
    void finish() { if (!bad_ && !ended()) fail(); }
};

} // namespace sidc

#endif

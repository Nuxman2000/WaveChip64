// sid_convert.h - WaveChip64 2.10: a .sid file becomes a tracker song, on the MPC itself.
// By Nuxman, MIT. Own code: the same steps, in the same order, as the PC converter in
// Content/Converter ("MIDI and SID to WaveChip64.html"). Change both or neither: the test compares
// their output text.
//
//   parseHeader   the PSID/RSID header (names, number of tunes, chip, PAL/NTSC)
//   Machine       runs the tune's own code: 6502, two CIA timers, raster interrupt. No sound is made:
//                 the values written to the sound chip are logged after every player call
//   analyse       log -> notes per voice, instruments (envelope + wave table), rows, digis
//   convert       notes on the row grid, cut to the bars wanted, loop, song text (pattern_file.h reads it)
//
// Everything here allocates and takes seconds: only for a worker thread, never for process().

#ifndef WAVECHIP64_SID_CONVERT_H
#define WAVECHIP64_SID_CONVERT_H

#include <algorithm>
#include <deque>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "sid_basic.h"

namespace sidc {

typedef std::vector<uint8_t> Bytes;

// lets the caller show how far it is and stop it. tick() is called every few milliseconds.
struct Progress
{
    std::function<bool(float)> tick;        // 0..1; false = stop
    bool stopped = false;
    void at(float f) { if (!stopped && tick && !tick(f)) stopped = true; }
};

inline double roundJs(double x) { return std::floor(x + 0.5); }
inline int iround(double x) { return (int)roundJs(x); }

// ---------------------------------------------------------------- header

struct Header
{
    bool ok = false, rsid = false, ntsc = false;
    int ver = 0, load = 0, init = 0, play = 0, songs = 1, start = 1, flags = 0;
    uint32_t speed = 0;
    std::string name, author, released;     // Latin-1, as in the file
    size_t dataAt = 0;
};

inline Header parseHeader(const uint8_t* u, size_t n)
{
    Header h;
    if (n < 0x76 || (std::memcmp(u, "PSID", 4) != 0 && std::memcmp(u, "RSID", 4) != 0)) return h;
    auto w = [u](int o) { return (u[o] << 8) | u[o + 1]; };
    auto txt = [u](int o) {
        std::string t;
        for (int i = o; i < o + 32 && u[i]; ++i) t += (char)u[i];
        while (!t.empty() && ((uint8_t)t.back() <= 32 || (uint8_t)t.back() == 0xA0)) t.pop_back();
        size_t a = 0;
        while (a < t.size() && ((uint8_t)t[a] <= 32 || (uint8_t)t[a] == 0xA0)) ++a;
        return t.substr(a);
    };
    h.rsid = u[0] == 'R';
    h.ver = w(4);
    h.dataAt = (size_t)w(6);
    h.load = w(8); h.init = w(10); h.play = w(12);
    h.songs = std::max(1, w(14)); h.start = std::max(1, w(16));
    if (h.songs > 256) h.songs = 256;
    h.speed = ((uint32_t)u[18] << 24) | ((uint32_t)u[19] << 16) | ((uint32_t)u[20] << 8) | u[21];
    h.name = txt(22); h.author = txt(54); h.released = txt(86);
    h.flags = h.ver >= 2 && n >= 120 ? w(118) : 0;
    h.ntsc = ((h.flags >> 2) & 3) == 2;
    if (h.dataAt + 2 > n) return h;
    if (h.load == 0) { h.load = u[h.dataAt] | (u[h.dataAt + 1] << 8); h.dataAt += 2; }
    h.ok = true;
    return h;
}

// ---------------------------------------------------------------- the log of a run

struct Tick { double t; uint8_t regs[25]; uint8_t edge[3]; };
struct Run  { int pc, a, b; double c0, c1; int w0, w1; };   // a stretch of rising addresses one instruction read
struct Info
{
    std::string error;
    Header hdr;
    int subtune = 1;
    bool basic = false;             // a BASIC program: writes at any time, there is no player called evenly
    bool early = false;             // the music began inside the start routine, t0 is its first sound
    double clock = 985248, t0 = 0;
    bool even = false;              // one tick per player call, all calls the same time apart
    std::vector<Tick> ticks;
    std::vector<Run> runs;
    std::vector<uint8_t> val;       // every value written to the volume register ...
    std::vector<uint16_t> pc;       // ... and by which instruction
};

// 2.10 PLAY (sid_play.h): hears every write to the sound chip while the tune runs, and answers what the tune
// reads back from voice 3. While one is set nothing is logged; without one the machine is as before.
struct Tap
{
    virtual ~Tap() { }
    virtual void write(int64_t cycle, int reg, int value) = 0;
    virtual int  osc3(int64_t cycle) = 0;
    virtual int  env3(int64_t cycle) = 0;
};

// ---------------------------------------------------------------- the machine

class Machine
{
    enum Op : uint8_t { ADC, AHX, ALR, ANC, AND, ARR, ASL, AXS, BCC, BCS, BEQ, BIT, BMI, BNE, BPL, BRK, BVC, BVS, CLC, CLD, CLI, CLV,
        CMP, CPX, CPY, DCP, DEC, DEX, DEY, EOR, INC, INX, INY, ISC, JMP, JSR, KIL, LAS, LAX, LDA, LDX, LDY, LSR, NOP, ORA, PHA, PHP,
        PLA, PLP, RLA, ROL, ROR, RRA, RTI, RTS, SAX, SBC, SEC, SED, SEI, SHX, SHY, SLO, SRE, STA, STX, STY, TAS, TAX, TAY, TSX, TXA,
        TXS, TYA, XAA, kNumOps };
    enum Mode : uint8_t { imp, acc, imm, zp, zpx, zpy, abs_, abx, aby, ind, izx, izy, rel };
    struct Code { uint8_t op, mode, cyc; };

    static const Code* codes()
    {
        static const Code* const t = [] {
            static Code c[256];
            static const char* const ops =
                "BRK izx,ORA izx,KIL imp,SLO izx,NOP zp,ORA zp,ASL zp,SLO zp,PHP imp,ORA imm,ASL acc,ANC imm,NOP abs,ORA abs,ASL abs,SLO abs,"
                "BPL rel,ORA izy,KIL imp,SLO izy,NOP zpx,ORA zpx,ASL zpx,SLO zpx,CLC imp,ORA aby,NOP imp,SLO aby,NOP abx,ORA abx,ASL abx,SLO abx,"
                "JSR abs,AND izx,KIL imp,RLA izx,BIT zp,AND zp,ROL zp,RLA zp,PLP imp,AND imm,ROL acc,ANC imm,BIT abs,AND abs,ROL abs,RLA abs,"
                "BMI rel,AND izy,KIL imp,RLA izy,NOP zpx,AND zpx,ROL zpx,RLA zpx,SEC imp,AND aby,NOP imp,RLA aby,NOP abx,AND abx,ROL abx,RLA abx,"
                "RTI imp,EOR izx,KIL imp,SRE izx,NOP zp,EOR zp,LSR zp,SRE zp,PHA imp,EOR imm,LSR acc,ALR imm,JMP abs,EOR abs,LSR abs,SRE abs,"
                "BVC rel,EOR izy,KIL imp,SRE izy,NOP zpx,EOR zpx,LSR zpx,SRE zpx,CLI imp,EOR aby,NOP imp,SRE aby,NOP abx,EOR abx,LSR abx,SRE abx,"
                "RTS imp,ADC izx,KIL imp,RRA izx,NOP zp,ADC zp,ROR zp,RRA zp,PLA imp,ADC imm,ROR acc,ARR imm,JMP ind,ADC abs,ROR abs,RRA abs,"
                "BVS rel,ADC izy,KIL imp,RRA izy,NOP zpx,ADC zpx,ROR zpx,RRA zpx,SEI imp,ADC aby,NOP imp,RRA aby,NOP abx,ADC abx,ROR abx,RRA abx,"
                "NOP imm,STA izx,NOP imm,SAX izx,STY zp,STA zp,STX zp,SAX zp,DEY imp,NOP imm,TXA imp,XAA imm,STY abs,STA abs,STX abs,SAX abs,"
                "BCC rel,STA izy,KIL imp,AHX izy,STY zpx,STA zpx,STX zpy,SAX zpy,TYA imp,STA aby,TXS imp,TAS aby,SHY abx,STA abx,SHX aby,AHX aby,"
                "LDY imm,LDA izx,LDX imm,LAX izx,LDY zp,LDA zp,LDX zp,LAX zp,TAY imp,LDA imm,TAX imp,LAX imm,LDY abs,LDA abs,LDX abs,LAX abs,"
                "BCS rel,LDA izy,KIL imp,LAX izy,LDY zpx,LDA zpx,LDX zpy,LAX zpy,CLV imp,LDA aby,TSX imp,LAS aby,LDY abx,LDA abx,LDX aby,LAX aby,"
                "CPY imm,CMP izx,NOP imm,DCP izx,CPY zp,CMP zp,DEC zp,DCP zp,INY imp,CMP imm,DEX imp,AXS imm,CPY abs,CMP abs,DEC abs,DCP abs,"
                "BNE rel,CMP izy,KIL imp,DCP izy,NOP zpx,CMP zpx,DEC zpx,DCP zpx,CLD imp,CMP aby,NOP imp,DCP aby,NOP abx,CMP abx,DEC abx,DCP abx,"
                "CPX imm,SBC izx,NOP imm,ISC izx,CPX zp,SBC zp,INC zp,ISC zp,INX imp,SBC imm,NOP imp,SBC imm,CPX abs,SBC abs,INC abs,ISC abs,"
                "BEQ rel,SBC izy,KIL imp,ISC izy,NOP zpx,SBC zpx,INC zpx,ISC zpx,SED imp,SBC aby,NOP imp,ISC aby,NOP abx,SBC abx,INC abx,ISC abx,";
            static const char* const names =
                "ADCAHXALRANCANDARRASLAXSBCCBCSBEQBITBMIBNEBPLBRKBVCBVSCLCCLDCLICLVCMPCPXCPYDCPDECDEXDEYEORINCINXINYISCJMPJSRKILLASLAXLDALDXLDY"
                "LSRNOPORAPHAPHPPLAPLPRLAROLRORRRARTIRTSSAXSBCSECSEDSEISHXSHYSLOSRESTASTXSTYTASTAXTAYTSXTXATXSTYAXAA";
            static const char* const modes[13] = { "imp", "acc", "imm", "zp", "zpx", "zpy", "abs", "abx", "aby", "ind", "izx", "izy", "rel" };
            static const char* const cyc =
                "7626335532224466" "2528446624274477" "6626335542224466" "2528446624274477" "6626335532223466" "2528446624274477"
                "6626335542225466" "2528446624274477" "2626333322224444" "2626444425255555" "2626333322224444" "2525444424244444"
                "2628335522224466" "2528446624274477" "2628335522224466" "2528446624274477";
            const char* p = ops;
            for (int i = 0; i < 256; ++i)
            {
                c[i] = Code{ NOP, imp, (uint8_t)(cyc[i] - '0') };
                for (int k = 0; k < kNumOps; ++k) if (std::memcmp(names + k * 3, p, 3) == 0) c[i].op = (uint8_t)k;
                p += 4;
                const char* e = std::strchr(p, ',');
                for (int k = 0; k < 13; ++k)
                    if (std::strlen(modes[k]) == (size_t)(e - p) && std::memcmp(modes[k], p, (size_t)(e - p)) == 0) c[i].mode = (uint8_t)k;
                p = e + 1;
            }
            return (const Code*)c;
        }();
        return t;
    }

    struct Cia { int ta = 0xFFFF, la = 0xFFFF, tb = 0xFFFF, lb = 0xFFFF, cra = 0, crb = 0, mask = 0, icr = 0; uint8_t regs[16] = {}; };

    static constexpr int kTrap = 1;
    const Code* const code_ = codes();
    Bytes ram_ = Bytes(65536, 0), kern_ = Bytes(8192, 0);
    uint8_t sid_[32] = {}, vic_[64] = {};
    int A = 0, X = 0, Y = 0, S = 0xFF, P = 0x24, PC = 0;
    int64_t cycles_ = 0;
    Cia c1_, c2_;
    bool nmiLine_ = false, killed_ = false;
    Tap* tap_ = nullptr;
    int line_, lines_, rline_ = 0, lineCyc_ = 0, vicIrq_ = 0, rcomp_ = 0;
    int gateEdge_[3] = {}, lastCtrl_[3] = {}, wroteVoice_ = 0, irqDepth_ = 0, opPC_ = 0;
    uint32_t noise_ = 0x1234567;
    struct Raw { int64_t c; uint8_t regs[25]; uint8_t edge[3]; };
    std::vector<Raw> ticks_;
    // digis: the volume register is written thousands of times a second. Logged are the values written, and
    // for every load instruction the stretches of rising addresses it reads.
    struct Open { int s = -1, b = 0, w0 = 0, w1 = 0; int64_t c0 = 0, c1 = 0; };
    std::vector<Open> open_ = std::vector<Open>(65536);
    // 2.12: a BASIC program. While PC stands at kTrap it is the program's turn; SYS leaves kTrap and comes back.
    std::unique_ptr<Basic> basic_;
    int basicDebt_ = 0;                     // cycles of the last statement still to pass
    bool inSys_ = false;
    int64_t basicEnd_ = -1, firstGate_ = -1;

    bool basicOn() const { return basic_ != nullptr && (basicDebt_ > 0 || inSys_ || basic_->running()); }
    void basicTurn()
    {
        if (inSys_) { inSys_ = false; ram_[780] = (uint8_t)A; ram_[781] = (uint8_t)X; ram_[782] = (uint8_t)Y; ram_[783] = (uint8_t)P; onTick(false); }
        if (basicDebt_ <= 0) basicDebt_ = basic_->step();
        const int n = std::min(basicDebt_, 500);        // in small steps, so interrupts come on time
        cycles_ += n; clock(n);
        if ((basicDebt_ -= n) > 0) return;
        int a = 0, v = 0;
        if (basic_->takePoke(a, v)) { opPC_ = 1; wr(a, v); onTick(false); }
        const int to = basic_->takeSys();
        // the BASIC and KERNAL ROMs are not here: calls into them just come back
        if (to >= 0 && (to < 0xA000 || (to >= 0xC000 && to < 0xD000)))
        {
            A = ram_[780]; X = ram_[781]; Y = ram_[782]; P = (P & 4) | (ram_[783] & ~4 & 255);
            push((kTrap - 1) >> 8); push((kTrap - 1) & 255);
            PC = to; inSys_ = true;
        }
        if (!basicOn()) basicEnd_ = cycles_;
    }

    // 2.12: what voice 3 reads back ($D41B), many tunes make their vibrato with it. Counted from the last change on.
    int64_t osc_ = 0, oscAt_ = 0;
    void oscTo() { if (!(sid_[0x12] & 8)) osc_ = (osc_ + (cycles_ - oscAt_) * (sid_[0x0E] | (sid_[0x0F] << 8))) & 0xFFFFFF; else osc_ = 0; oscAt_ = cycles_; }
    int osc3()
    {
        oscTo();
        const int w = sid_[0x12] >> 4;
        if (w == 1) return (int)(((osc_ & 0x800000) ? ~osc_ : osc_) >> 15) & 255;
        if (w == 2) return (int)(osc_ >> 16);
        if (w == 4) return (int)(osc_ >> 12) >= (sid_[0x10] | ((sid_[0x11] & 15) << 8)) ? 255 : 0;
        if (w == 0) return 0;
        noise_ ^= noise_ << 13; noise_ ^= noise_ >> 17; noise_ ^= noise_ << 5;
        return (int)(noise_ >> 24);
    }
    void clockCia(Cia& c, int n)
    {
        if (c.cra & 1)
        {
            c.ta -= n;
            while (c.ta < 0)
            {
                c.icr |= 1;
                if (c.cra & 8) { c.cra &= ~1; c.ta = c.la; break; }
                c.ta += c.la + 1;
                if ((c.crb & 1) && (c.crb & 0x60) == 0x40) { if (--c.tb < 0) { c.icr |= 2; c.tb = c.lb; } }
            }
        }
        if ((c.crb & 1) && (c.crb & 0x60) == 0)
        {
            c.tb -= n;
            while (c.tb < 0) { c.icr |= 2; if (c.crb & 8) { c.crb &= ~1; c.tb = c.lb; break; } c.tb += c.lb + 1; }
        }
    }
    static int ciaRead(Cia& c, int r)
    {
        switch (r)
        {
            case 4: return c.ta & 255; case 5: return (c.ta >> 8) & 255;
            case 6: return c.tb & 255; case 7: return (c.tb >> 8) & 255;
            case 13: { const int v = c.icr | ((c.icr & c.mask) ? 0x80 : 0); c.icr = 0; return v; }
            case 14: return c.cra; case 15: return c.crb;
            case 0: case 1: return 0xFF;
            default: return c.regs[r];
        }
    }
    static void ciaWrite(Cia& c, int r, int v)
    {
        c.regs[r] = (uint8_t)v;
        switch (r)
        {
            case 4: c.la = (c.la & 0xFF00) | v; break;
            case 5: c.la = (c.la & 0xFF) | (v << 8); if (!(c.cra & 1)) c.ta = c.la; break;
            case 6: c.lb = (c.lb & 0xFF00) | v; break;
            case 7: c.lb = (c.lb & 0xFF) | (v << 8); if (!(c.crb & 1)) c.tb = c.lb; break;
            case 13: if (v & 0x80) c.mask |= v & 0x1F; else c.mask &= ~(v & 0x1F); break;
            case 14: if (v & 0x10) c.ta = c.la; c.cra = v & 0xEF; break;
            case 15: if (v & 0x10) c.tb = c.lb; c.crb = v & 0xEF; break;
            default: break;
        }
    }

    bool io() const { return (ram_[1] & 3) != 0 && (ram_[1] & 4) != 0; }
    int rd(int a)
    {
        if (a < 0xD000) return ram_[(size_t)a];
        if (a < 0xE000)
        {
            if (!io()) return ram_[(size_t)a];
            if (a < 0xD400)
            {
                const int r = a & 0x3F;
                if (r == 0x12) return rline_ & 255;
                if (r == 0x11) return (vic_[0x11] & 0x7F) | ((rline_ >> 1) & 0x80);
                if (r == 0x19) return vicIrq_ | ((vicIrq_ & vic_[0x1A]) ? 0x80 : 0) | 0x70;
                return vic_[r];
            }
            if (a < 0xD800)
            {
                const int r = a & 0x1F;
                if (tap_ != nullptr && (r == 0x1B || r == 0x1C)) return r == 0x1B ? tap_->osc3(cycles_) : tap_->env3(cycles_);
                if (r == 0x1B) return osc3();
                if (r == 0x1C) return (sid_[0x12] & 1) ? 0xC0 : 0;
                return 0;
            }
            if (a >= 0xDC00 && a < 0xDD00) return ciaRead(c1_, a & 15);
            if (a >= 0xDD00) return ciaRead(c2_, a & 15);
            return ram_[(size_t)a];
        }
        return (ram_[1] & 2) ? kern_[(size_t)(a - 0xE000)] : ram_[(size_t)a];
    }
    void wr(int a, int v)
    {
        if (a >= 0xD000 && a < 0xE000 && io())
        {
            if (a < 0xD400)
            {
                const int r = a & 0x3F;
                if (r == 0x19) { vicIrq_ &= ~v & 0x0F; return; }
                if (r == 0x12) rcomp_ = (rcomp_ & 0x100) | v;
                if (r == 0x11) rcomp_ = (rcomp_ & 0xFF) | ((v & 0x80) << 1);
                vic_[r] = (uint8_t)v;
                return;
            }
            if (a < 0xD800)
            {
                const int r = a & 0x1F;
                if (r < 25)
                {
                    if (r < 21) wroteVoice_ = 1;
                    const int vo = r / 7;
                    if (r % 7 == 4 && vo < 3)
                    {
                        if ((v & 1) && !(lastCtrl_[vo] & 1)) { gateEdge_[vo] = 1; if (firstGate_ < 0) firstGate_ = cycles_; }
                        if ((v & 8) && !(lastCtrl_[vo] & 8)) gateEdge_[vo] |= 2;   // test bit: hard restart style
                        lastCtrl_[vo] = v;
                    }
                    if (r == 0x0E || r == 0x0F || r == 0x12) oscTo();
                    sid_[r] = (uint8_t)v;
                    if (tap_ != nullptr) tap_->write(cycles_, r, v);
                    else if (r == 24) { wVal.push_back((uint8_t)(v & 15)); wPC.push_back((uint16_t)opPC_); }
                }
                return;
            }
            if (a >= 0xDC00 && a < 0xDD00) { ciaWrite(c1_, a & 15, v); return; }
            if (a >= 0xDD00) { ciaWrite(c2_, a & 15, v); return; }
        }
        ram_[(size_t)a] = (uint8_t)v;
    }
    int fetch() { const int v = rd(PC); PC = (PC + 1) & 0xFFFF; return v; }
    int fetch16() { const int lo = fetch(); return lo | (fetch() << 8); }
    int rd16(int a) { const int lo = rd(a); return lo | (rd((a + 1) & 0xFFFF) << 8); }
    void push(int v) { ram_[(size_t)(0x100 | S)] = (uint8_t)v; S = (S - 1) & 255; }
    int pull() { S = (S + 1) & 255; return ram_[(size_t)(0x100 | S)]; }
    int pull16() { const int lo = pull(); return lo | (pull() << 8); }
    int setNZ(int v) { P = (P & 0x7D) | (v & 0x80) | (v ? 0 : 2); return v; }

    int addr(int mode)
    {
        int a, b;
        switch (mode)
        {
            case imm: a = PC; PC = (PC + 1) & 0xFFFF; return a;
            case zp:  return fetch();
            case zpx: return (fetch() + X) & 255;
            case zpy: return (fetch() + Y) & 255;
            case abs_: return fetch16();
            case abx: return (fetch16() + X) & 0xFFFF;
            case aby: return (fetch16() + Y) & 0xFFFF;
            case ind: a = fetch16(); b = (a & 0xFF00) | ((a + 1) & 0xFF); a = rd(a); return a | (rd(b) << 8);
            case izx: b = (fetch() + X) & 255; return ram_[(size_t)b] | (ram_[(size_t)((b + 1) & 255)] << 8);
            case izy: b = fetch(); return ((ram_[(size_t)b] | (ram_[(size_t)((b + 1) & 255)] << 8)) + Y) & 0xFFFF;
            default: return 0;
        }
    }
    void adc(int v)
    {
        const int c = P & 1;
        if (P & 8)
        {
            int lo = (A & 15) + (v & 15) + c, hi = (A >> 4) + (v >> 4);
            if (lo > 9) { lo += 6; hi++; }
            const int bin = (A + v + c) & 255;
            P = (P & 0x3C) | (bin ? 0 : 2) | ((hi << 4) & 0x80) | ((~(A ^ v) & (A ^ (hi << 4)) & 0x80) ? 0x40 : 0);
            if (hi > 9) hi += 6;
            if (hi > 15) P |= 1;
            A = ((hi << 4) | (lo & 15)) & 255;
        }
        else
        {
            const int r = A + v + c;
            P = (P & 0x3C) | (r > 255 ? 1 : 0) | ((~(A ^ v) & (A ^ r) & 0x80) ? 0x40 : 0);
            A = setNZ(r & 255);
        }
    }
    void sbc(int v)
    {
        if (P & 8)
        {
            const int c = P & 1, r = A - v - (1 - c);
            int lo = (A & 15) - (v & 15) - (1 - c), hi = (A >> 4) - (v >> 4);
            if (lo < 0) { lo -= 6; hi--; }
            if (hi < 0) hi -= 6;
            P = (P & 0x3C) | (r >= 0 ? 1 : 0) | (((A ^ v) & (A ^ r) & 0x80) ? 0x40 : 0);
            setNZ(r & 255);
            A = ((hi * 16) | (lo & 15)) & 255;
        }
        else adc(v ^ 255);
    }
    void cmp(int r, int v) { const int t = r - v; P = (P & 0x7C) | (t >= 0 ? 1 : 0) | (t & 0x80) | ((t & 255) ? 0 : 2); }
    int asl(int v) { P = (P & 0xFE) | (v >> 7); return setNZ((v << 1) & 255); }
    int lsr(int v) { P = (P & 0xFE) | (v & 1); return setNZ(v >> 1); }
    int rol(int v) { const int c = P & 1; P = (P & 0xFE) | (v >> 7); return setNZ(((v << 1) | c) & 255); }
    int ror(int v) { const int c = P & 1; P = (P & 0xFE) | (v & 1); return setNZ((v >> 1) | (c << 7)); }
    void branch(bool cond) { const int o = fetch(); if (cond) { PC = (PC + ((o ^ 128) - 128)) & 0xFFFF; cycles_++; } }

    void closeRun(int pc)
    {
        Open& o = open_[(size_t)pc];
        const int len = o.b - o.s, w = o.w1 - o.w0;
        if (o.s >= 0 && len >= 24 && w >= len * 0.8 && w <= len * 12)
            runs.push_back(Run{ pc, o.s, o.b, (double)o.c0, (double)o.c1, o.w0, o.w1 });
        o.s = -1;
    }
    int load(int a)
    {
        if (a > 0x3FF && a != opPC_ + 1)
        {
            Open& o = open_[(size_t)opPC_];
            const int d = a - o.b;
            if (o.s >= 0 && (d == 0 || d == 1) && cycles_ - o.c1 < 5000) o.b = a;
            else { closeRun(opPC_); o.s = o.b = a; o.c0 = cycles_; o.w0 = (int)wVal.size(); }
            o.c1 = cycles_; o.w1 = (int)wVal.size();
        }
        return rd(a);
    }
    // INC, ASL and the like write the old value back before the new one. Players use that to acknowledge
    // the raster interrupt (INC $D019); without it the player would be called again and again.
    int rmw(int a) { const int v = rd(a); if (a == 0xD019 && io()) wr(a, v); return v; }

    void step()
    {
        opPC_ = PC;
        const Code c = code_[fetch()];
        const int mode = c.mode;
        int a, v;
        cycles_ += c.cyc;
        switch (c.op)
        {
            case LDA: A = setNZ(load(addr(mode))); break;
            case LDX: X = setNZ(load(addr(mode))); break;
            case LDY: Y = setNZ(load(addr(mode))); break;
            case STA: wr(addr(mode), A); break;
            case STX: wr(addr(mode), X); break;
            case STY: wr(addr(mode), Y); break;
            case TAX: X = setNZ(A); break;
            case TAY: Y = setNZ(A); break;
            case TXA: A = setNZ(X); break;
            case TYA: A = setNZ(Y); break;
            case TSX: X = setNZ(S); break;
            case TXS: S = X; break;
            case INX: X = setNZ((X + 1) & 255); break;
            case INY: Y = setNZ((Y + 1) & 255); break;
            case DEX: X = setNZ((X - 1) & 255); break;
            case DEY: Y = setNZ((Y - 1) & 255); break;
            case INC: a = addr(mode); v = setNZ((rmw(a) + 1) & 255); wr(a, v); break;
            case DEC: a = addr(mode); v = setNZ((rmw(a) - 1) & 255); wr(a, v); break;
            case ADC: adc(rd(addr(mode))); break;
            case SBC: sbc(rd(addr(mode))); break;
            case AND: A = setNZ(A & rd(addr(mode))); break;
            case ORA: A = setNZ(A | rd(addr(mode))); break;
            case EOR: A = setNZ(A ^ rd(addr(mode))); break;
            case CMP: cmp(A, rd(addr(mode))); break;
            case CPX: cmp(X, rd(addr(mode))); break;
            case CPY: cmp(Y, rd(addr(mode))); break;
            case BIT: v = rd(addr(mode)); P = (P & 0x3D) | (v & 0xC0) | ((A & v) ? 0 : 2); break;
            case ASL: if (mode == acc) A = asl(A); else { a = addr(mode); v = asl(rmw(a)); wr(a, v); } break;
            case LSR: if (mode == acc) A = lsr(A); else { a = addr(mode); v = lsr(rmw(a)); wr(a, v); } break;
            case ROL: if (mode == acc) A = rol(A); else { a = addr(mode); v = rol(rmw(a)); wr(a, v); } break;
            case ROR: if (mode == acc) A = ror(A); else { a = addr(mode); v = ror(rmw(a)); wr(a, v); } break;
            case BPL: branch(!(P & 0x80)); break;
            case BMI: branch((P & 0x80) != 0); break;
            case BVC: branch(!(P & 0x40)); break;
            case BVS: branch((P & 0x40) != 0); break;
            case BCC: branch(!(P & 1)); break;
            case BCS: branch((P & 1) != 0); break;
            case BNE: branch(!(P & 2)); break;
            case BEQ: branch((P & 2) != 0); break;
            case JMP: PC = addr(mode); break;
            case JSR: a = addr(abs_); v = (PC - 1) & 0xFFFF; push(v >> 8); push(v & 255); PC = a; break;
            case RTS: PC = (pull16() + 1) & 0xFFFF; break;
            case RTI: P = (pull() & 0xEF) | 0x20; PC = pull16(); if (irqDepth_ > 0 && --irqDepth_ == 0) onTick(false); break;
            case BRK: PC = (PC + 1) & 0xFFFF; push(PC >> 8); push(PC & 255); push(P | 0x30); P |= 4; PC = rd16(0xFFFE); irqDepth_++; break;
            case PHA: push(A); break;
            case PLA: A = setNZ(pull()); break;
            case PHP: push(P | 0x30); break;
            case PLP: P = (pull() & 0xEF) | 0x20; break;
            case CLC: P &= ~1; break;
            case SEC: P |= 1; break;
            case CLI: P &= ~4; break;
            case SEI: P |= 4; break;
            case CLD: P &= ~8; break;
            case SED: P |= 8; break;
            case CLV: P &= ~0x40; break;
            case NOP: if (mode != imp && mode != acc) addr(mode); break;
            // illegal opcodes used by some players
            case LAX: A = X = setNZ(load(addr(mode))); break;
            case SAX: wr(addr(mode), A & X); break;
            case DCP: a = addr(mode); v = (rd(a) - 1) & 255; wr(a, v); cmp(A, v); break;
            case ISC: a = addr(mode); v = (rd(a) + 1) & 255; wr(a, v); sbc(v); break;
            case SLO: a = addr(mode); v = asl(rd(a)); wr(a, v); A = setNZ(A | v); break;
            case RLA: a = addr(mode); v = rol(rd(a)); wr(a, v); A = setNZ(A & v); break;
            case SRE: a = addr(mode); v = lsr(rd(a)); wr(a, v); A = setNZ(A ^ v); break;
            case RRA: a = addr(mode); v = ror(rd(a)); wr(a, v); adc(v); break;
            case ANC: A = setNZ(A & rd(addr(mode))); P = (P & 0xFE) | (A >> 7); break;
            case ALR: A = lsr(A & rd(addr(mode))); break;
            case ARR: A = ror(A & rd(addr(mode))); P = (P & 0xBE) | ((A >> 6) & 1) | ((((A >> 6) ^ (A >> 5)) & 1) ? 0x40 : 0); break;
            case AXS: v = (A & X) - rd(addr(mode)); P = (P & 0x7C) | (v >= 0 ? 1 : 0); X = setNZ(v & 255); break;
            case LAS: A = X = S = setNZ(rd(addr(mode)) & S); break;
            case XAA: A = setNZ(X & rd(addr(mode))); break;
            case AHX: case TAS: case SHY: case SHX: addr(mode); break;
            case KIL: killed_ = true; PC = (PC - 1) & 0xFFFF; break;
            default: break;
        }
    }
    void clock(int n)
    {
        clockCia(c1_, n);
        clockCia(c2_, n);
        lineCyc_ += n;
        while (lineCyc_ >= line_)
        {
            lineCyc_ -= line_;
            if (++rline_ >= lines_) rline_ = 0;
            if (rline_ == rcomp_) vicIrq_ |= 1;
        }
    }
    bool irqPending() const { return (c1_.icr & c1_.mask & 0x1F) != 0 || (vicIrq_ & vic_[0x1A] & 0x0F) != 0; }
    void interrupt(int vec)
    {
        push(PC >> 8); push(PC & 255); push((P & 0xEF) | 0x20); P |= 4;
        PC = rd16(vec); irqDepth_++; cycles_ += 7; clock(7);
    }
    void service()
    {
        const bool c2irq = (c2_.icr & c2_.mask & 0x1F) != 0;
        if (c2irq && !nmiLine_) { nmiLine_ = true; interrupt(0xFFFA); return; }
        if (!c2irq) nmiLine_ = false;
        if (!(P & 4) && irqPending()) interrupt(0xFFFE);
    }

public:
    std::vector<uint8_t> wVal;
    std::vector<uint16_t> wPC;
    std::vector<Run> runs;
    static constexpr size_t kMaxTicks = 500000;   // far above any player; only guards the memory

    explicit Machine(const Header& h) : line_(h.ntsc ? 65 : 63), lines_(h.ntsc ? 263 : 312)
    {
        // KERNAL stubs (only what tunes ask for). Any other KERNAL routine just returns.
        std::fill(kern_.begin(), kern_.end(), (uint8_t)0x60);
        auto kput = [this](int a, std::initializer_list<int> b) { for (int x : b) kern_[(size_t)(a++ - 0xE000)] = (uint8_t)x; };
        kput(0xFF48, { 0x48, 0x8A, 0x48, 0x98, 0x48, 0x6C, 0x14, 0x03 });          // IRQ entry: push A X Y, JMP ($0314)
        for (int a = 0xEA34; a < 0xEA7E; ++a) kern_[(size_t)(a - 0xE000)] = 0xEA;    // players jump in anywhere here
        kput(0xEA31, { 0x20, 0xEA, 0xFF });                                         // the clock, then on to $EA7E
        kput(0xFFEA, { 0x4C, 0x9B, 0xF6 });
        kput(0xF69B, { 0xE6, 0xA2, 0xD0, 0x06, 0xE6, 0xA1, 0xD0, 0x02, 0xE6, 0xA0, 0x60 });   // clock in $A0-$A2 + 1
        kput(0xFF84, { 0x4C, 0xA3, 0xFD });                                         // IOINIT: the timer interrupt back on
        kput(0xFDA3, { 0xA9, 0x81, 0x8D, 0x0D, 0xDC, 0xA9, 0x11, 0x8D, 0x0E, 0xDC, 0x60 });
        kput(0xFFE4, { 0xA9, 0x00, 0x60 });                                         // GETIN: no key
        kput(0xEA7E, { 0xAD, 0x0D, 0xDC, 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40 });     // ack CIA1, pull Y X A, RTI
        kput(0xFE43, { 0x78, 0x6C, 0x18, 0x03 });                                   // NMI: SEI, JMP ($0318)
        kput(0xFE47, { 0x48, 0x8A, 0x48, 0x98, 0x48, 0x4C, 0xBC, 0xFE });           // default NMI handler
        kput(0xFEBC, { 0x68, 0xA8, 0x68, 0xAA, 0x68, 0x40 });
        kput(0xFFFA, { 0x43, 0xFE, 0xE2, 0xFC, 0x48, 0xFF });
        ram_[0x0314] = 0x31; ram_[0x0315] = 0xEA; ram_[0x0316] = 0x66; ram_[0x0317] = 0xFE; ram_[0x0318] = 0x47; ram_[0x0319] = 0xFE;
        ram_[0] = 0x2F; ram_[1] = 0x37;
        ram_[0x02A6] = h.ntsc ? 0 : 1;   // PAL flag as the KERNAL leaves it
        if (h.rsid && (h.flags & 2) != 0)
        {
            basic_.reset(new Basic());
            basic_->peek = [this](int a) { return rd(a); };
            basic_->ram = [this](int a, int v) { ram_[(size_t)(a & 0xFFFF)] = (uint8_t)v; };
            ram_[43] = 1; ram_[44] = 8; ram_[197] = ram_[203] = 64; ram_[145] = 255; ram_[56] = 0xA0;
        }
    }
    void setTap(Tap* t) { tap_ = t; }
    void put(const uint8_t* d, size_t n, int at) { std::memcpy(&ram_[(size_t)at], d, std::min(n, (size_t)(65536 - at))); }
    int64_t cycles() const { return cycles_; }
    bool killed() const { return killed_; }
    bool basic() const { return basic_ != nullptr; }
    const Basic* program() const { return basic_.get(); }
    int64_t basicEnd() const { return basicEnd_; }
    // BASIC programs often get ready for half a minute before the first note: run up to it (at most 3 minutes)
    void toFirstNote(int at, int sub, Progress& pr)
    {
        call(at, sub, 5000, true);
        while (firstGate_ < 0 && basicOn() && cycles_ < 180000000 && !killed_ && !pr.stopped) runFor(5000, true, pr);
    }
    // the program is over and has left no interrupt player behind: only a held note can go on
    bool basicDone() const { return basic_ != nullptr && basicEnd_ >= 0 && tap_ == nullptr && ram_[0x0314] == 0x31 && ram_[0x0315] == 0xEA && ram_[0x0318] == 0x47 && ram_[0x0319] == 0xFE && cycles_ > basicEnd_ + 2000000; }
    void setI(bool on) { P = on ? P | 4 : P & ~4; }
    int ciaRate() const { return (c1_.cra & 1) ? c1_.la : 0; }
    void pass(int n) { cycles_ += n; clock(n); }
    // PSID with the speed bit: the timer runs from the start at 60 Hz, as on the C64. Many tunes only write a new
    // time and never start it (Defender of the Crown: 394 calls a second). May change while the tune plays.
    int  callPeriod(bool cia, int frame) const { return cia && ciaRate() >= 256 ? ciaRate() + 1 : frame; }
    void setupRsidTimer(bool ntsc) { c1_.la = ntsc ? 0x4295 : 0x4025; c1_.ta = c1_.la; c1_.cra = 1; c1_.mask = 1; }
    // a tune that starts its own interrupts: the timer interrupt runs already, 60 times a second in an RSID file,
    // once a frame in a PSID file without the speed bit
    void setupTimer(const Header& h, int sub)
    {
        setupRsidTimer(h.ntsc);
        if (!h.rsid && !((h.speed >> std::min(sub, 31)) & 1)) c1_.la = c1_.ta = (h.ntsc ? 17045 : 19656) - 1;
    }
    void clearTicks() { ticks_.clear(); }
    void quiet() { if (ticks_.size() > 1) ticks_.erase(ticks_.begin(), ticks_.end() - 1); }      // only the first note is left
    const std::vector<Raw>& ticks() const { return ticks_; }
    void onTick(bool force)
    {
        if (tap_ != nullptr) return;
        if (!force && !wroteVoice_ && !(gateEdge_[0] | gateEdge_[1] | gateEdge_[2])) return;
        if (ticks_.size() < kMaxTicks)
        {
            Raw r;
            r.c = cycles_;
            std::memcpy(r.regs, sid_, 25);
            for (int v = 0; v < 3; ++v) r.edge[v] = (uint8_t)gateEdge_[v];
            ticks_.push_back(r);
        }
        gateEdge_[0] = gateEdge_[1] = gateEdge_[2] = 0;
        wroteVoice_ = 0;
    }
    // run code until it returns (JSR) or the cycle budget is spent
    bool call(int at, int a, int64_t budget, bool allowIrq)
    {
        A = a & 255; X = 0; Y = 0;
        // a PSID tune may lie under the ROMs: its player's place decides what is switched in, as in a real PSID driver
        if (!allowIrq) ram_[1] = at < 0xA000 ? 0x37 : at < 0xD000 ? 0x36 : at < 0xE000 ? 0x34 : 0x35;
        push((kTrap - 1) >> 8); push((kTrap - 1) & 255);
        PC = at;
        if (basic_ != nullptr) { ram_[780] = (uint8_t)a; ram_[0x0800] = 0; PC = kTrap; basicEnd_ = -1; basicDebt_ = 0; inSys_ = false; basic_->start(); }
        const int64_t end = cycles_ + budget;
        while (cycles_ < end && !killed_)
        {
            if (PC == kTrap)
            {
                if (!basicOn()) return true;
                basicTurn();
                service();
                continue;
            }
            const int64_t c0 = cycles_;
            step();
            clock((int)(cycles_ - c0));
            if (allowIrq) service();
        }
        return false;
    }
    // let time pass with the CPU idle (or running a main loop) and interrupts on
    void runFor(int64_t n, bool mainLoop, Progress& pr)
    {
        const int64_t begin = cycles_, end = cycles_ + n;
        int64_t next = cycles_;
        while (cycles_ < end && !killed_)
        {
            if (cycles_ >= next) { next += 100000; pr.at((float)(cycles_ - begin) / (float)n); if (pr.stopped || ticks_.size() >= kMaxTicks) return; }
            if (basicDone()) return;
            if (PC == kTrap && basicOn()) { basicTurn(); service(); continue; }
            if (PC == kTrap && irqDepth_ == 0 && (!mainLoop || basic_ != nullptr))
            {
                const int d = (int)std::min<int64_t>(line_, end - cycles_);   // idle: ahead to the next event in small steps
                cycles_ += d; clock(d);
                service();
                continue;
            }
            const int64_t c0 = cycles_;
            step();
            clock((int)(cycles_ - c0));
            service();
        }
    }
    void digiLog()
    {
        for (int pc = 0; pc < 65536; ++pc) closeRun(pc);
        std::stable_sort(runs.begin(), runs.end(), [](const Run& x, const Run& y) { return x.c0 < y.c0; });
    }
};

// play a tune and log it
inline void play(const Bytes& file, int subtune, int seconds, Info& info, Progress& pr)
{
    info = Info();
    info.hdr = parseHeader(file.data(), file.size());
    const Header& h = info.hdr;
    if (!h.ok) { info.error = "NOT A SID FILE"; return; }
    info.subtune = std::min(std::max(1, subtune > 0 ? subtune : h.start), h.songs);
    info.clock = h.ntsc ? 1022727 : 985248;
    std::unique_ptr<Machine> mp(new Machine(h));
    Machine& m = *mp;
    m.put(file.data() + h.dataAt, file.size() - h.dataAt, h.load);
    const int init = h.init ? h.init : h.load, frame = h.ntsc ? 17045 : 19656, sub = info.subtune;
    const int64_t total = (int64_t)std::min(std::max(seconds, 1), 600) * (int64_t)info.clock;
    int64_t t0 = 0;
    bool digiOnly = false;
    if (!h.rsid && h.play)
    {
        // PSID: call init, then play once per frame (or at the CIA rate if the speed bit is set)
        const bool cia = ((h.speed >> std::min(sub - 1, 31)) & 1) != 0;
        if (cia) m.setupRsidTimer(h.ntsc);
        m.setI(true);
        m.call(init, sub - 1, 2000000, false);
        m.clearTicks();
        t0 = m.cycles();
        int64_t next = t0;
        const int first = m.callPeriod(cia, frame);
        info.even = true;
        while (m.cycles() - t0 < total && !m.killed())
        {
            const int64_t start = m.cycles();
            const int period = m.callPeriod(cia, frame);
            if (period != first) info.even = false;
            if (start >= next) { next += 200000; pr.at((float)(start - t0) / (float)total); if (pr.stopped || m.ticks().size() >= Machine::kMaxTicks) break; }
            m.call(h.play, 0, (int64_t)period * 4, false);
            m.onTick(true);
            const int64_t used = m.cycles() - start;
            if (used < period) m.pass((int)(period - used));
        }
    }
    else
    {
        // RSID (or PSID without a play address): init sets up its own interrupts
        m.setupTimer(h, sub - 1);
        m.setI(false);
        const int64_t begin = m.cycles();
        bool back = false;
        if (m.basic()) m.toFirstNote(init, sub - 1, pr);
        else back = m.call(init, sub - 1, 4000000, true);
        t0 = m.cycles();
        // a start routine that never ends plays the music already (4 seconds of it by now)
        info.basic = m.basic();
        info.early = !back || m.wVal.size() > 2000 || info.basic;
        if (!info.early) m.clearTicks();
        if (info.basic) m.quiet();
        const int64_t used = info.basic ? 0 : info.early ? t0 - (m.ticks().empty() ? begin : m.ticks()[0].c) : 0;
        m.runFor(std::max<int64_t>(total - used, 1), !back, pr);
    }
    if (pr.stopped) { info.error = "STOPPED"; return; }
    const bool basic = h.rsid && ((h.flags & 2) != 0 || init < 0x07E8);
    if (m.ticks().empty() && m.wVal.size() > 2000) { m.onTick(true); m.onTick(true); digiOnly = true; }     // nothing but samples
    if (m.ticks().empty()) { info.error = basic ? "BASIC PROGRAM WITHOUT MUSIC" : "NO SOUND IN THIS TUNE"; return; }
    m.digiLog();
    if (info.early)
    {
        t0 = digiOnly ? m.cycles() : m.ticks()[0].c;
        for (const Run& x : m.runs) if ((x.w1 - x.w0) / (double)(x.c1 - x.c0) * info.clock >= 1000) { t0 = std::min(t0, (int64_t)x.c0); break; }
    }
    info.ticks.reserve(m.ticks().size());
    for (const auto& k : m.ticks())
    {
        Tick t;
        t.t = digiOnly && info.ticks.empty() ? 0.0 : (double)(k.c - t0) / info.clock;
        std::memcpy(t.regs, k.regs, 25);
        std::memcpy(t.edge, k.edge, 3);
        info.ticks.push_back(t);
    }
    info.runs.swap(m.runs);
    info.val.swap(m.wVal);
    info.pc.swap(m.wPC);
    info.t0 = (double)t0;
}

// ---------------------------------------------------------------- notes and instruments

struct Step { int w, o; bool operator==(const Step& b) const { return w == b.w && o == b.o; } };
typedef std::vector<Step> Steps;
struct Table { int speed = 1, n = 1, loop = -1; Steps steps; };

struct Fr { double p; int16_t pw, cut; uint8_t w, gate, ad, sr, ring, sync, filt, res, mode; bool hasP; };
struct Note
{
    int start = 0, end = -1;
    std::vector<Fr> frames;
    std::vector<double> pit;         // the pitch of every frame, 0 = none or noise (for slides in long notes)
    double tuned = 0, slope = 0; bool bend = false, rings = true; std::vector<int> cuts;     // its own tuning; semitones per frame it climbs all the time
    int base = 48, ad = 0, sr = 0, ring = 0, sync = 0, pw = 0, pwSweep = 0, filter = 0, cut = 0, res = 0, cutSweep = 0, quiet = -1, after = 0;    // after: frames heard after the note end
    int cutTo = 0, cutN = 0, heard = 0; bool brief = false;      // filter value after cutN frames; frames it is heard; silent long before its last row ends
    Steps steps;
    std::string set, st;            // what decides about the instrument: the settings, the first four steps
    int nst = 0;
    char ins = 0;
    int row = 0, endRow = 0;
};

inline int clampS(int v) { return std::max(-32, std::min(31, v)); }

// compact table: speed, steps, loop (WaveChip: up to 16 steps, loop or stay on the last)
inline Table table(const Steps& steps)
{
    Table best;
    bool have = false;
    const int len = (int)steps.size();
    for (int speed = 1; speed <= 4; ++speed)
    {
        Steps s;
        for (int i = 0; i < len; i += speed) s.push_back(steps[(size_t)i]);
        // every run of `speed` frames must be equal, else this speed loses detail
        int lossy = 0;
        for (int i = 0; i < len; ++i)
        {
            const Step &a = steps[(size_t)i], &b = steps[(size_t)(i - i % speed)];
            if (!(a == b)) lossy += i < 6 && a.w != b.w ? 99 : 1;
        }
        if (speed > 1 && lossy > len * 0.05) break;
        const int sl = (int)s.size();
        for (int total = 1; total <= 16; ++total)
        {
            bool found = false;
            Table f;
            for (int L = 0; L < total && !found; ++L)
            {
                const int P = total - L;
                int bad = 0;
                bool past = false;
                for (int i = L; i < sl; ++i)
                {
                    const Step& q = s[(size_t)(L + (i - L) % P)];
                    if (!(s[(size_t)i] == q)) bad += i < 6 && s[(size_t)i].w != q.w ? 99 : 1;   // a click at the note start is part of the sound
                }
                (void)past;
                if (bad <= std::max(0.0, (sl - L) * 0.08))
                {
                    found = true;
                    f.speed = speed; f.n = total; f.loop = P == 1 || total >= sl ? -1 : L;
                    f.steps.assign(s.begin(), s.begin() + std::min(total, sl));
                }
            }
            if (found) { if (!have || f.n * f.speed < best.n * best.speed) { best = f; have = true; } break; }
        }
    }
    if (!have)
    {
        // no loop fits exactly (a vibrato that is not a whole number of frames long, Thrust): the one that is
        // least wrong. Without this the sound stood still after its 16th step.
        best.speed = 1; best.n = std::min(16, len); best.loop = -1;
        best.steps.assign(steps.begin(), steps.begin() + best.n);
        auto cost = [&](int speed, int L, int total) {
            double c = 0;
            for (int i = 0; i < len; ++i)
            {
                const int k = i / speed, q = k < total ? k : L < 0 ? total - 1 : L + (k - L) % (total - L);
                const Step &a = steps[(size_t)i], &b = steps[(size_t)std::min(len - 1, q * speed)];
                c += (a.w != b.w ? 3.0 : (double)std::min(3, std::abs(a.o - b.o))) * (i < 6 ? 3 : 1);
            }
            return c;
        };
        double least = cost(1, -1, best.n) * 0.9;
        for (int speed = 1; speed <= 4; ++speed)
            for (int total = 2; total <= 16 && total * speed < len; ++total)
                for (int L = 0; L + 1 < total; ++L)
                {
                    if ((L + (total - L) * 1.5) * speed > len) continue;     // it must have been heard one and a half times
                    const double c = cost(speed, L, total) + total * 0.01;
                    if (c < least - 1e-9)
                    {
                        least = c; best.speed = speed; best.n = total; best.loop = L;
                        best.steps.clear();
                        for (int i = 0; i < total; ++i) best.steps.push_back(steps[(size_t)(i * speed)]);
                    }
                }
    }
    return best;
}

inline void describeAt(Note& n)
{
    std::vector<const Fr*> f;
    for (size_t i = 0; i < n.frames.size(); ++i) if (n.frames[i].gate || i == 0) f.push_back(&n.frames[i]);
    int base = 48, seenTonal = 0;            // pure noise: drum, play it at C-3
    struct Cnt { int k, n, first; };
    std::vector<Cnt> cnt;
    for (const Fr* x : f)
    {
        if (!x->w || x->w == 4 || !x->hasP) continue;
        if (seenTonal >= 32) break;
        const int k = iround(x->p);
        size_t j = 0;
        while (j < cnt.size() && cnt[j].k != k) ++j;
        if (j == cnt.size()) cnt.push_back(Cnt{ k, 0, seenTonal });
        cnt[j].n++;
        ++seenTonal;
    }
    if (!cnt.empty())
    {
        const Cnt* b = &cnt[0];
        for (const Cnt& c : cnt) if (c.n > b->n) b = &c;
        base = b->k;
    }
    double sum = 0;
    int num = 0;
    for (const Fr* x : f) if (x->w && x->w != 4 && x->hasP && iround(x->p) == base) { sum += x->p; ++num; }
    const double tuned = num ? sum / num : base;     // the player's own tuning: steps count from there
    const int home = base;
    base = std::max(12, std::min(107, base));
    // a short note ends while its sound still changes (drums): the frames after the note end belong to the sound
    auto look = [base, home, tuned](const std::vector<const Fr*>& l) {
        Steps s;
        for (size_t i = 0; i < l.size() && i < 48; ++i)
            s.push_back(Step{ l[i]->w, l[i]->hasP ? std::max(-48, std::min(48, iround(l[i]->p - tuned) + home - base)) : 0 });
        return s;
    };
    Steps steps = look(f);
    if (steps.size() < 16)
    {
        const Table g = table(steps);
        const int P = g.loop < 0 ? 1 : g.n - g.loop, seen = (int)std::ceil((double)steps.size() / g.speed) - (g.n - P);
        if (g.loop < 0 ? seen < 6 : seen < 2 * P)
        {
            std::vector<const Fr*> more;
            for (size_t i = 0; i < n.frames.size() && i < 48; ++i)
            {
                const Fr* x = &n.frames[i];
                if (!x->w && more.size() >= f.size())
                {
                    // silent just before the next note: that is how players start notes, not the end of this sound
                    if (n.frames.size() - i > 3 || n.frames.size() >= 48) n.quiet = (int)(more.size() - f.size());
                    break;
                }
                more.push_back(x);
            }
            if (more.size() > f.size()) steps = look(more);
            n.after = (int)more.size() - (int)f.size();
        }
    }
    const Fr& x0 = n.frames[0];
    // arpeggios: the player's cycle can be at any point when the note starts; start it on its lowest note
    const Table t = table(steps);
    if (t.loop >= 0 && t.speed == 1)
    {
        const Steps cyc(t.steps.begin() + t.loop, t.steps.end());
        bool sameW = true, sameO = true;
        int lo = cyc[0].o;
        for (const Step& c : cyc) { sameW = sameW && c.w == cyc[0].w; sameO = sameO && c.o == cyc[0].o; lo = std::min(lo, c.o); }
        if (cyc.size() >= 2 && !sameO && sameW)
        {
            // the rotation that reads smallest, so every phase of one chord gives the same table
            Steps rot;
            std::string rotText;
            for (size_t k = 0; k < cyc.size(); ++k)
            {
                Steps r;
                std::string text;
                for (size_t i = 0; i < cyc.size(); ++i)
                {
                    const Step& c = cyc[(k + i) % cyc.size()];
                    r.push_back(Step{ c.w, c.o - lo });
                    text += (i ? "," : "") + std::to_string(c.o - lo);
                }
                if (rot.empty() || text < rotText) { rot = r; rotText = text; }
            }
            Steps pre;
            for (int i = 0; i < t.loop; ++i) pre.push_back(Step{ t.steps[(size_t)i].w, t.steps[(size_t)i].w == 4 ? t.steps[(size_t)i].o : t.steps[(size_t)i].o - lo });
            bool all = true;
            for (const Step& c : pre) all = all && std::find(rot.begin(), rot.end(), c) != rot.end();
            if (all) pre.clear();
            base = std::max(12, std::min(107, base + lo));
            steps = pre;
            while (steps.size() < 48) steps.push_back(rot[(steps.size() - pre.size()) % rot.size()]);
        }
    }
    n.base = base;
    n.tuned = tuned - home;
    n.steps = steps;
    n.ad = x0.ad; n.sr = x0.sr; n.ring = x0.ring; n.sync = x0.sync;
    n.pw = x0.pw >> 4;
    const int k = (int)std::min<size_t>(12, f.size());
    n.pwSweep = k > 2 ? clampS(iround((double)(f[(size_t)k - 1]->pw - f[0]->pw) / (k - 1) / 16)) : 0;
    n.filter = x0.filt ? ((x0.mode & 0x10) ? 1 : (x0.mode & 0x20) ? 2 : (x0.mode & 0x40) ? 3 : 0) : 0;
    n.cut = x0.cut; n.res = x0.res;      // as in the chip, insLine() turns them into the plugin's
    n.cutTo = f[(size_t)k - 1]->cut; n.cutN = n.filter && k > 2 ? k - 1 : 0;
    char b[64];
    std::snprintf(b, sizeof(b), "%d|%d|%d|%d|%d", n.ad, n.sr, n.ring, n.sync, n.filter);
    n.set = b;
    n.st.clear();
    n.nst = (int)std::min<size_t>(4, steps.size());
    for (int i = 0; i < n.nst; ++i)
        n.st += steps[(size_t)i].w == 4 ? std::string("N ") : std::to_string(steps[(size_t)i].w) + ":" + std::to_string(steps[(size_t)i].o) + " ";
}

inline double tableCost(const Steps& s, const Table& t)
{
    double c = 0;
    for (int i = 0; i < (int)s.size(); ++i)
    {
        const int k = i / t.speed, m = (int)t.steps.size(), q = k < m ? k : t.loop < 0 ? m - 1 : t.loop + (k - t.loop) % (m - t.loop);
        const Step &a = s[(size_t)i], &b = t.steps[(size_t)q];
        c += a.w != b.w ? 3.0 : (double)std::min(3, std::abs(a.o - b.o));
    }
    return s.empty() ? 0 : c / (double)s.size();
}

// A long note whose trill or vibrato climbs or falls all the time (Thrust): the table gets the trill without
// the climb, the climb becomes a slide in the pattern. Only if the table then fits a lot better.
inline void findBend(Note& n, double dt, double row);
// row: frames per row, 0 = not known yet
inline void describe(Note& n, double dt, double row)
{
    n.bend = false; n.cuts.clear(); n.slope = 0;
    describeAt(n);
    findBend(n, dt, row);
    if (n.bend) return;
    int num = 0;
    double si = 0, sp = 0, sii = 0, sip = 0;
    for (int i = 0; i < (int)n.frames.size() && i < 48; ++i)
    {
        const Fr& f = n.frames[(size_t)i];
        if (!f.gate || !f.hasP || !f.w || f.w == 4) continue;
        ++num; si += i; sp += f.p; sii += (double)i * i; sip += i * f.p;
    }
    if (num < 40) return;
    double slope = (num * sip - si * sp) / (num * sii - si * si);
    const double was = tableCost(n.steps, table(n.steps));
    if (std::fabs(slope) < 0.03 || was < 0.3) return;
    // over the whole note it can be told more exactly, if the climb goes on to its end
    const int len = (int)n.pit.size(), W = 26;
    if (len >= 3 * W)
    {
        double m[3]; bool all = true;
        for (int k = 0; k < 3; ++k)
        {
            double a = 0; int c = 0;
            for (int i = 0; i < W; ++i) { const double x = n.pit[(size_t)(k * (len - W) / 2 + i)]; if (x > 0) { a += x; ++c; } }
            all = all && c == W; m[k] = c ? a / c : 0;
        }
        if (all && std::fabs(m[1] - (m[0] + m[2]) / 2) < 1) slope = (m[2] - m[0]) / (len - W);
    }
    Note m = n;
    for (int i = 0; i < (int)m.frames.size(); ++i) m.frames[(size_t)i].p -= slope * i;
    describeAt(m);
    if (tableCost(m.steps, table(m.steps)) < was * 0.7) { m.frames.swap(n.frames); n = m; n.slope = slope; }     // the frames stay as they were
}

// The pitch curve of a note as straight lines between rows: knots every s frames, least squares, so a vibrato
// averages out. k0: the first knot, < -900 = free.
inline std::vector<double> bendKnots(const std::vector<double>& y, double s, int rows, double k0)
{
    const int N = rows + 1;
    std::vector<double> d((size_t)N, 0.02), e((size_t)N, 0.0), b((size_t)N, 0.0), k((size_t)N, 0.0);
    for (int r = 0; r < rows; ++r) { d[(size_t)r] += 0.05; d[(size_t)r + 1] += 0.05; e[(size_t)r] -= 0.05; }
    double mean = 0; int m = 0;
    for (double x : y) if (x > -900) { mean += x; ++m; }
    mean = m ? mean / m : 0;
    for (int r = 0; r < N; ++r) b[(size_t)r] += 0.02 * mean;
    for (int i = 0; i < (int)y.size(); ++i)
    {
        if (!(y[(size_t)i] > -900)) continue;
        const int r = (int)std::floor(i / s);
        if (r >= rows) break;
        const double f = i / s - r, g = 1 - f;
        d[(size_t)r] += g * g; d[(size_t)r + 1] += f * f; e[(size_t)r] += f * g;
        b[(size_t)r] += g * y[(size_t)i]; b[(size_t)r + 1] += f * y[(size_t)i];
    }
    if (k0 > -900) { d[0] += 1e6; b[0] += 1e6 * k0; }
    for (int r = 1; r < N; ++r) { const double q = e[(size_t)r - 1] / d[(size_t)r - 1]; d[(size_t)r] -= q * e[(size_t)r - 1]; b[(size_t)r] -= q * b[(size_t)r - 1]; }
    k[(size_t)N - 1] = b[(size_t)N - 1] / d[(size_t)N - 1];
    for (int r = N - 2; r >= 0; --r) k[(size_t)r] = (b[(size_t)r] - e[(size_t)r] * k[(size_t)r + 1]) / d[(size_t)r];
    return k;
}

// 2.10.3: a note that is bent smoothly to other notes (International Karate) is no trill: its table stays on
// the note and the whole bend becomes slides in the pattern. The table would go round in it for ever.
inline bool findBend(Note& n, double dt, double row, int R);
inline void findBend(Note& n, double dt, double row)
{
    if (findBend(n, dt, row, std::max(4, iround(0.1 / dt))) || findBend(n, dt, row, 4) || row <= 0) return;      // shorter ones only if they fall on rows
    if (!findBend(n, dt, row, 3)) findBend(n, dt, row, 2);
}
inline bool findBend(Note& n, double dt, double row, int R)
{
    const int len = (int)n.pit.size();
    const double s = std::max(3.0, 0.12 / dt);
    if (n.slope != 0 || len < 3 * s) return false;
    int cnt[16] = {}, w = 0, tonal = 0, jumps = 0, pairs = 0;
    for (const Fr& f : n.frames) if (f.gate && f.w < 16) ++cnt[f.w];
    for (int i = 1; i < 16; ++i) if (cnt[i] > cnt[w] || !w) w = i;
    int gated = 0;
    for (const Fr& f : n.frames) gated += f.gate ? 1 : 0;
    if (w == 4 || cnt[w] < gated * 0.85) return false;
    std::vector<double> y;
    double lo = 999, hi = -999;
    for (int i = 0; i < len; ++i)
    {
        const double x = n.pit[(size_t)i];
        y.push_back(x > 0 ? x - n.tuned : -999);
        if (!(x > 0)) continue;
        ++tonal; lo = std::min(lo, x); hi = std::max(hi, x);
        if (i && n.pit[(size_t)i - 1] > 0) { ++pairs; jumps += std::fabs(x - n.pit[(size_t)i - 1]) > 1.0; }
    }
    // legato: the pitch jumps from one resting note to the next without a new attack
    auto rest = [&](int a, int b) {
        double l = 999, h = -999;
        for (int i = a; i <= b; ++i) { const double x = n.pit[(size_t)i]; if (!(x > 0)) return false; l = std::min(l, x); h = std::max(h, x); }
        return h - l <= 0.9;
    };
    std::vector<int> cuts;
    for (int i = R; i + R <= len; ++i)
        if (std::fabs(n.pit[(size_t)i] - n.pit[(size_t)i - 1]) > 0.8 && rest(i - R, i - 1) && rest(i, i + R - 1)) cuts.push_back(i);
    int beside = 0;
    double from = 0;                     // the rows drift a little against the tune in a long note
    for (size_t c = 0; row > 0 && c < cuts.size(); ++c)
    {
        const double r = (cuts[c] - from) / row, e = r - roundJs(r);
        beside += std::fabs(e) > 0.3 || (cuts[c] - (c ? cuts[c - 1] : 0)) < row * 0.7;
        if (std::fabs(e) <= 0.3) from += e * row * 0.35;
    }
    if (beside > (int)cuts.size() * 0.25) return false;          // the rows cannot play them: an arpeggio for the table
    if (tonal < len * 0.85 || hi - lo < 1.2 || jumps - (int)cuts.size() > 1 + pairs * 0.04) return false;
    std::vector<double> line((size_t)len, 0.0);
    double first = 0;
    for (size_t c = 0; c <= cuts.size(); ++c)
    {
        const int a = c ? cuts[c - 1] : 0, b = c < cuts.size() ? cuts[c] : len, rows = (int)std::ceil((b - a) / s);
        const std::vector<double> k = bendKnots(std::vector<double>(y.begin() + a, y.begin() + b), s, rows, -999);
        if (!c) first = k[0];
        for (int i = a; i < b; ++i)
        {
            const int r = std::min(rows - 1, (int)std::floor((i - a) / s));
            const double f = (i - a) / s - r;
            line[(size_t)i] = k[(size_t)r] * (1 - f) + k[(size_t)r + 1] * f;
        }
    }
    const Table t = table(n.steps);
    double bent = 0, flat = 0;
    for (int i = 0; i < len; ++i)
    {
        if (!(y[(size_t)i] > -900)) continue;
        const int q = i / t.speed, m = (int)t.steps.size();
        bent += std::fabs(y[(size_t)i] - line[(size_t)i]);
        flat += std::fabs(y[(size_t)i] - n.base - t.steps[(size_t)(q < m ? q : t.loop < 0 ? m - 1 : t.loop + (q - t.loop) % (m - t.loop))].o);
    }
    if (bent / tonal > 0.4 || bent > flat * 1.1) return false;
    if (cuts.size() >= 3 && t.loop >= 0 && flat / tonal < 0.3) return false;      // a slow trill the table plays as it is
    const int was = n.base;
    n.base = std::max(12, std::min(107, iround(first)));
    n.bend = true;
    n.cuts = cuts;
    for (Step& x : n.steps) x.o = x.w == w ? 0 : x.w == 4 ? x.o : std::max(-48, std::min(48, x.o + was - n.base));
    n.st.clear();
    for (int i = 0; i < n.nst; ++i)
        n.st += n.steps[(size_t)i].w == 4 ? std::string("N ") : std::to_string(n.steps[(size_t)i].w) + ":" + std::to_string(n.steps[(size_t)i].o) + " ";
    return true;
}

struct Ins { char id = 0; Note* rep = nullptr; std::vector<Note*> notes; Table tab; int stop = 0; };
struct Speed { double s = 6, off = 0, fit = 0; bool steady = false; };
struct Sound { char id = 0; std::string name; int rate = 8000; std::vector<uint8_t> samples; };
struct Event { double t = 0, end = 0; char id = 0; int note = 60; bool cut = false; double f0 = 0, f1 = 0, heard = 0; int row = 0, endRow = 0; };
struct Digis { std::vector<Sound> sounds; std::vector<Event> events; int lost = 0; std::string word = "DIGI"; bool phrases = false; double row = 0, start = 0; };

struct Analysis
{
    Info info;
    double dt = 0.02;
    bool multi = false;
    std::vector<Note> vn[3];
    std::vector<Ins> ins;
    int merged = 0;
    double share = 0;
    Speed sp;
    Digis dg;
    double seconds = 0;     // until the last note ends
};

static const char* const kInsIds = "123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const char* const kDigiIds = "9ABCDEFGHIJKLMNOPQRSTUVWXYZ";      // 1-8 are built into the plugin
constexpr int kMaxInsOut = 35, kMaxDigiOut = 27;
constexpr size_t kDigiLenOut = 120000, kDigiAllOut = 1080000;      // samples: one sound (as the plugin takes), all of a song

// Drums are often over after two or three frames, long before the row ends: how long is the note heard?
inline void hear(Note& n, double row)
{
    int off = -1;
    n.heard = 0;
    for (int i = 0; i < (int)n.frames.size(); ++i)
    {
        const Fr& x = n.frames[(size_t)i];
        if (!x.gate && i > 0 && off < 0) off = i;
        const int rel = off < 0 ? 0 : n.frames[(size_t)off].sr & 15;      // release 0: silent at once, 1: one frame
        if (x.w && (off < 0 || rel > 1 || i - off < rel)) n.heard = i + 1;
    }
    const double plays = std::max(1, iround((n.end - n.start) / row)) * row;
    n.brief = !n.bend && n.cuts.empty() && n.heard > 0 && n.heard <= 10 && n.heard < (int)n.frames.size() && n.heard + 1.5 <= plays;
}

// group notes into at most 35 instruments
inline void instruments(Analysis& an)
{
    struct G { std::string set, st; int nst; std::vector<Note*> notes; bool gone = false; int stop = 0; };
    std::vector<G> groups;
    std::unordered_map<std::string, size_t> by;
    size_t all = 0;
    for (auto& v : an.vn) for (Note& n : v)
    {
        ++all;
        const std::string key = n.set + "|" + n.st;
        auto it = by.find(key);
        if (it == by.end()) { it = by.emplace(key, groups.size()).first; groups.push_back(G{ n.set, n.st, n.nst, {}, false, 0 }); }
        groups[it->second].notes.push_back(&n);
    }
    // a short note shows only the start of its sound: it belongs to the most used longer sound that starts the same
    for (int len = 1; len < 4; ++len)
        for (G& g : groups)
        {
            if (g.nst != len || g.gone) continue;
            G* best = nullptr;
            for (G& h : groups)
                if (&h != &g && !h.gone && h.set == g.set && h.nst > g.nst && h.st.compare(0, g.st.size(), g.st) == 0
                    && (best == nullptr || h.notes.size() > best->notes.size())) best = &h;
            if (best != nullptr) { best->notes.insert(best->notes.end(), g.notes.begin(), g.notes.end()); g.gone = true; }
        }
    std::vector<G*> list;
    for (G& g : groups) if (!g.gone) list.push_back(&g);
    std::stable_sort(list.begin(), list.end(), [](const G* a, const G* b) { return a->notes.size() > b->notes.size(); });
    // alike in the first steps but not after them: instruments of their own, as long as there is room
    std::deque<G> more;
    for (size_t i = 0; i < list.size() && list.size() < (size_t)kMaxInsOut; ++i)
    {
        G& g = *list[i];
        const Note* longest = g.notes[0];
        for (const Note* n : g.notes) if (n->steps.size() > longest->steps.size()) longest = n;
        std::vector<Note*> same, other;
        for (Note* n : g.notes)
        {
            const size_t m = std::min(n->steps.size(), longest->steps.size());
            int d = 0;
            for (size_t k = 0; k < m; ++k) d += !(n->steps[k] == longest->steps[k]);
            (m >= 8 && d > m * 0.3 ? other : same).push_back(n);
        }
        if (other.size() < 2) continue;
        more.push_back(G{ g.set, g.st, g.nst, other, false, 0 });
        g.notes = same;
        list.push_back(&more.back());
    }
    // 2.13.1: sounds that are over long before the row is get a stop. Longer notes of the same sound keep an
    // instrument without one, as long as there is room.
    for (size_t i = 0; i < list.size(); ++i)
        for (;;)
        {
            G& g = *list[i];
            std::vector<int> l;
            for (const Note* n : g.notes) if (n->brief) l.push_back(n->heard);
            if (l.empty() || g.stop > 0) break;
            std::sort(l.begin(), l.end());
            const int mid = l[l.size() >> 1];
            int stop = mid;                 // nothing of the longest of them is lost
            std::vector<Note*> fit, rest;
            for (Note* n : g.notes) (n->heard <= mid + 1 && (!n->brief || n->heard >= mid - 1) ? fit : rest).push_back(n);
            for (const Note* n : fit) stop = std::max(stop, n->heard);
            if (rest.empty()) { g.stop = stop; break; }
            if (fit.size() < 2 || list.size() >= (size_t)kMaxInsOut) break;
            more.push_back(G{ g.set, g.st, g.nst, fit, false, stop });
            g.notes = rest;
            list.push_back(&more.back());
        }
    std::stable_sort(list.begin(), list.end(), [](const G* a, const G* b) { return a->notes.size() > b->notes.size(); });
    an.ins.clear();
    for (size_t i = 0; i < list.size() && i < (size_t)kMaxInsOut; ++i)
    {
        Ins g;
        g.id = kInsIds[i];
        g.notes = list[i]->notes;
        g.rep = g.notes[0];
        std::vector<int> cut;
        for (Note* n : g.notes) { if (n->steps.size() > g.rep->steps.size()) g.rep = n; if (n->quiet >= 0) cut.push_back(n->quiet); }
        // the player switches the sound off soon after the note end: a release that is over by then
        std::sort(cut.begin(), cut.end());
        size_t rang = 0;                     // others of its notes ring on longer: then the sound keeps its release
        if (!cut.empty()) for (Note* n : g.notes) rang += n->quiet < 0 && n->after > cut[cut.size() >> 1] + 2;
        if (cut.size() > rang && cut[cut.size() >> 1] < 16)
        {
            static const int rel[16] = { 0, 1, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8 };
            const int q = cut[cut.size() >> 1];
            g.rep->sr = (g.rep->sr & 0xF0) | std::min(g.rep->sr & 15, rel[q]);
        }
        g.stop = list[i]->stop;
        if (g.stop > 0 && (int)g.rep->steps.size() > g.stop) g.rep->steps.resize((size_t)g.stop);
        g.tab = table(g.rep->steps);
        if (g.stop > 0 && (2 * g.tab.n - g.tab.loop) * g.tab.speed > g.stop) g.tab.loop = -1;      // no whole turn of the loop was heard
        an.ins.push_back(g);
    }
    // the rest go to the nearest kept group
    auto dist = [](const Note& a, const Ins& b) {
        double d = 0;
        for (size_t i = 0; i < 4; ++i)
        {
            if (i >= a.steps.size() || i >= b.rep->steps.size()) { d += 1; continue; }
            const Step &x = a.steps[i], &y = b.rep->steps[i];
            if (x.w != y.w) d += 3;
            else if (x.o != y.o) d += 0.5 + std::min(1.5, std::abs(x.o - y.o) / 12.0);
        }
        d += std::abs((a.ad >> 4) - (b.rep->ad >> 4)) / 4.0 + std::abs((a.ad & 15) - (b.rep->ad & 15)) / 4.0
           + std::abs((a.sr >> 4) - (b.rep->sr >> 4)) / 4.0;
        if (b.stop > 0 && a.heard > b.stop + 1) d += 6;     // it would be cut short
        return d;
    };
    size_t moved = 0;
    for (size_t i = (size_t)kMaxInsOut; i < list.size(); ++i)
    {
        moved += list[i]->notes.size();
        size_t closest = 0;
        for (size_t k = 1; k < an.ins.size(); ++k) if (dist(*list[i]->notes[0], an.ins[k]) < dist(*list[i]->notes[0], an.ins[closest])) closest = k;
        an.ins[closest].notes.insert(an.ins[closest].notes.end(), list[i]->notes.begin(), list[i]->notes.end());
    }
    for (Ins& g : an.ins) for (Note* n : g.notes) n->ins = g.id;
    an.merged = (int)list.size() - (int)an.ins.size();
    an.share = (double)moved / (double)std::max<size_t>(1, all);
}

// frames per row (may be fractional): from the gaps between note starts in each voice
// 2.12: a BASIC program waits with FOR ... NEXT and needs time of its own for every note: a note of n rows lasts
// n * s + c frames, so the notes never stay on a grid. Finds s and c and moves the notes onto whole rows.
inline void evenOut(std::vector<Note>* vn, double dt)
{
    std::vector<int> on;
    for (int v = 0; v < 3; ++v) for (const Note& n : vn[v]) on.push_back(n.start);
    std::sort(on.begin(), on.end());
    std::vector<int> at;                            // where notes start; voices set one after the other count as one
    for (int x : on) if (at.empty() || x - at.back() >= 4) at.push_back(x);
    if (at.size() < 8) return;
    struct C { double s, c, fit; };
    std::vector<C> all;
    double top = 0;
    const double num = (double)(at.size() - 1);
    for (int i = 0; i <= 440; ++i)
    {
        const double s = 4 + i * 0.05;
        C best{ s, 0, 0 };
        for (int k = 0; k <= 10; ++k)
        {
            const double c = s * k * 0.06;
            int ok = 0;
            for (size_t j = 1; j < at.size(); ++j) { const double x = (at[j] - at[j - 1] - c) / s, q = roundJs(x); if (q >= 1 && std::fabs(x - q) <= 0.15) ++ok; }
            if (ok / num > best.fit + (k ? 0.02 : 0)) best = C{ s, c, ok / num };
        }
        all.push_back(best);
        top = std::max(top, best.fit);
    }
    if (top < 0.75) return;
    C pick{ 0, 0, 0 };
    for (const C& x : all) { const double bpm = 60 / (x.s * dt * 4); if (x.fit >= std::min(0.95, top - 0.03) && (bpm >= 60 || pick.s == 0)) pick = x; }
    // the rows of every note start; the song keeps its length
    std::vector<double> to(at.size(), 0);
    double rows = 0;
    for (size_t j = 1; j < at.size(); ++j) { rows += std::max(1.0, roundJs((at[j] - at[j - 1] - pick.c) / pick.s)); to[j] = rows; }
    const double one = (at.back() - at[0]) / rows;
    for (double& x : to) x = at[0] + x * one;
    // noises and effects have no beat: leave them alone when notes would become much longer or shorter
    int bent = 0;
    for (size_t j = 1; j < at.size(); ++j) { const double q = (to[j] - to[j - 1]) / (at[j] - at[j - 1]); if (q < 0.77 || q > 1.3) ++bent; }
    if (bent > num * 0.06) return;
    auto move = [&](int f) {
        if (f <= at[0]) return f;
        const size_t j = (size_t)(std::upper_bound(at.begin(), at.end(), f) - at.begin()) - 1;
        if (j + 1 >= at.size()) return iround(to[j] + (f - at[j]));
        return iround(to[j] + (f - at[j]) * (to[j + 1] - to[j]) / (at[j + 1] - at[j]));
    };
    for (int v = 0; v < 3; ++v) for (Note& n : vn[v]) { n.start = move(n.start); n.end = std::max(n.start + 1, move(n.end)); }
}
inline Speed suggestSpeed(const std::vector<Note>* vn, double dt)
{
    std::vector<int> gaps, starts, tied;
    for (int v = 0; v < 3; ++v)
        for (size_t i = 0; i < vn[v].size(); ++i)
        {
            starts.push_back(vn[v][i].start);
            for (size_t k = 0; k < vn[v][i].cuts.size(); ++k)       // notes tied to it
            {
                const int d = vn[v][i].cuts[k] - (k ? vn[v][i].cuts[k - 1] : 0);
                if (d >= 2) tied.push_back(d);
            }
            if (i) { const int d = vn[v][i].start - vn[v][i - 1].start; if (d >= 2 && d <= 400) gaps.push_back(d); }
        }
    Speed best;
    // mostly held notes: the melody is in the tied ones
    if (gaps.size() < 4 || tied.size() > gaps.size() * 2) gaps.insert(gaps.end(), tied.begin(), tied.end());
    if (gaps.size() < 4) return best;
    struct C { double s, fit, err; };
    std::vector<C> c, mins, good, nice;
    for (double s = 2; s <= 24.001; s += 0.01)
    {
        int ok = 0;
        double err = 0;
        for (int d : gaps)
        {
            const double r = d / s, q = roundJs(r), e = std::fabs(r - q);
            err += q >= 1 ? e : 0.5;
            if (e <= 0.15 && q >= 1) ++ok;
        }
        c.push_back(C{ roundJs(s * 100) / 100, (double)ok / (double)gaps.size(), err / (double)gaps.size() });
    }
    // local minima of the error: the real periods and their multiples
    double top = 0;
    for (size_t i = 1; i + 1 < c.size(); ++i) if (c[i].err <= c[i - 1].err && c[i].err <= c[i + 1].err) { mins.push_back(c[i]); top = std::max(top, c[i].fit); }
    if (mins.empty()) return best;
    for (const C& x : mins) if (x.fit >= std::min(0.9, top - 0.03)) good.push_back(x);
    for (const C& x : good) { const double bpm = 60 / (x.s * dt * 4); if (bpm >= 70 && bpm <= 190) nice.push_back(x); }
    double pick = 0;
    for (const C& x : nice.empty() ? good : nice) pick = std::max(pick, x.s);
    // rows this long are too coarse for slides and legato notes: halve them while the song still fits
    int last = 0;
    for (int v = 0; v < 3; ++v) for (const Note& n : vn[v]) last = std::max(last, n.end);
    while (60 / (pick * dt * 4) < 70 && last / (32 * pick) < 60) pick /= 2;
    // tied notes between the rows: half or a third of the row, if they then fall on rows
    auto off = [&](double s) { int bad = 0; for (int d : tied) { const double r = d / s; bad += std::fabs(r - roundJs(r)) > 0.25 || roundJs(r) < 1; } return bad; };
    if (tied.size() >= 6 && off(pick) > (int)tied.size() * 0.2)
        for (int k = 2; k <= 4; ++k)
            if (pick / k >= 2.4 && last / (32 * pick / k) < 90 && off(pick / k) < off(pick) * 0.4) { pick /= k; break; }
    // phase offset over the absolute start frames
    double bestErr = 1e9;
    for (int k = 0; k < 40; ++k)
    {
        const double off = pick * k / 40;
        int ok = 0;
        double err = 0;
        for (int f : starts) { const double r = (f - off) / pick, e = std::fabs(r - roundJs(r)); err += e; if (e <= 0.25) ++ok; }
        err /= (double)starts.size();
        if (err < bestErr) { bestErr = err; best.s = pick; best.off = roundJs(off * 100) / 100; best.fit = (double)ok / (double)starts.size(); }
    }
    return best;
}

// ---------------------------------------------------------------- digis

inline std::string digiWord(const std::string& name)
{
    // the first word of the title with more than two letters; accents split a word as in the PC converter
    static const char* const base = "AAAAAA CEEEEIIII NOOOOO  UUUUY  aaaaaa ceeeeiiii nooooo  uuuuy y";   // 0xC0..0xFF
    std::vector<std::string> w(1);
    for (char ch : name)
    {
        const uint8_t c = (uint8_t)ch;
        const int u = std::toupper(c >= 0xC0 ? base[c - 0xC0] : c < 0x80 ? c : ' ');
        if ((u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')) { w.back() += (char)u; if (c >= 0xC0) w.push_back(""); }
        else if (!w.back().empty()) w.push_back("");
    }
    for (const std::string& x : w) if (x.size() > 2 && x != "THE") return x;
    return "DIGI";
}

// Samples played through the volume register. A stretch of rising addresses is one trigger of a sound, its
// first address says which sound, its speed the pitch. The sound itself is what was written to the chip.
inline Digis digis(const Info& info)
{
    Digis out;
    struct X : Run { double len, speed; bool held, turns; int g; };
    struct ByPc { int pc; double sum; std::vector<const Run*> l; };
    std::vector<ByPc> by;
    std::unordered_map<int, size_t> idx;
    for (const Run& x : info.runs)
    {
        if (!((x.w1 - x.w0) / (x.c1 - x.c0) * info.clock >= 1000) || x.c0 < info.t0) continue;
        auto it = idx.find(x.pc);
        if (it == idx.end()) { it = idx.emplace(x.pc, by.size()).first; by.push_back(ByPc{ x.pc, 0, {} }); }
        by[it->second].l.push_back(&x);
        by[it->second].sum += x.b - x.a;
    }
    if (by.empty()) return out;
    // the player's own load instruction first; others only where it is silent
    std::stable_sort(by.begin(), by.end(), [](const ByPc& a, const ByPc& b) { return a.sum > b.sum; });
    std::vector<const Run*> raw;
    for (const ByPc& l : by)
    {
        const size_t before = raw.size();       // runs of one instruction never overlap each other
        for (const Run* x : l.l)
        {
            bool hit = false;
            for (size_t i = 0; i < before && !hit; ++i) hit = x->c0 < raw[i]->c1 && raw[i]->c0 < x->c1;
            if (!hit) raw.push_back(x);
        }
    }
    // some players play an empty sample as a rest (one value all the time): that is no sound
    raw.erase(std::remove_if(raw.begin(), raw.end(), [&info](const Run* x) {
        int n[16] = {}, most = 0;
        for (int j = x->w0; j < x->w1; ++j) most = std::max(most, ++n[info.val[(size_t)j]]);
        return !(most < (x->w1 - x->w0) * 0.99);
    }), raw.end());
    if (raw.empty()) return out;
    std::stable_sort(raw.begin(), raw.end(), [](const Run* x, const Run* y) { return x->c0 < y->c0; });
    // a held note: the sound once, then its last part again and again without a gap. That is one long sound.
    std::vector<X> runs;
    const Run* end = nullptr;                    // the piece played last
    for (const Run* r : raw)
    {
        X x;
        static_cast<Run&>(x) = *r;
        x.len = r->b - r->a; x.speed = x.len / (r->c1 - r->c0) * info.clock; x.held = x.turns = false; x.g = -1;
        X* h = runs.empty() ? nullptr : &runs.back();
        if (h && x.pc == h->pc && x.c0 - end->c1 < 0.003 * info.clock && x.a > h->a + 4 && x.a < h->b && x.b <= h->b + 2 && end->b >= h->b - 2
            && std::fabs(x.speed / h->speed - 1) < 0.04) { h->len += x.len; h->c1 = x.c1; h->w1 = x.w1; h->held = true; }
        // a long sound read page by page by two loops in turn (one for each half of the bytes)
        else if (h && x.pc != end->pc && x.c0 - end->c1 < 0.003 * info.clock && (x.a & 255) <= 8 && (end->b & 255) >= 0xF8
            && ((x.a >> 8) == (end->b >> 8) || (x.a >> 8) == (end->b >> 8) + 1) && std::fabs(x.speed / h->speed - 1) < 0.1)
        { h->len += x.len; h->c1 = x.c1; h->w1 = x.w1; h->b = x.b; h->turns = true; }
        else runs.push_back(x);
        end = r;
    }
    struct Grp { int key = 0; std::vector<X*> runs; char id = 0; double len = 0, base = 1; bool held = false; };
    std::vector<int> as;
    for (const X& x : runs) as.push_back(x.a);
    std::sort(as.begin(), as.end());
    std::unordered_map<int, int> keyOf;
    int k = -9;
    for (int a : as) { if (a - k > 4) k = a; keyOf[a] = k; }
    std::vector<Grp> groups;
    std::unordered_map<int, int> gi;
    for (X& x : runs)
    {
        const int key = keyOf[x.a];
        auto it = gi.find(key);
        if (it == gi.end()) { it = gi.emplace(key, (int)groups.size()).first; groups.emplace_back(); groups.back().key = key; }
        x.g = it->second;
        groups[(size_t)x.g].runs.push_back(&x);
    }
    std::vector<Grp*> list;
    for (Grp& g : groups) list.push_back(&g);
    std::stable_sort(list.begin(), list.end(), [](const Grp* a, const Grp* b) { return a->runs.size() > b->runs.size(); });
    out.lost = std::max(0, (int)list.size() - kMaxDigiOut);
    if (list.size() > (size_t)kMaxDigiOut) list.resize((size_t)kMaxDigiOut);
    std::stable_sort(list.begin(), list.end(), [](const Grp* a, const Grp* b) { return a->runs[0]->c0 < b->runs[0]->c0; });
    out.word = digiWord(info.hdr.name);
    size_t room = kDigiAllOut;
    for (size_t i = 0; i < list.size(); ++i)
    {
        Grp& g = *list[i];
        Sound s;
        g.id = s.id = kDigiIds[i];
        s.name = out.word.substr(0, 6) + " " + std::to_string(i + 1);
        const X* L = g.runs[0];
        for (const X* x : g.runs) { if (x->len > L->len) L = x; g.held = g.held || x->held; }
        // the music writes the volume too: keep only what comes from the instructions that write every sample
        std::unordered_map<int, int> cnt;
        for (int j = L->w0; j < L->w1; ++j) ++cnt[info.pc[(size_t)j]];
        for (int j = L->w0; j < L->w1; ++j) if (cnt[info.pc[(size_t)j]] >= L->len * (L->turns ? 0.3 : 0.6)) s.samples.push_back(info.val[(size_t)j]);
        if (s.samples.empty()) s.samples.assign(info.val.begin() + L->w0, info.val.begin() + L->w1);
        const double real = (double)s.samples.size() / (L->c1 - L->c0) * info.clock;
        while (s.samples.size() > 64 && s.samples.back() == s.samples[s.samples.size() - 2]) s.samples.pop_back();
        const size_t most = std::min(kDigiLenOut, std::max<size_t>(room, 64));
        if (s.samples.size() > most) s.samples.resize(most);
        room -= std::min(room, s.samples.size());
        g.len = L->len;
        struct Sc { int n, c; };
        std::vector<Sc> semi;                                       // the speed used most becomes C-4
        auto semis = [L](const X* x) { return iround(12 * std::log2(x->speed / L->speed)); };
        for (const X* x : g.runs)
        {
            const int n = semis(x);
            size_t j = 0;
            while (j < semi.size() && semi[j].n != n) ++j;
            if (j == semi.size()) semi.push_back(Sc{ n, 0 });
            ++semi[j].c;
        }
        const Sc* m = &semi[0];
        for (const Sc& x : semi) if (x.c > m->c) m = &x;
        double sum = 0;
        int cn = 0;
        for (const X* x : g.runs) if (semis(x) == m->n) { sum += x->speed; ++cn; }
        g.base = sum / cn;
        s.rate = std::max(500, std::min(48000, iround(real * g.base / L->speed)));
        out.sounds.push_back(std::move(s));
    }
    for (const X& x : runs)
    {
        const Grp& g = groups[(size_t)x.g];
        if (!g.id) continue;
        Event e;
        e.t = (x.c0 - info.t0) / info.clock; e.end = (x.c1 - info.t0) / info.clock; e.id = g.id;
        e.note = std::max(12, std::min(107, 60 + iround(12 * std::log2(x.speed / g.base))));
        e.cut = x.len < g.len - (g.held ? 0.02 * x.speed : g.len * 0.05);
        out.events.push_back(e);
    }
    return out;
}

// Some tunes chain very short pieces without a break (a whole guitar riff made of 16 ms snippets). They do not
// fit on tracker rows one by one, so pieces that keep coming in the same order become one sound: the most
// frequent neighbours are joined again and again, until few starts are left.
inline Digis phrases(const Digis& dg, Progress& pr)
{
    const std::vector<Event>& ev = dg.events;
    const int N = (int)ev.size();
    auto sound = [&dg](char id) -> const Sound& { for (const Sound& s : dg.sounds) if (s.id == id) return s; return dg.sounds[0]; };
    std::vector<double> dur((size_t)N), sorted, cl;
    for (int i = 0; i < N; ++i)
        dur[(size_t)i] = std::min(i + 1 < N ? ev[(size_t)i + 1].t - ev[(size_t)i].t : ev[(size_t)i].end - ev[(size_t)i].t, ev[(size_t)i].end - ev[(size_t)i].t + 0.25);
    sorted = dur;
    std::sort(sorted.begin(), sorted.end());
    double last = -1;                                // lengths that differ by the player's jitter count as equal
    for (double d : sorted) { if (d - last > 0.004) cl.push_back(d); last = d; }
    auto cls = [&cl](double d) { int a = 0, b = (int)cl.size() - 1; while (a < b) { const int m = (a + b + 1) >> 1; if (cl[(size_t)m] <= d + 1e-9) a = m; else b = m - 1; } return a; };
    struct It { int s, i, n; };
    std::vector<double> syms;
    std::map<std::string, int> ids;
    std::vector<It> seq;
    for (int i = 0; i < N; ++i)
    {
        char key[48];
        std::snprintf(key, sizeof(key), "%c:%d:%d", ev[(size_t)i].id, ev[(size_t)i].note, cls(dur[(size_t)i]));
        auto it = ids.find(key);
        if (it == ids.end()) { it = ids.emplace(key, (int)syms.size()).first; syms.push_back(dur[(size_t)i]); }
        seq.push_back(It{ it->second, i, 1 });
    }
    auto joined = [&](size_t k) {
        if (k + 1 >= seq.size() || seq[k + 1].i != seq[k].i + seq[k].n) return false;
        const size_t j = (size_t)seq[k + 1].i;
        return ev[j].t - ev[j - 1].t <= dur[j - 1] + 0.002;
    };
    std::vector<It> best;
    double bestScore = -1;
    for (int step = 0; step < 4000; ++step)
    {
        if (step % 16 == 0) { pr.at(-1); if (pr.stopped) return dg; }
        std::vector<char> used(syms.size(), 0);
        int distinct = 0;
        for (const It& x : seq) if (!used[(size_t)x.s]) { used[(size_t)x.s] = 1; ++distinct; }
        const double score = distinct <= kMaxDigiOut ? (double)seq.size() : 1e6 + distinct;
        if (bestScore < 0 || score <= bestScore) { bestScore = score; best = seq; }
        std::unordered_map<int64_t, size_t> at;
        std::vector<std::pair<int64_t, int>> cnt;
        int64_t prev = -1;
        int prevK = -9;
        for (size_t k = 0; k + 1 < seq.size(); ++k)
        {
            if (!joined(k) || syms[(size_t)seq[k].s] + syms[(size_t)seq[k + 1].s] > 3) continue;
            const int64_t key = (int64_t)seq[k].s * 65536 + seq[k + 1].s;
            if (key == prev && prevK == (int)k - 1) { prev = -1; continue; }
            prev = key; prevK = (int)k;
            auto it = at.find(key);
            if (it == at.end()) { it = at.emplace(key, cnt.size()).first; cnt.push_back({ key, 0 }); }
            ++cnt[it->second].second;
        }
        int top = 0;
        int64_t key = -1;
        for (const auto& c : cnt) if (c.second > top) { top = c.second; key = c.first; }
        if (top < 2) break;
        const int A = (int)(key / 65536), B = (int)(key % 65536), id = (int)syms.size();
        std::vector<It> next;
        syms.push_back(syms[(size_t)A] + syms[(size_t)B]);
        for (size_t k = 0; k < seq.size(); ++k)
            if (seq[k].s == A && k + 1 < seq.size() && seq[k + 1].s == B && joined(k)) { next.push_back(It{ id, seq[k].i, seq[k].n + seq[k + 1].n }); ++k; }
            else next.push_back(seq[k]);
        seq.swap(next);
    }
    // the whole sample track written out at one rate, so any stretch of it can become a sound
    std::vector<std::pair<int, double>> rates;
    for (const Event& e : ev)
    {
        const int r = sound(e.id).rate;
        size_t j = 0;
        while (j < rates.size() && rates[j].first != r) ++j;
        if (j == rates.size()) rates.push_back({ r, 0 });
        rates[j].second += e.end - e.t;
    }
    size_t rb = 0;
    for (size_t j = 1; j < rates.size(); ++j) if (rates[j].second > rates[rb].second) rb = j;
    double rateD = rates[rb].first * 2.0;
    while (rateD > 8000) rateD /= 2;
    const int rate = iround(rateD);
    std::vector<uint8_t> track((size_t)std::ceil((ev.back().end + 1) * rate), 8);
    for (int i = 0; i < N; ++i)
    {
        const Event& e = ev[(size_t)i];
        const Sound& d = sound(e.id);
        const double inc = d.rate * std::pow(2.0, (e.note - 60) / 12.0) / rate, len = (e.end - e.t) * rate + 2;
        const int from = iround(e.t * rate), stop = i + 1 < N ? iround(ev[(size_t)i + 1].t * rate) : (int)track.size();
        uint8_t hold = 8;
        for (int q = from; q < stop; ++q)
        {
            const double p = std::floor((q - from) * inc);
            if (p < (double)d.samples.size() && q - from < len) hold = d.samples[(size_t)p];
            if (q >= 0 && q < (int)track.size()) track[(size_t)q] = hold;
        }
    }
    auto cut = [&](double a, double b) {
        const int x = std::min((int)track.size(), std::max(0, iround(a * rate))), y = std::max(x, std::min((int)track.size(), iround(b * rate)));
        std::vector<uint8_t> s(track.begin() + x, track.begin() + y);
        while (s.size() > 64 && s.back() == s[s.size() - 2]) s.pop_back();
        if (s.size() > kDigiLenOut) s.resize(kDigiLenOut);
        return s;
    };
    Digis out;
    out.word = dg.word;
    out.phrases = true;
    auto name = [&dg](size_t j) { return dg.word.substr(0, 6) + " " + std::to_string(j + 1); };

    std::vector<std::vector<It>> use;
    std::unordered_map<int, size_t> ui;
    for (const It& x : best)
    {
        auto it = ui.find(x.s);
        if (it == ui.end()) { it = ui.emplace(x.s, use.size()).first; use.emplace_back(); }
        use[it->second].push_back(x);
    }
    // does the track repeat as a whole? Then rows are fitted into the repeat, and the track is cut on the rows
    struct Rep { double p, t, w; };
    std::vector<Rep> even;
    for (const auto& l : use)
    {
        if (l.size() < 3 || !(syms[(size_t)l[0].s] > 0.4)) continue;
        const double t = ev[(size_t)l[0].i].t, p = (ev[(size_t)l.back().i].t - t) / (double)(l.size() - 1);
        bool ok = true;
        for (size_t k = 0; k < l.size() && ok; ++k) ok = std::fabs(ev[(size_t)l[k].i].t - t - (double)k * p) < 0.02;
        if (ok) even.push_back(Rep{ p, t, (double)l.size() * syms[(size_t)l[0].s] });
    }
    std::stable_sort(even.begin(), even.end(), [](const Rep& a, const Rep& b) { return a.t < b.t; });
    double P = 0, weight = 0;
    for (const Rep& r : even) { P += r.p; weight += r.w; }
    if (!even.empty()) P /= (double)even.size();
    bool close = true;
    for (const Rep& r : even) close = close && std::fabs(r.p - P) < 0.01;
    if (P > 2 && close && weight > (ev.back().end - ev[0].t) * 0.6)
    {
        int n = 1;
        while (P / (64 * n) > 0.085) ++n;
        const double row = P / (64 * n), start = even[0].t, part = row * 32;
        typedef std::vector<std::pair<int, double>> Sig;
        std::vector<Sig> sigs;
        for (int c = (int)std::floor((ev[0].t - start) / part); start + c * part < ev.back().end; ++c)
        {
            double a = start + c * part;
            const double b = a + part;
            Sig g;
            for (const Event& e : ev) if (e.end > a + 0.004 && e.t < b - 0.004) g.push_back({ e.id * 256 + e.note, std::max(0.0, e.t - a) });
            if (g.empty()) continue;
            if (a < 0) a = 0;
            size_t x = 0;
            for (; x < sigs.size(); ++x)
            {
                bool same = sigs[x].size() == g.size();
                for (size_t i = 0; same && i < g.size(); ++i) same = sigs[x][i].first == g[i].first && std::fabs(sigs[x][i].second - g[i].second) < 0.012;
                if (same) break;
            }
            if (x == sigs.size())
            {
                if (sigs.size() == (size_t)kMaxDigiOut) continue;
                Sound s;
                s.id = kDigiIds[x]; s.name = name(x); s.rate = rate; s.samples = cut(a, b);
                out.sounds.push_back(std::move(s));
                sigs.push_back(g);
            }
            Event e;
            e.t = a; e.end = b; e.id = out.sounds[x].id;
            out.events.push_back(e);
        }
        out.row = row; out.start = start;
        return out;
    }
    out.lost = std::max(0, (int)use.size() - kMaxDigiOut);
    std::stable_sort(use.begin(), use.end(), [&syms](const std::vector<It>& a, const std::vector<It>& b) {
        return (double)a.size() * syms[(size_t)a[0].s] > (double)b.size() * syms[(size_t)b[0].s]; });
    if (use.size() > (size_t)kMaxDigiOut) use.resize((size_t)kMaxDigiOut);
    std::stable_sort(use.begin(), use.end(), [](const std::vector<It>& a, const std::vector<It>& b) { return a[0].i < b[0].i; });
    for (size_t j = 0; j < use.size(); ++j)
    {
        const It& x = use[j][0];
        const size_t z = (size_t)(x.i + x.n - 1);
        const double t = ev[(size_t)x.i].t, len = ev[z].t + dur[z] - t;
        Sound s;
        s.id = kDigiIds[j]; s.name = name(j); s.rate = rate; s.samples = cut(t, t + len);
        out.sounds.push_back(std::move(s));
        for (const It& y : use[j])
        {
            Event e;
            e.t = ev[(size_t)y.i].t; e.end = e.t + len; e.id = kDigiIds[j];
            out.events.push_back(e);
        }
    }
    std::stable_sort(out.events.begin(), out.events.end(), [](const Event& a, const Event& b) { return a.t < b.t; });
    return out;
}

// ---------------------------------------------------------------- the whole analysis

// an.info must hold what play() logged
inline void analyse(Analysis& an, Progress& pr)
{
    const std::vector<Tick>& ticks = an.info.ticks;
    const int nt = (int)ticks.size();
    auto waveOf = [](int ctrl) {
        static const uint8_t t[8] = { 0, 1, 2, 5, 3, 6, 7, 8 };     // tri saw t+s pul t+p s+p tsp
        if (ctrl & 8) return 0;                                     // test bit: silent
        const int w = ctrl >> 4;
        return (w & 8) ? 4 : (int)t[w & 7];                         // noise (and noise combos)
    };
    // 1) frames: the ticks at the player's frame rate
    struct F { const uint8_t* regs; uint8_t edge[3]; };
    std::vector<F> fr;
    std::vector<int> pos;
    std::vector<double> gaps;
    for (int i = 1; i < nt && gaps.size() < 4000; ++i) gaps.push_back(ticks[(size_t)i].t - ticks[(size_t)i - 1].t);
    std::sort(gaps.begin(), gaps.end());
    double dt = gaps.empty() ? 0.02 : gaps[gaps.size() >> 1];
    if (dt > 0.03) dt /= std::max(1, iround(dt / (an.info.hdr.ntsc ? 0.01671 : 0.01995)));    // the player writes only now and then
    static const uint8_t none[25] = {};
    bool even = false;
    if (dt >= 0.012 && !an.info.basic)
    {
        // one frame per player call; calls that wrote nothing were not logged: fill them in so time stays right
        for (int i = 0; i < nt; ++i)
        {
            const Tick& t = ticks[(size_t)i];
            if (i) { const int k = iround((t.t - ticks[(size_t)i - 1].t) / dt); for (int j = 1; j < k && j < 3000; ++j) fr.push_back(F{ ticks[(size_t)i - 1].regs, { 0, 0, 0 } }); }
            pos.push_back((int)fr.size());
            fr.push_back(F{ t.regs, { t.edge[0], t.edge[1], t.edge[2] } });
        }
        an.dt = fr.size() > 1 ? (ticks.back().t - ticks[0].t) / (double)(fr.size() - 1) : dt;
        an.multi = false;
    }
    else
    {
        // A player called at an even, faster rate: a frame is a whole number of its calls, so every note start
        // falls on a frame (Defender of the Crown: 8 of its 394 calls a second).
        an.dt = dt = an.info.hdr.ntsc ? 1 / 59.83 : 1 / 50.125;
        an.multi = true;
        const double call = nt > 1 ? (ticks.back().t - ticks[0].t) / (nt - 1) : dt;
        const int per = std::max(1, iround(dt / call));
        even = an.info.even && nt > 1;
        if (even) an.dt = dt = per * call;
        const int n = even ? (nt + per - 1) / per : (int)std::ceil((ticks.back().t + 1e-9) / dt) + 1;
        int k = 0;
        const uint8_t* regs = none;
        for (int i = 0; i < n; ++i)
        {
            const double end = (i + 0.5) * dt;
            F f{ regs, { 0, 0, 0 } };
            while (k < nt && (even ? k < (i + 1) * per : ticks[(size_t)k].t < end)) { regs = ticks[(size_t)k].regs; for (int v = 0; v < 3; ++v) f.edge[v] |= ticks[(size_t)k].edge[v]; ++k; }
            f.regs = regs;
            fr.push_back(f);
        }
    }
    auto at = [&](double t) {                       // seconds -> frame number (the player may run unevenly)
        if (an.multi) return t / an.dt;
        int a = 0, b = nt - 1;
        if (b < 1 || t <= ticks[0].t) return (t - ticks[0].t) / an.dt;
        while (a < b) { const int m = (a + b + 1) >> 1; if (ticks[(size_t)m].t <= t) a = m; else b = m - 1; }
        const double ta = ticks[(size_t)a].t;
        if (a == nt - 1) return pos[(size_t)a] + (t - ta) / an.dt;
        return pos[(size_t)a] + (t - ta) / (ticks[(size_t)a + 1].t - ta) * (pos[(size_t)a + 1] - pos[(size_t)a]);
    };
    // 2) notes per voice
    const int nf = (int)fr.size();
    int lastEnd = 0;
    for (int v = 0; v < 3; ++v)
    {
        const int b = v * 7;
        std::vector<Note>& out = an.vn[v];
        out.clear();
        int prevGate = 0, mute = 0;
        for (int i = 0; i < nf; ++i)
        {
            const uint8_t* r = fr[(size_t)i].regs;
            const int ctrl = r[b + 4], gate = ctrl & 1;
            bool rising = (gate && !prevGate) || ((!an.multi || gate) && (fr[(size_t)i].edge[v] & 1));
            Note* cur = out.empty() ? nullptr : &out.back();
            // players without gates (Cauldron, Spy Hunter): silence between the notes, the envelope stays open
            const bool still = !waveOf(ctrl) || (!(r[b] | r[b + 1]) && waveOf(ctrl) != 4);
            if (!still && mute >= 3 && gate && !rising && cur && cur->end < 0 && i - cur->start > mute) { rising = true; cur->end = i - mute; }
            else if (!still && mute >= 3 && gate && !rising && cur && cur->end < 0) { rising = true; }
            mute = still ? mute + 1 : 0;
            // a BASIC program that never lets go of the key: every new pitch that stays is a note
            if (an.info.basic && !rising && gate && prevGate && i > 0 && i + 2 < nf && cur && cur->end < 0 && waveOf(ctrl))
            {
                auto hz = [&](int k) { const uint8_t* q = fr[(size_t)k].regs; return q[b] | (q[b + 1] << 8); };
                const int f0 = hz(i - 1), f1 = hz(i);
                if (f0 && f1 && hz(i + 1) == f1 && hz(i + 2) == f1 && std::fabs(12 * std::log2((double)f1 / f0)) >= 0.8) { rising = true; cur->end = i; }
            }
            if (rising)
            {
                if (!(cur && cur->end < 0 && i - cur->start < 2))
                {
                    if (cur && cur->end < 0) cur->end = i;
                    out.emplace_back();
                    cur = &out.back();
                    cur->start = i;
                }
            }
            else if (cur && cur->end < 0 && !gate) cur->end = i;
            if (cur && (cur->end < 0 || i - cur->start < 48) && cur->frames.size() < 64)
            {
                const int freq = r[b] | (r[b + 1] << 8);
                Fr f;
                f.hasP = freq != 0;
                f.p = freq ? 69 + 12 * std::log2(freq * an.info.clock / 16777216 / 440) : 0;
                f.w = (uint8_t)waveOf(ctrl); f.gate = (uint8_t)gate;
                f.pw = (int16_t)(r[b + 2] | ((r[b + 3] & 15) << 8)); f.ad = r[b + 5]; f.sr = r[b + 6];
                f.ring = (ctrl >> 2) & 1; f.sync = (ctrl >> 1) & 1;
                f.filt = (r[23] >> v) & 1; f.cut = (int16_t)((r[21] & 7) | (r[22] << 3)); f.res = r[23] >> 4; f.mode = r[24] & 0x70;
                cur->frames.push_back(f);
            }
            // the pitch goes on while the note rings out: many players open the gate for a few frames only
            static const int ring[16] = { 6, 24, 48, 72, 114, 168, 204, 240, 300, 750, 1500, 2400, 3000, 9000, 15000, 24000 };
            if (cur && (cur->end < 0 || (cur->rings && waveOf(ctrl) && i - cur->end < ring[r[b + 6] & 15] / 1000.0 / an.dt)))
            {
                const int freq = r[b] | (r[b + 1] << 8), w = waveOf(ctrl);
                if (cur->end >= 0 && !(freq && w != 4)) cur->rings = false;
                else cur->pit.push_back(freq && w && w != 4 ? 69 + 12 * std::log2(freq * an.info.clock / 16777216 / 440) : 0.0);
            }
            prevGate = gate;
        }
        if (!out.empty() && out.back().end < 0) out.back().end = nf;
        for (Note& n : out) { while (!n.pit.empty() && n.pit.back() <= 0) n.pit.pop_back(); describe(n, an.dt, 0); lastEnd = std::max(lastEnd, n.end); }
        pr.at(-1);
        if (pr.stopped) return;
    }
    an.seconds = lastEnd * an.dt;
    // now that the rows are known: notes tied beside them are none, shorter ones may be
    an.sp = suggestSpeed(an.vn, an.dt);
    if (an.info.basic && an.sp.fit < 0.9)
    {
        // on whole rows only where that really finds a beat
        std::vector<std::pair<int, int>> old[3];
        for (int v = 0; v < 3; ++v) for (const Note& n : an.vn[v]) old[v].emplace_back(n.start, n.end);
        evenOut(an.vn, an.dt);
        const Speed sp = suggestSpeed(an.vn, an.dt);
        if (sp.fit >= 0.85 && sp.fit >= an.sp.fit + 0.1) an.sp = sp;
        else for (int v = 0; v < 3; ++v) for (size_t i = 0; i < old[v].size(); ++i) { an.vn[v][i].start = old[v][i].first; an.vn[v][i].end = old[v][i].second; }
    }
    for (auto& v : an.vn)
    {
        for (Note& n : v)
        {
            if (n.cuts.empty() ? !n.bend && n.pit.size() > 2 * an.sp.s : true) describe(n, an.dt, an.sp.s);
            hear(n, an.sp.s);
            std::vector<Fr>().swap(n.frames);
        }
        pr.at(-1);
        if (pr.stopped) return;
    }
    instruments(an);
    pr.at(-1);
    an.dg = digis(an.info);
    // how many would not find a row of their own
    int crowd = 0;
    double lastR = -1;
    for (const Event& e : an.dg.events) { const double r = roundJs(e.t / (an.sp.s * an.dt)); if (r == lastR) ++crowd; lastR = r; }
    if (!an.dg.events.empty() && (double)crowd / (double)an.dg.events.size() > 0.12)
    {
        an.dg = phrases(an.dg, pr);
        if (an.dg.row > 0 && an.sp.fit < 0.65)      // the notes show no beat: the repeat of the digis sets the rows
        {
            an.sp.s = an.dg.row / an.dt;
            an.sp.off = std::fmod(std::fmod(at(an.dg.start), an.sp.s) + an.sp.s, an.sp.s);
            an.sp.steady = true;
        }
    }
    for (Event& e : an.dg.events) { e.f0 = at(e.t); e.f1 = at(e.end); }
    // the log is not needed any more
    std::vector<Tick>().swap(an.info.ticks);
    std::vector<Run>().swap(an.info.runs);
    std::vector<uint8_t>().swap(an.info.val);
    std::vector<uint16_t>().swap(an.info.pc);
}

// ---------------------------------------------------------------- the song

struct Options
{
    int rpb = 0;                // rows per beat; 0 = as measured
    double speed = 0;           // frames per row; 0 = as measured
    bool loopDetect = true;
    int loop = 0;               // position the song goes back to, if not found by itself
    int fromBar = 1, toBar = 0; // 0 = to the end
    bool trimStart = true, noteOffs = true;
    bool chip8580 = false;
    bool voiceOn[4] = { true, true, true, true };   // the fourth: the digis
    std::string title;
};

struct Result
{
    std::string text, error;
    int patterns = 0, positions = 0, loop = 0, instruments = 0, digis = 0, rpb = 4, notes = 0;
    double bars = 0, bpm = 0, speed = 0, fit = 1;
    bool loopFound = false;
};

// the MPC goes up to 300 BPM: short rows are eighths of a beat
inline int defaultRpb(const Analysis& an) { return 60 / (an.sp.s * an.dt * 4) > (an.sp.steady ? 160 : 200) ? 8 : 4; }

inline std::string num(double x, int digits)        // 93.75, 125, 6.1: no zeros at the end
{
    char b[48];
    // exactly in the middle (50.125): up, as in the PC converter
    const double m = std::pow(10.0, digits), q = x * m;
    if (q > 0 && q - std::floor(q) == 0.5 && std::fma(x, m, -q) == 0) x = (std::floor(q) + 1) / m;
    std::snprintf(b, sizeof(b), "%.*f", digits, x);
    std::string s = b;
    if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    return s;
}
inline std::string utf8(const std::string& latin1)
{
    std::string s;
    for (char ch : latin1)
    {
        const uint8_t c = (uint8_t)ch;
        if (c < 0x80) s += ch; else { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 63)); }
    }
    return s;
}
inline std::string noteText(int m)
{
    static const char* const k[12] = { "C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-" };
    return std::string(k[m % 12]) + std::to_string(m / 12 - 1);
}
inline std::string hex2(int n) { char b[16]; std::snprintf(b, sizeof(b), "%02X", (unsigned)n); return b; }

// the chip's filter value (0..2047) as the plugin's cutoff byte: the same frequency as in PLAY (sid_play.h)
inline int cutByte(int c, bool c8580)
{
    const double hz = c8580 ? 30.0 + 5.9 * c : 200.0 + 15500.0 / (1.0 + std::exp((1180.0 - c) / 190.0));
    return std::max(0, std::min(255, iround(std::log2(hz / 30.0) * 255.0 / 8.6439)));
}
inline std::string insLine(const Ins& g, bool c8580)
{
    static const char* const waves[9] = { "...", "TRI", "SAW", "PUL", "NOI", "T+S", "T+P", "S+P", "TSP" };
    static const char* const flt[4] = { "off", "lp", "bp", "hp" };
    const Note& r = *g.rep;
    char b[200];
    int cut = r.cut >> 3, res = r.res, sweep = 0;
    if (r.filter)
    {
        cut = cutByte(r.cut, c8580);
        if (r.cutN > 0) sweep = clampS(iround((double)(cutByte(r.cutTo, c8580) - cut) / r.cutN));
        res = std::min(15, iround(c8580 ? (9.0 + 1.05 * r.res) / 1.881 : (9.0 + 0.85 * r.res) / 1.683));      // as wide as in PLAY
    }
    std::snprintf(b, sizeof(b), "instrument %c  adsr %X %X %X %X  filter %s %02X %X %+d  pulse %02X %+d  ring %d  sync %d  speed %d  loop %s  ",
                  g.id, (unsigned)(r.ad >> 4), (unsigned)(r.ad & 15), (unsigned)(r.sr >> 4), (unsigned)(r.sr & 15), flt[r.filter], (unsigned)cut, (unsigned)res,
                  sweep, (unsigned)r.pw, r.pwSweep, r.ring * 2, r.sync * 2, g.tab.speed, g.tab.loop < 0 ? "off" : hex2(g.tab.loop).c_str());
    std::string s = b;
    if (g.stop > 0) s += "stop " + std::to_string(g.stop) + "  ";
    s += "table ";
    for (size_t i = 0; i < g.tab.steps.size(); ++i)
    {
        const Step& t = g.tab.steps[i];
        std::snprintf(b, sizeof(b), "%s%s%c%02d", i ? " " : "", waves[t.w], t.o >= 0 ? '+' : '-', std::abs(t.o));
        s += b;
    }
    return s;
}

// the earliest point a from which the row stream repeats with period p
inline bool findLoop(const std::vector<int>& keys, int& loopA, int& loopP, Progress& pr)    // key 0 = an empty row
{
    bool have = false;
    int end = (int)keys.size();
    while (end > 0 && keys[(size_t)end - 1] == 0) --end;
    for (int p = 32; p <= (end - 64) / 2.0; ++p)
    {
        if (p % 64 == 0) { pr.at(-1); if (pr.stopped) return false; }
        const int m = end - p - 64;                  // the last rows may be cut off mid-note
        // bad: rows i that differ from i+p; walk back from the end while the mismatch stays under 3 %
        int bad = 0, a = -1;
        const double need = std::min((double)p, std::max(192.0, p * 0.5));   // at least half a period seen twice
        for (int i = m - 1; i >= 0; --i)
        {
            if (keys[(size_t)i] != keys[(size_t)(i + p)]) ++bad;
            const int len = m - i;
            if (len >= need && bad <= len * 0.03) a = i;
            if (len >= need && bad > len * 0.03 + 4) break;
        }
        if (a >= 0)
        {
            a = (a + 63) / 64 * 64;                  // the loop starts on a pattern boundary at or after a
            if (a + p <= end && (!have || a + p < loopA + loopP)) { have = true; loopA = a; loopP = p; }
        }
    }
    return have;
}

inline Result convert(Analysis& an, const Options& o, Progress& pr)
{
    Result res;
    const double s = o.speed > 0 ? o.speed : an.sp.s;
    const int rpb = o.rpb > 0 ? o.rpb : defaultRpb(an);
    struct Cell { std::string note; char ins = '.'; int fx = 0; bool tie = false; };   // fx: slide per 1/50 s in 1/32 semitones, + up, - down
    // rows follow the music: a slowly adjusting phase absorbs drift and skipped frames
    struct At { Note* n; int v; };
    std::vector<At> all;
    for (int v = 0; v < 3; ++v) for (Note& n : an.vn[v]) all.push_back(At{ &n, v });
    std::stable_sort(all.begin(), all.end(), [](const At& x, const At& y) { return x.n->start != y.n->start ? x.n->start < y.n->start : x.v < y.v; });
    double phase = an.sp.off;
    int onGrid = 0, lastRowN = -1, miss = 0;
    // a first note just before the grid's start is row 0: without this everything after it came one row early
    if (!an.sp.steady && !all.empty()) while (roundJs((all[0].n->start - phase) / s) < 0) phase -= s;
    std::vector<std::pair<double, double>> phases{ { -1e9, phase } };
    int lastRow = 0;
    for (const At& x : all)
    {
        const int f = x.n->start;
        const int r = std::max(lastRowN >= 0 ? lastRowN : 0, iround((f - phase) / s));
        const double e = f - (phase + r * s);
        if (std::fabs(e) <= s * 0.25) { ++onGrid; miss = 0; } else ++miss;
        if (an.sp.steady) { }
        else if (std::fabs(e) <= s * 0.2) phase += e * 0.35;
        else if (miss >= 6) { phase += e; miss = 0; }           // lost the beat (tempo change): lock on again
        phases.push_back({ (double)f, phase });
        x.n->row = r;
        x.n->endRow = r + std::max(1, iround((x.n->end - x.n->start) / s));
        lastRowN = r;
        lastRow = std::max(lastRow, x.n->endRow);
    }
    res.fit = all.empty() ? 1 : (double)onGrid / (double)all.size();
    res.notes = (int)all.size();
    // the rows may have crept away from the first guess: over the whole tune the tempo is known better
    double real = s;
    if (!an.sp.steady && o.speed <= 0 && res.fit >= 0.9 && all.size() > 8 && all.back().n->row > all[0].n->row)
    {
        const int span = all.back().n->row - all[0].n->row;
        const double x = (double)(all.back().n->start - all[0].n->start) / span;
        if (std::fabs(x - s) * span > s && std::fabs(x / s - 1) < 0.15) real = x;
    }
    const bool useDigi = !an.dg.events.empty() && o.voiceOn[3];
    size_t pk = 0;
    for (Event& e : an.dg.events)
    {
        while (pk + 1 < phases.size() && phases[pk + 1].first <= e.f0 + s / 2) ++pk;
        e.row = std::max(0, iround((e.f0 - phases[pk].second) / s));
        e.endRow = std::max(e.row + 1, iround((e.f1 - phases[pk].second) / s));
        if (useDigi) lastRow = std::max(lastRow, e.endRow);
    }
    int rows = lastRow + 1;
    typedef std::vector<Cell> Col;                               // note "" = nothing in this row
    Col grid[4];
    for (Col& g : grid) g.assign((size_t)rows, Cell());
    for (int v = 0; v < 3; ++v)
    {
        if (!o.voiceOn[v]) continue;
        Col& g = grid[v];
        const std::vector<Note>& list = an.vn[v];
        for (size_t i = 0; i < list.size(); ++i)
        {
            const Note& n = list[i];
            Cell& c = g[(size_t)n.row];
            if (!c.note.empty() && c.note != "===") continue;
            // trills faster than the rows: of several notes in one row the longest stays, not the first
            bool shorter = false;
            for (size_t j = i + 1; j < list.size() && list[j].row == n.row && !shorter; ++j) shorter = list[j].end - list[j].start > n.end - n.start;
            if (shorter) continue;
            c.note = noteText(n.base);
            c.ins = n.ins ? n.ins : '.';
            const Note* next = i + 1 < list.size() ? &list[i + 1] : nullptr;
            const int er = n.endRow;
            // a long note that leaves its pitch and is not back in the table: slide row by row to where it goes
            const Ins* in = nullptr;
            for (const Ins& x : an.ins) if (x.id == n.ins) in = &x;
            if (in != nullptr)
            {
                const Table& tb = in->tab;
                const int len = (int)n.pit.size(), P = tb.loop < 0 ? 0 : (tb.n - tb.loop) * tb.speed, half = P / 2;
                auto off = [&](int f) { const int k = f / tb.speed; const int q = k < tb.n ? k : tb.loop < 0 ? tb.n - 1 : tb.loop + (k - tb.loop) % (tb.n - tb.loop); return (double)tb.steps[(size_t)q].o; };
                // how most the tune is from the table at frame f, over one turn of its loop
                auto away = [&](int f, bool& ok) {
                    double d = 0; int m = 0;
                    for (int k = std::max(0, f - half); k <= std::min(len - 1, f + half); ++k) if (n.pit[(size_t)k] > 0) { d += n.pit[(size_t)k] - n.base - n.tuned - off(k); ++m; }
                    ok = m > half; return m ? d / m : 0.0;
                };
                const int last = std::min(std::max(er, n.row + iround(n.pit.size() / s)), next ? next->row : rows) - n.row;
                const double ticks = s * an.dt * 50;
                std::vector<int> fx;
                double at = 0, most = 0;
                if (n.bend && last > 0)
                {
                    // parts: where the tune jumps to another note without a new attack, a tied note
                    std::vector<int> from(1, 0), row(1, 0);
                    double drift = 0;
                    for (int c : n.cuts)
                    {
                        const int r = iround((c - drift) / s);
                        const double e = c - drift - r * s;
                        if (std::fabs(e) <= s * 0.3) drift += e * 0.35;
                        if (r > row.back() && r < last) { from.push_back(c); row.push_back(r); }
                    }
                    for (size_t j = 0; j < from.size(); ++j)
                    {
                        const int a = from[j], b = j + 1 < from.size() ? from[j + 1] : len, num = (j + 1 < row.size() ? row[j + 1] : last) - row[j];
                        int base = n.base;
                        if (j)
                        {
                            double m = 0;
                            const int to = std::max(a + 1, std::min(a + 4, b));
                            for (int i = a; i < to; ++i) m += n.pit[(size_t)i] - n.tuned;
                            base = std::max(12, std::min(107, iround(m / (to - a))));
                            if (n.row + row[j] >= rows) break;
                            Cell& t = g[(size_t)(n.row + row[j])];
                            t.note = noteText(base); t.ins = c.ins; t.tie = true;
                        }
                        std::vector<double> y;
                        for (int i = a; i < b; ++i) { const double x = n.pit[(size_t)i]; y.push_back(x > 0 ? x - base - n.tuned : -999); }
                        const std::vector<double> k = bendKnots(y, s, num, 0);
                        const int size = b - a;
                        double pos = 0;
                        for (int r = 0; r < num; ++r)
                        {
                            double want = k[(size_t)r + 1];
                            const int f = iround((r + 1) * s), to = iround(want);      // resting on a note: exactly there
                            auto rests = [&](int p, int q) {
                                int m = 0;
                                for (int i = std::max(0, p); i <= std::min(size - 1, q); ++i) if (y[(size_t)i] > -900) { if (std::fabs(y[(size_t)i] - to) > 0.6) return false; ++m; }
                                return m > 3;
                            };
                            if (f >= size || rests(f - 6, f) || rests(f, f + 6)) want = f >= size && r ? pos : to;
                            int val = iround((want - pos) * 32 / ticks);
                            val = j && !r ? 0 : std::max(-255, std::min(255, val));      // the tie needs the effect column
                            if (n.row + row[j] + r < rows) g[(size_t)(n.row + row[j] + r)].fx = val;
                            pos += val * ticks / 32;
                        }
                    }
                }
                else for (int r = 0; r < last; ++r)
                {
                    const int f = std::min(len - 1, iround((r + 1) * s));
                    bool ok = false;
                    double want = f >= 0 ? away(f, ok) : 0;
                    if (n.slope != 0)       // a trill that climbs: straight on, as long as the tune does
                    {
                        double m = 0; int c = 0;
                        for (int k = std::max(0, f - 13); k <= std::min(len - 1, f + 13); ++k) if (n.pit[(size_t)k] > 0) { m += n.pit[(size_t)k] - n.base - n.tuned - off(k) - n.slope * k; ++c; }
                        ok = c > 0;
                        want = ok ? n.slope * (r + 1) * s + (std::fabs(m / c) < 1.2 ? 0 : m / c) : at;
                    }
                    int val = ok ? iround((want - at) * 32 / ticks) : 0;
                    if (std::abs(want - at) < 0.12) val = 0;
                    val = std::max(-255, std::min(255, val));
                    fx.push_back(val);
                    at += val * ticks / 32;
                    most = std::max(most, std::fabs(want));
                }
                // only if it brings the note closer to the tune, frame by frame
                int bad0 = 0, bad1 = 0, seen = 0; double off0 = 0, off1 = 0;
                for (int k = 0; k < len && !fx.empty(); ++k)
                {
                    if (!(n.pit[(size_t)k] > 0)) continue;
                    const double d = n.pit[(size_t)k] - n.base - n.tuned - off(k), r = k / s;
                    double sl = 0;
                    for (int j = 0; j < (int)fx.size() && j < r; ++j) sl += fx[(size_t)j] * ticks / 32 * std::min(1.0, r - j);
                    ++seen; bad0 += std::fabs(d) > 0.6; bad1 += std::fabs(d - sl) > 0.6; off0 += std::min(2.0, std::fabs(d)); off1 += std::min(2.0, std::fabs(d - sl));
                }
                if (most > 0.8 && (n.slope != 0 || (bad0 - bad1 > std::max(3.0, seen * 0.1) && off1 < off0 * 0.85))) for (size_t r = 0; r < fx.size() && n.row + (int)r < rows; ++r) g[(size_t)n.row + r].fx = fx[r];
            }
            int er2 = er;                        // a tied note there: one row later
            while (er2 > n.row && er2 < rows && er2 < er + 4 && g[(size_t)er2].tie) ++er2;
            if (o.noteOffs && (!next || n.end < next->start) && er2 > n.row && er2 < rows && (!next || next->row > er2) && g[(size_t)er2].note.empty())
            {
                g[(size_t)er2].note = "===";
                g[(size_t)er2].ins = '.';
            }
        }
    }
    if (useDigi)
    {
        std::vector<Event>& ev = an.dg.events;
        std::map<int, Event*> atRow;
        for (size_t i = 0; i < ev.size(); ++i)                   // several in one row: the one heard longest
        {
            ev[i].heard = (i + 1 < ev.size() ? std::min(ev[i].end, ev[i + 1].t) : ev[i].end) - ev[i].t;
            Event*& x = atRow[ev[i].row];
            if (x == nullptr || ev[i].heard > x->heard) x = &ev[i];
        }
        for (auto it = atRow.begin(); it != atRow.end(); ++it)
        {
            const Event& e = *it->second;
            grid[3][(size_t)e.row].note = noteText(e.note);
            grid[3][(size_t)e.row].ins = e.id;
            auto nx = std::next(it);
            const int next = nx != atRow.end() ? nx->second->row : 0x7FFFFFFF;
            if (e.cut && e.endRow < next && e.endRow < rows) { grid[3][(size_t)e.endRow].note = "==="; grid[3][(size_t)e.endRow].ins = '.'; }
        }
    }
    // cut to the bar range, then find the loop
    const int rowsPerBar = rpb * 4;
    int from = std::max(0, (o.fromBar - 1) * rowsPerBar);
    if (o.trimStart && o.fromBar <= 1)
    {
        int first = rows;
        for (const Col& g : grid) for (int r = 0; r < first; ++r) if (!g[(size_t)r].note.empty() && g[(size_t)r].note != "===") first = r;
        if (first < rows) from = first / rowsPerBar * rowsPerBar;
    }
    const int to = o.toBar > 0 ? std::min(rows, o.toBar * rowsPerBar) : rows;
    from = std::min(from, to);
    for (Col& g : grid) g = Col(g.begin() + from, g.begin() + to);
    rows = to - from;
    int loop = o.loop;
    if (o.loopDetect)
    {
        std::vector<int> keys;
        std::unordered_map<std::string, int> ids;
        ids["-|-|-|-|"] = 0;
        for (int r = 0; r < rows; ++r)
        {
            std::string k;
            for (const Col& g : grid) k += (g[(size_t)r].note.empty() || g[(size_t)r].note == "===" ? "-" : g[(size_t)r].note) + "|";
            keys.push_back(ids.emplace(k, (int)ids.size()).first->second);
        }
        int a = 0, p = 0;
        if (findLoop(keys, a, p, pr))
        {
            for (Col& g : grid) g.resize((size_t)(a + p));
            rows = a + p;
            if (p % 64 == 0) { loop = a / 64; res.loopFound = true; }    // a is on a pattern boundary already
        }
        if (pr.stopped) { res.error = "STOPPED"; return res; }
    }
    const int nPat = std::max(1, (rows + 63) / 64);
    for (Col& g : grid) g.resize((size_t)(nPat * 64));
    std::vector<const Sound*> digiOut;
    for (const Sound& d : an.dg.sounds)
    {
        bool used = false;
        for (const Cell& c : grid[3]) used = used || (c.ins == d.id && !c.note.empty() && c.note != "===");
        if (used) digiOut.push_back(&d);
    }
    // the text: equal patterns are written once
    std::vector<std::string> uniq;
    std::unordered_map<std::string, int> ids;
    std::vector<int> order;
    for (int k = 0; k < nPat; ++k)
    {
        std::string t;
        for (int r = 0; r < 64; ++r)
        {
            const size_t R = (size_t)(k * 64 + r);
            const bool dg = !digiOut.empty() && !grid[3][R].note.empty();
            auto blank = [&](int v) { return grid[v][R].note.empty() && grid[v][R].fx == 0; };
            if (blank(0) && blank(1) && blank(2) && !dg) continue;
            t += hex2(r);
            for (int v = 0; v < 3; ++v) 
            {
                const Cell& c = grid[v][R];
                t += c.note.empty() ? std::string(" | --- . ...") : " | " + c.note + " " + c.ins + " ...";
                t += c.tie ? std::string(" 1 00") : c.fx == 0 ? std::string(" . ..") : std::string(c.fx > 0 ? " 1 " : " 2 ") + hex2(std::abs(c.fx));
            }
            if (dg) t += " | " + grid[3][R].note + " " + grid[3][R].ins + " . ..";
            t += "\n";
        }
        auto it = ids.find(t);
        if (it == ids.end()) { uniq.push_back(t); it = ids.emplace(t, (int)uniq.size()).first; }
        order.push_back(it->second);
    }
    res.patterns = (int)uniq.size();
    res.positions = (int)order.size();
    res.instruments = (int)an.ins.size();
    res.digis = (int)digiOut.size();
    res.rpb = rpb;
    res.speed = s;
    res.bpm = 60 / (real * an.dt * rpb);
    res.bars = order.size() * 64.0 / (rpb * 4);
    res.loop = std::min(std::max(0, loop), (int)order.size() - 1);
    if (uniq.size() > 64) res.error = "TOO MANY PATTERNS: SET TO BAR";
    if (order.size() > 64) res.error = "SONG TOO LONG: SET TO BAR";
    const Header& h = an.info.hdr;
    std::string& L = res.text;
    L = "WaveChip64 song\n# " + (o.title.empty() ? std::string("import") : o.title) + " - converted from SID\n";
    L += "# " + utf8(h.name) + " / " + utf8(h.author) + (h.released.empty() ? "" : " (" + utf8(h.released) + ")") + ", subtune "
       + std::to_string(an.info.subtune) + " of " + std::to_string(h.songs) + "\n";
    L += "# " + num(1 / an.dt, 2) + " player frames per second, " + num(s, 3) + " frames per row\n";
    L += "# MPC: " + num(res.bpm, 2) + " BPM, sequence at least " + std::to_string((int)std::ceil(res.bars)) + " bars (4/4)\n";
    L += "bpm " + num(res.bpm, 2) + "\nrows/beat " + std::to_string(rpb) + "\nchip " + (o.chip8580 ? "8580" : "6581") + "\norder";
    for (int x : order) L += " " + hex2(x);
    L += "\nloop " + hex2(res.loop) + "\n# row | voice 1        | voice 2        | voice 3" + (digiOut.empty() ? "" : "        | digi") + "\n";
    for (size_t k = 0; k < uniq.size(); ++k) L += "pattern " + hex2((int)k + 1) + "\n" + uniq[k];
    L += "# instruments: measured from the SID tune\n";
    for (const Ins& g : an.ins) L += insLine(g, o.chip8580) + "\n";
    if (!digiOut.empty()) L += "# digis: 4-bit samples for the DIGI column (WaveChip64 2.8 or later)\n";
    for (const Sound* d : digiOut)
    {
        L += std::string("digi ") + d->id + "  rate " + std::to_string(d->rate) + "  note C-4  name " + d->name + "\n";
        for (size_t i = 0; i < d->samples.size(); i += 96)
        {
            L += "data ";
            for (size_t j = i; j < d->samples.size() && j < i + 96; ++j) L += "0123456789ABCDEF"[d->samples[j] & 15];
            L += "\n";
        }
    }
    return res;
}

} // namespace sidc

#endif

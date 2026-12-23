// sid_page.inl - WaveChip64 2.10: the SID page and the file lists. Included inside class WaveChip64
// (WaveChip64.cpp), because it reads and writes the plugin's parameters.
//
// The page: choose a .sid file (big box or Q-Link 1), PLAY (sid_play.h), CONVERT, SAVE AS PATTERN, TO TRACKER. The work is done by
// sid_worker.h on its own thread; here only requests go out and results come in.
//
// The settings belong to the chosen file: choosing another one sets them to that file's defaults. A value
// that differs from its default is drawn in orange, the defaults in white. Nothing of this page is saved
// with a project, and loading a preset or a project leaves it as it is (sidKeep_).
//
// The same scrolling list serves two pages ("List Open"): the SID files here; on TRACKER the pattern files,
// the instruments or the digis ("List Kind").
// All text is drawn from letter pictures (as the file name on TRACKER), because the MPC may keep showing
// an old value text.
//
// 2.13: a MIDI file is chosen, played, converted and saved the same way. Its page looks different ("Midi Page",
// art/midi_page.py) and the same parameters mean something else: Sid Tune = VOICES, Sid Length = LISTEN, Sid Chip =
// CHORDS, Sid Speed = GAPS, Sid Skip = DRUMS, Sid Note Off = BENDS. For a SID file nothing changed.
//
// Keep the numbers in step with art/sid_page.py.

    enum SidParam   // offsets from sid0_
    {
        kSidFile = 0, kSidTune, kSidLength, kSidRows,                 // SETUP
        kSidChip, kSidSpeed, kSidSkip, kSidOffs,                      // SOUND
        kSidFrom, kSidTo, kSidLoop, kSidLoopAt,                       // RANGE
        kSidV1, kSidV2, kSidV3, kSidDigi,                             // USE
        kSidAll,                                                      // CONVERT ALL
        kNumSidKeep,                                                  // up to here: kept over a load
        kTapBox = kNumSidKeep, kTapConvert, kTapSend, kTapReset, kTapFileBox, kTapListUp, kTapListDown,   // touch toggles
        kTapRow0,
        kListOpen = kTapRow0 + 9,                                     // Off / Sid / Files
        kSidAsk,                                                      // Off / Defaults / All / Replace / Yes
        kSidMulti, kSidGo, kSidDone, kSidChanged,                     // what the page shows
        kListScroll,                                                  // 32 = top .. 0 = bottom
        kListLook0, kListInfo0 = kListLook0 + 9,                      // rows: selected or not, what stands on the right
        kSidBox = kListInfo0 + 9, kSidType, kSidFrame, kSidProg,
        kSidMark0,                                                    // the 12 value boxes: 1 = orange frame
        kSidCh0 = kSidMark0 + 12                                                      // the letters
    };
    enum { kLiOff = 0, kLiSid, kLiFiles };           // "List Open": 2 = the list of TRACKER, showing ...
    enum { kKindNone = 0, kKindFiles, kKindIns, kKindDigi };                     // ... "List Kind"
    enum { kTapPlay = 0, kTapRowPlay0, kTapInsBox = kTapRowPlay0 + 8, kNumTap2 };   // offsets from tap2_
    enum { kAskOff = 0, kAskDefaults, kAskAll, kAskReplace, kAskYes };
    static constexpr int kListRows = 9, kSidRows8 = 8, kListSteps = 32, kInfoBuiltIn = 100, kInfoMine = 101, kInfoMax = kInfoMine + 99;   // 101 + n: a folder with n files
    // the letters: offset, number
    static constexpr int kLName = 0, kNName = 28, kLList = kLName + kNName, kNList = 28, kLAuthor = kLList + kListRows * kNList, kNAuthor = 23,
                         kLTunes = kLAuthor + kNAuthor, kNTunes = 3, kLRes = kLTunes + kNTunes, kNRes = 9, kLStat = kLRes + 6 * kNRes, kNStat = 29,
                         kLVal = kLStat + kNStat, kNVal = 4, kLKnob = kLVal + 12 * kNVal, kNKnob = 10, kLCount = kLKnob + 4 * kNKnob, kNCount = 3,
                         kLSave = kLCount + kNCount, kLAsk = kLSave + kNCount, kNumSidCh = kLAsk + kNCount;
    // letters of their own block of parameters ("Ui Ch"): PATTERN FILE big or in two small lines, INSTRUMENT, playing time
    static constexpr int kLBig = kNumSidCh, kNBig = 13, kLSmall = kLBig + kNBig, kNSmall = 19, kLIns = kLSmall + 2 * kNSmall, kNIns = 10,
                         kLTime = kLIns + 2 * kNIns, kNTime = 5, kNumUiCh = kLTime + kNTime;
    enum { kColWhite = 0, kColOrange, kColGreen, kColRed, kColYellow };   // colours of the small letters (the 3x ones: the first three)
    static constexpr int kSidLenDef = 24;           // 240 s, as the PC converter
    static constexpr int kSidRpb[6] = { 0, 2, 3, 4, 6, 8 };

    // the numbers of letter pictures behind letter k (= its parameter's range)
    static int sidGlyphs(int k)
    {
        const int g = kNumFileGlyphs;
        if (k >= kNumSidCh) return k < kLTime ? 2 * g : 5 * g;                    // in place and shifted; 2x: colour
        if (k < kLList || k >= kLAsk) return g;                                   // 4x white
        if (k < kLAuthor) return 5 * g;                                           // 3x, lilac, white, pink, orange, cyan
        if ((k >= kLRes && k < kLStat) || (k >= kLVal && k < kLKnob) || (k >= kLSave && k < kLAsk)) return 6 * g;   // 3x: colour, half shift
        return 5 * g;                                                             // 2x: colour
    }

    void sidAddParams()
    {
        auto ui = [this](const char* id, const char* name, int lo, int hi, int def)
        {
            mpc::Param p = mpc::intParam(id, name, lo, hi, def);
            p.automatable = false;
            return addParam(p);
        };
        auto sw = [this](const char* id, const char* name, std::vector<std::string> base, int def)
        {
            mpc::Param p = rastParam(id, name, std::move(base), def);
            p.automatable = false;
            addParam(p);
        };
        auto pick = [this](const char* id, const char* name, std::vector<std::string> base)
        {
            mpc::Param p = mpc::choiceParam(id, name, base, 0);
            p.automatable = false;
            return addParam(p);
        };
        sid0_ = ui("sidfile", "Sid File", 0, trk::SidWorker::kMaxFiles - 1, 0);
        ui("sidtune", "Sid Tune", 0, trk::SidWorker::kMaxTunes - 1, 0);
        ui("sidlength", "Sid Length", 1, 60, kSidLenDef);                          // x 10 s
        sw("sidrows", "Sid Rows", { "Auto", "2", "3", "4", "6", "8" }, 0);
        sw("sidchip", "Sid Chip", { "6581", "8580" }, 0);
        ui("sidspeed", "Sid Speed", -40, 40, 0);                                   // quarter frames from the measured speed
        sw("sidskip", "Sid Skip", { "Off", "On" }, rastStep(1, 2));
        sw("sidoffs", "Sid Note Off", { "Off", "On" }, rastStep(1, 2));
        ui("sidfrom", "Sid From", 1, 256, 1);
        ui("sidto", "Sid To", 0, 256, 0);
        sw("sidloop", "Sid Loop", { "Auto", "Set" }, 0);
        ui("sidloopat", "Sid Loop At", 0, trk::kOrderMax - 1, 0);
        sw("sidv1", "Sid Voice 1", { "Off", "On" }, rastStep(1, 2));
        sw("sidv2", "Sid Voice 2", { "Off", "On" }, rastStep(1, 2));
        sw("sidv3", "Sid Voice 3", { "Off", "On" }, rastStep(1, 2));
        sw("siddigi", "Sid Digi", { "Off", "On" }, rastStep(1, 2));
        pick("sidall", "Sid All", { "Off", "On" });
        const char* tapId[7]   = { "sidtbox", "sidtconv", "sidtsend", "sidtreset", "trktfilebox", "listtup", "listtdown" };
        const char* tapName[7] = { "Tap Sid Box", "Tap Sid Convert", "Tap Sid Send", "Tap Sid Reset", "Tap File Box", "Tap List Up", "Tap List Down" };
        for (int i = 0; i < 7; ++i) ui(tapId[i], tapName[i], 0, 1, 0);
        for (int i = 1; i <= kListRows; ++i) { const std::string n = std::to_string(i); ui(("listt" + n).c_str(), ("Tap List " + n).c_str(), 0, 1, 0); }
        pick("listopen", "List Open", { "Off", "Sid", "Files" });
        pick("sidask", "Sid Ask", { "Off", "Defaults", "All", "Replace", "Yes" });
        pick("sidmulti", "Sid Multi", { "No", "Yes" });
        pick("sidgo", "Sid Go", { "No", "Convert", "Stop" });
        pick("siddone", "Sid Done", { "No", "Tune", "All" });
        pick("sidchanged", "Sid Changed", { "No", "Yes" });
        ui("listscroll", "List Scroll", 0, kListSteps, kListSteps);
        for (int i = 1; i <= kListRows; ++i) { const std::string n = std::to_string(i); ui(("listlook" + n).c_str(), ("List Look " + n).c_str(), 0, 1, 0); }
        for (int i = 1; i <= kListRows; ++i) { const std::string n = std::to_string(i); ui(("listinfo" + n).c_str(), ("List Info " + n).c_str(), 0, kInfoMax, 0); }
        ui("sidbox", "Sid Box", 0, 2, 0);
        ui("sidtype", "Sid Type", 0, 4, 0);
        ui("sidframe", "Sid Frame", 0, 3, 0);
        ui("sidprog", "Sid Progress", 0, 50, 0);
        for (int k = 1; k <= 12; ++k) { const std::string n = std::to_string(k); ui(("sidmark" + n).c_str(), ("Sid Mark " + n).c_str(), 0, 1, 0); }
        for (int k = 0; k < kNumSidCh; ++k)
        {
            const std::string n = std::to_string(k + 1);
            ui(("sidch" + n).c_str(), ("Sid Ch " + n).c_str(), 0, sidGlyphs(k) - 1, 0);
        }
        std::vector<std::string> topics = { "Intro" };
        for (int k = 1; k < kSidHelpTopics; ++k) topics.push_back("Topic " + std::to_string(k));
        sidHelpIdx_ = pick("sidhelptopic", "Sid Help Topic", topics);
        // PLAY, and the fields with lists on TRACKER
        tap2_ = ui("tapplay", "Tap Sid Play", 0, 1, 0);
        for (int i = 1; i <= kSidRows8; ++i) { const std::string n = std::to_string(i); ui(("tapplay" + n).c_str(), ("Tap Play " + n).c_str(), 0, 1, 0); }
        ui("tapinsbox", "Tap Ins Box", 0, 1, 0);
        playingIdx_ = pick("sidplaying", "Sid Playing", { "No", "Yes" });
        for (int i = 1; i <= kSidRows8; ++i) { const std::string n = std::to_string(i); const int k = ui(("listplay" + n).c_str(), ("List Play " + n).c_str(), 0, 2, 0); if (i == 1) listPlay0_ = k; }
        insDigiIdx_ = pick("insdigi", "Ins Digi", { "No", "Yes" });
        listKindIdx_ = ui("listkind", "List Kind", 0, 3, 0);
        for (int k = kNumSidCh; k < kNumUiCh; ++k)
        {
            const std::string n = std::to_string(k - kNumSidCh + 1);
            const int i = ui(("uich" + n).c_str(), ("Ui Ch " + n).c_str(), 0, sidGlyphs(k) - 1, 0);
            if (k == kNumSidCh) uiCh0_ = i;
        }
        tapSaveIdx_ = ui("tapsidsave", "Tap Sid Save", 0, 1, 0);
        saveIdx_ = ui("sidsave", "Sid Save", 0, 3, 0);           // SAVE AS PATTERN grey, green, SAVE ALL green, grey
        for (int i = 1; i <= kListRows; ++i) { const std::string n = std::to_string(i); const int k = ui(("listsign" + n).c_str(), ("List Sign " + n).c_str(), 0, 4, 0); if (i == 1) listSign0_ = k; }
        // 2.11: the finger on a list (an XY pad over the names; both go back to 0 when it lifts)
        for (int k = 0; k < 2; ++k)
        {
            mpc::Param p = mpc::floatParam(k ? "swipey" : "swipex", k ? "Swipe Y" : "Swipe X", 0.0f, 1.0f, 0.0f, "", 3);
            p.automatable = false;
            const int i = addParam(p);
            if (k == 0) swipeX_ = i;
        }
        dirAskIdx_ = pick("dirdelask", "Dir Del Ask", { "Off", "Ask", "Yes" });      // picture of the question: Ask = DELETE THE WHOLE FOLDER?
        // 2.13: MIDI files
        midiPage_   = pick("midipage", "Midi Page", { "No", "Yes" });
        midiVoices_ = ui("midivoices", "Midi Voices", 0, 1, 0);
        midiHeard_  = ui("midiheard", "Midi Heard", 0, 101, 0);           // 0 = "-", 1 + percent
        midiSave_   = ui("midisave", "Midi Save", 0, 2, 0);               // hidden, grey, green
        midiSend_   = ui("midisend", "Midi Send", 0, 2, 0);
        midiSaved_  = pick("midisaved", "Midi Saved", { "No", "Yes" });   // the note after saving A and B
        midiHelp_   = pick("midihelp", "Midi Help", { "No", "Yes" });
        midiTopic_  = pick("midihelptopic", "Midi Help Topic", topics);
        for (int i = 1; i <= 6; ++i) { const std::string n = std::to_string(i); const int k = ui(("midiwho" + n).c_str(), ("Midi Who " + n).c_str(), 0, midic::kNumWho - 1, 0); if (i == 1) midiWho0_ = k; }
        for (int i = 1; i <= kSidRows8; ++i) { const std::string n = std::to_string(i); const int k = ui(("listtag" + n).c_str(), ("List Tag " + n).c_str(), 0, 2, 0); if (i == 1) listTag0_ = k; }
        int libs = 0;
        const trk::LibIns* lib = trk::insLibrary(libs);
        for (int& m : insPitch_) m = -1;
        for (int i = 0; i < libs; ++i) libData_.push_back(trk::makeIns(lib[i].def));
        for (int k = 0; k < kNumSidKeep; ++k) sidKeep_[k] = getInt(sid0_ + k);
    }

    int  sidGet(int p) const { return getInt(sid0_ + p); }
    void sidShow(int p, int v) { setShown(sid0_ + p, v); }
    static int sidChoices(int p)   // detent switches: number of choices, 0 = a plain number
    {
        switch (p)
        {
            case kSidRows: return 6;
            case kSidChip: case kSidSkip: case kSidOffs: case kSidLoop: case kSidV1: case kSidV2: case kSidV3: case kSidDigi: return 2;
            default: return 0;
        }
    }
    int sidVal(int p) const { const int n = sidChoices(p); return n > 0 ? rast(sid0_ + p, n) : sidGet(p); }
    void sidPut(int p, int v)      // sets the logical value; a switch keeps its step if it is right already
    {
        const int n = sidChoices(p);
        if (sidVal(p) != v) sidShow(p, n > 0 ? rastStep(v, n) : v);
        sidLast_[p] = v;
    }

    // ---- 2.13: a MIDI file. VOICES, LISTEN and GAPS sit on plain numbers: a few clicks of the Q-Link per choice.
    bool sidMidi() const { return sidChosen_ && sidItem_.midi; }
    int  midiVoices() const { return sidVal(kSidTune) >= 3 ? 6 : 3; }
    int  midiPart() const { const int v = sidVal(kSidLength); return midiVoices() == 3 ? 0 : v <= kSidLenDef - 4 ? 1 : v >= kSidLenDef + 4 ? 2 : 0; }   // 0 both, 1 A, 2 B
    bool midiFill() const { return sidVal(kSidSpeed) > -3; }
    void midiSettings()                 // turned knobs
    {
        for (int p = kSidTune; p < kSidAll; ++p)
        {
            const int v = sidVal(p), was = sidLast_[p];
            if (v == was) continue;
            const trk::SidSet before = midiHeardSet_;
            const int part = midiHeardPart_;
            if (p == kSidTune) sidPut(p, mpc::clamp(v, 0, 5));
            else if (p == kSidLength) sidPut(p, mpc::clamp(v, kSidLenDef - 6, kSidLenDef + 6));
            else if (p == kSidSpeed) sidPut(p, mpc::clamp(v, -5, 0));
            else if (p >= kSidLoop) sidPut(p, sidDefault(p));       // LOOP and USE are not on this page
            else sidLast_[p] = v;
            if (sidAsked_ != kAskOff) { sidAsked_ = kAskOff; sidShow(kSidAsk, 0); }
            const trk::SidSet now = sidSet();
            if (!(now == sidSent_)) { setShown(midiSaved_, 0); if (sidHave_ != 0) sidSay("", 0); }
            if (sidPlay_.playing() && (!(before == now) || part != midiPart()))   // goes on with it at the same place
                sidPlayNow(before.from == now.from && before.to == now.to ? sidPlay_.seconds() : 0);
        }
    }
    void midiTick()                     // the pictures of a MIDI file
    {
        const bool on = sidMidi(), six = on && midiVoices() == 6;
        const trk::SidTune* t = on ? sidTuneShown() : nullptr;
        setShown(midiPage_, on ? 1 : 0);
        setShown(midiVoices_, six ? 1 : 0);
        setShown(midiHeard_, t != nullptr ? 1 + t->heard : 0);
        setShown(midiSave_, !six ? 0 : sidHave_ == 1 && sidReady() && !sidSaved_ ? 2 : 1);
        setShown(midiSend_, !six ? 0 : sidFileReady() ? 2 : 1);
        setShown(midiHelp_, on && getInt(helpIdx_) != 0 ? 1 : 0);
        for (int k = 0; k < 6; ++k) setShown(midiWho0_ + k, !on || k >= midiVoices() ? 0 : t != nullptr && t->who[k] > 0 ? t->who[k] : (int)midic::kWhoNone);
    }

    // ---- the chosen file and its defaults
    int sidSongs() const { return sidChosen_ ? mpc::clamp(sidItem_.songs, 1, trk::SidWorker::kMaxTunes) : 1; }
    int sidTuneNow() const { return sidVal(kSidTune) % sidSongs(); }                      // from 0
    bool sidAll() const { return sidSongs() > 1 && sidGet(kSidAll) != 0; }
    int sidDefault(int p) const
    {
        switch (p)
        {
            case kSidTune:   return sidChosen_ ? mpc::clamp(sidItem_.start - 1, 0, sidSongs() - 1) : 0;
            case kSidLength: return kSidLenDef;
            case kSidChip:   return sidChosen_ && sidItem_.c8580 ? 1 : 0;
            case kSidFrom:   return 1;
            case kSidSkip: case kSidOffs: case kSidV1: case kSidV2: case kSidV3: case kSidDigi: return 1;
            default:         return 0;
        }
    }
    const trk::SidTune* sidTuneShown() const   // the numbers under RESULT and the measured values
    {
        if (sidHave_ == 0) return nullptr;
        const trk::SidTune& t = sid_.tune(sidHave_ == 2 ? sidTuneNow() : sidSentTune_);
        return t.state == trk::SidTune::kOk || t.state == trk::SidTune::kFailed ? &t : nullptr;
    }
    bool sidIsChanged(int p) const
    {
        if (!sidChosen_ || p == kSidFile || p == kSidAll) return false;
        if (sidItem_.midi && (p == kSidTune || p == kSidLength || p == kSidSpeed))
            return p == kSidTune ? midiVoices() != 3 : p == kSidSpeed && !midiFill();
        if (p == kSidTune) return sidTuneNow() != sidDefault(p);
        if (p == kSidLoopAt) return sidVal(kSidLoop) == 1;
        if (p == kSidRows)
        {
            const int rpb = kSidRpb[mpc::clamp(sidVal(p), 0, 5)];
            return rpb != 0 && rpb != sidRpb0_;                      // what was measured, set by hand: still white
        }
        return sidVal(p) != sidDefault(p);
    }
    void sidDefaults(bool tuneToo)
    {
        for (int p = kSidTune; p < kSidAll; ++p) if (p != kSidTune || tuneToo) sidPut(p, sidDefault(p));
    }
    void sidSay(const char* text, int colour) { std::snprintf(sidMsg_, sizeof(sidMsg_), "%s", text); sidMsgCol_ = colour; }
    void sidForget(const char* text = "", int colour = kColWhite)   // the result does not belong to the settings any more
    {
        setShown(midiSaved_, 0);
        sidHave_ = 0;
        sidSaved_ = false;
        sidAsked_ = kAskOff;
        if (sidGet(kSidAsk) != 0) sidShow(kSidAsk, 0);
        if (sid_.busy()) { sid_.cancel(); sidDrop_ = true; }
        sidSay(text, colour);
    }
    void sidChoose(int file)
    {
        sidForget();
        sidChosen_ = file >= 0 && file < sid_.count();
        if (sidChosen_) sidItem_ = sid_.item(file);
        sidSpeed0_ = sidRpb0_ = 0;
        if (sidChosen_) sidPut(kSidFile, file);
        sidShow(kSidAll, 0);
        sidDefaults(true);
        sid_.setSelected(sidChosen_ ? file : -1);
        if (sidPlay_.playing()) { if (sidChosen_) sidPlayNow(); else sidPlay_.stop(); }   // it goes on with the new one
    }
    void sidPlayNow(int from = 0)
    {
        midiHeardSet_ = sidSet(); midiHeardPart_ = midiPart();
        sidPlay_.play(sidGet(kSidFile), sidItem_.name, sidTuneNow(), midiHeardSet_, midiHeardPart_, from);
    }
    void sidPlayPress()
    {
        if (sidPlay_.playing()) sidPlay_.stop();
        else if (sidChosen_) sidPlayNow();
        else if (sid_.count() > 0) listOpen(kKindNone);          // nothing chosen yet: the list has play buttons, too
    }
    trk::SidSet sidSet() const
    {
        trk::SidSet s;
        s.rpb = kSidRpb[mpc::clamp(sidVal(kSidRows), 0, 5)];
        if (sidMidi())
        {
            s.midi = true;
            s.from = sidVal(kSidFrom); s.to = sidVal(kSidTo); s.voices = midiVoices();
            s.arp = sidVal(kSidChip) == 0; s.fill = midiFill(); s.drums = sidVal(kSidSkip) == 1; s.bends = sidVal(kSidOffs) == 1;
            return s;
        }
        s.speed = sidVal(kSidSpeed) != 0 && !sidAll() ? sidSpeedNow() : 0;
        s.loopAuto = sidVal(kSidLoop) == 0;
        s.loop = s.loopAuto ? 0 : sidVal(kSidLoopAt);
        s.from = sidVal(kSidFrom); s.to = sidVal(kSidTo);
        s.trim = sidVal(kSidSkip) == 1; s.offs = sidVal(kSidOffs) == 1; s.c8580 = sidVal(kSidChip) == 1;
        s.voice[0] = sidVal(kSidV1) == 1; s.voice[1] = sidVal(kSidV2) == 1; s.voice[2] = sidVal(kSidV3) == 1; s.voice[3] = sidVal(kSidDigi) == 1;
        return s;
    }
    int sidSpeedNow() const   // 1/100 frames per row; turned: in steps of 1/4 from the measured one
    {
        const int k = sidVal(kSidSpeed);
        return k == 0 || sidSpeed0_ == 0 ? sidSpeed0_ : mpc::clamp((sidSpeed0_ + 12) / 25 * 25 + 25 * k, 100, 6000);
    }

    // ---- the lists
    int listCount() const
    {
        switch (listKind_)
        {
            case kKindFiles: return fileRows_;
            case kKindIns:   return trk::kNumIns;
            case kKindDigi:  return digiRows_;
            default:         return sid_.count();
        }
    }
    int listRows() const { return listKind_ != kKindNone ? kListRows : kSidRows8; }
    int listSelected() const
    {
        switch (listKind_)
        {
            case kKindFiles:   // the file, or its folder while that is closed
            {
                const int f = fileNow(), g = files_.folderOf(f), want = dirSel_ >= 0 ? -dirSel_ - 1 : g >= 0 && !folderIsOpen(g) ? -g - 1 : f;
                for (int i = 0; i < fileRows_; ++i) if (fileRow_[i] == want) return i;
                return -1;
            }
            case kKindIns:   return mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1);
            case kKindDigi:  for (int i = 0; i < digiRows_; ++i) if (digiRow_[i] == curDigi()) return i; return -1;
            default:         return sidChosen_ ? sidGet(kSidFile) : -1;
        }
    }
    // the pattern files with their folders: one folder can be open. A row is a file's number, or -1 - the
    // number of the folder's first file.
    int fileNow() const { const int n = files_.count(); return n > 0 ? ((getInt(kTrkFile) % n) + n) % n : -1; }
    bool folderIsOpen(int first) const { return openDir_[0] != 0 && std::strncmp(files_.folderName(first), openDir_, sizeof(openDir_)) == 0; }
    void folderOpen(int first)
    {
        std::memset(openDir_, 0, sizeof(openDir_));
        if (first >= 0) std::memcpy(openDir_, files_.folderName(first), sizeof(openDir_) - 1);
    }
    void listFiles()
    {
        const int f = fileNow();
        if (f != listFile_) { listFile_ = f; dirSel_ = -1; if (files_.folderOf(f) >= 0) folderOpen(files_.folderOf(f)); }   // the wheel went into it
        fileRows_ = 0;
        for (int i = 0, n = files_.count(); i < n && fileRows_ + 1 < (int)(sizeof(fileRow_) / sizeof(fileRow_[0])); ++i)
        {
            const int g = files_.folderOf(i);
            if (g == i) fileRow_[fileRows_++] = (int16_t)(-g - 1);
            if (g < 0 || folderIsOpen(g)) fileRow_[fileRows_++] = (int16_t)i;
        }
    }
    void listDigis()    // only the numbers that have a sound
    {
        digiRows_ = 0;
        for (int i = 1; i < trk::kNumDigis; ++i) if (digis_.get(i) != nullptr) digiRow_[digiRows_++] = i;
    }
    void listSetTop(int top)
    {
        const int most = std::max(0, listCount() - listRows());
        listTop_ = mpc::clamp(top, 0, most);
        listScroll_ = most > 0 ? kListSteps - (listTop_ * kListSteps + most / 2) / most : kListSteps;
        sidShow(kListScroll, listScroll_);
    }
    void listClose() { dirSel_ = -1; sidShow(kListOpen, 0); setShown(listKindIdx_, 0); }
    void listOpen(int kind)
    {
        listKind_ = kind;
        dirSel_ = -1;
        if (kind == kKindDigi) listDigis();
        if (kind == kKindFiles) { folderOpen(-1); listFile_ = -1; listFiles(); }
        if (listCount() <= 0) { listClose(); return; }
        sidShow(kListOpen, kind == kKindNone ? kLiSid : kLiFiles);
        setShown(listKindIdx_, kind);
        listSel_ = listSelected();
        listSetTop(listSel_ - 3);
    }

    // 2.11: swiping. The list follows the finger row by row; a touch that hardly moved is a tap. Returns the
    // row tapped (when the finger lifts), else -1. Lifted = X and Y are both 0. They arrive one after the
    // other, so a Y of 0 alone only counts (as the lower edge) once it has stood for a moment.
    int swipeSync(int rows)
    {
        const float x = get(swipeX_), y = get(swipeX_ + 1);
        if (x <= 0.0f && y <= 0.0f)
        {
            const bool tap = swipeDown_ && !swipeMoved_;
            swipeDown_ = false; swipeZero_ = 0.0f;
            return tap ? mpc::clamp((int)swipeFrom_, 0, rows - 1) : -1;
        }
        if (y <= 0.0f && (swipeZero_ += swipeDt_) < 0.06f) return -1;
        if (y > 0.0f) swipeZero_ = 0.0f;
        const float at = (1.0f - y) * ((float)(rows * kRowDy + kSwipeMore) / (float)kRowDy);   // in rows, from the top
        if (!swipeDown_) { swipeDown_ = true; swipeMoved_ = false; swipeFrom_ = at; swipeTop_ = listTop_; return -1; }
        const float by = swipeFrom_ - at;
        if (std::fabs(by) > 0.5f) swipeMoved_ = true;       // from here on the list moves
        if (swipeMoved_)
        {
            const int top = mpc::clamp(swipeTop_ + (int)std::floor(by + 0.5f), 0, std::max(0, listCount() - rows));
            if (top != listTop_) listSetTop(top);
        }
        return -1;
    }

    // Once per block, after the TRACKER page.
    void sidUiSync()
    {
        if (sidBase_)   // after a load: this page stays as it was, and loaded button values are no presses
        {
            sidBase_ = false;
            for (int k = 0; k < kNumSidKeep; ++k) { sidShow(k, sidKeep_[k]); sidLast_[k] = sidVal(k); }
            sidLastAll_ = sidGet(kSidAll);
            for (int k = kTapBox; k < kListOpen; ++k) sidTap_[k - kTapBox] = sidGet(k);
            for (int k = 0; k < kNumTap2; ++k) tap2Last_[k] = getInt(tap2_ + k);
            saveLast_ = getInt(tapSaveIdx_);
            listClose(); sidShow(kSidAsk, 0); sidAsked_ = kAskOff; setShown(midiSaved_, 0);
            setShown(swipeX_, 0); setShown(swipeX_ + 1, 0); swipeDown_ = false;
        }
        bool tap2[kNumTap2];
        for (int k = 0; k < kNumTap2; ++k)
        {
            const int t = getInt(tap2_ + k);
            tap2[k] = t != tap2Last_[k];
            tap2Last_[k] = t;
        }
        bool tap[kListOpen - kTapBox];
        for (int k = 0; k < kListOpen - kTapBox; ++k)
        {
            const int t = sidGet(kTapBox + k);
            tap[k] = t != sidTap_[k];
            sidTap_[k] = t;
        }
        auto tapped = [&tap](int p) { return tap[p - kTapBox]; };

        {   // the help of this page starts with its intro, too
            const int h = getInt(helpIdx_) != 0 ? 1 : 0;
            if (h == 1 && sidHelpPrev_ == 0) { setShown(sidHelpIdx_, 0); setShown(midiTopic_, 0); if (sidGet(kListOpen) != 0) listClose(); }
            sidHelpPrev_ = h;
        }
        int at = -1;
        if (sid_.listMoved(at))   // files came or went
        {
            if (sidChosen_)
            {
                if (at < 0) { sidChoose(-1); sidSay("THE FILE IS GONE", kColRed); }
                else sidPut(kSidFile, at);
            }
            if (sidGet(kListOpen) == kLiSid) { listSel_ = listSelected(); listSetTop(listTop_); }
            sid_.setSelected(sidChosen_ ? sidGet(kSidFile) : -1);
        }
        if (sidChosen_ == false && sidGet(kSidFile) != 0 && sid_.count() == 0) sidPut(kSidFile, 0);

        if (sidPlay_.ended()) sidSay("THIS TUNE CANNOT BE PLAYED", kColRed);
        if (tap2[kTapPlay]) sidPlayPress();
        listSync(tapped, tap2);

        // Q-Link 1 and the data wheel
        if (sidGet(kSidFile) != sidLast_[kSidFile])
        {
            const int n = sid_.count();
            if (n > 0) sidChoose(sidChosen_ ? ((sidGet(kSidFile) % n) + n) % n : 0);   // the first turn takes the first file
            else sidPut(kSidFile, 0);
        }

        // ---- questions
        const int ask = sidGet(kSidAsk);
        if (ask == kAskYes)
        {
            const int what = sidAsked_;
            sidShow(kSidAsk, 0);
            sidAsked_ = kAskOff;
            if (what == kAskDefaults) sidDefaults(true);
            else if (what == kAskAll) sidStart(true);
            else if (what == kAskReplace) sidSendPend_ = sidFileReady();
        }
        else if (ask == 0) sidAsked_ = kAskOff;
        else if (ask != sidAsked_) sidShow(kSidAsk, 0);          // never from a project

        if (sidMidi()) midiSettings(); else sidSettings();

        // ---- buttons
        if (tapped(kTapReset) && sidAnyChanged()) sidQuestion(kAskDefaults);
        if (tapped(kTapConvert))
        {
            if (sid_.busy()) { sid_.cancel(); sidForget("STOPPED", kColYellow); }
            else if (sidChosen_)
            {
                if (sidAll() && sidSongs() > 5) sidQuestion(kAskAll);
                else sidStart(sidAll());
            }
        }
        const int saveNow = getInt(tapSaveIdx_);
        const bool saveTap = saveNow != saveLast_;
        saveLast_ = saveNow;
        if (saveTap && !sidLoading_ && !sidSendPend_ && (sidHave_ == 2 || (sidHave_ == 1 && sidReady()))) sidSavePend_ = true;
        if (tapped(kTapSend) && !sid_.busy() && !sidLoading_ && !sidSendPend_)
        {
            setShown(midiSaved_, 0);
            if (sidFileReady())
            {
                sidPlay_.stop();
                if (pattern_.blank()) sidSendPend_ = true;
                else sidQuestion(kAskReplace);
            }
            else if (sidHave_ == 2 && sidSaved_) sidSay("THIS TUNE WAS SKIPPED", kColYellow);
            else if (sidHave_ == 2 || (sidHave_ == 1 && sidReady())) sidSay("SAVE IT FIRST", kColYellow);
        }
        // Not before a setting that was just turned is in it. The saved file goes to the tracker the way
        // every file does (trkFileSync picks it up).
        if (!sid_.busy() && (sidHave_ != 1 || sidSent_ == sidSet()))
        {
            if (sidSavePend_)
            {
                sidSavePend_ = false;
                if (sidHave_ != 0 && (sidHave_ == 2 || sidReady()) && sid_.requestSaveAll()) { sidWork_ = 3; sidSay("", 0); }
            }
            else if (sidSendPend_)
            {
                if (!sidFileReady()) sidSendPend_ = false;
                else if (files_.requestLoadPath(&sid_.savedPath(sidTuneOut()))) { sidSendPend_ = false; sidLoading_ = true; }
            }
        }
        if (sidHave_ == 0) sidSavePend_ = sidSendPend_ = false;

        sidResults();
        // a turned setting: the tune is cut again at once (it need not be played again)
        if (sidHave_ == 1 && !sid_.busy() && !sidLoading_ && !(sidSent_ == sidSet()))
        {
            const trk::SidSet s = sidSet();
            if (sid_.requestRecut(s)) { sidSent_ = s; sidWork_ = 2; sidSaved_ = sidSendPend_ = false; }
        }

        // ---- what is shown and hidden
        sidShow(kSidMulti, sidSongs() > 1 ? 1 : 0);
        sidShow(kSidGo, sid_.busy() && sidWork_ == 1 && !sidDrop_ ? 2 : sidChosen_ && !sid_.busy() ? 1 : sidWork_ == 1 || !sidChosen_ ? 0 : 1);
        sidShow(kSidDone, sidFileReady() ? 1 : 0);
        setShown(saveIdx_, sidHave_ == 2 ? (sidSaved_ ? 3 : 2) : sidHave_ == 1 && sidReady() && !sidSaved_ ? 1 : 0);
        sidShow(kSidChanged, sidAnyChanged() ? 1 : 0);
        for (int k = 0; k < kNumSidKeep; ++k) sidKeep_[k] = sidGet(k);
    }
    bool sidReady() const { return sid_.tune(sidSentTune_).state == trk::SidTune::kOk; }
    int sidTuneOut() const { return sidHave_ == 2 ? sidTuneNow() : sidSentTune_; }     // the tune TO TRACKER takes
    bool sidFileReady() const { return sidHave_ != 0 && sidSaved_ && !sid_.busy() && !sid_.savedPath(sidTuneOut()).empty(); }
    bool sidAnyChanged() const { for (int p = kSidTune; p < kSidAll; ++p) if (sidIsChanged(p)) return true; return false; }
    void sidQuestion(int what) { setShown(midiSaved_, 0); sidAsked_ = what; sidShow(kSidAsk, what); if (sidGet(kListOpen) == kLiSid) listClose(); }
    void sidStart(bool all)
    {
        const trk::SidSet s = sidSet();
        if (sidLoading_ || !sid_.requestConvert(sidGet(kSidFile), sidTuneNow(), all, sidVal(kSidLength) * 10, s)) return;
        setShown(midiSaved_, 0);
        sidSent_ = s; sidSentTune_ = sidTuneNow(); sidWork_ = 1; sidWorkAll_ = all; sidHave_ = 0; sidDrop_ = sidSaved_ = false;
        sidSay("", 0);
    }

    template <class T> void listSync(const T& tapped, const bool* tap2)
    {
        const int open = sidGet(kListOpen);
        const int insKind = curVoice_ == trk::kDigi ? kKindDigi : kKindIns;
        auto field = [&](int kind) { if (open != 0 && listKind_ == kind) listClose(); else listOpen(kind); };
        if (tapped(kTapBox)) { field(kKindNone); return; }
        if (tapped(kTapFileBox)) { field(kKindFiles); return; }
        if (tap2[kTapInsBox]) { field(insKind); return; }
        if (open == 0) { swipeDown_ = false; return; }
        setShown(midiSaved_, 0);
        if ((listKind_ == kKindIns || listKind_ == kKindDigi) && listKind_ != insKind) { listOpen(insKind); return; }   // the cursor moved
        if (listKind_ == kKindDigi) listDigis();
        if (listKind_ == kKindFiles) listFiles();
        const int n = listCount(), rows = listRows();
        if (n <= 0) { listClose(); return; }
        for (int r = 0; r < kSidRows8 && listKind_ == kKindNone; ++r)     // play beside a name: chooses it, the list stays
            if (tap2[kTapRowPlay0 + r] && listTop_ + r < n)
            {
                const int i = listTop_ + r;
                if (sidPlay_.playing() && sidChosen_ && i == sidGet(kSidFile)) sidPlay_.stop();
                else
                {
                    if (!sidChosen_ || i != sidGet(kSidFile)) sidChoose(i);
                    if (!sidPlay_.playing()) sidPlayNow();
                }
                listSel_ = listSelected();
                return;
            }
        if (listTop_ > std::max(0, n - rows)) listSetTop(listTop_);
        const int touched = swipeSync(rows);
        for (int r = 0; r < rows; ++r)
            if ((r == touched || tapped(kTapRow0 + r)) && listTop_ + r < n)
            {
                const int i = listTop_ + r;
                if (listKind_ == kKindNone) sidChoose(i);
                else if (listKind_ == kKindIns) setShown(kTrkCurIns, i);
                else if (listKind_ == kKindDigi) setShown(curDigiIdx_, digiRow_[i]);     // heard at once (the TRACKER page sees it)
                else
                {
                    const int f = fileRow_[i];
                    if (f < 0)                                   // a folder: opens or closes, the list stays
                    {
                        const int g = -f - 1;
                        const bool opens = !folderIsOpen(g);
                        folderOpen(opens ? g : -1);
                        listFiles();
                        dirSel_ = g;                             // 2.11: chosen, too: DEL deletes all of it
                        int row = 0;                             // it may have moved up: another one was open above it
                        while (row + 1 < fileRows_ && fileRow_[row] != f) ++row;
                        int top = std::min(listTop_, row);
                        if (opens) top = std::max(top, std::min(row, row + files_.folderSize(g) + 1 - rows));
                        listSetTop(top);
                        listSel_ = listSelected();
                        return;
                    }
                    if (files_.kindOf(f) == 0) return;           // "(STICK: 3 FILES)" is no file
                    fileWantLeft_ = 0;
                    setShown(kTrkFile, f);
                }
                listClose();
                return;
            }
        if (tapped(kTapListUp)) listSetTop(listTop_ - (rows - 1));
        if (tapped(kTapListDown)) listSetTop(listTop_ + rows - 1);
        const int scroll = sidGet(kListScroll);                  // the bar was dragged
        if (scroll != listScroll_)
        {
            const int most = std::max(0, n - rows);
            if (most == 0) listSetTop(0);
            else { listTop_ = ((kListSteps - scroll) * most + kListSteps / 2) / kListSteps; listScroll_ = scroll; }
        }
        const int sel = listSelected();                          // the knob or the data wheel moved the choice
        if (sel != listSel_)
        {
            listSel_ = sel;
            if (sel >= 0 && (sel < listTop_ || sel >= listTop_ + rows)) listSetTop(sel < listTop_ ? sel : sel - rows + 1);
        }
    }

    void sidSettings()   // turned knobs
    {
        const bool allNow = sidGet(kSidAll) != 0;
        if (allNow != (sidLastAll_ != 0))
        {
            sidLastAll_ = allNow ? 1 : 0;
            if (sidSongs() > 1) sidForget();
        }
        for (int p = kSidTune; p < kSidAll; ++p)
        {
            const int v = sidVal(p), was = sidLast_[p];
            if (v == was) continue;
            sidLast_[p] = v;
            if (!sidChosen_) { sidPut(p, sidDefault(p)); continue; }
            if (sidAsked_ != kAskOff) { sidAsked_ = kAskOff; sidShow(kSidAsk, 0); }
            if (p == kSidTune)
            {
                if (v % sidSongs() == was % sidSongs()) continue;
                if (sidPlay_.playing()) sidPlayNow();
                if (sidAll()) continue;                          // only looks at another tune's result
                sidSpeed0_ = sidRpb0_ = 0;
                sidPut(kSidSpeed, 0);
                sidForget();
            }
            else if (p == kSidLength) { sidForget(sidHave_ != 0 ? "CHANGED: CONVERT AGAIN" : "", kColYellow); }
            else if (p == kSidSpeed && (sidSpeed0_ == 0 || sidAll())) sidPut(kSidSpeed, 0);   // nothing measured yet
            else
            {
                if (p == kSidLoopAt && sidVal(kSidLoop) == 0) sidPut(kSidLoop, 1);
                if (sidHave_ == 2 || (sid_.busy() && sidWork_ == 1 && sidWorkAll_)) sidForget("CHANGED: CONVERT AGAIN", kColYellow);
                else sidSay("", 0);
            }
        }
    }

    void sidResults()   // answers of the worker
    {
        const trk::SidWorker::Result r = sid_.poll();
        if (r == trk::SidWorker::kIdle) return;
        const bool drop = sidDrop_;
        sidDrop_ = false;
        if (drop) { sidWork_ = 0; return; }
        char b[40];
        switch (r)
        {
        case trk::SidWorker::kConverted: case trk::SidWorker::kRecut:
            sidHave_ = 1; sidMeasured();
            break;
        case trk::SidWorker::kConvertedAll:
            sidHave_ = 2;
            std::snprintf(b, sizeof(b), "%d TUNE%s CONVERTED", sid_.converted(), sid_.converted() == 1 ? "" : "S");
            sidSay(b, kColGreen);
            break;
        case trk::SidWorker::kSaved:
            sidSaved_ = true;
            if (sidHave_ == 1)                                   // "TETRIS 1 SAVED"; a long name alone, in green
            {
                char name[32];
                sid_.savedName(sidSentTune_, name, sizeof(name));
                if (sidMidi() && sid_.pair())                    // "NIGHT DRIVE A + B", and a note what to do with B
                {
                    char second[32];
                    sid_.savedName(1, second, sizeof(second));
                    const char* sp = std::strrchr(second, ' ');
                    std::snprintf(b, sizeof(b), "%s +%s", name, sp != nullptr ? sp : " B");
                    setShown(midiSaved_, 1);
                    sidSay(b, kColGreen);
                    break;
                }
                std::snprintf(b, sizeof(b), std::strlen(name) + 6 <= (size_t)kNStat ? "%s SAVED" : "%s", name);
            }
            else std::snprintf(b, sizeof(b), "%d PATTERN FILE%s SAVED", sid_.saved(), sid_.saved() == 1 ? "" : "S");
            sidSay(b, kColGreen);
            break;
        case trk::SidWorker::kFailed:
            // too long for the tracker: the numbers show, and TO BAR can still make it fit
            if (sidWork_ != 3) sidHave_ = !sidWorkAll_ && sid_.tune(sidSentTune_).state == trk::SidTune::kFailed ? 1 : 0;
            if (sidHave_ == 1) sidMeasured();
            sidSay(sid_.error(), kColRed);
            break;
        default: sidSay("STOPPED", kColYellow); break;
        }
        sidWork_ = 0;
    }
    void sidMeasured()
    {
        const trk::SidTune& t = sid_.tune(sidSentTune_);
        sidSpeed0_ = t.speed0; sidRpb0_ = t.rpb0;
        if (sidVal(kSidLoop) == 0) sidPut(kSidLoopAt, mpc::clamp(t.loop, 0, trk::kOrderMax - 1));   // the loop it found
        sidMsg_[0] = 0;
    }
    void sidLoaded(bool ok)   // trkFileSync: the song is in the tracker
    {
        sidLoading_ = false;
        if (!ok) sidSaved_ = false;                              // deleted meanwhile: SAVE can write it again
        sidSay(ok ? "LOADED - OPEN TRACKER PAGE" : "FILE IS GONE: SAVE IT AGAIN", ok ? kColGreen : kColRed);
    }

    // ---- the pictures, 25 times a second
    // text into n letters from `at`; colour, half shift of centred text as sidGlyphs() lays them out
    void sidText(int at, int n, const char* text, int colour, bool centred = false, bool right = false)
    {
        const int len = std::min((int)std::strlen(text), n), kind = sidGlyphs(at) / kNumFileGlyphs;
        const int pad = centred ? (n - len) / 2 : right ? n - len : 0;
        const bool half = centred && kind == 6 && ((n - len) & 1) != 0;
        for (int i = 0; i < n; ++i)
        {
            int g = 0;
            if (i >= pad && i < pad + len)
            {
                const char* p = std::strchr(kFileGlyphs, std::toupper((unsigned char)text[i - pad]));
                g = p && *p ? (int)(p - kFileGlyphs) : kNumFileGlyphs - 1;
                if (g > 0) g += kNumFileGlyphs * (kind == 6 ? 2 * colour + (half ? 1 : 0) : colour);
            }
            sidWant_[at + i] = (int16_t)g;
        }
    }
    void sidViewTick()
    {
        char b[48];
        const int count = sid_.count(), open = sidGet(kListOpen);
        // title and big box
        std::snprintf(b, sizeof(b), "%d", count);
        sidText(kLCount, kNCount, b, kColWhite, false, true);
        sidShow(kSidBox, sidChosen_ ? 2 : count > 0 ? 1 : 0);
        const bool plays = sidPlay_.playing();
        setShown(playingIdx_, plays ? 1 : 0);
        std::snprintf(b, sizeof(b), "%d:%02d", std::min(99, sidPlay_.seconds() / 60), sidPlay_.seconds() % 60);
        sidText(kLTime, kNTime, plays ? b : "", kColYellow);
        midiTick();
        fieldsTick();
        sidText(kLName, kNName, sidChosen_ ? sidItem_.name : "", 0);
        // the list
        if (open != 0)
        {
            const int n = listCount(), rows = listRows(), sel = listSelected();
            for (int r = 0; r < kListRows; ++r)
            {
                const int i = listTop_ + r;
                const bool in = r < rows && i < n;
                char name[trk::FileWorker::kNameLen] = {};
                int info = 0;
                int sign = 0;                                    // + or - of a folder, the line to its files
                if (listKind_ != kKindFiles || !in) setShown(listSign0_ + r, 0);
                if (r < kSidRows8) setShown(listTag0_ + r, listKind_ != kKindNone || !in ? 0 : sid_.item(i).midi ? 2 : 1);
                if (listKind_ == kKindNone && r < kSidRows8) setShown(listPlay0_ + r, !in ? 0 : plays && i == sel ? 2 : 1);
                if (in && (listKind_ == kKindIns || listKind_ == kKindDigi))
                {   // the number in the colour of its column, then the name
                    const bool dg = listKind_ == kKindDigi;
                    const int k = dg ? digiRow_[i] : i;
                    const char num[3] = { k == 0 ? '-' : trk::insChar(k), k == 0 ? '-' : (char)0, 0 };
                    if (dg) { const trk::DigiData* d = digis_.get(k); std::snprintf(name, sizeof(name), "%s", d != nullptr ? d->name.c_str() : ""); }
                    else insName(k, name);
                    sidText(kLList + r * kNList, 3, num, dg ? 3 : 2);
                    sidText(kLList + r * kNList + 3, kNList - 3, name, i == sel ? 1 : 0);
                    sidShow(kListLook0 + r, i == sel ? 1 : 0);
                    sidShow(kListInfo0 + r, 0);
                    continue;
                }
                if (in && listKind_ == kKindFiles)
                {
                    const int f = fileRow_[i], g = f < 0 ? -f - 1 : files_.folderOf(f);
                    if (f < 0)
                    {
                        std::snprintf(name, sizeof(name), "  %.29s", files_.folderName(g));
                        info = kInfoMine + mpc::clamp(files_.folderSize(g), 1, 99);
                        sign = folderIsOpen(g) ? 2 : 1;
                    }
                    else
                    {
                        char plain[trk::FileWorker::kNameLen];
                        files_.nameInto(f, plain);
                        std::snprintf(name, sizeof(name), "%s%.29s", g >= 0 ? "  " : "", plain);
                        info = files_.kindOf(f) == 0 ? 0 : files_.kindOf(f) == 1 ? kInfoBuiltIn : kInfoMine;
                        if (g >= 0) sign = i + 1 < n && fileRow_[i + 1] >= 0 && files_.folderOf(fileRow_[i + 1]) == g ? 3 : 4;
                    }
                    setShown(listSign0_ + r, sign);
                }
                else if (in) { const trk::SidItem& it = sid_.item(i); std::memcpy(name, it.name, sizeof(name)); info = it.midi ? 0 : mpc::clamp(it.songs, 1, 99); }
                sidText(kLList + r * kNList, kNList, name, i == sel ? 1 : sign == 1 || sign == 2 ? 4 : 0);
                sidShow(kListLook0 + r, in && i == sel ? 1 : 0);
                sidShow(kListInfo0 + r, info);
            }
        }
        // the tune
        const bool midi = sidMidi();
        if (midi)                                                // tracks (3 letters) and notes, on two lines of the page
        {
            const trk::SidTune* m = sidTuneShown();
            std::snprintf(b, sizeof(b), "%d", std::min(999, sidItem_.tracks));
            sidText(kLAuthor, 3, b, kColWhite);
            if (m != nullptr) std::snprintf(b, sizeof(b), "%d", m->notes); else std::snprintf(b, sizeof(b), "-");
            sidText(kLAuthor + 3, kNAuthor - 3, b, kColWhite);
        }
        else sidText(kLAuthor, kNAuthor, !sidChosen_ ? "-" : sidItem_.author[0] ? sidItem_.author : "?", kColWhite);
        std::snprintf(b, sizeof(b), "%d", sidSongs());
        sidText(kLTunes, kNTunes, sidChosen_ ? b : "-", kColWhite);
        sidShow(kSidType, !sidChosen_ ? 0 : 1 + (sidItem_.rsid ? 2 : 0) + (sidItem_.ntsc ? 1 : 0));
        // the result
        const trk::SidTune* t = sidTuneShown();
        for (int k = 0; k < 6; ++k)
        {
            std::snprintf(b, sizeof(b), "-");
            if (t != nullptr) switch (k)
            {
                case 0: std::snprintf(b, sizeof(b), "%d OF %d", t->patterns, trk::kSlots); break;
                case 1: std::snprintf(b, sizeof(b), "%d", t->bars); break;
                case 2: sidNumber(b, sizeof(b), t->bpm100, " BPM"); break;
                case 3: std::snprintf(b, sizeof(b), "%d OF %d", t->instruments, trk::kNumIns - 1); break;
                case 4: if (midi) b[0] = 0; else std::snprintf(b, sizeof(b), "%d", t->digis); break;      // HEARD is a picture
                default: if (midi) std::snprintf(b, sizeof(b), midiVoices() == 6 ? "2 - A + B" : "1"); else std::snprintf(b, sizeof(b), "POS %02X", (unsigned)t->loop); break;
            }
            if (midi && k == 4) b[0] = 0;
            sidText(kLRes + k * kNRes, kNRes, b, t != nullptr ? kColGreen : kColWhite);
        }
        // the twelve values
        for (int p = kSidChip; p <= kSidDigi; ++p)
        {
            const int v = sidVal(p);
            if (midi && p >= kSidLoop) { sidText(kLVal + (p - kSidChip) * kNVal, kNVal, "", kColWhite); sidShow(kSidMark0 + p - kSidChip, 0); continue; }
            if (midi && p <= kSidSpeed) std::snprintf(b, sizeof(b), p == kSidChip ? (v ? "ONE" : "ARP") : midiFill() ? "FILL" : "OFF");
            else switch (p)
            {
                case kSidChip:   std::snprintf(b, sizeof(b), v ? "8580" : "6581"); break;
                case kSidSpeed:  if (sidSpeed0_ == 0 || sidAll()) std::snprintf(b, sizeof(b), "AUTO"); else sidNumber(b, sizeof(b), sidSpeedNow(), "", true); break;
                case kSidFrom:   std::snprintf(b, sizeof(b), "%d", v); break;
                case kSidTo:     if (v == 0) std::snprintf(b, sizeof(b), "END"); else std::snprintf(b, sizeof(b), "%d", v); break;
                case kSidLoop:   std::snprintf(b, sizeof(b), v ? "SET" : "AUTO"); break;
                case kSidLoopAt: if (sidVal(kSidLoop) == 0 && sidHave_ != 1) std::snprintf(b, sizeof(b), "--"); else std::snprintf(b, sizeof(b), "%02X", (unsigned)v); break;
                default:         std::snprintf(b, sizeof(b), v ? "ON" : "OFF"); break;
            }
            sidText(kLVal + (p - kSidChip) * kNVal, kNVal, b, sidIsChanged(p) ? kColOrange : kColWhite, true);
            sidShow(kSidMark0 + p - kSidChip, sidIsChanged(p) ? 1 : 0);
        }
        // which file (second line of the big box), and the values under the knobs
        std::snprintf(b, sizeof(b), "%d OF %d", sidGet(kSidFile) + 1, count);
        sidText(kLKnob, kNKnob, sidChosen_ ? b : "", kColWhite);
        std::snprintf(b, sizeof(b), "%d OF %d", sidTuneNow() + 1, sidSongs());
        sidText(kLKnob + kNKnob, kNKnob, midi ? "" : sidChosen_ ? b : "-", sidIsChanged(kSidTune) ? kColOrange : kColWhite);
        if (midi) std::snprintf(b, sizeof(b), "%s", midiVoices() == 3 ? "ALL" : midiPart() == 0 ? "A + B" : midiPart() == 1 ? "PART A" : "PART B");
        else std::snprintf(b, sizeof(b), "%d SEC", sidVal(kSidLength) * 10);
        sidText(kLKnob + 2 * kNKnob, kNKnob, b, sidIsChanged(kSidLength) ? kColOrange : kColWhite);
        const int rows = sidVal(kSidRows) > 0 ? kSidRpb[mpc::clamp(sidVal(kSidRows), 0, 5)] : t != nullptr ? t->rpb0 : 0;
        if (rows > 0) std::snprintf(b, sizeof(b), "%d PER BEAT", rows); else std::snprintf(b, sizeof(b), "AUTO");
        sidText(kLKnob + 3 * kNKnob, kNKnob, b, sidIsChanged(kSidRows) ? kColOrange : kColWhite);
        // status: what is going on, else the last answer, else what to do next
        int colour = kColWhite, prog = 0;
        const int pc = mpc::clamp(sid_.percent(), 0, 100);
        const bool working = sid_.busy() && !sidDrop_;
        if (working && sidWork_ == 1)
        {
            if (sidWorkAll_) std::snprintf(b, sizeof(b), "TUNE %d OF %d", mpc::clamp(sid_.nowTune(), 1, sidSongs()), sidSongs());
            else std::snprintf(b, sizeof(b), midi ? "READING THE NOTES ..." : "LISTENING TO THE TUNE ...");
            colour = kColYellow; prog = pc / 2;
        }
        else if (working && sidWork_ == 3) { std::snprintf(b, sizeof(b), "SAVING ..."); colour = kColYellow; }
        else if (sidLoading_ || sidSendPend_) { std::snprintf(b, sizeof(b), "TO THE TRACKER ..."); colour = kColYellow; }
        else if (sidMsg_[0]) { std::snprintf(b, sizeof(b), "%s", sidMsg_); colour = sidMsgCol_; }
        else if (midi && sidHave_ == 1 && t != nullptr && midiVoices() == 6) { std::snprintf(b, sizeof(b), "DONE - 2 FILES, A + B"); colour = kColGreen; }
        else if (sidHave_ == 1 && t != nullptr) { std::snprintf(b, sizeof(b), "DONE - %d PATTERN%s", t->patterns, t->patterns == 1 ? "" : "S"); colour = kColGreen; }
        else std::snprintf(b, sizeof(b), sidChosen_ ? "PRESS CONVERT" : count > 0 ? "CHOOSE A FILE FIRST" : "NO FILES YET");
        sidText(kLStat, kNStat, b, colour, true);
        sidShow(kSidFrame, colour == kColYellow ? 1 : colour == kColGreen ? 2 : colour == kColRed ? 3 : 0);
        sidShow(kSidProg, prog);
        // numbers on SAVE ALL and in the question of CONVERT ALL
        std::snprintf(b, sizeof(b), "%d", sid_.busy() && sidWork_ == 1 ? 0 : sid_.converted());
        sidText(kLSave, kNCount, sidHave_ == 2 ? b : "", kColWhite);
        std::snprintf(b, sizeof(b), "%d", sidSongs());
        sidText(kLAsk, kNCount, b, 0, true);

        sidPos_ = kNumUiCh;                                      // the first letter to send, see dispFlush
        for (int i = 0; i < kNumUiCh; ++i) if (sidWant_[i] != sidShown_[i]) { sidPos_ = i; break; }
    }
    int sidChParam(int i) const { return i < kNumSidCh ? sid0_ + kSidCh0 + i : uiCh0_ + i - kNumSidCh; }

    // ---- the fields PATTERN FILE and INSTRUMENT on TRACKER
    static void wrapName(const char* name, int per, int& cut, int& next)   // where a name breaks into two lines
    {
        const int len = (int)std::strlen(name);
        cut = next = len;
        if (len <= per) return;
        cut = next = per;
        for (int i = per; i > 0 && i >= len - per - 1; --i) if (name[i] == ' ') { cut = i; next = i + 1; return; }
        for (int i = per; i > 0; --i) if (name[i] == ' ') { cut = i; next = i + 1; return; }
    }
    void fieldText(int at, int n, const char* text, int len, bool centred, bool shifted)
    {
        len = std::min(len, n);
        const int pad = centred ? (n - len) / 2 : 0;
        if (centred) shifted = ((n - len) & 1) != 0;             // half a letter to the right
        for (int i = 0; i < n; ++i)
        {
            int g = 0;
            if (i >= pad && i < pad + len && text[i - pad] != ' ')
            {
                const char* p = std::strchr(kFileGlyphs, std::toupper((unsigned char)text[i - pad]));
                g = (p && *p ? (int)(p - kFileGlyphs) : kNumFileGlyphs - 1) + (shifted ? kNumFileGlyphs : 0);
            }
            sidWant_[at + i] = (int16_t)g;
        }
    }
    void fieldsTick()
    {
        insScan();
        char name[trk::FileWorker::kNameLen] = {};
        files_.nameInto(getInt(kTrkFile), name);
        if (dirSel_ >= 0) std::snprintf(name, sizeof(name), "%.31s", files_.folderName(dirSel_));
        const int len = (int)std::strlen(name);
        int cut = len, next = len;
        const bool big = len <= kNBig;
        fieldText(kLBig, kNBig, name, big ? len : 0, true, false);
        if (!big) wrapName(name, kNSmall, cut, next);
        // one small line (14..19 letters) breaks at a space, too: the field has room for two
        if (!big && next >= len) { wrapName(name, kNBig, cut, next); if (name[cut] != ' ') { cut = next = len; } }
        fieldText(kLSmall, kNSmall, name, big ? 0 : cut, true, false);
        fieldText(kLSmall + kNSmall, kNSmall, name + next, big ? 0 : len - next, true, false);
        const bool dg = curVoice_ == trk::kDigi;
        setShown(insDigiIdx_, dg ? 1 : 0);
        char ins[trk::FileWorker::kNameLen] = {};
        if (dg) { const trk::DigiData* d = digis_.get(curDigi()); std::snprintf(ins, sizeof(ins), "%s", d != nullptr ? d->name.c_str() : ""); }
        else insName(mpc::clamp(getInt(kTrkCurIns), 0, trk::kNumIns - 1), ins);
        const int il = (int)std::strlen(ins);
        wrapName(ins, kNIns, cut, next);
        fieldText(kLIns, kNIns, ins, cut, false, next >= il);    // one line stands in the middle
        fieldText(kLIns + kNIns, kNIns, ins + next, il - next, false, false);
    }

    // ---- instrument names. They are not stored anywhere: a sound of the library or of the USER bank is
    // recognised by its data, everything else gets a short description of how it is built.
    void insScan()      // one pattern per tick: how high does the song play each instrument?
    {
        if (scanSlot_ == 0) for (int i = 0; i < trk::kNumIns; ++i) scanSum_[i] = scanNum_[i] = 0;
        for (int r = 0; r < trk::kRows; ++r)
            for (int v = 0; v < trk::kVoices; ++v)
            {
                const trk::Cell c = pattern_.getAt(scanSlot_, r, v);
                if (c.ins == 0 || c.ins >= trk::kNumIns || c.note == 0 || c.note == trk::kNoteOff) continue;
                scanSum_[c.ins] += trk::midiForNote(c.note); ++scanNum_[c.ins];
            }
        if (++scanSlot_ < trk::kSlots) return;
        scanSlot_ = 0;
        for (int i = 0; i < trk::kNumIns; ++i) insPitch_[i] = scanNum_[i] > 0 ? scanSum_[i] / scanNum_[i] : -1;
    }
    void insName(int i, char* out) const     // out: FileWorker::kNameLen
    {
        const size_t size = trk::FileWorker::kNameLen;
        if (i <= 0 || i >= trk::kNumIns) { std::snprintf(out, size, "PRESET SOUND"); return; }
        const trk::InsData d = bank_.load(i);
        int libs = 0;
        const trk::LibIns* lib = trk::insLibrary(libs);
        for (int k = 0; k < libs; ++k)
            if (std::memcmp(libData_[(size_t)k].b, d.b, trk::kInsBytes) == 0) { std::snprintf(out, size, "%s", lib[k].name); return; }
        if (files_.insNameFor(d, out)) return;
        insDescribe(d, insPitch_[i], out, size);
    }
    static void insDescribe(const trk::InsData& d, int midi, char* out, size_t size)
    {
        static const char* const kWave[8] = { "TRIANGLE", "SAW", "PULSE", "NOISE", "TRI-SAW", "TRI-PULSE", "SAW-PULSE", "MIX" };
        const int n = d.length(), loop = d.get(trk::kILoop);
        int noise = 0, tonal = 0, wave = -1, first = 0, low = 0, chord = 0;
        for (int s = 0, now = -1; s < n; ++s)
        {
            if (d.stepWave(s) >= 2) now = d.stepWave(s) - 2;
            if (now == 3) { ++noise; continue; }
            if (tonal++ == 0) first = low = d.stepPitch(s);
            low = std::min(low, d.stepPitch(s));
            if (now >= 0) wave = now;
            if (s >= loop) chord |= 1 << (((d.stepPitch(s) % 12) + 12) % 12);
        }
        const bool shortSound = d.get(trk::kIS) == 0, falls = tonal > 1 && first - low >= 7 && loop + 1 >= n;
        const char* what = nullptr;
        if (noise > 0 && tonal == 0) what = shortSound && d.get(trk::kID) <= 5 ? "HIHAT" : d.get(trk::kID) >= 10 || d.get(trk::kIR) >= 11 ? "CRASH" : "NOISE DRUM";
        else if (noise > 0 && (noise > tonal || (loop + 1 >= n && d.stepWave(n - 1) == trk::kWNoi))) what = "SNARE DRUM";
        else if (falls) what = noise > 0 ? "KICK DRUM" : "TOM DRUM";
        else if (loop < n && n - loop >= 2)
        {
            const int c = chord;
            auto is = [c](int root, int third, int fifth) { return c == ((1 << root % 12) | (1 << (root + third) % 12) | (1 << (root + fifth) % 12)); };
            for (int r = 0; r < 12 && what == nullptr; ++r) what = is(r, 4, 7) ? "MAJOR ARP" : is(r, 3, 7) ? "MINOR ARP" : nullptr;
            int notes = 0;
            for (int k = 0; k < 12; ++k) notes += c >> k & 1;
            if (what == nullptr && notes > 1) what = notes > 2 ? "CHORD ARP" : "TRILL";
        }
        if (what != nullptr) { std::snprintf(out, size, "%s", what); return; }
        const char* w = d.get(trk::kIRing) ? "RING" : d.get(trk::kISync) ? "SYNC" : wave >= 0 ? kWave[wave] : "PRESET";
        std::snprintf(out, size, "%s %s", w, midi >= 0 && midi < 48 ? "BASS" : shortSound && d.get(trk::kID) <= 9 ? "PLUCK" : midi >= 0 ? "LEAD" : "SOUND");
    }
    // 12500 -> "125", 9375 -> "93.75", 610 -> "6.1"; fixed: at most four letters, "6.00", "12.5"
    static void sidNumber(char* b, size_t size, int v100, const char* unit, bool fixed = false)
    {
        if (fixed) { if (v100 < 1000) std::snprintf(b, size, "%d.%02d", v100 / 100, v100 % 100); else std::snprintf(b, size, "%d.%d", v100 / 100, v100 / 10 % 10); return; }
        if (v100 % 100 == 0) std::snprintf(b, size, "%d%s", v100 / 100, unit);
        else if (v100 >= 10000 || v100 % 10 == 0) std::snprintf(b, size, "%d.%d%s", v100 / 100, v100 / 10 % 10, unit);
        else std::snprintf(b, size, "%d.%02d%s", v100 / 100, v100 % 100, unit);
    }
    bool sidFormat(int index, float plain, std::string& out) const   // the values in the MPC's own Q-Link display
    {
        const int p = index - sid0_, v = (int)std::lround(plain);
        if (sid0_ < 0) return false;
        if (sidMidi()) switch (p)
        {
            case kSidTune:   out = v >= 3 ? "6" : "3"; return true;
            case kSidLength: out = midiVoices() == 3 ? "All" : v <= kSidLenDef - 4 ? "Part A" : v >= kSidLenDef + 4 ? "Part B" : "A + B"; return true;
            case kSidSpeed:  out = v > -3 ? "Fill" : "Off"; return true;
            case kSidChip:   out = v % 2 == 0 ? "Arp" : "One"; return true;
            default: break;
        }
        switch (p)
        {
            case kSidFile:   { const int n = sid_.count(); out = n > 0 ? std::string(sid_.item(((v % n) + n) % n).name) : std::string("(no files)"); return true; }
            case kSidTune:   out = std::to_string(v % sidSongs() + 1); return true;
            case kSidLength: out = std::to_string(v * 10) + " s"; return true;
            case kSidTo:     out = v == 0 ? std::string("End") : std::to_string(v); return true;
            case kSidSpeed:  { char b[24]; if (sidSpeed0_ == 0) out = "Auto"; else { std::snprintf(b, sizeof(b), "%+.2f", v * 0.25); out = b; } return true; }
            case kSidLoopAt: { char b[8]; std::snprintf(b, sizeof(b), "%02X", (unsigned)(v & 255)); out = b; return true; }
            default: return false;
        }
    }

    static constexpr int kSidHelpTopics = 20;        // art/sid_help.py
    // 2.13: MIDI files
    int  midiPage_ = -1, midiVoices_ = -1, midiHeard_ = -1, midiSave_ = -1, midiSend_ = -1, midiSaved_ = -1, midiHelp_ = -1, midiTopic_ = -1, midiWho0_ = -1, listTag0_ = -1;
    int  midiHeardPart_ = 0;                         // what PLAY plays
    trk::SidSet midiHeardSet_;
    int  sid0_ = -1, sidHelpIdx_ = -1, sidHelpPrev_ = 0;
    int  sidKeep_[kNumSidKeep] = {}, sidLast_[kNumSidKeep] = {}, sidLastAll_ = 0;
    int  sidTap_[kListOpen - kTapBox] = {};
    bool sidBase_ = true;
    bool sidChosen_ = false;
    trk::SidItem sidItem_;                           // a copy: the list may change
    int  sidSpeed0_ = 0, sidRpb0_ = 0;               // measured by the last CONVERT of this tune, 0 = not yet
    int  sidHave_ = 0;                               // 0 nothing converted, 1 one tune, 2 all tunes
    int  sidWork_ = 0;                               // 1 converting, 2 cutting again, 3 saving
    bool sidWorkAll_ = false, sidDrop_ = false;      // sidDrop_: the answer still to come is of no interest any more
    bool sidSendPend_ = false, sidLoading_ = false, sidSavePend_ = false, sidSaved_ = false;   // saved: as the settings are now
    int  tapSaveIdx_ = -1, saveLast_ = 0, saveIdx_ = -1, listSign0_ = -1;
    int  fileRows_ = 0, listFile_ = -1;              // the list of the pattern files, with folders
    int16_t fileRow_[2 * trk::FileWorker::kMaxFiles + 1] = {};
    char openDir_[trk::FileWorker::kNameLen] = {};
    trk::SidSet sidSent_;
    int  sidSentTune_ = 0, sidAsked_ = 0;
    char sidMsg_[32] = {};
    int  sidMsgCol_ = 0;
    int  listTop_ = 0, listScroll_ = kListSteps, listSel_ = -1;
    static constexpr int kRowDy = 49, kSwipeMore = 6;    // art/sid_page.py: ROW_DY, SWIPE_MORE
    int   dirSel_ = -1, dirAskIdx_ = -1;                 // the folder chosen in the open list (its first file), -1 none
    int   swipeX_ = -1, swipeTop_ = 0;                   // the finger: "Swipe X", then "Swipe Y"
    bool  swipeDown_ = false, swipeMoved_ = false;
    float swipeFrom_ = 0.0f, swipeZero_ = 0.0f, swipeDt_ = 0.0f;
    int  listKind_ = 0, digiRows_ = 0, digiRow_[trk::kNumDigis] = {};
    int16_t sidWant_[kNumUiCh] = {}, sidShown_[kNumUiCh] = {};
    int  sidPos_ = kNumUiCh;
    // PLAY and the fields of TRACKER
    trk::SidPlayer sidPlay_;
    int  tap2_ = -1, tap2Last_[kNumTap2] = {}, playingIdx_ = -1, listPlay0_ = -1, insDigiIdx_ = -1, listKindIdx_ = -1, uiCh0_ = -1;
    bool hostPlayed_ = false;
    std::vector<trk::InsData> libData_;              // the library as the bank holds it
    int  scanSlot_ = 0, scanSum_[trk::kNumIns] = {}, scanNum_[trk::kNumIns] = {};
    int  insPitch_[trk::kNumIns] = {};               // average MIDI note in the song, -1 = not played

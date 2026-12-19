"""WaveChip64 2.6: HELP mode of the INSTR page. Same build and same "Help" switch as on the TRACKER page
(help_page.py); the explanation shown here has its own choice, "Ins Help Topic" (0 = how help works).
make_pixel_art.main() writes the images, patch_tui.py places the entries.
"""
import help_page as hp
import instr_page as p
import tracker_page as t

HELP_BTN = (214, p.LIB_Y, 44, p.LIB_H)                # "?" left of the page title

TOPICS = [
    ("HELP", "TAP ANY BUTTON, FIELD OR AREA OF THIS PAGE TO SEE WHAT IT DOES. WHILE HELP IS ON, TAPS CHANGE "
             "NOTHING. THE Q-LINK KNOBS STILL WORK. TAP ? AGAIN TO LEAVE HELP."),
    ("INSTRUMENT 1-9, A-Z", "THE INSTRUMENT YOU SEE AND EDIT. A SONG HAS 35 OF THEM. THE TRACKER PLAYS IT WHERE ITS "
                            "PINK LETTER STANDS NEXT TO A NOTE. CHOOSING ONE HERE ALSO MAKES IT THE CURRENT "
                            "INSTRUMENT ON THE TRACKER PAGE. 1-F START AS READY SOUNDS, G-Z AS PLAIN PULSES."),
    ("SOUND NAME", "THE ARROWS PICK A SOUND FROM THE CHOSEN BANK. NOTHING CHANGES UNTIL YOU TAP LOAD. DRUMS SOUND "
                   "RIGHT AROUND C-3. FRAME: YELLOW BUSY, GREEN LOADED, CYAN SAVED, RED ERROR."),
    ("LOAD", "COPIES THE CHOSEN SOUND INTO THE INSTRUMENT YOU ARE EDITING (THE ONE AT THE BOTTOM LEFT). WHAT WAS "
             "THERE IS REPLACED. THE BANK ITSELF NEVER CHANGES."),
    ("ENVELOPE", "HOW LOUD THE NOTE IS OVER TIME, 0-F. ATK: FADE IN. DEC: FALL TO THE SUSTAIN LEVEL. SUS: LEVEL "
                 "WHILE THE NOTE IS HELD. REL: FADE OUT AFTER IT. DRUMS: SUS 0 AND A SHORT DEC. TAP THE AREA, "
                 "THEN TURN THE Q-LINKS."),
    ("FILTER", "TYPE: OFF, LOW (DARKER), BAND, HIGH (THINNER). CUT: WHERE IT CUTS, 00-FF. RES: WHISTLE AT THAT "
               "POINT. SWEEP: MOVES THE CUTOFF UP (+) OR DOWN (-) WHILE THE NOTE SOUNDS. TAP THE AREA, THEN TURN "
               "THE Q-LINKS."),
    ("PULSE + MOD", "WIDTH: SHAPE OF THE PULSE WAVE, 80 = SQUARE, SMALL = THIN. SWEEP: MOVES IT, FOR A LIVELY SOUND. "
                    "RING AND SYNC: METALLIC AND SCREAMING SOUNDS WITH THE NEXT VOICE. TAP THE AREA, THEN TURN THE "
                    "Q-LINKS."),
    ("STEP TABLE", "THE STEPS RUN FROM 00 DOWN WHILE THE NOTE SOUNDS, MANY TIMES A SECOND. THAT IS HOW ONE VOICE "
                   "MAKES A KICK OR A WHOLE CHORD. TAP A ROW, THEN SET WAVE AND PITCH WITH THE KNOBS. ONE STEP IS "
                   "ENOUGH FOR A PLAIN SOUND."),
    ("WAVE", "THE WAVEFORM OF THIS STEP: TRI SAW PUL NOI OR A MIX. ... KEEPS THE ONE BEFORE. --- ENDS THE TABLE. "
             "LOOP MARKS THE STEP THE TABLE JUMPS BACK TO. WITHOUT LOOP IT STAYS ON THE LAST STEP."),
    ("PITCH", "SEMITONES ABOVE OR BELOW THE PLAYED NOTE. 0 / 4 / 7 IN A LOOP: MAJOR CHORD. 0 / 3 / 7: MINOR CHORD. "
              "FALLING NUMBERS: KICK OR TOM."),
    ("SPEED", "HOW LONG A STEP LASTS: 1-4 FRAMES OF 1/50 SECOND. 1 IS THE CLASSIC FAST CHIP SOUND."),
    ("CHIP", "6581: THE OLD, DIRTY FILTER. 8580: THE CLEAN ONE. THIS IS THE SAME SWITCH AS ON THE MASTER PAGE, IT "
             "COUNTS FOR ALL INSTRUMENTS."),
    ("TEST", "PLAYS THE NOTE C-4 WITH THIS INSTRUMENT FOR HALF A SECOND. IT WORKS WITHOUT THE TRACKER RUNNING."),
    ("COPY, PASTE, INIT", "COPY REMEMBERS THIS INSTRUMENT, PASTE PUTS IT INTO THE ONE YOU SEE THEN. INIT MAKES IT A "
                          "PLAIN PULSE AGAIN."),
    ("PRESET / USER", "TWO BANKS OF SOUNDS. PRESET: 36 READY DRUMS, BASSES, LEADS, CHORDS AND EFFECTS. USER: THE "
                      "SOUNDS YOU SAVED. YOUR SONG ALWAYS PLAYS ITS OWN 35 INSTRUMENTS, THE BANKS ONLY FILL THEM."),
    ("SAVE", "SAVES THE INSTRUMENT YOU ARE EDITING AS A NEW USER SOUND: USER 01, USER 02 ... IT NEVER OVERWRITES. "
             "EACH SOUND IS A FILE IN THE FOLDER 'WAVECHIP64 INSTRUMENTS' ON THE DRIVE. RENAME IT ON A "
             "COMPUTER."),
    ("DEL", "DELETES THE USER SOUND WHOSE NAME YOU SEE, AFTER A QUESTION. IT CANNOT BE BROUGHT BACK. INSTRUMENTS IN "
            "YOUR SONGS STAY AS THEY ARE. DEL ONLY SHOWS IN THE USER BANK."),
]
NUM_TOPICS = len(TOPICS)                              # src/WaveChip64.cpp kInsHelpTopics

# tap areas: (topic, x, y, w, h); later ones lie on top
_rects = [tuple(int(v) for v in r.split()) for r in p.BLOCK_RECTS]
TAPS = [(4,) + _rects[0], (5,) + _rects[1], (6,) + _rects[2],
        (7, 466, 64, 92, 458), (8, p.WAVE_SEG[0], 64, p.WAVE_SEG[1], 458), (9, p.PITCH_SEG[0], 64, p.PITCH_SEG[1], 458),
        (2, p.LIB_PREV_X, p.LIB_Y, p.LIB_NEXT_X + t.TARROW_W - p.LIB_PREV_X, p.LIB_H),
        (3, p.LIB_LOAD[0], p.LIB_Y, p.LIB_LOAD[1], p.LIB_H), (15, p.LIB_SAVE[0], p.LIB_Y, p.LIB_SAVE[1], p.LIB_H),
        (16, p.LIB_DEL[0], p.LIB_Y, p.LIB_DEL[1], p.LIB_H),
        (14, p.BANK_X, p.LIB_Y, 2 * p.BANK_W + 4, p.LIB_H),
        (1, 14, 536, 236, 70), (10, 258, 536, 114, 70), (11, 386, 536, 176, 70), (12, 574, 536, 106, 70),
        (13, 682, 536, 248, 70)]

PANEL_H = 38 + hp.LINE_DY * max(len(hp.wrap("? " + a)) + len(hp.wrap(b)) for a, b in TOPICS)
assert PANEL_H <= 477, PANEL_H


def files():
    out = [("ihelp_panel.png", [hp.panel_frame(a, b, PANEL_H) for a, b in TOPICS]),
           ("iask_panel.png", [hp.ask_panel("DELETE THIS SOUND?", ("IT CANNOT BE BROUGHT BACK.", "YOUR SONGS STAY AS THEY ARE."))])]
    for w, h in sorted({(w, h) for _k, _x, _y, w, h in TAPS}):
        out.append(("ihelp_tap_%dx%d.png" % (w, h), [t.tap_area(w, h)]))
        out.append(("ihelp_sel_%dx%d.png" % (w, h), [hp.selected_frame(w, h)]))
    return out


def entries(index):
    """Drawn last on INSTR; the touch on the "?" is added by patch_tui.py after these (HELP_TOGGLE)."""
    topic = index["Ins Help Topic"]
    on = hp.shown_while(index, "Help", 1, 2)
    out = []
    for k, (tp, x, y, w, h) in enumerate(TAPS):
        e = t._button("Ins Help Tap %d" % (k + 1), "ihelp_sel_%dx%d.png" % (w, h), "ihelp_tap_%dx%d.png" % (w, h),
                      tp, NUM_TOPICS, topic, x, y, w, h)
        e["bounds"] = hp._bounds(x, y, w, h, on)
        out.append(e)
    e = t._strip("Ins Help Panel", "ihelp_panel.png", NUM_TOPICS, topic, hp.PANEL_X, hp.PANEL_Y, hp.PANEL_W, PANEL_H)
    e["bounds"] = hp._bounds(hp.PANEL_X, hp.PANEL_Y, hp.PANEL_W, PANEL_H, on)
    out.append(e)
    out.append(t._strip("Ins Help Button", "help_button.png", 2, index["Help"], *HELP_BTN))
    return out


HELP_TOGGLE = ("help_q_tap.png", "Help") + HELP_BTN

"""WaveChip64 2.10: HELP mode of the SID page. Same build and same "Help" switch as on TRACKER and INSTR
(help_page.py, instr_help.py); its own choice is "Sid Help Topic" (0 = how help works). The explanation
stands over THE TUNE and RESULT here, so that the four knobs can be tapped (PLAY and TUNE need it).
make_pixel_art.main() writes the images, patch_tui.py places the entries.
"""
import help_page as hp
import sid_page as p
import tracker_page as t

HELP_BTN = (150, 2) + hp.HELP_BTN[2:]
PANEL_X, PANEL_Y = 624, 128

TOPICS = [
    ("HELP", "TAP ANY BUTTON, FIELD OR KNOB OF THIS PAGE TO SEE WHAT IT DOES. WHILE HELP IS ON, TAPS CHANGE "
             "NOTHING. THE Q-LINK KNOBS STILL WORK. TAP ? AGAIN TO LEAVE HELP."),
    ("1 - THE SID FILE", "TAP FOR THE LIST, THE DATA WHEEL OR Q-LINK 1 STEPS THROUGH IT. PUT .SID AND .MID FILES INTO THE FOLDER "
                         "'WAVECHIP64 SID' ON A STICK OR DRIVE (THE PLUGIN MAKES ONE ON ITS OWN DRIVE). THEY APPEAR BY THEMSELVES."),
    ("CHIP", "THE SOUND CHIP THE SONG IS SET TO, AS THE FILE SAYS: 6581 IS THE OLD ONE, 8580 THE CLEAN ONE."),
    ("SPEED", "FRAMES PER ROW, MEASURED BY CONVERT. TURN IT ONLY IF NOTES FALL BETWEEN THE ROWS. AUTO = NOT MEASURED "
              "YET."),
    ("SKIP", "ON: SILENCE BEFORE THE FIRST NOTE IS LEFT OUT, THE SONG STARTS AT ONCE."),
    ("NOTE OFF", "ON: === STANDS WHERE THE TUNE LETS A NOTE GO. OFF: NOTES RING UNTIL THE NEXT ONE."),
    ("FROM BAR / TO BAR", "TAKES ONLY A PART OF THE TUNE. END = ALL OF IT. IF THE TUNE IS TOO LONG FOR THE 64 "
                          "PATTERNS, SET TO BAR LOWER."),
    ("LOOP / LOOP AT", "WHERE THE SONG GOES ON AFTER ITS END. AUTO FINDS THE PLACE WHERE THE TUNE REPEATS. TURN "
                       "LOOP AT TO SET THE POSITION YOURSELF."),
    ("USE", "WHICH VOICES ARE TAKEN OVER. DIGI: THE SAMPLES SOME TUNES PLAY, THEY GO INTO THE DIGI COLUMN."),
    ("THE TUNE", "WHAT THE FILE SAYS ABOUT ITSELF. TUNES: HOW MANY PIECES OF MUSIC ARE IN IT, SEE THE TUNE KNOB."),
    ("RESULT", "WHAT CONVERT MADE. THE TRACKER HAS 64 PATTERNS AND 35 INSTRUMENTS. SET THE TEMPO ON THE MPC."),
    ("PLAY / STOP", "PLAYS THE TUNE FROM THE SID FILE, SO YOU HEAR IT BEFORE CONVERT. ANOTHER TUNE OR FILE GOES ON AT ONCE. "
                    "THE LIST HAS A PLAY BUTTON IN EVERY ROW. STARTING THE MPC STOPS IT."),
    ("TUNE", "MANY FILES HOLD SEVERAL PIECES: TITLE MUSIC, LEVELS, SOUND EFFECTS. TUNE PICKS ONE OF THEM. IT "
             "STARTS AT THE MAIN ONE."),
    ("LENGTH", "HOW LONG CONVERT LISTENS TO THE TUNE. A SID FILE HAS NO END, THE TUNE JUST REPEATS. SHORTER IS "
               "FASTER."),
    ("ROWS", "ROWS PER BEAT OF THE TRACKER. AUTO TAKES 4, OR 8 FOR FAST TUNES. IT CHANGES THE TEMPO, NOT THE "
             "SOUND."),
    ("2 - CONVERT", "PLAYS THE TUNE INSIDE THE PLUGIN AND WRITES DOWN NOTES AND SOUNDS. TAP AGAIN TO STOP. LATER "
                    "CHANGES OF A VALUE COUNT AT ONCE. ORANGE = NOT THE DEFAULT."),
    ("4 - TO TRACKER", "LOADS THE SAVED FILE INTO THE TRACKER. IF THE TRACKER IS NOT EMPTY IT ASKS FIRST. THEN OPEN "
                       "THE TRACKER PAGE. AFTER CONVERT ALL: THE TUNE CHOSEN WITH TUNE."),
    ("CONVERT ALL", "CONVERTS EVERY TUNE OF THE FILE. SAVE ALL THEN WRITES ONE PATTERN FILE EACH INTO THE SAME "
                    "FOLDER. SHORT SOUND EFFECTS ARE SKIPPED."),
    ("DEFAULTS", "WHITE VALUES ARE THE DEFAULTS OF THIS FILE, ORANGE ONES YOU HAVE CHANGED. DEFAULTS SETS ALL "
                 "BACK, AFTER A QUESTION."),
    ("3 - SAVE AS PATTERN", "WRITES A PATTERN FILE SUCH AS 'TETRIS 1'. EVERY SID FILE GETS ITS OWN FOLDER, IT STANDS WITH A + "
                            "IN THE LIST PATTERN FILE ON TRACKER. NOTHING IS OVERWRITTEN."),
]
NUM_TOPICS = len(TOPICS)                              # src/sid_page.inl kSidHelpTopics
for _t, _x in TOPICS:
    assert len(hp.wrap("? " + _t)) + len(hp.wrap(_x)) <= hp.MAX_LINES_TEXT, (_t, len(hp.wrap("? " + _t)) + len(hp.wrap(_x)))
PANEL_H = 38 + hp.LINE_DY * max(len(hp.wrap("? " + a)) + len(hp.wrap(b)) for a, b in TOPICS)

# tap areas: (topic, x, y, w, h); later ones lie on top
_c = [p.CARD_X + 4 + k * 107 for k in range(4)]
TAPS = [(1,) + p.BOX] + [(2 + k, _c[k], p.CARD_Y[0], 107, p.CARD_H) for k in range(4)] + \
       [(6, _c[0], p.CARD_Y[1], 214, p.CARD_H), (7, _c[2], p.CARD_Y[1], 214, p.CARD_H),
        (8, p.CARD_X, p.CARD_Y[2], p.CARD_W, p.CARD_H),
        (9, 468, 134, 150, 118), (10, 468, 258, 150, 266)] + \
       [(11 + k, p.KNOB_X - 4, p.KNOB_Y[k], 286, 116) for k in range(4)] + \
       [(15, 14, 550, 616, 60), (19, 634, 550, 342, 60), (16, 980, 550, 288, 60), (17,) + p.CHECK_TAP, (18,) + p.RESET]


def files():
    out = [("shelp_panel.png", [hp.panel_frame(a, b, PANEL_H) for a, b in TOPICS])]
    for w, h in sorted({(w, h) for _k, _x, _y, w, h in TAPS}):
        out.append(("shelp_tap_%dx%d.png" % (w, h), [t.tap_area(w, h)]))
        out.append(("shelp_sel_%dx%d.png" % (w, h), [hp.selected_frame(w, h)]))
    return out


def entries(index):
    """Drawn last on SID; the touch on the "?" is added by patch_tui.py after these (HELP_TOGGLE)."""
    topic = index["Sid Help Topic"]
    on = hp.shown_while(index, "Help", 1, 2)
    out = []
    for k, (tp, x, y, w, h) in enumerate(TAPS):
        e = t._button("Sid Help Tap %d" % (k + 1), "shelp_sel_%dx%d.png" % (w, h), "shelp_tap_%dx%d.png" % (w, h),
                      tp, NUM_TOPICS, topic, x, y, w, h)
        e["bounds"] = hp._bounds(x, y, w, h, on)
        out.append(e)
    e = t._strip("Sid Help Panel", "shelp_panel.png", NUM_TOPICS, topic, PANEL_X, PANEL_Y, hp.PANEL_W, PANEL_H)
    e["bounds"] = hp._bounds(PANEL_X, PANEL_Y, hp.PANEL_W, PANEL_H, on)
    out.append(e)
    out.append(t._strip("Sid Help Button", "help_button.png", 2, index["Help"], *HELP_BTN))
    return out


HELP_TOGGLE = ("help_q_tap.png", "Help") + HELP_BTN

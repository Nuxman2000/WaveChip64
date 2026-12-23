"""WaveChip64 2.4.5: HELP mode of the TRACKER page and the "load this file?" question
(own pixel art, own layout).

The MPC cannot show pop-up windows for a plugin, so both are layers the skin shows and hides with
bounds v2 "additionalInvalidatingHandles". Only "IndexedEnabling/<value>/<steps>/<handle>" on a
choice parameter is used: it is what the SDK's own visibleWhen writes. (2.4.3 / 2.4.4 used NonZero
and RangedEnabling; the PC preview honours them, the MPC ignored them, so every layer always showed.)

HELP, on the choice "Help" (Off / On), which the "?" button flips itself (Toggle Switch):
  * one invisible tap area per control or region of the page, on top of everything, shown while
    Help is On. They form one radio group on "Help Topic": a tap selects that topic and nothing
    else happens, so every button can be tapped safely; the area gets a yellow frame;
  * the explanation, shown while Help is On, in place of the four knobs on the right (so it never
    covers a tap area): a film strip on "Help Topic" (0 = how help works).

LOAD question, on the choice "Load Ask" (Off / Ask / Yes): the plugin sets Ask when LOAD is pressed
and the tracker holds anything; the panel, the file name and YES / NO show while it is Ask. YES and
NO are radio buttons on "Load Ask" itself (YES = Yes, the plugin then loads and sets Off; NO = Off),
so the question goes away at the touch.

The texts are English (the whole UI is) and in capitals (the pixel font has no lower case; a
character the font lacks would show as "?", so every text is checked against the font).
make_pixel_art.main() writes the images, patch_tui.py places the entries.
"""
import make_pixel_art as a
import tracker_page as t

# the explanation: the knob column on the right (tracker_page COL4_RECT)
PANEL_X, PANEL_Y, PANEL_W, PANEL_H = 970, 48, 288, 440     # frames are cut to the longest text (below)
CHARS = (PANEL_W - 22) // 12                  # letters per line at scale 2 (5 x 7 font, 6 px advance)
LINE_DY = 17
MAX_LINES = (PANEL_H - 20) // LINE_DY
HELP_BTN = (342, t.HEAD_BOX_Y, 44, t.HEAD_BOX_H)   # "?" between BARS and the page title

TITLE_COL = (250, 225, 90)
TEXT_COL = a.WHITE
FRAME_COL = (250, 225, 90)

# topic number -> (title, text)
TOPICS = {
    1: ("HELP", "TAP ANY BUTTON, FIELD OR COLUMN OF THIS PAGE TO SEE WHAT IT DOES. WHILE HELP IS ON, "
                "TAPS CHANGE NOTHING. THE Q-LINK KNOBS STILL WORK. TAP THIS PANEL TO CLOSE IT AND REACH "
                "WHAT IS BEHIND IT. TAP ? AGAIN TO LEAVE HELP."),
    2: ("PAT - PATTERN", "THE PATTERN YOU SEE AND EDIT. THE TRACKER HAS 64 PATTERNS (01-40 HEX) OF 64 ROWS. "
                         "WITH SONG OFF THIS PATTERN LOOPS. THE ARROWS STEP THROUGH THE PATTERNS."),
    3: ("BARS", "HOW MANY BARS YOUR MPC SEQUENCE NEEDS: FOR THE WHOLE SONG (SONG ON) OR FOR ONE PATTERN. "
                "SET THAT LENGTH ON THE MPC. FRAME: GREEN = THE SEQUENCE FITS, YELLOW = NOTHING IS MISSING, BUT THE "
                "LENGTH DIFFERS, RED = TOO SHORT, LATER PARTS NEVER PLAY. VIOLET = NOT KNOWN YET, LET THE SEQUENCE "
                "PLAY ONCE."),
    4: ("POS - SONG POSITION", "SONG - : SONG MODE OFF. POS 00-3F: SONG MODE ON. THE ORDER LIST PLAYS ITS "
                               "PATTERNS ONE AFTER THE OTHER, 64 ROWS EACH. THE ARROWS PICK THE POSITION YOU "
                               "EDIT WITH => . WHILE THE SONG PLAYS, POS AND PAT FOLLOW IT."),
    5: ("=> - PATTERN AT THIS POSITION", "WHICH PATTERN PLAYS AT THIS SONG POSITION. END STOPS THE SONG "
                                         "THERE. IT GOES ON AT THE LOOP POSITION (00, OR LOOP IN A SONG "
                                         "FILE). FILL THE POSITIONS FROM 00 ON WITHOUT GAPS."),
    6: ("ROW NUMBERS", "ROWS 00-3F (HEX). YELLOW ROWS FALL ON A BEAT. A ROW IS 1 / ROWS PER BEAT OF A BEAT: "
                       "AT R/B 4 EVERY ROW IS A 1/16 NOTE. TAP A CELL TO PUT THE CURSOR THERE."),
    7: ("NOTE", "C-4, C#4 ... === STOPS THE NOTE (IT FADES WITH ITS RELEASE), --- IS EMPTY. TAP A CELL, "
                "THEN TURN THE NOTE KNOB, OR PLAY PADS / A KEYBOARD WITH REC ON."),
    8: ("INSTRUMENT (PINK DIGIT)", "1-9, A-Z: THE NOTE PLAYS THIS TRACKER INSTRUMENT (EDIT IT ON THE INSTR "
                                   "PAGE), WHATEVER PRESET IS LOADED. . = THE PRESET'S SOUND. TAP THE PINK "
                                   "DIGIT TO PUT THE CURRENT INSTRUMENT IN."),
    9: ("WAVE", "THE CELL'S WAVEFORM: TRI SAW PUL NOI AND THE MIXES T+S T+P S+P TSP. ... KEEPS THE WAVE "
                "OF THE ROWS BEFORE (OR THE INSTRUMENT'S OWN)."),
    10: ("EFFECT", "1 SLIDE UP, 2 SLIDE DOWN, 3 ARPEGGIO, 4 PULSE WIDTH, 5 VOLUME. . = NO EFFECT. SLIDES "
                   "AND ARPEGGIO WORK ON NOTES WITHOUT AN INSTRUMENT."),
    11: ("EFFECT VALUE", "00-FF (HEX). SLIDE: SPEED. ARPEGGIO XY: THE NOTE, + X AND + Y SEMITONES IN TURN. "
                         "PULSE WIDTH AND VOLUME: 00 = LOW, FF = HIGH."),
    12: ("PAGES", "THE TABLE SHOWS 16 OF THE 64 ROWS. 00 / 10 / 20 / 30 PICK A PAGE, THE ARROWS STEP. "
                  "WHILE THE TRACKER PLAYS, THE PAGE FOLLOWS THE PLAYING ROW."),
    13: ("COLUMN HEADS - MIXER", "TAP VOICE 1-3 OR DIGI: THE KNOBS ON THE RIGHT BECOME A MIXER, ONE VOLUME PER "
                                 "COLUMN. IT WORKS WHILE THE SONG PLAYS. OFF = SILENT. TAP A CELL TO GET THE EDIT KNOBS "
                                 "BACK. NOTES YOU PLAY LIVE USE VOICES 4-8 AND ARE NOT CHANGED."),
    14: ("TRACKER ON / OFF", "GREEN = ON: THE PATTERN (OR THE SONG) PLAYS WHILE THE MPC PLAYS, LOCKED TO ITS "
                            "TEMPO AND POSITION. THE ARPEGGIATOR AND THE RHYTHM GATE ARE OFF MEANWHILE. AN EMPTY TRACKER LEAVES THEM ON."),
    15: ("REC", "ON (RED): PADS AND KEYS WRITE NOTES. MPC STOPPED: INTO THE CURSOR CELL, THEN THE CURSOR "
                "MOVES STEP ROWS DOWN. MPC PLAYING: IN TIME, INTO THE PLAYING ROW OF THE CURSOR'S COLUMN. A HELD NOTE GETS === WHERE YOU LET GO."),
    16: ("CURRENT INSTRUMENT", "TAP FOR THE LIST. NOTES YOU ENTER GET IT, PADS AND KEYS PLAY IT. -- = NONE (THE PRESET PLAYS). IT IS THE ONE "
                              "CHOSEN ON THE INSTR PAGE. A NAME SUCH AS PULSE BASS ONLY DESCRIBES THE SOUND. CURSOR IN DIGI: THE DIGI SOUND."),
    17: ("=== / CLR / UNDO", "=== PUTS A NOTE OFF INTO THE CURSOR CELL AND MOVES ON. CLR EMPTIES THE CELL. "
                             "UNDO TAKES BACK THE LAST CHANGES IN THE TABLE, ONE BY ONE (GREY: NOTHING LEFT). "
                             "CLR TAPPED TWICE ASKS TO CLEAR THE WHOLE PATTERN OR SONG."),
    18: ("R/B - ROWS PER BEAT", "2, 3, 4, 6 OR 8 ROWS PER BEAT. 4: EVERY ROW IS A 1/16 NOTE, A PATTERN "
                               "IS 4 BARS. TURN IT WITH A Q-LINK (TAP THE LEFT TOOLBAR FIRST)."),
    19: ("STEP", "HOW MANY ROWS THE CURSOR MOVES ON AFTER A NOTE OR === IS ENTERED (0-8). ONLY FOR ENTERING "
                "NOTES, NOT FOR PLAYING. TURN IT WITH A Q-LINK (TAP THE LEFT TOOLBAR FIRST)."),
    20: ("PATTERN FILE", "TAP FOR THE LIST OF YOUR FILES, THE DATA WHEEL STEPS THROUGH IT, + OPENS A FOLDER. FILES ARE IN 'WAVECHIP64 PATTERNS' AT THE "
                         "TOP OF A DRIVE OR USB STICK. A SONG FILE HOLDS ALL PATTERNS, THE ORDER AND THE "
                         "INSTRUMENTS."),
    21: ("LOAD / SAVE / DEL", "LOAD: A SONG FILE REPLACES THE WHOLE SONG. A PATTERN FILE ASKS IF A SONG IS THERE: "
                        "NEW CLEARS IT, INSERT FILLS THE PATTERN SHOWN. SAVE WRITES A NEW FILE, IT NEVER OVERWRITES. "
                        "DEL DELETES THE FILE, OR THE FOLDER TAPPED IN THE LIST, AFTER A QUESTION. GREY: CAME WITH THE PLUGIN. "
                        "FRAME: YELLOW BUSY, GREEN LOADED, CYAN SAVED, RED ERROR."),
    22: ("EDIT KNOBS", "NOTE, CELL WAVE, EFFECT AND FX VALUE OF THE CURSOR CELL. TAP A CELL, THEN TURN "
                       "THE KNOBS OR THEIR Q-LINKS."),
}

del TOPICS[22]                                # the knob column now holds the explanation itself
TOPICS[1] = ("HELP", "TAP ANY BUTTON, FIELD OR COLUMN OF THIS PAGE TO SEE WHAT IT DOES. WHILE HELP IS "
                     "ON, TAPS CHANGE NOTHING. THE Q-LINK KNOBS STILL WORK. TAP ? AGAIN TO LEAVE HELP.")
# 2.7: appended, so the other topics keep their numbers
TOPICS[22] = ("BPM - SONG TEMPO", "THE TEMPO THIS SONG WAS MADE FOR. SET IT ON THE MPC, THE PLUGIN CANNOT DO THAT. "
                                  "FRAME: GREEN = THE MPC MATCHES, YELLOW = CLOSE (WITHIN 2 BPM), RED = FAR OFF. "
                                  "--- = THE FILE NAMES NO TEMPO. SAVE WRITES THE TEMPO OF THE MPC INTO THE FILE.")
TOPICS[23] = ("DIGI", "A FOURTH VOICE: 4-BIT SAMPLES, ONE AT A TIME. A CELL IS A NOTE AND THE NUMBER OF A SOUND. TAP A CELL: "
                      "THE FIELD INSTRUMENT PICKS THE SOUND, NOTE SETS THE PITCH, === STOPS IT. EFFECTS: 1, 2, 5. "
                      "YOUR OWN SOUNDS: WAV FILES IN A FOLDER 'WAVECHIP64 DIGIS' ON A DRIVE.")
# 2.9: the panel is as high as the longest text, for all 23 topics, and the MPC loads all of them when the
# page opens. The longest texts are shorter now: no topic needs more than MAX_LINES_TEXT lines.
TOPICS[3] = ("BARS", "THE BARS YOUR MPC SEQUENCE NEEDS. SET THIS LENGTH ON THE MPC. "
                     "FRAME: GREEN = IT FITS, YELLOW = OTHER LENGTH, NOTHING MISSING, RED = TOO SHORT. "
                     "VIOLET = NOT KNOWN YET, PLAY THE SEQUENCE ONCE.")
TOPICS[21] = ("LOAD / SAVE / DEL", "LOAD: A SONG FILE REPLACES THE SONG. A PATTERN ON A SONG ASKS: NEW (CLEARS THE SONG) "
                                   "OR INSERT. SAVE WRITES A NEW FILE. DEL DELETES YOUR OWN FILE AFTER A "
                                   "QUESTION. FRAME: YELLOW BUSY, GREEN LOADED, CYAN SAVED, RED ERROR.")
TOPICS[22] = ("BPM - SONG TEMPO", "THE TEMPO THIS SONG WAS MADE FOR. SET IT ON THE MPC, THE PLUGIN CANNOT. FRAME: GREEN = THE MPC "
                                  "MATCHES, YELLOW = WITHIN 2 BPM, RED = FAR OFF. --- = NO TEMPO IN THE FILE. SAVE WRITES THE "
                                  "MPC'S TEMPO INTO THE FILE.")
TOPICS[23] = ("DIGI", "4-BIT SAMPLES, ONE AT A TIME. A CELL IS A NOTE AND A SOUND NUMBER. TAP A CELL: THE "
                      "INSTRUMENT FIELD PICKS THE SOUND, NOTE THE PITCH, === STOPS IT. EFFECTS 1, 2, 5. OWN SOUNDS: "
                      "WAV FILES IN 'WAVECHIP64 DIGIS'.")
MAX_LINES_TEXT = 12
# "Help Topic" values: topic k = value k - 1 (0 = how help works)
NUM_TOPICS = max(TOPICS)                      # 23 values (src/WaveChip64.cpp kHelpTopics)


def value(topic):
    return topic - 1


# tap areas: (topic, x, y, w, h); later ones lie on top. Each stays inside one Q-Link frame of the
# page (tracker_page TABLE_RECT, TOOLBAR_RECT, FILE_RECT) or outside all of them.
TABLE_Y, TABLE_H = t.ROW_Y0, t.VIEW_ROWS * t.ROW_H
TAPS = [(13, 12, 44, 900, 48),   # 2.9: the heads are 48 px
        (6, 12, TABLE_Y, 66, TABLE_H)]
for vx in t.VOICE_X:
    _s = t.SEGS
    TAPS += [(7, vx, TABLE_Y, _s["note"][1], TABLE_H), (8, vx + _s["ins"][0], TABLE_Y, _s["ins"][1], TABLE_H),
             (9, vx + _s["wfx"][0], TABLE_Y, t.FX_AT - _s["wfx"][0], TABLE_H),
             (10, vx + t.FX_AT, TABLE_Y, _s["hi"][0] - t.FX_AT, TABLE_H),
             (11, vx + _s["hi"][0], TABLE_Y, t.VOICE_W - _s["hi"][0], TABLE_H)]
TAPS += [(23, t.DIGI_X, TABLE_Y, t.DIGI_W, TABLE_H)]   # 2.8
TAPS += [(12, 918, 48, 52, 478),
         (2, 14, t.HEAD_BOX_Y, 188, t.HEAD_BOX_H), (3, 214, t.HEAD_BOX_Y, 120, t.HEAD_BOX_H),
         (4, 546, t.HEAD_BOX_Y, 188, t.HEAD_BOX_H), (5, 742, t.HEAD_BOX_Y, 180, t.HEAD_BOX_H),
         (22, t.BPM_BOX[0], t.HEAD_BOX_Y, t.BPM_BOX[1], t.HEAD_BOX_H),
         (14, 14, 550, 130, 60), (18, 150, 550, 70, 60), (15, 226, 550, 64, 60), (16, 298, 550, 226, 60),
         (17, 530, 550, 194, 60), (19, 730, 550, 62, 60),
         (20, 798, 550, 292, 60), (21, 1090, 550, 182, 60)]   # 2.9: to DEL; R/B beside TRACKER


def check_font(text):
    missing = sorted({ch for ch in text.upper() if ch not in a.FONT})
    assert not missing, "the pixel font has no %r (it would show as ?): %s" % (missing, text[:40])


def wrap(text):
    check_font(text)
    lines, cur = [], ""
    for word in text.split():
        if cur and len(cur) + 1 + len(word) > CHARS:
            lines.append(cur)
            cur = word
        else:
            cur = (cur + " " + word).strip()
    if cur:
        lines.append(cur)
    return lines


for _k, (_t, _x) in TOPICS.items():   # 2.9: keep the pictures small
    assert len(wrap("? " + _t)) + len(wrap(_x)) <= MAX_LINES_TEXT, (_k, _t, len(wrap("? " + _t)) + len(wrap(_x)))


# 2.4.6: the panel is only as high as the longest text needs (its pictures stay in the MPC's memory)
PANEL_H = min(PANEL_H, 12 + 12 + 14 + LINE_DY * max(len(wrap("? " + k)) + len(wrap(x)) for k, x in TOPICS.values()))


def panel_frames():
    """One frame per "Help Topic" value: title (yellow), then the text."""
    return [panel_frame(*TOPICS[v + 1], PANEL_H) for v in range(NUM_TOPICS)]


def panel_frame(title, text, height):
    c = a.Canvas(PANEL_W, height)
    c.rect(0, 0, PANEL_W, height, FRAME_COL)
    c.rect(3, 3, PANEL_W - 6, height - 6, t.SCREEN)
    head = wrap("? " + title)
    body = wrap(text)
    assert 38 + LINE_DY * (len(head) + len(body)) <= height, (title, len(head) + len(body))
    y = 12
    for line in head:
        a.draw_text(c, 11, y, line, 2, TITLE_COL)
        y += LINE_DY
    c.rect(3, y + 2, PANEL_W - 6, 2, t.SCREEN_EDGE)
    y += 12
    for line in body:
        a.draw_text(c, 11, y, line, 2, TEXT_COL)
        y += LINE_DY
    return c


def help_button_frames():
    """The "?" in the title bar: frame 0 = help off, 1 = on (lit)."""
    frames = []
    for on in (False, True):
        c = a.pixel_button(HELP_BTN[2], HELP_BTN[3], on)
        a.draw_text_centred(c, HELP_BTN[2] // 2, (HELP_BTN[3] - 21) // 2, "?", 3, TITLE_COL if on else a.WHITE)
        frames.append(c)
    return frames


def selected_frame(w, h):
    c = t.tap_area(w, h)
    for r in ((0, 0, w, 3), (0, h - 3, w, 3), (0, 0, 3, h), (w - 3, 0, 3, h)):
        c.rect(*r, FRAME_COL)
    return c


def tap_images():
    """One pair of images per tap size: invisible (off) and yellow frame (on = selected)."""
    sizes = sorted({(w, h) for _k, _x, _y, w, h in TAPS})
    out = []
    for w, h in sizes:
        out.append(("help_tap_%dx%d.png" % (w, h), [t.tap_area(w, h)]))
        out.append(("help_sel_%dx%d.png" % (w, h), [selected_frame(w, h)]))
    return out


# ---- "LOAD THIS FILE?" (on "Load Ask": 0 Off, 1 Ask, 2 Yes), over the table
ASK_X, ASK_Y, ASK_W, ASK_H = 214, 150, 500, 220
ASK_NAME = (ASK_X + 40, ASK_Y + 52, ASK_W - 80, 40)     # box with the file name (MPC text)
ASK_BTN_W, ASK_BTN_H = 140, 52
ASK_YES = (ASK_X + 70, ASK_Y + ASK_H - ASK_BTN_H - 18)
ASK_NO = (ASK_X + ASK_W - 70 - ASK_BTN_W, ASK_Y + ASK_H - ASK_BTN_H - 18)


def ask_panel(title="LOAD THIS FILE?", lines=("IT REPLACES YOUR PATTERN OR SONG.", "WORK YOU HAVE NOT SAVED IS LOST.")):
    c = a.Canvas(ASK_W, ASK_H)
    c.rect(0, 0, ASK_W, ASK_H, t.OFF_COL)
    c.rect(3, 3, ASK_W - 6, ASK_H - 6, t.SCREEN)
    for text in (title,) + lines:
        check_font(text)
    a.draw_text_centred(c, ASK_W // 2, 16, title, 3, TITLE_COL)
    nx, ny, nw, nh = ASK_NAME
    c.rect(nx - ASK_X, ny - ASK_Y, nw, nh, t.SCREEN_EDGE)
    c.rect(nx - ASK_X + 3, ny - ASK_Y + 3, nw - 6, nh - 6, t.SCREEN)
    for i, text in enumerate(lines):
        a.draw_text_centred(c, ASK_W // 2, 104 + i * 18, text, 2, TEXT_COL)
    return c


def ask_button(text, w=ASK_BTN_W):
    check_font(text)
    c = a.pixel_button(w, ASK_BTN_H, False)
    a.draw_text_centred(c, w // 2, (ASK_BTN_H - 21) // 2, text, 3, a.WHITE)
    return c


# 2.9: "CLEAR THE GRID?" on "Clear Ask" (0 Off, 1 Ask, 2 Pattern, 3 Song): CLR tapped twice. The box
# says "PAT 01  -   6 OF 64 PATTERNS USED"; the two numbers are film strips on "Clear Pat" / "Clear Used".
CASK_LINES = ("PATTERN = ONLY THE PATTERN SHOWN", "SONG = ALL PATTERNS. UNDO BRINGS IT BACK.")
CASK_TEXT = ("PAT ", "  -  ", " OF 64 PATTERNS USED")      # around the two 2-letter numbers
CASK_BTN_W = 150
CASK_BTNS = tuple((ASK_X + 15 + k * (CASK_BTN_W + 10), ASK_Y + ASK_H - ASK_BTN_H - 18) for k in range(3))
CASK_CH = 12                                                   # scale 2: 6 px advance x 2


def _cask_layout():
    """x of every text piece and of the two numbers, relative to the panel; y of the line."""
    nx, ny, nw, nh = ASK_NAME
    total = (len(CASK_TEXT[0]) + 2 + len(CASK_TEXT[1]) + 2 + len(CASK_TEXT[2])) * CASK_CH
    x = nx - ASK_X + (nw - total) // 2
    y = ny - ASK_Y + (nh - 14) // 2
    pat_x = x + len(CASK_TEXT[0]) * CASK_CH
    used_x = pat_x + (2 + len(CASK_TEXT[1])) * CASK_CH
    return x, y, pat_x, used_x


def clear_panel():
    c = ask_panel("CLEAR THE GRID?", CASK_LINES)
    x, y, pat_x, used_x = _cask_layout()
    for text in CASK_TEXT: check_font(text)
    a.draw_text(c, x, y, CASK_TEXT[0], 2, TITLE_COL)
    a.draw_text(c, pat_x + 2 * CASK_CH, y, CASK_TEXT[1], 2, TITLE_COL)
    a.draw_text(c, used_x + 2 * CASK_CH, y, CASK_TEXT[2], 2, TITLE_COL)
    return c


def clear_numbers(pat):
    """PAT: 64 frames "01".."40" (hex, as the title bar); used: 65 frames " 0".."64"."""
    out = []
    for k in range(64 if pat else 65):
        c = a.Canvas(2 * CASK_CH, 18)
        c.rect(0, 0, 2 * CASK_CH, 18, t.SCREEN)
        a.draw_text(c, 0, 2, ("%02X" % (k + 1)) if pat else ("%2d" % k), 2, TITLE_COL)
        out.append(c)
    return out


# 2.8.2: a pattern file on top of a song ("Load Ask" = 3): NEW (2), INSERT (4), NO (0)
ASK_STEPS = 5
ASK3_LINES = ("NEW = CLEAR THE SONG, LOAD THIS ONLY", "INSERT = PUT IT INTO THE PATTERN SHOWN")
ASK3 = tuple((ASK_X + 20 + k * 160, ASK_Y + ASK_H - ASK_BTN_H - 18) for k in range(3))


def files():
    return [("help_panel.png", panel_frames()), ("help_button.png", help_button_frames()),
            ("help_q_tap.png", [t.tap_area(HELP_BTN[2], HELP_BTN[3])]),
            ("ask_panel.png", [ask_panel()]), ("ask_panel3.png", [ask_panel(lines=ASK3_LINES)]),
            ("ask_new.png", [ask_button("NEW")]), ("ask_insert.png", [ask_button("INSERT")]), ("ask_yes.png", [ask_button("YES")]),
            ("ask_no.png", [ask_button("NO")]),
            ("fask_panel.png", [ask_panel("DELETE THIS FILE?", ("IT CANNOT BE BROUGHT BACK.", "WHAT IS IN THE TRACKER STAYS."))] +   # 2.9
             [ask_panel("DELETE THE WHOLE FOLDER?", ("ALL ITS SONGS AND PATTERNS ARE LOST.", "THEY CANNOT BE BROUGHT BACK."))] * 2),   # 2.11
            ("ask_delete.png", [ask_button("DELETE")]),
            ("cask_panel.png", [clear_panel()]), ("cask_pat.png", clear_numbers(True)),       # 2.9
            ("cask_used.png", clear_numbers(False)), ("ask_pattern.png", [ask_button("PATTERN", CASK_BTN_W)]),
            ("ask_song.png", [ask_button("SONG", CASK_BTN_W)]), ("cask_no.png", [ask_button("NO", CASK_BTN_W)])] + tap_images()


def _bounds(x, y, w, h, handle):
    return {"version": 2, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Hide",
            "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % (x, y, w, h),
            "additionalInvalidatingHandles": [handle]}


def shown_while(index, param, value, steps):
    return "IndexedEnabling/%d/%d/Parameter %d" % (value, steps, index[param])


def entries(index):
    """Entries for the TRACKER tab, drawn last (on top). The "?" touch itself is added by
    patch_tui.py after these (HELP_TOGGLE, a Toggle Switch on "Help")."""
    topic = index["Help Topic"]
    on = shown_while(index, "Help", 1, 2)
    out = []
    for k, (tp, x, y, w, h) in enumerate(TAPS):
        e = t._button("Help Tap %d" % (k + 1), "help_sel_%dx%d.png" % (w, h), "help_tap_%dx%d.png" % (w, h),
                      value(tp), NUM_TOPICS, topic, x, y, w, h)
        e["bounds"] = _bounds(x, y, w, h, on)
        out.append(e)
    e = t._strip("Help Panel", "help_panel.png", NUM_TOPICS, topic, PANEL_X, PANEL_Y, PANEL_W, PANEL_H)
    e["bounds"] = _bounds(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, on)
    out.append(e)
    out.append(t._strip("Help Button", "help_button.png", 2, index["Help"], *HELP_BTN))
    return out


def ask_entries(index, param="Load Ask", image="ask_panel.png", letters="File Char", tag="", value=1, steps=3,
                buttons=(("Load Yes", "ask_yes.png", 2, ASK_YES), ("Load No", "ask_no.png", 0, ASK_NO))):
    """The load question: panel, file name (MPC text), YES and NO (radio buttons on "Load Ask")."""
    ask = index[param]
    shown = shown_while(index, param, value, steps)
    out = []
    e = t._entry(tag + "Ask Panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0",
                                        "image": image}, ask, ASK_X, ASK_Y, ASK_W, ASK_H)
    e["bounds"] = _bounds(ASK_X, ASK_Y, ASK_W, ASK_H, shown)
    out.append(e)
    nx, ny, nw, nh = ASK_NAME
    for e in t.file_name_entries(index, nx, ny, nw, nh, tag + "Ask Letter", letters):      # 2.4.9 (was MPC text)
        x, y, w, h = (int(v) for v in e["bounds"]["bounds"].split())
        e["bounds"] = _bounds(x, y, w, h, shown)
        out.append(e)
    for name, img, button_id, (x, y) in buttons:
        e = t._button(tag + name, img, img, button_id, steps, ask, x, y, ASK_BTN_W, ASK_BTN_H)
        e["bounds"] = _bounds(x, y, ASK_BTN_W, ASK_BTN_H, shown)
        out.append(e)
    return out


def load_ask_entries(index):
    """Both questions of LOAD: YES / NO, and NEW / INSERT / NO for a pattern file on top of a song."""
    return ask_entries(index, steps=ASK_STEPS) + ask_entries(index, image="ask_panel3.png", tag="P ", value=3, steps=ASK_STEPS, buttons=(
        ("Load New", "ask_new.png", 2, ASK3[0]), ("Load Insert", "ask_insert.png", 4, ASK3[1]), ("Load No", "ask_no.png", 0, ASK3[2])))


def file_del_entries(index):
    """2.9: "DELETE THIS FILE?" on "File Del Ask" (0 Off, 1 Ask, 2 Yes): DELETE and NO. 2.11.1: "Dir Del Ask" picks
    the panel for a folder; no second set of letters, the page must stay small (the MPC stopped drawing at 1079)."""
    out = ask_entries(index, "File Del Ask", "fask_panel.png", "File Char", "FDel ", buttons=(
        ("File Del Yes", "ask_delete.png", 2, ASK_YES), ("File Del No", "ask_no.png", 0, ASK_NO)))
    bounds = out[0]["bounds"]
    out[0] = t._strip("FDel Ask Panel", "fask_panel.png", 3, index["Dir Del Ask"], ASK_X, ASK_Y, ASK_W, ASK_H)
    out[0]["bounds"] = bounds
    return out


def clear_ask_entries(index):
    """2.9: CLEAR THE GRID? panel, the two numbers, PATTERN / SONG / NO (radio buttons on "Clear Ask")."""
    ask = index["Clear Ask"]
    shown = shown_while(index, "Clear Ask", 1, 4)
    e = t._entry("CAsk Panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0",
                                         "image": "cask_panel.png"}, ask, ASK_X, ASK_Y, ASK_W, ASK_H)
    e["bounds"] = _bounds(ASK_X, ASK_Y, ASK_W, ASK_H, shown)
    out = [e]
    _x, y, pat_x, used_x = _cask_layout()
    for name, img, frames, param, x in (("CAsk Pat", "cask_pat.png", 64, "Clear Pat", pat_x),
                                         ("CAsk Used", "cask_used.png", 65, "Clear Used", used_x)):
        e = t._strip(name, img, frames, index[param], ASK_X + x, ASK_Y + y - 2, 2 * CASK_CH, 18)
        e["bounds"] = _bounds(ASK_X + x, ASK_Y + y - 2, 2 * CASK_CH, 18, shown)
        out.append(e)
    for (name, img, button_id), (x, y) in zip((("CAsk Pattern", "ask_pattern.png", 2), ("CAsk Song", "ask_song.png", 3),
                                                ("CAsk No", "cask_no.png", 0)), CASK_BTNS):
        e = t._button(name, img, img, button_id, 4, ask, x, y, CASK_BTN_W, ASK_BTN_H)
        e["bounds"] = _bounds(x, y, CASK_BTN_W, ASK_BTN_H, shown)
        out.append(e)
    return out


# patch_tui.py: the touch on the "?" (Toggle Switch: every touch flips "Help"), over its picture
HELP_TOGGLE = ("Help", "help_q_tap.png", "Help") + HELP_BTN

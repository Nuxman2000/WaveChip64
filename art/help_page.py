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
                "A SHORTER SEQUENCE LOOPS BACK EARLY, AND THE SONG NEVER REACHES ITS LATER PATTERNS. "
                "SET THE SEQUENCE LENGTH ON THE MPC."),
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
                  "WHILE THE TRACKER PLAYS AND REC IS OFF, THE PAGE FOLLOWS THE PLAYING ROW."),
    13: ("VOICES 1-3", "THREE VOICES, LIKE THE SOUND CHIP. EACH COLUMN PLAYS ONE NOTE AT A TIME. WHILE "
                       "THE TRACKER RUNS, NOTES YOU PLAY LIVE USE VOICES 4-8."),
    14: ("TRACKER ON / OFF", "GREEN = ON: THE PATTERN (OR THE SONG) PLAYS WHILE THE MPC PLAYS, LOCKED TO ITS "
                            "TEMPO AND POSITION. THE ARPEGGIATOR AND THE RHYTHM GATE ARE OFF MEANWHILE."),
    15: ("REC", "ON: NOTES FROM PADS OR A KEYBOARD GO INTO THE CURSOR CELL, THEN THE CURSOR MOVES "
                "STEP ROWS DOWN. THE NOTE STILL SOUNDS."),
    16: ("CURRENT INSTRUMENT", "EVERY NOTE YOU ENTER GETS THIS INSTRUMENT. -- = NONE (THE PRESET PLAYS). "
                              "IT FOLLOWS THE INSTRUMENT CHOSEN ON THE INSTR PAGE."),
    17: ("=== AND CLR", "=== PUTS A NOTE OFF INTO THE CURSOR CELL AND MOVES ON LIKE A NOTE. CLR EMPTIES "
                        "THE CURSOR CELL."),
    18: ("R/B - ROWS PER BEAT", "2, 3, 4, 6 OR 8 ROWS PER BEAT. 4: EVERY ROW IS A 1/16 NOTE, A PATTERN "
                               "IS 4 BARS. TURN IT WITH A Q-LINK (TAP THE LEFT TOOLBAR FIRST)."),
    19: ("STEP", "HOW MANY ROWS THE CURSOR MOVES ON AFTER A NOTE OR === IS ENTERED (0-8)."),
    20: ("PATTERN FILE", "PICK A FILE WITH THE ARROWS. FILES ARE IN A FOLDER 'WAVECHIP64 PATTERNS' AT THE "
                         "TOP OF A DRIVE OR USB STICK. A SONG FILE HOLDS ALL PATTERNS, THE ORDER AND THE "
                         "INSTRUMENTS."),
    21: ("LOAD / SAVE", "LOAD: A SONG FILE REPLACES THE WHOLE SONG, A PATTERN FILE GOES INTO THE PATTERN "
                        "YOU EDIT. SAVE WRITES A NEW FILE, IT NEVER OVERWRITES. FRAME: YELLOW BUSY, GREEN "
                        "LOADED, CYAN SAVED, RED ERROR."),
    22: ("EDIT KNOBS", "NOTE, CELL WAVE, EFFECT AND FX VALUE OF THE CURSOR CELL. TAP A CELL, THEN TURN "
                       "THE KNOBS OR THEIR Q-LINKS."),
}

del TOPICS[22]                                # the knob column now holds the explanation itself
TOPICS[1] = ("HELP", "TAP ANY BUTTON, FIELD OR COLUMN OF THIS PAGE TO SEE WHAT IT DOES. WHILE HELP IS "
                     "ON, TAPS CHANGE NOTHING. THE Q-LINK KNOBS STILL WORK. TAP ? AGAIN TO LEAVE HELP.")
# "Help Topic" values: topic k = value k - 1 (0 = how help works)
NUM_TOPICS = max(TOPICS)                      # 21 values (src/WaveChip64.cpp kHelpTopics)


def value(topic):
    return topic - 1


# tap areas: (topic, x, y, w, h); later ones lie on top. Each stays inside one Q-Link frame of the
# page (tracker_page TABLE_RECT, TOOLBAR_RECT, FILE_RECT) or outside all of them.
TABLE_Y, TABLE_H = t.ROW_Y0, t.VIEW_ROWS * t.ROW_H
TAPS = [(13, 12, 44, 904, 20), (6, 12, TABLE_Y, 66, TABLE_H)]
for vx in t.VOICE_X:
    TAPS += [(7, vx, TABLE_Y, 66, TABLE_H), (8, vx + 66, TABLE_Y, 30, TABLE_H), (9, vx + 96, TABLE_Y, 54, TABLE_H),
             (10, vx + 150, TABLE_Y, 40, TABLE_H), (11, vx + 190, TABLE_Y, 70, TABLE_H)]
TAPS += [(12, 918, 48, 52, 478),
         (2, 14, t.HEAD_BOX_Y, 188, t.HEAD_BOX_H), (3, 214, t.HEAD_BOX_Y, 120, t.HEAD_BOX_H),
         (4, 546, t.HEAD_BOX_Y, 188, t.HEAD_BOX_H), (5, 742, t.HEAD_BOX_Y, 180, t.HEAD_BOX_H),
         (14, 14, 550, 130, 60), (15, 150, 550, 130, 60), (16, 286, 550, 226, 60), (17, 518, 550, 130, 60),
         (18, 654, 550, 70, 60), (19, 730, 550, 62, 60), (20, 798, 550, 318, 60), (21, 1118, 550, 134, 60)]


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


def ask_button(text):
    check_font(text)
    c = a.pixel_button(ASK_BTN_W, ASK_BTN_H, False)
    a.draw_text_centred(c, ASK_BTN_W // 2, (ASK_BTN_H - 21) // 2, text, 3, a.WHITE)
    return c


def files():
    return [("help_panel.png", panel_frames()), ("help_button.png", help_button_frames()),
            ("help_q_tap.png", [t.tap_area(HELP_BTN[2], HELP_BTN[3])]),
            ("ask_panel.png", [ask_panel()]), ("ask_yes.png", [ask_button("YES")]),
            ("ask_no.png", [ask_button("NO")])] + tap_images()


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


def ask_entries(index, param="Load Ask", image="ask_panel.png", letters="File Char", tag=""):
    """The load question: panel, file name (MPC text), YES and NO (radio buttons on "Load Ask")."""
    ask = index[param]
    shown = shown_while(index, param, 1, 3)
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
    for name, img, button_id, (x, y) in (("Load Yes", "ask_yes.png", 2, ASK_YES), ("Load No", "ask_no.png", 0, ASK_NO)):
        e = t._button(tag + name, img, img, button_id, 3, ask, x, y, ASK_BTN_W, ASK_BTN_H)
        e["bounds"] = _bounds(x, y, ASK_BTN_W, ASK_BTN_H, shown)
        out.append(e)
    return out


# patch_tui.py: the touch on the "?" (Toggle Switch: every touch flips "Help"), over its picture
HELP_TOGGLE = ("Help", "help_q_tap.png", "Help") + HELP_BTN

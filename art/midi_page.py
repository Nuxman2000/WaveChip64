"""WaveChip64 2.13: the look of the SID page while a MIDI file is chosen ("Midi Page" = Yes), and its HELP.

Same places, same parameters as sid_page.py. What differs lies over the page: under(): other captions and
cards (cut out of a second background); over(): letters in other places, buttons with other words, who
plays which voice. For a SID file nothing of this shows.
Keep ROLES in step with midic::Who (src/midi_convert.h).
"""
import help_page as hp
import make_pixel_art as a
import sid_help as sh
import sid_page as p
import tracker_page as t

FAMILIES = ["PIANO", "BELLS", "ORGAN", "GUITAR", "BASS", "STRINGS", "STRINGS", "BRASS", "SAX", "FLUTE", "LEAD", "PAD", "EFFECT", "WORLD", "PERCUSSION", "EFFECT"]
ROLES = ["", "-", "MELODY", "BASS", "DRUMS", "BASS + DRUMS", "CHORDS", "FILLS"] + FAMILIES + ["VOICE", "OBOE", "OTHER"]
WHO_X, WHO_Y, WHO_DY = (30, 242), p.CARD_Y[2] + 32, 30
CHIPS = (WHO_X[0], WHO_Y, 248, 84)
ROLE_W = 156
VOICES = (p.TEXT_X, p.KNOB_Y[1] + p.TEXT_DY - 1, 170, 16)
HEARD = (p.VX, p.RES_Y + 4 * p.RES_DY, 96, 21)
SAVED = (184, 170, 572, 250)
SAVED_OK = (SAVED[0] + SAVED[2] // 2 - 100, SAVED[1] + 180, 200, 54)
COUNT_LETTERS_X = p.BOX[0] + 66 + 31 * 12                     # behind "MIDI - TAP FOR THE LIST - FILE "
TAG = (p.ROW_X + p.ROW_W - 170, 9, 60, 28)
# parts of the second background: name -> x y w h
CUTS = {"midi_cards.png": (15, 127, 900, 402), "midi_label.png": (14, t.TOOL_LABEL_Y - 2, 262, 562 - t.TOOL_LABEL_Y),
        "midi_cap1.png": (1078, p.KNOB_Y[1] - 6, 186, 62), "midi_cap2.png": (1078, p.KNOB_Y[2] - 6, 186, 62)}


def cut(c, x, y, w, h):
    d = a.Canvas(w, h)
    d.px = [row[x:x + w] for row in c.px[y:y + h]]
    return d


def cuts():
    sid, midi = p.background(), p.background(midi=True)
    inside = [[False] * a.W for _ in range(a.H)]
    for x, y, w, h in CUTS.values():
        for j in range(y, y + h):
            inside[j][x:x + w] = [True] * w
    lost = [(x, y) for y in range(a.H) for x in range(a.W) if not inside[y][x] and sid.px[y][x] != midi.px[y][x]]
    assert not lost, ("the MIDI background differs outside its parts", lost[:4], len(lost))
    return [(name, [cut(midi, *rect)]) for name, rect in CUTS.items()]


def text_strip(texts, w, h, s, col):
    frames = []
    for text in texts:
        c = a.Canvas(w, h)
        a.draw_text(c, 0, 1 if s == 2 else 0, text, s, col)
        frames.append(c)
    return frames


def chip_frames():
    frames = []
    for six in (False, True):
        c = a.Canvas(CHIPS[2], CHIPS[3])
        for k in range(6 if six else 3):
            x, y = WHO_X[k // 3] - WHO_X[0], WHO_DY * (k % 3)
            c.rect(x, y, 36, 24, a.CYAN if k < 3 else p.ORANGE)
            a.draw_text_centred(c, x + 18, y + 5, "AB"[k // 3] + str(k % 3 + 1) if six else str(k + 1), 2, p.SCREEN)
        frames.append(c)
    return frames


def box_frame():
    c = p.box_frames()[2]
    c.rect(66, 52, 560, 16, p.INSIDE)
    a.draw_text(c, 66, 52, "MIDI - TAP FOR THE LIST - FILE", 2, p.CYAN)
    return c


def saved_panel():
    _x, _y, w, h = SAVED
    c = a.Canvas(w, h)
    c.rect(0, 0, w, h, (12, 8, 32))
    c.rect(6, 6, w - 12, h - 12, a.CYAN)
    c.rect(10, 10, w - 20, h - 20, p.INSIDE)
    a.draw_text_centred(c, w // 2, 24, "SAVED: 2 FILES", 4, a.WHITE)
    for k, (text, col) in enumerate((("FOR THIS TRACK", a.CYAN), ("FOR WAVECHIP64 ON A 2ND TRACK", p.ORANGE))):
        y = 96 + k * 38
        c.rect(60, y, 28, 28, col)
        a.draw_text_centred(c, 74, y + 4, "AB"[k], 3, p.SCREEN)
        a.draw_text(c, 104, y + 7, text, 2, col)
    return c


def tag_frames():
    frames = [a.Canvas(TAG[2], TAG[3])]
    for text, col in (("SID", a.CYAN), ("MIDI", p.ORANGE)):
        c = a.Canvas(TAG[2], TAG[3])
        c.rect(0, 0, TAG[2], TAG[3], col)
        c.rect(2, 2, TAG[2] - 4, TAG[3] - 4, p.SCREEN)
        a.draw_text_centred(c, TAG[2] // 2, 7, text, 2, col)
        frames.append(c)
    return frames


def files():
    save = [a.Canvas(p.SAVE_W, p.TOOL_H)] + [p.colour_button(p.SAVE_W, p.TOOL_H, "  SAVE A + B", col, step=3) for col in (p.GREY, p.GREEN)]
    send = [a.Canvas(p.SEND_W, p.TOOL_H)] + [p.colour_button(p.SEND_W, p.TOOL_H, "  TRACKER: A", col, step=4) for col in (p.GREY, p.GREEN)]
    voices = text_strip(["3"], VOICES[2], VOICES[3], 2, a.WHITE) + text_strip(["6 = TWO TRACKS"], VOICES[2], VOICES[3], 2, p.ORANGE)
    out = cuts() + [("midi_chips.png", chip_frames()), ("midi_who.png", text_strip(ROLES, ROLE_W, 16, 2, a.WHITE)), ("midi_box.png", [box_frame()]),
                    ("midi_save.png", save), ("midi_send.png", send), ("midi_voices.png", voices),
                    ("midi_heard.png", text_strip(["-"], HEARD[2], HEARD[3], 3, a.WHITE) + text_strip(["%d %%" % k for k in range(101)], HEARD[2], HEARD[3], 3, t.VAL_COL)),
                    ("midi_saved.png", [saved_panel()]), ("midi_ok.png", [p.colour_button(SAVED_OK[2], SAVED_OK[3], "OK", p.GREEN)]), ("list_tag.png", tag_frames()),
                    ("mhelp_panel.png", [hp.panel_frame(x, y, sh.PANEL_H) for x, y in TOPICS])]
    return out


def _image(name, image, param, x, y, w, h):
    return t._entry(name, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": image}, param, x, y, w, h)


def under(index):
    """Below everything else of the page, the knobs included."""
    page = index["Midi Page"]
    on = hp.shown_while(index, "Midi Page", 1, 2)
    return [p._gate(e, on) for e in [_image("Midi " + name[5:-4], name, page, *rect) for name, rect in CUTS.items()]
            + [t._strip("Midi Chips", "midi_chips.png", 2, index["Midi Voices"], *CHIPS)]]


def tune(index):
    """In place of the author, the number of tunes and the type."""
    on = hp.shown_while(index, "Midi Page", 1, 2)
    out = p.letters(index, p.L_AUTHOR, 3, "sid_ch2.png", p.VX, p.TUNE_Y, "Midi ")
    out += p.letters(index, p.L_AUTHOR + 3, 7, "sid_ch2.png", p.VX, p.TUNE_Y + p.TUNE_DY, "Midi ")
    out.append(t._strip("Midi Heard", "midi_heard.png", 102, index["Midi Heard"], *HEARD))
    out.append(t._strip("Midi Voices", "midi_voices.png", 2, index["Midi Voices"], *VOICES))
    for k in range(6):
        out.append(t._strip("Midi Who %d" % (k + 1), "midi_who.png", len(ROLES), index["Midi Who %d" % (k + 1)],
                            WHO_X[k // 3] + 46, WHO_Y + WHO_DY * (k % 3) + 4, ROLE_W, 16))
    return [p._gate(e, on) for e in out]


def box(index):
    on = hp.shown_while(index, "Midi Page", 1, 2)
    return [p._gate(e, on) for e in [_image("Midi Box", "midi_box.png", index["Midi Page"], *p.BOX)]
            + p.letters(index, p.L_KNOB, p.N_KNOB, "sid_ch2.png", COUNT_LETTERS_X, p.BOX[1] + 52, "Midi ")]


def buttons(index):
    return [t._strip("Midi Save", "midi_save.png", 3, index["Midi Save"], p.SAVE_X, p.TOOL_Y, p.SAVE_W, p.TOOL_H),
            t._strip("Midi Send", "midi_send.png", 3, index["Midi Send"], p.SEND_X, p.TOOL_Y, p.SEND_W, p.TOOL_H)]


def saved(index):
    """After saving two files: what to do with them. OK closes it; the name is the text of the status field."""
    ask = index["Midi Saved"]
    on = hp.shown_while(index, "Midi Saved", 1, 2)
    out = [_image("Midi Saved", "midi_saved.png", ask, *SAVED)]
    out += p.letters(index, p.L_STAT, p.N_STAT, "sid_ch2.png", SAVED[0] + (SAVED[2] - p.N_STAT * 12) // 2 + 1, SAVED[1] + 66, "Saved ")
    out += [_image("Midi OK Face", "midi_ok.png", ask, *SAVED_OK),
            t._button("Midi OK", "sid_tapyes.png", "sid_tapyes.png", 0, 2, ask, *SAVED_OK)]
    return [p._gate(e, on) for e in out]


# ---- HELP: the areas and the panel of sid_help.py, other texts (the same numbers: both choices have 20 steps)
TOPICS = [
    ("HELP", sh.TOPICS[0][1]),
    ("1 - THE MIDI FILE", "TAP FOR THE LIST, THE DATA WHEEL OR Q-LINK 1 STEPS THROUGH IT. PUT .MID FILES INTO THE FOLDER "
                          "'WAVECHIP64 SID' ON A STICK OR DRIVE. THEY APPEAR BY THEMSELVES."),
    ("CHORDS", "ARP: A VOICE PLAYS THE NOTES OF A CHORD QUICKLY ONE AFTER THE OTHER, AS THE OLD GAMES DID. ONE: ONLY THE HIGHEST NOTE."),
    ("GAPS", "FILL: WHERE A VOICE RESTS, ANOTHER TRACK OF THE FILE PLAYS A PHRASE. OFF: THE VOICE RESTS."),
    ("DRUMS", "ON: DRUMS ARE BUILT INTO THE NOTES OF ONE VOICE, SO NO VOICE IS LOST. OFF: WITHOUT DRUMS."),
    ("BENDS", "ON: PITCH BENDS BECOME SLIDES OF THE TRACKER. OFF: THE NOTES STAY STRAIGHT."),
    ("FROM BAR / TO BAR", "TAKES ONLY A PART OF THE SONG. END = ALL OF IT. IF THE SONG IS TOO LONG FOR THE 64 "
                          "PATTERNS, SET TO BAR LOWER."),
    ("FROM BAR / TO BAR", "TAKES ONLY A PART OF THE SONG. END = ALL OF IT."),
    ("WHO PLAYS", "WHICH TRACK OF THE FILE EACH VOICE GOT, AFTER CONVERT. A1 - A3 ARE IN FILE A, B1 - B3 IN FILE B."),
    ("THE TUNE", "TRACKS AND NOTES OF THE MIDI FILE. THE NOTES ARE COUNTED BY CONVERT."),
    ("RESULT", "WHAT CONVERT MADE. HEARD: HOW MANY NOTES OF THE FILE ARE STILL THERE. SET THE TEMPO ON THE MPC."),
    ("PLAY / STOP", "PLAYS THE SONG AS THE TRACKER WILL, SO YOU HEAR IT BEFORE CONVERT. TURN A VALUE AND IT GOES ON WITH IT. "
                    "STARTING THE MPC STOPS IT."),
    ("VOICES", "3: ONE PATTERN FILE. 6: TWO FILES, A AND B, FOR WAVECHIP64 ON TWO TRACKS THAT PLAY TOGETHER. MORE OF THE "
               "SONG IS HEARD."),
    ("LISTEN", "WITH 6 VOICES: PLAY BOTH PARTS TOGETHER, ONLY PART A OR ONLY PART B. IT CHANGES NOTHING IN THE FILES."),
    ("ROWS", "ROWS PER BEAT OF THE TRACKER. AUTO TAKES WHAT FITS THE NOTES. 3 OR 6 FOR TRIPLETS."),
    ("2 - CONVERT", "TURNS THE MIDI FILE INTO PATTERNS AND INSTRUMENTS. LATER CHANGES OF A VALUE COUNT AT ONCE. "
                    "ORANGE = NOT THE DEFAULT."),
    ("4 - TO TRACKER", "LOADS THE SAVED FILE INTO THE TRACKER, WITH 6 VOICES PART A. PART B: OPEN WAVECHIP64 ON A SECOND TRACK "
                       "AND LOAD IT THERE UNDER PATTERN FILE."),
    ("VOICES", "3: ONE PATTERN FILE. 6: TWO FILES FOR TWO TRACKS."),
    ("DEFAULTS", sh.TOPICS[18][1]),
    ("3 - SAVE AS PATTERN", "WRITES ONE PATTERN FILE, OR TWO WITH 6 VOICES: 'NAME A' AND 'NAME B'. THEY STAND IN A FOLDER OF THEIR OWN, "
                            "WITH A + IN THE LIST PATTERN FILE ON TRACKER. NOTHING IS OVERWRITTEN."),
]
assert len(TOPICS) == sh.NUM_TOPICS


def help_entries(index):
    """Over the help of the SID page while a MIDI file is chosen ("Midi Help" = both)."""
    topic = index["Midi Help Topic"]
    on = hp.shown_while(index, "Midi Help", 1, 2)
    out = [t._button("Midi Help Tap %d" % (k + 1), "shelp_sel_%dx%d.png" % (w, h), "shelp_tap_%dx%d.png" % (w, h), tp, sh.NUM_TOPICS, topic, x, y, w, h)
           for k, (tp, x, y, w, h) in enumerate(sh.TAPS) if tp != 17]
    out.append(t._strip("Midi Help Panel", "mhelp_panel.png", sh.NUM_TOPICS, topic, sh.PANEL_X, sh.PANEL_Y, hp.PANEL_W, sh.PANEL_H))
    return [p._gate(e, on) for e in out]

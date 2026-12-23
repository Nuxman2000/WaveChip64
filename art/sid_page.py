"""WaveChip64 2.10: the SID page (a .sid file becomes a tracker song) and the scrolling file list, which
the TRACKER page uses for its pattern files too (own pixel art, own layout).

Top: the big file box (step 1), a tap opens the list. Left: three cards of four values (SOUND, RANGE,
USE), each a Q-Link column. Middle: what is known about the tune, and the result. Right: PLAY and the
knobs TUNE, LENGTH, ROWS (Q-Link column 1; its first Q-Link picks the file). Toolbar, over the whole width: CONVERT
(step 2), status, SAVE AS PATTERN (step 3), TO TRACKER (step 4).

All text that changes is drawn from letters: film strips on "Sid Ch 1..n" (src/sid_page.inl writes
them; the MPC may keep showing an old value text). A letter's frame = glyph + 51 x look; the look is the
colour, for the values also "half a letter to the right" (centred text).

make_pixel_art.main() writes the images; patch_tui.py places them.
Keep the numbers in step with src/sid_page.inl.
"""
import math
import random

import help_page as hp
import instr_page as ip
import make_pixel_art as a
import tracker_page as t

SCREEN, EDGE = t.SCREEN, t.SCREEN_EDGE
CARD, CARD_EDGE = (28, 21, 68), (56, 46, 120)
CYAN, ORANGE, INSIDE = (95, 247, 255), (255, 160, 50), (34, 27, 88)
OK_COL, BAD_COL, BUSY_COL = (110, 230, 110), (255, 90, 90), (250, 225, 90)
GREEN = ((24, 92, 44), (46, 160, 72), (120, 230, 130))        # dark, face, light
GREY = ((40, 34, 80), (52, 44, 104), (90, 80, 150))
RED = ((110, 16, 24), (200, 40, 44), (255, 130, 120))
AMBER = ((120, 60, 10), (190, 100, 30), ORANGE)
LILAC = (190, 180, 240)

# ---- layout
BOX = (18, 48, 892, 76)
CARD_X, CARD_W, CARD_Y, CARD_H = 18, 438, [132, 265, 398], 127
VAL_X, VAL_W, VAL_H, VAL_DY = ip.VAL_X, 96, 48, 60
RX, VX = 484, 614                                             # names and values in the middle
TUNE_Y, TUNE_DY = 170, 26
RES_Y, RES_DY = 298, 37
TOOL_Y, TOOL_H = t.TOOL_Y, t.TOOL_H
CONVERT_X, CONVERT_W, STAT_X, STAT_W, SAVE_X, SAVE_W, SEND_X, SEND_W = 16, 230, 256, 370, 636, 338, 984, 280
PROG_W, PROG_H = 350, 5
SAVE_ALL = "  SAVE ALL   "                                     # the number stands in its last two places
KNOB_X, KNOB_Y = t.KNOB_X, t.KNOB_Y
KNOB_CAPTIONS = [None, "TUNE", "LENGTH", "ROWS"]              # PLAY stands in the first place
KNOBS = ["Sid Tune", "Sid Length", "Sid Rows"]                # Q-Link column 1, below "Sid File"
TEXT_X, TEXT_DY = KNOB_X + a.CAPTION_BOX["knob"][0], 62       # the value under a knob's name
CHECK = (TEXT_X, KNOB_Y[1] + 84, 170, 26)
CHECK_TAP = (TEXT_X - 6, KNOB_Y[1] + 78, 178, 40)
RESET = (760, 2, 150, 38)
COUNT_X = 214
CARD_RECTS = ["%d %d %d %d" % (CARD_X, y, CARD_W, CARD_H) for y in CARD_Y]
QLINK_ZONES = [("Zone Sound", CARD_RECTS[0], "Sid Chip"), ("Zone Range", CARD_RECTS[1], "Sid From"),
               ("Zone Use", CARD_RECTS[2], "Sid Voice 1")]
CARDS = [("SOUND", ["CHIP", "SPEED", "SKIP", "NOTE OFF"]), ("RANGE", ["FROM BAR", "TO BAR", "LOOP", "LOOP AT"]),
         ("USE", ["VOICE 1", "VOICE 2", "VOICE 3", "DIGI"])]

# ---- the letters: first number, count (src/sid_page.inl kL.. / kN..)
G = len(t.FILE_GLYPHS)
L_NAME, N_NAME = 0, 28
L_LIST, N_LIST, LIST_ROWS = L_NAME + N_NAME, 28, 9
L_AUTHOR, N_AUTHOR = L_LIST + LIST_ROWS * N_LIST, 23
L_TUNES, N_TUNES = L_AUTHOR + N_AUTHOR, 3
L_RES, N_RES = L_TUNES + N_TUNES, 9
L_STAT, N_STAT = L_RES + 6 * N_RES, 29
L_VAL, N_VAL = L_STAT + N_STAT, 4
L_KNOB, N_KNOB = L_VAL + 12 * N_VAL, 10
L_COUNT, N_COUNT = L_KNOB + 4 * N_KNOB, 3
L_SAVE, L_ASK = L_COUNT + N_COUNT, L_COUNT + 2 * N_COUNT
NUM_LETTERS = L_ASK + N_COUNT

# ---- the file list: page -> x y w h of the panel, first row y, row step, rows, scroll bar y and h, "List Open"
LISTS = {"sid": dict(panel=(12, 124, 904, 408), y=133, rows=8, bar=(132, 392), open=1, col=CYAN),
         "files": dict(panel=(12, 42, 904, 490), y=82, rows=9, bar=(82, 440), open=2, col=OK_COL)}
ROW_X, ROW_W, ROW_DY, ROW_BOX_H, INFO_X, INFO_W = 24, 808, 49, 47, {"sid": 548, "files": 700}, 124
SWIPE_MORE = 6                                                # 2.11: the finger's area ends this far below the last row
ROW_PLAY = (776, 52, 39)                                      # x, w, h of the play button in a row
BAR_X, BAR_W, BAR_BTN, THUMB_X, THUMB_W, SCROLL_STEPS = 848, 52, 48, 854, 40, 33


def text_width(text, s):
    return len(text) * 6 * s


def colour_button(w, h, text, col, s=3, step=None):
    dark, face, light = col
    c = a.Canvas(w, h)
    c.rect(0, 0, w, h, light)
    c.rect(3, 3, w - 6, h - 6, dark)
    c.rect(3, 3, w - 6, h - 9, face)
    a.draw_text_centred(c, w // 2, (h - 7 * s) // 2, text, s, a.WHITE)
    if step:
        step_square(c, 10, (h - 30) // 2, step, light)
    return c


def step_square(c, x, y, n, col):
    c.rect(x, y, 30, 30, col)
    a.draw_text_centred(c, x + 15, y + 5, str(n), 3, SCREEN)


def glyphs(scale, colours, half=False):
    """The letter strip: every colour (and, with half, every colour in place and half a letter right)."""
    w, h = 6 * scale, 7 * scale + (2 if scale == 2 else 0)
    frames = []
    for col in colours:
        for dx in (0, w // 2) if half else (0,):
            for ch in t.FILE_GLYPHS:
                c = a.Canvas(w + (w // 2 if half else 0), h)
                if ch != " ":
                    a.draw_text(c, dx, 1 if scale == 2 else 0, ch, scale, col)
                frames.append(c)
    return frames


STRIPS = {  # image -> (scale, colours, half): frames as sidGlyphs() in src/sid_page.inl
    "sid_ch4.png": (4, [a.WHITE], False),
    "sid_chlist.png": (3, [LILAC, a.WHITE, t.INS_COL, t.DIGI_COL, CYAN], False),
    "sid_ch3.png": (3, [a.WHITE, ORANGE, t.VAL_COL], True),
    "sid_ch2.png": (2, [a.WHITE, ORANGE, OK_COL, BAD_COL, BUSY_COL], False),
    "sid_ch3w.png": (3, [a.WHITE], False),
}


# ---- PLAY (2.10): a sprayed tag in cyan, green and neon yellow; STOP in the page's own graffiti colours
SPRAY = [(95, 247, 255), (70, 240, 200), (60, 235, 110), (60, 235, 110), (150, 250, 70), (225, 255, 60)]
PLAY = (973, 54, 283, 116)
TIME_X, TIME_Y = 1096 + 8 * 12, 122


def spray(on):
    """The slanted triangle (or the stop square) with a fat outline, drips and spray mist."""
    w, h = 118, 116
    cols = a.GRAFFITI if on else SPRAY
    cx, cy = 54, 50
    m = a._mask(w, h)
    for y in range(h):
        for x in range(w):
            dx, dy = x - cx - 0.12 * (cy - y), y - cy
            m[y][x] = max(abs(dx), abs(dy)) <= 38 * .62 if on else dx >= -38 * .55 and abs(dy) <= (38 - dx) * .62
    m = a._dil_round(m, 4)
    body = [r[:] for r in m]
    for k, x in enumerate((33, 52, 71) if on else (30, 47, 66)):
        end = max(y for y in range(h) if m[y][x])
        for y in range(end, min(h - 4, end + (14, 22, 10)[k])):
            for i in range(4):
                body[y][x + i] = True
    edge = a._sq_dil(body, 3)
    rnd = random.Random(7)
    c = a.Canvas(w, h)
    for _ in range(170):
        an = rnd.random() * 6.283
        r = 40 + rnd.random() ** 2 * 18
        q = rnd.choice((2, 2, 3))
        c.rect(int(cx + math.cos(an) * r), int(cy + math.sin(an) * r), q, q, rnd.choice(cols))
    top, bot = a._bbox(body)[1], a._bbox(m)[3]
    for y in range(h):
        for x in range(w):
            if body[y][x]:
                shine = m[y][x] and not (y >= 5 and x >= 5 and m[y - 5][x - 5])
                c.put(x, y, a.WHITE if shine else cols[min(5, max(0, (y - top) * 6 // (bot - top + 1)))])
            elif edge[y][x]:
                c.put(x, y, a.BLACK)
    return c


def play_frames():
    """"Sid Playing": PLAY, STOP (the time behind PLAYING is letters)."""
    frames = []
    for on in (False, True):
        c = a.Canvas(PLAY[2], PLAY[3])
        a.blit(c, spray(on), 0, 0)
        old, a.GRAFFITI = a.GRAFFITI, a.GRAFFITI if on else SPRAY
        try:
            cap = a.graffiti_caption("STOP" if on else "PLAY", 4)
        finally:
            a.GRAFFITI = old
        a.blit(c, cap, 1092 - PLAY[0], 66 - PLAY[1])
        a.draw_text(c, 1096 - PLAY[0], TIME_Y - PLAY[1], "PLAYING" if on else "TAP TO LISTEN", 2, BUSY_COL if on else a.WHITE)
        frames.append(c)
    return frames


def row_play_frames():
    """"List Play": nothing, play, stop."""
    w, h = ROW_PLAY[1:]
    frames = [a.Canvas(w, h)]
    for on in (False, True):
        cols = a.GRAFFITI if on else SPRAY
        c = a.Canvas(w, h)
        c.rect(0, 0, w, h, a.BLACK)
        for j in range(3, h - 3):
            c.rect(3, j, w - 6, 1, cols[j * 6 // h])
        c.rect(6, 6, w - 12, h - 12, (74, 20, 60) if on else (18, 60, 58))
        cx, cy = w // 2, h // 2
        if on:
            c.rect(cx - 7, cy - 7, 14, 14, a.WHITE)
        else:
            for i in range(9):
                c.rect(cx - 7 + 2 * i, cy - 9 + i, 2, 2 * (9 - i) + 1, a.WHITE)
        frames.append(c)
    return frames


# ---- the list on TRACKER shows three things ("List Kind" 1 files, 2 instruments, 3 digis): one panel, and
# over it the frame and the title of the other two
KIND_TITLE = (28, 54, 330, 20)


def kind_frames(w, h):
    frames = [a.Canvas(w, h), a.Canvas(w, h)]
    for col in (t.INS_COL, t.DIGI_COL):
        c = a.Canvas(w, h)
        c.rect(0, 0, w, h, col)
        frames.append(c)
    return frames


def kind_titles():
    _x, _y, w, h = KIND_TITLE
    frames = [a.Canvas(w, h), a.Canvas(w, h)]
    for text, col in (("CHOOSE AN INSTRUMENT", t.INS_COL), ("CHOOSE A DIGI SOUND", t.DIGI_COL)):
        c = a.Canvas(w, h)
        c.rect(0, 0, w, h, SCREEN)
        a.draw_text(c, 2, 2, text, 2, col)
        frames.append(c)
    return frames


def box_frames():
    """"Sid Box": no files anywhere, files but none chosen, chosen (the name is letters)."""
    frames = []
    _x, _y, w, h = BOX
    for k in range(3):
        c = a.Canvas(w, h)
        c.rect(0, 0, w, h, CYAN)
        c.rect(4, 4, w - 8, h - 8, INSIDE)
        step_square(c, 18, 23, 1, CYAN)
        if k == 0:
            a.draw_text(c, 66, 14, "NO SID OR MIDI FILES", 4, t.FX_COL)
            a.draw_text(c, 66, 52, "PUT THEM INTO THE FOLDER 'WAVECHIP64 SID' ON A STICK OR DRIVE", 2, CYAN)
        elif k == 1:
            a.draw_text(c, 66, 24, "TAP TO CHOOSE A FILE", 4, t.FX_COL)
        else:
            a.draw_text(c, 66, 52, "TAP FOR THE LIST - FILE", 2, CYAN)
        if k:
            c.rect(w - 72, 4, 68, h - 8, CYAN)
            for i in range(16):
                c.rect(w - 54 + i, 30 + i, 33 - 2 * i, 1, SCREEN)
        frames.append(c)
    return frames


def value_box_frames():
    frames = []
    for col in (EDGE, ORANGE):
        c = a.Canvas(VAL_W, VAL_H)
        c.rect(0, 0, VAL_W, VAL_H, col)
        c.rect(2, 2, VAL_W - 4, VAL_H - 4, SCREEN)
        frames.append(c)
    return frames


def check_frames():
    frames = []
    for on in (False, True):
        c = a.Canvas(CHECK[2], CHECK[3])
        c.rect(0, 0, 26, 26, ORANGE if on else EDGE)
        c.rect(3, 3, 20, 20, SCREEN)
        if on:
            for k in range(5):
                c.rect(5 + k, 11 + k, 3, 4, ORANGE)
            for k in range(9):
                c.rect(10 + k, 15 - k, 3, 4, ORANGE)
        a.draw_text(c, 36, 6, "CONVERT ALL", 2, ORANGE if on else a.WHITE)
        frames.append(c)
    return frames


def status_frames():
    frames = []
    for col in (EDGE, BUSY_COL, OK_COL, BAD_COL):
        c = a.Canvas(STAT_W, TOOL_H)
        c.rect(0, 0, STAT_W, TOOL_H, col)
        c.rect(3, 3, STAT_W - 6, TOOL_H - 6, SCREEN)
        frames.append(c)
    return frames


def progress_frames():
    frames = []
    for k in range(51):
        c = a.Canvas(PROG_W, PROG_H)
        if k:
            c.rect(0, 0, PROG_W, PROG_H, CARD_EDGE)
            c.rect(0, 0, PROG_W * k // 50, PROG_H, CYAN)
        frames.append(c)
    return frames


def type_frames():
    frames = []
    for text in ("-", "PSID - PAL", "PSID - NTSC", "RSID - PAL", "RSID - NTSC"):
        c = a.Canvas(11 * 12, 16)
        a.draw_text(c, 0, 1, text, 2, a.WHITE)
        frames.append(c)
    return frames


def info_frames():
    """"List Info": 0 nothing, 1..99 tunes, 100 came with the plugin, 101 the player's own file, 101 + n a folder with n files."""
    frames = []
    for k in range(201):
        c = a.Canvas(INFO_W, 16)
        text = "" if k == 0 else "BUILT IN" if k == 100 else "MY FILE" if k == 101 else "%d FILE%s" % (k - 101, "" if k == 102 else "S") if k > 101 else "%d TUNE%s" % (k, "" if k == 1 else "S")
        a.draw_text(c, 0, 1, text, 2, t.ROWNUM_COL)
        frames.append(c)
    return frames


def sign_frames():
    """"List Sign", left of a name in the list of the pattern files: nothing, + and - of a folder, the line to its files."""
    frames = [a.Canvas(36, ROW_DY) for _ in range(5)]
    for k in (1, 2):
        c = frames[k]
        c.rect(0, 10, 27, 27, CYAN)
        c.rect(3, 13, 21, 21, SCREEN)
        c.rect(7, 22, 13, 3, CYAN)
        if k == 1:
            c.rect(12, 17, 3, 13, CYAN)
    for k in (3, 4):
        frames[k].rect(12, 0, 3, ROW_DY if k == 3 else 24, CYAN)
        frames[k].rect(12, 22, 14, 3, CYAN)
    return frames


def row_frames():
    lit = a.Canvas(ROW_W, ROW_BOX_H)
    lit.rect(0, 0, ROW_W, ROW_BOX_H, a.WHITE)
    lit.rect(2, 2, ROW_W - 4, ROW_BOX_H - 4, t.CURSOR_BG)
    return [a.Canvas(ROW_W, ROW_BOX_H), lit]


def list_panel(which):
    """The panel with its frame, the darker rows, the arrows and the track of the scroll bar."""
    L = LISTS[which]
    px, py, pw, ph = L["panel"]
    c = a.Canvas(pw, ph)
    c.rect(0, 0, pw, ph, L["col"])
    c.rect(3, 3, pw - 6, ph - 6, SCREEN)
    if which == "files":
        a.draw_text(c, 30 - px, 56 - py, "CHOOSE A PATTERN FILE", 2, L["col"])
    for k in range(1, L["rows"], 2):
        c.rect(ROW_X - px, L["y"] - py + k * ROW_DY, ROW_W, ROW_BOX_H, (26, 20, 64))
    x, y, h = BAR_X - px, L["bar"][0] - py, L["bar"][1]
    a.blit(c, a.pixel_button(BAR_W, BAR_BTN, False), x, y)
    a.blit(c, a.pixel_button(BAR_W, BAR_BTN, False), x, y + h - BAR_BTN)
    for k in range(9):
        c.rect(x + 26 - k, y + 18 + k, 2 * k + 1, 1, a.WHITE)
        c.rect(x + 26 - k, y + h - 20 - k, 2 * k + 1, 1, a.WHITE)
    c.rect(x + 10, y + 54, 32, h - 108, CARD_EDGE)
    c.rect(x + 12, y + 56, 28, h - 112, (16, 11, 42))
    return c


def thumb_frames(which):
    """"List Scroll": frame 32 = top, 0 = bottom (a knob that is dragged up and down)."""
    h = LISTS[which]["bar"][1] - 108
    size = h * 3 // 10
    frames = []
    for k in range(SCROLL_STEPS):
        c = t.tap_area(THUMB_W, h)
        y = (h - size) * (SCROLL_STEPS - 1 - k) // (SCROLL_STEPS - 1)
        c.rect(0, y, THUMB_W, size, a.WHITE)
        c.rect(3, y + 3, THUMB_W - 6, size - 6, EDGE)
        for d in (-8, 0, 8):
            c.rect(10, y + size // 2 + d, 20, 3, a.WHITE)
        frames.append(c)
    return frames


# ---- questions on "Sid Ask": 1 defaults, 2 convert all, 3 replace the song; YES = 4, NO = 0
ASK_X, ASK_Y, ASK_W, ASK_H = 214, 184, 512, 222
ASK_BTN_W, ASK_BTN_H, ASK_BTN_Y = 200, 54, ASK_Y + 138
ASK_BTNS = (ASK_X + 46, ASK_X + 266)
ASKS = [(1, "sid_ask1.png", "RESET ALL VALUES?", ("ALL ORANGE VALUES GO BACK", "TO THE DEFAULTS OF THIS FILE."), ORANGE, "sid_yes1.png"),
        (2, "sid_ask2.png", "CONVERT    TUNES?", ("THIS CAN TAKE A WHILE.", "SOUND EFFECTS ARE SKIPPED."), CYAN, "sid_yes2.png"),
        (3, "sid_ask3.png", "REPLACE THE SONG?", ("THE TRACKER IS NOT EMPTY.", "WORK YOU HAVE NOT SAVED IS LOST."), ORANGE, "sid_yes1.png")]
ASK_STEPS = 5
ASK_TITLE_DY = 30


def ask_panel(title, lines, col):
    c = a.Canvas(ASK_W, ASK_H)
    c.rect(0, 0, ASK_W, ASK_H, (12, 8, 32))
    c.rect(6, 6, ASK_W - 12, ASK_H - 12, col)
    c.rect(10, 10, ASK_W - 20, ASK_H - 20, INSIDE)
    for text in (title,) + lines:
        hp.check_font(text)
    a.draw_text(c, (ASK_W - text_width(title, 4)) // 2, ASK_TITLE_DY, title, 4, a.WHITE)
    for i, text in enumerate(lines):
        a.draw_text_centred(c, ASK_W // 2, 78 + i * 22, text, 2, col)
    return c


def files():
    """(file name, frames) of every image of the page except the background."""
    out = [(name, glyphs(*spec)) for name, spec in STRIPS.items()]
    out += [("sid_box.png", box_frames()), ("sid_val.png", value_box_frames()), ("sid_check.png", check_frames()),
            ("sid_status.png", status_frames()), ("sid_prog.png", progress_frames()), ("sid_type.png", type_frames()),
            ("sid_convert.png", [colour_button(CONVERT_W, TOOL_H, "  CONVERT", GREY, step=2), colour_button(CONVERT_W, TOOL_H, "  CONVERT", GREEN, step=2),
                                 colour_button(CONVERT_W, TOOL_H, "  STOP", RED, step=2)]),
            ("sid_send.png", [colour_button(SEND_W, TOOL_H, "  TO TRACKER", col, step=4) for col in (GREY, GREEN, GREEN)]),
            ("sid_save.png", [colour_button(SAVE_W, TOOL_H, text, col, step=3) for text, col in
                              (("  SAVE AS PATTERN", GREY), ("  SAVE AS PATTERN", GREEN), (SAVE_ALL, GREEN), (SAVE_ALL, GREY))]),
            ("sid_tapsave.png", [t.tap_area(SAVE_W, TOOL_H)]), ("list_sign.png", sign_frames()),
            ("sid_reset.png", [colour_button(RESET[2], RESET[3], "DEFAULTS", AMBER, 2)]),
            ("sid_tapbox.png", [t.tap_area(BOX[2], BOX[3])]), ("sid_tapconv.png", [t.tap_area(CONVERT_W, TOOL_H)]),
            ("sid_tapsend.png", [t.tap_area(SEND_W, TOOL_H)]), ("sid_tapcheck.png", [t.tap_area(*CHECK_TAP[2:])]),
            ("sid_tapcard.png", [t.tap_area(CARD_W, CARD_H)]),
            ("sid_yes1.png", [colour_button(ASK_BTN_W, ASK_BTN_H, "YES", AMBER)]), ("sid_yes2.png", [colour_button(ASK_BTN_W, ASK_BTN_H, "ALL   ", GREEN)]),
            ("sid_no.png", [_plain_button("NO")]), ("sid_tapyes.png", [t.tap_area(ASK_BTN_W, ASK_BTN_H)]),
            ("sid_play.png", play_frames()), ("sid_tapplay.png", [t.tap_area(PLAY[2], PLAY[3])]),
            ("list_play.png", row_play_frames()), ("list_tapplay.png", [t.tap_area(ROW_PLAY[1] + 8, ROW_BOX_H)]),
            ("list_kindh.png", kind_frames(LISTS["files"]["panel"][2], 3)), ("list_kindv.png", kind_frames(3, LISTS["files"]["panel"][3])),
            ("list_kindt.png", kind_titles()), ("list_tapins.png", [t.tap_area(t.CUR_BOX[1], TOOL_H)]),
            ("list_row.png", row_frames()), ("list_info.png", info_frames()), ("list_puck.png", [a.Canvas(28, 28)]),
            ("list_tapbtn.png", [t.tap_area(BAR_W, BAR_BTN)]), ("list_tapfile.png", [t.tap_area(t.FILE_BOX[1], TOOL_H)])]
    out += [(image, [ask_panel(title, lines, col)]) for _v, image, title, lines, col, _yes in ASKS]
    for which in LISTS:
        out += [("list_panel_%s.png" % which, [list_panel(which)]), ("list_thumb_%s.png" % which, thumb_frames(which))]
    return out


def _plain_button(text):
    c = a.pixel_button(ASK_BTN_W, ASK_BTN_H, False)
    a.draw_text_centred(c, ASK_BTN_W // 2, (ASK_BTN_H - 21) // 2, text, 3, a.WHITE)
    return c


MIDI_CARDS = [("SOUND", ["CHORDS", "GAPS", "DRUMS", "BENDS"]), ("RANGE", ["FROM BAR", "TO BAR"]), ("WHO PLAYS", [])]


def background(midi=False):
    """bg_sid.png: the dark screen with the cards, names, toolbar label, the captions of the knobs.
    midi: the same with the words for a MIDI file (midi_page.py cuts its parts out of it)."""
    c = a.Canvas(a.W, a.H, a.BLUE)
    px, py, pw, ph = t.PANEL
    c.rect(px, py, pw, ph, EDGE)
    c.rect(px + 3, py + 3, pw - 6, ph - 6, SCREEN)
    c.rect(462, 132, 2, 392, (40, 32, 92))
    for b, (title, labels) in enumerate(MIDI_CARDS if midi else CARDS):
        y0 = CARD_Y[b]
        c.rect(CARD_X, y0, CARD_W, CARD_H, CARD_EDGE)
        c.rect(CARD_X + 2, y0 + 2, CARD_W - 4, CARD_H - 4, CARD)
        a.draw_text(c, CARD_X + 10, y0 + 6, title, 2, ip.HEADS[b])
        for i, text in enumerate(labels):
            a.draw_text_centred(c, VAL_X[i] + VAL_W // 2, y0 + 34, text, 2, t.ROWNUM_COL)
    a.draw_text(c, RX, 142, "THE TUNE", 2, ip.HEADS[0])
    for k, text in enumerate(("TRACKS", "NOTES", "TYPE") if midi else ("AUTHOR", "TUNES", "TYPE")):
        a.draw_text(c, RX, TUNE_Y + k * TUNE_DY, text, 2, t.ROWNUM_COL)
    if midi:
        a.draw_text(c, VX, TUNE_Y + 2 * TUNE_DY, "MIDI", 2, a.WHITE)
    c.rect(RX, 254, 410, 2, CARD_EDGE)
    a.draw_text(c, RX, 268, "RESULT", 2, ip.HEADS[1])
    for k, text in enumerate(("PATTERNS", "BARS", "TEMPO", "INSTRUM.") + (("HEARD", "FILES") if midi else ("DIGIS", "LOOP"))):
        a.draw_text(c, RX, RES_Y + 4 + k * RES_DY, text, 2, t.ROWNUM_COL)
    a.draw_text(c, 18, t.TOOL_LABEL_Y, "MIDI FILE TO TRACKER" if midi else "SID FILE TO TRACKER", 2, a.CYAN, a.SHADOW)
    c.titles = [(80, "SID", 0), (1094, "SETUP", 1)]
    a.tray(c, *(int(v) for v in t.COL4_RECT.split()))
    d = a.decorate(c, [])
    import master_frame
    soft = {tuple(cc) for cc in a.SHADES + [a.BLUE, a.TRAY, a.SHADOW]}
    master_frame.subtle_plates(d, soft, 1.0)
    d = a.draw_titles(d)
    a.draw_text(d, COUNT_X + N_COUNT * 12 + 12, 14, "SID + MIDI FILES FOUND", 2, a.CYAN)
    bx, by, bw, bh = a.CAPTION_BOX["knob"]
    for row, name in enumerate([None, "VOICES", "LISTEN", "ROWS"] if midi else KNOB_CAPTIONS):
        if name is None:
            continue
        cap = None
        for cx, cy in ((3, 3), (2, 3), (2, 2), (1, 2)):
            cap = a.graffiti_caption(name, cx, cy)
            if cap.w <= bw + 6:
                break
        a.blit(d, cap, KNOB_X + bx, max(KNOB_Y[row] + 2, KNOB_Y[row] + by + (bh - cap.h) // 2))
    return d


def _gate(e, handle):
    e["bounds"] = hp._bounds(*(int(v) for v in e["bounds"]["bounds"].split()), handle)
    return e


def letters(index, first, n, image, x, y, tag=""):
    scale, colours, half = STRIPS[image]
    frames = G * len(colours) * (2 if half else 1)
    w, h = 6 * scale, 7 * scale + (2 if scale == 2 else 0)
    return [t._strip("%sSid Ch %d" % (tag, first + k + 1), image, frames, index["Sid Ch %d" % (first + k + 1)],
                     x + k * w, y - (1 if scale == 2 else 0), w + (w // 2 if half else 0), h) for k in range(n)]


def entries(index):
    """The page's pictures, bottom to top (patch_tui.py adds zones, taps, list, questions and help)."""
    import midi_page                                          # 2.13: what a MIDI file shows in place of some of them
    sid = hp.shown_while(index, "Midi Page", 0, 2)
    out = letters(index, L_COUNT, N_COUNT, "sid_ch2.png", COUNT_X, 14)
    for b in range(3):
        for i in range(4):
            k = b * 4 + i
            x, y = VAL_X[i], CARD_Y[b] + VAL_DY
            mark = t._strip("Sid Mark %d" % (k + 1), "sid_val.png", 2, index["Sid Mark %d" % (k + 1)], x, y, VAL_W, VAL_H)
            out.append(_gate(mark, sid) if k >= 6 else mark)
            out += letters(index, L_VAL + k * N_VAL, N_VAL, "sid_ch3.png", x + (VAL_W - N_VAL * 18) // 2 + 1, y + 14)
    out += [_gate(e, sid) for e in letters(index, L_AUTHOR, N_AUTHOR, "sid_ch2.png", VX, TUNE_Y)
            + letters(index, L_TUNES, N_TUNES, "sid_ch2.png", VX, TUNE_Y + TUNE_DY)
            + [t._strip("Sid Type", "sid_type.png", 5, index["Sid Type"], VX, TUNE_Y + 2 * TUNE_DY - 1, 132, 16)]]
    out += midi_page.tune(index)
    for k in range(6):
        out += letters(index, L_RES + k * N_RES, N_RES, "sid_ch3.png", VX, RES_Y + k * RES_DY)
    out.append(t._strip("Sid Playing", "sid_play.png", 2, index["Sid Playing"], *PLAY))
    first, n = t.UI_TIME
    out += [t._strip("Ui Ch %d" % (first + k + 1), "sid_ch2.png", 5 * G, index["Ui Ch %d" % (first + k + 1)],
                     TIME_X + k * 12, TIME_Y - 1, 12, 16) for k in range(n)]
    for r in range(1, 4):
        out += letters(index, L_KNOB + r * N_KNOB, N_KNOB, "sid_ch2.png", TEXT_X, KNOB_Y[r] + TEXT_DY)
    out.append(_gate(t._strip("Sid All", "sid_check.png", 2, index["Sid All"], *CHECK), hp.shown_while(index, "Sid Multi", 1, 2)))
    out.append(_gate(t._strip("Sid Box", "sid_box.png", 3, index["Sid Box"], *BOX), sid))
    out += midi_page.box(index)
    out += letters(index, L_NAME, N_NAME, "sid_ch4.png", BOX[0] + 66, BOX[1] + 14)
    out += [_gate(e, sid) for e in letters(index, L_KNOB, N_KNOB, "sid_ch2.png", BOX[0] + 66 + 24 * 12, BOX[1] + 52)]      # "8 OF 20"
    out.append(t._strip("Sid Go", "sid_convert.png", 3, index["Sid Go"], CONVERT_X, TOOL_Y, CONVERT_W, TOOL_H))
    out.append(t._strip("Sid Frame", "sid_status.png", 4, index["Sid Frame"], STAT_X, TOOL_Y, STAT_W, TOOL_H))
    out += letters(index, L_STAT, N_STAT, "sid_ch2.png", STAT_X + (STAT_W - N_STAT * 12) // 2 + 1, TOOL_Y + 17)
    out.append(t._strip("Sid Progress", "sid_prog.png", 51, index["Sid Progress"], STAT_X + 10, TOOL_Y + 37, PROG_W, PROG_H))
    out.append(t._strip("Sid Done", "sid_send.png", 3, index["Sid Done"], SEND_X, TOOL_Y, SEND_W, TOOL_H))
    out.append(t._strip("Sid Save", "sid_save.png", 4, index["Sid Save"], SAVE_X, TOOL_Y, SAVE_W, TOOL_H))
    out += letters(index, L_SAVE, 2, "sid_ch3.png", SAVE_X + (SAVE_W - text_width(SAVE_ALL, 3) + 3) // 2 + 11 * 18, TOOL_Y + 13)
    return out + midi_page.buttons(index)


def list_pictures(index, which):
    """Panel, rows and names; shown while "List Open" is this list. The scroll bar and the taps come after."""
    L = LISTS[which]
    shown = hp.shown_while(index, "List Open", L["open"], 3)
    px, py, pw, ph = L["panel"]
    out = [t._entry("List Panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": "list_panel_%s.png" % which},
                    index["List Open"], px, py, pw, ph)]
    if which == "files":
        kind = index["List Kind"]
        out += [t._strip("List Kind T", "list_kindh.png", 4, kind, px, py, pw, 3), t._strip("List Kind B", "list_kindh.png", 4, kind, px, py + ph - 3, pw, 3),
                t._strip("List Kind L", "list_kindv.png", 4, kind, px, py, 3, ph), t._strip("List Kind R", "list_kindv.png", 4, kind, px + pw - 3, py, 3, ph),
                t._strip("List Title", "list_kindt.png", 4, kind, *KIND_TITLE)]
    for r in range(L["rows"]):
        y = L["y"] + r * ROW_DY
        out.append(t._strip("List Look %d" % (r + 1), "list_row.png", 2, index["List Look %d" % (r + 1)], ROW_X, y, ROW_W, ROW_BOX_H))
        out += letters(index, L_LIST + r * N_LIST, N_LIST, "sid_chlist.png", ROW_X + 14, y + 13, "List ")
        out.append(t._strip("List Info %d" % (r + 1), "list_info.png", 201, index["List Info %d" % (r + 1)], INFO_X[which], y + 16, INFO_W, 16))
        if which == "files":
            out.append(t._strip("List Sign %d" % (r + 1), "list_sign.png", 5, index["List Sign %d" % (r + 1)], ROW_X + 14, y, 36, ROW_DY))
        if which == "sid":
            import midi_page
            tx, ty, tw, th = midi_page.TAG
            out.append(t._strip("List Tag %d" % (r + 1), "list_tag.png", 3, index["List Tag %d" % (r + 1)], tx, y + ty, tw, th))
            out.append(t._strip("List Play %d" % (r + 1), "list_play.png", 3, index["List Play %d" % (r + 1)], ROW_PLAY[0], y + 4, *ROW_PLAY[1:]))
    return [_gate(e, shown) for e in out]


def swipe_rect(which):
    """The XY pad over the names (2.11): beside the play buttons on SID."""
    L = LISTS[which]
    return ROW_X, L["y"], (ROW_PLAY[0] - 4 if which == "sid" else ROW_X + ROW_W) - ROW_X, L["rows"] * ROW_DY + SWIPE_MORE


def list_taps(which):
    """(name, image, toggle parameter, x, y, w, h)"""
    L = LISTS[which]
    y, h = L["bar"]
    return [("Play %d" % (r + 1), "list_tapplay.png", "Tap Play %d" % (r + 1), ROW_PLAY[0] - 4, L["y"] + r * ROW_DY, ROW_PLAY[1] + 8, ROW_BOX_H)
            for r in range(L["rows"]) if which == "sid"] + \
           [("%s Up" % which, "list_tapbtn.png", "Tap List Up", BAR_X, y, BAR_W, BAR_BTN),
            ("%s Down" % which, "list_tapbtn.png", "Tap List Down", BAR_X, y + h - BAR_BTN, BAR_W, BAR_BTN)]


def ask_entries(index):
    out = []
    ask = index["Sid Ask"]
    for value, image, title, _lines, _col, yes in ASKS:
        shown = hp.shown_while(index, "Sid Ask", value, ASK_STEPS)
        group = [t._entry("Sid Ask %d" % value, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": image},
                          ask, ASK_X, ASK_Y, ASK_W, ASK_H)]
        if value == 2:                                        # the number in "CONVERT 23 TUNES?"
            group += letters(index, L_ASK, 2, "sid_ch4.png", ASK_X + (ASK_W - text_width(title, 4)) // 2 + 8 * 24, ASK_Y + ASK_TITLE_DY, "Ask ")
        # the YES button: picture, the number in "ALL 23", then the touch on top (letters would take its taps)
        group.append(t._entry("Sid Yes Face %d" % value, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": yes},
                              ask, ASK_BTNS[0], ASK_BTN_Y, ASK_BTN_W, ASK_BTN_H))
        if value == 2:
            group += letters(index, L_ASK, 2, "sid_ch3w.png", ASK_BTNS[0] + (ASK_BTN_W - 6 * 18 + 3) // 2 + 4 * 18, ASK_BTN_Y + 16, "Yes ")
        group += [t._button("Sid Yes %d" % value, "sid_tapyes.png", "sid_tapyes.png", 4, ASK_STEPS, ask, ASK_BTNS[0], ASK_BTN_Y, ASK_BTN_W, ASK_BTN_H),
                  t._button("Sid No %d" % value, "sid_no.png", "sid_no.png", 0, ASK_STEPS, ask, ASK_BTNS[1], ASK_BTN_Y, ASK_BTN_W, ASK_BTN_H)]
        out += [_gate(e, shown) for e in group]
    return out


# (name, image, parameter, x, y, w, h, shown while (parameter, value, steps) or None, Q-Link column of this parameter or None[,
#  parameter of the data wheel, if it is another one])
TAPS = [("Sid Box Tap", "sid_tapbox.png", "Tap Sid Box") + BOX + (None, "Sid File"),
        ("Sid Play Tap", "sid_tapplay.png", "Tap Sid Play") + PLAY + (None, None),
        ("Sid Convert Tap", "sid_tapconv.png", "Tap Sid Convert", CONVERT_X, TOOL_Y, CONVERT_W, TOOL_H, None, None),
        ("Sid Save Tap", "sid_tapsave.png", "Tap Sid Save", SAVE_X, TOOL_Y, SAVE_W, TOOL_H, None, None),
        ("Sid Send Tap", "sid_tapsend.png", "Tap Sid Send", SEND_X, TOOL_Y, SEND_W, TOOL_H, None, None),
        ("Sid All Tap", "sid_tapcheck.png", "Sid All") + CHECK_TAP + (("Sid Multi", 1, 2), None),
        ("Sid Reset", "sid_reset.png", "Tap Sid Reset") + RESET + (("Sid Changed", 1, 2), None)]
FIELD_TAPS = [("File Box Tap", "list_tapfile.png", "Tap File Box", t.FILE_BOX[0], TOOL_Y, t.FILE_BOX[1], TOOL_H, None, "Pat File"),
              ("Ins Box Tap", "list_tapins.png", "Tap Ins Box", t.CUR_BOX[0], TOOL_Y, t.CUR_BOX[1], TOOL_H, None, "Tracker", "Cur Instr"),
              ("Digi Box Tap", "list_tapins.png", "Tap Ins Box", t.CUR_BOX[0], TOOL_Y, t.CUR_BOX[1], TOOL_H, ("Ins Digi", 1, 2), "Tracker", "Cur Digi")]

"""WaveChip64 2.2: the INSTR page (tracker instruments, own pixel art, own layout).

Left: three blocks of four values (ENVELOPE, FILTER, PULSE + MOD), each a Q-Link column; every
value is a film strip bound straight to its "Ins ..." parameter (frame = step), with a small
picture under each block (Ins Env View / Ins Flt View / Ins PW View, written by the plugin).
Middle: the wave table, 16 rows of waveform + pitch pictures (Ins W1..16, Ins P1..16, written by
the plugin; looks: playing step, cursor, loop), transparent buttons over the rows set "Step".
Right: the four table knobs (Step, Step Wave, Step Pitch, Table Loop) like on TRACKER.
Toolbar: instrument arrows + number, table speed (+), chip 6581 / 8580, test note, copy, paste, init.

make_pixel_art.main() writes the images; patch_tui.py places them.
Keep the numbers in step with src/instrument.h and src/WaveChip64.cpp (insUiSync).
"""
import make_pixel_art as a
import tracker_page as t

STEPS = 16
NUM_STEP_WAVES = 10                               # --- end, ... keep, 8 waveforms
PITCH_MIN, PITCH_MAX = -48, 48
PITCH_FRAMES = 1 + PITCH_MAX - PITCH_MIN + 1      # 0 = blank
SWEEP_MIN, SWEEP_MAX = -32, 31

# ---- layout ----
PANEL = t.PANEL
DIVIDER_X = 462
BLOCK_Y = [48, 210, 372]                          # 2.6: 20 px between the areas (was 6)
VAL_X = [28 + i * 106 for i in range(4)]
VAL_W, VAL_H, VAL_DY = 96, 40, 54                 # value boxes at block y + VAL_DY
GRAPH_X, GRAPH_DY, GRAPH_W, GRAPH_H = 28, 101, 420, 34
BLOCK_RECTS = ["18 48 438 142", "18 210 438 142", "18 372 438 142"]   # Q-Link areas of columns 1-3
TX = 476                                          # wave table
WAVE_SEG = (TX + 84, 120)                         # waveform, and "LOOP" on the loop step
PITCH_SEG = (TX + 204, 200)
ROW_Y0, ROW_H = t.ROW_Y0, t.ROW_H
TABLE_RECT = "466 64 446 462"                     # touch area of the table (selects the knob column)
KNOB_X, KNOB_Y, COL4_RECT = t.KNOB_X, t.KNOB_Y, t.COL4_RECT
KNOB_CAPTIONS = ["STEP", "WAVE", "PITCH", "LOOP"]
TOOL_LABEL_Y, TOOL_Y, TOOL_H = t.TOOL_LABEL_Y, t.TOOL_Y, t.TOOL_H
ARROW_X = {1: 16, 2: 196}
SEL_BOX = (72, 120)
SPEED_BOX = (264, 56)
PLUS_X, PLUS_W = 324, 44
CHIP_X, CHIP_W = 392, 80                          # two buttons, 4 px apart
TEST_X, TEST_W, TEST_FRAMES = 580, 96, 8           # 2.6: green, lights up while the test note plays
COPY_X, PASTE_X, INIT_X = 684, 768, 856
QLINK_ZONES = [("Zone Env", BLOCK_RECTS[0], "Ins Attack"), ("Zone Flt", BLOCK_RECTS[1], "Ins Filter"),
               ("Zone Pulse", BLOCK_RECTS[2], "Ins Width"), ("Zone Steps", TABLE_RECT, "Step")]
KNOBS = {"Step", "Step Wave", "Step Pitch", "Table Loop"}

# ---- colours ----
SCREEN, EDGE = t.SCREEN, t.SCREEN_EDGE
HEADS = [(0x5F, 0xF7, 0xFF), (0xFF, 0x7F, 0xE8), (0xF8, 0xF0, 0x70)]
BLOCKS = [("ENVELOPE", ["ATK", "DEC", "SUS", "REL"]),
          ("FILTER", ["TYPE", "CUT", "RES", "SWEEP"]),
          ("PULSE + MOD", ["WIDTH", "SWEEP", "RING", "SYNC"])]
# (parameter, image, frames) of the 12 value boxes, block by block
VALUES = [[("Ins Attack", "ins_hex1.png", 16), ("Ins Decay", "ins_hex1.png", 16),
           ("Ins Sustain", "ins_hex1.png", 16), ("Ins Release", "ins_hex1.png", 16)],
          [("Ins Filter", "ins_flt.png", 16), ("Ins Cutoff", "ins_hex2.png", 256),
           ("Ins Reso", "ins_hex1.png", 16), ("Ins Cut Swp", "ins_sweep.png", 64)],
          [("Ins Width", "ins_hex2.png", 256), ("Ins PW Swp", "ins_sweep.png", 64),
           ("Ins Ring", "ins_onoff.png", 16), ("Ins Sync", "ins_onoff.png", 16)]]
WAVE_NAMES = ["---", "..."] + t.WAVE_NAMES[1:]


def readout(w, text, colour=t.FX_COL, h=VAL_H):
    c = a.Canvas(w, h)
    c.rect(0, 0, w, h, EDGE)
    c.rect(2, 2, w - 4, h - 4, SCREEN)
    a.draw_text_centred(c, w // 2, (h - 21) // 2, text, 3, colour)
    return c


def line(c, x0, y0, x1, y1, col, th=2):
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for i in range(n + 1):
        c.rect(x0 + (x1 - x0) * i // n, y0 + (y1 - y0) * i // n, th, th, col)


def env_frames():
    """64 frames: attack level * 16 + decay level * 4 + sustain level (each 0..3)."""
    frames = []
    for al in range(4):
        for dl in range(4):
            for sl in range(4):
                c = a.Canvas(GRAPH_W, GRAPH_H)
                top, bot = 2, GRAPH_H - 2
                sy = bot - (bot - top) * (sl * 4 + 2) // 15
                x1 = 4 + [6, 30, 70, 120][al]
                x2 = x1 + [10, 40, 80, 130][dl]
                line(c, 4, bot, x1, top, t.VAL_COL)
                line(c, x1, top, x2, sy, t.VAL_COL)
                line(c, x2, sy, 330, sy, t.VAL_COL)
                line(c, 330, sy, 412, bot, t.VAL_COL)
                frames.append(c)
    return frames


def flt_frames():
    """32 frames: type (off, LP, BP, HP) * 8 + cutoff level 0..7."""
    frames = []
    for kind in range(4):
        for lvl in range(8):
            c = a.Canvas(GRAPH_W, GRAPH_H)
            top, bot, mid = 4, GRAPH_H - 3, GRAPH_H // 2
            fx = 30 + lvl * 50
            if kind == 0:
                line(c, 4, top, 412, top, t.DIM)
            elif kind == 1:
                line(c, 4, top + 4, fx - 8, top + 4, t.VAL_COL)
                line(c, fx - 8, top + 4, fx, top, t.VAL_COL)
                line(c, fx, top, min(412, fx + 50), bot, t.VAL_COL)
                if fx + 50 < 412:
                    line(c, fx + 50, bot, 412, bot, t.VAL_COL)
            elif kind == 2:
                line(c, 4, bot, max(4, fx - 50), bot, t.VAL_COL)
                line(c, max(4, fx - 50), bot, fx, top, t.VAL_COL)
                line(c, fx, top, min(412, fx + 50), bot, t.VAL_COL)
                if fx + 50 < 412:
                    line(c, fx + 50, bot, 412, bot, t.VAL_COL)
            else:
                if fx - 50 > 4:
                    line(c, 4, bot, fx - 50, bot, t.VAL_COL)
                line(c, max(4, fx - 50), bot, fx, top, t.VAL_COL)
                line(c, fx, top, 412, top + 4, t.VAL_COL)
            if kind:
                c.rect(fx, mid - 1, 2, 3, t.FX_COL)
            frames.append(c)
    return frames


def pw_frames():
    """8 frames: pulse width level 0..7 (1/16 .. 15/16)."""
    frames = []
    for lvl in range(8):
        c = a.Canvas(GRAPH_W, GRAPH_H)
        top, bot, period = 2, GRAPH_H - 2, 96
        high = max(6, period * (2 * lvl + 1) // 16)
        x = 4
        while x < 412:
            x1, x2 = min(412, x + high), min(412, x + period)
            line(c, x, top, x1, top, t.VAL_COL)
            line(c, x1, top, x1, bot, t.VAL_COL)
            line(c, x1, bot, x2, bot, t.VAL_COL)
            if x2 < 412:
                line(c, x2, bot, x2, top, t.VAL_COL)
            x += period
        frames.append(c)
    return frames


def _row_seg(w, look, left, right):
    c = a.Canvas(w, ROW_H)
    play, cursor = look & 1, look & 2
    if play or cursor:
        c.rect(0, 1, w, ROW_H - 2, t.PLAY_BG if play else t.CURSOR_BG)
    if cursor:
        c.rect(0, 0, w, 2, a.WHITE)
        c.rect(0, ROW_H - 2, w, 2, a.WHITE)
        if left:
            c.rect(0, 0, 2, ROW_H, a.WHITE)
        if right:
            c.rect(w - 2, 0, 2, ROW_H, a.WHITE)
    return c


def wave_frames():
    """code * 8 + look (bit 0 playing, bit 1 cursor, bit 2 loop step: "LOOP" after the waveform)."""
    frames = []
    for code in range(NUM_STEP_WAVES):
        for look in range(8):
            c = _row_seg(WAVE_SEG[1], look & 3, True, False)
            a.draw_text(c, 8, t.TEXT_Y, WAVE_NAMES[code], 3, t.DIM if code < 2 else t.WAVE_COL)
            if look & 4:
                a.draw_text(c, 66, 8, "LOOP", 2, t.FX_COL)
            frames.append(c)
    return frames


def pitch_frames():
    """pitch frame (0 blank, 1.. = -48..+48) * 4 + look (bit 0 playing, bit 1 cursor)."""
    frames = []
    for pf in range(PITCH_FRAMES):
        for look in range(4):
            c = _row_seg(PITCH_SEG[1], look, False, True)
            if pf == 0:
                a.draw_text(c, 16, t.TEXT_Y, "...", 3, t.DIM)
            else:
                a.draw_text(c, 16, t.TEXT_Y, "%+03d" % (pf - 1 + PITCH_MIN), 3, t.VAL_COL)
            frames.append(c)
    return frames


def chip_frames():
    """16 detent steps of Chip: 6581 lit on even steps."""
    frames = []
    for k in range(16):
        c = a.Canvas(2 * CHIP_W + 4, TOOL_H)
        a.blit(c, t.button(CHIP_W, "6581", k % 2 == 0), 0, 0)
        a.blit(c, t.button(CHIP_W, "8580", k % 2 == 1), CHIP_W + 4, 0)
        frames.append(c)
    return frames


def plus_button():
    c = a.pixel_button(PLUS_W, TOOL_H, False)
    cx, cy = PLUS_W // 2, TOOL_H // 2
    c.rect(cx - 7, cy - 1, 14, 3, a.WHITE)
    c.rect(cx - 1, cy - 7, 3, 14, a.WHITE)
    return c


# 2.4.3: the instrument library in the title bar: arrows around a box with the name and LOAD (copies it
# into the instrument being edited). 2.6: PRESET / USER choose the bank, SAVE writes a USER sound; the
# name is drawn from letters ("Lib Char"), its frame shows the result ("Lib Msg", as on TRACKER)
LIB_Y, LIB_H = 2, 38
TITLE_X = 112
BANK_X, BANK_W = 268, 86
LIB_PREV_X, LIB_BOX, LIB_NEXT_X, LIB_LOAD, LIB_SAVE = 452, (500, 200), 704, (756, 78), (838, 78)
LIB_DEL = (920, 64)                               # only in the USER bank


def files():
    """(file name, frames) of every image of the page except the background."""
    hexd = "0123456789ABCDEF"
    return [
        ("ins_hex1.png", [readout(VAL_W, hexd[k]) for k in range(16)]),
        ("ins_hex2.png", [readout(VAL_W, "%02X" % k) for k in range(256)]),
        ("ins_sweep.png", [readout(VAL_W, "%+d" % v) for v in range(SWEEP_MIN, SWEEP_MAX + 1)]),
        ("ins_flt.png", [readout(VAL_W, ["OFF", "LOW", "BAND", "HIGH"][k % 4], t.WAVE_COL) for k in range(16)]),
        ("ins_onoff.png", [readout(VAL_W, ["OFF", "ON"][k % 2]) for k in range(16)]),
        ("ins_sel.png", [readout(SEL_BOX[1], ch) for ch in t.INS_CHARS[1:]]),
        ("ins_speed.png", [readout(SPEED_BOX[1], str(k)) for k in range(1, 5)]),
        ("ins_env.png", env_frames()), ("ins_fltview.png", flt_frames()), ("ins_pwview.png", pw_frames()),
        ("ins_wave.png", wave_frames()), ("ins_pitch.png", pitch_frames()),
        ("ins_chip.png", chip_frames()),
        ("ins_tapchip.png", [t.tap_area(CHIP_W, TOOL_H)]),
        ("ins_taprow.png", [t.tap_area(WAVE_SEG[1] + PITCH_SEG[1], ROW_H)]),
        ("ins_plus.png", [plus_button()]),
        ("ins_test.png", test_frames()), ("ins_testtap.png", [t.tap_area(TEST_W, TOOL_H)]),
        ("ins_copy.png", [t.button(80, "COPY", False)]),
        ("ins_paste.png", [t.button(84, "PASTE", False)]),
        ("ins_init.png", [t.button(70, "INIT", False)]),
        ("ins_libload.png", [lib_button(LIB_LOAD[1], "LOAD")]),       # 2.4.3
        ("ins_libsave.png", [lib_button(LIB_SAVE[1], "SAVE")]), ("ins_libdel.png", [lib_button(LIB_DEL[1], "DEL")]),   # 2.6
        ("ins_libbox.png", [lib_box(col) for col in [t.INS_COL] + t.FILE_MSG_COLS[1:]]),
    ] + [("ins_bank%d_%s.png" % (k, s), [lib_button(BANK_W, ["PRESET", "USER"][k], s == "on")]) for k in (0, 1) for s in ("on", "off")]


def test_frames():
    """2.6: "Test Light": 0 = at rest (green), 1..7 = playing: white flash, then waves running outwards."""
    dark, green, light, flash = (24, 92, 44), (46, 160, 72), (120, 230, 130), (225, 255, 225)
    frames = []
    for k in range(TEST_FRAMES):
        w, h = TEST_W, TOOL_H
        face = green if k == 0 else [flash, light, light, light, light, light, green][k - 1]
        c = a.Canvas(w, h)
        c.rect(0, 0, w, h, light if k == 0 else a.WHITE)
        c.rect(3, 3, w - 6, h - 6, dark)
        c.rect(3, 3, w - 6, h - 9, face)
        if 2 <= k <= 6:                               # sound waves left and right of the word
            for d in range(3):
                r = (k - 2 + 2 * d) % 6
                hh = 8 + 3 * r
                for x in (17 - 2 * r, w - 19 + 2 * r):
                    c.rect(x, h // 2 - 2 - hh // 2, 2, hh, dark)
        a.draw_text_centred(c, w // 2, (h - 17) // 2 + (1 if k else 0), "TEST", 2, a.WHITE if k in (0, 7) else (10, 50, 20),
                            (16, 60, 30) if k in (0, 7) else None)
        frames.append(c)
    return frames


def lib_button(w, text, on=False):
    c = a.pixel_button(w, LIB_H, on)
    a.draw_text_centred(c, w // 2, (LIB_H - 14) // 2, text, 2, a.WHITE)
    return c


def lib_box(colour):
    c = a.Canvas(LIB_BOX[1], LIB_H)
    c.rect(0, 0, LIB_BOX[1], LIB_H, colour)
    c.rect(3, 3, LIB_BOX[1] - 6, LIB_H - 6, SCREEN)
    return c


def background():
    """bg_instr.png: dark screen with the block captions, the table heads and row numbers, the
    toolbar labels, the captions of the knobs."""
    c = a.Canvas(a.W, a.H, a.BLUE)
    px, py, pw, ph = PANEL
    c.rect(px, py, pw, ph, EDGE)
    c.rect(px + 3, py + 3, pw - 6, ph - 6, SCREEN)
    c.rect(DIVIDER_X, py + 6, 2, ph - 12, (40, 32, 92))
    for b, (title, labels) in enumerate(BLOCKS):
        y0 = BLOCK_Y[b]
        bx, by, bw, bh = (int(v) for v in BLOCK_RECTS[b].split())   # 2.6: the area to tap, as a quiet card
        c.rect(bx, by, bw, bh, (56, 46, 120))
        c.rect(bx + 2, by + 2, bw - 4, bh - 4, (28, 21, 68))
        a.draw_text(c, VAL_X[0], y0 + 6, title, 2, HEADS[b])
        for i in range(4):
            a.draw_text_centred(c, VAL_X[i] + VAL_W // 2, y0 + 32, labels[i], 2, t.ROWNUM_COL)
    a.draw_text(c, TX, t.HEAD_Y, "STEP", 2, t.ROWNUM_COL)
    a.draw_text(c, WAVE_SEG[0] + 12, t.HEAD_Y, "WAVE", 2, HEADS[0])
    a.draw_text(c, PITCH_SEG[0] + 12, t.HEAD_Y, "PITCH", 2, HEADS[1])
    for s in range(STEPS):
        a.draw_text(c, TX + 8, ROW_Y0 + s * ROW_H + t.TEXT_Y, "%02X" % s, 3, t.ROWNUM_COL)
    for x, text in ((ARROW_X[1], "INSTRUMENT"), (SPEED_BOX[0], "SPEED"), (CHIP_X, "CHIP"), (TEST_X, "C-4"),
                    (COPY_X, "EDIT")):
        a.draw_text(c, x + 2, TOOL_LABEL_Y, text, 2, a.CYAN, a.SHADOW)
    c.titles = [(TITLE_X, "INSTRUMENT", 0), (KNOB_X + a.SLOT_W // 2, "EDIT STEP", 1)]
    tx, ty, tw, th = (int(v) for v in COL4_RECT.split())
    a.tray(c, tx, ty, tw, th)
    d = a.decorate(c, [])
    import master_frame
    soft = {tuple(cc) for cc in a.SHADES + [a.BLUE, a.TRAY, a.SHADOW]}
    master_frame.subtle_plates(d, soft, 1.0)
    d = a.draw_titles(d)
    bx, by, bw, bh = a.CAPTION_BOX["knob"]
    for row, name in enumerate(KNOB_CAPTIONS):
        cap = None
        for cx, cy in ((3, 3), (2, 3), (2, 2), (1, 2)):
            cap = a.graffiti_caption(name, cx, cy)
            if cap.w <= bw + 6:
                break
        y = KNOB_Y[row] + by + (bh - cap.h) // 2
        a.blit(d, cap, KNOB_X + bx, max(KNOB_Y[row] + 2, y))
    return d


def entries(index):
    """TUI entries of the page (under the touch buttons patch_tui.py adds); index: name -> index."""
    out = []
    for b, row in enumerate(VALUES):
        for i, (param, image, frames) in enumerate(row):
            out.append(t._strip(param + " Box", image, frames, index[param],
                                VAL_X[i], BLOCK_Y[b] + VAL_DY, VAL_W, VAL_H))
    for b, (param, image, frames) in enumerate((("Ins Env View", "ins_env.png", 64),
                                                ("Ins Flt View", "ins_fltview.png", 32),
                                                ("Ins PW View", "ins_pwview.png", 8))):
        out.append(t._strip(param, image, frames, index[param], GRAPH_X, BLOCK_Y[b] + GRAPH_DY, GRAPH_W, GRAPH_H))
    for s in range(STEPS):
        y = ROW_Y0 + s * ROW_H
        out.append(t._strip("Ins W%d" % (s + 1), "ins_wave.png", NUM_STEP_WAVES * 8, index["Ins W%d" % (s + 1)],
                            WAVE_SEG[0], y, WAVE_SEG[1], ROW_H))
        out.append(t._strip("Ins P%d" % (s + 1), "ins_pitch.png", PITCH_FRAMES * 4, index["Ins P%d" % (s + 1)],
                            PITCH_SEG[0], y, PITCH_SEG[1], ROW_H))
    for s in range(STEPS):                        # tap a row: the cursor goes there
        out.append(t._button("Row %d" % s, "ins_taprow.png", "ins_taprow.png", s, STEPS, index["Step"],
                             WAVE_SEG[0], ROW_Y0 + s * ROW_H, WAVE_SEG[1] + PITCH_SEG[1], ROW_H))
    out.append(t._strip("Ins Sel", "ins_sel.png", t.NUM_INS - 1, index["Instrument"], SEL_BOX[0], TOOL_Y, SEL_BOX[1], TOOL_H))
    out.append(t._strip("Ins Speed", "ins_speed.png", 4, index["Ins Speed"], SPEED_BOX[0], TOOL_Y, SPEED_BOX[1], TOOL_H))
    out.append(t._strip("Chip Strip", "ins_chip.png", 16, index["Chip"], CHIP_X, TOOL_Y, 2 * CHIP_W + 4, TOOL_H))
    for i, step in enumerate((0, 15)):            # 2.5.2: steps 0 = 6581, 15 = 8580
        out.append(t._button("Chip %d" % i, "ins_tapchip.png", "ins_tapchip.png", step, 16, index["Chip"],
                             CHIP_X + i * (CHIP_W + 4), TOOL_Y, CHIP_W, TOOL_H))
    out.append(t._strip("Test Light", "ins_test.png", TEST_FRAMES, index["Test Light"], TEST_X, TOOL_Y, TEST_W, TOOL_H))   # 2.6
    lx, lw = LIB_BOX                              # 2.6: frame, name, bank buttons
    out.append(t._strip("Lib Box", "ins_libbox.png", 6, index["Lib Msg"], lx, LIB_Y, lw, LIB_H))
    out += t.file_name_entries(index, lx, LIB_Y, lw, LIB_H, "Lib Letter", "Lib Char")
    for k in (0, 1):
        out.append(t._button("Bank %d" % k, "ins_bank%d_on.png" % k, "ins_bank%d_off.png" % k, k, 2, index["Lib Bank"],
                             BANK_X + k * (BANK_W + 4), LIB_Y, BANK_W, LIB_H))
    return out


# toggles (patch_tui.py): (name, image, parameter, x, y, w, h); every press flips the parameter
TOGGLE_BUTTONS = [
    ("Ins Prev", "trk_arrow1_off.png", "Tap Ins Prev", ARROW_X[1], TOOL_Y, t.FILE_ARROW_W, TOOL_H),
    ("Ins Next", "trk_arrow2_off.png", "Tap Ins Next", ARROW_X[2], TOOL_Y, t.FILE_ARROW_W, TOOL_H),
    ("Ins Speed Up", "ins_plus.png", "Tap Speed", PLUS_X, TOOL_Y, PLUS_W, TOOL_H),
    ("Ins Test", "ins_testtap.png", "Tap Test", TEST_X, TOOL_Y, TEST_W, TOOL_H),
    ("Ins Copy", "ins_copy.png", "Tap Copy", COPY_X, TOOL_Y, 80, TOOL_H),
    ("Ins Paste", "ins_paste.png", "Tap Paste", PASTE_X, TOOL_Y, 84, TOOL_H),
    ("Ins Init", "ins_init.png", "Tap Init", INIT_X, TOOL_Y, 70, TOOL_H),
    # 2.4.3: the instrument library
    ("Lib Prev", "trk_tarrow1_off.png", "Tap Lib Prev", LIB_PREV_X, LIB_Y, t.TARROW_W, LIB_H),
    ("Lib Next", "trk_tarrow2_off.png", "Tap Lib Next", LIB_NEXT_X, LIB_Y, t.TARROW_W, LIB_H),
    ("Lib Load", "ins_libload.png", "Tap Lib Load", LIB_LOAD[0], LIB_Y, LIB_LOAD[1], LIB_H),
    ("Lib Save", "ins_libsave.png", "Tap Lib Save", LIB_SAVE[0], LIB_Y, LIB_SAVE[1], LIB_H),
]

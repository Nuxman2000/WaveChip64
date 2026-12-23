"""WaveChip64 2.0: the TRACKER page (own pixel art, own layout).

The MPC can only show parameters, so the pattern table is made of film strips:
every shown cell is four pictures (note, waveform + effect, value high digit,
value low digit), each a parameter the plugin writes (src/WaveChip64.cpp
trkViewTick). Since 2.4.7 the cell pictures have one look; the bar of the playing
row and the cursor box are one picture per row behind them ("Row Look 1..16":
cursor voice 0..3, + 4 while the row plays). 48 transparent buttons over the cells set
"Trk Cell" (tap = move the cursor there). A toolbar under the table has the
Tracker and Track Rec switches, the page buttons 00/10/20/30, the note-off and
clear buttons and the rows-per-beat and edit-step read-outs. The four editing
knobs (Note, Cell Wave, Effect, Fx Value) are ordinary kit knobs in the right
column; the other Q-Links of the page (ui.json) have no picture.
2.8 mixer: a tap on a column head flips "Mixer"; while it is on, a picture of the same knob tray and
the four volume knobs (Q-Link column 2) lie over the editing knobs.

make_pixel_art.main() writes the images; patch_tui.py places them.
Keep the numbers here in step with src/tracker.h (kNumNotes, kNumWaves, kNumFx,
kNumDigits, kVariants, kRowsPerBeat).
"""
import make_pixel_art as a

ROWS, VOICES, VIEW_ROWS, PAGES = 64, 3, 16, 4
NUM_NOTES, NUM_WAVES, NUM_FX, NUM_DIGITS, VARIANTS = 98, 9, 6, 17, 1
ROWS_PER_BEAT = [2, 3, 4, 6, 8]
MIDI_LOW = 12

# ---- layout (page pixels) ----
ROWNUM_X, ROWNUM_W = 20, 50
# 2.8: a fourth column (DIGI) beside the voices: the letters are as big as before, the gaps smaller
VOICE_X, VOICE_W = [84, 304, 524], 208
# x offset in the voice, width (2.2: the instrument digit between note and waveform)
SEGS = {"note": (0, 62), "ins": (62, 26), "wfx": (88, 82), "hi": (170, 20), "lo": (190, 18)}
FX_AT = 146                                       # where the effect digit's part of "wfx" begins (help_page.py)
DIGI_X, DIGI_W = 750, 152
DIGI_COL = (255, 165, 70)
DIGI_SEGS = {"note": (4, 62), "num": (68, 24), "fx": (92, 20), "hi": (112, 18), "lo": (130, 18)}
DIGI_NUM_TAP = (54, 44)                           # tap area of the number
DIGI_GLYPH_W, DIGI_GLYPH_H, DIGI_CHARS = 12, 16, 8
INS_COL = (255, 127, 232)
INS_CHARS = ".123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"     # 2.5: 35 instruments (src/instrument.h insChar)
NUM_INS = len(INS_CHARS)
ROW_Y0, ROW_H = 94, 27                            # 2.9: 1 px tighter, room for the big column heads
# 2.8: the column heads are buttons (they open the mixer) and show the volume of the column
HEADS = [("VOICE 1", VOICE_X[0], VOICE_W, "Vol Voice 1"), ("VOICE 2", VOICE_X[1], VOICE_W, "Vol Voice 2"),
         ("VOICE 3", VOICE_X[2], VOICE_W, "Vol Voice 3"), ("DIGI", DIGI_X, DIGI_W, "Vol Digi")]
HEAD_TAP_Y, HEAD_TAP_H = 44, 48                  # 2.9: the heads are buttons of 48 px (were 32)
VOL_W, VOL_H = 50, 16
HEAD_BTN_Y, HEAD_BTN_H = 45, 46                  # the drawn button inside the tap area
HEAD_Y = HEAD_BTN_Y + 8                           # the names and the volume
HEAD_BAR_Y, HEAD_BAR_H = HEAD_BTN_Y + HEAD_BTN_H - 14, 5   # the level bar under them
PANEL = (12, 42, 904, 490)                       # x, y, w, h of the dark "screen" behind the table
# 2.1.2: the four editing knobs sit higher (KNOB_Y), so the toolbar runs across the whole page
KNOB_Y = [53, 173, 293, 413]                      # centred between the title bar and the toolbar
KNOB_X = 975                                      # 8 px left of the grid, so the tray stays clear of the page frame
COL4_RECT = "970 48 288 477"                      # Q-Link area and tray of the knobs, 5 px around
TOOL_LABEL_Y, TOOL_Y, TOOL_H = 538, 556, 48       # 2.3: 48 px high (SDK 1.2 touch minimum; was 40)
SEG_W = 60
TOGGLES = {"Tracker": 16, "Track Rec": 228}      # x of the OFF button; ON follows at +SEG_W+4 (2.9: REC .. CLR +76)
PAGE_X, PAGE_W = [288, 344, 400, 456], 52        # 2.0-2.2: page buttons (since 2.2.1 page = Q-Link only)
# 2.2.1: the current instrument in their place: arrows and a box ("--", 01..0F)
# 2.10: INSTRUMENT and PATTERN FILE are fields that open a list: (x, width), the last FIELD_ARROW_W with an arrow
CUR_BOX = (300, 220)
FIELD_ARROW_W = 48
INS_TAP = (52, 42)                                # x offset in the voice, width: tap area of the pink digit
# 2.2.1: the page buttons stand in a column between the table and the knobs, with arrows above
# (previous page) and below (next page)
VPAGE_X, VPAGE_W, VPAGE_H = 920, 48, 52             # 2.3: 48 wide (was 46)
VPAGE_Y = [129, 216, 303, 390]                    # even gaps of 35 px between the arrows
VARROW_Y, VARROW_H = {1: 50, 2: 478}, 44          # 1 = up (previous page), 2 = down (next page)
ACT_X = {1: 532, 2: 596, 3: 660}                  # 3 = UNDO (2.9)                          # Trk Action 1 = note off "===", 2 = clear "CLR"
SPEED_BOX = (152, 64)                             # 2.9: beside TRACKER (playing, not entering)
STEP_BOX = (732, 56)
# 2.9: three fields behind the toolbar: playing (light), entering notes (dark), files (light), x0..x1
FIELD_Y0, FIELD_Y1 = 534, 617
FIELDS = [(12, 222, "light"), (224, 794, "dark"), (796, 1270, "light")]
FIELD_COLS = {"light": ((74, 62, 150), (120, 106, 200), (44, 34, 100)),   # fill, top edge, bottom edge
              "dark": ((24, 18, 58), (52, 42, 110), (12, 9, 30))}
DIVIDER = (924, 1266, 525)                        # x0, x1, y: a line between the knob tray and PATTERN FILE
# 2.1: pattern files - name of the selected file (MPC text, a Value label on "Pat File") in a box
# whose frame shows the result (File Msg), arrows (File Step 1 / 2, 2.1.1), LOAD and SAVE
# (File Action 1 / 2)
FILE_ARROW_W = 52                                 # the arrows of INSTR
FILE_BOX = (800, 288)
FILE_ACT_X, FILE_ACT_W = {1: 1092, 2: 1152, 3: 1212}, 56   # LOAD, SAVE, 2.9: DEL (own files only)
DEL_COL, DEL_GREY = (255, 90, 90), (110, 100, 150)
FILE_MSG_COLS = [(64, 132, 255), (250, 225, 90), (110, 230, 110), (95, 247, 255), (255, 90, 90), (255, 90, 90)]
# 2.4 song mode, since 2.4.1 in the title bar left and right of "TRACKER": each value in a box
# (x, width) with arrows on both sides, and the bars the MPC sequence needs (three digit strips)
HEAD_BOXES = {"Pattern": (62, 92), "Song": (594, 92), "Pos Pattern": (790, 84)}
HEAD_BOX_Y, HEAD_BOX_H = 2, 38                    # the title bar, above the table panel (y 42)
TARROW_W = 44
# arrows: (name, image, toggle parameter, x)
TITLE_ARROWS = [("Pat Prev", -1, "Tap Pat Prev", 14), ("Pat Next", 1, "Tap Pat Next", 158),
                ("Song Prev", -1, "Tap Song Prev", 546), ("Song Next", 1, "Tap Song Next", 690),
                ("PosPat Prev", -1, "Tap PosPat Prev", 742), ("PosPat Next", 1, "Tap PosPat Next", 878)]
BARS_BOX = (214, 120)                             # x, width: "nnn BARS"
BARS_DIGIT_X, BARS_DIGIT_W = [222, 236, 250], 14
# 2.7: the song's tempo right of => END: a box whose frame compares it with the MPC's tempo ("Bpm Look":
# grey unknown, green exact, yellow close, red off) and six character strips ("Bpm Char 1..6")
BPM_BOX = (928, 130)
BPM_CHAR_X, BPM_CHAR_W, BPM_GLYPHS = 933, 12, " 0123456789.-"
BPM_COLS = [(110, 96, 180), (96, 235, 120), (255, 215, 60), (255, 90, 90), (110, 40, 70)]   # last: red, blinking
EDIT_TITLE_X = 1160                               # centre of "EDIT CELL", right of that box
SLOTS, ORDER_MAX = 64, 64                         # src/tracker.h kSlots, kOrderMax
TABLE_RECT = "10 42 904 490"                     # Q-Link highlight areas (patch_tui.py), 10 px around
TOOLBAR_RECT = "10 532 784 87"   # 2.9: the whole field with its labels                    # column 1: Tracker, Track Rec, Rows/Beat, Edit Step
FILE_RECT = "794 532 478 87"                      # column 3: Pat File (2.9: to DEL)
# 2.1.1: touching these areas selects the Q-Link column (the MPC only does that for controls that
# carry a "Q-Link" action): name, x y w h, parameter whose column it selects
QLINK_ZONES = [("Zone Tools", TOOLBAR_RECT, "Tracker"), ("Zone Table", TABLE_RECT, "Note"),
               ("Zone File", FILE_RECT, "Pat File")]

# ---- colours ----
SCREEN = (22, 16, 56)
SCREEN_EDGE = (120, 105, 196)
PLAY_BG, PLAY_EDGE = (58, 46, 138), (120, 105, 196)   # the bar of the playing row
CURSOR_BG = (48, 38, 118)
DIM = (90, 80, 170)
DIM_ON = (150, 140, 225)
NOTE_COL = a.WHITE
OFF_COL = (255, 120, 120)
WAVE_COL = (110, 230, 240)
FX_COL = (250, 225, 90)
VAL_COL = (160, 240, 140)
BEAT_COL = (250, 225, 90)
ROWNUM_COL = (140, 125, 215)
VOICE_COLS = [(0x5F, 0xF7, 0xFF), (0xFF, 0x7F, 0xE8), (0xF8, 0xF0, 0x70)]

KEY_NAMES = ["C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"]
WAVE_NAMES = ["...", "TRI", "SAW", "PUL", "NOI", "T+S", "T+P", "S+P", "TSP"]
HEX = "0123456789ABCDEF"
SCALE = 3                                         # 5 x 7 font at 3x: 15 x 21 px letters
TEXT_Y = 3                                        # 2.9: centred in the 27 px rows


def note_text(n):
    if n == 0:
        return "---"
    if n == 1:
        return "==="
    m = MIDI_LOW + n - 2
    return KEY_NAMES[m % 12] + str(m // 12 - 1)


def _cell(part, variant):
    """Empty picture of one cell part in a look: background bar and cursor box edges."""
    x0, w = SEGS[part]
    c = a.Canvas(w, ROW_H)
    cursor = variant & 1
    if cursor:
        c.rect(0, 1, w, ROW_H - 2, CURSOR_BG)                                    # one white box around the four parts of the cell
        c.rect(0, 0, w, 2, a.WHITE)
        c.rect(0, ROW_H - 2, w, 2, a.WHITE)
        if part == "note":
            c.rect(0, 0, 2, ROW_H, a.WHITE)
        if part == "lo":
            c.rect(w - 2, 0, 2, ROW_H, a.WHITE)
    return c


PLAY_BAR = (VOICE_X[0], DIGI_X + DIGI_W - VOICE_X[0])   # x, width


def row_look_frames():
    """10 frames: cursor (0 none, 1..3 voice, 4 DIGI) + 5 x playing."""
    frames = []
    for look in range(10):
        c = a.Canvas(PLAY_BAR[1], ROW_H)
        if look >= 5:
            c.rect(0, 1, PLAY_BAR[1], ROW_H - 2, PLAY_BG)
            c.rect(0, 1, PLAY_BAR[1], 2, PLAY_EDGE)
            c.rect(0, ROW_H - 3, PLAY_BAR[1], 2, PLAY_EDGE)
        if look % 5:
            x = (VOICE_X + [DIGI_X])[look % 5 - 1] - PLAY_BAR[0]
            w = DIGI_W if look % 5 == 4 else VOICE_W
            c.rect(x, 0, w, ROW_H, a.WHITE)
            c.rect(x + 2, 2, w - 4, ROW_H - 4, PLAY_BG if look >= 5 else CURSOR_BG)
        frames.append(c)
    return frames


def _txt(c, x, text, colour):
    a.draw_text(c, x, TEXT_Y, text, SCALE, colour)


def note_frames():
    frames = []
    for variant in range(VARIANTS):
        lit = variant != 0
        for n in range(NUM_NOTES):
            c = _cell("note", variant)
            col = (DIM_ON if lit else DIM) if n == 0 else OFF_COL if n == 1 else NOTE_COL
            _txt(c, 4, note_text(n), col)
            frames.append(c)
    return frames


def wfx_frames():
    frames = []
    for variant in range(VARIANTS):
        lit = variant != 0
        for wave in range(NUM_WAVES):
            for fx in range(NUM_FX):
                c = _cell("wfx", variant)
                _txt(c, 4, WAVE_NAMES[wave], (DIM_ON if lit else DIM) if wave == 0 else WAVE_COL)
                _txt(c, 62, "." if fx == 0 else str(fx), (DIM_ON if lit else DIM) if fx == 0 else FX_COL)
                frames.append(c)
    return frames


def ins_frames():
    """2.2: the cell's instrument, 36 values (0 = '.')."""
    frames = []
    for variant in range(VARIANTS):
        lit = variant != 0
        for i in range(NUM_INS):
            c = _cell("ins", variant)
            _txt(c, 4, INS_CHARS[i], (DIM_ON if lit else DIM) if i == 0 else INS_COL)
            frames.append(c)
    return frames


def digit_frames(part):
    frames = []
    x = 4 if part == "hi" else 2
    for variant in range(VARIANTS):
        lit = variant != 0
        for d in range(NUM_DIGITS):
            c = _cell(part, variant)
            _txt(c, x, "." if d == 16 else HEX[d], (DIM_ON if lit else DIM) if d == 16 else VAL_COL)
            frames.append(c)
    return frames


def digi_files():
    """2.8: the DIGI column: number of the sound, effect, value digit (nothing without an effect), and the
    box at INSTRUMENT while the cursor is in the column (frame 0 = clear, the pink one shows)."""
    num, fx, val = [], [], []
    for i in range(NUM_INS):
        c = a.Canvas(DIGI_SEGS["num"][1], ROW_H)
        _txt(c, 4, INS_CHARS[i], DIM if i == 0 else DIGI_COL)
        num.append(c)
    for i in range(NUM_FX):
        c = a.Canvas(DIGI_SEGS["fx"][1], ROW_H)
        if i:
            _txt(c, 2, str(i), FX_COL)
        fx.append(c)
    for d in range(NUM_DIGITS):
        c = a.Canvas(DIGI_SEGS["hi"][1], ROW_H)
        if d < 16:
            _txt(c, 2, HEX[d], VAL_COL)
        val.append(c)
    box = field_box(CUR_BOX[1], DIGI_COL)
    glyphs = []
    for ch in FILE_GLYPHS:                       # the number of the digi, where the instrument's number stands
        c = a.Canvas(18, 21)
        if ch != " ":
            a.draw_text(c, 0, 0, ch, 3, DIGI_COL)
        glyphs.append(c)
    return [("trk_dnum.png", num), ("trk_dfx.png", fx), ("trk_dval.png", val), ("trk_digibox.png", [a.Canvas(CUR_BOX[1], TOOL_H), box]),
            ("trk_digiglyph.png", glyphs), ("trk_tapdigi.png", [tap_area(DIGI_W, ROW_H)]),
            ("trk_tapdnum.png", [tap_area(DIGI_NUM_TAP[1], ROW_H)])]


INS_NUM_AT, INS_NAME_X = (CUR_BOX[0] + 10, TOOL_Y + 14), CUR_BOX[0] + 48   # number, and the name in one or two lines


def volume_frames():
    """2.8: the volume in a column head, 0..100 %: dim at 100, yellow below, red OFF at 0."""
    frames = []
    for v in range(101):
        c = a.Canvas(VOL_W, VOL_H)
        text = "OFF" if v == 0 else "%d%%" % v
        a.draw_text(c, VOL_W - 12 * len(text), 1, text, 2, OFF_COL if v == 0 else FX_COL if v < 100 else DIM_ON)
        frames.append(c)
    return frames


def _crop(c, x, y, w, h):
    out = a.Canvas(w, h)
    out.px = [row[x:x + w] for row in c.px[y:y + h]]
    return out


MIX_TITLE = (1062, 0, 1280 - 1062, 42)            # the part of the title bar with "EDIT CELL" / "MIXER"


def mixer_files():
    """The knob tray and the title of the same background, with the names of the mixer."""
    bg = background(mixer=True)
    return [("trk_mix_tray.png", [_crop(bg, *(int(v) for v in COL4_RECT.split()))]),
            ("trk_mix_title.png", [_crop(bg, *MIX_TITLE)]), ("trk_mix_vol.png", volume_frames()),
            ("trk_taphead.png", [tap_area(VOICE_W, HEAD_TAP_H)]), ("trk_tapheadd.png", [tap_area(DIGI_W, HEAD_TAP_H)]),
            ("trk_headbar.png", head_bar_frames(VOICE_W, VOICE_COLS[0])), ("trk_headbar2.png", head_bar_frames(VOICE_W, VOICE_COLS[1])),
            ("trk_headbar3.png", head_bar_frames(VOICE_W, VOICE_COLS[2])), ("trk_headbard.png", head_bar_frames(DIGI_W, DIGI_COL)),
            ("trk_headlit.png", head_lit_frames(VOICE_W)), ("trk_headlitd.png", head_lit_frames(DIGI_W))]


def head_bar_frames(w, col):
    """2.9: the level bar in a column head, 0..100 %."""
    bw = w - 24
    frames = []
    for v in range(101):
        c = a.Canvas(bw, HEAD_BAR_H)
        c.rect(0, 0, bw * v // 100, HEAD_BAR_H, col)
        frames.append(c)
    return frames


def head_lit_frames(w):
    """2.9: on "Mixer": nothing, or a white frame inside the head while the mixer is open."""
    lit = a.Canvas(w - 4, HEAD_BTN_H)
    lw = w - 4
    for r in ((0, 0, lw, 4), (0, HEAD_BTN_H - 4, lw, 4), (0, 0, 4, HEAD_BTN_H), (lw - 4, 0, 4, HEAD_BTN_H)):
        lit.rect(*r, a.WHITE)
    return [a.Canvas(w - 4, HEAD_BTN_H), lit]


def rownum_frames(i):
    """Row number i of the page, 20 frames: page * 5 + rows-per-beat choice (beat rows in yellow)."""
    frames = []
    for page in range(PAGES):
        for rpb in ROWS_PER_BEAT:
            row = page * VIEW_ROWS + i
            c = a.Canvas(ROWNUM_W, ROW_H)
            a.draw_text(c, 8, TEXT_Y, "%02X" % row, SCALE, BEAT_COL if row % rpb == 0 else ROWNUM_COL)
            frames.append(c)
    return frames


def rownum_column_frames():
    """2.4.7: all 16 row numbers as one picture, 20 frames (page * 5 + rows-per-beat choice)."""
    rows = [rownum_frames(i) for i in range(VIEW_ROWS)]
    frames = []
    for k in range(len(rows[0])):
        c = a.Canvas(ROWNUM_W, ROW_H * VIEW_ROWS)
        for i in range(VIEW_ROWS):
            a.blit(c, rows[i][k], 0, i * ROW_H)
        frames.append(c)
    return frames


def button(w, text, on, colour=a.WHITE):
    c = a.pixel_button(w, TOOL_H, on)
    a.draw_text_centred(c, w // 2, (TOOL_H - 14) // 2, text, 2, colour)
    return c


def lit_button(w, text, light, face, dark):
    """2.6.1: the lit half of TRACKER in its own colour: OFF red, ON green (as TEST on the INSTR page)."""
    c = a.Canvas(w, TOOL_H)
    c.rect(0, 0, w, TOOL_H, light)
    c.rect(3, 3, w - 6, TOOL_H - 6, dark)
    c.rect(3, 3, w - 6, TOOL_H - 9, face)
    a.draw_text_centred(c, w // 2, (TOOL_H - 14) // 2, text, 2, a.WHITE)
    return c


REC_RED = (255, 40, 40)


def rec_button(on):
    """2.9: REC is one button. Off: a plain button. On: dark red face, bright red frame and letters."""
    if not on:
        return button(SEG_W, "REC", False)
    c = a.Canvas(SEG_W, TOOL_H)
    c.rect(0, 0, SEG_W, TOOL_H, REC_RED)
    c.rect(3, 3, SEG_W - 6, TOOL_H - 6, (70, 6, 14))
    a.draw_text_centred(c, SEG_W // 2, (TOOL_H - 14) // 2, "REC", 2, REC_RED)
    return c


def toggle_frames(param):
    """16 detent steps of Tracker / Track Rec (step k: OFF lit when k is even)."""
    frames = []
    if param == "Track Rec":                      # 2.9: one button
        return [rec_button(k % 2 == 1) for k in range(16)]
    on_text = "REC"
    for k in range(16):
        c = a.Canvas(2 * SEG_W + 4, TOOL_H)
        if param == "Tracker":
            a.blit(c, lit_button(SEG_W, "OFF", (255, 130, 120), (200, 40, 44), (110, 16, 24)) if k % 2 == 0 else button(SEG_W, "OFF", False), 0, 0)
            a.blit(c, lit_button(SEG_W, "ON", (120, 230, 130), (46, 160, 72), (24, 92, 44)) if k % 2 else button(SEG_W, "ON", False), SEG_W + 4, 0)
            frames.append(c)
            continue
        a.blit(c, button(SEG_W, "OFF", k % 2 == 0), 0, 0)
        a.blit(c, button(SEG_W, on_text, k % 2 == 1, (255, 120, 120) if param == "Track Rec" and k % 2 else a.WHITE),
               SEG_W + 4, 0)
        frames.append(c)
    return frames


def readout_frames(w, texts):
    frames = []
    for t in texts:
        c = a.Canvas(w, TOOL_H)
        c.rect(0, 0, w, TOOL_H, a.LBLUE)
        c.rect(2, 2, w - 4, TOOL_H - 4, SCREEN)
        a.draw_text_centred(c, w // 2, (TOOL_H - 7 * SCALE) // 2, t, SCALE, FX_COL)
        frames.append(c)
    return frames


def field_box(w, col):
    """2.10: a field with a list: frame and arrow part in one colour (the arrow itself is a strip on "List Kind")."""
    c = a.Canvas(w, TOOL_H)
    c.rect(0, 0, w, TOOL_H, col)
    c.rect(3, 3, w - 3 - FIELD_ARROW_W, TOOL_H - 6, SCREEN)
    return c


def field_arrow_frames(kinds):
    """"List Kind" (0 closed, 1 files, 2 instruments, 3 digis): the arrow points up while this field's list is open."""
    frames = []
    for k in range(4):
        c = a.Canvas(FIELD_ARROW_W, TOOL_H)
        for i in range(18):
            n = 13 - i * 12 // 17
            c.rect(FIELD_ARROW_W // 2 - n, TOOL_H // 2 - 9 + (17 - i if k in kinds else i), 2 * n, 1, SCREEN)
        frames.append(c)
    return frames


def curins_frames():
    """The number of the current instrument, 36 frames: "--" (none), 1..Z, in the pink of the column."""
    frames = []
    for i in range(NUM_INS):
        c = a.Canvas(36, 21)
        a.draw_text(c, 0, 0, INS_CHARS[i] if i else "--", 3, INS_COL if i else DIM_ON)
        frames.append(c)
    return frames


# 2.10: letters of the fields ("Ui Ch", src/sid_page.inl kLBig ..): every letter in place and shifted
UI_BIG, UI_SMALL, UI_INS, UI_TIME = (0, 13), (13, 19), (51, 10), (71, 5)      # first number, letters in a line
UI_STRIPS = {"trk_fbig.png": (3, FX_COL, 9, 0), "trk_fsmall.png": (2, FX_COL, 6, 0), "trk_insname.png": (2, a.WHITE, 0, 10)}


def ui_glyph_frames(scale, col, dx, dy):
    frames = []
    for on in (0, 1):
        for ch in FILE_GLYPHS:
            c = a.Canvas(6 * scale + dx, 7 * scale + dy)
            if ch != " ":
                a.draw_text(c, on * dx, on * dy, ch, scale, col)
            frames.append(c)
    return frames


def ui_letters(index, first, n, image, x, y):
    scale, _col, dx, dy = UI_STRIPS[image]
    return [_strip("Ui Ch %d" % (first + k + 1), image, 2 * len(FILE_GLYPHS), index["Ui Ch %d" % (first + k + 1)],
                   x + k * 6 * scale, y, 6 * scale + dx, 7 * scale + dy) for k in range(n)]


def head_frames(param):
    """2.4: read-outs in the table head: PAT 01..40, POS 00..3F (SONG - = off), => 01..40 (=> END)."""
    if param == "Pattern":
        texts, col = ["PAT %02X" % (i + 1) for i in range(SLOTS)], INS_COL
    elif param == "Song":
        texts, col = ["SONG -"] + ["POS %02X" % i for i in range(ORDER_MAX)], FX_COL
    else:
        texts, col = ["=> END"] + ["=> %02X" % (i + 1) for i in range(SLOTS)], WAVE_COL
    w = HEAD_BOXES[param][1]
    frames = []
    for i, t in enumerate(texts):
        c = a.Canvas(w, HEAD_BOX_H)
        c.rect(0, 0, w, HEAD_BOX_H, col)
        c.rect(3, 3, w - 6, HEAD_BOX_H - 6, SCREEN)
        off = param == "Song" and i == 0
        a.draw_text_centred(c, w // 2, (HEAD_BOX_H - 14) // 2, t, 2, DIM_ON if off else col)
        frames.append(c)
    return frames


def bars_digit_frames():
    """2.4.1: one digit of the bar count, 11 frames (0..9, 10 = blank), on the box's dark inside."""
    frames = []
    for d in range(11):
        c = a.Canvas(BARS_DIGIT_W, HEAD_BOX_H - 6)
        c.rect(0, 0, BARS_DIGIT_W, HEAD_BOX_H - 6, SCREEN)
        if d < 10:
            a.draw_text_centred(c, BARS_DIGIT_W // 2, (HEAD_BOX_H - 6 - 14) // 2, str(d), 2, a.WHITE)
        frames.append(c)
    return frames


def bpm_box_frames():
    frames = []
    for i, col in enumerate(BPM_COLS):
        c = a.Canvas(BPM_BOX[1], HEAD_BOX_H)
        c.rect(0, 0, BPM_BOX[1], HEAD_BOX_H, col)
        c.rect(3, 3, BPM_BOX[1] - 6, HEAD_BOX_H - 6, SCREEN)
        a.draw_text(c, BPM_CHAR_X - BPM_BOX[0] + 6 * BPM_CHAR_W + 8, (HEAD_BOX_H - 14) // 2, "BPM", 2, BEAT_COL if i else col)
        frames.append(c)
    return frames


def bars_box_frames():
    """2.7.1: "BARS" with the same frames ("Bars Look"); unknown = the violet frame it always had."""
    frames = []
    for i, col in enumerate(BPM_COLS):
        c = a.Canvas(BARS_BOX[1], HEAD_BOX_H)
        c.rect(0, 0, BARS_BOX[1], HEAD_BOX_H, col if i else a.LBLUE)
        c.rect(3, 3, BARS_BOX[1] - 6, HEAD_BOX_H - 6, SCREEN)
        a.draw_text(c, BARS_DIGIT_X[-1] + BARS_DIGIT_W + 8 - BARS_BOX[0], (HEAD_BOX_H - 14) // 2, "BARS", 2, BEAT_COL)
        frames.append(c)
    return frames


def bpm_char_frames():
    frames = []
    for ch in BPM_GLYPHS:
        c = a.Canvas(BPM_CHAR_W, 20)
        c.rect(0, 0, BPM_CHAR_W, 20, SCREEN)
        if ch != " ":
            a.draw_text(c, 1, 3, ch, 2, BPM_COLS[0] if ch == "-" else a.WHITE)
        frames.append(c)
    return frames


# 2.4.9: the file name, two lines of 15 letters, each a film strip on "File Char 1..30" (the plugin
# writes them; MPC text could show an old name). Order as kFileGlyphs in src/WaveChip64.cpp.
FILE_GLYPHS = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.,:()+&'!#/?"
# 2.6.1: every letter twice: as it is, and half a line lower for names of one line (centred in the box).
FILE_LINE, FILE_CH_W, FILE_CH_H = 15, 12, 18
FILE_CELL_H = FILE_CH_H + FILE_CH_H // 2


def file_glyph_frames():
    frames = []
    for down in (0, FILE_CH_H // 2):
        for ch in FILE_GLYPHS:
            assert ch in a.FONT or ch == " ", ch
            c = a.Canvas(FILE_CH_W, FILE_CELL_H)
            if ch != " ":
                a.draw_text(c, 1, 2 + down, ch, 2, FX_COL)
            frames.append(c)
    return frames


def file_name_entries(index, x, y, w, h, tag, param="File Char"):
    """The 30 letters centred in the box x y w h."""
    x0, y0 = x + (w - FILE_LINE * FILE_CH_W) // 2, y + (h - 2 * FILE_CH_H) // 2
    return [_strip("%s %d" % (tag, k + 1), "trk_fileglyph.png", 2 * len(FILE_GLYPHS), index["%s %d" % (param, k + 1)],
                   x0 + k % FILE_LINE * FILE_CH_W, y0 + k // FILE_LINE * FILE_CH_H, FILE_CH_W, FILE_CELL_H)
            for k in range(2 * FILE_LINE)]


def title_arrow(direction):
    c = a.pixel_button(TARROW_W, HEAD_BOX_H, False)
    cx, cy = TARROW_W // 2, HEAD_BOX_H // 2
    for k in range(8):
        x = cx - 4 + k if direction > 0 else cx + 4 - k
        h = 2 * (7 - k) + 1
        c.rect(x, cy - (7 - k), 1, h, a.WHITE)
    return c


def filebox_frames():
    """The field of the file name, one frame per File Msg (its colour = result)."""
    return [field_box(FILE_BOX[1], col) for col in FILE_MSG_COLS]


def arrow_button(direction, on, w=FILE_ARROW_W):
    """2.1.2: visible arrow buttons (the MPC ignored taps on the invisible ones of 2.1.1)."""
    c = a.pixel_button(w, TOOL_H, on)
    cx, cy = w // 2, TOOL_H // 2
    for k in range(9):                            # a filled triangle, 9 px deep
        x = cx - 4 + k if direction > 0 else cx + 4 - k
        h = 2 * (8 - k) + 1
        c.rect(x, cy - (8 - k), 1, h, a.WHITE)
    return c


def vpage_button(k, on):
    """2.2.1: page button of the column (00, 10, 20, 30), lit = the page shown."""
    c = a.pixel_button(VPAGE_W, VPAGE_H, on)
    a.draw_text_centred(c, VPAGE_W // 2, VPAGE_H // 2 - 7, "%X0" % k, 2, a.WHITE)
    return c


def varrow_button(direction, on):
    """2.2.1: arrow up (direction -1) or down (+1) above and below the page column."""
    c = a.pixel_button(VPAGE_W, VARROW_H, on)
    cx, cy = VPAGE_W // 2, VARROW_H // 2
    for k in range(9):                            # a filled triangle, 9 px high
        y = cy - 4 + k if direction > 0 else cy + 4 - k
        w = 2 * (8 - k) + 1
        c.rect(cx - (8 - k), y, w, 1, a.WHITE)
    return c


def tap_area(w, h):
    """Invisible touch area: alpha 1 instead of 0, in case the MPC ignores fully clear pixels."""
    c = a.Canvas(w, h)
    c.px = [[(0, 0, 0, 1)] * w for _ in range(h)]
    return c


def files():
    """(file name, frames) of every image of the page except the background."""
    out = [("trk_note.png", note_frames()), ("trk_wfx.png", wfx_frames()),
           ("trk_hi.png", digit_frames("hi")), ("trk_lo.png", digit_frames("lo")), ("trk_ins.png", ins_frames())]
    out.append(("trk_rowlook.png", row_look_frames()))               # 2.4.7
    out.append(("trk_fileglyph.png", file_glyph_frames()))           # 2.4.9
    out.append(("trk_rownums.png", rownum_column_frames()))
    out += [("trk_tog_%s.png" % p.lower().replace(" ", ""), toggle_frames(p)) for p in TOGGLES]
    for k in range(PAGES):
        out.append(("trk_page%d_on.png" % k, [button(PAGE_W, "%X0" % k, True)]))
        out.append(("trk_page%d_off.png" % k, [button(PAGE_W, "%X0" % k, False)]))
    for act, text in ((1, "==="), (2, "CLR")):
        out.append(("trk_act%d_on.png" % act, [button(SEG_W, text, True)]))
        out.append(("trk_act%d_off.png" % act, [button(SEG_W, text, False)]))
    out.append(("trk_speed.png", readout_frames(SPEED_BOX[1], [str(r) for r in ROWS_PER_BEAT])))
    out.append(("trk_step.png", readout_frames(STEP_BOX[1], [str(s) for s in range(9)])))
    out.append(("trk_filebox.png", filebox_frames()))
    for act, text in ((1, "LOAD"), (2, "SAVE")):
        out.append(("trk_file%d_on.png" % act, [button(FILE_ACT_W, text, True)]))
        out.append(("trk_file%d_off.png" % act, [button(FILE_ACT_W, text, False)]))
    out.append(("trk_filedel.png", [button(FILE_ACT_W, "DEL", False, DEL_COL)]))      # 2.9
    out.append(("trk_filedel_grey.png", [button(FILE_ACT_W, "DEL", False, DEL_GREY)]))
    out.append(("trk_undo.png", [button(SEG_W, "UNDO", False)]))                    # 2.9
    out.append(("trk_undo_grey.png", [button(SEG_W, "UNDO", False, DEL_GREY)]))
    out += [(name, ui_glyph_frames(*spec)) for name, spec in UI_STRIPS.items()]          # 2.10
    out += [("trk_arrowf.png", field_arrow_frames((1,))), ("trk_arrowi.png", field_arrow_frames((2, 3))),
            ("trk_insbox.png", [field_box(CUR_BOX[1], INS_COL)])]
    for step, direction in ((1, -1), (2, 1)):
        out.append(("trk_arrow%d_on.png" % step, [arrow_button(direction, True)]))
        out.append(("trk_arrow%d_off.png" % step, [arrow_button(direction, False)]))
    out.append(("trk_tapcell.png", [tap_area(VOICE_W, ROW_H)]))
    out.append(("trk_tapseg.png", [tap_area(SEG_W, TOOL_H)]))
    out.append(("trk_curins.png", curins_frames()))                  # 2.2.1
    out.append(("trk_tapins.png", [tap_area(INS_TAP[1], ROW_H)]))
    for k in range(PAGES):
        out.append(("trk_vpage%d_on.png" % k, [vpage_button(k, True)]))
        out.append(("trk_vpage%d_off.png" % k, [vpage_button(k, False)]))
    out.append(("trk_vup_off.png", [varrow_button(-1, False)]))
    out.append(("trk_vdown_off.png", [varrow_button(1, False)]))
    for p in HEAD_BOXES:                                              # 2.4
        out.append(("trk_head_%s.png" % p.lower().replace(" ", ""), head_frames(p)))
    out.append(("trk_tarrow1_off.png", [title_arrow(-1)]))            # 2.4.1
    out.append(("trk_tarrow2_off.png", [title_arrow(1)]))
    out.append(("trk_bars_digit.png", bars_digit_frames()))
    out.append(("trk_bpm_box.png", bpm_box_frames()))                 # 2.7
    out.append(("trk_bars_box.png", bars_box_frames()))               # 2.7.1
    out.append(("trk_bpm_char.png", bpm_char_frames()))
    out += digi_files()                                               # 2.8
    out += mixer_files()
    return out


def background(mixer=False):
    """bg_tracker.png: dark screen with the column heads, toolbar labels, captions of the knobs."""
    c = a.Canvas(a.W, a.H, a.BLUE)
    px, py, pw, ph = PANEL
    c.rect(px, py, pw, ph, SCREEN_EDGE)
    c.rect(px + 3, py + 3, pw - 6, ph - 6, SCREEN)
    for x in [v - 8 for v in VOICE_X + [DIGI_X]]:   # thin column lines
        c.rect(x, py + 6, 2, ph - 12, (40, 32, 92))
    a.draw_text(c, ROWNUM_X + 6, HEAD_Y + 6, "ROW", 2, ROWNUM_COL)
    for (text, x, w, _p), col in zip(HEADS, VOICE_COLS + [DIGI_COL]):           # 2.8: a button each
        # 2.9: a raised button in the column's colour, the name, the volume (a strip) and a level bar (a strip)
        b = a.pixel_button(w - 4, HEAD_BTN_H, False)
        for r in ((0, 0, w - 4, 2), (0, HEAD_BTN_H - 2, w - 4, 2), (0, 0, 2, HEAD_BTN_H), (w - 6, 0, 2, HEAD_BTN_H)):
            b.rect(*r, col)
        a.draw_text(b, 10, HEAD_Y - HEAD_BTN_Y, text, 2, col)
        b.rect(10, HEAD_BAR_Y - HEAD_BTN_Y, w - 24, HEAD_BAR_H, (40, 32, 92))
        a.blit(c, b, x + 2, HEAD_BTN_Y)
    labels = [(TOGGLES["Tracker"], "TRACKER"), (TOGGLES["Track Rec"], "REC"), (CUR_BOX[0], "INSTRUMENT"),
              (ACT_X[1], "EDIT"), (SPEED_BOX[0], "R/B"), (STEP_BOX[0], "STEP"),
              (FILE_BOX[0], "PATTERN FILE")]
    c.titles = [(PANEL[0] + PANEL[2] // 2, "TRACKER", 0), (EDIT_TITLE_X, "MIXER" if mixer else "EDIT CELL", 1)]
    # 2.1.2: a shorter tray for the knobs (they sit higher, the toolbar runs below them)
    tx, ty, tw, th = (int(v) for v in COL4_RECT.split())
    a.tray(c, tx, ty, tw, th)
    d = a.decorate(c, [])
    import master_frame
    soft = {tuple(cc) for cc in a.SHADES + [a.BLUE, a.TRAY, a.SHADOW]}
    master_frame.subtle_plates(d, soft, 1.0)
    d = a.draw_titles(d)
    # 2.9: the toolbar fields and the divider, drawn after the plates so their colours stay; then the labels
    for x0, x1, kind in FIELDS:
        fill, hi, lo = FIELD_COLS[kind]
        d.rect(x0, FIELD_Y0, x1 - x0, FIELD_Y1 - FIELD_Y0, (10, 8, 24))
        d.rect(x0 + 2, FIELD_Y0 + 2, x1 - x0 - 4, FIELD_Y1 - FIELD_Y0 - 4, fill)
        d.rect(x0 + 2, FIELD_Y0 + 2, x1 - x0 - 4, 2, hi)
        d.rect(x0 + 2, FIELD_Y1 - 4, x1 - x0 - 4, 2, lo)
    lx0, lx1, ly = DIVIDER
    d.rect(lx0, ly, lx1 - lx0, 1, (10, 8, 24))
    d.rect(lx0, ly + 1, lx1 - lx0, 2, (160, 110, 210))
    d.rect(lx0, ly + 3, lx1 - lx0, 1, (10, 8, 24))
    for x, t in labels:
        a.draw_text(d, x + 2, TOOL_LABEL_Y + 1, t, 2, a.CYAN, a.SHADOW)
    # 2.4.1: the box of the bar count in the title bar ("nnn BARS"; the digits are strips)
    bx, bw = BARS_BOX
    d.rect(bx, HEAD_BOX_Y, bw, HEAD_BOX_H, a.LBLUE)
    d.rect(bx + 3, HEAD_BOX_Y + 3, bw - 6, HEAD_BOX_H - 6, SCREEN)
    a.draw_text(d, BARS_DIGIT_X[-1] + BARS_DIGIT_W + 8, HEAD_BOX_Y + (HEAD_BOX_H - 14) // 2, "BARS", 2, BEAT_COL)
    for slot, name, kind in a.page_controls()["TRACKER"]:
        if slot % 4 != 0:                   # 2.9: the editing knobs are Q-Link column 1
            continue
        if mixer:
            name = HEADS[slot // 4][0]
        bx, by, bw, bh = a.CAPTION_BOX[kind]
        cap = None
        for cx, cy in ((3, 3), (2, 3), (2, 2), (1, 2)):
            cap = a.graffiti_caption(name, cx, cy)
            if cap.w <= bw + 6:
                break
        y = KNOB_Y[slot // 4] + by + (bh - cap.h) // 2
        a.blit(d, cap, KNOB_X + bx, max(KNOB_Y[slot // 4] + 2, y))
    return d


def _entry(name, typ, data, param, x, y, w, h):
    return {
        "version": 2,
        "componentData": {"version": 1, "name": name, "type": typ, "data": data},
        "handle remapping": {"version": 1, "map": [{"key": "Data", "value": "Parameter %d" % param}]},
        "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Hide",
                   "whenVisible": "Always", "boundsType": "Absolute", "bounds": "%d %d %d %d" % (x, y, w, h)},
    }


def _strip(name, image, frames, param, x, y, w, h):
    return _entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": image,
                                  "numFrames": frames, "handleName": "Data"}, param, x, y, w, h)


def _button(name, on, off, button_id, n, param, x, y, w, h):
    return _entry(name, "Button", {"version": 2, "onImage": on, "offImage": off, "buttonId": button_id,
                                   "numButtonsInGroup": n, "handleName": "Data", "gestureBehaviour": "Instant"},
                  param, x, y, w, h)


def entries(index):
    """TUI entries of the page; index: parameter name -> index (build/params.json)."""
    out = []
    out.append(_strip("Row Numbers", "trk_rownums.png", PAGES * len(ROWS_PER_BEAT), index["Trk Rows"],
                      ROWNUM_X, ROW_Y0, ROWNUM_W, ROW_H * VIEW_ROWS))
    for i in range(VIEW_ROWS):                    # 2.4.7: bar and cursor, behind the cells
        out.append(_strip("Row Look %d" % (i + 1), "trk_rowlook.png", 10, index["Row Look %d" % (i + 1)],
                          PLAY_BAR[0], ROW_Y0 + i * ROW_H, PLAY_BAR[1], ROW_H))
    parts = [("note", "Trk N", "trk_note.png", NUM_NOTES), ("wfx", "Trk W", "trk_wfx.png", NUM_WAVES * NUM_FX),
             ("hi", "Trk H", "trk_hi.png", NUM_DIGITS), ("lo", "Trk L", "trk_lo.png", NUM_DIGITS),
             ("ins", "Trk I", "trk_ins.png", NUM_INS)]
    for r in range(VIEW_ROWS):
        for v in range(VOICES):
            k = r * VOICES + v
            for part, pname, image, n in parts:
                x0, w = SEGS[part]
                out.append(_strip("%s%d" % (pname, k + 1), image, n * VARIANTS, index["%s%d" % (pname, k + 1)],
                                  VOICE_X[v] + x0, ROW_Y0 + r * ROW_H, w, ROW_H))
    dparts = [("note", "Digi N", "trk_note.png", NUM_NOTES), ("num", "Digi I", "trk_dnum.png", NUM_INS),       # 2.8
              ("fx", "Digi F", "trk_dfx.png", NUM_FX), ("hi", "Digi H", "trk_dval.png", NUM_DIGITS),
              ("lo", "Digi L", "trk_dval.png", NUM_DIGITS)]
    for r in range(VIEW_ROWS):
        for part, pname, image, n in dparts:
            x0, w = DIGI_SEGS[part]
            out.append(_strip("%s%d" % (pname, r + 1), image, n, index["%s%d" % (pname, r + 1)],
                              DIGI_X + x0, ROW_Y0 + r * ROW_H, w, ROW_H))
    for k, (_t, x, w, p) in enumerate(HEADS):    # 2.8: volume in the column head
        out.append(_strip(p + " Head", "trk_mix_vol.png", 101, index[p], x + w - VOL_W - 12, HEAD_Y - 1, VOL_W, VOL_H))
        bar = ["trk_headbar.png", "trk_headbar2.png", "trk_headbar3.png", "trk_headbard.png"][k]   # 2.9
        out.append(_strip(p + " Bar", bar, 101, index[p], x + 12, HEAD_BAR_Y, w - 24, HEAD_BAR_H))
        out.append(_strip(p + " Lit", "trk_headlitd.png" if k == 3 else "trk_headlit.png", 2, index["Mixer"],
                          x + 2, HEAD_BTN_Y, w - 4, HEAD_BTN_H))
    # tap areas on top of the pictures: since 2.2.1 FOCUS_TAPS (added by patch_tui.py)
    for p, x in TOGGLES.items():
        slug = p.lower().replace(" ", "")
        if p == "Track Rec":                      # 2.9: one button; "Tap Rec" (TOGGLE_BUTTONS) switches it
            out.append(_strip(p + " Strip", "trk_tog_%s.png" % slug, 16, index[p], x, TOOL_Y, SEG_W, TOOL_H))
            continue
        out.append(_strip(p + " Strip", "trk_tog_%s.png" % slug, 16, index[p], x, TOOL_Y, 2 * SEG_W + 4, TOOL_H))
        for i, step in enumerate((0, 15)):        # 2.5.2: steps 0 = Off, 15 = On
            out.append(_button("%s %d" % (p, i), "trk_tapseg.png", "trk_tapseg.png", step, 16, index[p],
                               x + i * (SEG_W + 4), TOOL_Y, SEG_W, TOOL_H))
    # 2.2.1: the current instrument replaces the page buttons (the page stays on its Q-Link)
    out.append(_strip("Ins Box", "trk_insbox.png", 1, index["List Kind"], CUR_BOX[0], TOOL_Y, CUR_BOX[1], TOOL_H))   # 2.10
    out.append(_strip("Cur Instr", "trk_curins.png", NUM_INS, index["Cur Instr"], *INS_NUM_AT, 36, 21))
    out.append(_strip("Digi Box", "trk_digibox.png", 2, index["Digi Box"], CUR_BOX[0], TOOL_Y, CUR_BOX[1], TOOL_H))   # 2.8
    out.append(_strip("Digi Char 0", "trk_digiglyph.png", len(FILE_GLYPHS), index["Digi Char 0"], *INS_NUM_AT, 18, 21))
    out += ui_letters(index, UI_INS[0], UI_INS[1], "trk_insname.png", INS_NAME_X, TOOL_Y + 7)
    out += ui_letters(index, UI_INS[0] + UI_INS[1], UI_INS[1], "trk_insname.png", INS_NAME_X, TOOL_Y + 27)
    out.append(_strip("Ins Arrow", "trk_arrowi.png", 4, index["List Kind"], CUR_BOX[0] + CUR_BOX[1] - FIELD_ARROW_W, TOOL_Y,
                      FIELD_ARROW_W, TOOL_H))
    for k, y in enumerate(VPAGE_Y):                # ... and stand in a column right of the table
        out.append(_button("Page %d" % k, "trk_vpage%d_on.png" % k, "trk_vpage%d_off.png" % k, k, PAGES,
                           index["Trk Page"], VPAGE_X, y, VPAGE_W, VPAGE_H))
    out.append(_strip("Speed", "trk_speed.png", len(ROWS_PER_BEAT), index["Rows/Beat"],
                      SPEED_BOX[0], TOOL_Y, SPEED_BOX[1], TOOL_H))
    out.append(_strip("Step", "trk_step.png", 9, index["Edit Step"], STEP_BOX[0], TOOL_Y, STEP_BOX[1], TOOL_H))
    # 2.1: pattern files
    fx, fw = FILE_BOX
    out.append(_strip("File Box", "trk_filebox.png", len(FILE_MSG_COLS), index["File Msg"], fx, TOOL_Y, fw, TOOL_H))
    # 2.10: up to 13 letters big, longer names in two small lines
    out += ui_letters(index, UI_BIG[0], UI_BIG[1], "trk_fbig.png", fx + 5, TOOL_Y + 14)
    for line in range(2):
        out += ui_letters(index, UI_SMALL[0] + line * UI_SMALL[1], UI_SMALL[1], "trk_fsmall.png", fx + 8, TOOL_Y + 7 + 20 * line)
    out.append(_strip("File Arrow", "trk_arrowf.png", 4, index["List Kind"], fx + fw - FIELD_ARROW_W, TOOL_Y, FIELD_ARROW_W, TOOL_H))
    # ===, CLR, arrows, LOAD, SAVE: see TOGGLE_BUTTONS (added by patch_tui.py, 2.1.3)
    # 2.4: song mode read-outs in the table head
    counts = {"Pattern": SLOTS, "Song": ORDER_MAX + 1, "Pos Pattern": SLOTS + 1}
    for p, (x, w) in HEAD_BOXES.items():
        out.append(_strip("Head " + p, "trk_head_%s.png" % p.lower().replace(" ", ""), counts[p], index[p],
                          x, HEAD_BOX_Y, w, HEAD_BOX_H))
    out.append(_strip("Bars Box", "trk_bars_box.png", len(BPM_COLS), index["Bars Look"], BARS_BOX[0], HEAD_BOX_Y,
                      BARS_BOX[1], HEAD_BOX_H))                       # 2.7.1, behind the digits
    for k, (dx, pname) in enumerate(zip(BARS_DIGIT_X, ("Bars H", "Bars T", "Bars O"))):   # 2.4.1
        out.append(_strip(pname, "trk_bars_digit.png", 11, index[pname], dx, HEAD_BOX_Y + 3, BARS_DIGIT_W,
                          HEAD_BOX_H - 6))
    out.append(_strip("Bpm Box", "trk_bpm_box.png", len(BPM_COLS), index["Bpm Look"], BPM_BOX[0], HEAD_BOX_Y,
                      BPM_BOX[1], HEAD_BOX_H))                        # 2.7
    for k in range(6):
        out.append(_strip("Bpm Char %d" % (k + 1), "trk_bpm_char.png", len(BPM_GLYPHS), index["Bpm Char %d" % (k + 1)],
                          BPM_CHAR_X + k * BPM_CHAR_W, HEAD_BOX_Y + 9, BPM_CHAR_W, 20))
    return out


# 2.1.3: buttons that flip their own parameter on every press ("Toggle Switch" action); the
# plugin counts every change as one press. (name, image, parameter, x, y, w, h)
TOGGLE_BUTTONS = [
    ("Note Off", "trk_act1_off.png", "Tap NoteOff", ACT_X[1], TOOL_Y, SEG_W, TOOL_H),
    ("Clear", "trk_act2_off.png", "Tap Clear", ACT_X[2], TOOL_Y, SEG_W, TOOL_H),
    ("Rec", "trk_tapseg.png", "Tap Rec", TOGGLES["Track Rec"], TOOL_Y, SEG_W, TOOL_H),          # 2.9
    ("Load", "trk_file1_off.png", "Tap Load", FILE_ACT_X[1], TOOL_Y, FILE_ACT_W, TOOL_H),
    ("Save", "trk_file2_off.png", "Tap Save", FILE_ACT_X[2], TOOL_Y, FILE_ACT_W, TOOL_H),
    # 2.2.1: the pink digits of the 48 cells (on top of the
    # cell taps): a tap puts the current instrument into that cell
    ("Page Up", "trk_vup_off.png", "Tap Page Up", VPAGE_X, VARROW_Y[1], VPAGE_W, VARROW_H),
    ("Page Down", "trk_vdown_off.png", "Tap Page Down", VPAGE_X, VARROW_Y[2], VPAGE_W, VARROW_H),
] + [(name, "trk_tarrow%d_off.png" % (1 if d < 0 else 2), param, x, HEAD_BOX_Y, TARROW_W, HEAD_BOX_H)   # 2.4.1
     for name, d, param, x in TITLE_ARROWS]

# 2.2.1: the cells and their pink digits. A tap flips the cell's own toggle (the plugin moves the
# cursor there; the pink digit also puts the current instrument in) and gives the area the MPC's
# hardware focus, bound to "Cell Instr": the data wheel then turns the instrument of that cell.
# (name, image, toggle parameter, x, y, w, h); the pink digits come last, so they lie on top.
FOCUS_TAPS = [("Cell %d" % (r * VOICES + v + 1), "trk_tapcell.png", "Tap C%d" % (r * VOICES + v + 1),
               VOICE_X[v], ROW_Y0 + r * ROW_H, VOICE_W, ROW_H)
              for r in range(VIEW_ROWS) for v in range(VOICES)] + \
             [("Ins Tap %d" % (r * VOICES + v + 1), "trk_tapins.png", "Tap I%d" % (r * VOICES + v + 1),
               VOICE_X[v] + INS_TAP[0], ROW_Y0 + r * ROW_H, INS_TAP[1], ROW_H)
              for r in range(VIEW_ROWS) for v in range(VOICES)] + \
             [("Digi Cell %d" % (r + 1), "trk_tapdigi.png", "Tap D%d" % (r + 1),
               DIGI_X, ROW_Y0 + r * ROW_H, DIGI_W, ROW_H) for r in range(VIEW_ROWS)] + \
             [("Digi Num %d" % (r + 1), "trk_tapdnum.png", "Tap DI%d" % (r + 1),
               DIGI_X + DIGI_NUM_TAP[0], ROW_Y0 + r * ROW_H, DIGI_NUM_TAP[1], ROW_H) for r in range(VIEW_ROWS)]
FOCUS_PARAM = "Cell Instr"
# 2.8: the column heads flip "Mixer", bank the Q-Links to the volumes and give the data wheel the volume
# of the tapped column: FOCUS_TAPS fields, then the wheel's parameter and the Q-Link column's
HEAD_TAPS = [("Head " + text, "trk_tapheadd.png" if text == "DIGI" else "trk_taphead.png", "Mixer", x, HEAD_TAP_Y, w, HEAD_TAP_H,
              p, "Vol Voice 1") for text, x, w, p in HEADS]


def mixer_pictures(index):
    """Tray and title over the editing knobs, shown while "Mixer" is On (patch_tui.py puts the knobs on top)."""
    tx, ty, tw, th = (int(v) for v in COL4_RECT.split())
    return [_strip("Mixer Tray", "trk_mix_tray.png", 1, index["Mixer"], tx, ty, tw, th),
            _strip("Mixer Title", "trk_mix_title.png", 1, index["Mixer"], *MIX_TITLE)]

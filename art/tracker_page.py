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
VOICE_X, VOICE_W = [84, 364, 644], 260
# x offset in the voice, width (2.2: the instrument digit between note and waveform)
SEGS = {"note": (0, 66), "ins": (66, 30), "wfx": (96, 94), "hi": (190, 34), "lo": (224, 36)}
INS_COL = (255, 127, 232)
INS_CHARS = ".123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"     # 2.5: 35 instruments (src/instrument.h insChar)
NUM_INS = len(INS_CHARS)
ROW_Y0, ROW_H = 74, 28
HEAD_Y = 50
PANEL = (12, 42, 904, 490)                       # x, y, w, h of the dark "screen" behind the table
# 2.1.2: the four editing knobs sit higher (KNOB_Y), so the toolbar runs across the whole page
KNOB_Y = [53, 173, 293, 413]                      # centred between the title bar and the toolbar
KNOB_X = 975                                      # 8 px left of the grid, so the tray stays clear of the page frame
COL4_RECT = "970 48 288 477"                      # Q-Link area and tray of the knobs, 5 px around
TOOL_LABEL_Y, TOOL_Y, TOOL_H = 538, 556, 48       # 2.3: 48 px high (SDK 1.2 touch minimum; was 40)
SEG_W = 60
TOGGLES = {"Tracker": 16, "Track Rec": 152}      # x of the OFF button; ON follows at +SEG_W+4
PAGE_X, PAGE_W = [288, 344, 400, 456], 52        # 2.0-2.2: page buttons (since 2.2.1 page = Q-Link only)
# 2.2.1: the current instrument in their place: arrows and a box ("--", 01..0F)
CUR_ARROW_X = {1: 288, 2: 456}
CUR_BOX = (344, 108)
INS_TAP = (58, 44)                                # x offset in the voice, width: tap area of the pink digit
# 2.2.1: the page buttons stand in a column between the table and the knobs, with arrows above
# (previous page) and below (next page)
VPAGE_X, VPAGE_W, VPAGE_H = 920, 48, 52             # 2.3: 48 wide (was 46)
VPAGE_Y = [129, 216, 303, 390]                    # even gaps of 35 px between the arrows
VARROW_Y, VARROW_H = {1: 50, 2: 478}, 44          # 1 = up (previous page), 2 = down (next page)
ACT_X = {1: 520, 2: 584}                          # Trk Action 1 = note off "===", 2 = clear "CLR"
SPEED_BOX = (656, 64)
STEP_BOX = (732, 56)
# 2.1: pattern files - name of the selected file (MPC text, a Value label on "Pat File") in a box
# whose frame shows the result (File Msg), arrows (File Step 1 / 2, 2.1.1), LOAD and SAVE
# (File Action 1 / 2)
FILE_ARROW_X, FILE_ARROW_W = {1: 800, 2: 1060}, 52
FILE_BOX = (856, 200)
FILE_ACT_X, FILE_ACT_W = {1: 1120, 2: 1186}, 60
FILE_MSG_COLS = [(90, 80, 170), (250, 225, 90), (110, 230, 110), (95, 247, 255), (255, 90, 90), (255, 90, 90)]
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
SLOTS, ORDER_MAX = 64, 64                         # src/tracker.h kSlots, kOrderMax
TABLE_RECT = "10 64 904 468"                     # Q-Link highlight areas (patch_tui.py), 10 px around
TOOLBAR_RECT = "10 550 784 60"                    # column 1: Tracker, Track Rec, Rows/Beat, Trk Page
FILE_RECT = "794 550 458 60"                      # column 3: Pat File
# 2.1.1: touching these areas selects the Q-Link column (the MPC only does that for controls that
# carry a "Q-Link" action): name, x y w h, parameter whose column it selects
QLINK_ZONES = [("Zone Tools", TOOLBAR_RECT, "Tracker"), ("Zone Table", TABLE_RECT, "Edit Row"),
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
TEXT_Y = 4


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


PLAY_BAR = (VOICE_X[0], VOICE_X[2] + VOICE_W - VOICE_X[0])   # x, width


def row_look_frames():
    """8 frames: cursor (0 none, 1..3 voice) + 4 x playing."""
    frames = []
    for look in range(8):
        c = a.Canvas(PLAY_BAR[1], ROW_H)
        if look & 4:
            c.rect(0, 1, PLAY_BAR[1], ROW_H - 2, PLAY_BG)
            c.rect(0, 1, PLAY_BAR[1], 2, PLAY_EDGE)
            c.rect(0, ROW_H - 3, PLAY_BAR[1], 2, PLAY_EDGE)
        if look & 3:
            x = VOICE_X[(look & 3) - 1] - PLAY_BAR[0]
            c.rect(x, 0, VOICE_W, ROW_H, a.WHITE)
            c.rect(x + 2, 2, VOICE_W - 4, ROW_H - 4, PLAY_BG if look & 4 else CURSOR_BG)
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
            _txt(c, 9, note_text(n), col)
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
                _txt(c, 4 + 4 * 6 * SCALE, "." if fx == 0 else str(fx), (DIM_ON if lit else DIM) if fx == 0 else FX_COL)
                frames.append(c)
    return frames


def ins_frames():
    """2.2: the cell's instrument, 36 values (0 = '.')."""
    frames = []
    for variant in range(VARIANTS):
        lit = variant != 0
        for i in range(NUM_INS):
            c = _cell("ins", variant)
            _txt(c, 8, INS_CHARS[i], (DIM_ON if lit else DIM) if i == 0 else INS_COL)
            frames.append(c)
    return frames


def digit_frames(part):
    frames = []
    x = 17 if part == "hi" else 1
    for variant in range(VARIANTS):
        lit = variant != 0
        for d in range(NUM_DIGITS):
            c = _cell(part, variant)
            _txt(c, x, "." if d == 16 else HEX[d], (DIM_ON if lit else DIM) if d == 16 else VAL_COL)
            frames.append(c)
    return frames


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


def toggle_frames(param):
    """16 detent steps of Tracker / Track Rec (step k: OFF lit when k is even)."""
    frames = []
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


def curins_frames():
    """2.2.1: the current instrument, 36 frames: "--" (none), 1..Z, in the pink of the column."""
    frames = []
    w = CUR_BOX[1]
    for i in range(NUM_INS):
        c = a.Canvas(w, TOOL_H)
        c.rect(0, 0, w, TOOL_H, INS_COL if i else a.LBLUE)
        c.rect(3, 3, w - 6, TOOL_H - 6, SCREEN)
        a.draw_text_centred(c, w // 2, (TOOL_H - 7 * SCALE) // 2, INS_CHARS[i] if i else "--", SCALE,
                            INS_COL if i else DIM_ON)
        frames.append(c)
    return frames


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
    """Box behind the file name, one frame per File Msg (frame colour = result)."""
    frames = []
    w = FILE_BOX[1]
    for col in FILE_MSG_COLS:
        c = a.Canvas(w, TOOL_H)
        c.rect(0, 0, w, TOOL_H, col)
        c.rect(3, 3, w - 6, TOOL_H - 6, SCREEN)
        frames.append(c)
    return frames


def arrow_button(direction, on):
    """2.1.2: visible arrow buttons (the MPC ignored taps on the invisible ones of 2.1.1)."""
    c = a.pixel_button(FILE_ARROW_W, TOOL_H, on)
    cx, cy = FILE_ARROW_W // 2, TOOL_H // 2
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
    return out


def background():
    """bg_tracker.png: dark screen with the column heads, toolbar labels, captions of the knobs."""
    c = a.Canvas(a.W, a.H, a.BLUE)
    px, py, pw, ph = PANEL
    c.rect(px, py, pw, ph, SCREEN_EDGE)
    c.rect(px + 3, py + 3, pw - 6, ph - 6, SCREEN)
    for x in (VOICE_X[0] - 8, VOICE_X[1] - 10, VOICE_X[2] - 10):   # thin column lines
        c.rect(x, py + 6, 2, ph - 12, (40, 32, 92))
    a.draw_text(c, ROWNUM_X + 6, HEAD_Y, "ROW", 2, ROWNUM_COL)
    for v in range(VOICES):
        a.draw_text_centred(c, VOICE_X[v] + VOICE_W // 2, HEAD_Y, "VOICE %d" % (v + 1), 2, VOICE_COLS[v])
    labels = [(TOGGLES["Tracker"], "TRACKER"), (TOGGLES["Track Rec"], "REC"), (CUR_ARROW_X[1], "INSTRUMENT"),
              (ACT_X[1], "EDIT"), (SPEED_BOX[0], "R/B"), (STEP_BOX[0], "STEP"),
              (FILE_ARROW_X[1], "PATTERN FILE")]
    for x, t in labels:
        a.draw_text(c, x + 2, TOOL_LABEL_Y, t, 2, a.CYAN, a.SHADOW)
    c.titles = [(PANEL[0] + PANEL[2] // 2, "TRACKER", 0), (KNOB_X + a.SLOT_W // 2, "EDIT CELL", 1)]
    # 2.1.2: a shorter tray for the knobs (they sit higher, the toolbar runs below them)
    tx, ty, tw, th = (int(v) for v in COL4_RECT.split())
    a.tray(c, tx, ty, tw, th)
    d = a.decorate(c, [])
    import master_frame
    soft = {tuple(cc) for cc in a.SHADES + [a.BLUE, a.TRAY, a.SHADOW]}
    master_frame.subtle_plates(d, soft, 1.0)
    d = a.draw_titles(d)
    # 2.4.1: the box of the bar count in the title bar ("nnn BARS"; the digits are strips)
    bx, bw = BARS_BOX
    d.rect(bx, HEAD_BOX_Y, bw, HEAD_BOX_H, a.LBLUE)
    d.rect(bx + 3, HEAD_BOX_Y + 3, bw - 6, HEAD_BOX_H - 6, SCREEN)
    a.draw_text(d, BARS_DIGIT_X[-1] + BARS_DIGIT_W + 8, HEAD_BOX_Y + (HEAD_BOX_H - 14) // 2, "BARS", 2, BEAT_COL)
    for slot, name, kind in a.page_controls()["TRACKER"]:
        if slot % 4 != 3:
            continue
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
        out.append(_strip("Row Look %d" % (i + 1), "trk_rowlook.png", 8, index["Row Look %d" % (i + 1)],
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
    # tap areas on top of the pictures: since 2.2.1 FOCUS_TAPS (added by patch_tui.py)
    for p, x in TOGGLES.items():
        slug = p.lower().replace(" ", "")
        out.append(_strip(p + " Strip", "trk_tog_%s.png" % slug, 16, index[p], x, TOOL_Y, 2 * SEG_W + 4, TOOL_H))
        for i, step in enumerate((0, 15)):        # 2.5.2: steps 0 = Off, 15 = On
            out.append(_button("%s %d" % (p, i), "trk_tapseg.png", "trk_tapseg.png", step, 16, index[p],
                               x + i * (SEG_W + 4), TOOL_Y, SEG_W, TOOL_H))
    # 2.2.1: the current instrument replaces the page buttons (the page stays on its Q-Link)
    out.append(_strip("Cur Instr", "trk_curins.png", NUM_INS, index["Cur Instr"], CUR_BOX[0], TOOL_Y, CUR_BOX[1], TOOL_H))
    for k, y in enumerate(VPAGE_Y):                # ... and stand in a column right of the table
        out.append(_button("Page %d" % k, "trk_vpage%d_on.png" % k, "trk_vpage%d_off.png" % k, k, PAGES,
                           index["Trk Page"], VPAGE_X, y, VPAGE_W, VPAGE_H))
    out.append(_strip("Speed", "trk_speed.png", len(ROWS_PER_BEAT), index["Rows/Beat"],
                      SPEED_BOX[0], TOOL_Y, SPEED_BOX[1], TOOL_H))
    out.append(_strip("Step", "trk_step.png", 9, index["Edit Step"], STEP_BOX[0], TOOL_Y, STEP_BOX[1], TOOL_H))
    # 2.1: pattern files
    fx, fw = FILE_BOX
    out.append(_strip("File Box", "trk_filebox.png", len(FILE_MSG_COLS), index["File Msg"], fx, TOOL_Y, fw, TOOL_H))
    out += file_name_entries(index, fx, TOOL_Y, fw, TOOL_H, "File Letter")   # 2.4.9 (was MPC text)
    # ===, CLR, arrows, LOAD, SAVE: see TOGGLE_BUTTONS (added by patch_tui.py, 2.1.3)
    # 2.4: song mode read-outs in the table head
    counts = {"Pattern": SLOTS, "Song": ORDER_MAX + 1, "Pos Pattern": SLOTS + 1}
    for p, (x, w) in HEAD_BOXES.items():
        out.append(_strip("Head " + p, "trk_head_%s.png" % p.lower().replace(" ", ""), counts[p], index[p],
                          x, HEAD_BOX_Y, w, HEAD_BOX_H))
    for k, (dx, pname) in enumerate(zip(BARS_DIGIT_X, ("Bars H", "Bars T", "Bars O"))):   # 2.4.1
        out.append(_strip(pname, "trk_bars_digit.png", 11, index[pname], dx, HEAD_BOX_Y + 3, BARS_DIGIT_W,
                          HEAD_BOX_H - 6))
    return out


# 2.1.3: buttons that flip their own parameter on every press ("Toggle Switch" action); the
# plugin counts every change as one press. (name, image, parameter, x, y, w, h)
TOGGLE_BUTTONS = [
    ("Note Off", "trk_act1_off.png", "Tap NoteOff", ACT_X[1], TOOL_Y, SEG_W, TOOL_H),
    ("Clear", "trk_act2_off.png", "Tap Clear", ACT_X[2], TOOL_Y, SEG_W, TOOL_H),
    ("Prev File", "trk_arrow1_off.png", "Tap Prev", FILE_ARROW_X[1], TOOL_Y, FILE_ARROW_W, TOOL_H),
    ("Next File", "trk_arrow2_off.png", "Tap Next", FILE_ARROW_X[2], TOOL_Y, FILE_ARROW_W, TOOL_H),
    ("Load", "trk_file1_off.png", "Tap Load", FILE_ACT_X[1], TOOL_Y, FILE_ACT_W, TOOL_H),
    ("Save", "trk_file2_off.png", "Tap Save", FILE_ACT_X[2], TOOL_Y, FILE_ACT_W, TOOL_H),
    # 2.2.1: current instrument back / forward, and the pink digits of the 48 cells (on top of the
    # cell taps): a tap puts the current instrument into that cell
    ("Cur Prev", "trk_arrow1_off.png", "Tap Cur Prev", CUR_ARROW_X[1], TOOL_Y, FILE_ARROW_W, TOOL_H),
    ("Cur Next", "trk_arrow2_off.png", "Tap Cur Next", CUR_ARROW_X[2], TOOL_Y, FILE_ARROW_W, TOOL_H),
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
              for r in range(VIEW_ROWS) for v in range(VOICES)]
FOCUS_PARAM = "Cell Instr"

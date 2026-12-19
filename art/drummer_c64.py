"""WaveChip64 1.9.1: the animated drummer on the DRUMS page, drawn as a C64 multicolour sprite.

Wide pixels of 10 x 5 screen px with black outlines. A punk drummer with messy red hair (dark roots)
sits behind a kit with floor tom, bass drum, snare, crash (left) and hi-hat (right).

Layers (all DRUMMER_W x DRUMMER_H, transparent outside the drawing), bottom to top:
  back   painted into the page: cymbal and snare stands
  body   (Drummer Body, 10): 0 rest, 1-3 kick (head nods, hair stretches), 4-6 sway (hair flicks
         right/left/right, played with every hand hit), 7-9 yeah (head down, hair flies)
  arm L  (Drummer L, 10): 0 rest, 1-3 floor tom, 4-6 crash, 7-9 yeah; with the crash cymbal
  arm R  (Drummer R, 10): 0 rest, 1-3 snare, 4-6 hi-hat, 7-9 yeah; with the hi-hat
  front  (Drummer Hits, 8): floor tom, bass drum, snare; flashes 1 kick + 2 snare + 4 tom
The plugin switches the frames (triggerDrummer / drummerTick in WaveChip64.cpp).
make_pixel_art.py imports this module lazily (it needs make_pixel_art's Canvas and palette)."""
import math

import make_pixel_art as a
from make_pixel_art import Canvas, BLACK, WHITE, RED, LRED, YELLOW, GREY, LGREY, DGREY

CW, CH = 10, 5                       # one sprite pixel in screen px
FW, FH = a.DRUMMER_W, a.DRUMMER_H
OX = 4
COLS, ROWS = 28, FH // CH
SKIN, TOP, STICK, CYM = LRED, a.GREEN, (230, 230, 140), YELLOW
HOT_ORANGE = (255, 150, 30)
K = 1.2                              # scale of the original layout, anchored at the bottom centre


def T(x, y):
    return 139 + (x - 136) * K, 540 - (540 - y) * K


def cell_xy(col, row):
    return OX + col * CW + CW / 2, row * CH + CH / 2


class Layer:
    def __init__(self):
        self.cells = {}

    def obj(self, cells, outline="all"):
        """Add an object with a black outline (over everything, or only into empty cells)."""
        ring = {(c + dc, r + dr) for (c, r) in cells for dc in (-1, 0, 1) for dr in (-1, 0, 1)} - set(cells)
        for n in ring:
            if outline == "all" or n not in self.cells:
                self.cells[n] = BLACK
        self.cells.update(cells)

    def canvas(self):
        cv = Canvas(FW, FH)
        for (c, r), col in self.cells.items():
            cv.rect(OX + c * CW, r * CH, CW, CH, col)
        return cv


def near(segs, r):
    out = set()
    for row in range(ROWS):
        for col in range(COLS):
            x, y = cell_xy(col, row)
            for p, q in segs:
                dx, dy = q[0] - p[0], q[1] - p[1]
                L2 = dx * dx + dy * dy or 1
                t = max(0.0, min(1.0, ((x - p[0]) * dx + (y - p[1]) * dy) / L2))
                if math.hypot(x - (p[0] + t * dx), y - (p[1] + t * dy)) <= r:
                    out.add((col, row))
                    break
    return out


def ellipse(cx, cy, rx, ry):
    return {(c, r) for r in range(ROWS) for c in range(COLS)
            if ((cell_xy(c, r)[0] - cx) / rx) ** 2 + ((cell_xy(c, r)[1] - cy) / ry) ** 2 <= 1}


def box(x0, x1, y0, y1):
    return {(c, r) for c in range(COLS) for r in range(ROWS)
            if x0 <= cell_xy(c, r)[0] <= x1 and y0 <= cell_xy(c, r)[1] <= y1}


def burst(layer, x, y, r0, r1):
    for k in range(8):
        ang = math.radians(k * 45 + 22)
        for r in range(int(r0), int(r1), 3):
            col = int((x + math.cos(ang) * r - OX) // CW)
            row = int((y + math.sin(ang) * r) // CH)
            layer.cells[(col, row)] = WHITE if r > r1 - 8 else YELLOW


# ---- kit --------------------------------------------------------------------------------------------------
SEAT_DROP = 30                       # px: the drummer sits low behind the kit
CRASH_DROP = 45                      # px: crash cymbal lower still (the crash arm poses follow)
HAT = (212, 272, T(0, 312)[1] + SEAT_DROP)                         # x0, x1, y
CRASH = (T(0, 0)[0], T(86, 0)[0], T(0, 226)[1] + SEAT_DROP + CRASH_DROP)
HAT_X, CRASH_X = (HAT[0] + HAT[1]) / 2, (CRASH[0] + CRASH[1]) / 2
FLOOR = (14, 104, 318, 476, 12)      # floor tom (left arm): x0, x1, head y, bottom y, head half-height
SNR = (188, 264, 352, 384, 8)        # snare (right arm)
BASS = (150, 452, 70)                # bass drum front head: centre x, y, radius


def stand(L, x, y0, y1=545, spread=30):
    """Chrome rod with a tripod foot."""
    cells = {c: LGREY for c in box(x - 4, x + 4, y0, y1 - 40)}
    cells.update({c: GREY for c in near([((x, y1 - 44), (x - spread, y1)), ((x, y1 - 44), (x + spread, y1)),
                                         ((x, y1 - 44), (x, y1))], 4)})
    L.obj(cells)


def cymbal(L, x0, x1, y, tilt=0, gap=None):
    """Brass plate seen from the side: light top, darker rim, small bell; tilt in px at the ends.
    gap: draw a second (lower) plate, hi-hat style, that many rows below."""
    plate = {}
    xm = (x0 + x1) / 2
    for c in range(COLS):
        cx = cell_xy(c, 0)[0]
        if x0 <= cx <= x1:
            t = (cx - xm) / ((x1 - x0) / 2)
            row = int((y + t * tilt) // CH)
            plate[(c, row)] = CYM if abs(t) < 0.85 else HOT_ORANGE
            plate[(c, row + 1)] = HOT_ORANGE
            if abs(cx - xm) < CW:
                plate[(c, row - 1)] = CYM
            if gap is not None:
                plate[(c, row + 2 + gap)] = CYM if abs(t) < 0.85 else HOT_ORANGE
                plate[(c, row + 3 + gap)] = HOT_ORANGE
    L.obj(plate)


def cylinder(L, geom, shell, light, head, dark=BLACK):
    """Drum shell seen slightly from above: oval head on top, shaded shell, black hoops."""
    x0, x1, yt, yb, hh = geom
    xm, rx = (x0 + x1) / 2, (x1 - x0) / 2
    cells = {}
    for c in box(x0, x1, yt - hh, yb + hh):
        x, y = cell_xy(*c)
        e = math.sqrt(max(0.0, 1 - ((x - xm) / rx) ** 2))
        top_edge, mid_edge, bot_edge = yt - hh * e, yt + hh * e, yb + hh * e
        if y < top_edge or y > bot_edge:
            continue
        if y <= mid_edge - 3:
            cells[c] = head
        elif y <= mid_edge + 3 or y >= bot_edge - 4:
            cells[c] = dark
        else:
            u = (x - x0) / (x1 - x0)
            cells[c] = light if 0.12 < u < 0.3 else (dark if u > 0.88 else shell)
    L.obj(cells)


def layer_back():
    L = Layer()
    stand(L, HAT_X, HAT[2], spread=22)
    stand(L, CRASH_X + 10, CRASH[2], spread=26)
    stand(L, 226, 384, spread=24)                      # snare stand
    return L


def layer_front(kick, snare, tom):
    L = Layer()
    for x in (FLOOR[0] + 10, FLOOR[1] - 10):           # floor tom legs
        L.obj({c: LGREY for c in box(x - 3, x + 3, 470, 545)})
    cylinder(L, FLOOR, RED, LRED, WHITE if tom else LGREY)
    cx, cy, r = BASS
    shell = ellipse(cx - 18, cy, r, r)                 # the shell seen from the side
    hoop, head = ellipse(cx, cy, r, r), ellipse(cx, cy, r - 10, r - 10)
    shade = head - ellipse(cx - 6, cy - 6, r - 14, r - 14)
    cells = {c: (LRED if cell_xy(*c)[0] < cx - r - 4 else RED) for c in shell}
    cells.update({c: RED for c in hoop})
    cells.update({c: (YELLOW if kick else (LGREY if c in shade else WHITE)) for c in head})
    L.obj(cells)
    for x in (cx - 40, cx + 40):                       # spurs
        L.obj({c: LGREY for c in near([((x, cy + r - 8), (x + (x - cx) * 0.4, 545))], 3)})
    cylinder(L, SNR, GREY, WHITE, WHITE if snare else LGREY)
    if snare:
        burst(L, (SNR[0] + SNR[1]) / 2, SNR[2], 10, 40)
    if tom:
        burst(L, (FLOOR[0] + FLOOR[1]) / 2, FLOOR[2], 10, 40)
    if kick:
        burst(L, cx, cy, r + 6, r + 30)
    return L


# ---- the drummer -----------------------------------------------------------------------------------------
FACE = [
    "...KSSSSSSSK...",
    "..KSSSSSSSSSK..",
    "..KSKKSSSKKSK..",
    "..KSKWSSSWKSK..",
    "..KSSSSSSSSSK..",
    ".EKSSSSSSSSSKE.",
    ".EKSSS{M}SSSKE.",
    "...KSSSSSSSK...",
    "....KKSSSKK....",
    ".....KSSSK.....",
]
TORSO = [
    ".KSSSSSSSSSSSK.",
    ".KSTTSSSSSTTSK.",
    ".KSTTTTTTTTTSK.",
    ".KSTTTTTTTTTSK.",
    "..KTTKTTTTTTK..",
    "..KTTTTTTKTTK..",
    "..KTTTTTTTTTK..",
    "..KTTKTTTTTTK..",
    "..KTTTTTTTTTK..",
    "..KWKWKWKWKWK..",
    ".KPKPKPKPKPKPK.",
    ".KPPPPPPPPPPPK.",
    ".KPKPKPKPKPKPK.",
    ".KJJJJJJJJJJJK.",
    ".KJJJJJSJJJJJK.",
    ".KJJJJJJJJJJJK.",
    ".KJJJJJJJJJJJK.",
    ".KJJSJJJJJJJJK.",
] + [".KJJJJJJJJJJJK."] * 8
PAL = {"K": BLACK, "S": SKIN, "W": WHITE, "T": TOP, "E": YELLOW, "P": RED, "R": RED, "J": DGREY}
MOUTHS = {"rest": "RRR", "open": "RKR"}
BODY_COL = 6
TORSO_ROW = int((T(0, 304)[1] + SEAT_DROP) // CH)
FACE_ROW = TORSO_ROW - 10
HAIR_MAIN, HAIR_DARK, HAIR_ROOT = (214, 52, 60), (136, 30, 40), (34, 22, 26)
HAIR_SKULL = 6                       # index of the hair row level with the top of the face
HAIR_ROWS = [                        # 17 columns, starting one column left of the face template
    "........H...H....",
    ".....H..HH.HH..H.",
    ".......H...HH..H.",
    "......HH.HHHH.HH.",
    "....H.HHHHhHHHH..",
    "...HHHHHhHHHhHHHH",
    "..HHHHHhHHHHHHHh.",
    "..HhHH.H.HHhHHH..",
    "..Hh......H.HH...",
    "..H..............",
]
BODY_FRAMES = ["rest", "k_dn", "k_hit", "k_up", "sw_a", "sw_b", "sw_c", "b1", "b2", "b3"]
BODY_STATES = {                      # head drop (rows), hair lean, hair lift, mouth open
    "rest": (0, 0, 1.0, False), "k_dn": (1, 0, 0.8, True), "k_hit": (2, 0, 1.4, True), "k_up": (1, 0, 1.15, True),
    "sw_a": (0, 1, 1.05, True), "sw_b": (0, -1, 1.2, True), "sw_c": (0, 1, 1.0, False),
    "b1": (2, 0, 1.5, True), "b2": (1, -1, 1.3, True), "b3": (2, 1, 1.5, True),
}


def rows_to_cells(rows, col0, row0, mouth=None):
    out = {}
    for r, line in enumerate(rows):
        if mouth:
            line = line.replace("{M}", mouth)
        for k, ch in enumerate(line):
            if ch != ".":
                out[(col0 + k, row0 + r)] = PAL[ch]
    return out


def layer_body(state):
    drop, lean, lift, open_ = BODY_STATES[state]
    L = Layer()
    L.cells.update(rows_to_cells(TORSO, BODY_COL, TORSO_ROW))
    L.cells.update(rows_to_cells(FACE, BODY_COL, FACE_ROW + drop, MOUTHS["open" if open_ else "rest"]))
    top = FACE_ROW + drop
    # messy short hair swept up and to the right, red with darker strands and dark roots; on hits the
    # upper rows flick sideways (lean) and the tips stretch up (lift)
    hair = {}
    stretch = 1 if lift >= 1.25 else 0
    for r, line in enumerate(HAIR_ROWS):
        dr = r - HAIR_SKULL
        dx = lean if dr <= -3 else 0
        for k, ch in enumerate(line):
            if ch == ".":
                continue
            colour = HAIR_MAIN if ch == "H" else HAIR_DARK
            if (dr == 0 and k % 2 == 0) or (dr == -1 and k % 3 == 1) or (dr == 1 and ch == "h"):
                colour = HAIR_ROOT
            row = top + dr - (stretch if dr <= -3 else 0)
            hair[(BODY_COL - 1 + k + dx, row)] = colour
            if stretch and dr == -3:
                hair[(BODY_COL - 1 + k + dx, row + 1)] = colour
    L.obj(hair, outline="empty")
    return L


# ---- arms: (elbow, hand, stick tip) in the original layout, mapped with T ---------------------------------
SH_L = (OX + (BODY_COL + 3) * CW + 5, TORSO_ROW * CH + 8)
SH_R = (OX + (BODY_COL + 11) * CW + 5, TORSO_ROW * CH + 8)
RIGHT = {
    "rest": ((196, 296), (184, 322), (212, 290)),
    "sn_up": ((200, 290), (212, 294), (238, 266)), "sn_hit": ((200, 302), (198, 322), (210, 332)),
    "sn_bnc": ((200, 294), (206, 306), (232, 296)),
    "hh_up": ((200, 280), (222, 246), (248, 238)), "hh_hit": ((200, 288), (220, 262), (244, 272)),
    "hh_bnc": ((200, 284), (222, 254), (248, 254)),
    "y1": ((184, 220), (188, 176), (206, 136)), "y2": ((188, 220), (202, 178), (232, 150)),
    "y3": ((180, 220), (176, 172), (182, 130)),
}
LEFT = {
    "rest": ((76, 296), (88, 322), (60, 290)),
    "tm_up": ((70, 282), (70, 250), (88, 222)), "tm_hit": ((68, 294), (76, 286), (94, 300)),
    "tm_bnc": ((70, 288), (74, 266), (94, 256)),
    "cr_up": ((86, 222), (68, 184), (42, 160)), "cr_hit": ((82, 232), (58, 204), (36, 190)),
    "cr_bnc": ((84, 228), (62, 196), (38, 174)),
}
for _k in ("y1", "y2", "y3"):
    LEFT[_k] = tuple((272 - x, y) for x, y in RIGHT[_k])
for _D in (LEFT, RIGHT):
    for _k in list(_D):
        _extra = CRASH_DROP if _k.startswith("cr") else 0
        _D[_k] = tuple((T(x, y + 48)[0], T(x, y + 48)[1] + SEAT_DROP + _extra) for x, y in _D[_k])
LEFT_FRAMES = ["rest", "tm_up", "tm_hit", "tm_bnc", "cr_up", "cr_hit", "cr_bnc", "y1", "y2", "y3"]
RIGHT_FRAMES = ["rest", "sn_up", "sn_hit", "sn_bnc", "hh_up", "hh_hit", "hh_bnc", "y1", "y2", "y3"]


def layer_arm(side, pose):
    L = Layer()
    if side == "L":
        tilt = {"cr_hit": 16, "cr_bnc": -10}.get(pose, 0)
        cymbal(L, CRASH[0], CRASH[1], CRASH[2], tilt)
        if pose == "cr_hit":
            burst(L, CRASH[0] + 30, CRASH[2], 10, 40)
    else:
        gap = {"hh_hit": 0, "hh_bnc": 1}.get(pose, 2)
        cymbal(L, HAT[0], HAT[1], HAT[2], 0, gap)
        if pose == "hh_hit":
            burst(L, HAT_X, HAT[2], 10, 40)
    el, hand, tip = (LEFT if side == "L" else RIGHT)[pose]
    sh = SH_L if side == "L" else SH_R
    arm, band, stick = near([(sh, el), (el, hand)], 7), near([(hand, hand)], 9), near([(hand, tip)], 3.5)
    cells = {c: STICK for c in stick}
    cells.update({c: SKIN for c in arm})
    cells.update({c: BLACK for c in band - arm})       # black wristband
    cells.update({c: SKIN for c in near([(hand, hand)], 5)})
    L.obj(cells, outline="all")
    return L


# ---- film strips ------------------------------------------------------------------------------------------
def back_canvas():
    return layer_back().canvas()


def body_frames():
    return [layer_body(s).canvas() for s in BODY_FRAMES]


def arm_frames(side):
    return [layer_arm(side, p).canvas() for p in (LEFT_FRAMES if side == "L" else RIGHT_FRAMES)]


def front_frames():
    return [layer_front(f & 1, f & 2, f & 4).canvas() for f in range(8)]

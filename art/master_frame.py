"""WaveChip64 1.9.6: frame around the logo on the MASTER page (own design, 4 px grid).

Metal beams with purple pipes top and bottom, corner plates, and a pillar left and right that holds
two upright engines with glowing green cores. The area inside is blue-grey metal plating: large
plates, straight horizontal seams, slanted vertical seams all at the same angle, rows of rivets and a
few scratches. frame_canvas() is painted into bg_master.png (cores at their dimmest frame);
core_frames() is the film strip "engine_core.png" laid over each of the four cores, switched by the
display parameters "Engine L" / "Engine R", which follow the VU meter of that side (WaveChip64.cpp).
make_pixel_art.py imports this lazily (it needs make_pixel_art's Canvas)."""
import random
import make_pixel_art as a

G = 4
L, R = 316 // G, 1268 // G          # frame outer box in grid cells (left inclusive, right exclusive)
T, B = 42 // G, 616 // G

OUT = (10, 8, 24)
M_D, M, M_L, M_HI = (34, 26, 78), (56, 44, 118), (86, 72, 160), (140, 128, 214)
PURP, PURP_D = (139, 63, 150), (86, 36, 100)
PIPE_D, PIPE, PIPE_L, PIPE_HI = (60, 30, 90), (110, 60, 160), (160, 110, 210), (220, 190, 255)
YEL = (255, 220, 90)

ENGINE_FRAMES = 8                   # 0 = idle glow .. 7 = full
CORE_CELLS_W, CORE_CELLS_H = 10, 19


def mix(c1, c2, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(c1, c2))


def cell(c, gx, gy, col):
    if 0 <= gx * G < c.w and 0 <= gy * G < c.h:
        c.rect(gx * G, gy * G, G, G, col)


def box(c, x0, y0, x1, y1, col):
    for gy in range(y0, y1 + 1):
        for gx in range(x0, x1 + 1):
            cell(c, gx, gy, col)


def _pillar_x(side):
    return (L, L + 12) if side < 0 else (R - 13, R - 1)


def _engine_tops():
    cy = (T + B) // 2
    return (cy - 36, cy + 8)


def _core_origin(side, ey):
    """Top-left grid cell of an engine core."""
    x0, _ = _pillar_x(side)
    return x0 - 2 + 4, ey + 5


def engine_positions():
    """(x, y) in page pixels of the four cores: left top, left bottom, right top, right bottom."""
    out = []
    for side in (-1, 1):
        for ey in _engine_tops():
            gx, gy = _core_origin(side, ey)
            out.append((side, gx * G, gy * G))
    return out


CORE_W, CORE_H = CORE_CELLS_W * G, CORE_CELLS_H * G


def _draw_core(c, gx0, gy0, level):
    """Glowing core at brightness level 0..1: vertical bands, brightest in the middle, ribs across."""
    t = 0.15 + 0.85 * level
    glow = [mix((10, 40, 24), g, t) for g in ((20, 90, 50), (60, 170, 80), (130, 230, 130), (225, 255, 225))]
    bands = [0, 1, 1, 2, 3, 3, 2, 1, 1, 0]
    for i, b in enumerate(bands):
        box(c, gx0 + i, gy0, gx0 + i, gy0 + CORE_CELLS_H - 1, glow[b])
    for ry in range(gy0 + 2, gy0 + CORE_CELLS_H - 1, 4):
        box(c, gx0, ry, gx0 + CORE_CELLS_W - 1, ry, glow[0])


def core_frames():
    frames = []
    for k in range(ENGINE_FRAMES):
        c = a.Canvas(CORE_W, CORE_H)
        _draw_core(c, 0, 0, k / (ENGINE_FRAMES - 1))
        frames.append(c)
    return frames


def _plates(c):
    rnd = random.Random(64)
    x0, x1, y0, y1 = L + 13, R - 14, T + 6, B - 7
    SEAM, EDGE, RIVET = (28, 32, 48), (104, 114, 142), (168, 178, 204)
    SHADES = [(60, 68, 94), (80, 88, 114), (52, 60, 84), (72, 80, 106), (88, 94, 118), (66, 74, 100), (56, 66, 96)]
    SLANT = 0.55                                             # one slant for all vertical seams
    rows = [y0 - 30, y0 + 30, y0 + 92]                       # straight horizontal seams
    seams_of = [[x0 - 200, x0 + 95, x0 + 190], [x0 - 200, x0 + 40, x0 + 150], [x0 - 200, x0 + 80, x0 + 175]]
    reg = {}
    for gy in range(y0, y1 + 2):
        for gx in range(x0, x1 + 2):
            r = max(0, min(sum(1 for by in rows if gy >= by) - 1, len(rows) - 1))
            k = sum(1 for xb in seams_of[r] if gx >= xb + SLANT * (gy - rows[r]))
            reg[gx, gy] = r * 64 + k
    seam = set((gx, gy) for gy in range(y0, y1 + 1) for gx in range(x0, x1 + 1)
               if reg[gx, gy] != reg[gx + 1, gy] or reg[gx, gy] != reg[gx, gy + 1])
    for gy in range(y0, y1 + 1):
        for gx in range(x0, x1 + 1):
            if (gx, gy) in seam:
                col = SEAM
            elif (gx - 1, gy) in seam or (gx, gy - 1) in seam:
                col = EDGE                                   # lit edge below/right of a seam
            else:
                col = SHADES[(reg[gx, gy] * 2654435761 >> 7) % len(SHADES)]
            cell(c, gx, gy, col)

    def rivet(gx, gy):
        if x0 + 2 <= gx <= x1 - 2 and y0 + 2 <= gy <= y1 - 2:
            cell(c, gx, gy, RIVET)
            cell(c, gx + 1, gy + 1, SEAM)
    for r, by in enumerate(rows):                            # neat rows of rivets along the seams
        for gx in range(x0 + 6, x1, 14):
            rivet(gx, by + 3)
        nb = rows[r + 1] if r + 1 < len(rows) else y1 + 40
        for xb in seams_of[r][1:]:
            for gy in range(max(by, y0) + 6, min(nb, y1) - 3, 10):
                rivet(int(round(xb + SLANT * (gy - by))) + 3, gy)
    for _ in range(28):                                      # a few short scratches (1 px wide)
        sx, sy = rnd.randint(x0 * G, x1 * G), rnd.randint(y0 * G, y1 * G)
        dx, dy = rnd.choice(((1, 0), (1, 1), (1, -1), (2, 1), (2, -1)))
        for k in range(rnd.randint(4, 16)):
            px, py = sx + k, sy + (k * dy) // dx
            if x0 * G <= px < x1 * G and y0 * G <= py < y1 * G:
                c.put(px, py, (128, 138, 166) if k % 4 else (176, 186, 212))


def subtle_plates(c, soft, strength=1.0):
    """1.9.8: a faint version of the plating for the other pages, no frame. Only pixels whose colour is
    in `soft` (the page's own background shades) change: seams a little darker, the edge below them
    a little lighter, each plate a hair lighter or darker, a few rivets. Large plates, straight
    horizontal seams, vertical seams all at the same slant."""
    x0, x1, y0, y1 = 10 // G, (a.W - 10) // G, 42 // G, (a.H - 10) // G
    SLANT = 0.55
    rows = [y0 - 40, y0 + 36, y0 + 98]
    seams_of = [[x0 - 300, x0 + 70, x0 + 175, x0 + 270], [x0 - 300, x0 + 25, x0 + 120, x0 + 230],
                [x0 - 300, x0 + 95, x0 + 200, x0 + 290]]
    reg = {}
    for gy in range(y0 - 1, y1 + 2):
        for gx in range(x0 - 1, x1 + 2):
            r = max(0, min(sum(1 for by in rows if gy >= by) - 1, len(rows) - 1))
            k = sum(1 for xb in seams_of[r] if gx >= xb + SLANT * (gy - rows[r]))
            reg[gx, gy] = r * 64 + k
    tone =(-0.03, 0.025, 0.0, 0.04, -0.015, 0.015, -0.035)
    rivets = set()
    for r, by in enumerate(rows):
        for gx in range(x0 + 8, x1, 22):
            rivets.add((gx, by + 3))
        nb = rows[r + 1] if r + 1 < len(rows) else y1 + 40
        for xb in seams_of[r][1:]:
            for gy in range(max(by, y0) + 8, min(nb, y1) - 3, 14):
                rivets.add((int(round(xb + SLANT * (gy - by))) + 3, gy))

    def shade(px, f):
        if f >= 0:
            return tuple(min(255, int(v + (255 - v) * f)) for v in px[:3]) + (px[3],)
        return tuple(max(0, int(v * (1 + f))) for v in px[:3]) + (px[3],)
    for gy in range(y0, y1 + 1):
        for gx in range(x0, x1 + 1):
            here = reg[gx, gy]
            if here != reg[gx + 1, gy] or here != reg[gx, gy + 1]:
                f = -0.16
            elif reg[gx - 1, gy] != here or reg[gx, gy - 1] != here:
                f = 0.08
            elif (gx, gy) in rivets:
                f = 0.22
            else:
                f = tone[(here * 2654435761 >> 7) % len(tone)]
            f *= strength
            if f == 0:
                continue
            for y in range(gy * G, gy * G + G):
                row = c.px[y]
                for x in range(gx * G, gx * G + G):
                    if row[x][:3] in soft:
                        row[x] = shade(row[x], f)
    return c


def _pipe_h(c, x0, x1, gy):
    for k, col in enumerate((OUT, PIPE_L, PIPE_HI, PIPE, PIPE_D, OUT)):
        box(c, x0, gy + k, x1, gy + k, col)
    for gx in range(x0 + 8, x1 - 4, 22):                     # flanges
        box(c, gx, gy - 1, gx + 2, gy + 6, OUT)
        box(c, gx + 1, gy, gx + 1, gy + 5, PIPE_L)


def _beam_h(c, y0, y1, top):
    box(c, L, y0, R - 1, y1, OUT)
    box(c, L + 1, y0 + 1, R - 2, y1 - 1, M)
    box(c, L + 1, y0 + 1, R - 2, y0 + 1, M_HI)
    box(c, L + 1, y1 - 1, R - 2, y1 - 1, M_D)
    for gx in range(L + 12, R - 12, 16):
        cell(c, gx, y0 + 3, M_HI)
        cell(c, gx, y1 - 3, M_L)
    _pipe_h(c, L + 13, R - 14, y1 + 1 if top else y0 - 6)


def _pillar(c, side):
    x0, x1 = _pillar_x(side)
    box(c, x0, T, x1, B - 1, OUT)
    box(c, x0 + 1, T + 1, x1 - 1, B - 2, M)
    hi, lo = (x0 + 1, x1 - 1) if side < 0 else (x1 - 1, x0 + 1)
    box(c, hi, T + 1, hi, B - 2, M_HI)
    box(c, lo, T + 1, lo, B - 2, M_D)
    for ey in _engine_tops():                                # two engines, 28 cells tall
        ex0, ex1 = x0 - 2, x1 + 2
        box(c, ex0, ey, ex1, ey + 28, OUT)
        box(c, ex0 + 1, ey + 1, ex1 - 1, ey + 27, PURP_D)
        box(c, ex0 + 1, ey + 1, ex1 - 1, ey + 3, PURP)
        box(c, ex0 + 1, ey + 25, ex1 - 1, ey + 27, M_D)
        gx, gy = _core_origin(side, ey)
        _draw_core(c, gx, gy, 0.0)
        for by in (ey + 2, ey + 26):                         # bolts on the caps
            cell(c, ex0 + 2, by, M_HI)
            cell(c, ex1 - 2, by, M_HI)
    for ly in (T + 8, B - 10):                               # warning lights
        box(c, x0 + 3, ly, x1 - 3, ly + 2, OUT)
        box(c, x0 + 4, ly + 1, x1 - 4, ly + 1, YEL)


def _corner(c, gx, gy):
    box(c, gx - 2, gy - 2, gx + 11, gy + 7, OUT)
    box(c, gx - 1, gy - 1, gx + 10, gy + 6, M_L)
    box(c, gx + 1, gy + 1, gx + 8, gy + 4, M)
    for dx in (0, 9):
        for dy in (0, 5):
            cell(c, gx + dx, gy + dy, M_HI)


def frame_canvas():
    """Full-page transparent canvas with plates, frame and engines (cores at their dimmest)."""
    c = a.Canvas(a.W, a.H)
    _plates(c)
    _beam_h(c, T, T + 6, True)
    _beam_h(c, B - 7, B - 1, False)
    _pillar(c, -1)
    _pillar(c, 1)
    for gx, gy in ((L + 1, T), (R - 13, T), (L + 1, B - 7), (R - 13, B - 7)):
        _corner(c, gx, gy)
    return c


def paint_into(dst):
    """Copy the frame's opaque pixels onto a page canvas."""
    src = frame_canvas()
    for y in range(src.h):
        row, drow = src.px[y], dst.px[y]
        for x in range(src.w):
            if row[x][3]:
                drow[x] = row[x]

"""WaveChip64 1.9.2: the NUXMAN logo above the drummer on the DRUMS page.

Fat, slightly italic graffiti letters (own letterforms: thick strokes with flared spiky tips), each
pushed into its left neighbour and outlined on its own, drawn on a coarse 3 x 3 px grid. Colours run
from grey/white at the bottom over yellow to red at the top, with a gloss line along the top edges,
a black outline, a dark shadow and a dithered pink neon glow.

Film strip "Logo Shine" (12 frames): 0 = logo at rest, 1-11 = a light band sweeping from bottom to
top. The plugin plays the sweep every few seconds (logoTick in WaveChip64.cpp).
make_pixel_art.py imports this module lazily (it needs make_pixel_art's Canvas and helpers)."""
import math

import make_pixel_art as a
from make_pixel_art import Canvas, BLACK, WHITE

PX = 3                                   # one logo pixel in screen px
LOGO_W, LOGO_H = a.DRUMMER_W, 150
SHINE_FRAMES = 12
# bottom -> top: grey, white, light yellow, yellow, orange, red (index 0 = top)
BANDS = [(255, 40, 40), (255, 80, 36), (255, 130, 30), (255, 190, 40), (255, 230, 90),
         (250, 250, 210), (235, 235, 240), (190, 190, 205)]
NEON, SHADOW = (255, 60, 170), (20, 10, 50)

LW, LH, R = 36, 56, 10.0                 # stroke centre-line box and stroke half-width (screen px)
OVER = 17                                # px each letter is pushed into its left neighbour
WIDE = [1.0, 0.95, 1.0, 1.45, 1.1, 1.0]  # per-letter width (M needs room for its middle)
SIZE = [1.0, 0.94, 1.0, 1.04, 0.96, 1.02]
BOUNCE = [4, -4, 2, -3, 3, 0]
SHEAR = 0.18
TEXT = "NUXMAN"
# strokes in the unit box (x right, y down) and spiky tips: (point, direction)
_U_ARC = [(0.16 + 0.34 * (1 - math.cos(t)), 0.68 + 0.27 * math.sin(t)) for t in [i * math.pi / 8 for i in range(9)]]
LETTERS = {
    "N": ([[(0.16, 1.0), (0.16, 0.02)], [(0.16, 0.02), (0.84, 0.98)], [(0.84, 0.98), (0.84, 0.0)]],
          [((0.16, 1.0), (-0.6, 1)), ((0.84, 0.0), (0.6, -1))]),
    "U": ([[(0.16, 0.0), (0.16, 0.68)] + _U_ARC + [(0.84, 0.0)]],
          [((0.16, 0.0), (-0.5, -1)), ((0.84, 0.0), (0.5, -1))]),
    "X": ([[(0.12, 0.0), (0.88, 1.0)], [(0.9, 0.0), (0.1, 1.0)]],
          [((0.12, 0.0), (-0.7, -1)), ((0.1, 1.0), (-0.7, 1)), ((0.88, 1.0), (0.7, 1))]),
    "M": ([[(0.06, 1.0), (0.1, 0.0), (0.5, 0.7), (0.9, 0.0), (0.94, 1.0)]],
          [((0.06, 1.0), (-0.6, 1)), ((0.94, 1.0), (0.6, 1)), ((0.5, 0.7), (0, 1))]),
    "A": ([[(0.08, 1.0), (0.5, 0.0), (0.92, 1.0)], [(0.3, 0.66), (0.7, 0.66)]],
          [((0.08, 1.0), (-0.6, 1)), ((0.92, 1.0), (0.6, 1)), ((0.5, 0.0), (0.3, -1))]),
}


def _mix(c, t):
    return tuple(int(round(v + (255 - v) * t)) for v in c)


def _seg_dist(x, y, p, q):
    dx, dy = q[0] - p[0], q[1] - p[1]
    L2 = dx * dx + dy * dy or 1
    t = max(0.0, min(1.0, ((x - p[0]) * dx + (y - p[1]) * dy) / L2))
    return math.hypot(x - (p[0] + t * dx), y - (p[1] + t * dy)), t


def _letter_mask(ch, ox, oy, s, w, h, wide):
    """One letter on the coarse grid (w x h cells, sampled at the cell centres)."""
    strokes, tips = LETTERS[ch]
    lw, lh = LW * s * wide, LH * s

    def P(u, v):                                       # unit -> screen px, with italic shear
        y = oy + v * lh
        return ox + u * lw + (oy + lh - y) * SHEAR, y
    segs = []
    for line in strokes:
        pts = [P(*p) for p in line]
        segs += list(zip(pts, pts[1:]))
    cones = []                                         # flared spikes at the stroke ends
    for (u, v), (du, dv) in tips:
        bx, by = P(u, v)
        n = math.hypot(du, dv)
        cones.append(((bx, by), (bx + du / n * 16, by + dv / n * 16)))
    m = a._mask(w, h)
    for cy in range(h):
        for cx in range(w):
            x, y = cx * PX + PX / 2, cy * PX + PX / 2
            hit = any(_seg_dist(x, y, p, q)[0] <= R * s for p, q in segs)
            if not hit:
                for p, q in cones:
                    dd, t = _seg_dist(x, y, p, q)
                    if dd <= R * s * (1 - t) * 0.95 + 1.0:
                        hit = True
                        break
            m[cy][cx] = hit
    return m


def logo_frames():
    w, h = LOGO_W // PX, LOGO_H // PX
    y0 = (LOGO_H - LH) / 2 - 4
    xs_ = [0.0]
    for i in range(1, len(TEXT)):
        xs_.append(xs_[-1] + LW * WIDE[i - 1] * SIZE[i - 1] + 2 * R - OVER)
    total = xs_[-1] + LW * WIDE[-1] + LH * SHEAR + 2 * R
    x_start = (LOGO_W - total) / 2 + R
    masks = [_letter_mask(ch, x_start + xs_[i], y0 + BOUNCE[i], SIZE[i], w, h, WIDE[i])
             for i, ch in enumerate(TEXT)]
    owner = [[-1] * w for _ in range(h)]               # letter on top per cell (-2: an outline)
    for i, m in enumerate(masks):
        ring = a._sq_dil(m, 1)
        for y in range(h):
            for x in range(w):
                if m[y][x]:
                    owner[y][x] = i
                elif ring[y][x]:
                    owner[y][x] = -2
    fill = [[o >= 0 for o in row] for row in owner]
    allm = a._or(fill, [[o == -2 for o in row] for row in owner])
    glow = a._sq_dil(allm, 1)
    shadow = a._shift(allm, 1, 1)
    top = min(y for y in range(h) if any(fill[y]))
    bot = max(y for y in range(h) if any(fill[y]))
    xs = [x for row in fill for x, v in enumerate(row) if v]
    x0 = min(xs)
    span_y = bot + 1 - top
    frames = []
    for f in range(SHINE_FRAMES):
        c = Canvas(LOGO_W, LOGO_H)
        pos = None if f == 0 else -5 + (f - 1) * (span_y + 0.35 * (max(xs) - x0) + 10) / (SHINE_FRAMES - 2)
        for y in range(h):
            band = BANDS[min(len(BANDS) - 1, max(0, (y - top) * len(BANDS) // span_y))]
            for x in range(w):
                o, col = owner[y][x], None
                if o >= 0:
                    col = band
                    if y >= 1 and owner[y - 1][x] != o:   # gloss along each letter's top edge
                        col = _mix(band, 0.7)
                    if pos is not None:                    # the shimmer band
                        dist = abs((bot - y) + 0.35 * (x - x0) - pos)
                        if dist < 1.5:
                            col = WHITE
                        elif dist < 3.5:
                            col = _mix(col, 0.6)
                elif o == -2:
                    col = BLACK
                elif shadow[y][x]:
                    col = SHADOW
                elif glow[y][x] and (x + y) % 2 == 0:
                    col = NEON
                if col:
                    c.rect(x * PX, y * PX, PX, PX, col)
        frames.append(c)
    return frames

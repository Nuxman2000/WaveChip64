#!/usr/bin/env python3
"""make_pixel_art.py - draws WaveChip64's 8-bit style skin graphics.

Writes PNGs into ../assets/. build.py copies assets/ into Plugin Skins/ AFTER
the UI kit, so files named like kit assets (knob_uni.png, fader_h_uni.png,
seg2_on.png, toggle_on.png ...) replace the kit's look while keeping its
exact sizes and frame counts. Page backgrounds (bg_*.png) are referenced by
ui.json.

Everything is drawn from scratch (own pixel font, own sprites); no external
images or fonts. Pure Python, no Pillow needed:

    python plugins/WaveChip64/art/make_pixel_art.py
"""
import json
import math
import os
import random
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "assets")

# ---------------------------------------------------------------------------
# 16-colour palette in the style of the classic home computer
# ---------------------------------------------------------------------------
BLACK, WHITE = (0, 0, 0), (255, 255, 255)
RED, CYAN = (136, 57, 50), (103, 182, 189)
PURPLE, GREEN = (139, 63, 150), (85, 160, 73)
BLUE, YELLOW = (64, 49, 141), (191, 206, 114)
ORANGE, BROWN = (139, 84, 41), (87, 66, 0)
LRED, DGREY = (184, 105, 98), (80, 80, 80)
GREY, LGREEN = (120, 120, 120), (148, 224, 137)
LBLUE, LGREY = (120, 105, 196), (159, 159, 159)
DBLUE = (40, 30, 95)          # darker shade for recesses

# Colour cycle for "loading stripes" and LED rings
STRIPES = [LBLUE, CYAN, LGREEN, YELLOW, ORANGE, LRED, PURPLE, LBLUE]


# ---------------------------------------------------------------------------
# Canvas + PNG
# ---------------------------------------------------------------------------
class Canvas:
    def __init__(self, w, h, fill=None):
        self.w, self.h = w, h
        self.px = [[(0, 0, 0, 0) if fill is None else fill + (255,) for _ in range(w)] for _ in range(h)]

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c + (255,) if len(c) == 3 else c

    def rect(self, x, y, w, h, c):
        for yy in range(max(0, y), min(self.h, y + h)):
            row = self.px[yy]
            cc = c + (255,) if len(c) == 3 else c
            for xx in range(max(0, x), min(self.w, x + w)):
                row[xx] = cc

    def cell(self, gx, gy, p, c, ox=0, oy=0):
        """One 'big pixel' of size p on a grid."""
        self.rect(ox + gx * p, oy + gy * p, p, p, c)

    def rows(self):
        return [bytes(v for px in row for v in px) for row in self.px]


def write_png(path, frames):
    """frames: list of Canvas, stacked vertically (film strip, frame 0 on top)."""
    w = frames[0].w
    rows = []
    for f in frames:
        rows.extend(f.rows())

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    raw = b"".join(b"\0" + r for r in rows)
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, len(rows), 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    print("  wrote %s (%d x %d, %d frame%s)" % (os.path.relpath(path, os.path.join(HERE, "..")), w, len(rows),
                                                 len(frames), "" if len(frames) == 1 else "s"))


# ---------------------------------------------------------------------------
# 5 x 7 pixel font (own design)
# ---------------------------------------------------------------------------
FONT = {
    "_": [".....", ".....", ".....", ".....", ".....", ".....", "#####"],   # 2.4.9: file names
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    "0": [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
    "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    "3": ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    "6": [".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."],
    "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    "9": [".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."],
    " ": [".....", ".....", ".....", ".....", ".....", ".....", "....."],
    ".": [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    ",": [".....", ".....", ".....", ".....", ".##..", "..#..", ".#..."],
    ":": [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."],
    "-": [".....", ".....", ".....", "#####", ".....", ".....", "....."],
    "+": [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    "=": [".....", ".....", "#####", ".....", "#####", ".....", "....."],
    "/": ["....#", "....#", "...#.", "..#..", ".#...", "#....", "#...."],
    "#": [".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#."],
    "*": [".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."],
    ">": [".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."],
    "<": ["...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."],
    "!": ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
    "?": [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."],
    "(": ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
    ")": [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
    "&": [".##..", "#..#.", "#.#..", ".#...", "#.#.#", "#..#.", ".##.#"],
    "%": ["##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##"],
    "'": ["..#..", "..#..", ".#...", ".....", ".....", ".....", "....."],
}


def text_width(text, scale):
    return len(text) * 6 * scale - scale


def draw_text(c, x, y, text, scale, colour, shadow=None):
    for i, ch in enumerate(text.upper()):
        g = FONT.get(ch, FONT["?"])
        for gy, row in enumerate(g):
            for gx, bit in enumerate(row):
                if bit == "#":
                    px, py = x + (i * 6 + gx) * scale, y + gy * scale
                    if shadow:
                        c.rect(px + scale, py + scale, scale, scale, shadow)
                    c.rect(px, py, scale, scale, colour)


def draw_text_centred(c, cx, y, text, scale, colour, shadow=None):
    draw_text(c, cx - text_width(text, scale) // 2, y, text, scale, colour, shadow)


# ---------------------------------------------------------------------------
# Knob: 90 x 90, 127 frames. (Up to 1.3.4: 5 px pixels, an LED ring of 20
# blocks and a flickering centre; too hard to read on the MPC.)
# ---------------------------------------------------------------------------
#
# 1.3.5 (proposal K3): finer 2 px pixels on a 45 x 45 grid for readability.
# A dark cap with a light-blue rim and a white pointer bar; around it a ring of
# 24 chunky segments lights up in the stripe colours (from the left end for
# unipolar knobs, from the top centre for bipolar ones).
KNOB_CAP_DARK, KNOB_CAP_LIGHT = (30, 24, 70), (52, 42, 118)


def knob_frames(bipolar):
    P, G, n_seg = 2, 45, 24
    cx = cy = (G - 1) / 2.0
    sweep, start = math.radians(270), math.radians(-135)
    frames = []
    for f in range(127):
        t = f / 126.0
        c = Canvas(G * P, G * P)
        pa = start + sweep * t
        ux, uy = math.sin(pa), -math.cos(pa)
        for gy in range(G):
            for gx in range(G):
                dx, dy = gx - cx, gy - cy
                r = math.hypot(dx, dy)
                col = None
                if 18.5 <= r <= 22:                                  # segment ring
                    rel = (math.atan2(dx, -dy) - start) / sweep
                    if 0 <= rel <= 1:
                        seg = min(n_seg - 1, int(rel * n_seg))
                        if rel * n_seg - seg < 0.82:                 # gap between segments
                            if bipolar:
                                on = min(t, 0.5) <= rel <= max(t, 0.5) and abs(t - 0.5) > 0.01
                            else:
                                on = t > 0 and rel <= t
                            col = STRIPES[(seg * len(STRIPES)) // n_seg] if on else DBLUE
                elif r <= 16:                                        # cap
                    along, perp = dx * ux + dy * uy, abs(dx * uy - dy * ux)
                    if r > 14.8:
                        col = LBLUE                                  # bright rim
                    elif r > 13.8:
                        col = BLACK
                    elif 3 <= along <= 13 and perp <= 1.6:
                        col = WHITE                                  # pointer bar
                    else:
                        col = KNOB_CAP_DARK if (dx + dy) > -6 else KNOB_CAP_LIGHT
                if col:
                    c.cell(gx, gy, P, col)
        frames.append(c)
    return frames


# ---------------------------------------------------------------------------
# Horizontal fader: 248 x 56, 127 frames (1.3.6; was 248 x 36 with a small
# white pixel man). A tape-loading style bar at the bottom; a one-colour neon
# stick figure (own design: round head, thick line limbs) runs along on top
# of it and marks the value. His run cycle advances with the value, so he runs
# while you move the fader (backwards when you go down) and stands still when
# you stop. Far arm and leg are a darker shade of his colour; a thin dark
# outline keeps him visible on the blue. Every fader has its own colour
# (FADER_COLOURS); patch_tui.py gives each its own film strip and makes the
# fader component FADER_H high at FADER_Y in the slot.
# ---------------------------------------------------------------------------
FADER_W, FADER_H, FADER_X, FADER_Y = 248, 56, 15, 46
FADER_BAR_Y = 46                                   # bar 10 px: 2 px light border, 6 px stripes
NEON_RUN = {"pink": (255, 70, 200), "cyan": (60, 240, 255), "green": (90, 255, 110),
            "yellow": (255, 240, 60), "orange": (255, 150, 40)}
FADER_COLOURS = {"Volume": "pink", "Attack": "cyan", "Decay": "green", "Sustain": "yellow", "Release": "orange"}
# Faders on choice parameters only show a few positions (Attack, Decay and
# Release have the SID's 16 rates), so each turn jumps ~8 frames. Free-running
# phases would then jump half a cycle per step and only flicker; instead the
# runner advances RUN_PHASES_PER_STEP phases per step: one stride per turn.
FADER_STEPS = {"Attack": 16, "Decay": 16, "Release": 16}
RUN_PHASES_PER_STEP = 3
RUN_OUTLINE = (18, 10, 45)
# run cycle, degrees from straight down (+ = forward, to the right)
RUN_THIGH = [32, 18, 0, -20, -38, -28, 8, 30]
RUN_KNEE = [-8, -22, -18, -12, -6, -85, -100, -40]     # shin relative to thigh (- = foot back)
RUN_BOB = [0, 1, 0, -1, 0, 1, 0, -1]
L_THIGH, L_SHIN, L_TORSO, L_UPPER, L_FORE, HEAD_R, RUN_LEAN = 9, 9, 12, 7, 7, 5, 10


def _stamp(c, x, y, r, col):
    for yy in range(int(y - r), int(y + r) + 1):
        for xx in range(int(x - r), int(x + r) + 1):
            if (xx - x) ** 2 + (yy - y) ** 2 <= r * r + 0.3:
                c.put(xx, yy, col)


def _thick_line(c, p, q, r, col):
    n = int(max(abs(q[0] - p[0]), abs(q[1] - p[1])) * 2) + 1
    for i in range(n + 1):
        t = i / n
        _stamp(c, round(p[0] + (q[0] - p[0]) * t), round(p[1] + (q[1] - p[1]) * t), r, col)


def _at(p, ang, length):
    a = math.radians(ang)
    return (p[0] + math.sin(a) * length, p[1] + math.cos(a) * length)


def draw_runner(c, ph, x, y_hip, col):
    hip = (x, y_hip + RUN_BOB[ph])
    neck = _at(hip, 180 - RUN_LEAN, L_TORSO)          # 1.9.9: lean forward (180 = up, - = towards +x)
    head = _at(neck, 180 - RUN_LEAN, HEAD_R + 2)
    limbs = []
    for side, off in (("far", 4), ("near", 0)):
        p = (ph + off) % 8
        knee = _at(hip, RUN_THIGH[p], L_THIGH)
        foot = _at(knee, RUN_THIGH[p] + RUN_KNEE[p], L_SHIN)
        up = -RUN_THIGH[p] * 0.9                        # arm swings against the leg
        elbow = _at(neck, up, L_UPPER)
        limbs.append((side, [(hip, knee), (knee, foot), (foot, _at(foot, 90, 3)),
                             (neck, elbow), (elbow, _at(elbow, up + 75 + max(0, -up) * 0.4, L_FORE))]))
    W = 1.6
    for p, q in [s for _side, ss in limbs for s in ss] + [(hip, neck)]:
        _thick_line(c, p, q, W + 1.2, RUN_OUTLINE)
    _stamp(c, head[0], head[1], HEAD_R + 1.2, RUN_OUTLINE)
    far = tuple(int(v * 0.55) for v in col)
    for p, q in limbs[0][1]:
        _thick_line(c, p, q, W, far)
    _thick_line(c, hip, neck, W + 0.4, col)
    _stamp(c, head[0], head[1], HEAD_R, col)
    for p, q in limbs[1][1]:
        _thick_line(c, p, q, W, col)


def fader_frames(bipolar, colour=NEON_RUN["pink"], steps=None):
    X0, X1 = 4, FADER_W - 18                    # bar fill runs from X0 to X1
    frames = []
    for f in range(127):
        t = f / 126.0
        c = Canvas(FADER_W, FADER_H)
        c.rect(0, FADER_BAR_Y, FADER_W, 10, LBLUE)
        c.rect(2, FADER_BAR_Y + 2, FADER_W - 4, 6, DBLUE)
        end = X0 + int(round(t * (X1 - X0)))
        mid = (X0 + X1) // 2
        lo, hi = (min(mid, end), max(mid, end)) if bipolar else (X0, end)
        for x in range(X0, X1, 12):             # stripe segments inside [lo, hi)
            a, b = max(x, lo), min(x + 8, hi)
            if a < b:
                c.rect(a, FADER_BAR_Y + 2, b - a, 6, STRIPES[((x // 12) + f // 3) % len(STRIPES)])
        if bipolar:
            c.rect(mid - 1, FADER_BAR_Y - 4, 2, 14, WHITE)   # centre mark
        phase = (round(t * (steps - 1)) * RUN_PHASES_PER_STEP) % 8 if steps else (f // 2) % 8
        draw_runner(c, phase, max(12, min(FADER_W - 14, end)),
                    FADER_BAR_Y - L_THIGH - L_SHIN - 1, colour)
        frames.append(c)
    return frames


# ---------------------------------------------------------------------------
# Buttons
# ---------------------------------------------------------------------------
def pixel_button(w, h, on, P=4):
    c = Canvas(w, h)
    fill = LBLUE if on else DBLUE
    edge = WHITE if on else LBLUE
    # body with cut corners (one big pixel)
    c.rect(P, 0, w - 2 * P, h, edge)
    c.rect(0, P, w, h - 2 * P, edge)
    c.rect(P, P, w - 2 * P, h - 2 * P, fill)
    if on:   # bevel: light top/left inside, darker bottom
        c.rect(P, h - 2 * P, w - 2 * P, P, BLUE)
        c.rect(P, P, w - 2 * P, P // 2, CYAN)
    return c


def toggle(on):
    P, GW, GH = 4, 16, 8
    c = Canvas(GW * P, GH * P)
    edge, fill = (WHITE, GREEN) if on else (LBLUE, DBLUE)
    for gx in range(1, GW - 1):
        c.cell(gx, 0, P, edge)
        c.cell(gx, GH - 1, P, edge)
    for gy in range(1, GH - 1):
        c.cell(0, gy, P, edge)
        c.cell(GW - 1, gy, P, edge)
        for gx in range(1, GW - 1):
            c.cell(gx, gy, P, fill)
    # lever block
    x0 = GW - 7 if on else 2
    for gx in range(x0, x0 + 5):
        for gy in range(2, GH - 2):
            c.cell(gx, gy, P, WHITE if on else LGREY)
    # LED dot
    c.cell(4 if on else GW - 5, GH // 2 - 1, P, YELLOW if on else DGREY)
    c.cell(4 if on else GW - 5, GH // 2, P, YELLOW if on else DGREY)
    return c


# ---------------------------------------------------------------------------
# Page backgrounds (1280 x 628)
# Slot grid of the generated UI: x = 23, 343, 663, 983; y = 45, 196, 346, 497;
# slots are 278 x 107. Labels go in the strip above the grid and into empty
# slots only, never into the gaps the Q-Link rectangles use.
# ---------------------------------------------------------------------------
SLOT_X = [23, 343, 663, 983]
SLOT_Y = [45, 196, 346, 497]
SLOT_W, SLOT_H = 278, 107
W, H = 1280, 628


def background(col_titles, notes):
    c = Canvas(W, H, BLUE)
    # border, like the frame around the old computer's text screen
    B = 6
    c.rect(0, 0, W, B, LBLUE)
    c.rect(0, H - B, W, B, LBLUE)
    c.rect(0, 0, B, H, LBLUE)
    c.rect(W - B, 0, B, H, LBLUE)
    # column titles in the top strip: (centre x, text, colour index); drawn as
    # bubble letters by draw_titles() after decorate(), see finish_page()
    c.titles = [(SLOT_X[col] + SLOT_W // 2, title, col) for col, title in enumerate(col_titles) if title]
    # notes in empty slots: (row, col, [lines], colour)
    for row, col, lines, colour in notes:
        x0, y0 = SLOT_X[col], SLOT_Y[row]
        c.rect(x0 + 4, y0 + 4, SLOT_W - 8, SLOT_H - 8, DBLUE)
        lh = 20
        y = y0 + (SLOT_H - lh * len(lines)) // 2 + 3
        for line in lines:
            draw_text(c, x0 + 16, y, line, 2, colour)
            y += lh
    return c


# ---------------------------------------------------------------------------
# Pixel sprites for the empty slots: a synthesizer, an MPC, the sound chip,
# a speaker and some notes. Drawn on a cell grid, scaled by P when placed.
# ---------------------------------------------------------------------------
class Sprite:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.cells = {}

    def put(self, x, y, col):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.cells[(x, y)] = col

    def rect(self, x, y, w, h, col):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.put(xx, yy, col)

    def circle(self, cx, cy, r, col):
        for yy in range(self.h):
            for xx in range(self.w):
                if (xx - cx) ** 2 + (yy - cy) ** 2 <= r * r:
                    self.put(xx, yy, col)

    style = None                                     # 1.5: None, "neon" or "sticker"

    def draw(self, c, ox, oy, P, shadow=DBLUE):
        if self.style == "neon":
            return draw_neon(self, c, ox, oy, P, NEON_TUBE, NEON_TUBE_ACCENT)
        if self.style == "sticker":
            return draw_sticker(self, c, ox, oy, P)
        if shadow:                                   # drop shadow, one cell down-right
            for (x, y) in self.cells:
                c.rect(ox + (x + 1) * P, oy + (y + 1) * P, P, P, shadow)
        for (x, y), col in self.cells.items():
            c.rect(ox + x * P, oy + y * P, P, P, col)


def synth_sprite(keys=14):
    """Keyboard synth with wooden cheeks, knobs, a little screen and `keys` white keys."""
    w = 8 + keys * 4
    s = Sprite(w, 24)
    for x0 in (0, w - 3):                            # wooden end cheeks
        s.rect(x0, 1, 3, 23, BROWN)
        s.rect(x0, 1, 1, 23, ORANGE)
    s.rect(3, 2, w - 6, 22, BLACK)                   # body outline
    s.rect(4, 3, w - 8, 9, DGREY)                    # control panel
    s.rect(4, 3, w - 8, 1, GREY)
    scr = w - 24
    for i, x in enumerate(range(6, scr - 4, 5)):     # knobs with LEDs
        s.rect(x, 5, 3, 3, LGREY)
        s.put(x + 1, 5 + (i % 2), BLACK)
        s.put(x + 1, 9, STRIPES[i % len(STRIPES)])
    s.rect(scr, 4, 17, 7, BLACK)                     # screen with a saw wave
    s.rect(scr + 1, 5, 15, 5, BLUE)
    for i in range(15):
        s.put(scr + 1 + i, 9 - (i % 5), LGREEN)
    for k in range(keys):                            # white keys
        x = 4 + k * 4
        s.rect(x, 13, 3, 10, WHITE)
        s.rect(x + 3, 13, 1, 10, LGREY)
        s.rect(x, 22, 3, 1, LGREY)
    for k in range(keys - 1):                        # black keys
        if k % 7 in (0, 1, 3, 4, 5):
            s.rect(4 + k * 4 + 2, 13, 3, 6, BLACK)
    return s


def sprite_line(s, x0, y0, x1, y1, col):
    dx, dy = abs(x1 - x0), -abs(y1 - y0)
    sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
    err = dx + dy
    while True:
        s.put(x0, y0, col)
        if x0 == x1 and y0 == y1:
            break
        e2 = 2 * err
        if e2 >= dy:
            err += dy
            x0 += sx
        if e2 <= dx:
            err += dx
            y0 += sy


def scope_sprite(curve=True):
    """Oscilloscope showing an ADSR envelope, with knobs on the right.
    curve=False (1.6): empty screen, the live ADSR layers are drawn on top."""
    s = Sprite(120, 56)
    s.rect(0, 0, 120, 56, BLACK)
    s.rect(1, 1, 118, 54, GREY)
    s.rect(1, 1, 118, 1, LGREY)
    s.rect(1, 1, 1, 54, LGREY)
    s.rect(4, 4, 82, 42, BLACK)                      # screen with a dotted grid
    for gx in range(6, 86, 8):
        for gy in range(6, 46, 4):
            s.put(gx, gy, (30, 70, 30))
    pts = [(7, 42), (24, 8), (40, 23), (64, 23), (83, 42)]   # attack, decay, sustain, release
    for (x0, y0), (x1, y1) in zip(pts, pts[1:] if curve else []):
        sprite_line(s, x0, y0, x1, y1, LGREEN)
    for i, (cx, cy) in enumerate([(96, 10), (110, 10), (96, 24), (110, 24), (96, 38), (110, 38)]):
        s.circle(cx, cy, 4.2, BLACK)
        s.circle(cx, cy, 3.3, LGREY)
        s.put(cx, cy - 2 + (i % 2), BLACK)
    for i in range(5):                               # buttons with LEDs, input jack
        s.rect(6 + i * 8, 49, 5, 3, DGREY)
        s.put(8 + i * 8, 49, STRIPES[i])
    s.circle(80, 50.5, 2.4, BLACK)
    s.circle(80, 50.5, 1.2, LGREY)
    return s


def mpc_sprite(lit):
    """Pad sampler: screen, buttons, data wheel and a 4 x 4 pad grid.
    lit: {(column, row): colour} for pads that glow (row 0 = top)."""
    s = Sprite(40, 56)
    s.rect(0, 0, 40, 56, BLACK)
    s.rect(1, 1, 38, 54, DGREY)
    s.rect(1, 1, 38, 1, GREY)
    s.rect(1, 1, 1, 54, GREY)
    s.rect(4, 3, 32, 13, BLACK)                      # screen: blue with light border
    s.rect(5, 4, 30, 11, LBLUE)
    s.rect(7, 5, 26, 9, BLUE)
    for i in range(26):                              # triangle wave on screen
        s.put(7 + i, 6 + abs((i % 12) - 6) * 7 // 6, WHITE)
    for i in range(4):                               # buttons
        s.rect(5 + i * 5, 18, 3, 2, LGREY)
    s.circle(31.5, 19, 2.6, LGREY)                   # data wheel
    s.rect(31, 18, 1, 1, BLACK)
    for r in range(4):                               # pads
        for col in range(4):
            x, y = 4 + col * 8, 23 + r * 8
            colour = lit.get((col, r))
            s.rect(x, y, 7, 7, colour or GREY)
            s.rect(x, y, 7, 1, WHITE if colour else LGREY)
            s.rect(x, y + 6, 7, 1, BLACK)
    return s


# ---------------------------------------------------------------------------
# 1.5: the pictures in the style of the graffiti captions and neon titles.
# "neon": thin glowing lines on every colour border, dark fill, bright accents
# (proposal A, used for the ADSR scope). "sticker": neon colours, a fat dark
# outline, white shine on the top-left edges, drop shadow and a spray cloud
# behind (proposal B, used for the keyboard and the pad sampler).
# ---------------------------------------------------------------------------
NEON_TUBE, NEON_TUBE_ACCENT = (60, 240, 255), (90, 255, 110)
NEON_FILL = (22, 12, 52)
STICKER_COLOURS = {BLACK: (12, 6, 30), DGREY: (110, 40, 170), GREY: (255, 80, 200), LGREY: (255, 170, 235),
                   BROWN: (255, 130, 60), ORANGE: (255, 210, 60), BLUE: (30, 20, 80)}
STICKER_LINE, STICKER_SHADOW, STICKER_CLOUD = (12, 6, 30), (20, 10, 50), (120, 60, 200)


def _mix(a, b, t):
    return tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))


def draw_neon(s, c, ox, oy, P, main, accent):
    cells = s.cells
    acc = {LGREEN, CYAN, YELLOW, LRED, PURPLE} | set(STRIPES)
    w, h = s.w * P, s.h * P
    reg = [[None] * w for _ in range(h)]
    for (x, y), col in cells.items():
        for yy in range(P):
            for xx in range(P):
                reg[y * P + yy][x * P + xx] = col

    def at(x, y):
        return reg[y][x] if 0 <= x < w and 0 <= y < h else None
    lit = [[None] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            col = reg[y][x]
            if col is None:
                continue
            if col in acc and col != LBLUE:
                lit[y][x] = accent if col == LGREEN else col
            elif any(at(x + dx, y + dy) != col for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                lit[y][x] = WHITE if col == WHITE else main
    for y in range(-4, h + 4):                       # dithered glow outside the shape
        for x in range(-4, w + 4):
            if at(x, y) is not None:
                continue
            best = None
            for dy in range(-3, 4):
                for dx in range(-3, 4):
                    if at(x + dx, y + dy) is not None and lit[y + dy][x + dx]:
                        d = max(abs(dx), abs(dy))
                        if best is None or d < best[0]:
                            best = (d, lit[y + dy][x + dx])
            if best and ((x + y) % 2 == 0 or best[0] == 1):
                gx, gy = ox + x, oy + y
                if 0 <= gx < c.w and 0 <= gy < c.h:
                    c.put(gx, gy, _mix(c.px[gy][gx][:3], best[1], 0.55 / best[0]))
    for y in range(h):
        for x in range(w):
            if reg[y][x] is not None:
                c.put(ox + x, oy + y, lit[y][x] or NEON_FILL)


def draw_sticker(s, c, ox, oy, P):
    cells = s.cells
    rnd = random.Random(7)
    xs = [x for x, _ in cells]
    ys = [y for _, y in cells]
    cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
    rx, ry = (max(xs) - min(xs)) / 2 + 6, (max(ys) - min(ys)) / 2 + 6
    for y in range(int(cy - ry - 2), int(cy + ry + 3)):          # spray cloud behind
        for x in range(int(cx - rx - 2), int(cx + rx + 3)):
            d = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
            if d < 1 and rnd.random() < 0.9 - 0.7 * d:
                c.rect(ox + x * P, oy + y * P, P, P, _mix(STICKER_CLOUD, (40, 30, 95), d))
    out = set()
    for (x, y) in cells:
        for dy in range(-2, 3):
            for dx in range(-2, 3):
                if abs(dx) + abs(dy) <= 3 and (x + dx, y + dy) not in cells:
                    out.add((x + dx, y + dy))
    for (x, y) in out:                                           # shadow, then the fat outline
        c.rect(ox + (x + 2) * P, oy + (y + 2) * P, P, P, STICKER_SHADOW)
    for (x, y) in out:
        c.rect(ox + x * P, oy + y * P, P, P, STICKER_LINE)
    for (x, y), col in cells.items():
        nc = STICKER_COLOURS.get(col, col)
        if col != BLACK and ((x - 1, y) not in cells or (x, y - 1) not in cells):
            nc = _mix(nc, WHITE, 0.6)                             # white shine top-left
        c.rect(ox + x * P, oy + y * P, P, P, nc)


def styled(sprite, style):
    sprite.style = style
    return sprite


# ---------------------------------------------------------------------------
# 1.5: rhythm gate display on ARP+VIB (GROOVE column, bottom slot). Two film
# strips on top of each other: the pattern (one frame per Rhythm choice) and
# the running step (frame 0 = none, 1..16), like level and peak of the meters.
# Keep RHYTHMS in sync with kRhythms in WaveChip64.cpp.
# ---------------------------------------------------------------------------
RHYTHMS = ["................", "XXXXXXXXXXXXXXXX", "X.X.X.X.X.X.X.X.", "..X...X...X...X.",
           "X.XXX.XXX.XXX.XX", "X..X..X.X..X..X.", "X..X..X...X.X...", "XX.XX.X.XX.XX.X.",
           "XXXX....XX.XXX..", "X.X..X.X..X.X.XX", "????????????????"]
RHYTHM_SLOT = 14                                     # row 3, column 2
RHYTHM_W, RHYTHM_H = 268, 92
RHYTHM_X, RHYTHM_Y = SLOT_X[2] + 5, SLOT_Y[3] + 8
RHYTHM_ON, RHYTHM_OFF, RHYTHM_EDGE = (255, 70, 200), (50, 38, 115), (12, 6, 30)


def _rhythm_box(i):
    return 8 + i * 16 + (i // 4) * 2, 26          # x, y of step i inside the frame


def rhythm_pattern_frames():
    frames = []
    for k, pat in enumerate(RHYTHMS):
        c = Canvas(RHYTHM_W, RHYTHM_H)
        draw_text(c, 8, 4, "OFF" if k == 0 else "STEP", 2, LBLUE)
        for i, ch in enumerate(pat):
            x, y = _rhythm_box(i)
            c.rect(x, y, 12, 48, RHYTHM_EDGE)
            if ch == "X":
                c.rect(x + 1, y + 1, 10, 46, RHYTHM_ON)
                c.rect(x + 1, y + 1, 10, 4, (255, 170, 235))
            elif ch == "?":
                c.rect(x + 1, y + 1, 10, 46, (110, 40, 170))
                draw_text(c, x + 3, y + 20, "?", 1, WHITE)
            else:
                c.rect(x + 1, y + 1, 10, 46, RHYTHM_OFF)
        for i in range(4):
            draw_text(c, 8 + i * 66, 80, str(i * 4 + 1), 1, LBLUE)
        frames.append(c)
    return frames


def rhythm_step_frames():
    frames = [Canvas(RHYTHM_W, RHYTHM_H)]
    for k in range(16):
        c = Canvas(RHYTHM_W, RHYTHM_H)
        x, y = _rhythm_box(k)
        for t in range(2):                              # glowing cyan frame around the step
            c.rect(x - 2 - t, y - 2 - t, 16 + 2 * t, 1, NEON_TUBE)
            c.rect(x - 2 - t, y + 49 + t, 16 + 2 * t, 1, NEON_TUBE)
            c.rect(x - 2 - t, y - 2 - t, 1, 52 + 2 * t, NEON_TUBE)
            c.rect(x + 13 + t, y - 2 - t, 1, 52 + 2 * t, NEON_TUBE)
        c.rect(x + 3, y + 21, 6, 6, WHITE)               # bright dot in the middle
        frames.append(c)
    return frames


NOTE = ["....#...", "....##..", "....#.#.", "....#..#", "....#...", "....#...",
        "....#...", "....#...", ".####...", "#####...", "#####...", ".###...."]


def notes_sprite(n=3):
    """A few eighth notes at different heights in stripe colours."""
    s = Sprite(n * 12, 16)
    for i in range(n):
        dy = (0, 4, 1, 3)[i % 4]
        col = (CYAN, YELLOW, LRED, LGREEN)[i % 4]
        for y, row in enumerate(NOTE):
            for x, bit in enumerate(row):
                if bit == "#":
                    s.put(i * 12 + x, dy + y, col)
    return s


def place(c, items, c0, c1, r0, r1, gap=30):
    """Stack (sprite, P) items, centred in the empty slots of grid columns
    c0..c1 and rows r0..r1."""
    x0, y0 = SLOT_X[c0], SLOT_Y[r0]
    w = SLOT_X[c1] + SLOT_W - x0
    h = SLOT_Y[r1] + SLOT_H - y0
    total = sum(s.h * P for s, P in items) + gap * (len(items) - 1)
    y = y0 + (h - total) // 2
    for s, P in items:
        s.draw(c, x0 + (w - s.w * P) // 2, y, P)
        y += s.h * P + gap


# ---------------------------------------------------------------------------
# 1.3: logo and VU meters for the MASTER page
# ---------------------------------------------------------------------------
NEON_GREEN, NEON_YELLOW, NEON_RED = (0x5D, 0xFC, 0x8D), (0xF9, 0xF8, 0x71), (0xFF, 0x5D, 0x5D)
NEON_DARK, NEON_CYAN, NEON_PURPLE = (0x0B, 0x0B, 0x10), (0x00, 0xC2, 0xFF), (0xC1, 0x3B, 0xFF)


# 1.3.3: round "WaveChip64" logo in bubble-graffiti style (throw-up letters):
# WAVE on top, CHIP below, a big 64 over the middle of both. Fat round letters
# with a thick dark outline, drop shadow and white shine on the top-left edges,
# on a purple spray cloud. Drawn at 120 x 120 and blown up 4x for chunky pixels.
LOGO_S, LOGO_K = 120, 4
NEON_PINK, NEON_HOTPINK = (0xFF, 0x4F, 0xD8), (0xFF, 0x2E, 0x88)
NEON_ORANGE, NEON_BLUE = (0xFF, 0x9F, 0x1C), (0x3A, 0x7B, 0xFF)


def _word_mask(text, cell, offsets):
    """Pixel word from FONT, centred horizontally in a LOGO_S x LOGO_S mask, top at 0."""
    lw = 5 * cell
    w = len(text) * lw + (len(text) - 1) * cell
    up = max(0, max(offsets))
    m = [[False] * LOGO_S for _ in range(LOGO_S)]
    x_base = LOGO_S // 2 - w // 2
    for i, ch in enumerate(text):
        x0, y0 = x_base + i * (lw + cell), up - offsets[i % len(offsets)]
        for gy, row in enumerate(FONT[ch]):
            for gx, bit in enumerate(row):
                if bit == "#":
                    for yy in range(cell):
                        for xx in range(cell):
                            m[y0 + gy * cell + yy][x0 + gx * cell + xx] = True
    return m


def _shift(m, dx, dy):
    h, w = len(m), len(m[0])
    return [[0 <= y - dy < h and 0 <= x - dx < w and m[y - dy][x - dx] for x in range(w)] for y in range(h)]


def _dil_round(m, r):
    h, w = len(m), len(m[0])
    offs = [(dx, dy) for dy in range(-r, r + 1) for dx in range(-r, r + 1) if dx * dx + dy * dy <= r * r + r * 0.6]
    out = [[False] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            if m[y][x]:
                for dx, dy in offs:
                    if 0 <= y + dy < h and 0 <= x + dx < w:
                        out[y + dy][x + dx] = True
    return out


def logo_canvas():
    S, cx = LOGO_S, LOGO_S // 2
    c = Canvas(S, S)
    rnd = random.Random(5)
    for y in range(S):                       # spray cloud: dense centre, dithered edge
        for x in range(S):
            d = math.hypot(x - cx, y - cx) / 56
            if d < 1 and rnd.random() < 1.15 - d ** 3:
                c.put(x, y, (52, 30, 110) if d < 0.8 else NEON_PURPLE)
    for x, y in ((14, 20), (104, 16), (108, 98), (12, 100), (30, 8), (92, 110)):   # sparkles
        c.put(x, y, NEON_CYAN)
        c.put(x + 1, y, WHITE)
    layers = [("WAVE", 3, (1, -1, 1, 0), 15, [NEON_CYAN, NEON_BLUE]),
              ("CHIP", 3, (-1, 1, 0, 1), 78, [NEON_YELLOW, NEON_ORANGE]),
              ("64", 6, (2, -2), cx - 24, [NEON_PINK, NEON_HOTPINK])]
    for text, cell, offsets, top_y, cols in layers:
        fat = _dil_round(_shift(_word_mask(text, cell, offsets), 0, top_y), 1)
        outline = _dil_round(fat, 2)
        top = min(y for y, row in enumerate(fat) if any(row))
        bot = max(y for y, row in enumerate(fat) if any(row))
        shine = _shift(fat, 1, 1)
        for m, colour in ((_shift(outline, 2, 2), NEON_DARK), (outline, NEON_DARK)):
            for y in range(S):
                for x in range(S):
                    if m[y][x]:
                        c.put(x, y, colour)
        for y in range(S):
            for x in range(S):
                if fat[y][x]:
                    if not shine[y][x]:
                        c.put(x, y, WHITE)          # top-left edge highlight
                    else:
                        c.put(x, y, cols[0] if (y - top) < (bot - top) * 0.55 else cols[1])
    big = Canvas(S * LOGO_K, S * LOGO_K)
    for y in range(big.h):
        big.px[y] = [p for p in c.px[y // LOGO_K] for _ in range(LOGO_K)]
    return big


def blit(dst, src, x, y):
    for yy in range(src.h):
        for xx in range(src.w):
            p = src.px[yy][xx]
            if p[3] > 0:
                dst.put(x + xx, y + yy, p[:3])


# 1.6: the VU meters are two bracket-shaped arcs around the logo, ( logo ),
# 16 boxes each from the bottom up (10 green, 3 yellow, 3 red). meter_level_<l|r>.png
# (17 frames: 0..16 lit) and meter_peak_<l|r>.png (17 frames: 0 = nothing, k = peak
# box k, transparent elsewhere) lie on top of each other (art/patch_tui.py).
# The logo sits in the middle of the free area right of the control column.
METER_FRAMES = 17
METER_OFF = (0x3A, 0x2F, 0x80)
ARC_R_IN, ARC_R_OUT, ARC_DEG, ARC_GAP_DEG = 244, 280, 54.0, 1.6
MASTER_CX = (SLOT_X[0] + SLOT_W + 12 + W - 8) // 2
MASTER_CY = (SLOT_Y[0] + SLOT_Y[3] + SLOT_H) // 2


def meter_box_colour(i):
    return NEON_GREEN if i < 10 else NEON_YELLOW if i < 13 else NEON_RED


def meter_bounds(side):
    """(x, y, w, h) of the arc image; side -1 = left '(' , +1 = right ')'."""
    x_near = int(ARC_R_IN * math.cos(math.radians(ARC_DEG))) - 2
    w = ARC_R_OUT + 2 - x_near + 1
    half = int(ARC_R_OUT * math.sin(math.radians(ARC_DEG))) + 3
    x = MASTER_CX + x_near if side > 0 else MASTER_CX - ARC_R_OUT - 2
    return x, MASTER_CY - half, w, 2 * half


def _arc_box_of(dx, dy):
    """Box index 0..15 (0 = bottom) at offset (dx, dy) from the centre, or -1; plus inner-ness."""
    r = math.hypot(dx, dy)
    if dx <= 0 or not (ARC_R_IN <= r <= ARC_R_OUT):
        return -1, r, 0.0
    a = math.degrees(math.atan2(dy, dx))
    step = 2 * ARC_DEG / 16
    i = int((a + ARC_DEG) // step)
    if not 0 <= i < 16:
        return -1, r, 0.0
    a0 = -ARC_DEG + i * step + ARC_GAP_DEG / 2
    a1 = a0 + step - ARC_GAP_DEG
    if not a0 <= a <= a1:
        return -1, r, 0.0
    return i, r, min(a - a0, a1 - a)


def meter_frames(side, peak):
    x0, y0, w, h = meter_bounds(side)
    cells = []                                       # (x, y, box, edge, centre) per pixel of the arc
    for y in range(h):
        for x in range(w):
            dx, dy = (x0 + x - MASTER_CX) * side, MASTER_CY - (y0 + y)
            i, r, da = _arc_box_of(dx, dy)
            if i >= 0:
                edge = r < ARC_R_IN + 2 or r > ARC_R_OUT - 2
                centre = ARC_R_IN + 8 <= r <= ARC_R_OUT - 8 and da >= 1.2
                cells.append((x, y, i, edge, centre))
    frames = []
    for k in range(METER_FRAMES):
        c = Canvas(w, h)
        for x, y, i, edge, centre in cells:
            if peak:
                if k == 0 or i != k - 1:
                    continue
                col = NEON_DARK if edge else WHITE if centre else meter_box_colour(i)
            else:
                col = NEON_DARK if edge else meter_box_colour(i) if i < k else METER_OFF
            c.put(x, y, col)
        frames.append(c)
    return frames


def master_layout():
    """MASTER page: {side: (x, y, w, h)} of the two meter arcs (patch_tui.py places the strips)."""
    return {-1: meter_bounds(-1), 1: meter_bounds(1)}


def master_background():
    c = background(["SOUND", "", "", ""], [])
    import master_frame                                      # 1.9.6: framed metal plating with engines
    master_frame.paint_into(c)
    lg = logo_canvas()
    blit(c, lg, MASTER_CX - lg.w // 2, MASTER_CY - lg.h // 2)
    for side, t in ((-1, "L"), (1, "R")):
        c.titles.append((MASTER_CX + side * (ARC_R_IN + ARC_R_OUT) // 2, t, 1))
    return c


# ---------------------------------------------------------------------------
# 1.6: live ADSR picture in the scope on ENV+FLT. Four transparent film strips
# on the scope's screen, one zone each: attack (follows Attack, 16 frames),
# decay (follows "Env View D" = decay level * 8 + sustain level, 64 frames),
# sustain (follows Sustain, 16 frames) and release ("Env View R", 64 frames).
# The plugin writes the two view values (8 levels for decay, release and
# sustain, rounded like (v * 7 + 7) / 15 in WaveChip64.cpp).
# ---------------------------------------------------------------------------
SCOPE_P = 4
ENV_W, ENV_H = 328, 126                       # inside the screen; 64 x 126 px stays under 8192
ENV_TOP, ENV_BOT = 6, 118
ENV_ZA, ENV_ZD, ENV_ZS = 76, 160, 224          # zone borders: attack | decay | sustain | release
ENV_GLOW = (40, 120, 60)


def scope_origin():
    """Top-left of the scope sprite as place() puts it (columns 2-3, rows 2-3)."""
    sw, sh = 120 * SCOPE_P, 56 * SCOPE_P
    x0, y0 = SLOT_X[2], SLOT_Y[2]
    w, h = SLOT_X[3] + SLOT_W - x0, SLOT_Y[3] + SLOT_H - y0
    return x0 + (w - sw) // 2, y0 + (h - sh) // 2


def env_bounds():
    ox, oy = scope_origin()
    return ox + 4 * SCOPE_P, oy + 4 * SCOPE_P + 21, ENV_W, ENV_H


def _env_level8(v16):
    return (v16 * 7 + 7) // 15


def _env_y(s8):
    return ENV_BOT - s8 / 7 * (ENV_BOT - ENV_TOP)


def _env_poly(c, pts):
    for glow, rad, col in ((True, 2, ENV_GLOW), (False, 1, NEON_TUBE_ACCENT)):
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
            for k in range(n + 1):
                x = int(round(x0 + (x1 - x0) * k / n))
                y = int(round(y0 + (y1 - y0) * k / n))
                for oy in range(-rad, rad + 1):
                    for ox in range(-rad, rad + 1):
                        if 0 <= x + ox < c.w and 0 <= y + oy < c.h:
                            if not glow or c.px[y + oy][x + ox][3] == 0:
                                c.put(x + ox, y + oy, col)


def _env_fall(x0, y0, x1, y1, steps=24):
    pts = []
    for k in range(steps + 1):
        t = k / steps
        e = (1 - math.exp(-4 * t)) / (1 - math.exp(-4))
        pts.append((x0 + (x1 - x0) * t, y0 + (y1 - y0) * e))
    return pts


def env_attack_frames():
    frames = []
    for a in range(16):
        c = Canvas(ENV_W, ENV_H)
        px = ENV_ZA - 4 - (a / 15) ** 0.6 * (ENV_ZA - 8)     # the rise ends at the zone border
        _env_poly(c, [(2, ENV_BOT), (px, ENV_BOT), (ENV_ZA, ENV_TOP)])
        frames.append(c)
    return frames


def env_decay_frames():
    frames = []
    for d8 in range(8):
        for s8 in range(8):
            c = Canvas(ENV_W, ENV_H)
            sy = _env_y(s8)
            dx = ENV_ZA + 6 + (d8 / 7) ** 0.7 * (ENV_ZD - ENV_ZA - 10)
            _env_poly(c, _env_fall(ENV_ZA, ENV_TOP, dx, sy) + [(ENV_ZD, sy)])
            frames.append(c)
    return frames


def env_sustain_frames():
    frames = []
    for s in range(16):
        c = Canvas(ENV_W, ENV_H)
        sy = _env_y(_env_level8(s))
        _env_poly(c, [(ENV_ZD, sy), (ENV_ZS, sy)])
        frames.append(c)
    return frames


def env_release_frames():
    frames = []
    for r8 in range(8):
        for s8 in range(8):
            c = Canvas(ENV_W, ENV_H)
            sy = _env_y(s8)
            rx = ENV_ZS + 6 + (r8 / 7) ** 0.7 * (ENV_W - ENV_ZS - 12)
            _env_poly(c, _env_fall(ENV_ZS, sy, rx, ENV_BOT) + [(ENV_W - 3, ENV_BOT)])
            frames.append(c)
    return frames


# ---------------------------------------------------------------------------
# 1.3: depth. Light from above (the background darkens downwards in dithered
# steps), a sunken tray behind every Q-Link column, checkered drop shadows
# under titles and pictures, and the blue crumbling into grey pixels at the
# frame. Only plain background pixels are repainted, so pictures stay intact.
# ---------------------------------------------------------------------------
BAYER4 = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]
SHADES = [(84, 68, 170), (72, 57, 154), BLUE, (58, 45, 130), (44, 34, 105)]
TRAY, TRAY_DARK, TRAY_LIGHT = (50, 38, 115), (28, 20, 68), (104, 90, 186)
SHADOW = (34, 26, 80)
GREYBLUE = (70, 66, 110)
TITLE_BAR = (36, 28, 86)


def fill_blue(c, x, y, w, h, col):
    """Paint only where the page still shows plain background blue."""
    b4, col4 = BLUE + (255,), col + (255,)
    for yy in range(max(0, y), min(c.h, y + h)):
        row = c.px[yy]
        for xx in range(max(0, x), min(c.w, x + w)):
            if row[xx] == b4:
                row[xx] = col4


def tray(c, x, y, w, h, t=4):
    fill_blue(c, x, y, w, h, TRAY)
    fill_blue(c, x + t, y, w - 2 * t, t, TRAY_DARK)           # top (corners notched)
    fill_blue(c, x, y + t, t, h - 2 * t, TRAY_DARK)           # left
    fill_blue(c, x + t, y + h - t, w - 2 * t, t, TRAY_LIGHT)  # bottom
    fill_blue(c, x + w - t, y + t, t, h - 2 * t, TRAY_LIGHT)  # right


def decorate(c, used_slots, seed=64):
    b4 = BLUE + (255,)
    orig = [row[:] for row in c.px]
    # sunken trays behind the Q-Link columns that hold controls
    for col in sorted({i % 4 for i in used_slots}):
        y0 = SLOT_Y[0] - 6
        tray(c, SLOT_X[col] - 10, y0, SLOT_W + 20, SLOT_Y[3] + SLOT_H + 8 - y0)
    # light from above: dithered shading, dark title bar, raster line
    P = 4
    for gy in range(0, H, P):
        v = max(0.0, min(1.0, (gy - 40) / (H - 60))) * (len(SHADES) - 1)
        i, fr = int(v), v - int(v)
        for gx in range(0, W, P):
            col = SHADES[min(len(SHADES) - 1, i + (1 if fr > (BAYER4[(gy // P) % 4][(gx // P) % 4] + .5) / 16 else 0))]
            if col != BLUE:
                fill_blue(c, gx, gy, P, P, col)
    fill_blue(c, 0, 0, W, 36, TITLE_BAR)
    for i, x in enumerate(range(0, W, 16)):
        c.rect(x, 36, 16, 4, STRIPES[(i // 2) % len(STRIPES)])
    # checkered drop shadow under everything drawn on the page
    off, s4 = 6, SHADOW + (255,)
    for y in range(42, H - 8):
        for x in range(8, W - 8):
            if orig[y][x] == b4 and orig[y - off][x - off] != b4 and (x // 3 + y // 3) % 2 == 0:
                c.px[y][x] = s4
    # the blue crumbles into light pixels (the old computer's light-blue frame
    # colour and light grey) in a narrow band at the frame, kept clear of the
    # titles (top band 4 px) and of the controls (slots start 23 px in)
    rnd = random.Random(seed)
    soft = {cc + (255,) for cc in SHADES + [BLUE, TRAY, TITLE_BAR, SHADOW]}
    P = 4
    for gy in range(0, H, P):
        for gx in range(0, W, P):
            d_side = min(gx + 2, W - gx - 2, H - gy - 2) - 6
            d_top = gy + 2 - 6
            t = max(1 - d_side / 12, 1 - d_top / 4)
            if t > 0 and rnd.random() < 0.6 * t:
                col = (LBLUE if rnd.random() < 0.6 else LGREY) + (255,)
                for y in range(gy, min(H, gy + P)):
                    row = c.px[y]
                    for x in range(gx, min(W, gx + P)):
                        if row[x] in soft:
                            row[x] = col
    # frame with a few single teeth on the inner edge (not along the titles)
    B = 6
    for x0, y0, w, h in ((0, 0, W, B), (0, H - B, W, B), (0, 0, B, H), (W - B, 0, B, H)):
        c.rect(x0, y0, w, h, LBLUE)
    teeth = [0, 0, 0, 0, 1]
    for x in range(B, W - B, B):
        d = rnd.choice(teeth); c.rect(x, H - B - d * B, B, d * B, LBLUE)
    for y in range(40, H - B, B):
        c.rect(B, y, rnd.choice(teeth) * B, B, LBLUE)
        d = rnd.choice(teeth); c.rect(W - B - d * B, y, d * B, B, LBLUE)
    return c


def page_slots():
    """Page name -> indices of the grid slots that hold a control (from ui.json)."""
    with open(os.path.join(HERE, "..", "ui.json"), encoding="utf-8") as f:
        ui = json.load(f)
    return {p["name"]: [i for i, ctl in enumerate(p["controls"]) if isinstance(ctl, dict)] for p in ui["pages"]}


# ---------------------------------------------------------------------------
# 1.3.5: wildstyle graffiti captions (proposal T3). The MPC can only draw a
# control's name in its own font, so the names are painted into the page
# backgrounds here and patch_tui.py removes the generator's "Name" labels.
# Slanted letters that bounce up and down, pink > orange > yellow bands, a
# black outline, drips and a drop shadow. Each caption sits in the box where
# the generator puts the name label (CAPTION_BOX, offsets inside the slot;
# patch_tui.py checks they still match the generated definitions).
# ---------------------------------------------------------------------------
# 2.3 (SDK 1.2): the generator's fader name label moved up 2 px; the switch captions (art only)
# sit higher so the taller switch buttons (SEG_Y/SEG_H) fit under them
CAPTION_BOX = {"knob": (110, 12, 156, 36), "fader": (15, 6, 135, 34),
               "toggle": (15, 8, 170, 36), "radio": (15, 8, 248, 34)}
RADIO_PARAMS = {"Chip", "Voices", "Filter"}          # n-way switches (radio2/radio4); other switches are toggles
GRAFFITI = [(255, 80, 200), (255, 80, 200), (255, 130, 60), (255, 210, 60), (255, 210, 60), (255, 130, 60)]
GRAFFITI_SHINE, GRAFFITI_SHADOW = (255, 230, 250), (20, 10, 50)


def page_controls():
    """Page name -> [(slot index, parameter name, caption kind)] from ui.json."""
    with open(os.path.join(HERE, "..", "ui.json"), encoding="utf-8") as f:
        ui = json.load(f)
    out = {}
    for p in ui["pages"]:
        lst = []
        for i, ctl in enumerate(p["controls"]):
            if not isinstance(ctl, dict):
                continue
            w = ctl.get("widget", "knob")
            kind = "radio" if ctl["param"] in RAST else "knob" if w == "knob" else "fader" if w == "fader" else \
                   "radio" if ctl["param"] in RADIO_PARAMS else "toggle"
            lst.append((i, ctl["param"], kind))
        out[p["name"]] = lst
    return out


def _mask(w, h):
    return [[False] * w for _ in range(h)]


def _or(a, b):
    return [[x or y for x, y in zip(r1, r2)] for r1, r2 in zip(a, b)]


def _sq_dil(m, r):
    h, w = len(m), len(m[0])
    out = _mask(w, h)
    for y in range(h):
        for x in range(w):
            if m[y][x]:
                for yy in range(max(0, y - r), min(h, y + r + 1)):
                    for xx in range(max(0, x - r), min(w, x + r + 1)):
                        out[yy][xx] = True
    return out


def _bbox(m):
    ys = [y for y, r in enumerate(m) if any(r)]
    xs = [x for r in m for x, v in enumerate(r) if v]
    return min(xs), min(ys), max(xs), max(ys)


def _graffiti_mask(text, cx, cy, w, h):
    """Letters cx px wide and cy px high per font pixel (long names get narrow, not small)."""
    bounce, shear = [0, -2, 1, -1, 2, 0, -2], 0.28
    m = _mask(w, h)
    for i, ch in enumerate(text.upper()):
        by = bounce[i % len(bounce)]
        for gy, row in enumerate(FONT.get(ch, FONT["?"])):
            for gx, bit in enumerate(row):
                if bit != "#":
                    continue
                for yy in range(cy):
                    for xx in range(cx):
                        y = 6 + by + gy * cy + yy
                        x = 6 + (i * 6 + gx) * cx + xx + int(round((7 * cy - (gy * cy + yy)) * shear))
                        if 0 <= y < h and 0 <= x < w:
                            m[y][x] = True
    return m


def graffiti_caption(text, cx, cy=None):
    cy = cy or cx
    w, h = len(text) * 6 * cx + 7 * cy // 3 + 30, 7 * cy + 26
    core = _graffiti_mask(text, cx, cy, w, h)
    if cx >= 3:
        fat = _sq_dil(core, 1)
    elif cy >= 2:                                    # narrow letters: thicken right and down only
        fat = _or(_or(core, _shift(core, 1, 0)), _shift(core, 0, 1))
    else:
        fat = core
    outline = _dil_round(fat, 1)
    if cy >= 2:
        outline = _sq_dil(outline, 1)
    x0, top, x1, bot = _bbox(fat)
    drips = _mask(w, h)                                   # paint running down under some letters
    for k, x in enumerate(range(x0 + 5, x1, 23)):
        ys = [y for y in range(h) if fat[y][x]]
        if not ys:
            continue
        yb, ln = max(ys), 3 + (k * 5) % 7
        for y in range(yb, min(h - 3, yb + ln) + 1):
            drips[y][x] = drips[y][x + 1] = True
    fill = _or(fat, drips)
    edge = _or(outline, _sq_dil(fill, 1))
    shadow = _shift(edge, 2, 2)
    shine = _shift(fat, 1, 1)
    bx0, by0, bx1, by1 = _bbox(_or(edge, shadow))
    c = Canvas(bx1 - bx0 + 1, by1 - by0 + 1)
    span = max(1, bot + 8 - top)
    for y in range(by0, by1 + 1):
        band = GRAFFITI[min(len(GRAFFITI) - 1, max(0, (y - top) * len(GRAFFITI) // span))]
        for x in range(bx0, bx1 + 1):
            col = None
            if fat[y][x] and not shine[y][x]:
                col = GRAFFITI_SHINE
            elif fill[y][x]:
                col = band
            elif edge[y][x]:
                col = BLACK
            elif shadow[y][x]:
                col = GRAFFITI_SHADOW
            if col:
                c.put(x - bx0, y - by0, col)
    return c


# 1.3.6: page titles in thin bubble letters (like the logo, but slimmer so
# they stay readable): white shine, dark 1 px outline and shadow, one neon
# colour pair per column (cyan, pink, yellow, green).
TITLE_COLOURS = [
    [(0x5F, 0xF7, 0xFF), (0x5F, 0xF7, 0xFF), (0x3A, 0x7B, 0xFF)],
    [(0xFF, 0x7F, 0xE8), (0xFF, 0x7F, 0xE8), (0xFF, 0x2E, 0x88)],
    [(0xF8, 0xF0, 0x70), (0xF8, 0xF0, 0x70), (0xFF, 0x9F, 0x1C)],
    [(0x9C, 0xFF, 0x8A), (0x9C, 0xFF, 0x8A), (0x2E, 0xC4, 0x6A)],
]
TITLE_DARK = (30, 10, 60)


def bubble_title(text, cols, cell=3):
    w, h = len(text) * 6 * cell + 24, 7 * cell + 16
    m = _mask(w, h)
    for i, ch in enumerate(text.upper()):
        by = [0, -1, 1, 0][i % 4]
        for gy, row in enumerate(FONT.get(ch, FONT["?"])):
            for gx, bit in enumerate(row):
                if bit == "#":
                    for yy in range(cell):
                        for xx in range(cell):
                            m[6 + by + gy * cell + yy][6 + (i * 6 + gx) * cell + xx] = True
    fat = _or(_or(m, _shift(m, 1, 0)), _shift(m, 0, 1))      # thin: 1 px bolder, right and down
    outline = _sq_dil(fat, 1)
    shadow = _shift(outline, 2, 2)
    shine = _shift(fat, 1, 1)
    _x0, top, _x1, bot = _bbox(fat)
    bx0, by0, bx1, by1 = _bbox(_or(outline, shadow))
    c = Canvas(bx1 - bx0 + 1, by1 - by0 + 1)
    for y in range(by0, by1 + 1):
        band = cols[min(len(cols) - 1, max(0, (y - top) * len(cols) // max(1, bot - top)))]
        for x in range(bx0, bx1 + 1):
            if fat[y][x]:
                c.put(x - bx0, y - by0, WHITE if not shine[y][x] else band)
            elif outline[y][x] or shadow[y][x]:
                c.put(x - bx0, y - by0, TITLE_DARK)
    return c


def draw_titles(c):
    for cx, text, ci in getattr(c, "titles", []):
        cap = bubble_title(text, TITLE_COLOURS[ci % len(TITLE_COLOURS)])
        blit(c, cap, cx - cap.w // 2, 3)
        for side in (-1, 1):                                  # little dashes beside the title
            c.rect(cx + side * (cap.w // 2 + 12) - (12 if side < 0 else 0), 16, 12, 4, LBLUE)
    return c


def finish_page(c, page):
    """Depth, then the bubble titles and the graffiti control names on top.
    1.9.8: every page but MASTER gets the faint metal plating (master_frame.subtle_plates),
    which only shades the plain background colours, never sprites or text."""
    d = decorate(c, page_slots()[page])
    if page != "MASTER":
        import master_frame
        soft = {tuple(cc) for cc in SHADES + [BLUE, TRAY, SHADOW]}
        soft.discard(tuple(TITLE_BAR))
        master_frame.subtle_plates(d, soft, 1.0)
    return draw_captions(draw_titles(d), page)


def draw_captions(c, page):
    """Paints every control's name into its caption box on this page."""
    for slot, name, kind in page_controls()[page]:
        bx, by, bw, bh = CAPTION_BOX[kind]
        cap = None
        for cx, cy in ((3, 3), (2, 3), (2, 2), (1, 2)):
            cap = graffiti_caption(name, cx, cy)
            if cap.w <= bw + 6:
                break
        x = SLOT_X[slot % 4] + bx
        y = SLOT_Y[slot // 4] + by + (bh - cap.h) // 2
        blit(c, cap, x, max(SLOT_Y[slot // 4] + 2, y))
    return c


# Switch captions: the MPC does not show the generator's segment captions, so
# every choice switch gets its own button images with the caption drawn in
# (patch_tui.py points each switch at its images).
def chip_button(text, on):
    c = pixel_button(122, SEG_H, on)
    draw_text_centred(c, 61, (SEG_H - 14) // 2, text, 2, WHITE)
    return c


# Filter type: a pixel curve of what passes (13 x 7 cells, y 0 = top) + a word.
FILTER_CURVES = {
    "off":  [3] * 13,
    "lp":   [3, 3, 3, 3, 3, 3, 2, 3, 4, 5, 6, 6, 6],
    "bp":   [6, 6, 5, 4, 3, 1, 1, 3, 4, 5, 6, 6, 6],
    "hp":   [6, 6, 6, 5, 4, 3, 2, 3, 3, 3, 3, 3, 3],
}
FILTER_WORDS = {"off": "OFF", "lp": "LOW", "bp": "BAND", "hp": "HIGH"}


def filter_button(kind, on):
    c = pixel_button(58, SEG_H, on)
    p, ox, oy = 3, (58 - 13 * 3) // 2, (SEG_H - 40) // 2 + 4   # curve + word block, centred
    colour = WHITE if on else CYAN
    ys = FILTER_CURVES[kind]
    for i, y in enumerate(ys):
        c.cell(i, y, p, colour, ox, oy)
        if i and abs(ys[i - 1] - y) > 1:
            for yy in range(min(y, ys[i - 1]) + 1, max(y, ys[i - 1])):
                c.cell(i, yy, p, colour, ox, oy)
    if kind == "off":   # crossed out
        for i in range(5):
            c.cell(4 + i, 1 + i, p, LRED, ox, oy)
            c.cell(8 - i, 1 + i, p, LRED, ox, oy)
    draw_text_centred(c, 29, oy + 24, FILTER_WORDS[kind], 1, WHITE)
    return c


# 1.9.7: "detent" switches. These parameters have 16 steps that repeat their choices (WaveChip64.cpp
# rastParam), so one small Q-Link turn moves to the next choice. On screen each is an n-way switch:
# a film strip (16 frames, frame k = the button row with the choice of step k lit) under n transparent
# buttons that set the last n steps (patch_tui.py). param -> (button maker(i, on), n, step -> lit button)
RAST_STEPS = 16
SEG_W = {2: 122, 3: 80, 4: 58}                     # tools/gen_ui.py SEGMENTS
SEG_X = {2: [15, 141], 3: [15, 99, 183], 4: [15, 77, 139, 201]}
SEG_Y, SEG_H = 46, 54                                # 2.3: 54 px high for the finger (was 54, 40)


def caption_button(w, text, on):
    c = pixel_button(w, SEG_H, on)
    draw_text_centred(c, w // 2, (SEG_H - 14) // 2, text, 2, WHITE)
    return c


def _onoff(i, on):
    return caption_button(122, ("OFF", "ON")[i], on)


RAST = {
    "Ring Mod":    (_onoff, 2, lambda k: k % 2),
    "Hard Sync":   (_onoff, 2, lambda k: k % 2),
    "Drum Kit":    (_onoff, 2, lambda k: k % 2),
    "Chip":        (lambda i, on: chip_button(("6581", "8580")[i], on), 2, lambda k: k % 2),
    "Voices":      (lambda i, on: chip_button(("3 VOICE", "POLY 8")[i], on), 2, lambda k: k % 2),
    "Filter":      (lambda i, on: filter_button(("off", "lp", "bp", "hp")[i], on), 4, lambda k: k % 4),
    # labels 3, 1, 2, 3, 1 ... (step = old value 1..3); button i shows octave i + 1
    "Arp Octaves": (lambda i, on: caption_button(80, str(i + 1), on), 3, lambda k: (k + 2) % 3),
}


def rast_step(c, n):
    """2.5.2: the step of choice c of n, spread over the 16 steps (src/WaveChip64.cpp rastStep)."""
    want = (c * (RAST_STEPS - 1) + (n - 1) // 2) // (n - 1)
    return min((k for k in range(RAST_STEPS) if k % n == c), key=lambda k: (abs(k - want), k))


def rast_box(n):
    """(x, y, w, h) of the button row inside a slot."""
    return SEG_X[n][0], SEG_Y, SEG_X[n][-1] + SEG_W[n] - SEG_X[n][0], SEG_H


def rast_frames(param):
    make, n, lit = RAST[param]
    x0, _y, w, h = rast_box(n)
    frames = []
    for k in range(RAST_STEPS):
        c = Canvas(w, h)
        for i in range(n):
            blit(c, make(i, i == lit(k)), SEG_X[n][i] - x0, 0)
        frames.append(c)
    return frames


def rast_slug(param):
    return param.lower().replace(" ", "")


DRUM_PADS = {(0, 3): LRED, (1, 3): YELLOW, (2, 3): CYAN, (3, 3): LGREEN,
             (0, 2): ORANGE, (2, 2): PURPLE, (1, 1): CYAN, (3, 0): YELLOW}


# 1.3: the key > drum list is a film strip switched by "Kit Type" (one frame per
# kit, added to the DRUMS tab by patch_tui.py). Names come from src/chip_drums.h.
KEYMAP_X, KEYMAP_Y = SLOT_X[1] + 4, SLOT_Y[0] + 4
KEYMAP_W = SLOT_X[2] + SLOT_W - SLOT_X[1] - 8
KEYMAP_H = SLOT_Y[3] + SLOT_H - SLOT_Y[0] - 8
KEY_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
KEY_COLOURS = [LRED, LRED, YELLOW, YELLOW, YELLOW, LGREEN, CYAN, LGREEN, CYAN, LGREEN, CYAN, PURPLE]
KIT_SIZES = [12, 24, 12, 12, 12, 12, 12, 12, 12]   # Classic, Full, Electro, Arcade, Game FX, Gem, Racer, Halfpipe, Rock (kKitSize in chip_drums.h)


def drum_names():
    import re
    path = os.path.join(os.path.dirname(OUT), "src", "chip_drums.h")
    with open(path, encoding="utf-8") as f:
        names = re.findall(r'^\s*\{ "([^"]+)",', f.read(), re.M)
    assert len(names) == sum(KIT_SIZES), len(names)
    kits, i = [], 0
    for n in KIT_SIZES:
        kits.append(names[i:i + n]); i += n
    return kits


def keymap_frames():
    """One frame per Kit Type. Since 2.4.2 the strip follows "Keymap View": with Kit Type "All" the
    plugin shows the frame of the kit whose octave was played last (no extra frames: memory)."""
    frames = []
    kits = drum_names()
    for kit in kits:
        c = Canvas(KEYMAP_W, KEYMAP_H, DBLUE)
        if len(kit) == 12:   # two columns of six entries
            for i, name in enumerate(kit):
                cx = 20 + (i // 6) * 316
                y = 30 + (i % 6) * 88
                draw_text(c, cx, y, KEY_NAMES[i], 4, WHITE, shadow=BLACK)
                draw_text(c, cx + 70, y + 7, name, 2, KEY_COLOURS[i])
        else:                # Full: kit in the lower octave, percussion in the upper one
            for col, title in enumerate(["LOWER OCTAVE", "UPPER OCTAVE"]):
                draw_text(c, 20 + col * 296, 10, title, 2, LBLUE)
            for i, name in enumerate(kit):
                cx = 20 + (i // 12) * 296
                y = 42 + (i % 12) * 42
                draw_text(c, cx, y, KEY_NAMES[i % 12], 3, WHITE, shadow=BLACK)
                draw_text(c, cx + 54, y + 4, name, 2, KEY_COLOURS[i] if i < 12 else ORANGE)
        frames.append(c)
    return frames


def drum_background():
    c = background(["DRUM KIT", "KEY > DRUM", "", ""], [])
    c.rect(KEYMAP_X, KEYMAP_Y, KEYMAP_W, KEYMAP_H, DBLUE)   # the keymap strip covers this
    # column 3 (1.9.1): the cymbal and snare stands; the drummer itself is animated on top
    import drummer_c64
    blit(c, drummer_c64.back_canvas(), DRUMMER_X, DRUMMER_Y)
    return c


# ---------------------------------------------------------------------------
# Animated drummer on DRUMS (column 3), in place of the pad sampler (1.9; C64
# sprite look since 1.9.1, drawn in drummer_c64.py). The stands are painted into
# the page; four film strips on top, switched by display parameters the plugin
# writes about 25 times a second (triggerDrummer / drummerTick in WaveChip64.cpp):
#   body  (Drummer Body, 10): 0 rest, 1-3 kick, 4-6 hair sway on hand hits, 7-9 yeah
#   arm L (Drummer L, 10):    0 rest, 1-3 tom, 4-6 crash, 7-9 yeah; with the crash cymbal
#   arm R (Drummer R, 10):    0 rest, 1-3 snare, 4-6 hi-hat, 7-9 yeah; with the hi-hat
#   front (Drummer Hits, 8):  floor tom, bass drum, snare; flashes: 1 kick + 2 snare + 4 tom
# ---------------------------------------------------------------------------
DRUMMER_X, DRUMMER_Y = SLOT_X[3] - 18, SLOT_Y[0]   # 1.9.3: 18 px left, centred between keymap and border
DRUMMER_W, DRUMMER_H = SLOT_W, SLOT_Y[3] + SLOT_H - SLOT_Y[0]


def _drummer(fn, *args):
    import drummer_c64
    return getattr(drummer_c64, fn)(*args)


DRUMMER_STRIPS = [("Drummer Body", "drummer_body.png", lambda: _drummer("body_frames")),
                  ("Drummer L", "drummer_arm_l.png", lambda: _drummer("arm_frames", "L")),
                  ("Drummer R", "drummer_arm_r.png", lambda: _drummer("arm_frames", "R")),
                  ("Drummer Hits", "drummer_front.png", lambda: _drummer("front_frames"))]
DRUMMER_FRAMES = {"Drummer Body": 10, "Drummer L": 10, "Drummer R": 10, "Drummer Hits": 8}

# 1.9.2: NUXMAN logo above the drummer (logo_nuxman.py); film strip "Logo Shine",
# 12 frames: 0 at rest, 1-11 a light band sweeping up (the plugin plays it every few seconds)
LOGO_X, LOGO_Y, LOGO_W, LOGO_H, LOGO_FRAMES = DRUMMER_X, SLOT_Y[0] + 2, DRUMMER_W, 150, 12


def logo_shine_frames():
    import logo_nuxman
    return logo_nuxman.logo_frames()


def main():
    print("WaveChip64 pixel art -> assets/")
    write_png(os.path.join(OUT, "knob_uni.png"), knob_frames(False))
    write_png(os.path.join(OUT, "knob_bi.png"), knob_frames(True))
    write_png(os.path.join(OUT, "fader_h_uni.png"), fader_frames(False))
    write_png(os.path.join(OUT, "fader_h_bi.png"), fader_frames(True))
    for param, cname in FADER_COLOURS.items():              # one coloured runner per fader
        write_png(os.path.join(OUT, "fader_%s.png" % param.lower()), fader_frames(False, NEON_RUN[cname], FADER_STEPS.get(param)))
    write_png(os.path.join(OUT, "toggle_on.png"), [toggle(True)])
    write_png(os.path.join(OUT, "toggle_off.png"), [toggle(False)])
    for n, w in ((2, 122), (3, 80), (4, 58)):
        write_png(os.path.join(OUT, "seg%d_on.png" % n), [pixel_button(w, 40, True)])
        write_png(os.path.join(OUT, "seg%d_off.png" % n), [pixel_button(w, 40, False)])

    # Choice switches with their captions in the images (see patch_tui.py SWITCHES)
    for name, text in (("chip6581", "6581"), ("chip8580", "8580"), ("voices3", "3 VOICE"), ("voicespoly", "POLY 8")):
        write_png(os.path.join(OUT, "%s_on.png" % name), [chip_button(text, True)])
        write_png(os.path.join(OUT, "%s_off.png" % name), [chip_button(text, False)])
    for kind in FILTER_CURVES:
        write_png(os.path.join(OUT, "filt%s_on.png" % kind), [filter_button(kind, True)])
        write_png(os.path.join(OUT, "filt%s_off.png" % kind), [filter_button(kind, False)])

    # One big pixel picture per page, in the page's empty slots; then depth (decorate).
    osc = background(["WAVEFORM", "PITCH", "RING & SYNC", "OUTPUT"], [])
    # 1.9.4: the screen of the live dot oscilloscope (wave_scope.py) instead of the old synth picture
    import wave_scope
    blit(osc, wave_scope.screen_canvas(), wave_scope.SCOPE_X, wave_scope.SCOPE_Y)
    write_png(os.path.join(OUT, "bg_osc.png"), [finish_page(osc, "OSC")])

    env = background(["ENVELOPE", "FILTER", "FILTER MOD", "LO-FI"], [])
    place(env, [(styled(scope_sprite(curve=False), "neon"), SCOPE_P)], 2, 3, 2, 3)   # scope; live ADSR on top
    write_png(os.path.join(OUT, "bg_env.png"), [finish_page(env, "ENV+FLT")])

    arp = background(["ARPEGGIO", "VIBRATO", "GROOVE", "CHIP ECHO"], [])   # 1.5: controls instead of a picture
    write_png(os.path.join(OUT, "bg_arp.png"), [finish_page(arp, "ARP+VIB")])
    write_png(os.path.join(OUT, "bg_drums.png"), [finish_page(drum_background(), "DRUMS")])
    write_png(os.path.join(OUT, "keymap.png"), keymap_frames())
    write_png(os.path.join(OUT, "rhythm_pattern.png"), rhythm_pattern_frames())
    write_png(os.path.join(OUT, "rhythm_step.png"), rhythm_step_frames())
    # 1.3: MASTER page with logo and VU meters
    write_png(os.path.join(OUT, "bg_master.png"), [finish_page(master_background(), "MASTER")])
    for side, tag in ((-1, "l"), (1, "r")):                  # 1.6: bracket meters ( logo )
        write_png(os.path.join(OUT, "meter_level_%s.png" % tag), meter_frames(side, False))
        write_png(os.path.join(OUT, "meter_peak_%s.png" % tag), meter_frames(side, True))
    # 1.6: live ADSR picture (ENV+FLT)
    write_png(os.path.join(OUT, "env_attack.png"), env_attack_frames())
    write_png(os.path.join(OUT, "env_decay.png"), env_decay_frames())
    write_png(os.path.join(OUT, "env_sustain.png"), env_sustain_frames())
    write_png(os.path.join(OUT, "env_release.png"), env_release_frames())
    # 1.9: animated drummer (DRUMS)
    for _name, image, make in DRUMMER_STRIPS:
        write_png(os.path.join(OUT, image), make())
    # 1.9.2: NUXMAN logo with shimmer (DRUMS)
    write_png(os.path.join(OUT, "logo_nuxman.png"), logo_shine_frames())
    # 1.9.4: the dash of the live dot oscilloscope (OSC), one strip shared by its 32 columns
    write_png(os.path.join(OUT, "scope_dot.png"), wave_scope.dot_frames())
    # 1.9.6: the glowing engine cores in the MASTER frame (master_frame.py), one strip for all four
    import master_frame
    write_png(os.path.join(OUT, "engine_core.png"), master_frame.core_frames())
    # 1.9.7: detent switches: one 16-frame strip per parameter + transparent tap areas
    for param in RAST:
        write_png(os.path.join(OUT, "rast_%s.png" % rast_slug(param)), rast_frames(param))
    for n, w in SEG_W.items():
        write_png(os.path.join(OUT, "tap%d.png" % n), [Canvas(w, SEG_H)])
    # 2.0: the TRACKER page (tracker_page.py): background, cell pictures, toolbar
    import tracker_page
    write_png(os.path.join(OUT, "bg_tracker.png"), [tracker_page.background()])
    for name, frames in tracker_page.files():
        write_png(os.path.join(OUT, name), frames)
    import help_page   # 2.4.3: HELP mode of the TRACKER page
    for name, frames in help_page.files():
        write_png(os.path.join(OUT, name), frames)
    # 2.2: the INSTR page (instr_page.py)
    import instr_page
    write_png(os.path.join(OUT, "bg_instr.png"), [instr_page.background()])
    for name, frames in instr_page.files():
        write_png(os.path.join(OUT, name), frames)
    import instr_help   # 2.6: HELP mode of the INSTR page
    for name, frames in instr_help.files():
        write_png(os.path.join(OUT, name), frames)
    import sid_page, sid_help, midi_page   # 2.10: the SID page, the file lists, its HELP
    write_png(os.path.join(OUT, "bg_sid.png"), [sid_page.background()])
    for name, frames in sid_page.files() + sid_help.files() + midi_page.files():
        write_png(os.path.join(OUT, name), frames)
    # 2.3: the MPE page in pixel look (mpe_page.py): replaces the SDK's mpe_*.png
    import mpe_page
    for name, frames in mpe_page.files():
        write_png(os.path.join(OUT, name), frames)


if __name__ == "__main__":
    main()

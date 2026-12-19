"""WaveChip64 1.9.4/1.9.5: live dot oscilloscope on the OSC page (replaces the synthesizer picture).

The green scope screen (bezel, screen, graticule) is painted into bg_osc.png. On top sit 64 narrow
columns; each is the same film strip "scope_dot.png" with SCOPE_LEVELS frames (frame k = a short
glowing dash at height k, 0 = bottom, SCOPE_LEVELS // 2 = centre line) and is switched by its own
display parameter "Scope 1" .. "Scope 64" (33-64 added in 1.9.5). The plugin fills those 25 times a second from its own
output (scopeTick in WaveChip64.cpp): two periods of the lowest sounding note, triggered on that
voice's oscillator phase so a held note stands still, scaled like a scope's auto-set.

(1.9.3 had a picture of the selected waveform here; that strip and its "Wave View" parameter are
no longer used.)
make_pixel_art.py imports this lazily (it needs make_pixel_art's Canvas and colours)."""
import make_pixel_art as a

SCOPE_X, SCOPE_Y = a.SLOT_X[1], a.SLOT_Y[3]
SCOPE_W, SCOPE_H = a.SLOT_X[2] + a.SLOT_W - a.SLOT_X[1], a.SLOT_H
SCOPE_COLS, SCOPE_LEVELS = 64, 25          # 32 x 17 in 1.9.4

P = 3
CW, CH = SCOPE_W // P, SCOPE_H // P
OX, OY = (SCOPE_W - CW * P) // 2, (SCOPE_H - CH * P) // 2
SCREEN, GRID, BEZEL, TRACE, GLOW = (6, 18, 14), (18, 52, 36), (64, 49, 141), (148, 255, 160), (40, 120, 70)

# the columns: SCOPE_COLS x COL_W px, centred in the screen's inner area
_INNER_X0, _INNER_W = OX + 3 * P, (CW - 6) * P
COL_W = _INNER_W // SCOPE_COLS
COL_X0 = _INNER_X0 + (_INNER_W - COL_W * SCOPE_COLS) // 2       # relative to SCOPE_X
DOT_TOP, DOT_BOT = OY + 4 * P, OY + (CH - 5) * P                 # y of the highest / lowest dash


def column_x(i):
    """Page x of column i."""
    return SCOPE_X + COL_X0 + i * COL_W


def _cell(c, x, y, col):
    c.rect(OX + x * P, OY + y * P, P, P, col)


def screen_canvas():
    """Bezel, dark screen and dotted graticule (static, painted into the page background)."""
    c = a.Canvas(SCOPE_W, SCOPE_H)
    c.rect(0, 0, SCOPE_W, SCOPE_H, BEZEL)
    c.rect(OX + P, OY + P, (CW - 2) * P, (CH - 2) * P, SCREEN)
    for x in range(2, CW - 2):
        for y in range(2, CH - 2):
            if (x - 2) % 24 == 0 and y % 2 == 0 or (y - 2) % 8 == 0 and x % 3 == 0:
                _cell(c, x, y, GRID)
    return c


def dot_frames():
    """SCOPE_LEVELS frames, COL_W x SCOPE_H: a short glowing dash at each height."""
    frames = []
    for k in range(SCOPE_LEVELS):
        c = a.Canvas(COL_W, SCOPE_H)
        y = int(round(DOT_BOT - (DOT_BOT - DOT_TOP) * k / (SCOPE_LEVELS - 1)))
        c.rect(0, y - 4, COL_W, 9, GLOW)
        c.rect(1, y - 2, COL_W - 2, 5, TRACE)
        frames.append(c)
    return frames

"""WaveChip64 2.3: the MPE page in the plugin's pixel look (proposal B).

The SDK generates the MPE settings page (tools/gen_ui.py) with its own graphics, mpe_*.png. This
module draws pixel-art files with the same names and sizes; make_pixel_art.main() writes them to
assets/, and build.py copies assets/ over the kit, so they replace the SDK's look. The layout, the
parameters and the MPC-font labels (Channels, Press, Depth ...) stay as generated. patch_tui.py
removes the three headings in MPC font and shows the painted ones instead: the title "MPE"
(mpe_title.png on the page) and "MIDI SETTINGS" / "PERFORMANCE" (painted into mpe_panel.png).

Sizes from tools/make_ui_kit.py: panel 1260 x 538 (page x 10, y 80), back 76 x 76, switch 88 x 44,
lock 205 x 54, zonebox 480 x 124, zonev 464 x 54, menubox 696 x 58, field 588 x 58, chevron 24 x 14,
rule 1200 x 2, depth_bi 180 x 48 x 127 frames, dim_settings 1258 x 474, dim_block 588 x 122,
open 120 x 32, led 16 x 16 x 2 frames (0 = off, 1 = on).
"""
import make_pixel_art as a

PANEL_X, PANEL_Y, PANEL_W, PANEL_H = 10, 80, 1260, 538
# heading positions on the page (the generated labels they replace)
HEAD_MIDI_Y, HEAD_PERF_Y, HEAD_H = 86, 286, 50
TITLE_BOUNDS = (92, 0, 400, 76)

SCREEN = (22, 16, 56)          # tracker screen
INSIDE = (40, 30, 95)          # panel inside (a.DBLUE)
SCAN = (36, 27, 86)            # faint scanlines


def box(w, h, fill=SCREEN, edge=a.LBLUE, b=2):
    c = a.Canvas(w, h)
    c.rect(0, 0, w, h, edge)
    c.rect(b, b, w - 2 * b, h - 2 * b, fill)
    return c


def stripe_bar(w, h):
    """The plugin's loading-stripe colours in 8 long, even bands (calm, not dashed)."""
    c = a.Canvas(w, h)
    n = len(a.STRIPES)
    for i in range(n):
        x0, x1 = i * w // n, (i + 1) * w // n
        c.rect(x0, 0, x1 - x0, h, a.STRIPES[i])
    return c


def panel():
    w, h, P = PANEL_W, PANEL_H, 6
    page = a.Canvas(a.W, a.H, INSIDE)               # plates are laid out in page coordinates
    for y in range(0, a.H, 4):
        page.rect(0, y, a.W, 1, SCAN)
    import master_frame
    master_frame.subtle_plates(page, {INSIDE, SCAN}, 1.0)
    c = a.Canvas(w, h, a.LBLUE)                     # light-blue frame, like the C64 border
    for y in range(P, h - P):
        c.px[y][P:w - P] = page.px[PANEL_Y + y][PANEL_X + P:PANEL_X + w - P]
    a.blit(c, stripe_bar(w - 2 * P, 3), P, P)
    t1 = a.bubble_title("MIDI SETTINGS", [a.CYAN, (58, 123, 255)])
    a.blit(c, t1, 30, HEAD_MIDI_Y - PANEL_Y + (HEAD_H - t1.h) // 2)
    t2 = a.bubble_title("PERFORMANCE", [(255, 79, 216), (255, 46, 136)])
    a.blit(c, t2, 30, HEAD_PERF_Y - PANEL_Y + (HEAD_H - t2.h) // 2)
    return c


def title():
    t = a.bubble_title("MPE", [(255, 210, 60), (255, 130, 60)], cell=5)
    c = a.Canvas(TITLE_BOUNDS[2], TITLE_BOUNDS[3])
    a.blit(c, t, 4, (TITLE_BOUNDS[3] - t.h) // 2)
    return c


def back():
    """Round pixel button (a circle of 4 px cells) with a white arrow pointing left."""
    S, P = 76, 4
    c = a.Canvas(S, S)
    r = S / 2
    for gy in range(S // P):
        for gx in range(S // P):
            d = ((gx + 0.5) * P - r) ** 2 + ((gy + 0.5) * P - r) ** 2
            if d <= (r - 1) ** 2:
                c.cell(gx, gy, P, a.LBLUE if d > (r - 1 - P) ** 2 else a.DBLUE)
    cx, cy = 34, 38
    for k in range(9):                              # arrow head
        c.rect(cx - 12 + k * 2, cy - k * 2 // 2 - 1, 2, k * 2 + 2, a.WHITE)
    c.rect(cx - 2, cy - 3, 18, 6, a.WHITE)         # shaft
    return c


def switch(on):
    c = a.Canvas(88, 44)
    t = a.toggle(on)                                # the plugin's own toggle (64 x 32), centred
    a.blit(c, t, (88 - t.w) // 2, (44 - t.h) // 2)
    return c


def lock(on):
    c = a.pixel_button(205, 54, on)
    x, y = 166, 13                                  # pixel padlock, shackle open when off
    col = a.WHITE if on else a.CYAN
    c.rect(x + 3, y, 14, 3, col)
    c.rect(x + 3, y, 3, 12 if on else 7, col)
    c.rect(x + 14, y, 3, 12, col)
    c.rect(x, y + 11, 20, 16, col)
    c.rect(x + 8, y + 16, 4, 6, a.BLUE if on else a.DBLUE)
    return c


def chevron():
    c = a.Canvas(24, 14)
    for k in range(6):
        c.rect(2 + 2 * k, 2 + 2 * k, 20 - 4 * k, 2, a.CYAN)
    return c


def depth_frames(n=127):
    """Bipolar depth slider: a loading-stripe bar from the centre to the handle."""
    frames = []
    w, h = 180, 48
    mid = w // 2
    for f in range(n):
        c = a.Canvas(w, h)
        c.rect(0, 16, w, 16, a.LBLUE)
        c.rect(2, 18, w - 4, 12, SCREEN)
        pos = 6 + int((w - 12) * f / (n - 1))
        lo, hi = sorted((mid, pos))
        x, i = lo, 0
        while x < hi:
            c.rect(x, 19, min(8, hi - x), 10, a.STRIPES[i % len(a.STRIPES)])
            x += 8; i += 1
        c.rect(mid - 1, 12, 2, 24, a.LGREY)         # centre mark
        c.rect(pos - 5, 8, 10, 32, a.WHITE)         # handle
        c.rect(pos - 3, 10, 6, 28, a.LBLUE)
        frames.append(c)
    return frames


def dim(w, h):
    """Checker dither: the retro way to show "disabled"."""
    c = a.Canvas(w, h)
    for y in range(h):
        for x in range(y % 2, w, 2):
            c.px[y][x] = (10, 8, 30, 200)
    return c


def open_button():
    """The MPE button on MASTER: just the plate; the SDK draws the lamp and the caption "MPE" over it."""
    return a.pixel_button(120, 32, False, P=4)


def led():
    off = a.Canvas(16, 16)
    off.rect(3, 3, 10, 10, a.DGREY); off.rect(5, 5, 4, 4, a.GREY)
    on = a.Canvas(16, 16)
    on.rect(2, 2, 12, 12, (60, 120, 40)); on.rect(3, 3, 10, 10, a.LGREEN); on.rect(5, 5, 4, 4, a.WHITE)
    return [off, on]


# ---- 2.3 MPE monitor (display parameters MPE Mon Ch / Press / Slide, 17 frames each) ----------
# page coordinates; below the Depth rows, above the panel's bottom edge
MON_BOX = (40, 536, 1200, 66)
MON_CH = (52, 545, 300, 48)
MON_PRESS = (372, 545, 420, 48)
MON_SLIDE = (812, 545, 420, 48)
AMBER = (255, 190, 60)


def monitor_box():
    w, h = MON_BOX[2], MON_BOX[3]
    c = box(w, h)
    a.draw_text(c, w - a.text_width("MONITOR", 1) - 10, 4, "MONITOR", 1, a.LBLUE)
    return c


def mon_channel_frames():
    """0 = no note (grey lamp, "--"); 1 = ordinary MIDI channel 1 (amber); 2..16 = MPE note channel (green)."""
    frames = []
    w, h = MON_CH[2], MON_CH[3]
    for f in range(17):
        c = a.Canvas(w, h)
        col = a.DGREY if f == 0 else (AMBER if f == 1 else a.LGREEN)
        c.rect(4, 12, 24, 24, (10, 8, 30))
        c.rect(6, 14, 20, 20, col)
        if f:
            c.rect(10, 18, 6, 6, a.WHITE)
        text = "NOTE CH --" if f == 0 else "NOTE CH %d" % f
        a.draw_text(c, 40, (h - 14) // 2, text, 2, a.WHITE if f else a.LGREY)
        frames.append(c)
    return frames


def mon_bar_frames(label, slide):
    """A 16-box bar. Press: frame = lit boxes. Slide: frame 0 = no CC 74 seen ("--"), 1..16 = position."""
    frames = []
    w, h = MON_PRESS[2], MON_PRESS[3]
    x0, bw, gap = 104, 17, 3
    for f in range(17):
        c = a.Canvas(w, h)
        a.draw_text(c, 4, (h - 14) // 2, label, 2, a.WHITE)
        for k in range(16):
            x = x0 + k * (bw + gap)
            c.rect(x, 10, bw, 28, (10, 8, 30))
            if slide:
                lit = f > 0 and k == f - 1
            else:
                lit = k < f
            c.rect(x + 2, 12, bw - 4, 24, a.STRIPES[k * len(a.STRIPES) // 16] if lit else SCREEN)
        if slide and f == 0:
            a.draw_text(c, x0 + 8 * (bw + gap) - 10, (h - 14) // 2, "--", 2, a.LGREY)
        frames.append(c)
    return frames


def files():
    """(file name, frames) for make_pixel_art.main()."""
    return [
        ("mpe_panel.png", [panel()]),
        ("mpe_title.png", [title()]),
        ("mpe_back.png", [back()]),
        ("mpe_switch_on.png", [switch(True)]), ("mpe_switch_off.png", [switch(False)]),
        ("mpe_lock_on.png", [lock(True)]), ("mpe_lock_off.png", [lock(False)]),
        ("mpe_zonebox.png", [box(480, 124)]),
        ("mpe_zonev_on.png", [a.pixel_button(464, 54, True)]), ("mpe_zonev_off.png", [a.pixel_button(464, 54, False)]),
        ("mpe_menubox.png", [box(696, 58)]), ("mpe_field.png", [box(588, 58)]),
        ("mpe_chevron.png", [chevron()]),
        ("mpe_rule.png", [stripe_bar(1200, 2)]),
        ("mpe_depth_bi.png", depth_frames()),
        ("mpe_dim_settings.png", [dim(1258, 474)]), ("mpe_dim_block.png", [dim(588, 122)]),
        ("mpe_open_off.png", [open_button()]),
        ("mpe_led.png", led()),
        ("mpemon_box.png", [monitor_box()]),
        ("mpemon_ch.png", mon_channel_frames()),
        ("mpemon_press.png", mon_bar_frames("PRESS", False)),
        ("mpemon_slide.png", mon_bar_frames("SLIDE", True)),
    ]

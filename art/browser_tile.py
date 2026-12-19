#!/usr/bin/env python3
"""browser_tile.py - WaveChip64 2.3: Sounds mode tile and Track Edit icon (docs/plugin-images.md).

Both use the MASTER page's own art: the tile is the metal panel of the MASTER background between
its purple side frames, with the WAVE 64 CHIP logo (make_pixel_art.logo_canvas) pasted sharp, at
its native 1x pixels, in the middle. The logo carries the plugin name, so the tile needs no text.
The top-right corner stays clear for the MPC's MPE badge. The icon is the logo's "64" cut to a
circle with the white Track Edit arrow (tools/skin_art.track_edit_icon).

Run after make_pixel_art.py (it reads assets/bg_master.png); needs Pillow:
    python plugins/WaveChip64/art/browser_tile.py
Writes browser_images/soundsmode.png (270 x 110) and browser_images/trackedit.png (64 x 64).
"""
import os
import sys

from PIL import Image, ImageDraw, ImageEnhance

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, ".."))
ROOT = os.path.normpath(os.path.join(PROJECT, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import make_pixel_art as art  # noqa: E402
import skin_art  # noqa: E402

TILE_W, TILE_H = 270, 110
# Crop of bg_master.png (1280 x 628) in the tile's 270:110 shape: both purple side frames, the logo
# in the middle (the logo is drawn 4x there, centred near x 792, y 318).
CROP_X, CROP_W = 300, 980
CROP_H = CROP_W * TILE_H // TILE_W
CROP_Y = 318 - CROP_H // 2
LOGO_CENTRE = (135, 55)          # where the logo's centre lands on the tile


def logo_1x():
    """The logo at its native 120 x 120 pixels (logo_canvas() draws it blown up LOGO_K times)."""
    big = art.logo_canvas()
    k, s = art.LOGO_K, art.LOGO_S
    img = Image.new("RGBA", (s, s))
    img.putdata([big.px[y * k][x * k] for y in range(s) for x in range(s)])
    return img


def rounded(img, r=4):
    mask = Image.new("L", img.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, img.width - 1, img.height - 1), radius=r, fill=255)
    out = img.copy()
    out.putalpha(mask)
    return out


def master_panel():
    """The MASTER background (frame, plates, engines) WITHOUT the logo, so the sharp logo on the tile
    has no blurred copy of itself underneath (2.3: the first tile showed the logo twice)."""
    import master_frame
    c = art.background(["SOUND", "", "", ""], [])
    master_frame.paint_into(c)
    img = Image.frombytes("RGBA", (c.w, c.h), b"".join(c.rows()))
    return img


def main():
    bg = master_panel()
    tile = bg.crop((CROP_X, CROP_Y, CROP_X + CROP_W, CROP_Y + CROP_H)).resize((TILE_W, TILE_H), Image.LANCZOS)
    tile = ImageEnhance.Brightness(tile).enhance(0.8)      # calm the panel behind the logo
    logo = logo_1x()
    tile.alpha_composite(logo, (LOGO_CENTRE[0] - logo.width // 2, LOGO_CENTRE[1] - logo.height // 2))
    tile = rounded(tile)
    out_dir = os.path.join(PROJECT, "browser_images")
    os.makedirs(out_dir, exist_ok=True)
    tile.save(os.path.join(out_dir, "soundsmode.png"), optimize=True)

    # Icon: the "64" of the logo, on the logo's own spray cloud
    _img, info = skin_art.track_edit_icon(logo, os.path.join(out_dir, "trackedit.png"), focus=(0.5, 0.5), zoom=1.6)
    print("wrote browser_images/soundsmode.png (%d x %d) and trackedit.png (arrow glow: %s, edge ok: %s)"
          % (TILE_W, TILE_H, info["glow"], info["edge_ok"]))


if __name__ == "__main__":
    main()

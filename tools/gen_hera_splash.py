#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""HERA's power-on picture (after DUO's tools/gen_duo_splash.py): white panel printing on black, the name, a small panel of
four of the 106's sections with their sliders, and a keyboard.
   python3 tools/gen_hera_splash.py   ->  assets/hera-splash.png (the picture, 960 x 960) and firmware/src/duo_splash.h

The header holds the 240 x 240 picture in 16 colours (RGB565) and run-length coded, one byte a run:
colour = b & 15, length = (b >> 4) + 1 (1..16). The firmware draws the version over the bottom right (da_splash)."""
import math, pathlib
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
S = 4                                   # drawn at 4x, then reduced: the lines anti-aliased
W = 240 * S
BG = (12, 12, 12)                       # the DUO screens' panel black
INK = (238, 238, 234)                   # the silkscreen white
DIM = (140, 140, 136)
LED = (226, 40, 32)
FONT = ROOT / "assets" / "fonts" / "InterTight[wght].ttf"


def font(px, weight):
    f = ImageFont.truetype(str(FONT), px * S)
    f.set_variation_by_axes([weight])
    return f


def spaced(d, cx, y, text, f, fill, track):
    """text centred on cx, letter-spaced by track (screen pixels)"""
    ws = [d.textlength(c, font=f) for c in text]
    total = sum(ws) + track * S * (len(text) - 1)
    x = cx * S - total / 2
    for c, w in zip(text, ws):
        d.text((x, y * S), c, font=f, fill=fill)
        x += w + track * S


def box(d, x, y, w, h, title=None, f=None):
    """a section: a white line with rounded corners, its name in a gap in the top line"""
    d.rounded_rectangle([x * S, y * S, (x + w) * S, (y + h) * S], radius=3 * S, outline=INK, width=S)
    if title:
        tw = d.textlength(title, font=f)
        cx = (x + w / 2) * S
        d.rectangle([cx - tw / 2 - 2 * S, y * S - S, cx + tw / 2 + 2 * S, y * S + S], fill=BG)
        bb = d.textbbox((0, 0), title, font=f)
        d.text((cx - tw / 2, y * S - (bb[1] + bb[3]) / 2), title, font=f, fill=INK)


def knob(d, cx, cy, r, turn):
    """a black cap with its rim and white line, a ring of dial dots; turn 0..1 over 270 degrees"""
    for k in range(11):
        a = math.radians(-135 + 27 * k)
        px, py = cx + math.sin(a) * (r + 2.6), cy - math.cos(a) * (r + 2.6)
        d.ellipse([(px - 0.45) * S, (py - 0.45) * S, (px + 0.45) * S, (py + 0.45) * S], fill=INK)
    d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=(30, 30, 29), outline=(110, 110, 106), width=S // 2 + 1)
    a = math.radians(-135 + 270 * turn)
    d.line([((cx + math.sin(a) * r * 0.2) * S, (cy - math.cos(a) * r * 0.2) * S),
            ((cx + math.sin(a) * r * 0.85) * S, (cy - math.cos(a) * r * 0.85) * S)], fill=INK, width=int(S * 1.2))


def paddle(d, cx, y, on):
    d.rectangle([(cx - 2.5) * S, y * S, (cx + 2.5) * S, (y + 8) * S], outline=INK, width=S // 2 + 1)
    yy = y + 1.5 if on else y + 4.5
    d.rectangle([(cx - 1.5) * S, yy * S, (cx + 1.5) * S, (yy + 2) * S], fill=INK)


def slider(d, cx, y0, h, pos):
    """a slider as the 106's: its slot, a white cap at pos (0 bottom .. 1 top)"""
    d.rectangle([(cx - 0.6) * S, y0 * S, (cx + 0.6) * S, (y0 + h) * S], fill=DIM)
    yc = y0 + h * (1 - pos)
    d.rectangle([(cx - 2.6) * S, (yc - 1.4) * S, (cx + 2.6) * S, (yc + 1.4) * S], fill=INK)


def draw():
    im = Image.new("RGB", (W, W), BG)
    d = ImageDraw.Draw(im)
    # the name, and what it is
    spaced(d, 120, 22, "HERA", font(54, 800), INK, 6)
    spaced(d, 120, 88, "SIX-VOICE POLYPHONIC SYNTHESIZER", font(8, 600), DIM, 1.3)
    # the panel: four of its sections in a row, their sliders
    ft = font(5, 700)
    secs = [("LFO", 14, 30, [0.5, 0.2]), ("DCO", 48, 58, [0.0, 0.45, 0.7, 0.1]), ("VCF", 110, 62, [0.55, 0.3, 0.6, 0.0, 0.8]),
            ("ENV", 176, 50, [0.15, 0.5, 0.75, 0.4])]
    for name, x, w, pos in secs:
        box(d, x, 112, w, 38, name, ft)
        for i, p in enumerate(pos):
            slider(d, x + w * (i + 1) / (len(pos) + 1), 118, 26, p)
    # the keyboard: two octaves and a C, white keys outlined, the black keys solid
    kx, ky, kw, kh, n = 14, 158, 212, 40, 15
    ww = kw / n
    for i in range(n):
        d.rectangle([(kx + i * ww) * S, ky * S, (kx + (i + 1) * ww) * S, (ky + kh) * S], fill=INK, outline=BG, width=S)
    for i in range(n - 1):
        if i % 7 in (0, 1, 3, 4, 5):
            bx = kx + (i + 1) * ww
            d.rectangle([(bx - ww * 0.32) * S, ky * S, (bx + ww * 0.32) * S, (ky + kh * 0.6) * S], fill=BG)
    d.rectangle([kx * S, (ky - 2) * S, (kx + kw) * S, ky * S], fill=BG)
    # the credit (the version: the firmware's, bottom right)
    d.text((10 * S, 218 * S), "on DUO and FMini-1", font=font(8, 500), fill=DIM)
    return im


def rle(px):
    out, i = [], 0
    while i < len(px):
        c, n = px[i], 1
        while n < 16 and i + n < len(px) and px[i + n] == c:
            n += 1
        out.append((n - 1) << 4 | c)
        i += n
    return out


def main():
    big = draw()
    big.save(ROOT / "assets" / "hera-splash.png")
    sm = big.resize((240, 240), Image.LANCZOS)
    ramp = [tuple(round(BG[c] + (INK[c] - BG[c]) * k / 14) for c in range(3)) for k in range(15)]   # 15 greys, BG .. INK
    pim = Image.new("P", (1, 1))
    pim.putpalette([v for col in ramp + [LED] for v in col] * 16)             # and the LED's red
    q = sm.quantize(palette=pim, dither=Image.NONE)
    pal = q.getpalette()[:48]
    pal565 = [((pal[3 * i] & 0xF8) << 8) | ((pal[3 * i + 1] & 0xFC) << 3) | (pal[3 * i + 2] >> 3) for i in range(16)]
    data = rle(list(q.tobytes()))
    L = ["/* SPDX-License-Identifier: GPL-3.0-only",
         " * Generated by tools/gen_hera_splash.py (assets/hera-splash.png; do not edit by hand): HERA's power-on picture,",
         " * 240 x 240 in 16 colours, run-length coded: a byte a run, colour = b & 15, length = (b >> 4) + 1. */",
         "static const uint16_t DUO_SPLASH_PAL[16] = {" + ", ".join("0x%04X" % c for c in pal565) + "};",
         "static const uint8_t DUO_SPLASH[%d] = {" % len(data)]
    L += ["    " + ",".join(str(b) for b in data[i:i + 40]) + "," for i in range(0, len(data), 40)]
    L += ["};", ""]
    (ROOT / "firmware" / "src" / "duo_splash.h").write_text("\n".join(L))
    print("wrote assets/hera-splash.png and firmware/src/duo_splash.h:", len(data), "bytes")


if __name__ == "__main__":
    main()

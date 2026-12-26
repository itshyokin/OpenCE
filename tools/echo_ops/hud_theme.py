#!/usr/bin/env python3
"""Draws the pictures of Echo Ops' HUD (port/linux/game/echo_hud.c): the
helmet's edge, the visor's lines, the shield, health, motion tracker, grenades
and numbers. Run it again after changing it:

    python3 tools/echo_ops/hud_theme.py

It needs cairocffi, Pillow and NumPy. The shapes are its own; they are white,
for the game to color. The weapons' schematics are not here: the game draws
them from the weapons' own models."""
import math
from pathlib import Path

import cairocffi as cairo
import numpy as np
from PIL import Image, ImageFilter, ImageFont, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "port/assets/menus/ce/port/echo"
FONT = ROOT / "port/assets/fonts/Overpass-750.ttf"


class Canvas:
    """an alpha picture `size` pixels, in units `units` across it"""

    def __init__(self, size, units, origin=(0, 0)):
        self.size = size
        self.surface = cairo.ImageSurface(cairo.FORMAT_A8, *size)
        self.c = cairo.Context(self.surface)
        self.c.scale(size[0] / units[0], size[1] / units[1])
        self.c.translate(-origin[0], -origin[1])

    def path(self, points, closed):
        self.c.new_path()
        for point in points:
            self.c.line_to(*point)
        if closed:
            self.c.close_path()

    def line(self, points, width, alpha=1.0, closed=False):
        self.path(points, closed)
        self.c.set_line_width(width)
        self.c.set_line_join(cairo.LINE_JOIN_MITER)
        self.c.set_source_rgba(1, 1, 1, alpha)
        self.c.stroke()

    def fill(self, points, alpha=1.0):
        self.path(points, True)
        self.c.set_source_rgba(1, 1, 1, alpha)
        self.c.fill()

    def ring(self, x, y, r, width, alpha=1.0, start=0, end=2 * math.pi):
        self.c.new_path()
        self.c.arc(x, y, r, start, end)
        self.c.set_line_width(width)
        self.c.set_source_rgba(1, 1, 1, alpha)
        self.c.stroke()

    def disc(self, x, y, r, alpha=1.0):
        self.c.new_path()
        self.c.arc(x, y, r, 0, 2 * math.pi)
        self.c.set_source_rgba(1, 1, 1, alpha)
        self.c.fill()

    def alpha(self):
        self.surface.flush()
        w, h = self.size
        return np.frombuffer(bytes(self.surface.get_data()), np.uint8).reshape(h, -1)[:, :w].copy()


def blurred(alpha, radius):
    return np.asarray(Image.fromarray(alpha).filter(ImageFilter.GaussianBlur(radius)))


def glowing(alpha, radius, strength):
    """its lines, with light around them"""
    glow = blurred(alpha, radius).astype(np.float32) * strength
    return np.clip(np.maximum(alpha, alpha * .75 + glow), 0, 255).astype(np.uint8)


def save(name, alpha, color=(255, 255, 255)):
    picture = np.empty(alpha.shape + (4,), np.uint8)
    picture[..., :3] = color
    picture[..., 3] = alpha
    OUT.mkdir(parents=True, exist_ok=True)
    Image.fromarray(picture).save(OUT / f"{name}__0.png")


# ---------- the shield and the health under it: units from the middle, down
# from the top of a box of 256 by 64

S, HALF, SLANT, TOP, BOTTOM = 4, 106, 10, 6, 23
BAY, BAY_SLANT, HEALTH_TOP, HEALTH_BOTTOM = 62, 7, 18, 28


def shield(inset=0.0):
    """a bar with pointed ends, and a bay in its underside for the health"""
    i = inset
    y = (TOP + BOTTOM) / 2 + 3
    return [(-HALF + i * 1.6, y), (-HALF + SLANT + i * .6, TOP + i), (HALF - SLANT - i * .6, TOP + i), (HALF - i * 1.6, y),
            (HALF - SLANT + 3 - i * .8, BOTTOM - i), (BAY + 6 + i * .4, BOTTOM - i), (BAY + i * .4, HEALTH_TOP - 3 - i),
            (-BAY - i * .4, HEALTH_TOP - 3 - i), (-BAY - 6 - i * .4, BOTTOM - i), (-HALF + SLANT - 3 + i * .8, BOTTOM - i)]


def health(inset=0.0):
    i = inset
    return [(-BAY + 3 + i, HEALTH_TOP + i), (BAY - 3 - i, HEALTH_TOP + i), (BAY + 3 - i * 1.4, HEALTH_BOTTOM - i),
            (-BAY - 3 + i * 1.4, HEALTH_BOTTOM - i)]


def bar():
    return Canvas((256 * S, 64 * S), (256, 64), (-128, 0))


def bars():
    c = bar()
    c.fill(shield(), .34)
    c.fill(health(), .40)
    save("hud_shield_back", c.alpha(), (10, 26, 48))

    c = bar()
    c.fill(shield(1.6))
    glass = c.alpha().astype(np.float32)
    y = np.arange(64 * S)[:, None] / S
    shine = np.interp(y, [TOP, TOP + 2, TOP + 6, 15, BOTTOM], [1, .95, .62, .52, .80])
    save("hud_shield_fill", (glass * shine).astype(np.uint8))

    c = bar()
    c.fill(health(1.4))
    shine = np.interp(y, [HEALTH_TOP, HEALTH_TOP + 3, HEALTH_BOTTOM], [.95, .70, .85])
    # (its steps)
    for i in range(1, 8):
        x = -BAY + i * 2 * BAY / 8
        c.c.set_operator(cairo.OPERATOR_DEST_OUT)
        c.line([(x - .8, HEALTH_TOP), (x + .8 if x > 0 else x - 2.4, HEALTH_BOTTOM)], .7, .55)
    save("hud_health_fill", (c.alpha() * shine).astype(np.uint8))

    c = bar()
    c.line(shield(), 1.1, .95, True)
    c.line(health(), .8, .75, True)
    for side in (-1, 1):
        c.line([(side * (HALF + 3), 11), (side * (HALF + 7), 17.5), (side * (HALF + 2), 25)], 1.0, .55)
    save("hud_shield_frame", glowing(c.alpha(), 7, .8))


# ---------- the visor: its left half, 426 by 480 units (the right mirrors it)

def visor():
    k, w = 1200, 426.5
    c = Canvas((1024, 1024), (w, 480))
    main = [(108, -4), (133, 34), (296, 52), (313, 21), (w + 4, 21)]
    c.line(main, 1.3, .62)
    c.line([(104, -4), (129, 38), (225, 48.6)], .8, .26)
    low = [(-4, 477), (150, 441), (276, 454), (314, 426), (w + 4, 426)]
    c.line(low, 1.3, .60)
    c.line([(160, 438), (274, 449.6), (300, 430.5)], .8, .24)
    c.fill([(150, 436.4), (155, 441), (150, 445.6), (145, 441)], .5)
    # (the curve of the glass)
    c.line([(-4, 96), (64, 104), (176, 121)], .9, .24)
    c.line([(176, 121), (238, 124)], .9, .10)
    c.line([(-4, 356), (26, 346)], .9, .2)
    for i, y in enumerate(range(212, 270, 7)):
        c.line([(24, y), (31 if i % 4 else 40, y)], .8, .34)
    c.line([(20, 206), (20, 274)], .8, .20)
    for i, y in enumerate((398, 405, 412)):
        c.line([(400 - 6 * i, y), (w + 4, y)], .8, .22)
    save("hud_lines", glowing(c.alpha(), 6, .9))

    # the helmet around it, out of focus: near the eye
    c = Canvas((512, 512), (w, 480))
    c.fill([(-20, -20), (w + 9, -20), (w + 9, 9), (300, 9), (268, 4), (240, -6), (150, -12), (20, 6), (4, 60), (-20, 90)])
    c.fill([(w + 9, 500), (w + 9, 473), (352, 473), (322, 480), (300, 500)])
    c.fill([(-20, 372), (10, 398), (34, 440), (82, 484), (82, 500), (-20, 500)])
    edge = np.maximum(blurred(c.alpha(), 5), (blurred(c.alpha(), 22) * .75).astype(np.uint8)).astype(np.float32)
    y, x = np.mgrid[0:512, 0:512].astype(np.float32) / 512
    far = np.hypot((1 - x) * 1.0, (y - .5) * 1.55)
    dark = np.clip((far - .86) / .42, 0, 1) ** 1.5 * 150
    save("hud_helmet", np.clip(np.maximum(edge * .97, dark), 0, 255).astype(np.uint8), (4, 7, 9))

    w, h = 1024, 64
    font = ImageFont.truetype(str(FONT), 30)
    line = Image.new("L", (w, h))
    draw = ImageDraw.Draw(line)
    text = "ECHO OPS OS  //  VISOR LINK 04  //  VITALS SYNC"
    x = (w - sum(font.getlength(t) + 5 for t in text)) / 2
    for t in text:
        draw.text((x, 46), t, font=font, fill=255, anchor="ls")
        x += font.getlength(t) + 5
    save("hud_text", np.asarray(line))


# ---------- the motion tracker: 128 by 128 units, its edge at 52

def tracker():
    c = Canvas((512, 512), (128, 128), (-64, -64))
    c.ring(0, 0, 52, 1.2, .95)
    c.ring(0, 0, 35, .7, .48)
    c.ring(0, 0, 17.5, .7, .48)
    c.disc(0, 0, 17.5, .10)
    for t in (30, 90, 150, 210, 330):
        a = math.radians(t)
        c.line([(17.5 * math.cos(a), 17.5 * math.sin(a)), (52 * math.cos(a), 52 * math.sin(a))], .6, .36)
    for t in range(0, 360, 90):
        a = math.radians(t)
        c.line([(52 * math.cos(a), 52 * math.sin(a)), (56 * math.cos(a), 56 * math.sin(a))], 1.1, .85)
    # what is in view
    a, b = math.radians(-90 - 35), math.radians(-90 + 35)
    c.c.new_path()
    c.c.move_to(0, 0)
    c.c.arc(0, 0, 51.4, a, b)
    c.c.close_path()
    c.c.set_source_rgba(1, 1, 1, .24)
    c.c.fill()
    lines = glowing(c.alpha(), 5, .7).astype(np.float32) / 255
    y, x = np.mgrid[0:512, 0:512].astype(np.float32) / 4 - 64
    r = np.hypot(x, y)
    plate = np.clip(52 - r, 0, 1) * (.26 + .20 * (r / 52) ** 2)
    alpha = lines + (1 - lines) * plate
    mix = (lines / np.maximum(alpha, 1e-4))[..., None]
    picture = np.empty((512, 512, 4), np.uint8)
    picture[..., :3] = (np.array((14, 34, 62)) * (1 - mix) + np.array((150, 200, 246)) * mix).astype(np.uint8)
    picture[..., 3] = (np.clip(alpha, 0, 1) * 255).astype(np.uint8)
    Image.fromarray(picture).save(OUT / "hud_tracker__0.png")

    c = Canvas((64, 64), (16, 16), (-8, -8))
    c.disc(0, 0, 4.2)
    save("hud_blip", glowing(c.alpha(), 6, .8))


# ---------- the grenades, 32 by 32 units, and the shelf that they are on

def grenades():
    c = Canvas((256, 256), (32, 32))
    body = [(10, 13), (13, 10), (20, 10), (23, 13), (23, 24), (19.5, 29), (13.5, 29), (10, 24)]
    c.fill(body, .16)
    c.line(body, 1.5, 1, True)
    for y in (15.4, 20, 24.6):
        c.line([(10, y), (23, y)], 1.1, .9)
    c.line([(16.5, 10.5), (16.5, 28.5)], 1.1, .9)
    c.line([(13.5, 10), (13.5, 6), (19.5, 6), (19.5, 10)], 1.5)
    c.line([(19.5, 6.6), (25, 8.4), (26.4, 17)], 1.5)
    c.ring(10.6, 6.6, 2.4, 1.2)
    save("hud_frag", glowing(c.alpha(), 5, .5))

    c = Canvas((256, 256), (32, 32))
    c.disc(16, 16, 11.4, .14)
    c.ring(16, 16, 11.4, 1.5)
    c.ring(16, 16, 4.6, 1.4)
    c.disc(16, 16, 2, .9)
    for i in range(3):
        a = math.radians(90 + 120 * i)
        for d in (-.32, .32):
            c.line([(16 + 4.6 * math.cos(a + d * 1.6), 16 + 4.6 * math.sin(a + d * 1.6)), (16 + 11.4 * math.cos(a + d), 16 + 11.4 * math.sin(a + d))], 1.2, .9)
        a += math.pi / 3
        c.ring(16, 16, 8, 1.2, .8, a - .5, a + .5)
    save("hud_plasma", glowing(c.alpha(), 5, .5))

    c = Canvas((256, 128), (64, 32))
    shelf = [(6, 8), (8, 24), (56, 24), (58, 8)]
    c.line(shelf, 1.6, .95)
    alpha = glowing(c.alpha(), 7, 1.3).astype(np.float32)
    y, x = np.mgrid[0:128, 0:256].astype(np.float32) / 4
    light = np.clip((y - 8) / 16, 0, 1) ** 2.2 * (y < 24) * (np.abs(x - 32) < 24.5) * 105
    save("hud_shelf", np.clip(np.maximum(alpha, light), 0, 255).astype(np.uint8))


# ---------- the numbers: twelve cells of 16 by 28 units in 256 by 32

DIGITS = {
    "0": [[(3, 7), (5, 5), (11, 5), (13, 7), (13, 21), (11, 23), (5, 23), (3, 21), (3, 7)]],
    "1": [[(5, 8), (9, 5), (9, 23)]],
    "2": [[(3, 8), (3, 7), (5, 5), (11, 5), (13, 7), (13, 11), (3, 20), (3, 23), (13.6, 23)]],
    "3": [[(3, 7), (5, 5), (11, 5), (13, 7), (13, 12), (11, 14), (13, 16), (13, 21), (11, 23), (5, 23), (3, 21)], [(6.5, 14), (11, 14)]],
    "4": [[(10, 23), (10, 5), (3, 16.5), (3, 18), (13.6, 18)]],
    "5": [[(13, 5), (3.6, 5), (3.6, 12.4), (11, 12.4), (13, 14.4), (13, 21), (11, 23), (5, 23), (3, 21)]],
    "6": [[(12.5, 5), (6, 5), (3, 8), (3, 21), (5, 23), (11, 23), (13, 21), (13, 15), (11, 13), (3, 13)]],
    "7": [[(2.6, 5), (13, 5), (13, 7), (7, 23)]],
    "8": [[(5, 14), (3, 12), (3, 7), (5, 5), (11, 5), (13, 7), (13, 12), (11, 14), (13, 16), (13, 21), (11, 23), (5, 23), (3, 21), (3, 16), (5, 14), (11, 14)]],
    "9": [[(13, 15), (5, 15), (3, 13), (3, 7), (5, 5), (11, 5), (13, 7), (13, 20), (10, 23), (4, 23)]],
    "%": [[(12.5, 7), (3.5, 21)], [(3, 6), (6.5, 6), (6.5, 10), (3, 10), (3, 6)], [(9.5, 18), (13, 18), (13, 22), (9.5, 22), (9.5, 18)]],
    "m": [[(2.6, 23), (2.6, 13), (7, 13), (8, 14), (8, 23)], [(8, 14), (9, 13), (12.4, 13), (13.4, 14), (13.4, 23)]],
    "x": [[(4, 13), (12, 23)], [(12, 13), (4, 23)]],
    ".": [[(3, 21.6), (5.6, 21.6)]],
}


def digits():
    c = Canvas((2048, 256), (256, 32))
    c.c.set_line_cap(cairo.LINE_CAP_BUTT)
    for i, strokes in enumerate(DIGITS.values()):
        c.c.save()
        c.c.translate(16 * i, 0)
        for stroke in strokes:
            c.line(stroke, 1.95)
        c.c.restore()
    save("hud_digits", c.alpha())
    # the smart scope: its left half, 128 by 128 units, the reticle's middle at
    # the right edge's
    c = Canvas((512, 512), (128, 128))
    x, y = 128, 64
    c.line([(44, 26), (30, 40), (30, 88), (44, 102)], 1.2, .9)
    c.line([(44, 26), (74, 26)], .9, .45)
    c.line([(44, 102), (74, 102)], .9, .45)
    c.line([(6, 64), (30, 64)], .9, .6)
    c.line([(36, 64), (62, 64)], .8, .35)
    c.ring(x, y, 47, 1.3, .95, math.radians(150), math.radians(210))
    c.ring(x, y, 52, .7, .4, math.radians(128), math.radians(232))
    for t in (150, 165, 180, 195, 210):
        a = math.radians(t)
        c.line([(x + 47 * math.cos(a), y + 47 * math.sin(a)), (x + 42 * math.cos(a), y + 42 * math.sin(a))], .9, .7)
    for i in range(5):
        c.line([(34, 48 + 8 * i), (38 if i % 2 else 41, 48 + 8 * i)], .8, .55)
    save("hud_scope", glowing(c.alpha(), 5, .8))
    c = Canvas((64, 64), (16, 16))
    c.line([(2, 11), (8, 4), (14, 11)], 2.6)
    save("hud_blip_up", c.alpha())

    # a shade behind the weapon and the grenades
    y, x = np.mgrid[0:64, 0:128].astype(np.float32)
    r = np.clip(1 - np.hypot((x - 63.5) / 63.5, (y - 31.5) / 31.5), 0, 1)
    save("hud_shade", (r * r * (3 - 2 * r) * 120).astype(np.uint8), (4, 10, 18))


if __name__ == "__main__":
    bars()
    visor()
    tracker()
    grenades()
    digits()
    print(len(list(OUT.glob("hud_*"))), "pictures")

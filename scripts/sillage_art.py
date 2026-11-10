#!/usr/bin/env python3
"""Draw every Sillage visual from code, so the identity stays consistent and reproducible.

Usage, from the repository root, with the toolchain's Python (it has Pillow):
    toolchain/arm64-darwin/bin/python3.11 scripts/sillage_art.py
    toolchain/arm64-darwin/bin/python3.11 scripts/sillage_art.py --preview <folder>

The rules behind the drawings are in documentation/DIRECTION_ARTISTIQUE.md.
All of this art is original: no Flipper mascot, no character from any other work.
"""

import argparse
import codecs
import math
import random
import re
import shutil
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
PACK = ROOT / "assets/packs/Sillage"
INK = 0
PAPER = 1

# A wake opens at about 19.5 degrees whatever the speed (Kelvin). On a pixel grid, that is
# one pixel across for every three along. Every slanted line of the identity uses it.
WAKE_RUN = 3

BAYER = (
    (0, 8, 2, 10),
    (12, 4, 14, 6),
    (3, 11, 1, 9),
    (15, 7, 13, 5),
)


def dithered(x, y, level):
    """True when a pixel is inked at a level from 0 (never) to 1 (always)"""
    return (BAYER[y & 3][x & 3] + 0.5) / 16 < level


class Canvas:
    def __init__(self, width=128, height=64, paper=PAPER):
        self.width = width
        self.height = height
        self.paper = paper
        self.image = Image.new("1", (width, height), paper)
        self.pixels = self.image.load()

    def set(self, x, y, value=INK):
        if 0 <= x < self.width and 0 <= y < self.height:
            self.pixels[x, y] = value

    def get(self, x, y):
        return self.pixels[x, y]

    def dot(self, x, y, level=1.0, value=INK):
        if dithered(x, y, level):
            self.set(x, y, value)

    def line(self, x0, y0, x1, y1, value=INK, level=1.0):
        dx, dy = abs(x1 - x0), abs(y1 - y0)
        sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
        err = dx - dy
        while True:
            self.dot(x0, y0, level, value)
            if (x0, y0) == (x1, y1):
                break
            e2 = 2 * err
            if e2 > -dy:
                err -= dy
                x0 += sx
            if e2 < dx:
                err += dx
                y0 += sy

    def box(self, x, y, w, h, value=INK, level=1.0):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.dot(xx, yy, level, value)

    def frame(self, x, y, w, h, value=INK, cut=1):
        """An outline with cut corners: the identity has no perfect square corner"""
        self.line(x + cut, y, x + w - 1 - cut, y, value)
        self.line(x + cut, y + h - 1, x + w - 1 - cut, y + h - 1, value)
        self.line(x, y + cut, x, y + h - 1 - cut, value)
        self.line(x + w - 1, y + cut, x + w - 1, y + h - 1 - cut, value)
        for i in range(cut):
            self.set(x + cut - 1 - i, y + 1 + i, value)
            self.set(x + w - cut + i, y + 1 + i, value)
            self.set(x + cut - 1 - i, y + h - 2 - i, value)
            self.set(x + w - cut + i, y + h - 2 - i, value)

    def frame2(self, x, y, w, h, value=INK, cut=2):
        """A two pixel outline, with its cut corners filled in"""
        self.frame(x, y, w, h, value, cut)
        self.frame(x + 1, y + 1, w - 2, h - 2, value, cut)
        for i in range(cut):
            self.set(x + cut - i, y + 1 + i, value)
            self.set(x + w - 1 - cut + i, y + 1 + i, value)
            self.set(x + cut - i, y + h - 2 - i, value)
            self.set(x + w - 1 - cut + i, y + h - 2 - i, value)

    def disc(self, cx, cy, r, value=INK, level=1.0):
        for y in range(cy - r, cy + r + 1):
            for x in range(cx - r, cx + r + 1):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r + r / 2:
                    self.dot(x, y, level, value)

    def arc(self, cx, cy, r, start, end, value=INK, level=1.0):
        steps = max(8, int(abs(end - start) * r / 30))
        for i in range(steps + 1):
            a = math.radians(start + (end - start) * i / steps)
            self.dot(
                round(cx + r * math.cos(a)), round(cy - r * math.sin(a)), level, value
            )

    def stamp(self, bitmap, x, y, value=INK, flip=False, keep_out=None):
        """Draw rows of '#' for ink and '.' for paper; any other mark leaves what is there"""
        for j, row in enumerate(bitmap):
            for i, c in enumerate(reversed(row) if flip else row):
                if c == "#":
                    self.set(x + i, y + j, value)
                elif c == "." and keep_out is not None:
                    self.set(x + i, y + j, keep_out)

    def paste(self, other, x, y):
        for j in range(other.height):
            for i in range(other.width):
                if other.get(i, j) == INK:
                    self.set(x + i, y + j)

    def invert(self):
        for y in range(self.height):
            for x in range(self.width):
                self.pixels[x, y] = 1 - self.pixels[x, y]

    def save(self, path):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.image.save(path)


# ---------------------------------------------------------------- Native firmware fonts


class U8g2Font:
    """Reads a font of lib/u8g2/u8g2_fonts.c, so slides use the very letters of the device"""

    source = None

    def __init__(self, name):
        if U8g2Font.source is None:
            U8g2Font.source = (ROOT / "lib/u8g2/u8g2_fonts.c").read_text(
                errors="replace"
            )
        match = re.search(
            rf"u8g2_font_{name}\[\d+\][^=]*=\s*((?:\"(?:[^\"\\]|\\.)*\"\s*)+);",
            U8g2Font.source,
        )
        raw = "".join(re.findall(r"\"((?:[^\"\\]|\\.)*)\"", match.group(1)))
        self.data = codecs.decode(raw, "unicode_escape").encode("latin-1")
        d = self.data
        self.bits_0, self.bits_1 = d[2], d[3]
        self.bits_w, self.bits_h, self.bits_x, self.bits_y, self.bits_d = d[4:9]
        self.ascent = d[13] if d[13] < 128 else d[13] - 256
        self.glyphs = {}
        pos = 23
        while pos < len(d) and d[pos + 1]:
            self.glyphs[chr(d[pos])] = pos + 2
            pos += d[pos + 1]

    def _decode(self, char):
        offset = self.glyphs[char] * 8

        def read(bits):
            nonlocal offset
            value = 0
            for i in range(bits):
                value |= ((self.data[offset >> 3] >> (offset & 7)) & 1) << i
                offset += 1
            return value

        def signed(bits):
            return read(bits) - (1 << (bits - 1))

        w, h = read(self.bits_w), read(self.bits_h)
        x, y, delta = signed(self.bits_x), signed(self.bits_y), signed(self.bits_d)
        points = []
        px = py = 0
        total = w * h
        done = 0
        while done < total:
            zeros, ones = read(self.bits_0), read(self.bits_1)
            while True:
                for value, count in ((0, zeros), (1, ones)):
                    for _ in range(count):
                        if value:
                            points.append((px, py))
                        px += 1
                        done += 1
                        if px == w:
                            px = 0
                            py += 1
                if not read(1):
                    break
        return w, h, x, y, delta, points

    def width(self, text):
        return sum(self._decode(c)[4] for c in text)

    def draw(self, canvas, x, baseline, text, value=INK):
        for c in text:
            w, h, gx, gy, delta, points = self._decode(c)
            for px, py in points:
                canvas.set(x + gx + px, baseline - gy - h + py, value)
            x += delta


# ---------------------------------------------------------------- Motifs

FIN_S = (
    "#.......",
    "##......",
    "###.....",
    "####....",
    ".#####..",
    ".#######",
)

FIN_M = (
    ".#.........",
    ".##........",
    ".####......",
    ".#####.....",
    "..######...",
    "..#######..",
    "..#########",
    ".##########",
)

FIN_L = (
    "#...............",
    "###.............",
    ".####...........",
    ".######.........",
    ".#######........",
    "..########......",
    "..#########.....",
    "..###########...",
    "...############.",
    "...#############",
    "..##############",
    ".###############",
)

FIN_XL = (
    "##......................",
    ".####...................",
    ".######.................",
    "..#######...............",
    "..#########.............",
    "..###########...........",
    "...############.........",
    "...#############........",
    "...###############......",
    "....################....",
    "....#################...",
    "....###################.",
    "...#####################",
    "..######################",
    ".#######################",
    "########################",
)

# Sheared capitals, the A is a bare chevron: the wake seen from the bow
WORD_BIG = {
    "S": (
        ".#########",
        "##########",
        "###.......",
        "###.......",
        "#########.",
        ".#########",
        ".......###",
        ".......###",
        "##########",
        "#########.",
    ),
    "I": ("###",) * 10,
    "L": ("###......",) * 8 + ("#########",) * 2,
    "A": (
        "....###....",
        "....###....",
        "...#####...",
        "...##.##...",
        "..###.###..",
        "..##...##..",
        ".###...###.",
        ".##.....##.",
        "###.....###",
        "##.......##",
    ),
    "G": (
        ".#########",
        "##########",
        "###.......",
        "###.......",
        "###...####",
        "###...####",
        "###.....##",
        "###.....##",
        "##########",
        ".#########",
    ),
    "E": (
        "#########",
        "#########",
        "###......",
        "###......",
        "#######..",
        "#######..",
        "###......",
        "###......",
        "#########",
        "#########",
    ),
}

WORD_SMALL = {
    "S": (".####", "#....", "#....", ".###.", "....#", "....#", "####."),
    "I": ("#",) * 7,
    "L": ("#....",) * 6 + ("#####",),
    "A": ("..#..", "..#..", ".#.#.", ".#.#.", "#...#", "#...#", "#...#"),
    "G": (".####", "#....", "#....", "#..##", "#...#", "#...#", ".####"),
    "E": ("#####", "#....", "#....", "####.", "#....", "#....", "#####"),
}


def wordmark(canvas, x, y, big=True, value=INK):
    """SILLAGE, sheared at the wake's slope. Returns the width drawn"""
    letters = WORD_BIG if big else WORD_SMALL
    height = len(letters["S"])
    gap = 2
    cursor = 0
    for letter in "SILLAGE":
        bitmap = letters[letter]
        for j, row in enumerate(bitmap):
            # Below ten pixels high, the shear only blurs the letters
            shift = (height - 1 - j) // WAKE_RUN if big else 0
            for i, c in enumerate(row):
                if c == "#":
                    canvas.set(x + cursor + i + shift, y + j, value)
        cursor += len(bitmap[0]) + gap
    return cursor - gap + ((height - 1) // WAKE_RUN if big else 0)


def wordmark_width(big=True):
    probe = Canvas(160, 16)
    return wordmark(probe, 0, 0, big)


def wake(
    canvas, apex_x, apex_y, length, value=INK, crests=True, fade=1.0, arm_top=True
):
    """The wake of a boat moving right: two arms, and crests across, fading with distance"""
    for d in range(0, length):
        level = max(0.0, (1 - d / length) * fade)
        off = d // WAKE_RUN
        x = apex_x - d
        canvas.dot(x, apex_y + off, min(1.0, level * 1.6), value)
        if arm_top:
            canvas.dot(x, apex_y - off, min(1.0, level * 1.6), value)
    if not crests:
        return
    for d in range(14, length, 11):
        level = max(0.0, (1 - d / length) * fade)
        half = (d // WAKE_RUN) * 3 // 4
        for t in range(-half, half + 1):
            bow = (t * t) // max(3, half)
            canvas.dot(apex_x - d - 3 + bow, apex_y + t, min(1.0, level * 1.2), value)


def water_line(
    canvas, y, x0=0, x1=None, phase=0.0, amp=1.0, period=16, value=INK, level=1.0
):
    x1 = canvas.width if x1 is None else x1
    last = None
    for x in range(x0, x1):
        yy = y + round(amp * math.sin(2 * math.pi * x / period + phase))
        if last is not None and abs(yy - last) > 1:
            canvas.dot(x, (yy + last) // 2, level, value)
        canvas.dot(x, yy, level, value)
        last = yy


def arcs(canvas, cx, cy, count, start, end, first=4, step=4, fade=True, value=INK):
    for i in range(count):
        level = 1.0 - (i / count) * 0.6 if fade else 1.0
        canvas.arc(cx, cy, first + i * step, start, end, value, level)


def chevrons(canvas, x, y, count, height=7, gap=5, filled=None, value=INK):
    """A row of chevrons: the airtime meter. The ones past `filled` fade out"""
    filled = count if filled is None else filled
    half = height // 2
    for i in range(count):
        level = 1.0 if i < filled else 0.3
        cx = x + i * gap
        for j in range(-half, half + 1):
            off = half - abs(j)
            canvas.dot(cx + off, y + half + j, level, value)
            canvas.dot(cx + off + 1, y + half + j, level, value)


CHECK = (
    "..........##",
    ".........###",
    "........###.",
    ".......###..",
    "#.....###...",
    "##...###....",
    "###.###.....",
    ".#####......",
    "..###.......",
    "...#........",
)

CROSS = (
    "##......##",
    "###....###",
    ".###..###.",
    "..######..",
    "...####...",
    "...####...",
    "..######..",
    ".###..###.",
    "###....###",
    "##......##",
)

KEY = (
    ".####...............",
    "#....#..............",
    "#.##.#..............",
    "#.##.##############.",
    "#.##.##############",
    "#....#.........##.##",
    ".####..........##.##",
)

PLUG = (
    "...#####",
    "...#...#",
    "########",
    "...#...#",
    "...#####",
)

LOCK = (
    "...####...",
    "..#....#..",
    ".#......#.",
    ".#......#.",
    "##########",
    "##########",
    "####..####",
    "####..####",
    "#####.####",
    "##########",
    ".########.",
)

BLUETOOTH = (
    "...#....",
    "...##...",
    "#..#.#..",
    ".#.#..#.",
    "..##.#..",
    "...##...",
    "..##.#..",
    ".#.#..#.",
    "#..#.#..",
    "...##...",
    "...#....",
)

WARNING = (
    ".......#.......",
    "......###......",
    "......#.#......",
    ".....#...#.....",
    ".....#.#.#.....",
    "....#..#..#....",
    "....#..#..#....",
    "...#...#...#...",
    "...#.......#...",
    "..#....#....#..",
    "..#.........#..",
    ".###############"[:15],
)

CHIP = (
    "..#.#.#..",
    ".#######.",
    "##.....##",
    ".#.###.#.",
    "##.###.##",
    ".#.###.#.",
    "##.....##",
    ".#######.",
    "..#.#.#..",
)


def fin_on_water(
    canvas, x, water_y, fin=FIN_M, wake_len=30, amp=1, phase=0.0, crests=False
):
    """The firmware's one figure: a fin on the water, its wake trailing to the left"""
    h = len(fin)
    w = len(fin[0])
    canvas.stamp(fin, x, water_y - h + 1)
    for d in range(0, wake_len):
        level = min(1.0, (1 - d / wake_len) * 1.7)
        off = d // WAKE_RUN
        canvas.dot(x + w // 3 - d, water_y + 1 + off, level)
    if crests:
        for d in range(8, wake_len, 9):
            level = min(1.0, (1 - d / wake_len) * 1.4)
            canvas.dot(x - d, water_y + 1, level)
            canvas.dot(x - d - 1, water_y + 1, level)


def mark(canvas, x, y, size=32):
    """The logo: a fin at the apex of a wake, in a square of `size`"""
    if size >= 32:
        fin, apex_y = FIN_L, y + 13
        fx = x + size - len(fin[0]) - 1
        canvas.stamp(fin, fx, apex_y - len(fin) + 1)
        ax = x + size - 3
        for d in range(0, size - 3):
            off = d // WAKE_RUN
            for t in (0, 1):
                canvas.set(ax - d, apex_y + 2 + off + t)
        for d in range(4, size - 8):
            off = (d * 2) // (WAKE_RUN * 2) // 2
            canvas.dot(
                ax - d - 4, apex_y + 2 + off + 10 - d // 5, min(1, 1.2 - d / size)
            )
    else:
        fin, apex_y = FIN_S, y + 6
        fx = x + size - len(fin[0]) - 1
        canvas.stamp(fin, fx, apex_y - len(fin) + 1)
        for d in range(0, size - 1):
            canvas.set(x + size - 2 - d, apex_y + 2 + d // WAKE_RUN)


# ---------------------------------------------------------------- Desktop animations


# The LCD is slow: the official animations run at 2 frames per second, so fast motion only smears.
# Everything here runs at 4, with solid shapes, and a dither that stays put on the screen.
ANIM_RATE = 4

# The status bar covers the rows above this one on the desktop
SKY_TOP = 14


def ring(canvas, cx, cy, rx, ry, value=INK, dash=0):
    """An unbroken ellipse. With `dash`, every other arc of that many degrees is left out"""
    steps = max(16, (rx + ry) * 8)
    for i in range(steps):
        degrees = 360 * i / steps
        if dash and int(degrees // dash) % 2:
            continue
        a = math.radians(degrees)
        canvas.set(round(cx + rx * math.cos(a)), round(cy + ry * math.sin(a)), value)


def wave_height(x, base, amp, period, phase):
    return base + round(amp * math.sin(2 * math.pi * x / period - phase))


def anim_kelvin(frames=54):
    """A fin crosses from left to right. Its wake stays where it cut the water, opens and thins"""
    rng = random.Random(19)
    ripples = [
        (rng.randrange(124), rng.randrange(SKY_TOP + 2, 62), rng.choice((3, 4, 5)))
        for _ in range(11)
    ]
    length, speed, y = 72, 4, 39
    out = []
    for f in range(frames):
        c = Canvas()
        for rx, ry, rl in ripples:
            c.line(rx, ry, rx + rl, ry)
        apex = -8 + f * speed
        for d in range(0, length):
            x, off = apex - d, d // WAKE_RUN
            for t in range(-off, off + 1):
                c.set(x, y + t, PAPER)
            # The dashes belong to the water, so they do not crawl along the arm
            if d < 26 or (d < 50 and x % 4 != 3) or x % 4 == 0:
                c.set(x, y - off)
                c.set(x, y + off)
        # Crests stay in place too: they are born behind the fin and widen as it leaves
        for crest in range(0, 240, 16):
            d = apex - crest
            if not 10 <= d < length - 6:
                continue
            half = (d // WAKE_RUN) * 3 // 4
            for t in range(-half, half + 1):
                if d < 44 or t % 2 == 0:
                    c.set(crest + (t * t) // max(4, half), y + t)
        c.stamp(FIN_L, apex - 12, y - 11 - (f // 3) % 2, keep_out=PAPER)
        c.line(apex - 14, y + 1, apex + 5, y + 1)
        c.set(apex + 7 + f % 2, y + f % 2)
        out.append(c)
    return out, ANIM_RATE


def anim_houle(frames=32):
    """The swell under a crescent moon. A fin rides the middle wave, and the moon lights a path"""
    rng = random.Random(4)
    stars = [(rng.randrange(0, 84), rng.randrange(SKY_TOP, 30)) for _ in range(9)]
    moon_x = 100
    layers = ((36, 1.5, 56, 1), (44, 2.5, 72, 1), (53, 2.5, 44, 2))
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        for i, (sx, sy) in enumerate(stars):
            if (f + i * 5) % 16 < 14:
                c.set(sx, sy)
        c.disc(moon_x, 23, 8)
        c.disc(moon_x + 4, 20, 7, PAPER)
        for k, (base, amp, period, cycles) in enumerate(layers):
            phase = 2 * math.pi * cycles * t
            if k == 1:
                # Behind this wave, so that the water hides the foot of the fin
                top = wave_height(58, base, amp, period, phase)
                c.stamp(FIN_L, 50, top - len(FIN_L) + 3)
            for x in range(128):
                yy = wave_height(x, base, amp, period, phase)
                for y in range(yy + 1, 64):
                    c.set(x, y, PAPER)
                    if k and y > yy + 2:
                        wobble = round(1.5 * math.sin(2 * math.pi * (t * 2 + y / 9)))
                        if abs(x - moon_x - wobble) > (y - 40) // 7:
                            c.dot(
                                x, y, 0.25 if k == 1 else min(0.75, 0.4 + (y - yy) / 30)
                            )
                c.set(x, yy)
                if k == 2:
                    c.set(x, yy + 1)
        out.append(c)
    return out, ANIM_RATE


def anim_phare(frames=40):
    """A lighthouse at night, seen from the side: the beam shortens, flashes at us, swings across"""
    rng = random.Random(11)
    stars = [(rng.randrange(128), rng.randrange(SKY_TOP, 42)) for _ in range(12)]
    cx, lamp = 40, 20
    edge = [rng.randrange(-1, 2) for _ in range(128)]
    out = []
    for f in range(frames):
        t = f / frames
        angle = 2 * math.pi * t
        reach = round(104 * abs(math.cos(angle)))
        side = 1 if math.cos(angle) >= 0 else -1
        # Follows the rotation, so that nothing pops when the beam is at its longest
        bright = 0.55 + 0.45 * math.sin(angle)
        c = Canvas(paper=INK)
        for i, (sx, sy) in enumerate(stars):
            if (f + i * 7) % 20 < 18:
                c.set(sx, sy, PAPER)
        # Beam: bright when it swings towards us, dim when it swings behind the tower
        for dx in range(5, reach):
            half = 1 + dx // 9
            level = max(0.1, 0.85 - dx / 170) * bright
            x = cx + side * dx
            for w in range(-half, half + 1):
                c.dot(x, lamp + w, level, PAPER)
            if bright > 0.6:
                c.set(x, lamp - half, PAPER)
                c.set(x, lamp + half, PAPER)
        # Sea, lit under the beam
        for k, (base, period, shift) in enumerate(
            ((49, 10, 1), (55, 8, -1), (61, 20, 1))
        ):
            for x in range(128):
                yy = wave_height(x, base, 1, 32, 2 * math.pi * (t + k / 3))
                lit = k == 0 and bright > 0.6 and 0 < side * (x - cx) < reach
                if lit or (x + shift * f) % period < period * 7 // 10:
                    c.set(x, yy, PAPER)
        # Rock
        for y in range(46, 64):
            half = 13 + (y - 46)
            for x in range(cx - half, cx + half + 1):
                c.set(x, y, INK)
                c.dot(x, y, 0.25, PAPER)
            if y == 46:
                c.line(cx - half, y, cx + half, y, PAPER)
            else:
                c.set(cx - half + edge[y], y, PAPER)
                c.set(cx + half + edge[y], y, PAPER)
        # Tower, with its two dark bands
        for y in range(24, 46):
            half = 3 + (y - 24) // 8
            c.line(cx - half, y, cx + half, y, PAPER)
            if 29 <= y < 34 or 39 <= y < 44:
                c.line(cx - half + 1, y, cx + half - 1, y, INK)
        c.line(cx - 5, 23, cx + 5, 23, PAPER)
        c.frame(cx - 3, 17, 7, 6, PAPER, cut=0)
        c.box(cx - 2, 18, 5, 4, INK)
        for i, half in enumerate((0, 2, 4)):
            c.line(cx - half, 14 + i, cx + half, 14 + i, PAPER)
        # The lamp: a burst when it faces us, dark when it faces away
        glare = max(0.0, math.sin(angle))
        if glare > 0.2:
            c.box(cx - 2, 18, 5, 4, PAPER)
        if glare > 0.8:
            spike = round(14 * (glare - 0.8) / 0.2)
            c.line(cx - 4 - spike, lamp, cx + 4 + spike, lamp, PAPER)
            c.line(cx, lamp - 2 - spike // 2, cx, lamp + 2 + spike // 2, PAPER)
            for d in range(1, spike // 3 + 1):
                for sx, sy in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
                    c.set(cx + sx * (3 + d), lamp + sy * (1 + d), PAPER)
        elif glare > 0.2:
            c.box(cx - 1, 19, 3, 2, INK)
            c.set(cx, 19, PAPER)
        out.append(c)
    return out, ANIM_RATE


def anim_budget(frames=36):
    """A mast sends pulses and the gauge runs down. Once it is empty, silence until it fills again"""
    rng = random.Random(3)
    ground = [rng.randrange(0, 2) for _ in range(128)]
    pitch = 6
    on_air = 24
    gauge = 11
    out = []
    for f in range(frames):
        c = Canvas()
        for x in range(128):
            top = 54 + ground[x]
            c.set(x, top)
            for y in range(top + 2, 64):
                c.dot(x, y, 0.12 + (y - 54) * 0.05)
        mx, my = 24, 24
        c.line(mx - 5, 53, mx - 1, my + 4)
        c.line(mx + 5, 53, mx + 1, my + 4)
        c.line(mx, my, mx, my + 4)
        for y, half in ((my + 11, 2), (my + 18, 3)):
            c.line(mx - half, y, mx + half, y)
        c.line(mx - 3, my + 18, mx + 2, my + 11)
        # Rings do not travel: each lights in turn, which the LCD renders better
        sending = False
        for start in range(0, on_air, pitch):
            age = f - start
            for k in range(5):
                if 0 <= age - k <= 1:
                    c.arc(mx, my, 7 + k * 6, -38, 38)
                    c.arc(mx, my, 8 + k * 6, -38, 38)
            sending = sending or age in (0, 1)
        c.disc(mx, my, 2 if sending else 1)
        if f < on_air:
            filled = gauge - f * gauge // on_air
        else:
            filled = (f - on_air + 1) * gauge // (frames - on_air)
        c.frame(66, 38, 58, 13, cut=2)
        chevrons(c, 68, 41, gauge, height=7, gap=5, filled=filled)
        out.append(c)
    return out, ANIM_RATE


FISH_LEVEL = (
    "..####...#.",
    ".#######.##",
    "#.#########",
    ".#######.##",
    "..####...#.",
)

FISH_UP = (
    "..####...##",
    ".#######.#.",
    "#.########.",
    ".#######...",
    "..####.....",
)

FISH_DOWN = (
    "..####.....",
    ".#######...",
    "#.########.",
    ".#######.#.",
    "..####...##",
)


def anim_banc(frames=48):
    """Below the surface: a school crosses, kelp sways, light stays still and bubbles rise"""
    school = (
        (0, 0, 0.0),
        (-15, -8, 1.3),
        (-14, 8, 2.1),
        (-30, -14, 3.4),
        (-31, 1, 0.7),
        (-29, 13, 4.2),
        (-46, -5, 5.0),
    )
    kelp = ((11, 26), (19, 15), (96, 20), (106, 31), (117, 15))
    bubbles = ((26, 0), (90, 16), (112, 32))
    speed = 4
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        for sx, width in ((28, 8), (68, 10)):
            for y in range(SKY_TOP + 4, 53):
                d = (y - SKY_TOP) / 40
                x0 = sx + round(d * 14)
                for x in range(x0, x0 + width + round(d * 6)):
                    c.dot(x, y, 0.13)
        for x in range(128):
            c.set(x, wave_height(x, 15, 1, 24, 2 * math.pi * t))
            bed = 57 + round(1.5 * math.sin(x / 11) + math.sin(x / 5.3))
            c.set(x, bed)
            for y in range(bed + 1, 64):
                c.dot(x, y, min(1.0, 0.25 + (y - bed) * 0.17))
        for bx, height in kelp:
            for h in range(height):
                sway = round(h / 11 * math.sin(2 * math.pi * t + bx + h / 8))
                c.set(bx + sway, 56 - h)
                c.set(bx + sway + 1, 56 - h)
                if h % 6 == 3:
                    c.set(bx + sway + (2 if h % 12 == 3 else -1), 55 - h)
        lead = -6 + f * speed
        for i, (dx, dy, ph) in enumerate(school):
            y = 33 + dy + round(math.sin(2 * math.pi * t * 2 + ph))
            flick = (f + i) % 4
            sprite = (FISH_LEVEL, FISH_UP, FISH_LEVEL, FISH_DOWN)[flick]
            c.stamp(sprite, lead + dx, y, flip=True, keep_out=PAPER)
        for bx, start in bubbles:
            age = (f - start) % frames
            y = 54 - age * 2
            if y > 18:
                x = bx + round(math.sin(age / 2))
                c.stamp(("###", "#.#", "###") if age > 8 else ("##", "##"), x, y)
        out.append(c)
    return out, ANIM_RATE


def anim_ronds(frames=44):
    """Two drops on a still pond. Their rings cross and fade, then the water is still again"""
    drops = ((0, 48, 35), (16, 88, 46))
    out = []
    for f in range(frames):
        c = Canvas()
        # Reeds in the corner stay still and give the water a scale
        for rx, top, head in (
            (6, 42, 8),
            (11, 49, 6),
            (16, 54, 0),
            (120, 50, 6),
            (124, 44, 8),
        ):
            c.line(rx, top, rx, 63)
            if head:
                c.box(rx - 1, top - head, 3, head)
                c.set(rx, top - head - 1)
        for start, x, y in drops:
            age = f - start
            if -3 < age < 0:
                c.box(x, y + age * 8 - 2, 2, 3)
            if 0 <= age < 3:
                for side in (-1, 1):
                    c.set(x + side * (2 + age * 2), y - 3 + age)
                    c.set(x + side * (1 + age), y - 5 + age * 2)
            for born in (0, 5, 10):
                ring_age = age - born
                if ring_age < 0:
                    continue
                rx = 3 + ring_age * 2
                if ring_age < 8:
                    ring(c, x, y, rx, max(1, rx * 2 // 5))
                elif ring_age < 13:
                    ring(c, x, y, rx, rx * 2 // 5, dash=15)
                elif ring_age < 17:
                    ring(c, x, y, rx, rx * 2 // 5, dash=5)
        out.append(c)
    return out, ANIM_RATE


def anim_ecoute(frames=40):
    """Listening: a spectrum above its waterfall, with three clear signals and nothing else"""
    rng = random.Random(31)
    grass = [[rng.randrange(0, 3) for _ in range(120)] for _ in range(2)]

    def power(col, when):
        when %= frames
        # A remote: short pulses on one channel
        if abs(col - 21) <= 1 and when % 14 < 8 and when % 2 == 0:
            return 1.0
        # A sensor: a narrow carrier that drifts gently
        centre = 58 + round(3 * math.sin(2 * math.pi * when / frames))
        if 6 <= when < 26 and abs(col - centre) <= 1:
            return 0.8
        # A wide burst, once per loop
        if 26 <= when < 34 and abs(col - 95) <= 8:
            return 0.5
        return 0.0

    out = []
    for f in range(frames):
        c = Canvas()
        c.frame(2, 14, 124, 49, cut=2)
        c.line(4, 35, 123, 35)
        for col in range(120):
            x = 4 + col
            level = power(col, f)
            height = round(level * 16) + grass[f // 10 % 2][col]
            if height:
                c.line(x, 33, x, 33 - height)
            for row in range(26):
                level = power(col, f - row - 1)
                if level:
                    c.dot(x, 36 + row, 1.0 if level > 0.6 else level)
        out.append(c)
    return out, ANIM_RATE


def anim_bouee(frames=48):
    """Dawn at sea: a buoy rocks and blinks, a gull crosses, the low sun lights the water"""
    rng = random.Random(8)
    horizon, sun_x = 34, 96
    rows = [
        (y, [(rng.randrange(48), rng.randrange(3, 6)) for _ in range(3)])
        for y in range(horizon + 4, 64, 4)
    ]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        # Halo: its dither does not move, and it never climbs under the status bar
        for y in range(SKY_TOP, horizon):
            for x in range(sun_x - 26, min(128, sun_x + 27)):
                d = math.hypot(x - sun_x, (y - horizon) * 1.4)
                if 13 <= d < 26:
                    c.dot(x, y, 0.3 - d / 110)
        c.disc(sun_x, horizon, 11, PAPER)
        c.arc(sun_x, horizon, 11, 0, 180)
        c.line(0, horizon, 127, horizon)
        for y, dashes in rows:
            for start, width in dashes:
                # 48 pixels on a 48 frame loop: the pattern comes back exactly
                for k in range(0, 128, 48):
                    x = (start - f) % 48 + k
                    c.line(x, y, x + width, y)
            half = 3 + (y - horizon) // 3
            shift = round(1.5 * math.sin(2 * math.pi * (t * 3 + y / 12)))
            c.line(sun_x - half - 2 + shift, y, sun_x + half + 2 + shift, y, PAPER)
            if (y // 4 + f // 6) % 2 == 0:
                c.line(sun_x - half + shift, y, sun_x + half + shift, y)
        bob = round(1.5 * math.sin(4 * math.pi * t))
        lean = round(1.5 * math.sin(4 * math.pi * t + 1))
        bx, by = 34, 48 + bob
        # The buoy: a cone with a clear band, its mast and its light
        for j in range(18):
            half = 3 + j // 3
            x0 = bx + lean * (18 - j) // 18
            c.line(x0 - half, by - 18 + j, x0 + half, by - 18 + j)
            if 5 <= j < 10:
                c.line(x0 - half + 1, by - 18 + j, x0 + half - 1, by - 18 + j, PAPER)
        tip = bx + lean * 3 // 2
        c.line(bx + lean, by - 18, tip, by - 25)
        c.box(tip - 1, by - 28, 3, 3)
        if f % 12 < 2:
            c.line(tip - 4, by - 27, tip + 4, by - 27)
            c.line(tip, by - 31, tip, by - 23)
        for x in range(bx - 13, bx + 14):
            yy = by + round(math.sin(x / 3 + 4 * math.pi * t))
            for y in range(yy + 1, min(64, by + 5)):
                c.set(x, y, PAPER)
            c.set(x, yy)
        gx = -12 + f * 3
        gy = 21 + round(2 * math.sin(2 * math.pi * t))
        wing = 3 if (f // 2) % 2 else -1
        c.line(gx - 6, gy - wing, gx, gy)
        c.line(gx, gy, gx + 6, gy - wing)
        out.append(c)
    return out, ANIM_RATE


def anim_abysse(frames=48):
    """In the deep, a fin passes: the plankton it wakes draws its wake, then goes out one by one"""
    rng = random.Random(41)
    plankton = [
        (rng.randrange(128), rng.randrange(SKY_TOP, 64), rng.random())
        for _ in range(700)
    ]
    drift = [
        (rng.randrange(128), rng.randrange(SKY_TOP, 60), rng.random() * 2 * math.pi)
        for _ in range(9)
    ]
    y0, speed, length = 39, 4, 64
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas(paper=INK)
        for x, y, ph in drift:
            c.set(x, y + round(2 * math.sin(2 * math.pi * t + ph)), PAPER)
        apex = -16 + f * speed
        for x, y, seed in plankton:
            d = apex - x
            if not 2 <= d < length:
                continue
            off = abs(y - y0)
            arm = d // WAKE_RUN
            # Thick along the arms, thin inside, and each speck has its own moment to go out
            if arm - 3 <= off <= arm + 1 and seed < 1.25 - d / length:
                c.box(x, y, 2, 1, PAPER)
            elif off < arm - 3 and seed < 0.22 * (1 - d / length):
                c.set(x, y, PAPER)
        c.stamp(FIN_L, apex - 12, y0 - 11, PAPER, keep_out=INK)
        c.line(apex - 14, y0 + 1, apex + 5, y0 + 1, PAPER)
        out.append(c)
    return out, ANIM_RATE


def anim_grain(frames=54):
    """A squall crosses the sea. Its rain is a veil whose edges move, and the swell rises under it"""
    speed, veil_w, fin_x = 4, 40, 30
    # A flat base and a rounded top, all of it under the status bar
    lumps = (
        (-28, 24, 4),
        (-20, 22, 7),
        (-7, 22, 8),
        (8, 22, 8),
        (21, 23, 6),
        (30, 25, 3),
    )
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        # The cloud and its veil are 80 pixels wide and cover 216 in a loop: off the screen at
        # both ends
        cx = 167 - speed * f
        for dx, cy, r in lumps:
            c.disc(cx + dx, cy, r)
        c.box(cx - 31, 22, 63, 6)
        # The base is flat: what the lumps put below it goes, and their curve cuts its corners
        c.box(cx - 34, 28, 69, 36, PAPER)

        # The swell is higher where the rain meets the sea, and calm again once it has passed
        veil_x = cx - 16

        def swell(x):
            u = (x - veil_x) / 46
            return 0.6 + 3.6 * max(0.0, 1 - u * u) ** 2

        tops = [
            50 + round(swell(x) * math.sin(2 * math.pi * (x / 26 - 3 * t)))
            for x in range(128)
        ]
        # Behind its wave, so that the water hides the foot of the fin
        c.stamp(FIN_M, fin_x, tops[fin_x + 5] - len(FIN_M) + 2)
        for x in range(128):
            low = 58 + round(
                0.5 * swell(x) * math.sin(2 * math.pi * (x / 36 - 2 * t) + 1)
            )
            for y in range(tops[x] + 1, 64):
                c.set(x, y, PAPER)
                c.dot(x, y, 0.5 if y > low else 0.25)
            c.set(x, tops[x])
            c.set(x, low)
            c.set(x, low + 1)

        # The rain does not move: the veil slides over it, slanted one pixel across for three down
        for y in range(29, 64):
            left = cx - 22 - (y - 28) // WAKE_RUN
            for x in range(max(0, left), min(128, left + veil_w + 1)):
                slant = x + y // WAKE_RUN
                if (
                    y < tops[x] - 1
                    and slant % 6 == 0
                    and (y + 4 * (slant // 6)) % 9 < 5
                ):
                    c.set(x, y)
        out.append(c)
    return out, ANIM_RATE


def anim_maree(frames=48):
    """The tide comes in and goes out along a tide pole. The wet sand it leaves dries out"""
    moon_x = 82

    def beach(x):
        # The shore rises one pixel for three across
        return 58 - (x - 58) // WAKE_RUN if x >= 58 else 64

    levels = [44 + round(8 * math.cos(2 * math.pi * f / frames)) for f in range(frames)]
    # First column of dry sand, frame by frame
    edges = [58 + WAKE_RUN * (58 - level) for level in levels]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        c.disc(moon_x, 23, 5)

        edge = edges[f]
        for x in range(58, 128):
            c.set(x, beach(x))
            if x < edge:
                continue
            c.set(x, beach(x) + 1)
            # Sand that the water has just left stays dark, then dries
            age = next(
                (a for a in range(1, frames) if x < edges[(f - a) % frames]), frames
            )
            for y in range(beach(x) + 2, beach(x) + 5):
                c.dot(x, y, 0.62 - age * 0.035)

        for x in range(0, min(128, edge)):
            ripple = round(0.9 * math.sin(2 * math.pi * (x / 18 - 2 * t)))
            top = levels[f] + (ripple if x < edge - 7 else 0)
            for y in range(top + 1, min(64, beach(x))):
                # Darker towards the bottom of the screen, not of the water: the trame stays put
                c.dot(x, y, min(0.6, 0.22 + (y - 34) * 0.013))
            c.set(x, top)

        # The moon lays a broken path on the water that reaches it: more of it as the tide rises
        for y in range(levels[f] + 3, beach(moon_x) - 1):
            if y % 3:
                continue
            half = 1 + (y - levels[f]) // 5
            x = moon_x + round(1.2 * math.sin(2 * math.pi * (2 * t + y / 9)))
            c.line(x - half - 1, y - 1, x + half + 1, y - 1, PAPER)
            c.line(x - half - 2, y, x + half + 2, y, PAPER)
            c.line(x - half - 1, y + 1, x + half + 1, y + 1, PAPER)
            c.line(x - half, y, x + half, y)

        # The tide pole: its bands count the height of the water
        for y in range(19, 64):
            band = ((y - 19) // 4) % 2 == 0
            for x in range(22, 26):
                c.set(x, y, INK if band or x in (22, 25) else PAPER)
        c.line(21, 18, 26, 18)
        out.append(c)
    return out, ANIM_RATE


def anim_regate(frames=48):
    """A regatta. Far sails hold their tack on the horizon, nearer ones pass, heeling in the gusts"""
    rng = random.Random(27)
    horizon = 33
    dashes = [
        (rng.randrange(124), y, rng.randrange(3, 7))
        for y in range(horizon + 6, 64, 5)
        for _ in range(3)
    ]

    def boat(c, x, deck, height, lean, value=INK, grow=0):
        main_w, jib_w = height * 5 // 9, height // 3
        for j in range(-grow, height + grow):
            row = deck - height + j
            k = min(max(j, 0), height - 1)
            shift = lean * (height - k) // height
            c.line(
                x - (k * main_w) // height + shift - grow, row, x + shift, row, value
            )
            if k >= 3:
                reach = ((k - 3) * jib_w) // (height - 3)
                c.line(x + 2 + shift, row, x + 2 + reach + shift + grow, row, value)
        for k in range(3 + grow):
            c.line(
                x - main_w - 1 + k - grow,
                deck + 1 + k,
                x + jib_w + 4 - 2 * k + grow,
                deck + 1 + k,
                value,
            )

    def sail(c, x, deck, height, lean):
        # A band of clear water around the boat keeps it apart from what it passes
        boat(c, x, deck, height, lean, PAPER, 1)
        boat(c, x, deck, height, lean)
        # The wake stays on the water: its dashes do not crawl along with the boat
        stern = x - height * 5 // 9 - 3
        for d in range(0, height * 3 // 4):
            px = stern - d
            if d < height // 3 or px % 2 == 0:
                c.set(px, deck + 3 + d // WAKE_RUN)

    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        c.line(0, horizon, 127, horizon)
        for x, y, w in dashes:
            c.line(x, y, x + w, y)

        # Far away, three sails barely move
        for i, (x0, height) in enumerate(((20, 6), (61, 8), (101, 7))):
            x = x0 + round(4 * math.sin(2 * math.pi * (t + i / 3)))
            for j in range(height):
                c.line(
                    x - (j * 3) // height, horizon - height + j, x, horizon - height + j
                )

        # Two boats 72 pixels apart cover 72 pixels in a loop, the near one 144: the loop closes
        lean = 1 + round(math.sin(2 * math.pi * (2 * t + 0.3)))
        for k in range(-1, 3):
            sail(c, -20 + (3 * f) // 2 + 72 * k, 42, 14, lean)
        lean = 3 + round(1.5 * math.sin(2 * math.pi * 2 * t))
        for k in range(-1, 2):
            sail(c, -40 + 3 * f + 144 * k, 57, 30, lean)
        out.append(c)
    return out, ANIM_RATE


ANIMATIONS = {
    "Sillage_Kelvin_128x64": anim_kelvin,
    "Sillage_Houle_128x64": anim_houle,
    "Sillage_Phare_128x64": anim_phare,
    "Sillage_Temps_128x64": anim_budget,
    "Sillage_Banc_128x64": anim_banc,
    "Sillage_Ronds_128x64": anim_ronds,
    "Sillage_Ecoute_128x64": anim_ecoute,
    "Sillage_Bouee_128x64": anim_bouee,
    "Sillage_Abysse_128x64": anim_abysse,
    "Sillage_Grain_128x64": anim_grain,
    "Sillage_Maree_128x64": anim_maree,
    "Sillage_Regate_128x64": anim_regate,
}


def write_animation(name, frames, rate, root):
    folder = root / "Anims" / name
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    for i, canvas in enumerate(frames):
        canvas.save(folder / f"frame_{i}.png")
    order = " ".join(str(i) for i in range(len(frames)))
    (folder / "meta.txt").write_text(
        "Filetype: Flipper Animation\n"
        "Version: 1\n\n"
        "Width: 128\n"
        "Height: 64\n"
        f"Passive frames: {len(frames)}\n"
        "Active frames: 0\n"
        f"Frames order: {order}\n"
        "Active cycles: 0\n"
        f"Frame rate: {rate}\n"
        "Duration: 360\n"
        "Active cooldown: 0\n\n"
        "Bubble slots: 0\n"
    )


# When an animation shows: lowest and highest mood, and its weight in the draw. The mood is the
# "butthurt" of the firmware, which the Passport shows as the sea: calm up to 4, a swell up to 9,
# a storm above. The squall only comes once the sea is no longer calm, and then comes often
ANIMATION_DEFAULT_MOOD = (0, 18, 3)
ANIMATION_MOODS = {
    "Sillage_Grain_128x64": (5, 18, 6),
}


def write_manifest(root):
    lines = ["Filetype: Flipper Animation Manifest", "Version: 1", ""]
    for name in ANIMATIONS:
        low, high, weight = ANIMATION_MOODS.get(name, ANIMATION_DEFAULT_MOOD)
        lines += [
            f"Name: {name}",
            f"Min butthurt: {low}",
            f"Max butthurt: {high}",
            "Min level: 1",
            "Max level: 30",
            f"Weight: {weight}",
            "",
        ]
    (root / "Anims/manifest.txt").write_text("\n".join(lines))


def level_up():
    """Eleven frames: rings spread, the fin leaps through them"""
    secondary = U8g2Font("helvB08_tr")
    out = []
    for f in range(11):
        c = Canvas()
        water_line(c, 50, phase=f * 0.6, amp=1, period=24)
        for i in range(3):
            r = 4 + f * 3 + i * 8
            if r < 70:
                c.arc(64, 50, r, 0, 180, INK, max(0.2, 1 - r / 70))
        lift = (0, 3, 7, 11, 14, 16, 17, 17, 17, 17, 17)[f]
        c.stamp(FIN_XL, 52, 49 - lift - len(FIN_XL) + 1)
        for x in range(50, 80):
            c.set(x, 50, INK)
        if f >= 6:
            text = "LEVEL UP"
            secondary.draw(c, (128 - secondary.width(text)) // 2, 62, text)
        out.append(c)
    return out


# ---------------------------------------------------------------- Pack icons


def icon(width, height):
    return Canvas(width, height)


def passport_face(mood):
    """The portrait is the sea: calm, swelling or in a storm, with the fin riding it"""
    c = icon(46, 49)
    c.frame2(0, 0, 46, 49, cut=2)
    water, amp = {"happy": (32, 1), "okay": (32, 2), "bad": (31, 3)}[mood]
    if mood == "happy":
        c.disc(34, 11, 5)
    elif mood == "okay":
        for x, y, r in ((27, 12, 4), (33, 10, 5), (38, 13, 3)):
            c.disc(x, y, r)
        c.box(24, 14, 18, 2)
        c.box(24, 16, 18, 1, PAPER)
    else:
        for x in range(3, 43):
            for y in range(3, 11):
                c.dot(x, y, 0.5)
        for x, y in ((9, 12), (17, 15), (25, 11), (33, 14), (40, 11)):
            c.line(x, y, x - 2, y + 6)
    c.stamp(FIN_XL, 9, water - len(FIN_XL) + 2)
    for x in range(3, 43):
        y = water + round(amp * math.sin(x / 3.2))
        for yy in range(y + 1, 46):
            c.set(x, yy, PAPER)
            c.dot(x, yy, min(0.75, (yy - y) / 16))
        c.set(x, y)
        c.set(x, y + 1)
    return c


def lockscreen():
    c = Canvas()
    width = wordmark_width(True)
    wordmark(c, (128 - width) // 2, 6, True)
    font = U8g2Font("helvB08_tr")
    font.draw(c, (128 - font.width("LOCKED")) // 2, 28, "LOCKED")
    for d in range(0, 58):
        level = min(1.0, (1 - d / 58) * 1.5)
        c.dot(102 - d, 44 + d // WAKE_RUN // 2, level)
    c.stamp(FIN_M, 92, 34)
    c.stamp(LOCK, 110, 33)
    return c


def scanning(fishing=False):
    c = icon(123, 52)
    fin_on_water(c, 18, 26, FIN_XL, wake_len=18)
    c.line(0, 27, 42, 27)
    if fishing:
        c.line(30, 12, 62, 4)
        points = [(62, 4), (76, 3), (90, 6), (102, 12), (110, 20)]
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            c.line(x0, y0, x1, y1)
        for x, y in points[1:-1]:
            c.set(x, y - 1)
        c.line(110, 20, 110, 30)
        c.stamp(("..#", "..#", "#.#", "###", ".#."), 108, 30)
    else:
        c.line(36, 26, 46, 20)
        c.line(38, 26, 47, 21)
        c.line(46, 20, 88, 6)
        for i, h in enumerate((7, 6, 5, 4, 3, 2)):
            x = 52 + i * 7
            y = 18 - (i * 7) // WAKE_RUN
            c.line(x - h // 3, y - h, x + h // 3, y + h)
        arcs(c, 88, 6, 3, -35, 25, first=8, step=7)
    return c


def rfid(send=True):
    c = icon(97, 61)
    # Fob
    c.disc(30, 37, 23)
    c.disc(30, 37, 21, PAPER)
    c.disc(30, 37, 15)
    c.disc(30, 37, 14, PAPER)
    c.stamp(FIN_L, 23, 29)
    for d in range(0, 14):
        c.set(38 - d, 41 + d // WAKE_RUN)
    c.box(10, 3, 9, 9)
    c.box(12, 5, 5, 5, PAPER)
    c.line(14, 12, 18, 18)
    c.line(19, 8, 28, 15)
    # Waves and chip, where the screen has no text
    c.stamp(CHIP, 86, 8)
    cx = 62 if send else 82
    if send:
        arcs(c, cx, 12, 3, -40, 40, first=5, step=6)
    else:
        arcs(c, cx, 12, 3, 140, 220, first=5, step=6)
    return c


def nfc_card():
    c = icon(51, 64)
    c.frame2(3, 3, 44, 60, cut=3)
    mark(c, 9, 12, 32)
    c.stamp(CHIP, 8, 47)
    for i in range(3):
        c.line(22, 49 + i * 3, 42 - i * 3, 49 + i * 3)
    return c


def done():
    c = icon(80, 58)
    fin_on_water(c, 44, 44, FIN_XL, wake_len=44, crests=True)
    c.line(26, 45, 79, 45)
    for x in range(30, 80):
        for y in range(46, 58):
            c.dot(x, y, min(0.5, (y - 45) / 22))
    c.stamp(CHECK, 58, 8)
    return c


def saved():
    c = icon(92, 58)
    c.frame2(24, 0, 66, 57, cut=4)
    c.box(38, 2, 36, 18)
    c.box(58, 5, 8, 12, PAPER)
    c.line(31, 26, 82, 26)
    c.line(31, 26, 31, 54)
    c.line(82, 26, 82, 54)
    fin_on_water(c, 54, 44, FIN_L, wake_len=20)
    c.line(35, 45, 78, 45)
    c.stamp(CHECK, 3, 44)
    return c


def success():
    c = icon(91, 55)
    fin_on_water(c, 56, 34, FIN_XL, wake_len=56, crests=True)
    c.line(0, 35, 88, 35)
    for x in range(0, 88):
        for y in range(36, 55):
            c.dot(x, y, min(0.7, (y - 35) / 26))
    for sx, sy in ((10, 8), (30, 14), (84, 8)):
        c.line(sx - 2, sy, sx + 2, sy)
        c.line(sx, sy - 2, sx, sy + 2)
    c.stamp(CHECK, 18, 18)
    return c


def wait():
    c = icon(59, 54)
    c.disc(29, 27, 26)
    c.disc(29, 27, 23, PAPER)
    for i in range(12):
        a = math.radians(i * 30)
        x, y = round(29 + 20 * math.cos(a)), round(27 - 20 * math.sin(a))
        c.box(x, y, 2, 2)
    c.stamp(FIN_L, 22, 16)
    water_line(c, 28, 11, 47, amp=1, period=11)
    c.line(29, 34, 29, 42)
    c.line(29, 34, 38, 37)
    return c


def reading_success():
    c = icon(59, 63)
    c.frame2(6, 2, 47, 60, cut=3)
    c.frame(12, 8, 35, 26, cut=2)
    c.stamp(FIN_M, 24, 13)
    c.line(14, 21, 44, 21)
    for d in range(0, 18):
        c.set(30 - d, 22 + d // WAKE_RUN)
    arcs(c, 29, 44, 2, 30, 150, first=4, step=4)
    c.box(26, 44, 7, 3)
    return c


def deleted():
    c = icon(119, 62)
    # The fin sinks and dissolves, the top right stays free for the screen's text
    for j, row in enumerate(FIN_XL):
        for i, ch in enumerate(row):
            if ch == "#":
                c.dot(12 + i, 24 + j, max(0.15, 1 - j / 16))
    water_line(c, 40, 0, 62, amp=1, period=18)
    for x in range(0, 62):
        for y in range(42, 62):
            c.dot(x, y, min(0.7, (y - 41) / 24))
    for d in range(0, 40):
        c.dot(62 + d, 44 + d // WAKE_RUN, max(0.0, 0.8 - d / 44))
    return c


def warning(flip=False):
    c = icon(45, 42)
    wx = 0 if flip else 29
    c.stamp(WARNING, wx, 28)
    fx = 20 if flip else 2
    c.stamp(FIN_XL, fx, 8, flip=False)
    water_line(c, 24, 0, 45, amp=1, period=14)
    return c


def crying():
    c = icon(49, 54)
    c.stamp(FIN_XL, 14, 12)
    water_line(c, 28, 0, 49, amp=2, period=13)
    for x in range(0, 49):
        for y in range(32, 54):
            c.dot(x, y, min(0.55, (y - 30) / 30))
    for x, y in ((6, 8), (12, 3), (42, 6), (36, 2)):
        c.line(x, y, x, y + 3)
    return c


def ibutton_success():
    c = icon(92, 55)
    c.disc(24, 30, 22)
    c.disc(24, 30, 20, PAPER)
    c.disc(24, 30, 15, INK, 0.25)
    c.stamp(FIN_M, 19, 24)
    c.line(11, 32, 37, 32)
    fin_on_water(c, 60, 34, FIN_L, wake_len=14)
    c.line(50, 35, 90, 35)
    c.stamp(CHECK, 64, 8)
    for x in range(50, 90):
        for y in range(36, 55):
            c.dot(x, y, min(0.5, (y - 35) / 26))
    return c


def u2f(kind):
    c = icon(62, 31)
    fin_on_water(c, 8, 22, FIN_L, wake_len=8)
    c.line(0, 23, 28, 23)
    if kind == "auth":
        c.stamp(KEY, 36, 11)
    elif kind == "connect":
        c.line(26, 23, 34, 16)
        c.line(34, 16, 44, 16)
        c.stamp(PLUG, 44, 14)
    elif kind == "ok":
        c.stamp(CHECK, 40, 9)
    else:
        c.stamp(CROSS, 41, 9)
    return c


def infrared_learn():
    c = icon(128, 31)
    c.frame2(0, 8, 50, 16, cut=2)
    for i in range(4):
        c.box(6 + i * 6, 12, 4, 2)
        c.box(6 + i * 6, 17, 4, 2)
    c.disc(40, 15, 4)
    c.disc(40, 15, 2, PAPER)
    c.box(50, 13, 3, 6)
    arcs(c, 53, 16, 3, -45, 45, first=4, step=4)
    c.frame(76, 2, 52, 28, cut=3)
    c.frame(82, 7, 28, 18, cut=2)
    c.stamp(FIN_M, 90, 10)
    c.line(84, 18, 108, 18)
    c.disc(119, 16, 4)
    c.disc(119, 16, 2, PAPER)
    return c


def ble_pairing():
    c = Canvas()
    # The top holds the code. Only the band above the buttons is drawn on
    fin_on_water(c, 92, 46, FIN_L, wake_len=22)
    water_line(c, 47, 80, 128, amp=1, period=20)
    c.stamp(BLUETOOTH, 60, 30)
    c.frame(14, 26, 16, 24, cut=2)
    c.line(16, 44, 27, 44)
    c.box(20, 46, 4, 2)
    arcs(c, 36, 37, 2, -35, 35, first=3, step=4)
    return c


ICONS = {
    "Passport/passport_happy_46x49": lambda: passport_face("happy"),
    "Passport/passport_okay_46x49": lambda: passport_face("okay"),
    "Passport/passport_bad_46x49": lambda: passport_face("bad"),
    "Interface/Lockscreen": lockscreen,
    "SubGhz/Scanning_123x52": lambda: scanning(False),
    "SubGhz/Fishing_123x52": lambda: scanning(True),
    "RFID/RFIDDolphinSend_97x61": lambda: rfid(True),
    "RFID/RFIDDolphinReceive_97x61": lambda: rfid(False),
    "NFC/NFC_dolphin_emulation_51x64": nfc_card,
    "Dolphin/DolphinDone_80x58": done,
    "Dolphin/DolphinSaved_92x58": saved,
    "Dolphin/DolphinSuccess_91x55": success,
    "Dolphin/DolphinWait_59x54": wait,
    "Dolphin/DolphinReadingSuccess_59x63": reading_success,
    "Dolphin/DolphinMafia_119x62": deleted,
    "Dolphin/WarningDolphin_45x42": lambda: warning(False),
    "Dolphin/WarningDolphinFlip_45x42": lambda: warning(True),
    "Settings/dolph_cry_49x54": crying,
    "iButton/iButtonDolphinVerySuccess_92x55": ibutton_success,
    "U2F/Auth_62x31": lambda: u2f("auth"),
    "U2F/Connect_me_62x31": lambda: u2f("connect"),
    "U2F/Connected_62x31": lambda: u2f("ok"),
    "U2F/Error_62x31": lambda: u2f("no"),
    "Infrared/InfraredLearnShort_128x31": infrared_learn,
    "BLE/BLE_Pairing_128x64": ble_pairing,
}


# ---------------------------------------------------------------- Screens kept in the firmware


def trail(canvas, x, y, length, run=10):
    """A wake seen from afar: heavy behind the fin, then a line, dashes, and dots"""
    for d in range(length):
        share = d / length
        yy = y + d // run
        if share < 0.3:
            canvas.set(x - d, yy)
            canvas.set(x - d, yy + 1)
        elif share < 0.6 or (share < 0.8 and d % 4 != 3) or d % 4 == 0:
            canvas.set(x - d, yy)


def updating_logo():
    """The word, the fin that drew it, and the wake running back under it"""
    c = icon(62, 15)
    wordmark(c, 0, 3, False)
    c.stamp(FIN_M, 47, 0)
    c.line(44, 8, 61, 8)
    trail(c, 50, 11, 50, run=24)
    return c


def boot_logo():
    """The firmware's name at start-up: the wordmark in the wake of its fin"""
    c = icon(104, 26)
    width = wordmark_width(True)
    wordmark(c, 0, 5, True)
    fin_x = width + 4
    c.stamp(FIN_XL, fin_x, 0)
    c.line(fin_x - 3, 16, 103, 16)
    trail(c, fin_x + 8, 19, fin_x + 8, run=16)
    return c


def loading_spinner():
    """Shown while an app is read from the SD card: a mark runs round the fin. The view draws the
    first frame under all the others, so that one only holds what never changes"""
    out = []
    for f in range(9):
        c = icon(24, 24)
        c.stamp(FIN_S, 8, 8)
        c.line(7, 14, 16, 14)
        for k in range(8):
            a = math.radians(90 - k * 45)
            x, y = round(11.5 + 10 * math.cos(a)), round(11.5 - 10 * math.sin(a))
            c.set(x, y)
            if f and (f - 1 - k) % 8 < 2:
                c.box(x, y, 2, 2)
        out.append(c)
    return out


def updating_icon():
    c = icon(32, 40)
    c.frame2(0, 0, 32, 40, cut=4)
    mark(c, 4, 7, 24)
    water_line(c, 28, 3, 29, amp=1, period=10)
    for x in range(3, 29):
        for y in range(30, 37):
            c.dot(x, y, min(0.6, (y - 28) / 12))
    return c


def passport_background():
    """The card itself. Its content is drawn by applications/settings/dolphin_passport/passport.c"""
    c = Canvas()
    c.frame2(0, 0, 128, 64, cut=4)
    wordmark(c, 6, 54, False)
    width = wordmark_width(False)
    for d in range(0, 40):
        if d < 16 or (d < 28 and d % 4 != 3) or d % 4 == 0:
            c.set(6 + width + 3 + d, 60)
    return c


def button(canvas, font, x, y, text, glyph="next"):
    width = font.width(text) + 13
    canvas.frame(x, y, width, 13, cut=2)
    canvas.frame(x, y + 1, width, 13, cut=2)
    font.draw(canvas, x + 4, y + 10, text)
    gx = x + width - 7
    for j in range(5):
        for i in range(3 - abs(j - 2)):
            canvas.set(gx + i, y + 4 + j)
    return width


def slide_welcome():
    c = Canvas()
    font = U8g2Font("haxrcorp4089_tr")
    font.draw(c, 2, 9, "Welcome to")
    wordmark(c, (128 - wordmark_width()) // 2, 13, True)
    for d in range(0, 88):
        c.dot(116 - d, 26 + d // WAKE_RUN // 3, min(1.0, (1 - d / 88) * 1.6))
    button(c, font, 80, 49, "NEXT")
    fin_on_water(c, 12, 58, FIN_M, wake_len=10)
    c.line(0, 59, 68, 59)
    return c


def slide_lines(lines, draw_extra, y=10):
    c = Canvas()
    font = U8g2Font("haxrcorp4089_tr")
    for i, line in enumerate(lines):
        font.draw(c, (128 - font.width(line)) // 2, y + i * 10, line)
    draw_extra(c, font)
    return c


def slide_up(c, font):
    c.frame(19, 30, 26, 26, cut=3)
    c.frame(51, 30, 26, 26, cut=3)
    c.frame(83, 30, 26, 26, cut=3)
    c.stamp(LOCK, 59, 37)
    c.stamp(BLUETOOTH, 92, 37)
    c.disc(32, 43, 5)
    c.disc(34, 42, 4, PAPER)


def slide_bands(c, font):
    for i, (band, share) in enumerate(
        (("433.05-434.79 MHz", "10 %"), ("868.15-868.55 MHz", "1 %"))
    ):
        y = 36 + i * 13
        font.draw(c, 4, y, band)
        font.draw(c, 124 - font.width(share), y, share)
        c.line(4, y + 2, 124, y + 2)


def slide_budget(c, font):
    chevrons(c, 16, 37, 19, height=9, gap=5, filled=13)
    font.draw(c, 16, 58, "Left this hour")
    font.draw(c, 112 - font.width("4:12"), 58, "4:12")


def slide_receive(c, font):
    fin_on_water(c, 18, 50, FIN_XL, wake_len=18)
    c.line(0, 51, 128, 51)
    arcs(c, 60, 40, 4, -40, 40, first=6, step=7)
    for x in range(128):
        for y in range(52, 64):
            c.dot(x, y, min(0.6, (y - 51) / 18))


def slide_look(c, font):
    c.stamp(FIN_M, 12, 40)
    water_line(c, 48, 4, 34, amp=1, period=12)
    x = 44
    for i in range(3):
        font.draw(c, x, 38 + i * 10, ("> Interface", "> Graphics", "> Asset Pack")[i])


def slide_go():
    c = Canvas()
    font = U8g2Font("haxrcorp4089_tr")
    font.draw(c, 3, 10, "Now go ahead,")
    font.draw(c, 3, 20, "and leave a light trace")
    fin_on_water(c, 78, 50, FIN_XL, wake_len=74, crests=True)
    c.line(0, 51, 128, 51)
    for x in range(128):
        for y in range(52, 64):
            c.dot(x, y, min(0.7, (y - 51) / 16))
    c.box(4, 27, 28, 14, PAPER)
    button(c, font, 4, 27, "OK")
    return c


def slideshow_firstboot():
    return [
        slide_welcome(),
        slide_lines(
            ("Press UP for the control", "center: lock, dark mode, BT"), slide_up
        ),
        slide_lines(
            ("The radio transmits in the", "EU bands, within its airtime"), slide_bands
        ),
        slide_lines(
            ("Airtime left: press RIGHT", "for the Passport, page 2"), slide_budget
        ),
        slide_lines(("Listening stays free,", "on every frequency"), slide_receive),
        slide_lines(("To change the look, in", "Momentum Settings:"), slide_look),
        slide_go(),
    ]


def slideshow_update():
    c = Canvas()
    font = U8g2Font("helvB08_tr")
    wordmark(c, (128 - wordmark_width()) // 2, 8, True)
    for d in range(0, 96):
        c.dot(120 - d, 21 + d // WAKE_RUN // 3, min(1.0, (1 - d / 96) * 1.6))
    small = U8g2Font("haxrcorp4089_tr")
    button(c, small, 8, 44, "OK")
    font.draw(c, 50, 54, "UPDATED")
    return c


# ---------------------------------------------------------------- Output


def write_all():
    if PACK.exists():
        shutil.rmtree(PACK)
    (PACK / "Anims").mkdir(parents=True)
    for name, make in ANIMATIONS.items():
        frames, rate = make()
        write_animation(name, frames, rate, PACK)
    write_manifest(PACK)
    for name, make in ICONS.items():
        canvas = make()
        size = re.search(r"_(\d+)x(\d+)$", name)
        expected = (int(size[1]), int(size[2])) if size else (128, 64)
        assert (canvas.width, canvas.height) == expected, name
        canvas.save(PACK / "Icons" / f"{name}.png")
    levelup = PACK / "Icons/Animations/Levelup_128x64"
    levelup.mkdir(parents=True)
    for i, canvas in enumerate(level_up()):
        canvas.save(levelup / f"frame_{i:02d}.png")
    (levelup / "frame_rate").write_text("4\n")

    updating_logo().save(ROOT / "assets/icons/Update/Updating_Logo_62x15.png")
    boot_logo().save(ROOT / "assets/icons/Update/Sillage_Boot_104x26.png")
    updating_icon().save(ROOT / "assets/icons/Update/Updating_32x40.png")
    folder = ROOT / "assets/icons/Common/Loading_24"
    for old in folder.glob("frame_*.png"):
        old.unlink()
    for i, canvas in enumerate(loading_spinner()):
        canvas.save(folder / f"frame_{i + 1:02d}.png")
    (folder / "frame_rate").write_text("6\n")
    passport_background().save(ROOT / "assets/icons/Passport/passport_128x64.png")
    folder = ROOT / "assets/slideshow/firstboot"
    for old in folder.glob("frame_*.png"):
        old.unlink()
    for i, canvas in enumerate(slideshow_firstboot()):
        canvas.save(folder / f"frame_{i:02d}.png")
    slideshow_update().save(ROOT / "assets/slideshow/update_default/frame_00.png")


def preview(folder):
    """Enlarged pictures on the LCD's colours, for the charter. Nothing here reaches the device"""
    folder.mkdir(parents=True, exist_ok=True)
    lcd = (255, 130, 0)
    ink = (20, 14, 8)

    def enlarge(canvas, scale=4):
        rgb = (
            canvas.image.convert("L")
            .point(lambda v: 255 if v else 0)
            .resize((canvas.width * scale, canvas.height * scale), Image.NEAREST)
        )
        return Image.merge(
            "RGB",
            [
                rgb.point(lambda v, a=a, b=b: a if v == 0 else b)
                for a, b in zip(ink, lcd)
            ],
        )

    for name, make in ANIMATIONS.items():
        frames, rate = make()
        images = [enlarge(c) for c in frames]
        images[0].save(
            folder / f"{name}.gif",
            save_all=True,
            append_images=images[1:],
            duration=1000 // rate,
            loop=0,
            optimize=True,
        )
        images[len(images) // 2].save(folder / f"{name}.png")
    for name, make in ICONS.items():
        enlarge(make()).save(folder / f"icon_{Path(name).name}.png")
    for i, c in enumerate(slideshow_firstboot()):
        enlarge(c).save(folder / f"slide_{i}.png")
    enlarge(slideshow_update()).save(folder / "slide_update.png")
    enlarge(passport_background()).save(folder / "passport.png")
    enlarge(updating_logo()).save(folder / "updating_logo.png")
    enlarge(boot_logo()).save(folder / "boot_logo.png")
    enlarge(updating_icon()).save(folder / "updating_icon.png")
    logo = Canvas(40, 40)
    mark(logo, 4, 4, 32)
    enlarge(logo, 8).save(folder / "mark_32.png")
    small = Canvas(20, 20)
    mark(small, 2, 2, 16)
    enlarge(small, 8).save(folder / "mark_16.png")
    word = Canvas(wordmark_width() + 8, 18)
    wordmark(word, 4, 4, True)
    enlarge(word, 8).save(folder / "wordmark.png")
    banner = Canvas(128, 32)
    wordmark(banner, 8, 7, True)
    for d in range(0, 104):
        banner.dot(112 - d, 20 + d // WAKE_RUN // 3, min(1.0, (1 - d / 104) * 1.6))
    banner.stamp(FIN_M, 106, 9)
    enlarge(banner, 6).save(folder / "banner.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--preview", type=Path, help="write enlarged previews to this folder"
    )
    args = parser.parse_args()
    if args.preview:
        preview(args.preview)
    else:
        write_all()


if __name__ == "__main__":
    main()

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


def anim_kelvin(frames=40):
    """A fin crosses the frame from above: the wake grows, foams, then dissolves"""
    rng = random.Random(19)
    ripples = [
        (rng.randrange(128), rng.randrange(4, 60), rng.choice((3, 4, 5)))
        for _ in range(18)
    ]
    out = []
    for f in range(frames):
        c = Canvas()
        for rx, ry, rl in ripples:
            drift = (rx - f * 128 // frames) % 128
            bob = 1 if (f + rx) % 10 < 5 else 0
            c.line(drift, ry + bob, drift + rl, ry + bob)
        apex = -8 + f * 240 // frames
        y = 34 + round(2 * math.sin(2 * math.pi * f / frames))
        # Clear the water inside the wake so that the arms read clearly
        for d in range(0, 96):
            half = d // WAKE_RUN
            for t in range(-half - 1, half + 2):
                c.set(apex - d, y + t, PAPER)
        wake(c, apex, y, 96)
        # Foam churns along the first third of the arms, and never twice the same way
        for d in range(4, 34):
            off = d // WAKE_RUN
            for sign in (-1, 1):
                if (d * 7 + f * 3 + sign) % 5 == 0:
                    c.set(apex - d, y + sign * (off + 2))
        c.stamp(FIN_M, apex - 6, y - 8, keep_out=None)
        c.line(apex - 9, y + 1, apex + 7, y + 1)
        # Bow spray
        for i in range(3):
            c.set(apex + 8 + (f + i) % 3, y + 1 - (f + i * 2) % 3)
        out.append(c)
    return out, 8


def anim_houle(frames=32):
    """The swell under a dithered moon, its light broken on the water. Each layer loops exactly"""
    rng = random.Random(4)
    stars = [(rng.randrange(128), rng.randrange(1, 20)) for _ in range(14)]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        for i, (sx, sy) in enumerate(stars):
            if (f + i * 5) % 16 < 12:
                c.set(sx, sy)
        c.disc(100, 14, 9)
        c.disc(104, 11, 8, PAPER)
        layers = ((31, 1.6, 42, 1), (40, 2.2, 54, 2), (50, 2.8, 70, 3))
        crest_y = None
        for k, (base, amp, period, cycles) in enumerate(layers):
            phase = 2 * math.pi * cycles * t
            for x in range(128):
                yy = base + round(amp * math.sin(2 * math.pi * x / period - phase))
                for y in range(yy + 1, 64):
                    c.set(x, y, PAPER)
                c.set(x, yy)
                if k == 2:
                    for y in range(yy + 3, 64):
                        c.dot(x, y, min(0.75, (y - yy) / 26))
                    # Foam where the front wave is at its highest
                    if yy <= base - 2 and (x * 3 + f) % 4 == 0:
                        c.set(x, yy - 1)
                if k == 1:
                    for y in range(yy + 2, min(yy + 7, 64)):
                        c.dot(x, y, 0.14)
                if k == 1 and x == 62:
                    crest_y = yy
            if k == 1:
                bob = crest_y
                fin_x = 52
                for j, row in enumerate(FIN_L):
                    for i, ch in enumerate(row):
                        if ch == "#":
                            c.set(fin_x + i, bob - len(FIN_L) + 2 + j)
                for x in range(fin_x, fin_x + 17):
                    yy = base + round(amp * math.sin(2 * math.pi * x / period - phase))
                    c.set(x, yy + 1)
                    for y in range(yy + 2, yy + 4):
                        c.set(x, y, PAPER)
            # The moon's glitter, in paper, on the two nearest waves
            if k >= 1:
                for row in range(0, 4):
                    y = base + 4 + row * 3
                    half = 2 + row
                    shift = round(2 * math.sin(2 * math.pi * (t * 2 + row / 4)))
                    if (f // 2 + row) % 4 != 0:
                        c.line(100 - half + shift, y, 100 + half + shift, y, PAPER)
        out.append(c)
    return out, 6


def anim_phare(frames=30):
    """A lighthouse at night. The beam sweeps, stars pulse, and its light runs on the sea"""
    rng = random.Random(11)
    stars = [(rng.randrange(128), rng.randrange(0, 36)) for _ in range(22)]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas(paper=INK)
        for i, (sx, sy) in enumerate(stars):
            if (f + i * 4) % 15 < 12:
                c.set(sx, sy, PAPER)
        cx, cy = 31, 21
        angle = 360 * t
        for spread_sign in (0, 180):
            a0 = math.radians(angle + spread_sign)
            for r in range(5, 112):
                level = max(0.0, 0.85 - r / 130)
                for w in range(-(r // 7), r // 7 + 1):
                    ax = cx + r * math.cos(a0) - w * math.sin(a0)
                    ay = cy - (r * math.sin(a0) + w * math.cos(a0)) * 0.55
                    if ay < 46:
                        c.dot(round(ax), round(ay), level, PAPER)
        # Rock
        for x in range(10, 56):
            top = 52 - round(5 * math.sin(math.pi * (x - 10) / 46))
            for y in range(top, 64):
                c.set(x, y, INK)
            c.set(x, top, PAPER)
        # Tower
        for y in range(25, 48):
            half = 3 + (y - 25) // 7
            for x in range(cx - half, cx + half + 1):
                c.set(x, y, PAPER)
            if 31 <= y < 35 or 40 <= y < 44:
                for x in range(cx - half + 1, cx + half):
                    c.set(x, y, INK)
        c.box(cx - 3, 18, 7, 7, PAPER)
        c.box(cx - 2, 19, 5, 5, INK)
        c.box(cx - 1, 20, 3, 3, PAPER)
        c.box(cx - 4, 16, 9, 2, PAPER)
        c.set(cx, 15, PAPER)
        # Sea, brighter where the beam touches it
        glint = cx + 74 * abs(math.cos(math.radians(angle)))
        for k, (base, cycles) in enumerate(((50, 1), (56, 2), (61, 3))):
            for x in range(128):
                yy = base + round(
                    1.5 * math.sin(2 * math.pi * x / 36 - 2 * math.pi * cycles * t + k)
                )
                if x < 56 and yy < 52 and k == 0:
                    continue
                if (x + k * 3) % 5 != 4:
                    c.set(x, yy, PAPER)
                if abs(x - glint) < 10 - k * 2 and x >= 56:
                    c.set(x, yy + 1, PAPER)
        out.append(c)
    return out, 6


def anim_budget(frames=36):
    """A mast sends arcs that travel out and fade, and chevrons count the airtime"""
    out = []
    for f in range(frames):
        c = Canvas()
        water_line(c, 52, phase=2 * math.pi * f / frames, amp=1, period=32)
        for x in range(128):
            for y in range(55, 64):
                c.dot(x, y, 0.08 + (y - 55) * 0.03)
        mx, my = 30, 21
        c.line(mx, my, mx, 51)
        c.line(mx, my + 6, mx - 5, 51)
        c.line(mx, my + 6, mx + 5, 51)
        c.line(mx - 3, my + 14, mx + 3, my + 14)
        c.line(mx - 4, my + 22, mx + 4, my + 22)
        c.box(mx - 1, my - 1, 3, 3)
        # Five arcs leave while the budget fills. Once emission stops, the last ones finish
        # their way out: nothing is on air by the end of the loop
        for emitted in range(0, 20, 4):
            age = f - emitted
            if age >= 0:
                r = 4 + age * 3
                level = max(0.0, 1 - r / 61)
                if level:
                    c.arc(mx, my, r, -55, 55, INK, level)
        if f < 18 and f % 4 < 2:
            c.disc(mx, my, 3)
        filled = min(11, f * 11 // 18) if f < 18 else 11 - (f - 18) * 11 // 18
        c.box(68, 37, 58, 12, PAPER)
        chevrons(c, 70, 40, 11, height=7, gap=5, filled=filled)
        c.line(68, 36, 125, 36)
        c.line(68, 49, 125, 49)
        out.append(c)
    return out, 6


def anim_banc(frames=36):
    """Below the surface: light falls, a school swims by, kelp sways, bubbles rise"""
    fish = (
        (".###..#", "#.#####", ".###..#"),
        (".###...", "#.#####", ".###.##"),
        (".###.##", "#.#####", ".###..."),
    )
    rng = random.Random(7)
    school = [
        (rng.randrange(0, 34), rng.randrange(-9, 10), rng.randrange(628) / 100)
        for _ in range(9)
    ]
    bubbles = [(rng.randrange(128), rng.randrange(frames)) for _ in range(7)]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        # Shafts of light, leaning with the swell
        for sx, width in ((24, 7), (66, 10), (104, 6)):
            lean = 3 * math.sin(2 * math.pi * t + sx)
            for y in range(11, 56):
                d = (y - 11) / 45
                x0 = sx + round(d * (14 + lean))
                for x in range(x0, x0 + width + round(d * 6)):
                    c.dot(x, y, 0.16 * (1 - d))
        water_line(c, 7, phase=2 * math.pi * t, amp=1, period=24)
        water_line(c, 10, phase=-2 * math.pi * t, amp=1, period=31, level=0.5)
        for x in range(128):
            bed = 58 + round(2 * math.sin(x / 11) + 1.5 * math.sin(x / 5.3))
            for y in range(bed, 64):
                c.dot(x, y, min(1.0, 0.35 + (y - bed) * 0.2))
            c.set(x, bed)
        for bx, stems in ((14, 3), (84, 2), (112, 3)):
            for s in range(stems):
                base_x = bx + s * 5
                height = 16 + s * 6
                for h in range(height):
                    sway = round((h / 8) * math.sin(2 * math.pi * t + s + h / 7))
                    c.set(base_x + sway, 58 - h)
                    if h % 5 == 2:
                        c.set(base_x + sway + 1 + (h // 5) % 2 * -2, 58 - h)
        cx = -30 + f * 190 // frames
        for i, (dx, dy, ph) in enumerate(school):
            x = cx - dx
            y = 32 + dy + round(2 * math.sin(2 * math.pi * t * 2 + ph))
            tail = (0, 1, 0, 2)[(f + i) % 4]
            c.box(x - 1, y - 1, 9, 5, PAPER)
            c.stamp(fish[tail], x, y, flip=True)
        for bx, start in bubbles:
            age = (f - start) % frames
            if age < 24:
                y = 56 - age * 2
                x = bx + round(math.sin(age / 2))
                c.set(x, y)
                if age > 10:
                    c.set(x + 1, y)
                    c.set(x, y - 1)
                    c.set(x + 1, y - 1)
        out.append(c)
    return out, 6


def ellipse(canvas, cx, cy, rx, ry, value=INK, level=1.0):
    steps = max(12, rx * 5)
    for i in range(steps):
        a = 2 * math.pi * i / steps
        canvas.dot(
            round(cx + rx * math.cos(a)), round(cy + ry * math.sin(a)), level, value
        )


def anim_ronds(frames=32):
    """Two drops fall on still water. Their rings meet, spread and fade to nothing"""
    rng = random.Random(23)
    ripples = [
        (rng.randrange(120), rng.randrange(20, 62), rng.choice((3, 5, 7)))
        for _ in range(12)
    ]
    drops = ((0, 48, 34, 1.0), (11, 88, 44, 0.8))
    out = []
    for f in range(frames):
        c = Canvas()
        for i, (rx, ry, rl) in enumerate(ripples):
            shift = round(math.sin(2 * math.pi * f / frames + i))
            c.line(rx + shift, ry, rx + rl + shift, ry, INK, 0.5)
        for start, x, y, strength in drops:
            age = f - start
            # The drop falls during the frames just before it lands, across the loop if needed
            fall = (start - f) % frames
            if 0 < fall <= 5:
                c.box(x, y - fall * 7, 2, 3)
            if age < 0:
                continue
            for ring in range(3):
                ring_age = age - ring * 5
                if ring_age <= 0:
                    continue
                rx = ring_age * 3
                level = max(0.0, (1 - ring_age / 20) * strength)
                if level:
                    ellipse(c, x, y, rx, max(1, rx * 2 // 5), INK, min(1.0, level * 1.4))
            if age < 4:
                for side in (-1, 1):
                    c.set(x + side * (2 + age * 2), y - 3 + abs(age - 2))
                    c.set(x + side * (1 + age), y - 5 + abs(age - 2) * 2)
        out.append(c)
    return out, 7


def anim_ecoute(frames=40):
    """Listening: a live spectrum above its waterfall. Receiving is free, and always allowed"""
    rng = random.Random(31)
    noise = [[rng.random() for _ in range(frames)] for _ in range(120)]

    def power(col, when):
        when %= frames
        value = noise[col][when] * 0.22
        # A remote: short pulses on one channel
        if when % 10 < 6 and when % 2 == 0 and abs(col - 22) <= 1:
            value = 1.0
        # A sensor: a narrow carrier that drifts gently
        centre = 60 + round(3 * math.sin(2 * math.pi * when / frames))
        if 8 <= when < 30 and abs(col - centre) <= 1:
            value = max(value, 0.8 - abs(col - centre) * 0.25)
        # A wide burst, once per loop
        if 28 <= when < 36 and abs(col - 96) <= 7:
            value = max(value, 0.7 - abs(col - 96) * 0.05)
        return value

    out = []
    for f in range(frames):
        c = Canvas()
        c.frame(2, 1, 124, 62, cut=2)
        c.line(4, 27, 123, 27)
        for col in range(120):
            height = round(power(col, f) * 20)
            c.line(4 + col, 25, 4 + col, 25 - height)
            for row in range(33):
                level = power(col, f - row - 1)
                if level > 0.18:
                    c.dot(4 + col, 28 + row, min(1.0, level * 1.5) * (1 - row / 70))
        out.append(c)
    return out, 8


def anim_bouee(frames=36):
    """Dawn at sea: a buoy rocks and blinks, a gull crosses, the low sun lights the water"""
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas()
        horizon = 30
        for y in range(4, horizon):
            for x in range(128):
                d = math.hypot(x - 94, (y - horizon) * 1.6)
                if d > 12:
                    c.dot(x, y, max(0.0, 0.3 - d / 110))
        c.disc(94, horizon, 12, PAPER)
        c.arc(94, horizon, 12, 0, 180)
        for y in range(horizon + 1, 64):
            for x in range(128):
                c.set(x, y, PAPER)
        c.line(0, horizon, 127, horizon)
        for row in range(horizon + 3, 64, 3):
            spread = 4 + (row - horizon) // 2
            for k in range(5):
                x = (k * 41 + row * row * 7 + f * 128 // frames) % 128
                c.line(x, row, x + 4 + k, row, INK, 0.6)
            shift = round(2 * math.sin(2 * math.pi * (t + row / 16)))
            c.line(94 - spread + shift, row, 94 + spread + shift, row, PAPER)
            c.line(94 - spread // 2 + shift, row, 94 + spread // 2 + shift, row)
        bob = round(2 * math.sin(2 * math.pi * t))
        lean = round(2 * math.sin(2 * math.pi * t + 1))
        bx, by = 34, 46 + bob
        c.line(bx, by - 18, bx + lean, by - 28)
        for j in range(16):
            half = 2 + j // 3
            x0 = bx + lean * (16 - j) // 16
            c.box(x0 - half, by - 16 + j, half * 2 + 1, 1)
            if 5 <= j < 9:
                c.box(x0 - half + 1, by - 16 + j, half * 2 - 1, 1, PAPER)
        c.box(bx + lean - 1, by - 31, 3, 3)
        if f % 12 < 2:
            c.arc(bx + lean, by - 30, 5, 0, 360)
            c.arc(bx + lean, by - 30, 8, 0, 360, INK, 0.5)
        for x in range(bx - 13, bx + 14):
            yy = by + round(math.sin(x / 3 + 2 * math.pi * t))
            c.set(x, yy)
            for y in range(yy + 1, min(64, by + 7)):
                c.set(x, y, PAPER)
        gx = -12 + f * 152 // frames
        gy = 13 + round(2 * math.sin(4 * math.pi * t))
        wing = (2, 1, -1, 1)[f % 4]
        c.line(gx - 5, gy - wing, gx, gy)
        c.line(gx, gy, gx + 5, gy - wing)
        out.append(c)
    return out, 6


def anim_abysse(frames=40):
    """In the deep, a fin passes unseen: only the plankton it wakes gives it away"""
    rng = random.Random(41)
    plankton = [
        (rng.randrange(128), rng.randrange(64), rng.randrange(628) / 100)
        for _ in range(340)
    ]
    out = []
    for f in range(frames):
        t = f / frames
        c = Canvas(paper=INK)
        for i, (x, y, ph) in enumerate(plankton):
            # The passage reaches this column when the fin does, then fades
            passing = (x + 24) / 5
            age = f - passing
            path_y = 32 + 8 * math.sin(2 * math.pi * x / 128)
            near = abs(y - path_y)
            lit = 0 <= age < 9 and near < 7 + age * 2
            if lit and (age < 4 or (i + f) % 2 == 0):
                c.set(x, y, PAPER)
                if age < 2:
                    c.set(x + 1, y, PAPER)
            elif i % 9 == 0 and (f + i) % 20 < 5:
                c.set(x, y + round(math.sin(2 * math.pi * t + ph)), PAPER)
        fx = -24 + f * 5
        fy = 32 + round(8 * math.sin(2 * math.pi * fx / 128))
        c.stamp(FIN_M, fx - 6, fy - 8, PAPER)
        out.append(c)
    return out, 8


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


def write_manifest(root):
    lines = ["Filetype: Flipper Animation Manifest", "Version: 1", ""]
    for name in ANIMATIONS:
        lines += [
            f"Name: {name}",
            "Min butthurt: 0",
            "Max butthurt: 18",
            "Min level: 1",
            "Max level: 30",
            "Weight: 3",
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
    c = icon(46, 49)
    c.frame2(0, 0, 46, 49, cut=2)
    w = 30
    if mood == "happy":
        c.disc(34, 11, 5)
        c.disc(34, 11, 3, PAPER)
        water = w
        amp = 1
    elif mood == "okay":
        c.disc(34, 11, 5, INK, 0.5)
        water = w + 1
        amp = 2
    else:
        water = w + 4
        amp = 3
        for i, x in enumerate(range(8, 44, 5)):
            c.line(x, 5 + i % 3 * 2, x - 2, 11 + i % 3 * 2)
        for x in range(6, 42):
            c.dot(x, 3 + (x % 5 == 0), 0.6)
    fin_y = water - 1
    c.stamp(FIN_L, 15, fin_y - len(FIN_L) + 1)
    for x in range(3, 43):
        y = water + round(amp * math.sin(x / 3.2))
        for yy in range(y + 1, 46):
            c.set(x, yy, PAPER)
        c.set(x, y)
        for yy in range(y + 2, 46):
            c.dot(x, yy, min(0.6, (yy - y) / 22))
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


def updating_logo():
    c = icon(62, 15)
    wordmark(c, 0, 0, False)
    for d in range(0, 61):
        c.dot(60 - d, 9 + d // 12, min(1.0, (1 - d / 62) * 1.8))
    return c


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
    c = Canvas()
    c.frame2(0, 0, 128, 64, cut=4)
    # Portrait goes at (11, 2), 46x49
    c.line(5, 8, 5, 22)
    c.line(5, 30, 5, 44)
    # XP bar: the firmware paints the unearned part white from x = 123 to the left, in 45-49
    c.box(58, 45, 66, 5)
    c.set(58, 45, PAPER)
    c.set(58, 49, PAPER)
    c.set(123, 45, PAPER)
    c.set(123, 49, PAPER)
    wordmark(c, 8, 54, False)
    for d in range(0, 66):
        c.dot(122 - d, 57 + (d // WAKE_RUN) // 7, min(1.0, (1 - d / 66) * 1.5))
    chevrons(c, 106, 53, 3, height=7, gap=5)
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
            ("Airtime left: Momentum >", "Protocols > Radio Budget"), slide_budget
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
    updating_icon().save(ROOT / "assets/icons/Update/Updating_32x40.png")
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

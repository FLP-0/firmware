#!/usr/bin/env python3
"""Check the Sillage home screen animations against documentation/DIRECTION_ARTISTIQUE.md.

Run from anywhere, with a Python that has Pillow, like scripts/sillage_art.py:
    python3 scripts/sillage_art_check.py

It draws every animation again with scripts/sillage_art.py and checks, for each one:
- its format: 128x64, 4 frames per second, 32 to 54 frames
- that the pack in assets/packs/Sillage is what the script draws, pixel for pixel
- the rules of motion that can be measured: a loop without a jump, nothing that only moves
  under the status bar, a dither that stays put on the screen, no pixel noise
- that only the two listed animations have a black background

The limits on motion were set on the nine animations of slg-008, then left alone: they tell a
new animation apart from a noisy or jumpy one, they do not tell a good one from a dull one.
Exits with 1 when a check fails.
"""

import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sillage_art as art  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
WIDTH, HEIGHT = 128, 64

# From the charter
FRAME_RATE = 4
FRAMES_MIN, FRAMES_MAX = 32, 54
BLACK_BACKGROUND = {"Sillage_Phare_128x64", "Sillage_Abysse_128x64"}
# Moods of the firmware, and levels of Momentum
MOODS = range(0, 15)
LEVELS = range(1, 31)
# Animations left to draw from, whatever the mood and the level
CHOICE_MIN = 6

# The last frame may differ from the first by no more than two frames in a row ever do.
# Highest on slg-008: 1.04, for Ecoute. A loop cut in the middle of a movement is at 1.4 to
# 3.5. One cut in a quiet stretch, where little is left to jump, is not told apart
SEAM_LIMIT = 1.1
# Share of all the pixels that change which may be in the rows the status bar covers.
# Highest on slg-008: 0.13, for Temps, whose waves rise that far
STATUS_BAR_SHARE_LIMIT = 0.15
# Lone pixels that appear or go, per frame: on average, and in the worst frame. A lone pixel
# has none of its eight neighbours like it. Highest on slg-008: 20.6 and 43, for Kelvin and
# Phare. The pixel noise removed from Ecoute, Banc and Abysse was in the hundreds
SPECKS_MEAN_LIMIT = 24
SPECKS_WORST_LIMIT = 48
# A dither that slides: share of the dither pixels of a frame found one or two pixels further
# in the next one, beyond those found in place. A dither pixel differs from the four pixels
# next to it. 0.04 at most on slg-008, near 1 for a dither that scrolls
SLIDE_LIMIT = 0.2
SLIDE_MIN_PIXELS = 40

failures = []


def check(name, condition, detail=""):
    print(
        f"{'ok  ' if condition else 'FAIL'} {name}"
        + (f": {detail}" if detail and not condition else "")
    )
    if not condition:
        failures.append(name)


def grid(canvas):
    """Rows of 1 for ink and 0 for paper"""
    pixels = canvas.pixels
    return [
        [1 if pixels[x, y] == art.INK else 0 for x in range(canvas.width)]
        for y in range(canvas.height)
    ]


def specks(rows):
    """Pixels with no neighbour like them: what a dither and pixel noise are made of"""
    found = set()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            value = rows[y][x]
            if not any(
                rows[y + dy][x + dx] == value
                for dy in (-1, 0, 1)
                for dx in (-1, 0, 1)
                if (dx or dy) and 0 <= x + dx < WIDTH and 0 <= y + dy < HEIGHT
            ):
                found.add((x, y, value))
    return found


def dither(rows):
    """Pixels that differ from the four next to them: the Bayer dither, up to its densest"""
    found = set()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            value = rows[y][x]
            if not any(
                rows[y + dy][x + dx] == value
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))
                if 0 <= x + dx < WIDTH and 0 <= y + dy < HEIGHT
            ):
                found.add((x, y, value))
    return found


def measure(frames):
    """What can be measured of the rules of motion, over the whole loop"""
    rows = [grid(canvas) for canvas in frames]
    lone = [specks(r) for r in rows]
    trame = [dither(r) for r in rows]
    count = len(rows)
    steps, churn, slide = [], [], 0.0
    under_bar = everywhere = only_under_bar = 0
    for i in range(count):
        j = (i + 1) % count
        changed = {
            (x, y)
            for y in range(HEIGHT)
            for x in range(WIDTH)
            if rows[i][y][x] != rows[j][y][x]
        }
        steps.append(len(changed))
        top = sum(1 for _, y in changed if y < art.SKY_TOP)
        under_bar += top
        everywhere += len(changed)
        only_under_bar += bool(changed) and top == len(changed)
        positions = {(x, y) for x, y, _ in lone[i] | lone[j]}
        churn.append(len(changed & positions))
        if min(len(trame[i]), len(trame[j])) >= SLIDE_MIN_PIXELS:
            stay = len(trame[i] & trame[j])
            for dx, dy in (
                (1, 0),
                (-1, 0),
                (0, 1),
                (0, -1),
                (2, 0),
                (-2, 0),
                (0, 2),
                (0, -2),
                (1, 1),
                (1, -1),
                (-1, 1),
                (-1, -1),
            ):
                moved = len({(x + dx, y + dy, v) for x, y, v in trame[i]} & trame[j])
                slide = max(slide, (moved - stay) / max(len(trame[i]), len(trame[j])))
    ink = sum(sum(map(sum, r)) for r in rows) / (count * WIDTH * HEIGHT)
    return {
        "seam": steps[-1] / max(1, max(steps[:-1])),
        "under_bar": under_bar / max(1, everywhere),
        "only_under_bar": only_under_bar,
        "specks_mean": sum(churn) / count,
        "specks_worst": max(churn),
        "slide": slide,
        "ink": ink,
    }


def check_animation(name, frames, rate):
    """The rules of the charter that a drawn animation can be held to"""
    short = name.removeprefix("Sillage_").removesuffix("_128x64")
    sizes = {(canvas.width, canvas.height) for canvas in frames}
    check(f"{short}: 128x64", sizes == {(WIDTH, HEIGHT)}, str(sizes))
    check(f"{short}: {FRAME_RATE} frames per second", rate == FRAME_RATE, str(rate))
    check(
        f"{short}: {FRAMES_MIN} to {FRAMES_MAX} frames",
        FRAMES_MIN <= len(frames) <= FRAMES_MAX,
        str(len(frames)),
    )
    if sizes != {(WIDTH, HEIGHT)} or len(frames) < 2:
        return

    m = measure(frames)
    check(
        f"{short}: the loop closes without a jump",
        m["seam"] <= SEAM_LIMIT,
        f"{m['seam']:.2f} of the largest step inside the loop",
    )
    check(
        f"{short}: no frame differs only under the status bar",
        not m["only_under_bar"],
        f"{m['only_under_bar']} frames",
    )
    check(
        f"{short}: little moves under the status bar",
        m["under_bar"] <= STATUS_BAR_SHARE_LIMIT,
        f"{100 * m['under_bar']:.0f} % of what changes",
    )
    check(
        f"{short}: no pixel noise",
        m["specks_mean"] <= SPECKS_MEAN_LIMIT
        and m["specks_worst"] <= SPECKS_WORST_LIMIT,
        f"{m['specks_mean']:.1f} lone pixels per frame, {m['specks_worst']} at worst",
    )
    check(
        f"{short}: the dither stays put",
        m["slide"] <= SLIDE_LIMIT,
        f"{m['slide']:.2f} of it slides",
    )
    black = m["ink"] > 0.5
    check(
        f"{short}: {'black' if name in BLACK_BACKGROUND else 'clear'} background",
        black == (name in BLACK_BACKGROUND),
        f"{100 * m['ink']:.0f} % of ink",
    )


def same_pixels(left, right):
    with Image.open(left) as a, Image.open(right) as b:
        return a.size == b.size and a.convert("1").tobytes() == b.convert("1").tobytes()


def check_repeatable():
    """Twice the same drawing: nothing may depend on the run"""
    different = []
    for name, make in art.ANIMATIONS.items():
        first, _ = make()
        second, _ = make()
        if [c.image.tobytes() for c in first] != [c.image.tobytes() for c in second]:
            different.append(name)
    check("two runs draw the same frames", not different, ", ".join(different))


def check_pack():
    """The pack in the repository is what the script draws today, and nothing else"""
    written = REPO / "assets/packs/Sillage/Anims"
    with tempfile.TemporaryDirectory() as folder:
        drawn = Path(folder) / "Anims"
        for name, make in art.ANIMATIONS.items():
            frames, rate = make()
            art.write_animation(name, frames, rate, Path(folder))
        art.write_manifest(Path(folder))

        expected = {
            p.relative_to(drawn).as_posix() for p in drawn.rglob("*") if p.is_file()
        }
        present = {
            p.relative_to(written).as_posix() for p in written.rglob("*") if p.is_file()
        }
        check(
            "the pack holds every drawn file",
            not expected - present,
            ", ".join(sorted(expected - present)[:5]),
        )
        check(
            "the pack holds nothing else",
            not present - expected,
            ", ".join(sorted(present - expected)[:5]),
        )
        stale = []
        for relative in sorted(expected & present):
            if relative.endswith(".png"):
                same = same_pixels(drawn / relative, written / relative)
            else:
                same = (drawn / relative).read_text() == (
                    written / relative
                ).read_text()
            if not same:
                stale.append(relative)
        check("the pack is what the script draws", not stale, ", ".join(stale[:5]))


def check_meta():
    """Each meta.txt describes the frames next to it"""
    wrong = []
    for name in art.ANIMATIONS:
        folder = REPO / "assets/packs/Sillage/Anims" / name
        if not (folder / "meta.txt").is_file():
            wrong.append(f"{name}: no meta.txt")
            continue
        fields = dict(
            re.findall(
                r"^([A-Z][\w ]*): (.*)$", (folder / "meta.txt").read_text(), re.M
            )
        )
        count = len(list(folder.glob("frame_*.png")))
        expected = {
            "Filetype": "Flipper Animation",
            "Width": str(WIDTH),
            "Height": str(HEIGHT),
            "Passive frames": str(count),
            "Active frames": "0",
            "Frames order": " ".join(str(i) for i in range(count)),
            "Frame rate": str(FRAME_RATE),
            "Bubble slots": "0",
        }
        wrong += [
            f"{name}: {key} is {fields.get(key)!r}"
            for key, value in expected.items()
            if fields.get(key) != value
        ]
        wrong += [
            f"{name}: frame_{i}.png is missing"
            for i in range(count)
            if not (folder / f"frame_{i}.png").is_file()
        ]
    check("meta.txt files match their frames", not wrong, "; ".join(wrong[:5]))


def check_manifest():
    """The manifest lists the animations once each, and always leaves a choice"""
    path = REPO / "assets/packs/Sillage/Anims/manifest.txt"
    text = path.read_text() if path.is_file() else ""
    entries = [
        dict(re.findall(r"^([A-Z][\w ]*): (.*)$", block, re.M))
        for block in text.split("\n\n")
        if "Name:" in block
    ]
    names = [entry.get("Name") for entry in entries]
    check(
        "the manifest lists each animation once",
        names == list(art.ANIMATIONS),
        ", ".join(str(n) for n in names),
    )

    wrong = []
    keys = ("Min butthurt", "Max butthurt", "Min level", "Max level", "Weight")
    for entry in entries:
        if not all(entry.get(key, "").isdigit() for key in keys):
            wrong.append(f"{entry.get('Name')}: a field is missing")
            continue
        low, high, first, last, weight = (int(entry[key]) for key in keys)
        if low > high or first > last or weight < 1:
            wrong.append(f"{entry.get('Name')}: an empty range or no weight")
    check("the manifest entries are well formed", not wrong, "; ".join(wrong))
    if wrong:
        return

    fewest = min(
        sum(
            int(entry["Min butthurt"]) <= mood <= int(entry["Max butthurt"])
            and int(entry["Min level"]) <= level <= int(entry["Max level"])
            for entry in entries
        )
        for mood in MOODS
        for level in LEVELS
    )
    check(
        f"every mood and level has at least {CHOICE_MIN} animations",
        fewest >= CHOICE_MIN,
        str(fewest),
    )


def main():
    check_repeatable()
    for name, make in art.ANIMATIONS.items():
        frames, rate = make()
        check_animation(name, frames, rate)
    check_pack()
    check_meta()
    check_manifest()
    print(f"\n{len(failures)} failed" if failures else "\nAll checks passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

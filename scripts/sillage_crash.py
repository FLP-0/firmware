#!/usr/bin/env python3
"""Find the code behind the addresses shown on the crash screen.

Usage: sillage_crash.py slg-007 <PC> [<LR>]

The version is the one that crashed: each version has its own addresses. Each
package folder in releases/ holds the matching firmware ELF, from slg-007 on.
"""

import glob
import gzip
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ADDR2LINE = os.path.join(
    ROOT, "toolchain", "arm64-darwin", "bin", "arm-none-eabi-addr2line"
)
FLASH = range(0x08000000, 0x08100000)
RAM = range(0x20000000, 0x20040000)


def find_elf(version):
    found = glob.glob(os.path.join(ROOT, "releases", version, "*.elf.gz"))
    if len(found) != 1:
        sys.exit(f"No firmware ELF for {version} in releases/{version}")
    return found[0]


def describe(elf, label, address):
    if address == 0:
        print(f"{label}: not saved")
    elif address in RAM:
        print(f"{label}: {address:08X} is in RAM, so most likely in an app (FAP)")
    elif address not in FLASH:
        print(f"{label}: {address:08X} is not code")
    else:
        # A return address comes just after its call, which may end the function
        query = address - 2 if label == "LR" else address
        result = subprocess.run(
            [ADDR2LINE, "-f", "-i", "-e", elf, hex(query)],
            capture_output=True,
            text=True,
            check=True,
        )
        lines = [line.replace(ROOT + os.sep, "") for line in result.stdout.split("\n")]
        print(f"{label}: {address:08X}")
        print("\n".join(f"    {line}" for line in lines if line))


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    version = sys.argv[1]
    addresses = [int(value, 16) for value in sys.argv[2:]]
    with gzip.open(find_elf(version)) as packed, tempfile.NamedTemporaryFile() as elf:
        shutil.copyfileobj(packed, elf)
        elf.flush()
        for label, address in zip(("PC", "LR"), addresses):
            describe(elf.name, label, address)


if __name__ == "__main__":
    main()

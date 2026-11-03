#!/usr/bin/env python3
"""Check a Flipper running Sillage, without transmitting and without changing anything on it.

It prints the firmware, the region, whether the radio answers, the open app and the free
memory. It leaves out what identifies the device: name, UID, Bluetooth address.

With --refusals, it also asks for a transmission outside the EU bands and checks that each one
is refused. If a refusal fails, the radio really transmits: the check stops at the first one. It
only runs on a Sillage firmware, where the radio should refuse them all.

    toolchain/arm64-darwin/bin/python3.11 scripts/sillage_device_check.py
    toolchain/arm64-darwin/bin/python3.11 scripts/sillage_device_check.py --refusals
"""

import argparse
import glob
import re
import sys
import time

import serial

INFO_KEYS = (
    "firmware_origin_fork",
    "firmware_version",
    "firmware_commit_dirty",
    "firmware_api_major",
    "firmware_api_minor",
    "hardware_region_provisioned",
    "radio_alive",
)

# Outside each band edge, and the bands used elsewhere in the world. The CC1101 rounds down by up
# to 397 Hz: 1 Hz above an upper edge lands back inside the band, and really transmits.
REFUSED_HZ = (315000000, 433049000, 434791000, 868149000, 868551000, 915000000)
EU_BANDS_HZ = ((433050000, 434790000), (868150000, 868550000))
CC1101_QUARTZ_HZ = 26000000
CC1101_FDIV = 0x10000


def tuned_hz(frequency):
    """The frequency the radio really tunes to, as in cc1101_set_frequency()"""
    word = frequency * CC1101_FDIV // CC1101_QUARTZ_HZ
    return word * CC1101_QUARTZ_HZ // CC1101_FDIV


def in_eu_band(frequency):
    return any(start <= frequency <= end for start, end in EU_BANDS_HZ)


class Flipper:
    def __init__(self, path):
        self.port = serial.Serial(path, 230400, timeout=0.2, write_timeout=3)
        time.sleep(0.5)
        self.port.read(16384)
        self.run("")

    def run(self, command, limit=5):
        self.port.write(command.encode() + b"\r")
        end = time.time() + limit
        out = b""
        while time.time() < end:
            out += self.port.read(1024)
            if out.rstrip().endswith(b">:"):
                break
        text = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", out.decode(errors="ignore"))
        return text.replace("\r", "").split("\n", 1)[-1].rsplit(">:", 1)[0].strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--refusals", action="store_true")
    parser.add_argument("--port", help="serial port, found automatically by default")
    args = parser.parse_args()

    ports = [args.port] if args.port else glob.glob("/dev/cu.usbmodemflip*")
    if not ports:
        sys.exit("No Flipper found")
    flipper = Flipper(ports[0])

    info = {}
    for line in flipper.run("device_info", 10).splitlines():
        key, _, value = line.partition(":")
        info[key.strip()] = value.strip()
    for key in INFO_KEYS:
        print(f"{key}: {info.get(key, '?')}")
    print(flipper.run("loader info"))
    print(flipper.run("free").splitlines()[0])

    if not args.refusals:
        return

    if info.get("firmware_origin_fork") != "Sillage":
        sys.exit(
            "Not a Sillage firmware: refusal checks skipped, they could really transmit"
        )
    if "No application" not in flipper.run("loader info"):
        sys.exit("An app is open: close it first, it may hold the radio")

    if any(in_eu_band(tuned_hz(frequency)) for frequency in REFUSED_HZ):
        sys.exit("A test frequency tunes inside an EU band: it would really transmit")

    for frequency in REFUSED_HZ:
        answer = flipper.run(f"subghz tx 123456 {frequency} 400 1 0", 8)
        if "refused" not in answer.lower():
            # Each further request could transmit too
            sys.exit(f"{frequency} Hz: NOT REFUSED, stopping: {answer[:80]}")
        print(f"{frequency} Hz: refused")


if __name__ == "__main__":
    main()

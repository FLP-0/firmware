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
# Inside a band but too close to its edge. Before slg-005, these really transmit.
REFUSED_AT_EDGE_HZ = (433055000, 434785000, 868155000, 868545000)
ALLOWED_CARRIERS_HZ = ((433062500, 434777500), (868162500, 868537500))
CC1101_QUARTZ_HZ = 26000000
CC1101_FDIV = 0x10000


def tuned_hz(frequency):
    """The frequency the radio really tunes to, as in cc1101_set_frequency()"""
    word = frequency * CC1101_FDIV // CC1101_QUARTZ_HZ
    return word * CC1101_QUARTZ_HZ // CC1101_FDIV


def in_bands(frequency, bands):
    return any(start <= frequency <= end for start, end in bands)


def has_edge_margin(version):
    match = re.fullmatch(r"slg-(\d+)", version)
    return bool(match) and int(match[1]) >= 5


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
    if "firmware_fault_thread" in info:
        print(
            f"last crash: PC {info['firmware_fault_pc']} LR {info['firmware_fault_lr']}, "
            f"thread {info['firmware_fault_thread']}, "
            f"{info['firmware_fault_uptime']} ms after boot"
        )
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

    requests = REFUSED_HZ
    bands = EU_BANDS_HZ
    if has_edge_margin(info.get("firmware_version", "")):
        requests += REFUSED_AT_EDGE_HZ
        bands = ALLOWED_CARRIERS_HZ
    else:
        print("Band edge margin not checked: this version would really transmit")

    if any(in_bands(tuned_hz(frequency), bands) for frequency in requests):
        sys.exit("A test frequency tunes to an allowed one: it would really transmit")

    for frequency in requests:
        answer = flipper.run(f"subghz tx 123456 {frequency} 400 1 0", 8)
        if "refused" not in answer.lower():
            # Each further request could transmit too
            sys.exit(f"{frequency} Hz: NOT REFUSED, stopping: {answer[:80]}")
        print(f"{frequency} Hz: refused")


if __name__ == "__main__":
    main()

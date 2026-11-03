#!/usr/bin/env python3
"""Check a Flipper running Sillage, without transmitting and without changing anything on it.

It prints the firmware, the region, whether the radio answers, the open app and the free
memory. It leaves out what identifies the device: name, UID, Bluetooth address.

With --refusals, it also asks for a transmission outside the EU bands and checks that each one
is refused. That only runs on a Sillage firmware: on another one, the radio could really
transmit.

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
    "firmware_dirty",
    "firmware_api_major",
    "firmware_api_minor",
    "hardware_region",
    "radio_alive",
    "radio_stack_type",
)

# Just outside each band edge, and the bands used elsewhere in the world
REFUSED_HZ = (315000000, 433049999, 434790001, 868149999, 868550001, 915000000)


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

    failed = 0
    for frequency in REFUSED_HZ:
        answer = flipper.run(f"subghz tx 123456 {frequency} 400 1 0", 8)
        refused = "refused" in answer.lower()
        failed += not refused
        print(
            f"{frequency} Hz: {'refused' if refused else 'NOT REFUSED: ' + answer[:80]}"
        )
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()

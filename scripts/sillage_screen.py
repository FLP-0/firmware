#!/usr/bin/env python3
"""Save what the Flipper's screen shows as a PNG, to check a visual on the real device.

It only reads the screen stream over RPC: it sends no input and starts no app. Close qFlipper
and any other program holding the serial port first.

    toolchain/arm64-darwin/bin/python3.11 scripts/sillage_screen.py screen.png
"""

import argparse
import glob
import sys
import time

import serial
from PIL import Image

FRAME_SIZE = 128 * 64 // 8
WIRE_VARINT = 0
WIRE_BYTES = 2
FIELD_START_STREAM = 20
FIELD_STOP_STREAM = 21
FIELD_FRAME = 22
FIELD_STOP_SESSION = 19
FIELD_FRAME_DATA = 1
LCD_INK = (20, 14, 8)
LCD_PAPER = (255, 130, 0)


def varint(value):
    out = bytearray()
    while value > 0x7F:
        out.append((value & 0x7F) | 0x80)
        value >>= 7
    out.append(value)
    return bytes(out)


def request(command_id, field):
    """A Main message with a command id and one empty sub-message"""
    body = varint(1 << 3 | WIRE_VARINT) + varint(command_id)
    body += varint(field << 3 | WIRE_BYTES) + varint(0)
    return varint(len(body)) + body


def read_varint(data, pos):
    value = shift = 0
    while True:
        byte = data[pos]
        pos += 1
        value |= (byte & 0x7F) << shift
        shift += 7
        if not byte & 0x80:
            return value, pos


def fields(data):
    """Walk the fields of a protobuf message"""
    pos = 0
    while pos < len(data):
        tag, pos = read_varint(data, pos)
        number, wire = tag >> 3, tag & 7
        if wire == WIRE_VARINT:
            value, pos = read_varint(data, pos)
        elif wire == WIRE_BYTES:
            size, pos = read_varint(data, pos)
            value = data[pos : pos + size]
            pos += size
        else:
            raise ValueError(f"unexpected wire type {wire}")
        yield number, value


def read_frame(port, limit):
    """Read messages until a screen frame arrives"""
    buffer = bytearray()
    end = time.time() + limit
    while time.time() < end:
        buffer += port.read(4096)
        while buffer:
            try:
                size, start = read_varint(buffer, 0)
            except IndexError:
                break
            if len(buffer) < start + size:
                break
            message = bytes(buffer[start : start + size])
            del buffer[: start + size]
            for number, value in fields(message):
                if number != FIELD_FRAME:
                    continue
                for inner, data in fields(value):
                    if inner == FIELD_FRAME_DATA and len(data) == FRAME_SIZE:
                        return data
    return None


def to_image(frame, scale):
    image = Image.new("RGB", (128, 64), LCD_PAPER)
    pixels = image.load()
    for y in range(64):
        for x in range(128):
            if (frame[x + (y // 8) * 128] >> (y % 8)) & 1:
                pixels[x, y] = LCD_INK
    return image.resize((128 * scale, 64 * scale), Image.NEAREST)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", help="PNG file to write")
    parser.add_argument("--scale", type=int, default=4)
    parser.add_argument("--port", help="serial port, found automatically by default")
    args = parser.parse_args()

    ports = [args.port] if args.port else glob.glob("/dev/cu.usbmodemflip*")
    if not ports:
        sys.exit("No Flipper found")

    with serial.Serial(ports[0], 230400, timeout=0.2, write_timeout=3) as port:
        time.sleep(0.5)
        port.read(16384)
        port.write(b"start_rpc_session\r")
        time.sleep(0.5)
        port.read(4096)
        port.write(request(1, FIELD_START_STREAM))
        frame = read_frame(port, 5)
        port.write(request(2, FIELD_STOP_STREAM))
        time.sleep(0.2)
        port.write(request(3, FIELD_STOP_SESSION))
        time.sleep(0.2)

    if frame is None:
        sys.exit(
            "No frame received: the GUI may be stuck, and the serial port with it. "
            "Hold Left + Back on the Flipper to restart it"
        )
    to_image(frame, args.scale).save(args.output)
    print(f"Saved {args.output}")


if __name__ == "__main__":
    main()

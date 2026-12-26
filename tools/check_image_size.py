#!/usr/bin/env python3
"""Fail when a firmware image is larger than its app slot (#507).

  tools/check_image_size.py [--min-free BYTES] [--partitions FILE | --slot BYTES]
                            BUILD [BUILD ...]

BUILD is a PlatformIO build directory (`.pio/build/esp32dev`), holding
`firmware.bin` and the `partitions.bin` PlatformIO writes from the
environment's partition table, or a `firmware.bin` itself, whose directory
then holds `partitions.bin`. --partitions names the table instead, as the
binary PlatformIO writes or as its CSV source; --slot gives the slot's size in
bytes outright.

The slot is the smallest app partition of the table: an OTA update writes the
image to whichever slot is not running, so it must fit each of them.

PlatformIO's own "used N bytes from M bytes" counts the sections it links, not
the file written to the slot, which is larger: on espressif32 8.0.0 the
Standard example reports 1297107 of 1310720 bytes and its firmware.bin is
1332496 bytes, 21776 over. This check reads the file.

Prints one line per build, the image's size, the slot's size, both in bytes,
and the share of the slot used. Exits 1 when an image is larger than its slot,
or leaves fewer than --min-free bytes free (default 0); 2 when a build or its
partition table cannot be read.
"""
import argparse
import os
import re
import struct
import sys

ENTRY = 32
MAGIC = b"\xaa\x50"
APP_TYPE = 0x00


def parse_size(text):
    """A CSV size field: decimal, 0x hex, or with a K or M suffix."""
    t = text.strip()
    m = re.fullmatch(r"(0[xX][0-9a-fA-F]+|\d+)\s*([kKmM]?)", t)
    if not m:
        raise ValueError(f"unreadable size {text!r}")
    n = int(m.group(1), 0)
    unit = m.group(2).upper()
    return n * {"": 1, "K": 1024, "M": 1024 * 1024}[unit]


def app_slots_bin(data):
    """(label, size) of each app partition in a binary partition table."""
    slots = []
    for i in range(0, len(data) - ENTRY + 1, ENTRY):
        entry = data[i:i + ENTRY]
        if entry[:2] != MAGIC:
            break  # 0xFF padding or the MD5 entry ends the table
        ptype = entry[2]
        _offset, size = struct.unpack_from("<II", entry, 4)
        label = entry[12:28].split(b"\0", 1)[0].decode("ascii", "replace")
        if ptype == APP_TYPE:
            slots.append((label, size))
    return slots


def app_slots_csv(text):
    """(label, size) of each app partition in a CSV partition table."""
    slots = []
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        fields = [f.strip() for f in line.split(",")]
        if len(fields) < 5:
            continue
        name, ptype, size = fields[0], fields[1].lower(), fields[4]
        if ptype in ("app", "0", "0x0", "0x00"):
            slots.append((name, parse_size(size)))
    return slots


def app_slots(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:2] == MAGIC:
        return app_slots_bin(data)
    return app_slots_csv(data.decode("utf-8", "replace"))


def locate(build):
    """(firmware.bin, partitions.bin or None) of a build argument."""
    if os.path.isdir(build):
        image = os.path.join(build, "firmware.bin")
    else:
        image = build
    table = os.path.join(os.path.dirname(image), "partitions.bin")
    return image, (table if os.path.isfile(table) else None)


def check(build, slot=None, partitions=None, min_free=0):
    """Print the result for one build; return its exit status."""
    image, table = locate(build)
    if not os.path.isfile(image):
        print(f"error: {image}: no firmware image; build it first")
        return 2
    used = os.path.getsize(image)
    label = "--slot"
    if slot is None:
        table = partitions or table
        if table is None:
            print(f"error: {image}: no partitions.bin beside it; "
                  "give --partitions or --slot")
            return 2
        try:
            slots = app_slots(table)
        except (OSError, ValueError) as e:
            print(f"error: {table}: {e}")
            return 2
        if not slots:
            print(f"error: {table}: no app partition in the table")
            return 2
        label, slot = min(slots, key=lambda s: s[1])
    free = slot - used
    if free < 0:
        print(f"FAIL: {image} is {used} bytes, larger than its app slot "
              f"({label}) of {slot} bytes by {-free} bytes")
        return 1
    share = 100.0 * used / slot
    line = (f"{image} is {used} bytes of its app slot ({label}) of "
            f"{slot} bytes: {share:.1f}% used, {free} bytes free")
    if free < min_free:
        print(f"FAIL: {line}, under the {min_free} bytes asked")
        return 1
    print(f"ok: {line}")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    which = ap.add_mutually_exclusive_group()
    which.add_argument("--partitions", help="partition table, .bin or .csv")
    which.add_argument("--slot", type=int, help="app slot size in bytes")
    ap.add_argument("--min-free", type=int, default=0,
                    help="bytes the slot must keep free (default 0)")
    ap.add_argument("builds", nargs="+", metavar="BUILD")
    a = ap.parse_args(argv)
    status = 0
    for b in a.builds:
        status = max(status, check(b, a.slot, a.partitions, a.min_free))
    return status


if __name__ == "__main__":
    sys.exit(main())

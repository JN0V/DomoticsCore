#!/usr/bin/env python3
"""Stack frame checker for the ESP8266 boot paths (CI-18).

Reads the `.su` files GCC writes with `-fstack-usage` and prints one warning
line per function whose frame exceeds the limit (default 1024 B, a quarter of
the ESP8266's 4096 B cont stack; BUG-42's frame was 1216 B). A warning, not a
failure: the script always exits 0.

    PLATFORMIO_BUILD_FLAGS="-fstack-usage" pio run -e esp8266dev   # FullStack
    python3 tools/check_stack_usage.py [--limit 1024] PATH [PATH ...]

Each PATH is a `.su` file or a directory searched for them, for instance the
build's `.pio/build/esp8266dev` tree. A `.su` line reads

    src/Core.cpp:42:6:void Core::begin()\t1216\tstatic

the location and the function, then the frame in bytes, then its kind
(`static`, `dynamic` or `dynamic,bounded`).
"""

import argparse
import re
import sys
from pathlib import Path
from typing import Iterator, List, NamedTuple

DEFAULT_LIMIT = 1024

# file:line:column:function — the file may hold a drive's colon, the function
# its namespaces' ones, so the line and column anchor the split.
LOCATION = re.compile(r"^(?P<file>.*?):(?P<line>\d+):(?P<col>\d+):(?P<func>.*)$")


class Frame(NamedTuple):
    function: str
    size: int
    kind: str
    location: str


def parse_su(text: str, source: str = "") -> Iterator[Frame]:
    for raw in text.splitlines():
        fields = raw.rstrip("\r").split("\t")
        if len(fields) < 2:
            continue
        try:
            size = int(fields[1])
        except ValueError:
            continue
        kind = fields[2] if len(fields) > 2 else ""
        m = LOCATION.match(fields[0])
        if m:
            func = m.group("func")
            location = f"{m.group('file')}:{m.group('line')}"
        else:
            func = fields[0]
            location = source
        yield Frame(func, size, kind, location)


def su_files(paths: List[str]) -> Iterator[Path]:
    for p in map(Path, paths):
        if p.is_dir():
            yield from sorted(p.rglob("*.su"))
        else:
            yield p


def check(paths: List[str], limit: int, out=sys.stdout, err=sys.stderr) -> int:
    """Prints a warning per frame over `limit`; returns their count."""
    over = 0
    seen = 0
    for f in su_files(paths):
        try:
            text = f.read_text(encoding="utf-8", errors="replace")
        except OSError as e:
            print(f"check_stack_usage: cannot read {f}: {e}", file=err)
            continue
        seen += 1
        for fr in parse_su(text, str(f)):
            if fr.size > limit:
                over += 1
                kind = f", {fr.kind}" if fr.kind and fr.kind != "static" else ""
                print(f"warning: stack frame of {fr.function} is {fr.size} B"
                      f" (limit {limit} B{kind}) at {fr.location}", file=out)
    if seen == 0:
        print("check_stack_usage: no .su file found; was the build run with"
              " -fstack-usage?", file=err)
    return over


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("paths", nargs="+", help=".su files or directories holding them")
    ap.add_argument("--limit", type=int, default=DEFAULT_LIMIT,
                    help=f"largest frame allowed, in bytes (default {DEFAULT_LIMIT})")
    args = ap.parse_args(argv)
    check(args.paths, args.limit)
    return 0  # A warning first, not a failure (CI-18, decided 2026-11-25).


if __name__ == "__main__":
    sys.exit(main())

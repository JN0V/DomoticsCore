#!/usr/bin/env python3
"""Warn on any stack frame over a limit in the ESP8266 boot path (CI-18).

Reads the .su files `-fstack-usage` writes next to the objects, one line per
function: `file:line:col:name<TAB>bytes<TAB>qualifier`.

  tools/check_stack_usage.py [--limit BYTES] [--path SUBSTR ...] DIR [DIR ...]

Only functions whose source file path contains one of the --path substrings
count as boot path (default: the components' own sources, DomoticsCore-*).
Prints one warning line per function over the limit, naming it and its frame
size, unless EXCEPTIONS below names it: such a frame gets no warning, and the
result names it with its reason instead (#302). A warning, not a failure
(#154): the exit code is 0 in every case, frames over the limit or none found
at all.
"""
import argparse
import os
import re
import sys

# The ESP8266 cont stack is 4 KB; a frame over a quarter of it is named
# (#154). Core::begin() once overflowed that stack on a real board, found
# only by running it; this check exists so a build names such frames first.
# Shrinking the frames it names is #302.
DEFAULT_LIMIT = 1024
DEFAULT_PATHS = ["DomoticsCore-"]

# Functions allowed over the limit, each with its reason (#302). A key is the
# function's qualified name, without return type or parameters: GCC writes a
# C++ function's .su field as its signature, e.g.
# "void DomoticsCore::logPromotedRecord(DomoticsCore::FlightRecorder&)", and
# base_name() reduces that to "DomoticsCore::logPromotedRecord" before the
# lookup; a field with no scope matches a key's last component.
EXCEPTIONS = {
    "DomoticsCore::logPromotedRecord": (
        "it returns before components start: Core::begin() calls it ahead "
        "of initializeAll(), so no component frame is ever stacked on its "
        "char[1024] for FlightRecorder::format"
    ),
}


def base_name(name):
    """The .su function field without its return type or parameter list.

    "void DomoticsCore::logPromotedRecord(DomoticsCore::FlightRecorder&)"
    gives "DomoticsCore::logPromotedRecord"; a bare C name is kept as is.
    """
    depth = 0
    cut = len(name)
    for i, c in enumerate(name):
        if c == "<":
            depth += 1
        elif c == ">":
            depth -= 1
        elif c == "(" and depth == 0:
            cut = i
            break
    head = name[:cut]
    depth = 0
    start = 0
    for i, c in enumerate(head):
        if c == "<":
            depth += 1
        elif c == ">":
            depth -= 1
        elif c == " " and depth == 0:
            start = i + 1
    return head[start:].lstrip("*&").replace("{anonymous}::", "")


def exception_for(name):
    """The EXCEPTIONS reason naming this .su function field, else None."""
    base = base_name(name)
    if base in EXCEPTIONS:
        return EXCEPTIONS[base]
    if "::" not in base:
        for key, reason in EXCEPTIONS.items():
            if key.rsplit("::", 1)[-1] == base:
                return reason
    return None


_HEAD = re.compile(r"^(.*?):\d+:\d+:(.+)$")


def parse_line(line):
    parts = line.rstrip("\n").split("\t")
    if len(parts) < 2:
        return None
    # file:line:col:name, where name may hold "::" (C++ scopes), so anchor on
    # the two numeric fields after the path instead of splitting on ":".
    m = _HEAD.match(parts[0])
    if not m:
        return None
    try:
        return m.group(1), m.group(2), int(parts[1])
    except ValueError:
        return None


def frames(dirs):
    for d in dirs:
        for root, _, files in os.walk(d):
            for f in files:
                if f.endswith(".su"):
                    with open(os.path.join(root, f), errors="replace") as fh:
                        for line in fh:
                            r = parse_line(line)
                            if r:
                                yield r


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--limit", type=int, default=DEFAULT_LIMIT)
    ap.add_argument("--path", action="append", default=None)
    ap.add_argument("dirs", nargs="+")
    a = ap.parse_args(argv)
    paths = a.path or DEFAULT_PATHS
    seen = 0
    over = []
    excused = []
    for src, name, size in frames(a.dirs):
        if not any(p in src for p in paths):
            continue
        seen += 1
        if size > a.limit:
            reason = exception_for(name)
            if reason is None:
                over.append((size, name, src))
            else:
                excused.append((size, name, src, reason))
    if seen == 0:
        print("warning: no stack-usage frame found on the boot path; "
              "was the build run with -fstack-usage?")
        return 0
    for size, name, src in sorted(over, reverse=True):
        print(f"warning: {name} uses {size} B of stack, "
              f"over the {a.limit} B limit ({src})")
    for size, name, src, reason in sorted(excused, reverse=True):
        print(f"exception: {name} uses {size} B of stack, over the "
              f"{a.limit} B limit ({src}), listed because {reason}")
    if not over:
        but = " but the named exceptions" if excused else ""
        print(f"ok: {seen} boot-path frames, none over {a.limit} B{but}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

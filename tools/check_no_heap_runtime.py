#!/usr/bin/env python3
"""Reject allocating argv, stdio, and heap members in production DOS maps."""

import argparse
import re
from pathlib import Path


RUNTIME_MEMBER_RE = re.compile(r"clib[ms]\.lib\(([^)]+)\)")
FORBIDDEN_MEMBER_STEMS = {
    "cstart",
    "cmain086",
    "___argc",
    "initargv",
    "initfile",
    "ioalloc",
    "ioexit",
    "fputs",
    "fputc",
    "flush",
    "malloc",
    "fmalloc",
    "nmalloc",
    "free",
    "ffree",
    "nfree",
    "sbrk",
    "brk",
    "grownear",
    "memavl",
    "memmax",
}


def check_map(map_path: Path) -> None:
    forbidden = []

    for match in RUNTIME_MEMBER_RE.finditer(map_path.read_text()):
        member = match.group(1).lower()
        stem = member[:-2] if member.endswith(".c") else member

        if stem in FORBIDDEN_MEMBER_STEMS or "heap" in stem:
            forbidden.append(member)
    if forbidden:
        raise SystemExit(
            f"{map_path}: allocating runtime members retained: "
            + ", ".join(sorted(set(forbidden)))
        )
    print(f"{map_path}: no argv, stdio-stream, or heap runtime members")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("maps", nargs="+", type=Path)
    args = parser.parse_args()

    for map_path in args.maps:
        check_map(map_path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

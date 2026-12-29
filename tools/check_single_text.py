#!/usr/bin/env python3
"""Require the shipping image to have one reserved small-model CODE segment."""

import argparse
from pathlib import Path

from profile_executable_size import parse_map


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("map", type=Path)
    parser.add_argument(
        "--reserve", type=lambda value: int(value, 0), default=0x200
    )
    args = parser.parse_args()

    _, segments, _, _, _ = parse_map(args.map)
    if len(segments) != 1 or segments[0]["name"] != "_TEXT":
        names = ", ".join(segment["name"] for segment in segments)
        raise SystemExit(
            f"{args.map}: expected one CODE segment named _TEXT, found {names}"
        )
    size = segments[0]["size"]
    free = 0x10000 - size
    if free < args.reserve:
        raise SystemExit(
            f"{args.map}: _TEXT has {free} bytes free; "
            f"requires at least {args.reserve}"
        )
    print(
        f"{args.map}: one _TEXT CODE segment, {size} bytes, "
        f"{free} bytes free"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
